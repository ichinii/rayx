/**
 *  @file
 *  @brief Sequential tracing as a wavefront: element by element, all rays of a batch at once.
 *
 *  In sequential tracing every ray that is still alive hits the same element in the same bounce. So the host knows which
 *  curvature and which behavior comes next, and launches one kernel that handles only this curvature, then one that
 *  handles only this behavior:
 *
 *      for each element: IntersectElementKernel<Curvature> -> ShadeElementKernel<Behavior> -> RowCollector
 *
 *  A ray keeps its slot for the whole trace, so rays that ended leave a gap. The state after an element is the row of its
 *  events. There are two states, so that one row is copied out while the next one is traced into the other:
 *
 *      device:  ... | row k -> row k+1 | row k+1 -> row k+2 | ...
 *      copies:  ... | row k            | row k+1            | ...
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <array>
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
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const SequentialRowView dst, const SequentialRowView src, const HitsView hits,
                                  const BounceTransforms transforms, const model_core::SurfaceElementGeometry* __restrict geometry,
                                  const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n) kernel::intersectElement<CurvatureT>(gid, dst, src, hits, *transforms.from, *transforms.to, *geometry);
    }
};

template <typename BehaviorT>
struct ShadeElementKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const SequentialRowView dst, const SequentialRowView src, const HitsView hits,
                                  const BounceTransforms transforms, const model_core::SurfaceElementGeometry* __restrict geometry,
                                  const model_core::Behavior* __restrict behavior, const model_core::MaterialTable materials, const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);

        if (gid < n)
            kernel::shadeElement<BehaviorT>(gid, dst, src, hits, *transforms.from, *transforms.to, geometry->slopeError,
                                            *std::get_if<BehaviorT>(behavior), materials);
    }
};

/// traces the rays of one batch through the elements in order, and appends their events to the result
template <typename Acc>
class SequentialWavefrontTracer {
  public:
    SequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
        : q(std::move(q)),
          devAcc(devAcc),
          rowCollector(std::move(copyQueue), std::move(devHost), devAcc),
          rowEvents{RowEvents<Acc>(devAcc), RowEvents<Acc>(devAcc)} {}

    /// @param rays the freshly generated rays. Their buffer serves as a state, so it is overwritten.
    /// @return the number of events appended to `events`
    int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events) {
        const auto n    = batchIn.numRays;
        const auto hits = allocHits(n);
        const auto rows = allocRows(rays, n);

        // every ray starts with an event, its emission
        alpaka::memset(q, *d_isHit[0], 1, n);
        alpaka::enqueue(q, rowEvents[0].complete);

        auto pathEventId    = 0;
        auto objectId       = batchIn.sourceObjectId;
        auto numEventsTotal = 0;

        // row k is the events at the source for k == 0, and at element k - 1 otherwise
        for (int k = 0; k <= core.numSurfaceElements; ++k) {
            const auto current = k % 2;
            const auto next    = (k + 1) % 2;

            // before collecting the current row, so that the device has work in the meantime
            if (k < core.numSurfaceElements) {
                alpaka::wait(q, rowEvents[next].copied);
                bounce(core, rows[next], rows[current], hits, objectId, k, n);
                alpaka::enqueue(q, rowEvents[next].complete);
            }

            if (core.objectRecordMaskHost[objectId]) {
                const auto row = EventRow{
                    .state       = rows[current].state,
                    .isHit       = k == 0 ? nullptr : rows[current].isHit,
                    .numSlots    = n,
                    .firstPathId = batchIn.startIndexGlobal,
                    .pathEventId = pathEventId,
                    .objectId    = objectId,
                    .sourceId    = batchIn.sourceObjectId,
                };
                const auto numEvents = rowCollector.collect(row, rowEvents[current], core.attrRecordMask, events);
                if (numEvents == 0) break;  // no ray reaches this element, so none reaches a later one
                numEventsTotal += numEvents;
                ++pathEventId;
            }

            if (k < core.numSurfaceElements) objectId = core.surfaceElementInfos[k].objectId;
        }

        // the next batch overwrites the states. What the trace queue still does with them comes before that in the same queue
        rowCollector.finish();
        return numEventsTotal;
    }

  private:
    /// enqueues tracing the events `src` at object `fromObjectId` on to the element, where they become `dst`
    void bounce(const model_core::TraceParams<Acc>& core, const SequentialRowView& dst, const SequentialRowView& src, const HitsView& hits,
                const int fromObjectId, const int elementIndex, const int n) {
        const auto& element          = core.surfaceElementInfos[elementIndex];
        const auto* const transforms = alpaka::getPtrNative(core.transforms);
        const auto bounceTransforms  = BounceTransforms{.from = transforms + fromObjectId, .to = transforms + element.objectId};
        const auto* const geometry   = alpaka::getPtrNative(core.surfaceElementGeometries) + elementIndex;
        const auto* const behavior   = alpaka::getPtrNative(core.surfaceElementBehaviors) + elementIndex;

        variant_dispatch<model_core::Curvature>(element.curvatureIndex, [&]<typename CurvatureT>(std::type_identity<CurvatureT>) {
            execWithValidWorkDiv<Acc>(devAcc, q, n, IntersectElementKernel<CurvatureT>{}, dst, src, hits, bounceTransforms, geometry, n);
        });
        variant_dispatch<model_core::Behavior>(element.behaviorIndex, [&]<typename BehaviorT>(std::type_identity<BehaviorT>) {
            execWithValidWorkDiv<Acc>(devAcc, q, n, ShadeElementKernel<BehaviorT>{}, dst, src, hits, bounceTransforms, geometry, behavior,
                                      core.materials, n);
        });
    }

    std::array<SequentialRowView, 2> allocRows(const RaysView& rays, const int n) {
        for (auto& buf : d_isHit) allocOptBuf(q, buf, n);
        allocRaysBuf(q, d_otherState, n, kernel::SEQUENTIAL_STATE_ATTRS);

        auto otherState   = createView(d_otherState);
        otherState.energy = rays.energy;  // no element changes it
        return {SequentialRowView{.state = rays, .isHit = alpaka::getPtrNative(*d_isHit[0])},
                SequentialRowView{.state = otherState, .isHit = alpaka::getPtrNative(*d_isHit[1])}};
    }

    HitsView allocHits(const int n) {
        for (auto* const column : {&d_distance, &d_normalX, &d_normalY, &d_normalZ}) allocOptBuf(q, *column, n);
        return HitsView{
            .distance = alpaka::getPtrNative(*d_distance),
            .normalX  = alpaka::getPtrNative(*d_normalX),
            .normalY  = alpaka::getPtrNative(*d_normalY),
            .normalZ  = alpaka::getPtrNative(*d_normalZ),
        };
    }

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;
    RowCollector<Acc> rowCollector;
    std::array<RowEvents<Acc>, 2> rowEvents;  ///< one per state

    RaysBuf<Acc> d_otherState;
    std::array<OptBuf<Acc, bool>, 2> d_isHit;
    OptBuf<Acc, double> d_distance;
    OptBuf<Acc, double> d_normalX;
    OptBuf<Acc, double> d_normalY;
    OptBuf<Acc, double> d_normalZ;
};

}  // namespace rayx::detail
