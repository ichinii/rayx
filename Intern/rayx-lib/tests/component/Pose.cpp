/**
 *  @file
 *  @brief The angles of a Pose: their order, their signs, and the way back from a matrix.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <random>

#include "rayx/rayx.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;

namespace {

constexpr double DEG = PI / 180;

double difference(const glm::dmat4& a, const glm::dmat4& b) {
    double d = 0;
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row) d = std::max(d, std::abs(a[col][row] - b[col][row]));
    return d;
}

void expectAxis(const glm::dvec4& axis, const glm::dvec3 expected, const char* what) {
    EXPECT_NEAR(glm::length(glm::dvec3(axis) - expected), 0, 1e-15) << what << ": " << axis.x << ", " << axis.y << ", " << axis.z;
}

}  // namespace

/// Pose.h: roll turns x to y, pitch z to y, yaw z to x
TEST(Component_Pose, SignsOfTheAngles) {
    const double c = std::cos(0.3), s = std::sin(0.3);
    expectAxis(toTransform({.roll = 0.3})[0], {c, s, 0}, "roll");
    expectAxis(toTransform({.pitch = 0.3})[2], {0, s, c}, "pitch");
    expectAxis(toTransform({.yaw = 0.3})[2], {s, 0, c}, "yaw");
    expectAxis(toTransform({.position = {1, 2, 3}})[3], {1, 2, 3}, "position");
}

/// pitch first, then yaw, then roll, each about a fixed axis: the matrices multiply from the left
TEST(Component_Pose, OrderOfTheAngles) {
    const auto m = toTransform({.position = {1, 2, 3}, .roll = 0.4, .pitch = 0.5, .yaw = 0.6});
    const auto n = toTransform({.position = {1, 2, 3}}) * toTransform({.roll = 0.4}) * toTransform({.yaw = 0.6}) * toTransform({.pitch = 0.5});
    EXPECT_LE(difference(m, n), 1e-15);
}

/// what the order is for: whichever way a mirror deflects a beam along z, pitch is its grazing angle, roll the direction, and yaw is 0
TEST(Component_Pose, OfAMirrorInTheBeam) {
    EXPECT_LE(difference(toTransform({.position = {0, 0, 1000}, .pitch = 2 * DEG}), mirrorAt({0, 0, 1000}, 2 * DEG)), 1e-15);

    for (const double roll : {0.0, 90.0, 180.0, -90.0, 33.0}) {
        const auto m         = toTransform({.roll = roll * DEG, .pitch = 2 * DEG});
        const auto normal    = glm::dvec3(m[1]);
        const auto reflected = glm::reflect(glm::dvec3(0, 0, 1), normal);
        EXPECT_NEAR(std::asin(-glm::dot(glm::dvec3(0, 0, 1), normal)), 2 * DEG, 1e-15) << "grazing angle at roll " << roll;
        const double side = std::sin(4 * DEG);
        EXPECT_NEAR(glm::length(reflected - glm::dvec3(-side * std::sin(roll * DEG), side * std::cos(roll * DEG), std::cos(4 * DEG))), 0, 1e-15)
            << roll;

        const auto pose = toPose(m);
        EXPECT_NEAR(pose.pitch, 2 * DEG, 1e-15);
        EXPECT_NEAR(pose.yaw, 0, 1e-15);
        EXPECT_NEAR(std::remainder(pose.roll - roll * DEG, 2 * PI), 0, 1e-15);
    }
}

/// every rotation has a pose, also close to a yaw of 90 degrees, where pitch and roll turn about the same axis
TEST(Component_Pose, FromAMatrixAndBack) {
    std::mt19937 rng(1);
    std::uniform_real_distribution<double> angle(-PI, PI), position(-1e4, 1e4);
    for (int i = 0; i < 20000; ++i) {
        Pose pose{.position = {position(rng), position(rng), position(rng)}, .roll = angle(rng), .pitch = angle(rng), .yaw = angle(rng)};
        if (i % 4 == 0) pose.yaw = PI / 2;
        if (i % 4 == 1) pose.yaw = -PI / 2 + std::pow(10.0, -1 - i % 16);
        const auto m    = toTransform(pose);
        const auto back = toPose(m);
        ASSERT_LE(difference(toTransform(back), m), 2e-15) << "roll " << pose.roll << ", pitch " << pose.pitch << ", yaw " << pose.yaw;
        ASSERT_LE(std::abs(back.yaw), PI / 2 + 1e-15);
    }
}

/// angles cannot tell a scale, a mirror image or a perspective
TEST(Component_Pose, OnlyRigidMotionsHaveOne) {
    auto scaled = glm::dmat4(1.0);
    scaled[1] *= 1.01;
    EXPECT_THROW(toPose(scaled), InvalidInputError);

    auto mirrored = glm::dmat4(1.0);
    mirrored[0] *= -1.0;
    EXPECT_THROW(toPose(mirrored), InvalidInputError);

    auto projected  = glm::dmat4(1.0);
    projected[2][3] = 1;
    EXPECT_THROW(toPose(projected), InvalidInputError);

    auto nan  = glm::dmat4(1.0);
    nan[0][0] = std::numeric_limits<double>::quiet_NaN();
    EXPECT_THROW(toPose(nan), InvalidInputError);
}
