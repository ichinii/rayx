#include "rayx/detail/Tracer/Pipeline/RayGenerator.h"

#include <cstdint>
#include <utility>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/Kernel/RecordEvent.h"
#include "rayx/detail/Tracer/Kernel/Rng.h"
#include "rayx/detail/Tracer/Kernel/Sources/Source.h"

namespace rayx::detail {

struct GenerateRaysKernel {
    ALPAKA_FN_ACC void operator()(const int gid, RaysView dstRays, const int startIndexSource, const int startIndexGlobal, const int numRaysTotal,
                                  const uint64_t seedOffset, const int sourceObjectId, const model_core::Source* __restrict source) const {
        // the ray path index is unique across all sources and batches, so the rng does not depend on the batch size
        const auto rayPathIndex = startIndexGlobal + gid;
        // the index within the source, which picks the combination of a ProductSource
        const auto sourceRayIndex = startIndexSource + gid;
        auto rng                  = Rng(rayPathIndex, numRaysTotal, seedOffset);
        const auto ray            = kernel::genRay(rayPathIndex, sourceRayIndex, sourceObjectId, *source, rng);
        kernel::storeRay(gid, dstRays, ray);
    }
};

template <typename Acc>
class RayGeneratorImpl final : public RayGenerator<Acc> {
  public:
    RayGeneratorImpl(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc);

    RaysView generate(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const int numRaysTotal) override;

  private:
    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;

    RaysBuf<Acc> d_rays;
};

template <typename Acc>
RayGeneratorImpl<Acc>::RayGeneratorImpl(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc) : q(std::move(q)), devAcc(std::move(devAcc)) {}

template <typename Acc>
RaysView RayGeneratorImpl<Acc>::generate(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const int numRaysTotal) {
    allocRaysBuf(q, d_rays, batchIn.numRays, RayAttrMask::All);
    const auto rays = createView(d_rays);

    const auto seedOffset = Rng(core.seed).nextUInt64();

    forEachIndex<Acc>(devAcc, q, batchIn.numRays, GenerateRaysKernel{}, rays, batchIn.startIndexSource, batchIn.startIndexGlobal, numRaysTotal,
                      seedOffset, batchIn.sourceObjectId, batchIn.source);

    return rays;
}

template <typename Acc>
std::unique_ptr<RayGenerator<Acc>> makeRayGenerator(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc) {
    return std::make_unique<RayGeneratorImpl<Acc>>(std::move(q), std::move(devAcc));
}

#define X(TYPE, TAG) \
    template std::unique_ptr<RayGenerator<TagToTraceAcc<TAG>>> makeRayGenerator(TraceQueue<TagToTraceAcc<TAG>>, alpaka::Dev<TagToTraceAcc<TAG>>);
RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X

}  // namespace rayx::detail
