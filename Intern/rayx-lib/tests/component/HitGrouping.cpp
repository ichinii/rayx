/**
 *  @file
 *  @brief The device's exclusive scan, and grouping rays by the element they hit.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <alpaka/alpaka.hpp>
#include <memory>
#include <numeric>
#include <random>
#include <stdexcept>
#include <vector>

#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/Pipeline/ExclusiveScan.h"
#include "rayx/detail/Tracer/Pipeline/HitGrouper.h"
#include "support/Backends.h"

using namespace rayx;
using namespace rayx::test;

namespace {

struct Grouped {
    std::vector<int> sourceSlots;
    std::vector<int> groupStarts;
};

/// reached through a virtual call for the reason given in support/DeviceRun.h
struct Runner {
    virtual ~Runner()                                                                                 = default;
    virtual std::vector<int> scan(std::vector<int> values)                                            = 0;
    virtual Grouped group(const std::vector<int>& hitElements, const std::vector<int>& elementGroups) = 0;
};

template <typename AccTag>
struct RunnerOnTag : Runner {
    using Acc = alpaka::TagToAcc<AccTag, alpaka::DimInt<1>, int32_t>;

    auto upload(const std::vector<int>& values) {
        const auto n = static_cast<int>(values.size());
        auto buf     = alpaka::allocBuf<int, int32_t>(devAcc, std::max(n, 1));
        if (n > 0) alpaka::memcpy(q, buf, alpaka::createView(devHost, values.data(), n), n);
        return buf;
    }

    std::vector<int> download(const int* const values, const int n) {
        std::vector<int> result(static_cast<size_t>(n));
        if (n > 0) alpaka::memcpy(q, alpaka::createView(devHost, result.data(), n), alpaka::createView(devAcc, values, n));
        alpaka::wait(q);
        return result;
    }

    std::vector<int> scan(std::vector<int> values) override {
        const auto n = static_cast<int>(values.size());
        auto buf     = upload(values);
        exclusiveScan.scan(alpaka::getPtrNative(buf), n);
        return download(alpaka::getPtrNative(buf), n);
    }

    Grouped group(const std::vector<int>& hitElements, const std::vector<int>& elementGroups) override {
        const auto elements     = upload(hitElements);
        const auto groups       = upload(elementGroups);
        const auto* const slots = hitGrouper.start(alpaka::getPtrNative(elements), static_cast<int>(hitElements.size()), alpaka::getPtrNative(groups),
                                                   static_cast<int>(elementGroups.size()));
        const auto groupStarts  = hitGrouper.waitForGroupStarts();
        return Grouped{.sourceSlots = download(slots, groupStarts.back()), .groupStarts = groupStarts};
    }

    alpaka::DevCpu devHost  = alpaka::getDevByIdx(alpaka::PlatformCpu{}, 0);
    alpaka::Dev<Acc> devAcc = alpaka::getDevByIdx(alpaka::Platform<Acc>{}, 0);
    rayx::detail::TraceQueue<Acc> q{devAcc};
    rayx::detail::ExclusiveScan<Acc> exclusiveScan{q, devAcc};
    rayx::detail::HitGrouper<Acc> hitGrouper{q, devHost, devAcc};
};

std::unique_ptr<Runner> makeRunner(const DeviceType device) {
#define X(TYPE, TAG) \
    if (device == TYPE) return std::make_unique<RunnerOnTag<TAG>>();
    RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X
    throw std::invalid_argument("this build has no such backend");
}

}  // namespace

class Component_HitGrouping : public testing::TestWithParam<DeviceType> {};

/**
 *  The scan of any sequence is what std::exclusive_scan makes of it. The sizes lie around the powers of the block size, 64,
 *  where the number of levels changes. One runner for all of them, larger ones first and last, so that buffers are reused.
 */
TEST_P(Component_HitGrouping, ScanEqualsStdExclusiveScan) {
    std::mt19937 rng(1);
    const auto runner = makeRunner(GetParam());
    for (const int size : {5000, 0, 1, 2, 63, 64, 65, 127, 128, 129, 4095, 4096, 4097, 262144, 262145, 300000}) {
        std::vector<int> values(size), expected(size);
        for (auto& v : values) v = static_cast<int>(rng() % 65);
        std::exclusive_scan(values.begin(), values.end(), expected.begin(), 0);
        EXPECT_EQ(runner->scan(values), expected) << "size " << size;
    }
}

/**
 *  Grouping is a stable sort of the slots by the group of the element hit, without the slots that hit none; the starts are
 *  the bounds of the groups. Coherent rays (long runs of one element), incoherent ones, no hit at all, and only hits.
 */
TEST_P(Component_HitGrouping, GroupsAreAStableSortByElement) {
    std::mt19937 rng(2);
    const auto runner = makeRunner(GetParam());
    for (const int numElements : {1, 2, 7, 300})
        for (const int numRays : {1, 64, 65, 1000, 20000})
            for (const int runLength : {1, 50, 100000})
                for (const int missPercent : {0, 30, 100}) {
                    std::vector<int> elementGroups(numElements);
                    std::iota(elementGroups.begin(), elementGroups.end(), 0);
                    std::shuffle(elementGroups.begin(), elementGroups.end(), rng);

                    std::vector<int> hitElements(numRays);
                    int element = 0;
                    for (int i = 0; i < numRays; ++i) {
                        if (i % runLength == 0) element = static_cast<int>(rng() % numElements);
                        hitElements[i] = static_cast<int>(rng() % 100) < missPercent ? rayx::detail::NO_ELEMENT : element;
                    }

                    std::vector<int> slots, starts(numElements + 1, 0);
                    for (int i = 0; i < numRays; ++i)
                        if (hitElements[i] != rayx::detail::NO_ELEMENT) slots.push_back(i);
                    const auto groupOf = [&](const int slot) { return elementGroups[hitElements[slot]]; };
                    std::stable_sort(slots.begin(), slots.end(), [&](const int a, const int b) { return groupOf(a) < groupOf(b); });
                    for (const int slot : slots) ++starts[groupOf(slot) + 1];
                    std::partial_sum(starts.begin(), starts.end(), starts.begin());

                    const auto grouped = runner->group(hitElements, elementGroups);
                    ASSERT_EQ(grouped.groupStarts, starts) << numElements << " elements, " << numRays << " rays, runs of " << runLength;
                    ASSERT_EQ(grouped.sourceSlots, slots) << numElements << " elements, " << numRays << " rays, runs of " << runLength;
                }
}

INSTANTIATE_TEST_SUITE_P(, Component_HitGrouping, testing::ValuesIn(backends()), backendName);
