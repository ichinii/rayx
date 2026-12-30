/**
 *  @file
 *  @brief Diffraction at slits and zone plates, sampled by rejection.
 */

#pragma once

#include <alpaka/core/Common.hpp>

namespace rayx::detail {
struct Rng;
}

namespace rayx::detail::kernel {

// Calculates the factorial of n: n!
ALPAKA_FN_ACC double fact(int n);

/// returns first bessel function of parameter v
ALPAKA_FN_ACC double bessel1(double v);

/**
 *  calculates the Bessel diffraction effects on circular slits and on circular zoneplates
 *  @param diameter diameter of the opening (mm)
 *  @param wl wavelength (nm)
 *  @param dx, dz changes of the direction's components in the plane of the opening
 *  @return results stored in dx, dz (inout)
 */
ALPAKA_FN_ACC void bessel_diff(double diameter, double wl, double& __restrict dx, double& __restrict dz, Rng& __restrict rng);

/**
 *  calculates fraunhofer diffraction effects on rectangular slits
 *  @param dim dimension (x or y) (mm)
 *  @param wl wavelength (nm)
 *  @param shift change of the direction's component along this dimension (inout)
 *  @return result stored in shift
 */
ALPAKA_FN_ACC void fraun_diff(double dim, double wl, double& __restrict shift, Rng& __restrict rng);

}  // namespace rayx::detail::kernel
