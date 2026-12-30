#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "rayx/detail/Tracer/Kernel/Elements/Collision.h"
#include "support/Backends.h"
#include "support/DeviceRun.h"

using namespace rayx::test;
namespace kernel     = rayx::detail::kernel;
namespace model_core = rayx::detail::model_core;

namespace {

constexpr double RADIUS = 1000.0;

struct Hits {
    bool cubicHit, quadricHit;
    double deltaY, deltaZ;
};

/// a cylinder along x, y^2 + z^2 = 2 RADIUS y, met as a cubic and as a quadric, by a ray that starts inside or one that passes below
struct MeetCylinder {
    bool passesBelow;

    ALPAKA_FN_ACC Hits operator()(const int i) const {
        // from inside at 3 to 39 degrees in the yz plane, and up to 100 times as fast along x. Below, up to 5 degrees: a line
        // through y = -10 at more than acos(RADIUS / (RADIUS + 10)) = 8 degrees would meet the cylinder
        const double angle   = passesBelow ? 0.01 * (i % 10) : 0.05 + 0.07 * (i % 10);
        const double alongX  = 100.0 * (i / 10) / 10.0;
        const auto direction = glm::normalize(glm::dvec3(alongX, -std::sin(angle), std::cos(angle)));
        const auto position  = glm::dvec3(0, passesBelow ? -10.0 : 10.0, 0);

        model_core::CubicCurvature cubic{};
        cubic.a22 = cubic.a33 = 1;
        cubic.a24             = -RADIUS;
        model_core::QuadricCurvature quadric{};
        quadric.icurv = 1;
        quadric.a22 = quadric.a33 = 1;
        quadric.a24               = -RADIUS;

        const auto c  = kernel::getCubicCollision(position, direction, cubic);
        const auto q  = kernel::getQuadricCollision(position, direction, quadric);
        const auto no = std::numeric_limits<double>::infinity();
        return {
            .cubicHit   = static_cast<bool>(c),
            .quadricHit = static_cast<bool>(q),
            .deltaY     = c && q ? std::abs(c->hitpoint.y - q->hitpoint.y) : no,
            .deltaZ     = c && q ? std::abs(c->hitpoint.z - q->hitpoint.z) : no,
        };
    }
};

constexpr int NUM_DIRECTIONS = 110;

}  // namespace

class Component_Cubic : public testing::TestWithParam<rayx::DeviceType> {};

/**
 *  A cubic without terms of third order is a quadric, so both solvers find the same hit, also for rays mainly along x.
 *  Only y and z are compared, since the cubic does not support x yet.
 *  Tolerance: the step at which the cubic's iteration stops, 1e-3 mm.
 */
TEST_P(Component_Cubic, MeetsACylinderWhereTheQuadricDoes) {
    const auto hits = runOnDevice<Hits>(GetParam(), MeetCylinder{.passesBelow = false}, NUM_DIRECTIONS);
    for (int i = 0; i < NUM_DIRECTIONS; ++i) {
        ASSERT_TRUE(hits[i].cubicHit) << "direction " << i;
        ASSERT_TRUE(hits[i].quadricHit) << "direction " << i;
        EXPECT_LT(hits[i].deltaY, 1e-3) << "direction " << i;
        EXPECT_LT(hits[i].deltaZ, 1e-3) << "direction " << i;
    }
}

/// a ray whose line passes the surface misses it, where the search for the hit has nothing to converge to
TEST_P(Component_Cubic, RaysThatPassTheSurfaceMiss) {
    const auto hits = runOnDevice<Hits>(GetParam(), MeetCylinder{.passesBelow = true}, NUM_DIRECTIONS);
    for (int i = 0; i < NUM_DIRECTIONS; ++i) EXPECT_FALSE(hits[i].cubicHit) << "direction " << i;
}

INSTANTIATE_TEST_SUITE_P(, Component_Cubic, testing::ValuesIn(backends()), backendName);
