/**
 *  @file
 *  @brief Stage 3 of the pipeline: moving the events of one batch to the front of a buffer, so they can be copied out
 *  in one piece.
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

/// moves the events of one batch to the front of a buffer, so they can be copied out in one piece
template <typename Acc>
class EventCompactor {
  public:
    virtual ~EventCompactor() = default;

    virtual DenseEvents compact(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const SparseEvents& events) = 0;
};

/// compiled for every backend in EventCompactor.cpp, see Backends.h
template <typename Acc>
std::unique_ptr<EventCompactor<Acc>> makeEventCompactor(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

}  // namespace rayx::detail
