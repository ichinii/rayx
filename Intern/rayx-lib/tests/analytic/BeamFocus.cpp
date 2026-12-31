/**
 *  @file
 *  @brief The focus of traceBeam's neighbouring rays, against the mirror equations and a narrow bundle of the Tracer.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <string>
#include <vector>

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
    auto b = beamlineOf({divergentSource()});
    EXPECT_NEAR(*lastOf(traceBeam(b)).focus().vertical(), 0, 1e-9);
    addToBeam(b, flatMirror(), {.distance = 3000, .grazing = 2 * DEGREE});
    EXPECT_NEAR(*lastOf(traceBeam(b)).focus().vertical(), -3000, 3000 * RELATIVE)
        << "a flat mirror leaves it where it was: virtual, behind the mirror";
    EXPECT_NEAR(*lastOf(traceBeam(b)).focus().horizontal(), -3000, 3000 * RELATIVE);
}

/// 1 / p + 1 / q = 2 / (R sin(theta)) meridionally, and 2 sin(theta) / rho sagittally, whichever way the mirror deflects
TEST(Analytic_BeamFocus, OfAToroid) {
    const double p = 10000, theta = 1.7 * DEGREE, R = 200000, rho = 300;
    const double meridional = 1 / (2 / (R * std::sin(theta)) - 1 / p), sagittal = 1 / (2 * std::sin(theta) / rho - 1 / p);
    for (const bool sideways : {false, true}) {
        auto b = beamlineOf({divergentSource()});
        addToBeam(b, curvedMirror(toroid(R, rho)),
                  {.distance = p, .direction = sideways ? BeamDirection::Right : BeamDirection::Up, .grazing = theta});
        const auto focus = lastOf(traceBeam(b)).focus();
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
        auto b = beamlineOf({pointSource(1)});
        EXPECT_FALSE(lastOf(traceBeam(b)).focus().vertical());
        EXPECT_FALSE(lastOf(traceBeam(b)).focus().horizontal());
        EXPECT_FALSE(lastOf(traceBeam(b)).focus().lines()[0].distance);

        addToBeam(b, curvedMirror(cylinder(CylinderDirection::Sagittal, rho)), {.distance = 1000, .direction = direction, .grazing = theta});
        const auto focus = lastOf(traceBeam(b)).focus();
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
    auto b          = beamlineOf({source});
    addToBeam(b, curvedMirror(ToroidSeparateArms{Parallel{}, 2000.0, 3000.0, 1500.0, 2 * DEGREE}), {.distance = 3000, .grazing = 2 * DEGREE});
    const auto focus = lastOf(traceBeam(b)).focus();
    EXPECT_NEAR(*focus.vertical(), 2000, 0.01);
    EXPECT_NEAR(*focus.horizontal(), 1500, 0.01);
}

/// Rays that start away from the point they pass still come from this point: a mirror images it, not their start
TEST(Analytic_BeamFocus, OfRaysThatStartBeforeTheirOrigin) {
    for (const double shift : {-700.0, 0.0, 400.0}) {
        auto source                      = divergentSource();
        source.originShiftAlongDirection = shift;
        auto b                           = beamlineOf({source});
        add(b, toroidMirror(), {.position = {0, 0, 10000}, .pitch = 1.5 * DEGREE});
        EXPECT_NEAR(traceBeam(b).hits[0].coordinates.distance, 10000 - shift, 1e-9);
        EXPECT_NEAR(*lastOf(traceBeam(b)).focus().vertical(), 5000, 0.05) << "shift " << shift;
        EXPECT_NEAR(*lastOf(traceBeam(b)).focus().horizontal(), 5000, 0.05) << "shift " << shift;
    }
}

/**
 *  Turned about the beam, a mirror has its focal lines at the same distances, turned with it. The proposal gives 3334 and 7999 mm for the
 *  toroid at 2 degrees, turned by 30 degrees, and 4793 and 5223 mm, turned by 47 degrees, for one hit 5 mm beside its middle.
 */
