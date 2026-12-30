#pragma once

#include <alpaka/alpaka.hpp>
#include <cstdint>

#include "rayx/detail/Tracer/DeviceConfig.h"

// The backends of this build, as the single table that every backend dependent switch is
// generated from. The serial cpu backend is part of every build, the openmp one of every build
// that found OpenMP (see Extern/CMakeLists.txt).

#define RAYX_DETAIL_BACKEND_CPU_SERIAL(X) X(rayx::DeviceType::CpuSerial, alpaka::TagCpuSerial)

#if defined(RAYX_OPENMP_ENABLED)
#define RAYX_DETAIL_BACKEND_CPU_PARALLEL(X) X(rayx::DeviceType::CpuParallel, alpaka::TagCpuOmp2Blocks)
#else
#define RAYX_DETAIL_BACKEND_CPU_PARALLEL(X)
#endif

#if defined(RAYX_CUDA_ENABLED)
#define RAYX_DETAIL_BACKEND_CUDA(X) X(rayx::DeviceType::Cuda, alpaka::TagGpuCudaRt)
#else
#define RAYX_DETAIL_BACKEND_CUDA(X)
#endif

// X(deviceType, alpakaTag), ordered as in DeviceType.
//
// The stages that launch many kernels are compiled once per backend in a .cpp of their own. The header has an abstract
// class and a function that makes one, and the .cpp implements the class and instantiates that function:
//
//     #define X(TYPE, TAG) template std::unique_ptr<Stage<TagToTraceAcc<TAG>>> makeStage(TraceQueue<TagToTraceAcc<TAG>>);
//     RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
//     #undef X
//
// Do not instantiate the class itself instead (template class Stage<...>). With msvc, nvcc 12.9 dies of an internal compiler
// error ("unexpected expression with aggregate type") on a kernel launched on a cpu backend, unless the function launching
// it is instantiated through a virtual one of a class that is instantiated implicitly.
#define RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X) \
    RAYX_DETAIL_BACKEND_CPU_SERIAL(X)            \
    RAYX_DETAIL_BACKEND_CPU_PARALLEL(X)          \
    RAYX_DETAIL_BACKEND_CUDA(X)

namespace rayx::detail {

/// the accelerator the tracer runs its kernels with on the backend `AccTag`
template <typename AccTag>
using TagToTraceAcc = alpaka::TagToAcc<AccTag, alpaka::DimInt<1>, int32_t>;

}  // namespace rayx::detail
