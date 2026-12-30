/**
 *  @file
 *  @brief The kernel's counter based random number generator.
 *
 *  An Rng is nothing but a 64 bit counter. Every draw computes its number from the current counter value alone and
 *  then advances the counter, so the numbers a ray gets depend only on where its counter starts. That is what makes
 *  rays independent of each other, of the batch they are traced in, and of the order threads run in. The engine behind
 *  it is below, and nothing else uses it.
 *
 *  Usage, in a kernel:
 *
 *      // host: turn the user's seed into an offset once per trace, then pass it to the kernel
 *      const RngCtr seedOffset = Rng(userSeed).nextUInt64();
 *
 *      // device: one Rng per ray, owned by the ray from then on
 *      Rng rng(rayPathIndex, numRaysTotal, seedOffset);
 *      const double angle  = rng.nextDouble(-0.1, 0.1);     // uniform in [-0.1, 0.1)
 *      const double energy = rng.nextDoubleNormal(100, 2);  // normal, mean 100, stddev 2
 *      const int32_t bin   = rng.nextInt32(0, 9);           // one of 0, 1, ..., 9
 *
 *  A ray keeps its Rng for its whole life: it is stored with the ray (the rng_ctr attribute) and restored when the ray
 *  is loaded again, so the ray continues its stream where it left off. Never create a second Rng for the same ray, and
 *  never copy one; both would hand out the same numbers twice. That is why Rng is move only.
 *
 *  Ranges:
 *  - integers are inclusive, [min, max], so that the whole range of a type can be asked for
 *  - floating point is half-open, [min, max). It is a draw from [0, 1) scaled onto the range, and that scaling rounds:
 *    very rarely, when the drawn fraction is within a rounding step of 1, the result is exactly max. min == max always
 *    gives min. The bounds must be finite.
 *  - normals take a mean and a standard deviation, and optionally a window [min, max] to truncate to
 *
 *  Nothing has a bias: integer ranges reject the draws that would make them uneven, and truncated normals reject the
 *  draws outside their window instead of clamping them. A rejecting function therefore consumes a varying amount of
 *  counter. Every function is exact for arguments that meet its preconditions. The order of range bounds, and the mean
 *  lying in a truncated normal's window, are checked by a debug assertion; any other violated precondition, and every
 *  one in release builds, gives a meaningless result.
 *
 *  How much counter a call consumes, for orientation: one step per integer or uniform draw, plus one per rejected try
 *  of a ranged integer (rare); two per normal draw, and two per try of a truncated normal (about two tries at most on
 *  average). A ray's stretch of counter is 2^64 / numRaysTotal steps long, far more than any ray uses, so the streams
 *  of different rays never overlap in practice.
 *
 *  Backends need not agree on the numbers drawn for a seed. Integers and uniform floats come out bit identical, but
 *  normals go through exp, log and cos, which differ between backends in the last bits, so a normal draw agrees only to
 *  about machine precision. Rarely, when a value lies within a rounding step of a rejection boundary, one backend
 *  accepts a try that another rejects; that ray then consumes a different amount of counter, and its later numbers
 *  differ from those of the other backend.
 *
 *  TODO: investigate a device level rng instead of rolling our own -- check whether alpaka offers one we can use,
 *  possibly only after we upgrade alpaka. This may result in different rng engines on different backends, which we probably do not want.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <cstdint>
#include <glm/glm.hpp>
#include <type_traits>

#if defined(_MSC_VER)
#include <intrin.h>
#endif

// pull in RngCtr
#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/Constants.h"
#include "rayx/detail/Tracer/Kernel/Throw.h"

namespace rayx::detail {

static_assert(std::is_same_v<RngCtr, uint64_t>, "RngCtr must be uint64_t for the counter based rng to work");

struct Rng {
    /**
     *  Leaves the counter uninitialized. Only meant for storage that is assigned a real Rng before its first draw,
     *  such as the Ray that loadRay default constructs and then fills. Defaulted rather than user provided, so that it
     *  is callable on the device.
     */
    Rng() = default;

    /**
     *  Move only: a copy would draw the same numbers as the original. A move copies the counter as well, so a moved
     *  from Rng must not be drawn from anymore.
     */
    Rng(const Rng&)            = delete;
    Rng(Rng&&)                 = default;
    Rng& operator=(const Rng&) = delete;
    Rng& operator=(Rng&&)      = default;

    /**
     *  Draws from `counter` on. Use it to continue a stream whose counter was stored, or on the host to scramble a
     *  user's seed into a seed offset: Rng(userSeed).nextUInt64().
     */
    ALPAKA_FN_ACC explicit Rng(const RngCtr counter) noexcept : counter(counter) {}

    /**
     *  The Rng of the ray with index `rayPathIndex`, out of `numRaysTotal` rays in the whole trace. The counter range is
     *  split evenly among the rays, so each ray gets its own stretch of numbers, and `seedOffset` shifts all of them;
     *  the addition wraps modulo 2^64, which is intended.
     *
     *  `rayPathIndex` must be unique across all sources and batches, and `numRaysTotal` the same for every ray of the
     *  trace: then a ray's numbers do not depend on how the trace is split into batches.
     *
     *  Pass a scrambled seed as `seedOffset`, Rng(userSeed).nextUInt64(), not the user's seed itself: as a plain
     *  offset, seeds 42 and 43 would give the same numbers shifted by one step.
     *
     *  Preconditions: 0 <= rayPathIndex < numRaysTotal.
     */
    ALPAKA_FN_ACC explicit Rng(const int rayPathIndex, const int numRaysTotal, const RngCtr seedOffset) noexcept {
        const RngCtr MAX_UINT64 = ~(static_cast<RngCtr>(0));
        RngCtr workerCounterNum = MAX_UINT64 / static_cast<RngCtr>(numRaysTotal);
        counter                 = static_cast<RngCtr>(rayPathIndex) * workerCounterNum + seedOffset;
    }

    /**
     *  Integers. Without arguments, uniform over every value of the type. With arguments, uniform over [min, max],
     *  both ends included: nextInt32(0, 9) gives one of 0, 1, ..., 9.
     *
     *  Preconditions: min <= max.
     */
    ALPAKA_FN_ACC int32_t nextInt32();
    ALPAKA_FN_ACC int32_t nextInt32(int32_t min, int32_t max);
    ALPAKA_FN_ACC uint32_t nextUInt32();
    ALPAKA_FN_ACC uint32_t nextUInt32(uint32_t min, uint32_t max);
    ALPAKA_FN_ACC int64_t nextInt64();
    ALPAKA_FN_ACC int64_t nextInt64(int64_t min, int64_t max);
    ALPAKA_FN_ACC uint64_t nextUInt64();
    ALPAKA_FN_ACC uint64_t nextUInt64(uint64_t min, uint64_t max);

    /**
     *  Uniform floating point. Without arguments, in [0, 1): an evenly spaced grid of 2^24 (float) or 2^53 (double)
     *  steps, which includes 0 and never reaches 1. With arguments, that scaled onto [min, max), which very rarely
     *  rounds to exactly max (see the file doc); min == max gives min.
     *
     *  Preconditions: min <= max, both finite.
     */
    ALPAKA_FN_ACC float nextFloat();
    ALPAKA_FN_ACC float nextFloat(float min, float max);
    ALPAKA_FN_ACC double nextDouble();
    ALPAKA_FN_ACC double nextDouble(double min, double max);

    /**
     *  Normally distributed with `mean` and `stddev`, unbounded. A stddev of 0 gives the mean.
     *
     *  Preconditions: stddev >= 0, mean and stddev finite.
     */
    ALPAKA_FN_ACC float nextFloatNormal(float mean, float stddev);
    ALPAKA_FN_ACC double nextDoubleNormal(double mean, double stddev);

    /**
     *  Normally distributed with `mean` and `stddev`, truncated to [min, max], both ends included. Truncated means the
     *  bell curve with everything outside the window cut off and the rest rescaled; values outside are not moved onto
     *  the bounds.
     *
     *  The window need not be symmetric around the mean, and either bound may be infinite, e.g. [mean, inf) for the
     *  upper half. Every window costs about two tries at most on average, however narrow it is. A stddev of 0 gives the
     *  mean.
     *
     *  Preconditions: min <= mean <= max, stddev >= 0, mean and stddev finite. A window that does not hold the mean,
     *  i.e. one lying in a tail of the distribution, is not supported.
     */
    ALPAKA_FN_ACC float nextFloatNormal(float mean, float stddev, float min, float max);
    ALPAKA_FN_ACC double nextDoubleNormal(double mean, double stddev, double min, double max);

    /// where the next draw comes from. Public so that a ray can store it and continue its stream after it is loaded.
    RngCtr counter;
};

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////
// the engine
//////////////////////////////////////////////////////////////

