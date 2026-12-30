#include "rayx/detail/Tracer/Pipeline/BatchTracer.h"

#include <utility>

#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/Kernel/Elements/InvocationState.h"
#include "rayx/detail/Tracer/Kernel/Elements/Trace.h"

namespace rayx::detail {

struct TraceSequentialKernel {
    ALPAKA_FN_ACC void operator()(const int gid, const TraceKernelConstState constState, TraceKernelMutableState mutableState) const {
        kernel::traceSequential(gid, constState, mutableState);
    }
};

struct TraceNonSequentialKernel {
    ALPAKA_FN_ACC void operator()(const int gid, const TraceKernelConstState constState, TraceKernelMutableState mutableState) const {
        kernel::traceNonSequential(gid, constState, mutableState);
    }
};

template <typename Acc>
class BatchTracerImpl final : public BatchTracer<Acc> {
  public:
    BatchTracerImpl(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc);

    SparseEvents trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays) override;

  private:
    static TraceKernelConstState kernelConstState(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays);

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;

    RaysBuf<Acc> d_events;
    OptBuf<Acc, bool> d_eventStoreFlags;
};

template <typename Acc>
BatchTracerImpl<Acc>::BatchTracerImpl(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc) : q(std::move(q)), devAcc(std::move(devAcc)) {}

template <typename Acc>
SparseEvents BatchTracerImpl<Acc>::trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays) {
    allocRaysBuf(q, d_events, batchIn.eventsCapacity, core.attrRecordMask);
    allocOptBuf(q, d_eventStoreFlags, batchIn.eventsCapacity);
    // the event attributes stay uninitialized, the flags tell which of them the kernel has written
    alpaka::memset(q, *d_eventStoreFlags, 0, batchIn.eventsCapacity);

    const auto events = SparseEvents{
        .events          = createView(d_events),
        .eventStoreFlags = alpaka::getPtrNative(*d_eventStoreFlags),
    };

    const auto constState = kernelConstState(core, batchIn, rays);
    auto mutableState     = TraceKernelMutableState{
            .events          = events.events,
            .eventStoreFlags = events.eventStoreFlags,
    };

    if (core.sequential)
        forEachIndex<Acc>(devAcc, q, batchIn.numRays, TraceSequentialKernel{}, constState, mutableState);
    else
        forEachIndex<Acc>(devAcc, q, batchIn.numRays, TraceNonSequentialKernel{}, constState, mutableState);

    return events;
}

template <typename Acc>
TraceKernelConstState BatchTracerImpl<Acc>::kernelConstState(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays) {
    return TraceKernelConstState{
        .maxEvents                = core.maxEvents,
        .rays                     = rays,
        .objectTransforms         = alpaka::getPtrNative(core.transforms),
        .numObjects               = core.numObjects,
        .surfaceElementGeometries = alpaka::getPtrNative(core.surfaceElementGeometries),
        .surfaceElementBehaviors  = alpaka::getPtrNative(core.surfaceElementBehaviors),
        .surfaceElementObjectIds  = alpaka::getPtrNative(core.surfaceElementObjectIds),
        .numSurfaceElements       = core.numSurfaceElements,
        .materials                = core.materials,  // model_core::MaterialTable holds device pointers already
        .objectRecordMask         = alpaka::getPtrNative(core.objectRecordMask),
        .attrRecordMask           = core.attrRecordMask,
        .outputEventsGridStride   = batchIn.eventsGridStride,
    };
}

template <typename Acc>
std::unique_ptr<BatchTracer<Acc>> makeBatchTracer(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc) {
    return std::make_unique<BatchTracerImpl<Acc>>(std::move(q), std::move(devAcc));
}

#define X(TYPE, TAG) \
    template std::unique_ptr<BatchTracer<TagToTraceAcc<TAG>>> makeBatchTracer(TraceQueue<TagToTraceAcc<TAG>>, alpaka::Dev<TagToTraceAcc<TAG>>);
RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X

}  // namespace rayx::detail