TEST(Analytic_BeamFocus, TurnedLines) {
    auto b = beamlineOf({divergentSource()});
    addToBeam(b, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right + 30 * DEGREE, .grazing = 2 * DEGREE});
    const auto turned = lastOf(traceBeam(b)).focus().lines();
    EXPECT_NEAR(*turned[0].distance, 3334, 1);
    EXPECT_NEAR(*turned[1].distance, 7999, 1);
    EXPECT_NEAR(turned[0].direction / DEGREE, 30, 0.01) << "sagittal: across the direction of deflection";
    EXPECT_NEAR(turned[1].direction / DEGREE, 120, 0.01);

    auto beside = beamlineOf({divergentSource()});
    addToBeam(beside, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right, .grazing = 1.5 * DEGREE, .hitX = 5});
    const auto off = lastOf(traceBeam(beside)).focus().lines();
    EXPECT_NEAR(*off[0].distance, 4793, 2);
    EXPECT_NEAR(*off[1].distance, 5223, 2);
    EXPECT_NEAR(std::abs(std::remainder(off[0].direction, PI / 2)) / DEGREE, 90 - 47, 1);
}

/// A slit placed with the direction of a focal line lets a bundle pass that is narrow there, one placed across it does not
TEST(Analytic_BeamFocus, ASlitAlongALine) {
    auto b                                             = beamlineOf({divergentSource()});
    std::get<PointSource>(b.objects[0].object).numRays = 2000;
    const auto mirror = addToBeam(b, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right + 30 * DEGREE, .grazing = 2 * DEGREE});
    const auto path   = traceBeam(b);
    for (const auto& line : path[mirror].focus().lines()) {
        const auto passing = [&](const double direction) {
            auto withSlit   = b;
            const auto slit = element(SlitBehavior{RectArea{50, 0.1}, std::nullopt}, RectArea{100, 100});
            const auto id   = add(withSlit, slit, path[mirror].after(line.distance, direction, PI / 2));
            const auto rays = trace(withSlit, DeviceType::CpuSerial);
            int n           = 0;
            for (const int e : eventsAt(rays, 2)) n += rays.eventType[e] == EventType::HitElement;
            return n;
        };
        EXPECT_EQ(passing(line.direction), 2000);
        EXPECT_LT(passing(line.direction + PI / 2), 1000);
    }
}

/// a negative focus behind the mirror is an error to place at, not an element before it
TEST(Analytic_BeamFocus, NothingStandsInAVirtualFocus) {
    auto b = beamlineOf({divergentSource()});
    addToBeam(b, flatMirror(), {.distance = 3000, .grazing = 2 * DEGREE});
    const auto path = traceBeam(b);
    EXPECT_THROW(lastOf(path).after(lastOf(path).focus().vertical()), InvalidInputError);
}

/**
 *  Behind a mirror that focuses vertically at v and horizontally at h, a beam of the half sizes a and b there is a |1 - d / v| high and
 *  b |1 - d / h| wide. That is equal at d = (a + b) / (a / v + b / h), and the sum of the squares is smallest at
 *  (a^2 / v + b^2 / h) / (a^2 / v^2 + b^2 / h^2). The sizes are to each other as the angles of the source
 */
