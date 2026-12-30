/**
 *  @file
 *  @brief The way from beam coordinates to a pose and back, and where a mirror placed by them sends the beam.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "support/BeamSetup.h"

using namespace rayx;
using namespace rayx::test;

namespace {

const auto ALONG_Z = BeamRay{.position = {0, 0, 0}, .forward = {0, 0, 1}, .right = {1, 0, 0}};

/// any ray: a random rotation of ALONG_Z
BeamRay randomRay(std::mt19937& rng) {
    std::uniform_real_distribution<double> angle(-PI, PI), position(-1e4, 1e4);
    const auto m =
        toTransform({.position = {position(rng), position(rng), position(rng)}, .roll = angle(rng), .pitch = angle(rng), .yaw = angle(rng)});
    return BeamRay{.position = glm::dvec3(m[3]), .forward = glm::dvec3(m[2]), .right = glm::dvec3(m[0])};
}

/// the source that emits exactly this ray
PointSource sourceOf(const BeamRay& ray) {
    auto source            = pointSource(1);
    source.globalTransform = glm::dmat4(glm::dvec4(ray.right, 0), glm::dvec4(ray.up(), 0), glm::dvec4(ray.forward, 0), glm::dvec4(ray.position, 1));
    return source;
}

double distanceOfAngles(const double a, const double b) { return std::abs(std::remainder(a - b, 2 * PI)); }

}  // namespace

/// up is +y, right is +x for a beam along +z
TEST(Component_BeamCoordinates, Directions) {
    EXPECT_NEAR(glm::length(ALONG_Z.across(BeamDirection::Up) - glm::dvec3(0, 1, 0)), 0, 1e-15);
    EXPECT_NEAR(glm::length(ALONG_Z.across(BeamDirection::Right) - glm::dvec3(1, 0, 0)), 0, 1e-15);
    EXPECT_NEAR(glm::length(ALONG_Z.across(BeamDirection::Down) - glm::dvec3(0, -1, 0)), 0, 1e-15);
    EXPECT_NEAR(glm::length(ALONG_Z.across(BeamDirection::Left) - glm::dvec3(-1, 0, 0)), 0, 1e-15);
}

/// A mirror sends the beam to its `direction`, by twice the grazing angle, whichever way the beam runs. The round-off of a position at
/// 1e4 mm, 2e-12, grows by one over the sine of 0.007 along the beam
TEST(Component_BeamCoordinates, AMirrorDeflectsToItsDirection) {
    std::mt19937 rng(2);
    for (int i = 0; i < 200; ++i) {
        const auto ray         = randomRay(rng);
        const double direction = 0.1 * i, grazing = 0.007 * (i + 1);
        Beamline b{{sourceOf(ray)}};
        addToBeam(b, flatMirror(), {.distance = 500, .direction = direction, .grazing = grazing});
        const auto out = traceBeam(b).end();
        ASSERT_NEAR(glm::length(out.position - (ray.position + 500.0 * ray.forward)), 0, 1e-9);
        ASSERT_NEAR(glm::length(out.forward - (std::cos(2 * grazing) * ray.forward + std::sin(2 * grazing) * ray.across(direction))), 0, 1e-14);
        ASSERT_NEAR(glm::dot(out.forward, out.right), 0, 1e-15);
        ASSERT_NEAR(glm::length(out.right), 1, 1e-15);
    }
}

/// an element that nothing is said about stands perpendicular to the beam, its front to it, and its local z along `direction`
TEST(Component_BeamCoordinates, HeadOn) {
    const auto up = toTransform(ALONG_Z.pose({.distance = 100}));
    EXPECT_NEAR(glm::length(glm::dvec3(up[1]) - glm::dvec3(0, 0, -1)), 0, 1e-15) << "normal";
    EXPECT_NEAR(glm::length(glm::dvec3(up[2]) - glm::dvec3(0, 1, 0)), 0, 1e-15) << "local z";
    EXPECT_NEAR(glm::length(glm::dvec3(up[3]) - glm::dvec3(0, 0, 100)), 0, 1e-15) << "position";

    for (const double a : {0.0, 0.5, 2.0, -1.0}) {
        const auto byDirection = toTransform(ALONG_Z.pose({.direction = a}));
        const auto bySpin      = toTransform(ALONG_Z.pose({.spin = a}));
        for (int col = 0; col < 4; ++col)
            EXPECT_NEAR(glm::length(byDirection[col] - bySpin[col]), 0, 1e-15) << "head on, direction and spin are the same";
        EXPECT_NEAR(glm::length(glm::dvec3(bySpin[2]) - ALONG_Z.across(a)), 0, 1e-15);
    }
}

/// placed by six coordinates and hit, an element has these coordinates: on flat and curved surfaces, off the centre and spun
TEST(Component_BeamCoordinates, RoundTrip) {
    const std::vector<std::pair<std::string, Curvature>> curvatures = {
        {"flat", FlatCurvature{}},
        {"concave sphere", sphere(8000)},
        {"convex sphere", sphere(-8000)},
        {"cylinder", cylinder(CylinderDirection::Meridional, 9000)},
        {"toroid", toroid(20000, 700)},
        {"saddle", toroid(20000, -700)},
        {"ellipsoid", EllipsoidArms{3000, 2000, 0.3}},
        {"paraboloid", ParaboloidArm{4000, 0.2, ParabolaFocus::Image}},
        {"hyperboloid", HyperboloidArms{-3000, 1000, 0.2}},
        {"cone", ConeArms{4000.0, 2000.0, 0.2}},
    };
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> unit(-1, 1);
    for (const auto& [name, curvature] : curvatures)
        for (int i = 0; i < 300; ++i) {
            SCOPED_TRACE(name + ", " + std::to_string(i));
            const auto ray    = randomRay(rng);
            const auto placed = BeamCoordinates{.distance  = 500 + 400 * unit(rng),
                                                .direction = PI * unit(rng),
                                                .grazing   = 0.8 + 0.7 * unit(rng),
                                                .hitX      = 8 * unit(rng),
                                                .hitZ      = 30 * unit(rng),
                                                .spin      = PI * unit(rng)};
            Beamline b{{sourceOf(ray)}};
            const int id    = add(b, element(DetectorBehavior{}, RectArea{100, 200}, curvature), ray.pose(placed, curvature));
            const auto path = traceBeam(b);
            ASSERT_EQ(path.hits.size(), 1u);
            const auto& found = path.at(id).coordinates;
            // 1e-15 of 1e4 mm, over the sine of 0.1
            ASSERT_NEAR(found.distance, placed.distance, 1e-9);
            ASSERT_NEAR(found.hitX, placed.hitX, 1e-9);
            ASSERT_NEAR(found.hitZ, placed.hitZ, 1e-9);
            ASSERT_LE(distanceOfAngles(found.direction, placed.direction), 1e-12);
            ASSERT_NEAR(found.grazing, placed.grazing, 1e-12);
            ASSERT_LE(distanceOfAngles(found.spin, placed.spin), 1e-12);

            // and the hit gives back the pose
            const auto& m    = std::get<SurfaceElement>(b.objects[id]).globalTransform;
            const auto again = toTransform(path.at(id).pose(found));
            for (int col = 0; col < 4; ++col) ASSERT_NEAR(glm::length(again[col] - m[col]), 0, 1e-9);
        }
}

/// hitZ moves an element without turning it, on a curved mirror, too
TEST(Component_BeamCoordinates, HitZOnlyShifts) {
    Beamline b{{pointSource(1)}};
    const int id    = addToBeam(b, element(MirrorBehavior{materials::bulk::Au, {}}, RectArea{50, 600}, toroid(300000, 250)),
                                {.distance = 1000, .direction = BeamDirection::Right, .grazing = 1.5 * DEGREE});
    const auto hit  = traceBeam(b).at(id);
    auto changed    = hit.coordinates;
    changed.hitZ    = 20;
    const auto& old = std::get<SurfaceElement>(b.objects[id]).globalTransform;
    const auto now  = toTransform(hit.pose(changed));
    for (int col = 0; col < 3; ++col) EXPECT_NEAR(glm::length(now[col] - old[col]), 0, 1e-15);
    // the sagitta at 20 mm: 20^2 / (2 * 300000)
    EXPECT_NEAR(glm::length(glm::dvec3(now[3] - old[3])), std::hypot(20.0, 400.0 / 600000), 1e-9);
}

/// Also the underside of a ball, which two of the six numbers could not tell from the upper one
TEST(Component_BeamCoordinates, AWholeBallHitFromBelow) {
    Beamline b{{pointSource(1)}};
    // the origin is on top, the centre 10 below: a ray along z at 5 below the centre
    const int id   = add(b, element(DetectorBehavior{}, UnlimitedArea{}, sphere(-10)), {.position = {0, 15, 100}});
    const auto hit = traceBeam(b).at(id);
    EXPECT_NEAR(hit.localPosition.y, -15, 1e-12);
    EXPECT_FALSE(hit.blocked);
    const auto pose = hit.pose(hit.coordinates);
    EXPECT_NEAR(glm::length(pose.position - glm::dvec3(0, 15, 100)), 0, 1e-12);
}

/// a mirror placed by `toward` sends the beam through its target
TEST(Component_BeamCoordinates, Toward) {
    std::mt19937 rng(4);
    std::uniform_real_distribution<double> position(-3000, 3000);
    for (int i = 0; i < 200; ++i) {
        const auto ray    = randomRay(rng);
        const auto target = ray.position + glm::dvec3(position(rng), position(rng), position(rng));
        Beamline b{{sourceOf(ray)}};
        add(b, flatMirror(), ray.pose(ray.toward(target, 700)));
        const auto out = traceBeam(b).end();
        const auto way = target - out.position;
        ASSERT_NEAR(glm::length(way - glm::length(way) * out.forward), 0, 1e-9);
    }
    EXPECT_THROW(ALONG_Z.toward({0, 0, 2000}, 1000), InvalidInputError) << "straight ahead";
    EXPECT_THROW(ALONG_Z.toward({0, 0, 1000}, 1000), InvalidInputError) << "at the mirror";
    EXPECT_NEAR(ALONG_Z.toward({0, 0, 0}, 1000).grazing, PI / 2, 1e-15) << "straight back";
}

TEST(Component_BeamCoordinates, WhatCannotBePlaced) {
    EXPECT_THROW(ALONG_Z.pose({.distance = -20000}), InvalidInputError) << "a virtual focus";
    EXPECT_THROW(ALONG_Z.pose({.grazing = 2}), InvalidInputError) << "degrees";
    EXPECT_THROW(ALONG_Z.pose({.grazing = -0.1}), InvalidInputError);
    EXPECT_THROW(ALONG_Z.pose({.grazing = std::nan("")}), InvalidInputError);
    EXPECT_THROW(ALONG_Z.pose({.hitX = 20}, sphere(10)), InvalidInputError) << "beside the ball";
    EXPECT_NO_THROW(ALONG_Z.pose({.grazing = 90 * DEGREE}));
}
