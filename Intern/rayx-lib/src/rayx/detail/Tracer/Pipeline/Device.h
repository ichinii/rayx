/**
 *  @file
 *  @brief The device plumbing every stage of the pipeline shares: the queue, reusable buffers and launching a kernel.
 */

#pragma once

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>

#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"

namespace rayx::detail {

/**
 *  The host goes on while the queue works, on every backend. So the host has to wait before it reads what the device
 *  writes, and before it changes or frees what the device reads. What runs in different queues is ordered by TraceEvents.
 */
template <typename Acc>
using TraceQueue = alpaka::Queue<Acc, alpaka::NonBlocking>;

/**
 *  Marks a point in a queue: alpaka::enqueue(queue, event). The host or another queue can wait for it, with
 *  alpaka::wait(event) or alpaka::wait(otherQueue, event). That refers to the last time the event was enqueued before the
 *  call to wait; an event that never was does not hold anything up.
 */
template <typename Acc>
using TraceEvent = alpaka::Event<TraceQueue<Acc>>;

template <typename Acc, typename T>
using OptBuf = std::optional<alpaka::Buf<Acc, T, alpaka::DimInt<1>, int32_t>>;
template <typename T>
using OptBufHost = std::optional<alpaka::Buf<alpaka::DevCpu, T, alpaka::DimInt<1>, int32_t>>;

/// one optional device buffer per ray attribute; only the recorded attributes are allocated
template <typename Acc>
struct RaysBuf {
#define X(snake, upper_snake, camel, pascal, type, doc) OptBuf<Acc, type> camel;
    RAYX_RAY_ATTRS(X)
#undef X
};

inline int nextPowerOfTwo(const int value) { return static_cast<int>(glm::pow(2, glm::ceil(glm::log(value) / glm::log(2)))); }

/// grows `buf` to hold at least `size` elements, rounded up to a power of two so that it is reused across batches
template <typename Queue, typename Buf>
void allocOptBuf(Queue& q, std::optional<Buf>& buf, const int size) {
    using Elem = alpaka::Elem<Buf>;
    using Idx  = alpaka::Idx<Buf>;

    const auto shouldAlloc = !buf || alpaka::getExtents(*buf)[0] < size;
    if (shouldAlloc) buf = alpaka::allocAsyncBufIfSupported<Elem, Idx>(q, nextPowerOfTwo(size));
}

/// the host counterpart of allocOptBuf
template <typename Buf>
void allocOptBufHost(alpaka::DevCpu devHost, std::optional<Buf>& buf, const int size) {
    using Elem = alpaka::Elem<Buf>;
    using Idx  = alpaka::Idx<Buf>;

    const auto shouldAlloc = !buf || alpaka::getExtents(*buf)[0] < size;
    if (shouldAlloc) buf = alpaka::allocBuf<Elem, Idx>(devHost, nextPowerOfTwo(size));
}

template <typename Queue, typename Acc>
void allocRaysBuf(Queue& q, RaysBuf<Acc>& rays, const int size, RayAttrMask attrRecordMask) {
#define X(snake, upper_snake, camel, pascal, type, doc) \
    if (containsAnyOf(attrRecordMask, RayAttrMask::pascal)) allocOptBuf(q, rays.camel, size);
    RAYX_RAY_ATTRS(X)
#undef X
}

/// the attribute pointers of `raysBuf`, nullptr for the ones that are not allocated
template <typename Acc>
RaysView createView(RaysBuf<Acc>& raysBuf) {
    RaysView view;
#define X(snake, upper_snake, camel, pascal, type, doc) view.camel = raysBuf.camel ? alpaka::getPtrNative(*raysBuf.camel) : nullptr;
    RAYX_RAY_ATTRS(X)
#undef X
    return view;
}

/**
 *  Calls kernel(i, args...) for the indices i that alpaka assigns to the thread.
 *
 *  On a cpu, a thread works through whole blocks of indices, and takes the next block when it is done with one. So threads
 *  with cheap rays, e.g. ones that miss everything, take over from those with expensive ones.
 */
struct ForEachIndexKernel {
    // read by alpaka's openmp backend; the chunks are counted in blocks
    static constexpr auto ompScheduleKind     = alpaka::omp::Schedule::Dynamic;
    static constexpr int ompScheduleChunkSize = 1;

    template <typename Acc, typename Kernel, typename... Args>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, const Kernel kernel, const int n, const Args... args) const {
        for (const int i : alpaka::uniformElements(acc, n)) kernel(i, args...);
    }
};

/// the most indices per block on a cpu: enough to make the cost of handing out a block negligible
constexpr int MAX_CPU_BLOCK_SIZE = 256;

/// blocks per hardware thread, when there are too few indices for blocks of the largest size: enough to balance the load
constexpr int MIN_CPU_BLOCKS_PER_THREAD = 16;

/// enqueues calling kernel(i, args...) for every i in [0, n), n > 0, in any order and in parallel
template <typename Acc, typename Queue, typename Kernel, typename... Args>
void forEachIndex(const alpaka::Dev<Acc>& devAcc, Queue& q, const int n, const Kernel& kernel, const Args&... args) {
    if constexpr (std::is_same_v<alpaka::Dev<Acc>, alpaka::DevCpu>) {
        static const auto numThreads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
        const auto blockSize         = std::clamp(n / (numThreads * MIN_CPU_BLOCKS_PER_THREAD), 1, MAX_CPU_BLOCK_SIZE);
        const auto numBlocks         = (n + blockSize - 1) / blockSize;

        const auto workDiv = alpaka::WorkDivMembers<alpaka::Dim<Acc>, alpaka::Idx<Acc>>(numBlocks, 1, blockSize);
        alpaka::exec<Acc>(q, workDiv, ForEachIndexKernel{}, kernel, n, args...);
    } else {
        // one thread per index: the gpu hands out blocks of threads to its processors as they get free
        const auto conf = alpaka::KernelCfg<Acc>{
            .gridElemExtent                        = n,
            .threadElemExtent                      = 1,
            .blockThreadMustDivideGridThreadExtent = false,
        };
        const auto workDiv = alpaka::getValidWorkDiv(conf, devAcc, ForEachIndexKernel{}, kernel, n, args...);
        alpaka::exec<Acc>(q, workDiv, ForEachIndexKernel{}, kernel, n, args...);
    }
}

}  // namespace rayx::detail
