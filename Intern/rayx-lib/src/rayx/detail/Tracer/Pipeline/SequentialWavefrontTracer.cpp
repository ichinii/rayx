#include "rayx/detail/Tracer/Pipeline/SequentialWavefrontTracer.h"

#include <array>
#include <type_traits>
#include <utility>
#include <variant>

#include "rayx/detail/Misc.h"
#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/Kernel/Elements/Bounce.h"
#include "rayx/detail/Tracer/Pipeline/RowCollector.h"

namespace rayx::detail {

/// the objects a bounce goes from and to
struct BounceTransforms {
    const model_core::Transform* from;
    const model_core::Transform* to;
};

template <typename CurvatureT>
struct IntersectElementKernel {
    ALPAKA_FN_ACC void operator()(const int gid, const SequentialRowView dst, const SequentialRowView src, const HitsView hits,
                                  const BounceTransforms transforms, const model_core::SurfaceElementGeometry* __restrict geometry) const {
        kernel::intersectElement<CurvatureT>(gid, dst, src, hits, *transforms.from, *transforms.to, *geometry);
    }
};

template <typename BehaviorT>
struct ShadeElementKernel {
    ALPAKA_FN_ACC void operator()(const int gid, const SequentialRowView dst, const SequentialRowView src, const HitsView hits,
                                  const BounceTransforms transforms, const model_core::SurfaceElementGeometry* __restrict geometry,
                                  const model_core::Behavior* __restrict behavior, const model_core::MaterialTable materials) const {
        kernel::shadeElement<BehaviorT>(gid, dst, src, hits, *transforms.from, *transforms.to, geometry->slopeError,
                                        *std::get_if<BehaviorT>(behavior), materials);
    }
};

template <typename Acc>
class SequentialWavefrontTracerImpl final : public SequentialWavefrontTracer<Acc> {
  public:
    SequentialWavefrontTracerImpl(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

    int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events) override;

  private:
    /// enqueues tracing the events `src` at object `fromObjectId` on to the element, where they become `dst`
    void bounce(const model_core::TraceParams<Acc>& core, const SequentialRowView& dst, const SequentialRowView& src, const HitsView& hits,
                const int fromObjectId, const int elementIndex, const int n);

    std::array<SequentialRowView, 2> allocRows(const RaysView& rays, const int n);

    HitsView allocHits(const int n);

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

template <typename Acc>
SequentialWavefrontTracerImpl<Acc>::SequentialWavefrontTracerImpl(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost,
                                                                  alpaka::Dev<Acc> devAcc)
    : q(std::move(q)),
      devAcc(devAcc),
      rowCollector(std::move(copyQueue), std::move(devHost), devAcc),
      rowEvents{RowEvents<Acc>(devAcc), RowEvents<Acc>(devAcc)} {}

template <typename Acc>
int SequentialWavefrontTracerImpl<Acc>::trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays,
                                              rayx::Rays& events) {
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

template <typename Acc>
void SequentialWavefrontTracerImpl<Acc>::bounce(const model_core::TraceParams<Acc>& core, const SequentialRowView& dst, const SequentialRowView& src,
                                                const HitsView& hits, const int fromObjectId, const int elementIndex, const int n) {
    const auto& element          = core.surfaceElementInfos[elementIndex];
    const auto* const transforms = alpaka::getPtrNative(core.transforms);
    const auto bounceTransforms  = BounceTransforms{.from = transforms + fromObjectId, .to = transforms + element.objectId};
    const auto* const geometry   = alpaka::getPtrNative(core.surfaceElementGeometries) + elementIndex;
    const auto* const behavior   = alpaka::getPtrNative(core.surfaceElementBehaviors) + elementIndex;

    variant_dispatch<model_core::Curvature>(element.curvatureIndex, [&]<typename CurvatureT>(std::type_identity<CurvatureT>) {
        forEachIndex<Acc>(devAcc, q, n, IntersectElementKernel<CurvatureT>{}, dst, src, hits, bounceTransforms, geometry);
    });
    variant_dispatch<model_core::Behavior>(element.behaviorIndex, [&]<typename BehaviorT>(std::type_identity<BehaviorT>) {
        forEachIndex<Acc>(devAcc, q, n, ShadeElementKernel<BehaviorT>{}, dst, src, hits, bounceTransforms, geometry, behavior, core.materials);
    });
}

template <typename Acc>
std::array<SequentialRowView, 2> SequentialWavefrontTracerImpl<Acc>::allocRows(const RaysView& rays, const int n) {
    for (auto& buf : d_isHit) allocOptBuf(q, buf, n);
    allocRaysBuf(q, d_otherState, n, kernel::SEQUENTIAL_STATE_ATTRS);

    auto otherState   = createView(d_otherState);
    otherState.energy = rays.energy;  // no element changes it
    return {SequentialRowView{.state = rays, .isHit = alpaka::getPtrNative(*d_isHit[0])},
            SequentialRowView{.state = otherState, .isHit = alpaka::getPtrNative(*d_isHit[1])}};
}

template <typename Acc>
HitsView SequentialWavefrontTracerImpl<Acc>::allocHits(const int n) {
    for (auto* const column : {&d_distance, &d_normalX, &d_normalY, &d_normalZ}) allocOptBuf(q, *column, n);
    return HitsView{
        .distance = alpaka::getPtrNative(*d_distance),
        .normalX  = alpaka::getPtrNative(*d_normalX),
        .normalY  = alpaka::getPtrNative(*d_normalY),
        .normalZ  = alpaka::getPtrNative(*d_normalZ),
    };
}

template <typename Acc>
std::unique_ptr<SequentialWavefrontTracer<Acc>> makeSequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost,
                                                                              alpaka::Dev<Acc> devAcc) {
    return std::make_unique<SequentialWavefrontTracerImpl<Acc>>(std::move(q), std::move(copyQueue), std::move(devHost), std::move(devAcc));
}

#define X(TYPE, TAG)                                                                                       \
    template std::unique_ptr<SequentialWavefrontTracer<TagToTraceAcc<TAG>>> makeSequentialWavefrontTracer( \
        TraceQueue<TagToTraceAcc<TAG>>, TraceQueue<TagToTraceAcc<TAG>>, alpaka::DevCpu, alpaka::Dev<TagToTraceAcc<TAG>>);
RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X

}  // namespace rayx::detail
