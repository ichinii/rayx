/**
 *  @file
 *  @brief Non-sequential tracing as a wavefront: bounce by bounce, all rays of a batch at once.
 *
 *  Each bounce reads the state of the last one and writes a new one:
 *
 *      per curvature: IntersectNearestKernel -> HitGrouper -> per behavior: ShadeIntoKernel -> swap the two states
 *
 *  The new state is dense, so rays that ended cost nothing in the bounces after, and it is grouped by element. Rays that
 *  hit the same element tend to hit the same one next, so shading mostly reads the old state in order, too; after the
 *  beam split, it reads with gaps for one bounce.
 *
 *  A state is the row of its bounce's events. It is copied out once the next intersections are known, because the last
 *  events of a path depend on them (EventType::TooManyEvents).
 */

#pragma once

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "rayx/detail/Misc.h"
#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/Elements/Bounce.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/Pipeline/HitGrouper.h"
#include "rayx/detail/Tracer/Pipeline/RowCollector.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// the objects of a beamline as the kernels of a non-sequential bounce need them
struct SceneView {
    const model_core::Transform* objectTransforms;
    const bool* objectRecordMask;
    const int* elementObjectIds;
    const model_core::SurfaceElementGeometry* geometries;
    const model_core::Behavior* behaviors;
    model_core::MaterialTable materials;
};

template <typename CurvatureT>
struct IntersectNearestKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const RaysView state, const NearestHitsView hits, const SceneView scene,
                                  const int* __restrict elements, const int numElements, const bool isFirst, const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n)
            kernel::intersectNearest<CurvatureT>(gid, state, hits, scene.objectTransforms, scene.elementObjectIds, scene.geometries, elements,
                                                 numElements, isFirst);
    }
};

template <typename BehaviorT>
struct ShadeIntoKernel {
    /// shades the hits [firstHit, firstHit + n)
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const RaysView dstState, const RaysView srcState, const NearestHitsView hits,
                                  const SceneView scene, const int* __restrict sourceSlots, const int firstHit, const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n)
            kernel::shadeInto<BehaviorT>(firstHit + gid, sourceSlots[firstHit + gid], dstState, srcState, hits, scene.objectTransforms,
                                         scene.objectRecordMask, scene.elementObjectIds, scene.geometries, scene.behaviors, scene.materials);
    }
};

/// ends the rays that hit yet another element, but have no event left to record it
struct MarkTooManyEventsKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const RaysView state, const int* __restrict hitElements, const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n && hitElements[gid] != NO_ELEMENT) state.eventType[gid] = EventType::TooManyEvents;
    }
};

/// traces the rays of one batch from element to element, and appends their events to the result
template <typename Acc>
class NonSequentialWavefrontTracer {
  public:
    NonSequentialWavefrontTracer(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
        : q(q), devAcc(devAcc), hitGrouper(q, devHost, devAcc), rowCollector(std::move(q), std::move(devHost), std::move(devAcc)) {}

    /// @param rays the freshly generated rays. Their buffer serves as one of the two states, so it is overwritten.
    /// @return the number of events appended to `events`
    int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events) {
        const auto hits  = allocHits(batchIn.numRays);
        const auto scene = SceneView{
            .objectTransforms = alpaka::getPtrNative(core.transforms),
            .objectRecordMask = alpaka::getPtrNative(core.objectRecordMask),
            .elementObjectIds = alpaka::getPtrNative(core.surfaceElementObjectIds),
            .geometries       = alpaka::getPtrNative(core.surfaceElementGeometries),
            .behaviors        = alpaka::getPtrNative(core.surfaceElementBehaviors),
            .materials        = core.materials,
        };

        allocRaysBuf(q, d_otherState, batchIn.numRays, kernel::STATE_ATTRS);
        auto state    = rays;
        auto newState = createView(d_otherState);

        // the slots of the state that hold recorded events; at first, every ray's emission
        auto recordedSlots = std::vector<SlotRange>{};
        if (core.objectRecordMaskHost[batchIn.sourceObjectId]) recordedSlots.push_back({0, batchIn.numRays});

        auto numRays        = batchIn.numRays;
        auto numEventsTotal = 0;

        for (int eventIndex = 0;; ++eventIndex) {
            const auto isLast = eventIndex == core.maxEvents - 1;

            // an emission is never marked, so there is nothing left to find out
            const auto needsHits = core.numSurfaceElements > 0 && !(isLast && eventIndex == 0);
            if (needsHits) intersect(core, state, hits, scene, numRays);
            if (needsHits && isLast)
                execWithValidWorkDiv<Acc>(devAcc, q, numRays, MarkTooManyEventsKernel{}, state, static_cast<const int*>(hits.elementIndex), numRays);

            for (const auto& slots : recordedSlots) {
                rowCollector.collect(state, slots, batchIn.sourceObjectId, core.attrRecordMask, events);
                numEventsTotal += slots.end - slots.begin;
            }

            if (!needsHits || isLast) break;

            const auto grouped = hitGrouper.group(hits.elementIndex, numRays, alpaka::getPtrNative(core.elementGroups), core.numSurfaceElements);
            if (grouped.numHits() == 0) break;

            for (const auto& groups : core.behaviorRanges) {
                const auto firstHit = grouped.groupStarts[groups.begin];
                const auto numHits  = grouped.groupStarts[groups.end] - firstHit;
                if (numHits == 0) continue;
                variant_dispatch<model_core::Behavior>(groups.alternativeIndex, [&]<typename BehaviorT>(std::type_identity<BehaviorT>) {
                    execWithValidWorkDiv<Acc>(devAcc, q, numHits, ShadeIntoKernel<BehaviorT>{}, newState, state, hits, scene, grouped.sourceSlots,
                                              firstHit, numHits);
                });
            }

            findRecordedSlots(core, grouped, recordedSlots);
            numRays = grouped.numHits();
            std::swap(state, newState);
        }

        return numEventsTotal;
    }

