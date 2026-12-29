/**
 *  @file
 *  @brief An exclusive prefix sum on the device, without atomics.
 *
 *  The values are cut into blocks, one thread per block. The threads sum up their blocks, the sums are scanned the same
 *  way, and then each thread scans its block, starting from the scanned sum of the blocks before it. Uses nothing but
 *  threads and buffers, so it runs on every backend.
 */

#pragma once

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <deque>
#include <utility>

#include "rayx/detail/Tracer/Pipeline/Device.h"

namespace rayx::detail {

/// values per block, i.e. handled by one thread
constexpr int SCAN_BLOCK_SIZE = 64;

/// blocks of `blockSize` needed for `size` values; the last one may be partial
constexpr int numBlocksFor(const int size, const int blockSize) { return (size + blockSize - 1) / blockSize; }

struct SumBlocksKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, int* __restrict sums, const int* __restrict values, const int size,
                                  const int numBlocks) const {
        const auto block = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);
        if (block >= numBlocks) return;

        const auto begin = block * SCAN_BLOCK_SIZE;
        const auto end   = begin + SCAN_BLOCK_SIZE < size ? begin + SCAN_BLOCK_SIZE : size;
        int sum          = 0;
        for (int i = begin; i < end; ++i) sum += values[i];
        sums[block] = sum;
    }
};

struct ScanBlocksKernel {
    /// @param blockStarts the scanned sums of the blocks; nullptr: there is only one block, starting at 0
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, int* __restrict values, const int* __restrict blockStarts, const int size,
                                  const int numBlocks) const {
        const auto block = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);
        if (block >= numBlocks) return;

        const auto begin = block * SCAN_BLOCK_SIZE;
        const auto end   = begin + SCAN_BLOCK_SIZE < size ? begin + SCAN_BLOCK_SIZE : size;
        int sum          = blockStarts ? blockStarts[block] : 0;
        for (int i = begin; i < end; ++i) {
            const auto value = values[i];
            values[i]        = sum;
            sum += value;
        }
    }
};

/// scans buffers in place. Owns the buffers for the sums, which are reused
template <typename Acc>
class ExclusiveScan {
  public:
    ExclusiveScan(TraceQueue<Acc> q, alpaka::Dev<Acc> devAcc) : q(std::move(q)), devAcc(std::move(devAcc)) {}

    /// replaces each of the `size` values by the sum of all values before it
    void scan(int* const values, const int size) {
        if (size > 0) scanLevel(values, size, 0);
    }

  private:
    void scanLevel(int* const values, const int size, const size_t level) {
        const auto numBlocks = numBlocksFor(size, SCAN_BLOCK_SIZE);

        const int* blockStarts = nullptr;
        if (numBlocks > 1) {
            if (level == d_sums.size()) d_sums.emplace_back();
            allocOptBuf(q, d_sums[level], numBlocks);
            auto* const sums = alpaka::getPtrNative(*d_sums[level]);

            execWithValidWorkDiv<Acc>(devAcc, q, numBlocks, SumBlocksKernel{}, sums, static_cast<const int*>(values), size, numBlocks);
            scanLevel(sums, numBlocks, level + 1);
            blockStarts = sums;
        }

        execWithValidWorkDiv<Acc>(devAcc, q, numBlocks, ScanBlocksKernel{}, values, blockStarts, size, numBlocks);
    }

    TraceQueue<Acc> q;
    alpaka::Dev<Acc> devAcc;

    std::deque<OptBuf<Acc, int>> d_sums;  ///< one per level; a deque, because its elements stay in place when it grows
};

}  // namespace rayx::detail
