/**
 *  @file
 *  @brief The tracer for one backend: runs the pipeline in Tracer/Pipeline batch by batch and collects the events.
 *
 *  Per batch: RayGenerator -> SequentialWavefrontTracer or NonSequentialWavefrontTracer, which collect the events
 *  themselves. With the megakernel: RayGenerator -> BatchTracer -> EventCompactor -> collectEvents.
 *  The stages share the queues and nothing else; what one hands to the next is defined in Pipeline/Batch.h.
 */

#pragma once

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <cstdint>
#include <exception>
#include <memory>
#include <numeric>
#include <vector>

#include "rayx/detail/Io/Logging.h"
#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/ITracerImpl.h"
#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/BatchTracer.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/Pipeline/EventCompactor.h"
#include "rayx/detail/Tracer/Pipeline/NonSequentialWavefrontTracer.h"
#include "rayx/detail/Tracer/Pipeline/RayGenerator.h"
#include "rayx/detail/Tracer/Pipeline/SequentialWavefrontTracer.h"
#include "rayx/detail/Tracer/model_ir_to_core.h"

namespace rayx::detail {

/// how the kernels are cut. The megakernel stays as the reference the wavefront is tested against
enum class TraceAlgorithm { Wavefront, Megakernel };

/// orchestrates the stages to trace a beamline and collect the events
template <typename AccTag>
class TracerImpl : public ITracerImpl {
  public:
    using Acc     = TagToTraceAcc<AccTag>;
    using DevHost = alpaka::DevCpu;
    using DevAcc  = alpaka::Dev<Acc>;
    using Queue   = TraceQueue<Acc>;

    explicit TracerImpl(int deviceIndex, TraceAlgorithm algorithm = TraceAlgorithm::Wavefront)
        : devHost(alpaka::getDevByIdx(alpaka::PlatformCpu{}, 0)),
          devAcc(alpaka::getDevByIdx(alpaka::Platform<Acc>{}, deviceIndex)),
          q(devAcc),
          copyQueue(devAcc),
          algorithm(algorithm),
          rayGenerator(makeRayGenerator<Acc>(q, devAcc)),
          sequentialWavefrontTracer(makeSequentialWavefrontTracer<Acc>(q, copyQueue, devHost, devAcc)),
          nonSequentialWavefrontTracer(makeNonSequentialWavefrontTracer<Acc>(q, copyQueue, devHost, devAcc)),
          batchTracer(makeBatchTracer<Acc>(q, devAcc)),
          eventCompactor(makeEventCompactor<Acc>(q, devHost, devAcc)) {}

    rayx::Rays trace(const model_ir::Beamline& beamline, const rayx::TraceParams& traceParams, const std::vector<bool>& objectRecordMask) override {
        auto core = toCore<Acc>(q, devHost, devAcc, beamline, traceParams, objectRecordMask);

        RAYX_VERB << "tracing " << (core.sequential ? "sequentially" : "non-sequentially") << " through " << core.numObjects
                  << " object(s): " << core.numSources << " source(s) and " << core.numSurfaceElements << " surface element(s)";
        RAYX_VERB << "at most " << core.maxEvents << " event(s) per ray and " << core.maxBatchSize << " ray(s) per batch, seed " << core.seed;
        RAYX_VERB << "recording ray attributes: " << core.attrRecordMask;

        auto numRaysTotal = std::accumulate(core.sourceNumRays.begin(), core.sourceNumRays.end(), 0);
        if (numRaysTotal == 0) {
            RAYX_VERB << "no source generates a ray, nothing to trace";
            return rayx::Rays{};
        }

        const auto batches  = createBatches(core);
        auto events         = rayx::Rays();
        auto numEventsTotal = 0;

        // the queues may still be working on `core` and `events` when this function is left, also by an exception
        const auto waitOnExit = WaitOnExit{q, copyQueue};

        for (size_t batchIndex = 0; batchIndex < batches.size(); ++batchIndex) {
            const auto& batchIn = batches[batchIndex];
            reserveEvents(core, batchIn, batchIndex, numRaysTotal, numEventsTotal, events);

            RAYX_VERB << "batch " << (batchIndex + 1) << "/" << batches.size() << ": ray " << batchIn.startIndexSource << " to "
                      << (batchIn.startIndexSource + batchIn.numRays - 1) << " of source object " << batchIn.sourceObjectId << ", room for "
                      << batchIn.eventsCapacity << " event(s)";

            // generate rays from source
            const auto rays = rayGenerator->generate(core, batchIn, numRaysTotal);

            if (algorithm == TraceAlgorithm::Wavefront) {
                numEventsTotal += core.sequential ? sequentialWavefrontTracer->trace(core, batchIn, rays, events)
                                                  : nonSequentialWavefrontTracer->trace(core, batchIn, rays, events);
                continue;
            }

            // trace rays through elements
            const auto sparseEvents = batchTracer->trace(core, batchIn, rays);

            // make events dense
            const auto denseEvents = eventCompactor->compact(core, batchIn, sparseEvents);

            // collect events
            collectEvents(core, denseEvents, events);
            alpaka::wait(q);  // the copies write to `events`, which the next batch reallocates
            numEventsTotal += denseEvents.numEvents;
        }

        RAYX_VERB << "traced " << numRaysTotal << " ray(s) in " << batches.size() << " batch(es), recording " << numEventsTotal << " event(s)";

        return events;
    }