  private:
    void intersect(const model_core::TraceParams<Acc>& core, const RaysView& state, const NearestHitsView& hits, const SceneView& scene,
                   const int numRays) {
        auto isFirst = true;
        for (const auto& range : core.curvatureRanges) {
            const auto* const elements = alpaka::getPtrNative(core.elementsByCurvature) + range.begin;
            const auto numElements     = range.end - range.begin;
            variant_dispatch<model_core::Curvature>(range.alternativeIndex, [&]<typename CurvatureT>(std::type_identity<CurvatureT>) {
                execWithValidWorkDiv<Acc>(devAcc, q, numRays, IntersectNearestKernel<CurvatureT>{}, state, hits, scene, elements, numElements,
                                          isFirst, numRays);
            });
            isFirst = false;
        }
    }

    /// the slots of the groups whose object is recorded, neighbouring groups joined
    static void findRecordedSlots(const model_core::TraceParams<Acc>& core, const GroupedHits& grouped, std::vector<SlotRange>& slots) {
        slots.clear();
        for (int group = 0; group < core.numSurfaceElements; ++group) {
            const auto begin = grouped.groupStarts[group];
            const auto end   = grouped.groupStarts[group + 1];
            if (begin == end || !core.objectRecordMaskHost[core.groupObjectIds[group]]) continue;
            if (!slots.empty() && slots.back().end == begin)
                slots.back().end = end;
            else
                slots.push_back({begin, end});
        }
    }

    NearestHitsView allocHits(const int n) {
        allocOptBuf(q, d_elementIndex, n);
        for (auto* const column : {&d_distance, &d_hitpointX, &d_hitpointY, &d_hitpointZ, &d_normalX, &d_normalY, &d_normalZ})
            allocOptBuf(q, *column, n);
        return NearestHitsView{
            .elementIndex = alpaka::getPtrNative(*d_elementIndex),
            .distance     = alpaka::getPtrNative(*d_distance),
            .hitpointX    = alpaka::getPtrNative(*d_hitpointX),
            .hitpointY    = alpaka::getPtrNative(*d_hitpointY),
            .hitpointZ    = alpaka::getPtrNative(*d_hitpointZ),
            .normalX      = alpaka::getPtrNative(*d_normalX),
            .normalY      = alpaka::getPtrNative(*d_normalY),
            .normalZ      = alpaka::getPtrNative(*d_normalZ),
        };
    }

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;
    HitGrouper<Acc> hitGrouper;
    RowCollector<Acc> rowCollector;

    RaysBuf<Acc> d_otherState;

    OptBuf<Acc, int> d_elementIndex;
    OptBuf<Acc, double> d_distance;
    OptBuf<Acc, double> d_hitpointX;
    OptBuf<Acc, double> d_hitpointY;
    OptBuf<Acc, double> d_hitpointZ;
    OptBuf<Acc, double> d_normalX;
    OptBuf<Acc, double> d_normalY;
    OptBuf<Acc, double> d_normalZ;
};

}  // namespace rayx::detail
