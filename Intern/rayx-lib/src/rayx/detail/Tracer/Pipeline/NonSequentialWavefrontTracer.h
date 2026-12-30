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
#include <array>
#include <utility>
#include <vector>

#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/Elements/Bounce.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/Pipeline/HitGrouper.h"
#include "rayx/detail/Tracer/Pipeline/RowCollector.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

struct SceneView;  // what the kernels need of the scene, defined next to them

/// traces the rays of one batch from element to element, and appends their events to the result
template <typename Acc>
class NonSequentialWavefrontTracer {
  public:
    NonSequentialWavefrontTracer(TraceQueue<Acc> q, TraceQueue<Acc> copyQueue, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc);

    /// @param rays the freshly generated rays. Their buffer serves as one of the two states, so it is overwritten.
    /// @return the number of events appended to `events`
    int trace(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const RaysView rays, rayx::Rays& events);

  private:
    /// enqueues the search for the nearest hits of `state` and their grouping. Returns the grouped hits' slots, see HitGrouper
    const int* findHits(const model_core::TraceParams<Acc>& core, const RaysView& state, const NearestHitsView& hits, const SceneView& scene,
                        const int numRays);

    /// enqueues the shading of all hits
    void shade(const model_core::TraceParams<Acc>& core, const RaysView& dstState, const RaysView& srcState, const NearestHitsView& hits,
               const SceneView& scene, const int* const sourceSlots, const std::vector<int>& groupStarts);

    /// the slots of the groups whose object is recorded, neighbouring groups joined
    static std::vector<SlotRange> findRecordedSlots(const model_core::TraceParams<Acc>& core, const std::vector<int>& groupStarts);

    NearestHitsView allocHits(const int n);

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;
    HitGrouper<Acc> hitGrouper;
    RowCollector<Acc> rowCollector;
    std::array<RowEvents<Acc>, 2> rowEvents;  ///< one per state

    RaysBuf<Acc> d_otherState;

    OptBuf<Acc, int> d_elementIndex;
    OptBuf<Acc, double> d_distance;
    OptBuf<Acc, double> d_hitpointX;
    OptBuf<Acc, double> d_hitpointY;
    OptBuf<Acc, double> d_hitpointZ;
    OptBuf<Acc, double> d_normalX;
    OptBuf<Acc, double> d_normalY;
    OptBuf<Acc, double> d_normalZ;
};

}  // namespace rayx::detail
