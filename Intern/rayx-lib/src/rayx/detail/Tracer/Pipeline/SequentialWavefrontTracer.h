/**
 *  @file
 *  @brief Sequential tracing as a wavefront: element by element, all rays of a batch at once.
 *
 *  In sequential tracing every ray that is still alive hits the same element in the same bounce. So the host knows which
 *  curvature and which behavior comes next, and launches one kernel that handles only this curvature, then one that
 *  handles only this behavior:
 *
 *      for each element: IntersectElementKernel<Curvature> -> ShadeInPlaceKernel<Behavior> -> RowCollector
 *
 *  A ray keeps its slot for the whole trace, and the kernels work in place on the rays as RayGenerator made them. After
 *  each element that is recorded, the state is the row of its events and is copied out, before the next element
 *  overwrites it. Rays that ended leave a gap in the row.
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <type_traits>
#include <utility>
#include <variant>

#include "rayx/detail/Misc.h"
#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/Elements/Bounce.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/Pipeline/RowCollector.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// the objects a bounce goes from and to
struct BounceTransforms {
    const model_core::Transform* from;
    const model_core::Transform* to;
};

template <typename CurvatureT>
struct IntersectElementKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const RaysView state, const HitsView hits, const BounceTransforms transforms,
                                  const model_core::SurfaceElementGeometry* __restrict geometry, const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n) kernel::intersectElement<CurvatureT>(gid, state, hits, *transforms.from, *transforms.to, *geometry);
    }
};

template <typename BehaviorT>
struct ShadeInPlaceKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const RaysView state, const HitsView hits, const BounceTransforms transforms,
                                  const model_core::SurfaceElementGeometry* __restrict geometry, const model_core::Behavior* __restrict behavior,
                                  const model_core::MaterialTable materials, const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n)
            kernel::shadeInPlace<BehaviorT>(gid, state, hits, *transforms.from, *transforms.to, geometry->slopeError,
                                            *std::get_if<BehaviorT>(behavior), materials);
    }
};

/// traces the rays of one batch through the elements in order, and appends their events to the result
template <typename Acc>
class SequentialWavefrontTracer {
  public:
    SequentialWavefrontTracer(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
        : q(q), devAcc(devAcc), rowCollector(std::move(q), std::move(devHost), std::move(devAcc)) {}

    /// @param state the freshly generated rays. They are traced in place: their attributes are overwritten.
    /// @return the number of events appended to `events`
    int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView state, rayx::Rays& events) {
        const auto n    = batchIn.numRays;
        const auto hits = allocHits(n);
        // every ray starts with an event, its emission
        alpaka::memset(q, *d_isHit, 1, n);

        auto row = EventRow{
            .state       = state,
            .isHit       = nullptr,
            .numSlots    = n,
            .firstPathId = batchIn.startIndexGlobal,
            .pathEventId = 0,
            .objectId    = batchIn.sourceObjectId,
            .sourceId    = batchIn.sourceObjectId,
        };

        auto numEventsTotal = 0;
        if (core.objectRecordMaskHost[row.objectId]) {
            numEventsTotal += rowCollector.collect(row, core.attrRecordMask, events);
            ++row.pathEventId;
        }

        const auto* const transforms = alpaka::getPtrNative(core.transforms);
        row.isHit                    = hits.isHit;

        for (int elementIndex = 0; elementIndex < core.numSurfaceElements; ++elementIndex) {
            const auto& element         = core.surfaceElementInfos[elementIndex];
            const auto bounceTransforms = BounceTransforms{.from = transforms + row.objectId, .to = transforms + element.objectId};
            const auto* const geometry  = alpaka::getPtrNative(core.surfaceElementGeometries) + elementIndex;
            const auto* const behavior  = alpaka::getPtrNative(core.surfaceElementBehaviors) + elementIndex;

            variant_dispatch<model_core::Curvature>(element.curvatureIndex, [&]<typename CurvatureT>(std::type_identity<CurvatureT>) {
                execWithValidWorkDiv<Acc>(devAcc, q, n, IntersectElementKernel<CurvatureT>{}, state, hits, bounceTransforms, geometry, n);
            });
            variant_dispatch<model_core::Behavior>(element.behaviorIndex, [&]<typename BehaviorT>(std::type_identity<BehaviorT>) {
                execWithValidWorkDiv<Acc>(devAcc, q, n, ShadeInPlaceKernel<BehaviorT>{}, state, hits, bounceTransforms, geometry, behavior,
                                          core.materials, n);
            });

            row.objectId = element.objectId;
            if (core.objectRecordMaskHost[row.objectId]) {
                const auto numEvents = rowCollector.collect(row, core.attrRecordMask, events);
                if (numEvents == 0) break;  // no ray reaches this element, so none reaches a later one
                numEventsTotal += numEvents;
                ++row.pathEventId;
            }
        }

        return numEventsTotal;
    }

  private:
    HitsView allocHits(const int n) {
        allocOptBuf(q, d_isHit, n);
        allocOptBuf(q, d_distance, n);
        allocOptBuf(q, d_normalX, n);
        allocOptBuf(q, d_normalY, n);
        allocOptBuf(q, d_normalZ, n);
        return HitsView{
            .isHit    = alpaka::getPtrNative(*d_isHit),
            .distance = alpaka::getPtrNative(*d_distance),
            .normalX  = alpaka::getPtrNative(*d_normalX),
            .normalY  = alpaka::getPtrNative(*d_normalY),
            .normalZ  = alpaka::getPtrNative(*d_normalZ),
        };
    }

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;
    RowCollector<Acc> rowCollector;

    OptBuf<Acc, bool> d_isHit;
    OptBuf<Acc, double> d_distance;
    OptBuf<Acc, double> d_normalX;
    OptBuf<Acc, double> d_normalY;
    OptBuf<Acc, double> d_normalZ;
};

}  // namespace rayx::detail
