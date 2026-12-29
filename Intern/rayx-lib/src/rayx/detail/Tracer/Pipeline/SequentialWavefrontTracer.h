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
#include <memory>

#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// traces the rays of one batch through the elements in order, and appends their events to the result
template <typename Acc>
class SequentialWavefrontTracer {
  public:
    virtual ~SequentialWavefrontTracer() = default;

    /// @param rays the freshly generated rays. Their buffer serves as a state, so it is overwritten.
    /// @return the number of events appended to `events`
    virtual int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events) = 0;
};

/// compiled for every backend in SequentialWavefrontTracer.cpp, see Backends.h
template <typename Acc>
std::unique_ptr<SequentialWavefrontTracer<Acc>> makeSequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost,
                                                                              alpaka::Dev<Acc> devAcc);

}  // namespace rayx::detail