  private:
    /**
     *  Makes room in `events` ahead, since growing it row by row copies everything collected so far again and again. The
     *  first batch gets room for one event per ray and recorded object. How many there really are is known after it, and
     *  is assumed for all the others. A wrong guess costs time or some unused memory, nothing else.
     */
    static void reserveEvents(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const size_t batchIndex, const int numRaysTotal,
                              const int numEventsSoFar, rayx::Rays& events) {
        if (batchIndex > 1) return;

        const auto& recorded        = core.objectRecordMaskHost;
        const auto numRecorded      = static_cast<double>(std::count(recorded.begin(), recorded.end(), true));
        const auto numRaysSoFar     = static_cast<double>(batchIn.startIndexGlobal);
        const auto numEventsGuessed = batchIndex == 0 ? numRecorded * batchIn.numRays : 1.02 * numEventsSoFar / numRaysSoFar * numRaysTotal;

#define X(snake, upper_snake, camel, pascal, type, doc) \
    if (containsAnyOf(core.attrRecordMask, RayAttrMask::pascal)) events.camel.reserve(static_cast<size_t>(numEventsGuessed));
        RAYX_RAY_ATTRS(X)
#undef X
    }

    struct WaitOnExit {
        Queue& q;
        Queue& copyQueue;
        ~WaitOnExit() {
            // a failed device throws again on every wait, and the first exception is the one to report
            for (auto* const queue : {&q, &copyQueue}) {
                try {
                    alpaka::wait(*queue);
                } catch (const std::exception& e) { RAYX_WARN << "waiting for the device failed: " << e.what(); }
            }
        }
    };

    void collectEvents(const model_core::TraceParams<Acc>& core, const DenseEvents& dense, rayx::Rays& events) {
        if (dense.numEvents == 0) return;

#define X(snake, upper_snake, camel, pascal, type, doc)                                               \
    if (containsAnyOf(core.attrRecordMask, RayAttrMask::pascal)) {                                    \
        const auto offset = events.camel.size();                                                      \
        events.camel.resize(offset + dense.numEvents);                                                \
        alpaka::memcpy(q, alpaka::createView(devHost, events.camel.data() + offset, dense.numEvents), \
                       alpaka::createView(devAcc, dense.events.camel, dense.numEvents));              \
    }
        RAYX_RAY_ATTRS(X)
#undef X
    }

    DevHost devHost;
    DevAcc devAcc;
    Queue q;
    Queue copyQueue;  ///< copies events to the host while q traces on

    TraceAlgorithm algorithm;

    // the stages share the queues; each one keeps its own buffers
    std::unique_ptr<RayGenerator<Acc>> rayGenerator;
    std::unique_ptr<SequentialWavefrontTracer<Acc>> sequentialWavefrontTracer;
    std::unique_ptr<NonSequentialWavefrontTracer<Acc>> nonSequentialWavefrontTracer;
    std::unique_ptr<BatchTracer<Acc>> batchTracer;
    std::unique_ptr<EventCompactor<Acc>> eventCompactor;
};

}  // namespace rayx::detail