TEST(Analytic_BeamFocus, RoundAndSmallest) {
    const double v = 3000, h = 6000;
    for (const double width : {1e-4, 2e-4, 5e-5}) {
        auto source     = pointSource(1);
        source.rayAngle = {UniformDistribution{0, width}, UniformDistribution{0, 1e-4}};
        auto b          = beamlineOf({source});
        addToBeam(b, curvedMirror(ToroidSeparateArms{4000.0, v, 4000.0, h, 2 * DEGREE}), {.distance = 4000, .grazing = 2 * DEGREE});
        const double a_ = 1, b_ = width / 1e-4;
        const double round    = (a_ + b_) / (a_ / v + b_ / h);
        const double smallest = (a_ * a_ / v + b_ * b_ / h) / (a_ * a_ / (v * v) + b_ * b_ / (h * h));

        const auto focus = lastOf(traceBeam(b)).focus();
        EXPECT_NEAR(*focus.vertical(), v, 0.1);
        EXPECT_NEAR(*focus.horizontal(), h, 0.1);
        EXPECT_NEAR(*focus.round(), round, 0.1);
        EXPECT_NEAR(*focus.smallest(), smallest, 0.1);

        // seen from a screen between the lines, they are where they were
        addToBeam(b, screen(), {.distance = 3500, .grazing = PI / 2});
        const auto behind = lastOf(traceBeam(b)).focus();
        EXPECT_NEAR(*behind.round(), round - 3500, 0.1);
        EXPECT_NEAR(*behind.smallest(), smallest - 3500, 0.1);
    }
}

/// The spot of a Tracer's rays is smallest there, also turned by 30 degrees, where neither focal line is upright
TEST(Analytic_BeamFocus, SmallestSpotOfTheTracer) {
    auto source      = pointSource(20000);
    source.rayAngle  = {GaussianDistribution{0, 2e-5}, GaussianDistribution{0, 1e-5}};
    auto b           = beamlineOf({source});
    const auto m     = addToBeam(b, toroidMirror(), {.distance = 10000, .direction = BeamDirection::Right + 30 * DEGREE, .grazing = 2 * DEGREE});
    const auto focus = traceBeam(b)[m].focus();
    b.add("screen", screen(), traceBeam(b)[m].after(100, BeamDirection::Up, PI / 2));

    // the mean square distance from the middle, a parabola along the beam: from the positions and directions at the screen
    const auto rays   = trace(b, DeviceType::CpuSerial);
    const auto events = eventsAt(rays, "screen");
    ASSERT_GT(events.size(), 10000u);
    double x = 0, z = 0, sx = 0, sz = 0;
    const auto n = static_cast<double>(events.size());
    for (const int i : events) {
        const double down = -rays.directionY[i];
        x += rays.positionX[i] / n, z += rays.positionZ[i] / n, sx += rays.directionX[i] / down / n, sz += rays.directionZ[i] / down / n;
    }
    double mixed = 0, slopes = 0;
    for (const int i : events) {
        const double down = -rays.directionY[i], ax = rays.directionX[i] / down - sx, az = rays.directionZ[i] / down - sz;
        mixed += (rays.positionX[i] - x) * ax + (rays.positionZ[i] - z) * az;
        slopes += ax * ax + az * az;
    }
    // 1 %: a hundredth is the statistics of 20000 rays in the ratio of the two widths, and the mirror absorbs a little unevenly
    EXPECT_NEAR(100 - mixed / slopes, *focus.smallest(), 0.01 * *focus.smallest());
}

/// a beam that a mirror focuses one way only is round nowhere between its focal lines
TEST(Analytic_BeamFocus, NotRoundIfFocusedOneWay) {
    auto b = beamlineOf({divergentSource()});
    addToBeam(b, curvedMirror(cylinder(CylinderDirection::Sagittal, 100)), {.distance = 10000, .grazing = 2 * DEGREE});
    const auto focus = lastOf(traceBeam(b)).focus();
    EXPECT_TRUE(focus.vertical());
    EXPECT_FALSE(focus.round());
    EXPECT_THROW(lastOf(traceBeam(b)).after(focus.round()), InvalidInputError) << "there is no such distance";
}

