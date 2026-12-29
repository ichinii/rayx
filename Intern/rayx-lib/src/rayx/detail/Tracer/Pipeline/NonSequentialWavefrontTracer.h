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
 *  events of a path depend on them (EventType::TooManyEvents). While it is copied, the device already shades it into the
 *  other state, and searches the hits of that one:
 *
 *      device:  ... | shade k, intersect k+1, group k+1 | shade k+1, intersect k+2, group k+2 | ...
 *      copies:  ... | row k                             | row k+1                             | ...
 *
 *  Shading k+1 overwrites row k, so it waits until row k has been copied, see RowCollector.h.
 */

#pragma once

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <array>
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
    NonSequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
        : q(q),
          devAcc(devAcc),
          hitGrouper(std::move(q), devHost, devAcc),
          rowCollector(std::move(copyQueue), std::move(devHost), devAcc),
          rowEvents{RowEvents<Acc>(devAcc), RowEvents<Acc>(devAcc)} {}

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
        const auto states = std::array{rays, createView(d_otherState)};

        // the slots of the current state that hold recorded events; at first, every ray's emission
        auto recordedSlots = std::vector<SlotRange>{};
        if (core.objectRecordMaskHost[batchIn.sourceObjectId]) recordedSlots.push_back({0, batchIn.numRays});
        alpaka::enqueue(q, rowEvents[0].complete);

        auto numRays        = batchIn.numRays;
        auto numEventsTotal = 0;
        const auto collect  = [&](const int current) {
            numEventsTotal +=
                rowCollector.collect(states[current], recordedSlots, batchIn.sourceObjectId, rowEvents[current], core.attrRecordMask, events);
        };

        // an emission is never marked as TooManyEvents, so without room for another event there is nothing to find out
        const auto hasBounces = core.numSurfaceElements > 0 && core.maxEvents > 1;
        if (!hasBounces) collect(0);

        const auto* sourceSlots = hasBounces ? findHits(core, states[0], hits, scene, numRays) : nullptr;

        for (int eventIndex = 0; hasBounces; ++eventIndex) {
            const auto current = eventIndex % 2;
            const auto next    = (eventIndex + 1) % 2;

            const auto& groupStarts = hitGrouper.waitForGroupStarts();
            const auto numHits      = groupStarts.back();

            const auto isLast = eventIndex == core.maxEvents - 1;
            if (isLast && numHits > 0) {
                execWithValidWorkDiv<Acc>(devAcc, q, numRays, MarkTooManyEventsKernel{}, states[current], static_cast<const int*>(hits.elementIndex),
                                          numRays);
                alpaka::enqueue(q, rowEvents[current].complete);
            }
            if (isLast || numHits == 0) {
                collect(current);
                break;
            }

            alpaka::wait(q, rowEvents[next].copied);
            shade(core, states[next], states[current], hits, scene, sourceSlots, groupStarts);
            alpaka::enqueue(q, rowEvents[next].complete);

            // the sizes of the groups are needed before the next ones arrive in the same place
            auto newRecordedSlots = findRecordedSlots(core, groupStarts);
            sourceSlots           = findHits(core, states[next], hits, scene, numHits);

            // only now, so that the device has work in the meantime
            collect(current);

            recordedSlots = std::move(newRecordedSlots);
            numRays       = numHits;
        }

        // the next batch overwrites the states. What the trace queue still does with them comes before that in the same queue
        rowCollector.finish();
        return numEventsTotal;
    }

  private:
    /// enqueues the search for the nearest hits of `state` and their grouping. Returns the grouped hits' slots, see HitGrouper
    const int* findHits(const model_core::TraceParams<Acc>& core, const RaysView& state, const NearestHitsView& hits, const SceneView& scene,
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
        return hitGrouper.start(hits.elementIndex, numRays, alpaka::getPtrNative(core.elementGroups), core.numSurfaceElements);
    }

    /// enqueues the shading of all hits
    void shade(const model_core::TraceParams<Acc>& core, const RaysView& dstState, const RaysView& srcState, const NearestHitsView& hits,
               const SceneView& scene, const int* const sourceSlots, const std::vector<int>& groupStarts) {
        for (const auto& groups : core.behaviorRanges) {
            const auto firstHit = groupStarts[groups.begin];
            const auto numHits  = groupStarts[groups.end] - firstHit;
            if (numHits == 0) continue;
            variant_dispatch<model_core::Behavior>(groups.alternativeIndex, [&]<typename BehaviorT>(std::type_identity<BehaviorT>) {
                execWithValidWorkDiv<Acc>(devAcc, q, numHits, ShadeIntoKernel<BehaviorT>{}, dstState, srcState, hits, scene, sourceSlots, firstHit,
                                          numHits);
            });
        }
    }

    /// the slots of the groups whose object is recorded, neighbouring groups joined
    static std::vector<SlotRange> findRecordedSlots(const model_core::TraceParams<Acc>& core, const std::vector<int>& groupStarts) {
        std::vector<SlotRange> slots;
        for (int group = 0; group < core.numSurfaceElements; ++group) {
            const auto begin = groupStarts[group];
            const auto end   = groupStarts[group + 1];
            if (begin == end || !core.objectRecordMaskHost[core.groupObjectIds[group]]) continue;
            if (!slots.empty() && slots.back().end == begin)
                slots.back().end = end;
            else
                slots.push_back({begin, end});
        }
        return slots;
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
    std::array<RowEvents<Acc>, 2> rowEvents;  ///< one per state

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
