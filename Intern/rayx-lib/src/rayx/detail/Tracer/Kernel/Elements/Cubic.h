/**
 *  @file
 *  @brief Rotation into the frame of a cubic surface.
 *
 *  TODO: document what alpha means and why the x component is dropped. Taken from RAY-UI.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>

namespace rayx::detail::kernel {

ALPAKA_FN_ACC glm::dvec3 cubicPosition(const glm::dvec3& __restrict rayPosition, double alpha);

ALPAKA_FN_ACC glm::dvec3 cubicDirection(const glm::dvec3& __restrict rayDirection, double alpha);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

// rotates for the cubic collision by angle alpha (taken from RAY-UI)
ALPAKA_FN_ACC inline glm::dvec3 cubicPosition(const glm::dvec3& __restrict rayPosition, const double alpha) {
    const double yy = rayPosition[1];
    const double y  = yy * glm::cos(alpha) - rayPosition[2] * glm::sin(alpha);
    const double z  = rayPosition[2] * glm::cos(alpha) + yy * glm::sin(alpha);

    return glm::dvec3(0, y, z);
}

// rotates for the cubic collision by angle alpha (taken from RAY-UI)
ALPAKA_FN_ACC inline glm::dvec3 cubicDirection(const glm::dvec3& __restrict rayDirection, const double alpha) {
    const double am = rayDirection[1];
    const double dy = rayDirection[1] * glm::cos(alpha) - rayDirection[2] * glm::sin(alpha);
    const double dz = rayDirection[2] * glm::cos(alpha) + am * glm::sin(alpha);

    return glm::dvec3(0, dy, dz);
}

}  // namespace rayx::detail::kernel
