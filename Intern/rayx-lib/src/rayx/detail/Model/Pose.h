/**
 *  @file
 *  @brief Where something is and how it is turned, in numbers a user can read and change.
 */

#pragma once

#include <glm/glm.hpp>

#include "rayx/detail/BuildConfig.h"

namespace rayx::model_api {

/**
 *  A position and a rotation. The rotation is applied as pitch first, then yaw, then roll, each about an axis that stays fixed, not one
 *  that turns with the object. With the beam along z, pitch is the grazing angle of an element and roll the direction it deflects to:
 *  neither depends on the other, and yaw stays 0.
 *
 *  At a yaw of +-90 degrees, pitch and roll turn about the same axis, and many pairs of them mean the same.
 */
struct Pose {
    glm::dvec3 position = {0, 0, 0};  ///< [mm]
    double roll         = 0;          ///< about z, turning x to y [rad]
    double pitch        = 0;          ///< about x, turning z to y [rad]: positive lifts the beam, and is against the right hand rule
    double yaw          = 0;          ///< about y, turning z to x [rad]
};

/// the matrix that maps the frame at `pose` to the one the pose is given in
RAYX_API glm::dmat4 toTransform(const Pose& pose);

/// the pose with this transform: yaw within +-90 degrees, roll and pitch within +-180. Throws InvalidInputError if it is not a rigid motion
RAYX_API Pose toPose(const glm::dmat4& transform);

}  // namespace rayx::model_api
