/**
 *  @file
 *  @brief The focus of traceBeam's neighbouring rays, against the mirror equations and a narrow bundle of the Tracer.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <map>

#include "support/Backends.h"
#include "support/BeamSetup.h"

using namespace rayx;
using namespace rayx::test;

namespace {

SurfaceElement curvedMirror(const Curvature& curvature) { return element(MirrorBehavior{materials::bulk::Au, {}}, RectArea{50, 600}, curvature); }

/// the toroid of the proposal: 10 m onto 5 m at 1.5 degrees
SurfaceElement toroidMirror() { return curvedMirror(ToroidArms{10000.0, 5000.0, 1.5 * DEGREE}); }

/// The relative error the ray's 1 urad leaves of a focus: 1e-6 of an aberration, and round-off of 1e-16 * 1e4 mm over 1e-6 * 1e4 mm
constexpr double RELATIVE = 1e-6;

}  // namespace

/// before any element, the focus is the source itself
TEST(Analytic_BeamFocus, OfTheSource) {
    Beamline b{{divergentSource()}};
    EXPECT_NEAR(*traceBeam(b).focus().vertical(), 0, 1e-9);
    addToBeam(b, flatMirror(), {.distance = 3000, .grazing = 2 * DEGREE});
    EXPECT_NEAR(*traceBeam(b).focus().vertical(), -3000, 3000 * RELATIVE) << "a flat mirror leaves it where it was: virtual, behind the mirror";
    EXPECT_NEAR(*traceBeam(b).focus().horizontal(), -3000, 3000 * RELATIVE);
}

/// 1 / p + 1 / q = 2 / (R sin(theta)) meridionally, and 2 sin(theta) / rho sagittally, whichever way the mirror deflects
TEST(Analytic_BeamFocus, OfAToroid) {
    const double p = 10000, theta = 1.7 * DEGREE, R = 200000, rho = 300;
    const double meridional = 1 / (2 / (R * std::sin(theta)) - 1 / p), sagittal = 1 / (2 * std::sin(theta) / rho - 1 / p);
    for (const bool sideways : {false, true}) {
        Beamline b{{divergentSource()}};
        addToBeam(b, curvedMirror(toroid(R, rho)),
                  {.distance = p, .direction = sideways ? BeamDirection::Right : BeamDirection::Up, .grazing = theta});
        const auto focus = traceBeam(b).focus();
        EXPECT_NEAR(*focus.vertical(), sideways ? sagittal : meridional, 10 * p * RELATIVE);
        EXPECT_NEAR(*focus.horizontal(), sideways ? meridional : sagittal, 10 * p * RELATIVE);

        // the lines are the same two, the closer one first
        const auto lines = focus.lines();
        EXPECT_NEAR(*lines[0].distance, std::min(meridional, sagittal), 10 * p * RELATIVE);
        EXPECT_NEAR(*lines[1].distance, std::max(meridional, sagittal), 10 * p * RELATIVE);
        const bool firstIsVertical = (meridional < sagittal) != sideways;
        EXPECT_NEAR(lines[0].direction, firstIsVertical ? 0 : PI / 2, 1e-6);
        EXPECT_NEAR(lines[1].direction, firstIsVertical ? PI / 2 : 0, 1e-6);
    }
}

/// parallel light is focused at half the radius, and has no focus before. In the flat direction of a cylinder it stays parallel
TEST(Analytic_BeamFocus, OfParallelLight) {
    const double theta = 3 * DEGREE, rho = 100;
    for (const double direction : {0.0, 0.4, PI / 2, 2.0}) {
        Beamline b{{pointSource(1)}};
        EXPECT_FALSE(traceBeam(b).focus().vertical());
        EXPECT_FALSE(traceBeam(b).focus().horizontal());
        EXPECT_FALSE(traceBeam(b).focus().lines()[0].distance);

        addToBeam(b, curvedMirror(cylinder(CylinderDirection::Sagittal, rho)), {.distance = 1000, .direction = direction, .grazing = theta});
        const auto focus = traceBeam(b).focus();
        const auto lines = focus.lines();
        ASSERT_TRUE(lines[0].distance);
        EXPECT_NEAR(*lines[0].distance, rho / (2 * std::sin(theta)), 1e-3);
        EXPECT_FALSE(lines[1].distance) << "the other line is infinitely far away";
        // it focuses across the plane of incidence
        EXPECT_NEAR(std::remainder(lines[0].direction - direction - PI / 2, PI), 0, 1e-6);
        EXPECT_FALSE(focus.along(direction));
        EXPECT_NEAR(*focus.along(direction + PI / 2), rho / (2 * std::sin(theta)), 1e-3);
    }
}

/// Light spreading in one direction only, from an undulator's wiggler plane for example: each pair of rays has a start of its own
TEST(Analytic_BeamFocus, OfLightParallelInOneDirection) {
    auto source     = pointSource(1);
    source.rayAngle = {UniformDistribution{0, 1e-3}, 0.0};
    Beamline b{{source}};
    addToBeam(b, curvedMirror(ToroidSeparateArms{Parallel{}, 2000.0, 3000.0, 1500.0, 2 * DEGREE}), {.distance = 3000, .grazing = 2 * DEGREE});
    const auto focus = traceBeam(b).focus();
    EXPECT_NEAR(*focus.vertical(), 2000, 0.01);
    EXPECT_NEAR(*focus.horizontal(), 1500, 0.01);
}

/// Rays that start away from the point they pass still come from this point: a mirror images it, not their start
TEST(Analytic_BeamFocus, OfRaysThatStartBeforeTheirOrigin) {
    for (const double shift : {-700.0, 0.0, 400.0}) {
        auto source                      = divergentSource();
        source.originShiftAlongDirection = shift;
        Beamline b{{source}};
        add(b, toroidMirror(), {.position = {0, 0, 10000}, .pitch = 1.5 * DEGREE});
        EXPECT_NEAR(traceBeam(b).hits[0].coordinates.distance, 10000 - shift, 1e-9);
        EXPECT_NEAR(*traceBeam(b).focus().vertical(), 5000, 0.05) << "shift " << shift;
        EXPECT_NEAR(*traceBeam(b).focus().horizontal(), 5000, 0.05) << "shift " << shift;
    }
}

/**
 *  Turned about the beam, a mirror has its focal lines at the same distances, turned with it. The proposal gives 3334 and 7999 mm for the
 *  toroid at 2 degrees, turned by 30 degrees, and 4793 and 5223 mm, turned by 47 degrees, for one hit 5 mm beside its middle.
 */
