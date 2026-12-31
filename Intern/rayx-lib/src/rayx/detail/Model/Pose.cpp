#include "rayx/detail/Model/Pose.h"

#include <cmath>

#include "rayx/detail/Io/Error.h"

namespace rayx::model_api {

glm::dmat4 toTransform(const Pose& pose) {
    const double sr = std::sin(pose.roll), cr = std::cos(pose.roll);
    const double sp = std::sin(pose.pitch), cp = std::cos(pose.pitch);
    const double sy = std::sin(pose.yaw), cy = std::cos(pose.yaw);

    // roll * yaw * pitch, by columns: where the axes x, y and z go
    glm::dmat4 m(1.0);
    m[0] = glm::dvec4(cr * cy, sr * cy, -sy, 0);
    m[1] = glm::dvec4(-sr * cp - cr * sy * sp, cr * cp - sr * sy * sp, -cy * sp, 0);
    m[2] = glm::dvec4(cr * sy * cp - sr * sp, sr * sy * cp + cr * sp, cy * cp, 0);
    m[3] = glm::dvec4(pose.position, 1);
    return m;
}

Pose toPose(const glm::dmat4& transform) {
    const auto r = glm::dmat3(transform);

    // a scale, a shear or a mirror image cannot be told by angles, and would get lost. NaN fails, too
    constexpr double tolerance = 1e-6;
    const auto gram            = glm::transpose(r) * r;
    bool rigid = glm::determinant(r) > 0 && transform[0][3] == 0 && transform[1][3] == 0 && transform[2][3] == 0 && transform[3][3] == 1;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) rigid = rigid && std::abs(gram[i][j] - (i == j ? 1 : 0)) < tolerance;
    if (!rigid) throw InvalidInputError() << "a transform that is no rigid motion, a rotation and a translation, has no pose";

    // Undoing the roll first gives a pitch that fits it, also at a yaw of 90 degrees, where the roll alone is lost in round-off
    const double roll = std::atan2(r[0][1], r[0][0]);
    const double s = std::sin(roll), c = std::cos(roll);
    // + 0.0: no -0
    return Pose{
        .position = glm::dvec3(transform[3]),
        .roll     = roll + 0.0,
        .pitch    = std::atan2(c * r[2][1] - s * r[2][0], c * r[1][1] - s * r[1][0]) + 0.0,
        .yaw      = std::atan2(-r[0][2], c * r[0][0] + s * r[0][1]) + 0.0,
    };
}

Pose toPose(const glm::dvec3& position, const glm::dquat& rotation) {
    if (!(std::abs(glm::length(rotation) - 1) < 1e-6))
        throw InvalidInputError() << "a quaternion must have the length 1 to be a rotation, but has " << glm::length(rotation);
    auto m = glm::mat4_cast(glm::normalize(rotation));
    m[3]   = glm::dvec4(position, 1);
    return toPose(m);
}

}  // namespace rayx::model_api