/*
 * Title: "Squares: A Fast Counter-Based RNG"
 * Author: Bernard Widynski
 * Date: November 24, 2020
 * URL: https://arxiv.org/pdf/2004.06278.pdf
 *
 * TODO: switch to splitmix64 (the counter times an odd constant, then its finalizer). It is counter based as well, so
 * nothing about how rays get their streams changes, takes two 64 bit multiplies per number instead of about five --
 * which matters on gpus, that emulate 64 bit multiplies -- and is the better studied of the two. Changes every number
 * drawn for a given seed.
 */

inline constexpr RngCtr RNG_KEY = (RngCtr(0xc8e4fd15) << 32) | RngCtr(0x4ce32f6d);

/// the 64 bit number at `ctr`, which is advanced by one
ALPAKA_FN_ACC inline RngCtr squares64(RngCtr& ctr) {
    RngCtr x, y, z, t;
    y = x = ctr * RNG_KEY;
    z     = y + RNG_KEY;
    ctr++;

    x = x * x + y;
    x = (x >> 32) | (x << 32); /* round 1 */
    x = x * x + z;
    x = (x >> 32) | (x << 32); /* round 2 */
    x = x * x + y;
    x = (x >> 32) | (x << 32); /* round 3 */
    t = x = (x * x + z);
    x     = (x >> 32) | (x << 32); /* round 4 */
    return t ^ ((x * x + y) >> 32);
}

