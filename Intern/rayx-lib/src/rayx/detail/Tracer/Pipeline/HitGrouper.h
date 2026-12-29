/**
 *  @file
 *  @brief Deciding where the event of each hit goes: grouped by element, without gaps.
 *
 *  A counting sort with the element's group as the key, without atomics. The rays are cut into blocks, one thread per
 *  block, and every block has its own counter per group:
 *
 *  1. each thread counts the hits of its block, per group
 *  2. the counters are scanned, ordered by group, then by block. Each then holds the first slot of its block's hits
 *  3. each thread goes through its block again and enters every ray at its counter, counting it up
 *
 *  The result names, for each slot of the new state, the slot its ray is in now. That way shading launches exactly one
 *  thread per hit. The rays of a group keep their order.
 */

#pragma once

#include <alpaka/alpaka.hpp>
#include <utility>
#include <vector>

#include "rayx/detail/Tracer/Kernel/Elements/Bounce.h"
#include "rayx/detail/Tracer/Pipeline/Device.h"
#include "rayx/detail/Tracer/Pipeline/ExclusiveScan.h"

namespace rayx::detail {

/// rays per block, i.e. handled by one thread
constexpr int GROUP_BLOCK_SIZE = 64;

struct CountHitsKernel {
    /// @param counters numGroups rows of numBlocks counters each
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, int* __restrict counters, const int* __restrict hitElements,
                                  const int* __restrict elementGroups, const int numGroups, const int numRays, const int numBlocks) const {
        const auto block = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);
        if (block >= numBlocks) return;

        for (int group = 0; group < numGroups; ++group) counters[group * numBlocks + block] = 0;

        const auto begin = block * GROUP_BLOCK_SIZE;
        const auto end   = begin + GROUP_BLOCK_SIZE < numRays ? begin + GROUP_BLOCK_SIZE : numRays;
        for (int i = begin; i < end; ++i)
            if (hitElements[i] != NO_ELEMENT) ++counters[elementGroups[hitElements[i]] * numBlocks + block];
    }
};

struct GatherGroupStartsKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, int* __restrict groupStarts, const int* __restrict counters, const int numBlocks,
                                  const int n) const {
        const auto gid = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);
        if (gid < n) groupStarts[gid] = counters[gid * numBlocks];
    }
};

struct EnterSourceSlotsKernel {
    template <typename Acc>
    ALPAKA_FN_ACC void operator()(const Acc& __restrict acc, int* __restrict sourceSlots, int* __restrict counters, const int* __restrict hitElements,
                                  const int* __restrict elementGroups, const int numRays, const int numBlocks) const {
        const auto block = static_cast<int>(alpaka::getIdx<alpaka::Grid, alpaka::Threads>(acc)[0]);
        if (block >= numBlocks) return;

        const auto begin = block * GROUP_BLOCK_SIZE;
        const auto end   = begin + GROUP_BLOCK_SIZE < numRays ? begin + GROUP_BLOCK_SIZE : numRays;
        for (int i = begin; i < end; ++i)
            if (hitElements[i] != NO_ELEMENT) sourceSlots[counters[elementGroups[hitElements[i]] * numBlocks + block]++] = i;
    }
};

template <typename Acc>
class HitGrouper {
  public:
    HitGrouper(TraceQueue<Acc> q, alpaka::DevCpu devHost, alpaka::Dev<Acc> devAcc)
        : q(q), devHost(std::move(devHost)), devAcc(devAcc), exclusiveScan(std::move(q), devAcc), groupStartsArrived(devAcc) {}

    /**
     *  Enqueues the grouping. The host need not wait for it, unless it wants to know the size of the groups.
     *
     *  @param hitElements the element each ray hits, or NO_ELEMENT
     *  @return on the device: for each hit, ordered by group, the slot of its ray. Valid for what is enqueued before the
     *          next call
     */
    const int* start(const int* const hitElements, const int numRays, const int* const elementGroups, const int numGroups) {
        const auto numBlocks   = numBlocksFor(numRays, GROUP_BLOCK_SIZE);
        const auto numCounters = numGroups * numBlocks;

        // one more than there are counters: scanned, it holds the number of hits
        allocOptBuf(q, d_counters, numCounters + 1);
        auto* const counters = alpaka::getPtrNative(*d_counters);
        execWithValidWorkDiv<Acc>(devAcc, q, numBlocks, CountHitsKernel{}, counters, hitElements, elementGroups, numGroups, numRays, numBlocks);
        auto totalView = alpaka::createView(devAcc, counters + numCounters, 1);
        alpaka::memset(q, totalView, 0, 1);
        exclusiveScan.scan(counters, numCounters + 1);

        allocOptBuf(q, d_groupStarts, numGroups + 1);
        auto* const groupStarts = alpaka::getPtrNative(*d_groupStarts);
        execWithValidWorkDiv<Acc>(devAcc, q, numGroups + 1, GatherGroupStartsKernel{}, groupStarts, static_cast<const int*>(counters), numBlocks,
                                  numGroups + 1);
        h_groupStarts.resize(numGroups + 1);
        alpaka::memcpy(q, alpaka::createView(devHost, h_groupStarts.data(), numGroups + 1), alpaka::createView(devAcc, groupStarts, numGroups + 1));
        alpaka::enqueue(q, groupStartsArrived);

        allocOptBuf(q, d_sourceSlots, numRays);
        auto* const sourceSlots = alpaka::getPtrNative(*d_sourceSlots);
        execWithValidWorkDiv<Acc>(devAcc, q, numBlocks, EnterSourceSlotsKernel{}, sourceSlots, counters, hitElements, elementGroups, numRays,
                                  numBlocks);
        return sourceSlots;
    }

    /// waits for the sizes of the groups last started. Group g is [groupStarts[g], groupStarts[g + 1]), the last entry the
    /// number of hits. Valid until the next start()
    const std::vector<int>& waitForGroupStarts() {
        alpaka::wait(groupStartsArrived);
        return h_groupStarts;
    }

  private:
    TraceQueue<Acc> q;
    alpaka::DevCpu devHost;
    alpaka::Dev<Acc> devAcc;
    ExclusiveScan<Acc> exclusiveScan;
    TraceEvent<Acc> groupStartsArrived;

    OptBuf<Acc, int> d_counters;
    OptBuf<Acc, int> d_groupStarts;
    OptBuf<Acc, int> d_sourceSlots;
    std::vector<int> h_groupStarts;
};

}  // namespace rayx::detail
