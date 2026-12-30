/**
 *  @file
 *  @brief Elements at the same place (findNearestCollision in Collision.h), tested against its specification:
 *
 *      A ray hits every element at a place that it goes through there, once: those it hits from the front in the order
 *      they are listed, then the others. A mirror or grating ends that: the ray goes on from its front.
 *
 *  Every beamline is moved and turned at random. On the axes all numbers are exact, and the elements would be at the same
 *  place even without the rule. Anywhere else, round-off puts each a little before or behind the others.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "invariant/InvariantHelpers.h"
#include "support/Backends.h"
#include "support/BeamSetup.h"

using namespace rayx;
using namespace rayx::test;
using rayx::test::invariant::groupPaths;

namespace {

constexpr int NUM_RAYS   = 500;
constexpr int NUM_WORLDS = 20;

using Route  = std::vector<int>;  ///< the object ids of a ray's hits
using Routes = std::map<Route, int>;

/// how many rays took each route
Routes routesOf(const Beamline& beamline, const DeviceType device, const bool sequential) {
    const auto rays = trace(beamline, device, {.seed = 7, .sequential = sequential, .maxEvents = 32});
    Routes routes;
    for (const auto& [id, events] : groupPaths(rays)) {
        Route route;
        for (size_t i = 1; i < events.size(); ++i) route.push_back(rays.objectId[events[i]]);
        ++routes[route];
    }
    return routes;
}

std::string print(const Routes& routes) {
    std::string s;
    for (const auto& [route, count] : routes) {
        s += std::to_string(count) + " x";
        for (const int id : route) s += " " + std::to_string(id);
        s += "; ";
    }
    return s;
}

/// a beam along z of the given width and height, and the frame it is in
struct World {
    std::mt19937 rng;
    glm::dmat4 frame;
    Beamline beamline;

    explicit World(const unsigned seed, const double width = 1, const double height = 1, const double energy = 100) : rng(seed) {
        frame                  = toTransform({.position = {uniform(-3e3, 3e3), uniform(-3e3, 3e3), uniform(-3e3, 3e3)},
                                              .roll     = uniform(-3, 3),
                                              .pitch    = uniform(-1.5, 1.5),
                                              .yaw      = uniform(-3, 3)});
        auto source            = pointSource(NUM_RAYS, energy);
        source.rayOrigin       = {UniformDistribution{0, width}, UniformDistribution{0, height}, 0.0};
        source.globalTransform = frame;
        beamline.objects.emplace_back(source);
    }

    double uniform(const double a, const double b) { return std::uniform_real_distribution<double>(a, b)(rng); }

    /// adds `e`, placed relative to the beam's start. The transform goes through a Pose, so equal poses give transforms equal up to round-off
    int add(SurfaceElement e, const Pose& pose, const bool again = false) {
        e.globalTransform = frame * toTransform(pose);
        if (again) e.globalTransform = toTransform(toPose(e.globalTransform));
        beamline.objects.emplace_back(std::move(e));
        return static_cast<int>(beamline.objects.size()) - 1;
    }
};

SurfaceElement losslessMirror(const Area area = RectArea{50, 300}) { return grating(0, 0, area); }

/// upright, facing the beam
Pose upright(const double z) { return {.position = {0, 0, z}, .pitch = PI / 2}; }

/// a mirror at grazing angle `grazing` that faces up, and the other side of it, facing down
Pose facingUp(const double grazing) { return {.position = {0, 0, 1000}, .pitch = grazing}; }
Pose facingDown(const double grazing) { return {.position = {0, 0, 1000}, .roll = PI, .pitch = -grazing}; }

}  // namespace

class Pipeline_SamePlace : public testing::TestWithParam<DeviceType> {};

/// detectors in one plane, shifted and turned in it: each records every ray
TEST_P(Pipeline_SamePlace, DetectorsInOnePlane) {
    for (int i = 0; i < NUM_WORLDS; ++i) {
        World w(i);
        Route all;
        const double z     = w.uniform(10, 1e4);
        const double pitch = w.uniform(0.1, 1.5);
        for (int n = 0; n < 2 + i % 5; ++n) {
            auto detector            = screen(RectArea{200, 400});
            const Pose inPlane       = {.position = {w.uniform(-5, 5), 0, w.uniform(-5, 5)}, .yaw = w.uniform(-3, 3)};
            detector.globalTransform = w.frame * toTransform({.position = {0, 0, z}, .pitch = pitch}) * toTransform(inPlane);
            w.beamline.objects.emplace_back(detector);
            all.push_back(n + 1);
        }
        const Routes expected{{all, NUM_RAYS}};
        for (const bool sequential : {true, false}) {
            const auto routes = routesOf(w.beamline, GetParam(), sequential);
            EXPECT_EQ(routes, expected) << "world " << i << (sequential ? ", sequential: " : ", non-sequential: ") << print(routes);
        }
    }
}

/// a detector in the plane of a slit neither lets rays bypass the slit nor takes any away
TEST_P(Pipeline_SamePlace, DetectorInThePlaneOfASlit) {
    for (int i = 0; i < NUM_WORLDS; ++i) {
        const auto build = [&](const bool withDetector) {
            World w(i, 10, 10);
            const double z = w.uniform(10, 1e4);
            if (withDetector) w.add(screen(), upright(z));
            w.add(element(SlitBehavior{.slitArea = RectArea{5, 5}, .beamstopArea = std::nullopt}), upright(z), true);
            w.add(screen(), upright(z + 1000));
            return w.beamline;
        };
        for (const bool sequential : {true, false}) {
            const auto alone = routesOf(build(false), GetParam(), sequential);
            Routes expected;
            for (const auto& [route, count] : alone) {
                Route withDetector{1};
                for (const int id : route) withDetector.push_back(id + 1);
                expected[withDetector] = count;
            }
            ASSERT_EQ(alone.size(), 2) << print(alone);  // through the slit, and not
            const auto routes = routesOf(build(true), GetParam(), sequential);
            EXPECT_EQ(routes, expected) << "world " << i << (sequential ? ", sequential: " : ", non-sequential: ") << print(routes);
        }
    }
}

/// a detector on a mirror, listed before it, records the incoming beam, and the mirror still reflects all of it
TEST_P(Pipeline_SamePlace, DetectorOnAMirror) {
    const std::vector<std::pair<const char*, Curvature>> curvatures = {{"flat", FlatCurvature{}},
                                                                       {"concave", sphere(50000)},
                                                                       {"convex", sphere(-50000)},
                                                                       {"toroid", toroid(100000, 500)},
                                                                       {"ellipsoid", EllipsoidArms{10000, 5000, DEGREE}}};
    for (const auto& [name, curvature] : curvatures) {
        for (int i = 0; i < NUM_WORLDS; ++i) {
            World w(i, 1, 0.1);
            const Pose pose    = {.position = {0, 0, 10000}, .pitch = DEGREE};
            auto detector      = screen(RectArea{50, 300});
            auto mirror        = losslessMirror();
            detector.curvature = mirror.curvature = curvature;
            w.add(detector, pose);
            w.add(mirror, pose, true);
            w.add(screen(RectArea{20, 20}), upright(12000));  // straight behind, where no light comes
            const Routes expected{{{1, 2}, NUM_RAYS}};
            const auto routes = routesOf(w.beamline, GetParam(), false);
            EXPECT_EQ(routes, expected) << name << ", world " << i << ": " << print(routes);
        }
    }
}

/// far from the source and at the grazing angles of x ray mirrors, round-off along the ray is largest
TEST_P(Pipeline_SamePlace, FarAwayAtGrazingAngles) {
    for (const double z : {1e3, 1e4, 1e5}) {
        for (const double grazing : {3e-2, 3e-3, 3e-4}) {
            World w(1, 1, 0.1 * grazing);
            const Pose pose = {.position = {0, 0, z}, .pitch = grazing};
            w.add(screen(RectArea{50, 1000}), pose);
            w.add(losslessMirror(RectArea{50, 1000}), pose, true);
            const Routes expected{{{1, 2}, NUM_RAYS}};
            for (const bool sequential : {true, false}) {
                const auto routes = routesOf(w.beamline, GetParam(), sequential);
                EXPECT_EQ(routes, expected) << z << " mm, " << grazing << " rad: " << print(routes);
            }
        }
    }
}

/// listed after the mirror, the detector on it is hit by nothing: the mirror comes first, and sends the ray off from its front
TEST_P(Pipeline_SamePlace, DetectorListedAfterItsMirror) {
    for (int i = 0; i < NUM_WORLDS; ++i) {
        World w(i, 1, 0.1);
        const Pose pose = {.position = {0, 0, 1000}, .pitch = DEGREE};
        w.add(losslessMirror(), pose);
        w.add(screen(RectArea{50, 300}), pose, true);
        const auto routes = routesOf(w.beamline, GetParam(), false);
        EXPECT_EQ(routes, (Routes{{{1}, NUM_RAYS}})) << "world " << i << ": " << print(routes);
    }
}

/// a mirror with two sides, made of two back to back: only the side towards the beam counts, whichever is listed first
TEST_P(Pipeline_SamePlace, MirrorWithTwoSides) {
    for (const bool isFrontFirst : {true, false}) {
        for (int i = 0; i < NUM_WORLDS; ++i) {
            World w(i, 1, 0.1);
            const double grazing = w.uniform(0.01, 0.5);
            const int first      = w.add(losslessMirror(), isFrontFirst ? facingUp(grazing) : facingDown(grazing));
            const int second     = w.add(losslessMirror(), isFrontFirst ? facingDown(grazing) : facingUp(grazing));
            const auto routes    = routesOf(w.beamline, GetParam(), false);
            EXPECT_EQ(routes, (Routes{{{isFrontFirst ? first : second}, NUM_RAYS}})) << "world " << i << ": " << print(routes);
        }
    }
}

/// two detectors crossing in a line: a ray through the line, or next to it, hits both
TEST_P(Pipeline_SamePlace, CrossingDetectors) {
    for (const double height : {1.0, 1e-3, 1e-5, 1e-6, 1e-7, 0.0}) {
        for (int i = 0; i < NUM_WORLDS; ++i) {
            World w(i, 1, height);
            w.add(screen(), upright(1000));
            w.add(screen(), {.position = {0, 0, 1000}, .pitch = PI / 4});
            const auto routes = routesOf(w.beamline, GetParam(), false);
            int both          = 0;
            for (const auto& [route, count] : routes)
                if (route == Route{1, 2} || route == Route{2, 1}) both += count;
            EXPECT_EQ(both, NUM_RAYS) << height << " mm around the line, world " << i << ": " << print(routes);
        }
    }
}

/// two mirrors at a right angle send the beam back, and none of it goes straight on through the edge. Within SAME_PLACE of it, a ray may hit
/// only one of them, and leave to the side
TEST_P(Pipeline_SamePlace, RightAngleOfTwoMirrors) {
    const double side   = 100;
    const double offset = side / 2 * std::sqrt(0.5);
    const int behind    = 3;
    for (const double height : {1.0, 1e-3, 1e-5, 1e-6}) {
        for (int i = 0; i < NUM_WORLDS; ++i) {
            World w(i, 1, height);
            w.add(losslessMirror(RectArea{50, side}), {.position = {0, -offset, 1000 - offset}, .pitch = PI / 4});
            w.add(losslessMirror(RectArea{50, side}), {.position = {0, offset, 1000 - offset}, .roll = PI, .pitch = PI / 4});
            w.add(screen(RectArea{500, 500}), upright(1001));
            const auto routes = routesOf(w.beamline, GetParam(), false);
            for (const auto& [route, count] : routes) {
                const bool isReflected = !route.empty() && route.back() != behind;
                const bool isBack      = route == Route{1, 2} || route == Route{2, 1};
                EXPECT_TRUE(height == 1.0 ? isBack : isReflected) << height << " mm around the edge, world " << i << ": " << print(routes);
            }
        }
    }
}

/// mirrors in all directions through one point, and every ray through this point: none goes round and round in there
TEST_P(Pipeline_SamePlace, NoMoreHitsThanElements) {
    for (int i = 0; i < 100; ++i) {
        World w(i, 0, 0);
        const size_t numMirrors = 2 + i % 9;
        for (size_t n = 0; n < numMirrors; ++n)
            w.add(losslessMirror(RectArea{50, 50}),
                  {.position = {0, 0, 1000}, .roll = w.uniform(-3, 3), .pitch = w.uniform(-1.5, 1.5), .yaw = w.uniform(-1, 1)});
        for (const auto& [route, count] : routesOf(w.beamline, GetParam(), false)) {
            EXPECT_LE(route.size(), numMirrors) << "world " << i;
            auto once = route;
            std::sort(once.begin(), once.end());
            EXPECT_EQ(std::adjacent_find(once.begin(), once.end()), once.end()) << "world " << i << ": an element was hit twice";
        }
    }
}

/// traceBeam finds the same hits as the tracer
TEST_P(Pipeline_SamePlace, BeamAgrees) {
    for (int i = 0; i < NUM_WORLDS; ++i) {
        World w(i, 0, 0);
        const double grazing = w.uniform(0.01, 0.5);
        w.add(losslessMirror(), facingDown(grazing));
        w.add(screen(RectArea{50, 300}), facingUp(grazing));
        w.add(losslessMirror(), facingUp(grazing), true);
        const auto routes = routesOf(w.beamline, GetParam(), false);
        EXPECT_EQ(routes, (Routes{{{2, 3}, NUM_RAYS}})) << "world " << i << ": " << print(routes);
        EXPECT_EQ(idsOf(traceBeam(w.beamline)), (Route{2, 3})) << "world " << i;
    }
}

INSTANTIATE_TEST_SUITE_P(, Pipeline_SamePlace, testing::ValuesIn(backends()), backendName);
