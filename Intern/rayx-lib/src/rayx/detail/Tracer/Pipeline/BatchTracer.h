/**
 *  @file
 *  @brief Stage 2 of the pipeline: tracing the rays of one batch through the elements and recording their events.
 *
 *  Owns its buffers like every stage, see RayGenerator.h.
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <memory>

#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// traces the rays of one batch through the elements and records their events
template <typename Acc>
class BatchTracer {
  public:
    virtual ~BatchTracer() = default;

    virtual SparseEvents trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays) = 0;
};

/// compiled for every backend in BatchTracer.cpp, see Backends.h
template <typename Acc>
std::unique_ptr<BatchTracer<Acc>> makeBatchTracer(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc);

}  // namespace rayx::detail
