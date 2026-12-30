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
#include <array>
#include <utility>

#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/Elements/Bounce.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/Pipeline/RowCollector.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// traces the rays of one batch through the elements in order, and appends their events to the result
template <typename Acc>
class SequentialWavefrontTracer {
  public:
    SequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

    /// @param rays the freshly generated rays. Their buffer serves as a state, so it is overwritten.
    /// @return the number of events appended to `events`
    int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events);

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

}  // namespace rayx::detail
