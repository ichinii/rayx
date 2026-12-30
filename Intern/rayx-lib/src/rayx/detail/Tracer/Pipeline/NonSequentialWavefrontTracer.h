/**
 *  @file
 *  @brief Non-sequential tracing as a wavefront: bounce by bounce, all rays of a batch at once.
 *
 *  Each bounce reads the state of the last one and writes a new one:
 *
 *      per curvature: IntersectNearestKernel -> HitGrouper -> per behavior: ShadeIntoKernel -> swap the two states
 *
 *  The new state is dense, so rays that ended cost nothing in the bounces after, and it is grouped by element. Rays that
 *  hit the same element tend to hit the same one next, so shading mostly reads the old state in order, too; after the
 *  beam split, it reads with gaps for one bounce.
 *
 *  A state is the row of its bounce's events. It is copied out once the next intersections are known, because the last
 *  events of a path depend on them (EventType::TooManyEvents). While it is copied, the device already shades it into the
 *  other state, and searches the hits of that one:
 *
 *      device:  ... | shade k, intersect k+1, group k+1 | shade k+1, intersect k+2, group k+2 | ...
 *      copies:  ... | row k                             | row k+1                             | ...
 *
 *  Shading k+1 overwrites row k, so it waits until row k has been copied, see RowCollector.h.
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

/// traces the rays of one batch from element to element, and appends their events to the result
template <typename Acc>
class NonSequentialWavefrontTracer {
  public:
    virtual ~NonSequentialWavefrontTracer() = default;

    /// @param rays the freshly generated rays. Their buffer serves as one of the two states, so it is overwritten.
    /// @return the number of events appended to `events`
    virtual int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events) = 0;
};

/// compiled for every backend in NonSequentialWavefrontTracer.cpp, see Backends.h
template <typename Acc>
std::unique_ptr<NonSequentialWavefrontTracer<Acc>> makeNonSequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue,
                                                                                    alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

}  // namespace rayx::detail