//////////////////////////////////////////////////////////////
// helpers
//////////////////////////////////////////////////////////////

/// the high half of the 128 bit product a * b; `lo` receives the low half
ALPAKA_FN_ACC inline uint64_t mulWide64(const uint64_t a, const uint64_t b, uint64_t& lo) {
    lo = a * b;
#if defined(__CUDA_ARCH__) || defined(__HIP_DEVICE_COMPILE__)
    return __umul64hi(a, b);
#elif defined(_MSC_VER)
    return __umulh(a, b);  // msvc has no 128 bit integer
#else
    __extension__ using UInt128 = unsigned __int128;  // a gcc and clang extension; __extension__ keeps -Wpedantic quiet
    return static_cast<uint64_t>((static_cast<UInt128>(a) * b) >> 64);
#endif
}

/// sqrt(2π): below this window width, in standard deviations, a uniform proposal accepts more often than a normal one
inline constexpr double UNIFORM_PROPOSAL_MAX_WIDTH = 2.5066282746310002;

//////////////////////////////////////////////////////////////
// integers
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline uint64_t Rng::nextUInt64() { return squares64(counter); }

// Lemire's multiply and shift: the high half of number * span is uniform once the few low halves that would favour some
// results are rejected. "Fast Random Integer Generation in an Interval", ACM TOMACS 29 (2019).
ALPAKA_FN_ACC inline uint64_t Rng::nextUInt64(const uint64_t min, const uint64_t max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "nextUInt64: min must not exceed max");
    const uint64_t span = max - min;
    if (span == ~uint64_t(0)) return nextUInt64();  // the whole range
    const uint64_t n = span + 1;

    uint64_t lo;
    uint64_t hi = mulWide64(nextUInt64(), n, lo);
    if (lo < n) {
        const uint64_t threshold = (uint64_t(0) - n) % n;
        while (lo < threshold) hi = mulWide64(nextUInt64(), n, lo);
    }
    return min + hi;
}

ALPAKA_FN_ACC inline uint32_t Rng::nextUInt32() { return static_cast<uint32_t>(nextUInt64() >> 32); }

ALPAKA_FN_ACC inline uint32_t Rng::nextUInt32(const uint32_t min, const uint32_t max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "nextUInt32: min must not exceed max");
    const uint32_t span = max - min;
    if (span == ~uint32_t(0)) return nextUInt32();  // the whole range
    const uint32_t n = span + 1;

    uint64_t m  = uint64_t(nextUInt32()) * n;
    uint32_t lo = static_cast<uint32_t>(m);
    if (lo < n) {
        const uint32_t threshold = (uint32_t(0) - n) % n;
        while (lo < threshold) {
            m  = uint64_t(nextUInt32()) * n;
            lo = static_cast<uint32_t>(m);
        }
    }
    return min + static_cast<uint32_t>(m >> 32);
}

