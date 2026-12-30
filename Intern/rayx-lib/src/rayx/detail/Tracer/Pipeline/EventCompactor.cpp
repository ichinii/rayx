#include "rayx/detail/Tracer/Pipeline/EventCompactor.h"

#include <numeric>
#include <utility>

#include "rayx/detail/Io/Logging.h"
#include "rayx/detail/Tracer/Backends.h"

namespace rayx::detail {

/// moves every flagged element of src to its dense position in dst, which is given by the prefix sum of the flags
struct ScatterCompactKernel {
    template <typename T>
    ALPAKA_FN_ACC void operator()(const int gid, T* __restrict dst, const T* __restrict src, const int* __restrict prefixSum,
                                  const bool* __restrict flags) const {
        if (flags[gid]) dst[prefixSum[gid]] = src[gid];
    }
};

template <typename Acc>
class EventCompactorImpl final : public EventCompactor<Acc> {
  public:
    EventCompactorImpl(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

    DenseEvents compact(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const SparseEvents& events) override;

  private:
    TraceQueue<Acc> q;
    alpaka::DevCpu devHost;
    alpaka::Dev<Acc> devAcc;

    RaysBuf<Acc> d_eventsCompact;
    OptBuf<Acc, int> d_eventStoreFlagsPrefixSum;
    OptBufHost<bool> h_eventStoreFlags;
    OptBufHost<int> h_eventStoreFlagsPrefixSum;
};

template <typename Acc>
EventCompactorImpl<Acc>::EventCompactorImpl(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
    : q(std::move(q)), devHost(std::move(devHost)), devAcc(std::move(devAcc)) {}

template <typename Acc>
DenseEvents EventCompactorImpl<Acc>::compact(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const SparseEvents& events) {
    const auto n = batchIn.eventsCapacity;

    // the prefix sum of the store flags is the dense position of every event. // TODO: scan on the device
    allocOptBufHost(devHost, h_eventStoreFlags, n);
    allocOptBufHost(devHost, h_eventStoreFlagsPrefixSum, n);
    auto* const h_flags     = alpaka::getPtrNative(*h_eventStoreFlags);
    auto* const h_prefixSum = alpaka::getPtrNative(*h_eventStoreFlagsPrefixSum);
    alpaka::memcpy(q, *h_eventStoreFlags, alpaka::createView(devAcc, events.eventStoreFlags, n), n);
    alpaka::wait(q);
    std::exclusive_scan(h_flags, h_flags + n, h_prefixSum, 0);
    // the exclusive scan does not account for the last flag, so it is added here to get the total count
    const auto numEvents = h_prefixSum[n - 1] + (h_flags[n - 1] ? 1 : 0);

    RAYX_VERB << "recorded " << numEvents << " event(s) of the " << n << " this batch could hold";

    allocOptBuf(q, d_eventStoreFlagsPrefixSum, n);
    alpaka::memcpy(q, *d_eventStoreFlagsPrefixSum, *h_eventStoreFlagsPrefixSum, n);
    allocRaysBuf(q, d_eventsCompact, n, core.attrRecordMask);
    const auto compact = createView(d_eventsCompact);

    auto execKernel = [&]<typename T>(T* const dst, const T* const src) {
        forEachIndex<Acc>(devAcc, q, n, ScatterCompactKernel{}, dst, src, alpaka::getPtrNative(*d_eventStoreFlagsPrefixSum), events.eventStoreFlags);
    };

#define X(snake, upper_snake, camel, pascal, type, doc) \
    if (containsAnyOf(core.attrRecordMask, RayAttrMask::pascal)) execKernel(compact.camel, events.events.camel);
    RAYX_RAY_ATTRS(X)
#undef X

    return DenseEvents{
        .events    = compact,
        .numEvents = numEvents,
    };
}

template <typename Acc>
std::unique_ptr<EventCompactor<Acc>> makeEventCompactor(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc) {
    return std::make_unique<EventCompactorImpl<Acc>>(std::move(q), std::move(devHost), std::move(devAcc));
}

#define X(TYPE, TAG)                                                                                                                \
    template std::unique_ptr<EventCompactor<TagToTraceAcc<TAG>>> makeEventCompactor(TraceQueue<TagToTraceAcc<TAG>>, alpaka::DevCpu, \
                                                                                    alpaka::Dev<TagToTraceAcc<TAG>>);
RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X

}  // namespace rayx::detail
