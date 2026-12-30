/**
 *  @file
 *  @brief Fast approximations of elementary functions.
 */

#pragma once

#include <alpaka/core/Common.hpp>

namespace rayx::detail::kernel {

/**
 *  `a` raised to the integer power `b`, by repeated multiplication.
 *
 *  NOTE: a negative `b` returns 1. Nothing passes one.
 */
ALPAKA_FN_ACC double dpow(double a, int b);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline double dpow(const double a, const int b) {
    double res = 1;
    for (int i = 1; i <= b; i++) { res *= a; }
    return res;
}

}  // namespace rayx::detail::kernel
