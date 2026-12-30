/**
 *  @file
 *  @brief Dynamical X-ray diffraction at a crystal, after Batterman & Cole (1964).
 *
 *  The complex square roots are qualified as complex::sqrt on purpose. Unqualified, argument
 *  dependent lookup finds alpaka's own sqrt for alpaka::Complex, which is declared host-device but
 *  calls std::sqrt(std::complex) -- a host-only libm call that compiles in the device pass and is
 *  silently wrong there.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <cmath>

#include "rayx/detail/Tracer/Kernel/Complex.h"
#include "rayx/detail/Tracer/Kernel/Constants.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"

namespace rayx::detail::kernel {

/**
 *  The unit normal of the diffracting lattice planes at a point of the surface with the normal `normal`: turned against it by
 *  `offsetAngle`, so that the planes rise along local +z. The surface's normal points to the side the ray comes from, but the
 *  planes do not turn with the ray, hence the sign.
 */
ALPAKA_FN_ACC
inline glm::dvec3 getLatticeNormal(const glm::dvec3& __restrict normal, const double offsetAngle) {
    if (offsetAngle == 0) return normal;
    const auto alongZ = glm::normalize(glm::dvec3(0, 0, 1) - normal.z * normal);
    const double side = normal.y < 0 ? -1.0 : 1.0;
    return glm::cos(offsetAngle) * normal - side * glm::sin(offsetAngle) * alongZ;
}

/**
 *  The direction a ray leaves a crystal in, into `out`. The lattice adds its reciprocal vector H, of length wavelength / d along
 *  `latticeNormal` in units of the wave number. The surface conserves the component of the wave vector along itself, and the
 *  one along the normal follows from the wavelength. Without an offset angle this is the reflection at the surface.
 *  Returns false if no such wave leaves the crystal.
 */
ALPAKA_FN_ACC
inline bool getDiffractedDirection(const glm::dvec3& __restrict in, const glm::dvec3& __restrict normal, const glm::dvec3& __restrict latticeNormal,
                                   const double wavelength, const double dSpacing2, glm::dvec3& __restrict out) {
    const double inNormal = glm::dot(in, normal);
    const auto alongIn    = in - inNormal * normal;
    const auto H          = 2 * wavelength / dSpacing2 * latticeNormal;
    const auto alongH     = H - glm::dot(H, normal) * normal;

    const double outNormal2 = inNormal * inNormal - 2 * glm::dot(alongIn, alongH) - glm::dot(alongH, alongH);
    if (!(outNormal2 > 0)) return false;
    out = alongIn + alongH + glm::sqrt(outNormal2) * normal;
    return true;
}

/// the grazing angle of a ray to planes with the unit normal `normal` [rad], positive if the ray comes from the normal's side
ALPAKA_FN_ACC
inline double getTheta(const glm::dvec3& __restrict rayDirection, const glm::dvec3& __restrict normal) {
    return glm::asin(glm::clamp(-glm::dot(rayDirection, normal), -1.0, 1.0));
}

/// @brief Computes the bragg angle
/// @param energy photonenergy of the ray
/// @param d lattice spacing*2
/// @param order Diffraction order
/// @return the bragg angle theta (rad)
ALPAKA_FN_ACC
inline double getBraggAngle(double energy, double dSpacing2) {
    int order           = 1;
    double wavelength   = energyToWaveLength(energy);
    double theta_factor = (order * wavelength) / dSpacing2;

    // Check for physical validity
    if (theta_factor > 1.0) {
        return -1.0;  // No reflection possible
    }

    double theta = asin(theta_factor);  // In radians
    return theta;
}

/// @brief Computes the asymmetry factor b from the Bragg angle and surface tilt angle
/// @param braggAngle Bragg angle θ_B (in radians)
/// @param alpha Tilt between surface and diffraction planes α (in radians) (offset Angle)
/// @return Asymmetry factor b (dimensionless)
ALPAKA_FN_ACC
inline double getAsymmetryFactor(double braggAngle, double alpha) {
    double numerator   = complex::sin(braggAngle - alpha);
    double denominator = complex::sin(braggAngle + alpha);

    if (denominator == 0.0) return 0.0;  // avoid division by zero

    return numerator / denominator;
}