// signed ranges are shifted into unsigned ones and back, in two's complement, which C++20 makes well defined
ALPAKA_FN_ACC inline int64_t Rng::nextInt64() { return static_cast<int64_t>(nextUInt64()); }

ALPAKA_FN_ACC inline int64_t Rng::nextInt64(const int64_t min, const int64_t max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "nextInt64: min must not exceed max");
    const uint64_t span = static_cast<uint64_t>(max) - static_cast<uint64_t>(min);
    return static_cast<int64_t>(static_cast<uint64_t>(min) + nextUInt64(0, span));
}

ALPAKA_FN_ACC inline int32_t Rng::nextInt32() { return static_cast<int32_t>(nextUInt32()); }

ALPAKA_FN_ACC inline int32_t Rng::nextInt32(const int32_t min, const int32_t max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "nextInt32: min must not exceed max");
    const uint32_t span = static_cast<uint32_t>(max) - static_cast<uint32_t>(min);
    return static_cast<int32_t>(static_cast<uint32_t>(min) + nextUInt32(0, span));
}

//////////////////////////////////////////////////////////////
// uniform floating point
//////////////////////////////////////////////////////////////

// the top bits of one number, scaled: exactly uniform on the grid, and never 1
ALPAKA_FN_ACC inline double Rng::nextDouble() { return static_cast<double>(nextUInt64() >> 11) * 0x1.0p-53; }

ALPAKA_FN_ACC inline float Rng::nextFloat() { return static_cast<float>(nextUInt64() >> 40) * 0x1.0p-24f; }

// [0, 1) scaled onto the range; the rounding of the scaling can, rarely, give exactly max (see Rng.h)
ALPAKA_FN_ACC inline double Rng::nextDouble(const double min, const double max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "nextDouble: min must not exceed max");
    return min + (max - min) * nextDouble();
}

ALPAKA_FN_ACC inline float Rng::nextFloat(const float min, const float max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "nextFloat: min must not exceed max");
    return min + (max - min) * nextFloat();
}

//////////////////////////////////////////////////////////////
// normal
//////////////////////////////////////////////////////////////

// Box-Muller. 1 - u lies in (0, 1], so the logarithm never sees 0
ALPAKA_FN_ACC inline double Rng::nextDoubleNormal(const double mean, const double stddev) {
    const double u1 = 1.0 - nextDouble();
    const double u2 = nextDouble();
    const double z  = glm::sqrt(-2.0 * glm::log(u1)) * glm::cos(2.0 * PI * u2);
    return mean + stddev * z;
}

/**
 *  By rejection from one of two proposals, each accepting at least ~49% of its draws (C. P. Robert, "Simulation of
 *  truncated normal variables", Statistics and Computing 5 (1995)). The window holds the mean, so it is
 *  - wide:   the full normal, kept if it lands in the window
 *  - narrow: uniform on the window, kept with probability exp(-z²/2)
 */
ALPAKA_FN_ACC inline double Rng::nextDoubleNormal(const double mean, const double stddev, const double min, const double max) {
    RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= mean && mean <= max, "nextDoubleNormal: mean must lie in [min, max]");
    if (!(stddev > 0.0)) return mean;  // all mass sits at the mean

    // the window in standard units
    const double a = (min - mean) / stddev;
    const double b = (max - mean) / stddev;

    double z;
    if (b - a >= UNIFORM_PROPOSAL_MAX_WIDTH) {
        do z = nextDoubleNormal(0.0, 1.0);
        while (!(a <= z && z <= b));
    } else {
        do z = nextDouble(a, b);
        while (!(nextDouble() < glm::exp(-0.5 * z * z)));  // nextDouble() < 1, so z = 0 is always kept
    }

    // scaling back can round past a bound by a step
    return glm::clamp(mean + stddev * z, min, max);
}

// computed in double: the window's float bounds are exact in double, and rounding to float cannot leave them
ALPAKA_FN_ACC inline float Rng::nextFloatNormal(const float mean, const float stddev) { return static_cast<float>(nextDoubleNormal(mean, stddev)); }

ALPAKA_FN_ACC inline float Rng::nextFloatNormal(const float mean, const float stddev, const float min, const float max) {
    return static_cast<float>(nextDoubleNormal(mean, stddev, min, max));
}

}  // namespace rayx::detail
