/**
 *  @file
 *  @brief Stage 2 of the pipeline: tracing the rays of one batch through the elements and recording their events.
 *
 *  Owns its buffers like every stage, see RayGenerator.h.
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <utility>

#include "rayx/detail/Tracer/Kernel/Elements/InvocationState.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// traces the rays of one batch through the elements and records their events
template <typename Acc>
class BatchTracer {
  public:
    BatchTracer(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc);

    SparseEvents trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays);

  private:
    static TraceKernelConstState kernelConstState(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays);

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;

    RaysBuf<Acc> d_events;
    OptBuf<Acc, bool> d_eventStoreFlags;
};

}  // namespace rayx::detail
