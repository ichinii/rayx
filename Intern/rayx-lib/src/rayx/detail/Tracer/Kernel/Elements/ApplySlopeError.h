/**
 *  @file
 *  @brief Perturbing a surface normal by its slope error.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <cmath>
#include <glm/glm.hpp>

#include "rayx/detail/Tracer/Kernel/Constants.h"
#include "rayx/detail/Tracer/Kernel/Rng.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

/**
 *  Turns the normal vector through x_rad and z_rad.
 *  @param normal the normal vector
 *  @param x_rad angle in rad for the x axis
 *  @param z_rad angle in rad for the z axis
 *  @return the modified normal vector
 */
ALPAKA_FN_ACC glm::dvec3 normalCartesian(glm::dvec3 normal, double x_rad, double z_rad);

/**
 *  Turns the normal vector through x_rad and z_rad, in cylindrical coordinates.
 *  @param normal the normal vector
 *  @param x_rad angle in rad for the x axis
 *  @param z_rad angle in rad for the z axis
 *  @return the modified normal vector
 */
ALPAKA_FN_ACC glm::dvec3 normalCylindrical(glm::dvec3 normal, double x_rad, double z_rad);

/// how the slope error perturbs the normal. Cylindrical is only relevant for an ellipsoid.
enum class SlopeErrorOrientation {
    Cartesian   = 0,
    Cylindrical = 1,
};

/**
 *  Adds slope error to the normal.
 *
 *  @return a new normal if there is a slope error in either direction, the unmodified normal
 *          otherwise.
 */
ALPAKA_FN_ACC glm::dvec3 applySlopeError(glm::dvec3 normal, const model_core::SlopeError& __restrict error, SlopeErrorOrientation orientation,
                                         Rng& __restrict rng);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline double deg2rad(const double degree) { return PI * degree / 180; }

ALPAKA_FN_ACC inline glm::dvec3 normalCartesian(glm::dvec3 normal, const double x_rad, const double z_rad) {
    const double FX = normal[0];
    const double FY = normal[1];
    const double FZ = normal[2];

    const double cosx = glm::cos(x_rad);
    const double sinx = glm::sin(x_rad);
    const double cosz = glm::cos(z_rad);
    const double sinz = glm::sin(z_rad);

    // put in matrix mult?
    const double FY2 = FY * cosz + FZ * sinz;
    normal[0]        = FX * cosx + FY2 * sinx;
    normal[1]        = FY2 * cosx - FX * sinx;
    normal[2]        = FZ * cosz - FY * sinz;

    return normal;
}

ALPAKA_FN_ACC inline glm::dvec3 normalCylindrical(glm::dvec3 normal, const double x_rad, const double z_rad) {
    const double normFXFY   = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1]);
    const double arcTanFXFY = glm::atan(normal[1], normal[0]);
    const double sinz       = glm::sin(z_rad);
    const double cosz       = glm::cos(z_rad);

    normal[0] = glm::cos(x_rad + arcTanFXFY) * (normFXFY * cosz + normal[2] * sinz);
    normal[1] = glm::sin(x_rad + arcTanFXFY) * (normFXFY * cosz + normal[2] * sinz);
    normal[2] = normal[2] * cosz - normFXFY * sinz;

    return normal;
}

ALPAKA_FN_ACC inline glm::dvec3 applySlopeError(glm::dvec3 normal, const model_core::SlopeError& __restrict error,
                                                const SlopeErrorOrientation orientation, Rng& __restrict rng) {
    const double slopeX = error.saggitalRms;
    const double slopeZ = error.meridionalRms;

    // only calculate the random number if at least one slope error is not 0, since the calculation
    // is costly (sin, cos, log involved)
    if (slopeX != 0 || slopeZ != 0) {
        const double random_values[2] = {rng.nextDoubleNormal(0, slopeX), rng.nextDoubleNormal(0, slopeZ)};

        // the values are already normal distributed around 0 with sigma = slope, so there is no
        // scaling left to do here. they are given in arcseconds.
        const double x_rad = deg2rad(random_values[0] / 3600.0);
        const double z_rad = deg2rad(random_values[1] / 3600.0);

        switch (orientation) {
            case SlopeErrorOrientation::Cartesian:
                normal = normalCartesian(normal, x_rad, z_rad);
                break;
            case SlopeErrorOrientation::Cylindrical:
                normal = normalCylindrical(normal, x_rad, z_rad);
                break;
        }
    }

    return normal;
}

}  // namespace rayx::detail::kernel