/// The bundle is as wide as the source spreads its rays: against the standard deviations of the angles that a Tracer draws. 2 % are three
/// standard errors of 50000 rays, and the 0.1 % by which cutting the dipole's gaussian narrows it
TEST(Analytic_BeamFocus, SpreadOfEverySource) {
    constexpr int n = 50000;
    auto uniform = pointSource(n), values = pointSource(n);
    uniform.rayAngle = {UniformDistribution{0, 4e-4}, GaussianDistribution{0, 5e-5}};
    values.rayAngle  = {
        WeightedValuesDistribution{.values = {0, 1e-4}, .weights = WeightedValuesDistribution::Weighted{.weights = {1, 3}, .smooth = false}},
        UniformDistribution{0, 1e-4}};
    auto product                  = ProductSource{};
    product.numRaysPerCombination = 1;
    product.rayOrigin             = {0.0, 0.0, 0.0};
    product.rayAngle              = {LinSpaceDistribution{std::nullopt, -1e-4, 1e-4, 5}, ValuesDistribution{std::nullopt, {0, 1e-4, 5e-4}}};
    product.rayEnergy             = 100.0;
    product.polarization          = horizontalPolarization();
    auto undulator                = SimpleUndulatorSource{.numRays            = n,
                                                          .undulatorSigmaType = UndulatorSigmaType::Standard,
                                                          .undulatorLength    = 3.0,
                                                          .electronSigmaX     = 50,
                                                          .electronSigmaXs    = 30,
                                                          .electronSigmaY     = 5,
                                                          .electronSigmaYs    = 4,
                                                          .depth              = 0,
                                                          .photonEnergy       = 400,
                                                          .polarization       = horizontalPolarization()};
    // BESSY II: 1.7 GeV, 4.35 m, critical energy 1.47 keV below, at and above which the angles are distributed differently
    const auto dipole = [&](const double photonEnergy, const double divergence) {
        return DipoleSource{.numRays                        = n,
                            .bendingRadius                  = 4.35,
                            .electronEnergyOrientation      = ElectronEnergyOrientation::Clockwise,
                            .width                          = 0.05,
                            .height                         = 0.05,
                            .electronEnergy                 = 1.7,
                            .criticalEnergy                 = 1.473,
                            .photonEnergy                   = photonEnergy,
                            .verticalElectronBeamDivergence = divergence,
                            .energySpread                   = 0,
                            .horizontalDivergence           = 1e-3};
    };
    for (const auto& source : std::vector<Object>{uniform, values, product, undulator, dipole(20, 0), dipole(1473, 50), dipole(6000, 200)}) {
        const auto b      = beamlineOf({source, detector(screenAt({0, 0, 1000}))});
        const auto rays   = trace(b, DeviceType::CpuSerial);
        const auto events = eventsAt(rays, "o0");
        const auto spread = 1e-6 * *traceBeam(b)["o0"].focus().spread;
        double phi = 0, psi = 0, phi2 = 0, psi2 = 0;
        const auto count = static_cast<double>(events.size());
        for (const int i : events) {
            const double h = std::atan2(rays.directionX[i], rays.directionZ[i]), v = std::asin(rays.directionY[i]);
            phi += h / count, psi += v / count, phi2 += h * h / count, psi2 += v * v / count;
        }
        EXPECT_NEAR(spread.x / std::sqrt(phi2 - phi * phi), 1, 0.02) << "source " << source.index() << " horizontally";
        EXPECT_NEAR(spread.y / std::sqrt(psi2 - psi * psi), 1, 0.02) << "source " << source.index() << " vertically";
    }

    // not known: `round` and `smallest` say so, the focal lines are there
    values.rayAngle[0] =
        WeightedValuesDistribution{.values = {-1e-4, 1e-4}, .weights = WeightedValuesDistribution::Weighted{.weights = {1, 1}, .smooth = true}};
    const auto focus = traceBeam(beamlineOf({values}))["o0"].focus();
    EXPECT_THROW(focus.round(), InvalidInputError);
    EXPECT_THROW(focus.smallest(), InvalidInputError);
    EXPECT_TRUE(focus.vertical());
}
