/**
 *  @file
 *  @brief Stage 3 of the pipeline: moving the events of one batch to the front of a buffer, so they can be copied out
 *  in one piece.
 *
 *  Owns its buffers like every stage, see RayGenerator.h.
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <utility>

#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// moves the events of one batch to the front of a buffer, so they can be copied out in one piece
template <typename Acc>
class EventCompactor {
  public:
    EventCompactor(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

    DenseEvents compact(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const SparseEvents& events);

  private:
    TraceQueue<Acc> q;
    alpaka::DevCpu devHost;
    alpaka::Dev<Acc> devAcc;

    RaysBuf<Acc> d_eventsCompact;
    OptBuf<Acc, int> d_eventStoreFlagsPrefixSum;
    OptBufHost<bool> h_eventStoreFlags;
    OptBufHost<int> h_eventStoreFlagsPrefixSum;
};

}  // namespace rayx::detail
