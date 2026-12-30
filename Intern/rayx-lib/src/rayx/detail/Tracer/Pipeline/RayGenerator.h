/**
 *  @file
 *  @brief Stage 1 of the pipeline: generating the rays of one batch from its source.
 *
 *  Like every stage, it owns the buffers it fills, so they are reused across batches and across invocations of
 *  trace(), and no other stage can reach them. What leaves the stage is a view of its buffers, which stays valid until
 *  the stage runs again.
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <utility>

#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// generates the rays of one batch from its source
template <typename Acc>
class RayGenerator {
  public:
    RayGenerator(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc);

    RaysView generate(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const int numRaysTotal);

  private:
    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;

    RaysBuf<Acc> d_rays;
};

}  // namespace rayx::detail