/// @brief Computes the diffraction prefactor Γ used in dynamical X-ray diffraction theory.
/// Defined in Batterman & Cole (1964), p. 685.
/// @param wavelength X-ray wavelength (in nm)
/// @param unitCellVolume Unit cell volume (in nm³)
/// @return Diffraction prefactor Γ
ALPAKA_FN_ACC
inline double getDiffractionPrefactor(double wavelength, double unitCellVolume) {
    // Avoid division by zero
    if (wavelength <= 0.0 || unitCellVolume <= 0.0) { return 0.0; }
    double result = (ELECTRON_RADIUS * wavelength * wavelength) / PI / unitCellVolume;
    return result;
}

/// @brief Computes the normalized angular deviation parameter η (Eta) for dynamical X-ray diffraction.
///
///        This implementation follows Equation (32) from
///        Batterman & Cole (1964), p. 690
///
/// @param theta                Angle of incidence relative to the crystal surface (radians)
/// @param bragg                Bragg angle (radians)
/// @param asymmetry            Asymmetry factor
/// @param structureFactorReFH Real part of structure factor
/// @param structureFactorImFH Imaginary part of structure factor
/// @param structureFactorReFHC Real part of structure factor
/// @param structureFactorImFHC Imaginary part of structure factor
/// @param structureFactorReF0 Real part of structure factor
/// @param structureFactorImF0 Imaginary part of structure factor
/// @param polFactor            Polarization factor
/// @param gamma                Diffraction prefactor
/// @return                     Complex η parameter
ALPAKA_FN_ACC
inline complex::Complex computeEta(double theta, double bragg, double asymmetry, double structureFactorReFH, double structureFactorImFH,
                                   double structureFactorReFHC, double structureFactorImFHC, double structureFactorReF0, double structureFactorImF0,
                                   double polFactor, double gamma) {
    // Calculate numerator terms
    complex::Complex top_term1 = asymmetry * (theta - bragg) * sin(2.0 * theta);
    complex::Complex top_term2 = 0.5 * gamma * complex::Complex(structureFactorReF0, structureFactorImF0) * (1.0 - asymmetry);
    complex::Complex top       = top_term1 + top_term2;

    // Calculate denominator terms
    double bottom_term1 = gamma * polFactor;
    double bottom_term2 = sqrt(fabs(asymmetry));
    complex::Complex FH(structureFactorReFH, structureFactorImFH);
    complex::Complex FHC(structureFactorReFHC, structureFactorImFHC);
    complex::Complex bottom_term3 = complex::sqrt(FH * FHC);

    complex::Complex bottom = bottom_term1 * bottom_term2 * bottom_term3;

    // Final eta calculation
    complex::Complex eta = top / bottom;
    return eta;
}

/// @brief Computes the reflection coefficient R based on eta
/// This function is based on Equation (103) from
/// Batterman & Cole (1964), p. 706,
///
/// @param eta                          Complex deviation parameter
/// @param structureFactorReFH          Real part of structure factor
/// @param structureFactorImFH          Imaginary part of structure factor
/// @param structureFactorReFHC         Real part of structure factor
/// @param structureFactorImFHC         Imaginary part of structure factor
/// @return                             Complex reflection coefficient R
ALPAKA_FN_ACC
inline complex::Complex computeR(complex::Complex eta, double structureFactorReFH, double structureFactorImFH, double structureFactorReFHC,
                                 double structureFactorImFHC) {
    complex::Complex one(1.0, 0.0);
    complex::Complex FH(structureFactorReFH, structureFactorImFH);
    complex::Complex FHC(structureFactorReFHC, structureFactorImFHC);

    if (complex::real(eta) > 0.0) {
        return (eta - complex::sqrt(eta * eta - one)) * complex::sqrt(FH / FHC);
    } else {
        return (eta + complex::sqrt(eta * eta - one)) * complex::sqrt(FH / FHC);
    }
}

}  // namespace rayx::detail::kernel
