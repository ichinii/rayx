/**
 *  @file
 *  @brief Building blocks shared by the sources.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>

namespace rayx::detail::kernel {

/// path_event_id of a freshly generated ray, whose state is its emitted event, event 0
inline constexpr int SOURCE_PATH_EVENT_ID = 0;

/**
 *  The frame of a ray that leaves at horizontal angle `phi` and vertical angle `psi` away from the main ray (0, 0, 1),
 *  as the columns right, up, forward. Forward is the ray's direction; right is the direction phi grows in, up the one
 *  psi shrinks in, so phi = psi = 0 gives exactly x, y, z. A local electric field is given in this frame: its first
 *  component is horizontal, its second vertical, as seen from the ray.
 *
 *  This is the convention the sources have always used for the direction; SphericalCoords in Kernel/Elements swaps y
 *  and z relative to it, so it must not be used here.
 */
ALPAKA_FN_ACC glm::dmat3 frameFromAngles(double phi, double psi);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline glm::dmat3 frameFromAngles(const double phi, const double psi) {
    const double sinPhi = glm::sin(phi), cosPhi = glm::cos(phi);
    const double sinPsi = glm::sin(psi), cosPsi = glm::cos(psi);

    const auto right   = glm::dvec3(cosPhi, 0.0, -sinPhi);
    const auto up      = glm::dvec3(sinPsi * sinPhi, cosPsi, sinPsi * cosPhi);
    const auto forward = glm::dvec3(cosPsi * sinPhi, -sinPsi, cosPsi * cosPhi);
    return glm::dmat3(right, up, forward);
}

}  // namespace rayx::detail::kernel
