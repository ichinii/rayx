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
#include <memory>

#include "rayx/detail/Tracer/Pipeline/Batch.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// generates the rays of one batch from its source
template <typename Acc>
class RayGenerator {
  public:
    virtual ~RayGenerator() = default;

    virtual RaysView generate(const model_core::TraceParams<Acc>& core, const BatchIn& batchIn, const int numRaysTotal) = 0;
};

/// compiled for every backend in RayGenerator.cpp, see Backends.h
template <typename Acc>
std::unique_ptr<RayGenerator<Acc>> makeRayGenerator(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc);

}  // namespace rayx::detail
