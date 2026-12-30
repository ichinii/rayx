/**
 *  @file
 *  @brief Rotation into the frame of a cubic surface.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>

namespace rayx::detail::kernel {

/// a point or direction of the element's frame, in the frame a cubic's coefficients are given in: the two differ by a turn about
/// x by `psi` [rad]. With -psi it is the way back
ALPAKA_FN_ACC glm::dvec3 rotateIntoCubic(const glm::dvec3& __restrict v, double psi);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline glm::dvec3 rotateIntoCubic(const glm::dvec3& __restrict v, const double psi) {
    const double c = glm::cos(psi);
    const double s = glm::sin(psi);
    return glm::dvec3(v.x, v.y * c - v.z * s, v.z * c + v.y * s);
}

}  // namespace rayx::detail::kernel