TEST(Analytic_BeamFocus, TurnedLines) {
    Beamline b{{divergentSource()}};
    addToBeam(b, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right + 30 * DEGREE, .grazing = 2 * DEGREE});
    const auto turned = traceBeam(b).focus().lines();
    EXPECT_NEAR(*turned[0].distance, 3334, 1);
    EXPECT_NEAR(*turned[1].distance, 7999, 1);
    EXPECT_NEAR(turned[0].direction / DEGREE, 30, 0.01) << "sagittal: across the direction of deflection";
    EXPECT_NEAR(turned[1].direction / DEGREE, 120, 0.01);

    Beamline beside{{divergentSource()}};
    addToBeam(beside, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right, .grazing = 1.5 * DEGREE, .hitX = 5});
    const auto off = traceBeam(beside).focus().lines();
    EXPECT_NEAR(*off[0].distance, 4793, 2);
    EXPECT_NEAR(*off[1].distance, 5223, 2);
    EXPECT_NEAR(std::abs(std::remainder(off[0].direction, PI / 2)) / DEGREE, 90 - 47, 1);
}

/// A slit placed with the direction of a focal line lets a bundle pass that is narrow there, one placed across it does not
TEST(Analytic_BeamFocus, ASlitAlongALine) {
    Beamline b{{divergentSource()}};
    std::get<PointSource>(b.objects[0]).numRays = 2000;
    const int mirror = addToBeam(b, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right + 30 * DEGREE, .grazing = 2 * DEGREE});
    const auto path  = traceBeam(b);
    for (const auto& line : path.focus(mirror).lines()) {
        const auto passing = [&](const double direction) {
            auto withSlit   = b;
            const auto slit = element(SlitBehavior{RectArea{50, 0.1}, std::nullopt}, RectArea{100, 100});
            const int id    = add(withSlit, slit, path.end().pose({.distance = *line.distance, .direction = direction}));
            const auto rays = trace(withSlit, DeviceType::CpuSerial);
            int n           = 0;
            for (const int e : eventsAt(rays, id)) n += rays.eventType[e] == EventType::HitElement;
            return n;
        };
        EXPECT_EQ(passing(line.direction), 2000);
        EXPECT_LT(passing(line.direction + PI / 2), 1000);
    }
}

/// a negative focus behind the mirror is an error to place at, not an element before it
TEST(Analytic_BeamFocus, NothingStandsInAVirtualFocus) {
    Beamline b{{divergentSource()}};
    addToBeam(b, flatMirror(), {.distance = 3000, .grazing = 2 * DEGREE});
    const auto path = traceBeam(b);
    EXPECT_THROW(path.end().pose({.distance = *path.focus().vertical()}), InvalidInputError);
}
