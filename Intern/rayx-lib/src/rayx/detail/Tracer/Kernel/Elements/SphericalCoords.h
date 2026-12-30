/**
 *  @file
 *  @brief Direction to spherical angles and back.
 *
 *  Consider https://en.wikipedia.org/wiki/Spherical_coordinate_system, but with the radius fixed at
 *  r = 1, since we only care to express direction and not distance.
 *
 *  The definitions of phi and psi might differ from their definitions elsewhere, because we
 *  exchanged y with z while fixing XZ as the primary plane in the kernel.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>

namespace rayx::detail::kernel {

ALPAKA_FN_ACC void sphericalCoordsToDirection(double phi, double psi, glm::dvec3& out_direction);
ALPAKA_FN_ACC void directionToSphericalCoords(glm::dvec3 direction, double& out_phi, double& out_psi);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline void sphericalCoordsToDirection(const double phi, const double psi, glm::dvec3& out_direction) {
    const double cos_psi = glm::cos(psi);
    const double cos_phi = glm::cos(phi);
    const double sin_psi = glm::sin(psi);
    const double sin_phi = glm::sin(phi);

    out_direction = glm::dvec3(cos_psi * sin_phi, cos_psi * cos_phi, -sin_psi);
}

ALPAKA_FN_ACC inline void directionToSphericalCoords(const glm::dvec3 direction, double& out_phi, double& out_psi) {
    out_psi = -glm::asin(direction.z);
    out_phi = glm::atan(direction.x, direction.y);
}

}  // namespace rayx::detail::kernel
