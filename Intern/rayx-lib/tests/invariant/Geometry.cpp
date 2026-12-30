#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <optional>
#include <string>

#include "invariant/InvariantHelpers.h"
#include "support/Backends.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;
using namespace rayx::test::invariant;

namespace {

constexpr int NUM_RAYS = 5000;

/// 1e-12: unit vectors after a few rotations and a reflection, double round-off on numbers of order 1
constexpr double DIR_TOL = 1e-12;
/// 1e-9 mm: double round-off on positions at metre distances (eps * 1e3 mm ~ 2e-13 mm, with ample margin)
constexpr double FLAT_POS_TOL = 1e-9;
/**
 *  1 nm for curved surfaces: an intersection with a quadric of radius ~1e4 mm involves cancellation in the quadratic
 *  (or an iterative solve for a toroid), which costs a few orders of magnitude over plain round-off, but a miss of
 *  more than a nanometre is a real error in the hit point, not round-off.
 */
constexpr double CURVED_POS_TOL = 1e-6;

/// the emitted ray of a path as a global line: origin and direction
struct GlobalRay {
    glm::dvec3 origin, direction;
};

GlobalRay emitted(const Rays& rays, const std::vector<glm::dmat4>& transforms, const std::vector<int>& events) {
    const int e0 = events.front();
    return {globalPosition(rays, transforms, e0), globalDirection(rays, transforms, e0)};
}

/// the event of `events` recorded at object `objectId`, or -1
int eventAt(const Rays& rays, const std::vector<int>& events, const int objectId) {
    for (const int e : events)
        if (rays.objectId[e] == objectId) return e;
    return -1;
}

/// where a global ray meets the local plane y = 0 of an element, in that element's frame; nullopt if it never does
std::optional<glm::dvec3> hitOnLocalPlane(const GlobalRay& ray, const glm::dmat4& element) {
    const auto o = toLocalPoint(element, ray.origin);
    const auto d = toLocalDir(element, ray.direction);
    if (d.y == 0) return std::nullopt;
    const double t = -o.y / d.y;
    if (t <= 0) return std::nullopt;
    return o + t * d;
}

}  // namespace

// ---- reflection ----

class Invariant_Mirror : public testing::TestWithParam<DeviceType> {};

/**
 *  Law of reflection on a flat mirror, for several grazing angles and rolls of the mirror about the beam axis: in the
 *  mirror frame the surface normal is n = (0, 1, 0), so the outgoing direction is out = in - 2 (in . n) n. The incident
 *  direction follows from the recorded emission direction and the mirror's transform (the source sits at the origin
 *  with the identity transform, so its frame is the global one). Also, every hit lies on the plane y = 0.
 *  Assumption: the direction recorded at a mirror event is the outgoing one.
 */
TEST_P(Invariant_Mirror, LawOfReflectionOnFlatMirror) {
    struct Geometry {
        double grazing, roll;
    };
    for (const auto g : {Geometry{0.01, 0.0}, Geometry{0.05, 0.4}, Geometry{0.3, -1.0}, Geometry{1.2, 2.5}}) {
        SCOPED_TRACE("grazing " + std::to_string(g.grazing) + ", roll " + std::to_string(g.roll));
        Beamline b;
        b.objects.push_back(spreadSource(NUM_RAYS));
        b.objects.push_back(surface(rigidMotion({0, 0, 1}, g.roll, {0, 0, 0}) * mirrorAt({0, 0, 1000}, g.grazing), goldMirror()));
        const auto transforms = transformsOf(b);
        const auto rays       = trace(b, GetParam());

        int hits = 0;
        for (const auto& [id, events] : groupPaths(rays)) {
            const int e = eventAt(rays, events, 1);
            if (e < 0 || rays.eventType[e] != EventType::HitElement) continue;
            ++hits;
            const auto in       = toLocalDir(transforms[1], emitted(rays, transforms, events).direction);
            const auto expected = reflect(in, {0, 1, 0});
            const auto out      = direction(rays, e);
            ASSERT_LT(in.y, 0.0) << "the beam arrives from above the surface";
            ASSERT_NEAR(out.x, expected.x, DIR_TOL) << "path " << id;
            ASSERT_NEAR(out.y, expected.y, DIR_TOL) << "path " << id;
            ASSERT_NEAR(out.z, expected.z, DIR_TOL) << "path " << id;
            ASSERT_NEAR(rays.positionY[e], 0.0, FLAT_POS_TOL) << "path " << id << ": a flat surface is the plane y = 0";
        }
        EXPECT_GT(hits, NUM_RAYS / 2) << "an unlimited mirror in the beam should be hit";
    }
}

/**
 *  A ray parallel to a flat surface never crosses it, so it misses: beside the surface, and also when it runs exactly in
 *  the surface, where no single point is the hit. It must not be recorded at infinity or NaN.
 */
TEST_P(Invariant_Mirror, RaysParallelToAFlatSurfaceMiss) {
    for (const double height : {0.0, 1.0, -1.0}) {
        for (const auto& area : {Area{UnlimitedArea{}}, Area{RectArea{10, 10}}, Area{EllipseArea{10, 10}}, Area{TrapezoidArea{10, 10, 10}}}) {
            SCOPED_TRACE("height " + std::to_string(height) + ", area " + std::to_string(area.index()));
            Beamline b;
            b.objects.push_back(pointSource(1));
            b.objects.push_back(surface(placeRotatedAboutX({0, height, 1000}, 0.0), goldMirror(), FlatCurvature{}, area));
            const auto rays = trace(b, GetParam());
            EXPECT_EQ(rays.size(), 1) << "only the emission";
        }
    }
}

namespace {

/// traces a single curved gold mirror at 0.05 rad grazing, 1 m from the source
struct CurvedRun {
    Rays rays;
    std::vector<glm::dmat4> transforms;
};

CurvedRun traceCurved(const Curvature& curvature, const DeviceType device) {
    Beamline b;
    b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), 0.01));
    b.objects.push_back(surface(mirrorAt({0, 0, 1000}, 0.05), goldMirror(), curvature));
    return {trace(b, device), transformsOf(b)};
}

}  // namespace

/**
 *  Hits on a sphere lie on the sphere, and reflect by the law of reflection about the local normal.
 *  Assumption: a sphere of radius R touches the local xz plane at the origin with normal +y. Its centre is at (0, R, 0):
 *  for R > 0 on the side the beam arrives from, so it is concave (the usual convention for a focusing mirror), for R < 0
 *  on the other side, so it is convex. Then |p - c| = |R| at every hit, and the normal there is (c - p) / R.
 *  A line meets a sphere twice. The mirror is the side that touches the plane, where the beam is aimed at; the chief ray
 *  meets the other side a chord of 2 |R| sin(0.05) away. The beam is narrow enough for every hit to be closer than half
 *  the chord: at most 3 mm high, it covers about 3 mm / sin(0.05) = 60 mm to either side.
 */
TEST_P(Invariant_Mirror, SphereHitsLieOnSurfaceAndReflect) {
    for (const double R : {5000.0, -5000.0}) {
        SCOPED_TRACE("radius " + std::to_string(R));
        const auto run   = traceCurved(SphereCurvature{R}, GetParam());
        const auto& rays = run.rays;
        const glm::dvec3 centre(0, R, 0);
        int hits = 0;
        for (const auto& [id, events] : groupPaths(rays)) {
            const int e = eventAt(rays, events, 1);
            if (e < 0 || rays.eventType[e] != EventType::HitElement) continue;
            ++hits;
            const auto p = position(rays, e);
            ASSERT_NEAR(glm::length(p - centre), std::abs(R), CURVED_POS_TOL) << "path " << id << " hit at " << p.x << " " << p.y << " " << p.z;
            ASSERT_LT(glm::length(p), std::abs(R) * std::sin(0.05)) << "path " << id << " hit the far side at " << p.x << " " << p.y << " " << p.z;
            const auto n        = (centre - p) / R;
            const auto in       = toLocalDir(run.transforms[1], emitted(rays, run.transforms, events).direction);
            const auto expected = reflect(in, n);
            const auto out      = direction(rays, e);
            ASSERT_NEAR(glm::length(out - expected), 0.0, 1e-9) << "path " << id;
        }
        EXPECT_GT(hits, NUM_RAYS / 2);
    }
}

/**
 *  Hits on a toroid lie on the torus, on the side of it that touches the element's plane, and reflect about its normal.
 *  Assumption: the toroid touches the local xz plane at the origin with normal +y; the long radius R is the radius of
 *  the meridional section (the yz plane, along the beam), the short radius rho that of the sagittal section (the xy
 *  plane), both centres on +y for Concave, both on -y for Convex; a radius below 0 puts its centre on the other side.
 *  With both signed so, that is the torus (r - |R - rho|)^2 + x^2 = rho^2 with r = sqrt((y - R)^2 + z^2);
 *  sqrt((r - |R - rho|)^2 + x^2) - |rho| is the signed distance to it.
 *  From grazing to normal incidence every ray hits: the beam is narrow against both radii, and at most 2 mm high, less than the
 *  R theta^2 / 2 = 6 mm above the chief ray at which it would pass over the convex ones at 0.05 rad.
 */
TEST_P(Invariant_Mirror, ToroidHitsLieOnSurfaceAndReflect) {
    struct Case {
        double longRadius, shortRadius;
        ToroidType type;
    };
    for (const auto& c : {Case{20000, 50, ToroidType::Concave}, Case{20000, 50, ToroidType::Convex}, Case{-20000, 50, ToroidType::Concave},
                          Case{-20000, 50, ToroidType::Convex}, Case{1000, 1000, ToroidType::Concave}, Case{5000, 5000, ToroidType::Convex}}) {
        const double sign = c.type == ToroidType::Concave ? 1 : -1;
        const double R = sign * c.longRadius, rho = sign * c.shortRadius, a = std::abs(R - rho);
        for (const double grazing : {0.05, 0.3, 0.8, 1.3, PI / 2}) {
            SCOPED_TRACE("R " + std::to_string(R) + ", rho " + std::to_string(rho) + ", grazing " + std::to_string(grazing));
            Beamline b;
            b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), 0.002));
            b.objects.push_back(surface(mirrorAt({0, 0, 2000}, grazing), goldMirror(), ToroidCurvature{c.longRadius, c.shortRadius, c.type}));
            const auto transforms = transformsOf(b);
            const auto rays       = trace(b, GetParam());

            int hits = 0;
            // the worst miss over all hits, so that a failure shows how far off the surface the hits are, not just the first
            double worstDistance = 0;
            glm::dvec3 worstHit(0);
            for (const auto& [id, events] : groupPaths(rays)) {
                const int e = eventAt(rays, events, 1);
                if (e < 0) continue;
                ++hits;
                const auto p          = position(rays, e);
                const double r        = std::hypot(p.y - R, p.z);
                const double distance = std::hypot(r - a, p.x) - std::abs(rho);
                if (std::abs(distance) > std::abs(worstDistance)) worstDistance = distance, worstHit = p;
                ASSERT_LT(glm::length(p), 5 / std::sin(grazing)) << "path " << id << " hit another part of the torus";

                // the gradient of (r - a)^2 + x^2 - rho^2, up to a factor 2
                const glm::dvec3 grad(p.x, (r - a) * (p.y - R) / r, (r - a) * p.z / r);
                const auto in       = toLocalDir(transforms[1], emitted(rays, transforms, events).direction);
                const auto expected = reflect(in, glm::normalize(grad));
                ASSERT_NEAR(glm::length(direction(rays, e) - expected), 0.0, 1e-9) << "path " << id;
            }
            EXPECT_NEAR(worstDistance, 0.0, CURVED_POS_TOL) << "worst hit at " << worstHit.x << " " << worstHit.y << " " << worstHit.z;
            EXPECT_EQ(hits, NUM_RAYS);
        }
    }
}

/// a toroid ends at x = +-shortRadius: a ray beyond passes it
TEST_P(Invariant_Mirror, RaysBesideAToroidMiss) {
    const double rho = 50;
    for (const auto type : {ToroidType::Concave, ToroidType::Convex}) {
        for (const double x : {0.0, 45.0, -49.0, 51.0, 60.0, -200.0}) {
            for (const double grazing : {0.3, PI / 2}) {
                SCOPED_TRACE((type == ToroidType::Concave ? "concave, x = " : "convex, x = ") + std::to_string(x) + ", grazing " +
                             std::to_string(grazing));
                Beamline b;
                auto source      = pointSource(1);
                source.rayOrigin = {x, 0.0, 0.0};
                b.objects.push_back(source);
                b.objects.push_back(surface(mirrorAt({0, 0, 1000}, grazing), goldMirror(), ToroidCurvature{5000, rho, type}));
                EXPECT_EQ(trace(b, GetParam()).size(), std::abs(x) < rho ? 2 : 1);
            }
        }
    }
}

/**
 *  No ray misses an unlimited toroid it is aimed at, however large the toroid is. Rounding in the equation of the surface
 *  grows with the long radius; if the search for the hit gives up over it, flux is lost without a message.
 *  The beam is narrow against the short radius, so all of it reaches the surface.
 */
TEST_P(Invariant_Mirror, LargeToroidsLoseNoRay) {
    // collimating toroids at 1 degree grazing: R = 2 p / sin(theta), rho = 2 p sin(theta)
    const double theta = glm::radians(1.0);
    for (const double p : {1000.0, 3000.0, 10000.0, 20000.0}) {
        for (const auto type : {ToroidType::Concave, ToroidType::Convex}) {
            SCOPED_TRACE("distance " + std::to_string(p) + (type == ToroidType::Concave ? ", concave" : ", convex"));
            const ToroidCurvature toroid{2 * p / std::sin(theta), 2 * p * std::sin(theta), type};
            Beamline b;
            b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), 1e-4));
            b.objects.push_back(surface(mirrorAt({0, 0, p}, theta), goldMirror(), toroid));
            const auto rays = trace(b, GetParam());

            const auto hits = std::count(rays.eventType.begin(), rays.eventType.end(), EventType::HitElement);
            EXPECT_EQ(hits, NUM_RAYS);
        }
    }
}

/**
 *  Hits on a cubic lie on the surface F = 0 and reflect about its gradient, with
 *      F = a11 x^2 + a22 y^2 + a33 z^2 + 2 (a12 x y + a13 x z + a23 y z + a14 x + a24 y + a34 z) + a44
 *          + b12 x^2 y + b13 x^2 z + b21 x y^2 + b23 y^2 z + b31 x z^2 + b32 y z^2,
 *  given in a frame that is rotated about x by psi: y' = y cos psi - z sin psi, z' = z cos psi + y sin psi.
 *
 *  The surface is a sphere of radius 5000 mm, with terms of third order that move it by a few percent of its depth where
 *  the beam hits. It is met grazing, steeply and nearly head on, along z and mostly along x, so that rays travel mainly
 *  along each of the three axes.
 */
TEST_P(Invariant_Mirror, CubicHitsLieOnSurfaceAndReflect) {
    for (const double psi : {0.0, 0.01}) {
        const CubicCurvature c{.a11 = 1,
                               .a12 = 0.01,
                               .a13 = 0.02,
                               .a14 = 0,
                               .a22 = 1,
                               .a23 = 0.03,
                               .a24 = -5000,
                               .a33 = 1,
                               .a34 = 0,
                               .a44 = 0,
                               .b12 = 0.02,
                               .b13 = 0.01,
                               .b21 = 0.03,
                               .b23 = 0.02,
                               .b31 = 0.01,
                               .b32 = 0.03,
                               .psi = psi};
        const auto valueAndGradient = [&](const glm::dvec3 p) {
            const double cosPsi = std::cos(psi), sinPsi = std::sin(psi);
            const double x = p.x, y = p.y * cosPsi - p.z * sinPsi, z = p.z * cosPsi + p.y * sinPsi;
            const double value = c.a11 * x * x + c.a22 * y * y + c.a33 * z * z +
                                 2 * (c.a12 * x * y + c.a13 * x * z + c.a23 * y * z + c.a14 * x + c.a24 * y + c.a34 * z) + c.a44 + c.b12 * x * x * y +
                                 c.b13 * x * x * z + c.b21 * x * y * y + c.b23 * y * y * z + c.b31 * x * z * z + c.b32 * y * z * z;
            const double fx = 2 * (c.a11 * x + c.a12 * y + c.a13 * z + c.a14) + 2 * c.b12 * x * y + 2 * c.b13 * x * z + c.b21 * y * y + c.b31 * z * z;
            const double fy = 2 * (c.a12 * x + c.a22 * y + c.a23 * z + c.a24) + c.b12 * x * x + 2 * c.b21 * x * y + 2 * c.b23 * y * z + c.b32 * z * z;
            const double fz = 2 * (c.a13 * x + c.a23 * y + c.a33 * z + c.a34) + c.b13 * x * x + c.b23 * y * y + 2 * c.b31 * x * z + 2 * c.b32 * y * z;
            return std::pair(value, glm::dvec3(fx, fy * cosPsi + fz * sinPsi, fz * cosPsi - fy * sinPsi));
        };

        for (const double grazing : {0.05, 0.8, 1.5}) {
            for (const double turn : {0.0, 1.3}) {
                SCOPED_TRACE("psi " + std::to_string(psi) + ", grazing " + std::to_string(grazing) + ", turned by " + std::to_string(turn));
                Beamline b;
                b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), 0.004));
                // turned about its own normal
                b.objects.push_back(surface(mirrorAt({0, 0, 1000}, grazing) * rigidMotion({0, 1, 0}, turn, {0, 0, 0}), goldMirror(), c));
                const auto transforms = transformsOf(b);
                const auto rays       = trace(b, GetParam());

                int hits = 0;
                for (const auto& [id, events] : groupPaths(rays)) {
                    const int e = eventAt(rays, events, 1);
                    if (e < 0) continue;
                    ++hits;
                    const auto p                 = position(rays, e);
                    const auto [value, gradient] = valueAndGradient(p);
                    ASSERT_NEAR(value / glm::length(gradient), 0.0, CURVED_POS_TOL)
                        << "distance to the surface at " << p.x << " " << p.y << " " << p.z;
                    const auto ray = emitted(rays, transforms, events);
                    const auto v   = globalPosition(rays, transforms, e) - ray.origin;
                    ASSERT_NEAR(glm::length(v - glm::dot(v, ray.direction) * ray.direction), 0.0, FLAT_POS_TOL) << "the hit lies on the ray";
                    const auto expected = reflect(toLocalDir(transforms[1], ray.direction), glm::normalize(gradient));
                    ASSERT_NEAR(glm::length(direction(rays, e) - expected), 0.0, 1e-9) << "path " << id;
                }
                EXPECT_EQ(hits, NUM_RAYS);
            }
        }
    }
}

/// a surface behind the ray is not hit, whatever its shape
TEST_P(Invariant_Mirror, SurfacesBehindTheRayAreMissed) {
    CubicCurvature cubic{};
    cubic.a11 = cubic.a22 = cubic.a33 = 1;
    cubic.a24                         = -5000;
    cubic.b32                         = 0.01;
    for (const auto& curvature : {Curvature{FlatCurvature{}}, Curvature{SphereCurvature{5000}},
                                  Curvature{ToroidCurvature{5000, 50, ToroidType::Concave}}, Curvature{cubic}}) {
        SCOPED_TRACE("curvature " + std::to_string(curvature.index()));
        Beamline b;
        b.objects.push_back(spreadSource(100, placeRotatedAboutX({0, 0, 2000}, 0.0)));
        b.objects.push_back(surface(mirrorAt({0, 0, 1000}, 0.05), goldMirror(), curvature, RectArea{100, 100}));
        EXPECT_EQ(trace(b, GetParam()).size(), 100) << "only the emissions";
    }
}

/**
 *  An element's front is its +y side. A ray that hits it from behind ends there as Absorbed: whatever the element does and
 *  whatever its shape, at any angle, in both modes. The event keeps the direction and the field the ray arrives with, and its
 *  position lies on the element, near its origin: not on the far side of a closed shape.
 */
TEST_P(Invariant_Mirror, HitsFromBehindAreAbsorbed) {
    const std::pair<const char*, Behavior> behaviors[] = {
        {"detector", DetectorBehavior{}},
        {"slit", SlitBehavior{RectArea{1000, 1000}, std::nullopt}},
        {"foil", FoilBehavior{materials::bulk::Be, 1.0, {}}},
        {"mirror", goldMirror()},
        {"grating", GratingBehavior{.diffractionOrder = 1, .lineDensity = 100, .vls = {}}},
        {"zone plate", RzpBehavior{0, 0, 0, -1, -1, 0, 12.4, 0, 1000, 1000, 1000, 1000, 0.1, 0.12}},
        {"crystal", CrystalBehavior{0.62712, 0.16019, 0.05, 113.681, 1.730, 43.850, -42.119, 42.119, 43.850}},
    };
    CubicCurvature cubic{};
    cubic.a11 = cubic.a22 = cubic.a33                    = 1;
    cubic.a24                                            = -5000;
    cubic.b32                                            = 0.01;
    const std::pair<const char*, Curvature> curvatures[] = {
        {"flat", FlatCurvature{}},
        {"concave sphere", SphereCurvature{5000}},
        {"convex sphere", SphereCurvature{-5000}},
        {"cylinder along z", CylinderCurvature{CylinderDirection::LongRadiusR, 5000, 0, 0, 0}},
        {"cylinder along x", CylinderCurvature{CylinderDirection::ShortRadiusRho, 500, 0, 0, 0}},
        {"ellipsoid", EllipsoidCurvature{2000, 1000, std::sqrt(2000.0 * 1000) * std::sin(0.3), 1500, 0.3, FigureRotation::Yes, 1}},
        {"paraboloid", ParaboloidCurvature{1000, 2000 * std::sin(0.3) * std::sin(0.3), 0, 0.3, 1}},
        {"cone", ConeCurvature{0.3, 2000, 1000, 100}},
        {"concave toroid", ToroidCurvature{5000, 500, ToroidType::Concave}},
        {"convex toroid", ToroidCurvature{5000, 500, ToroidType::Convex}},
        {"cubic", cubic},
    };

    constexpr int numRays = 50;
    for (const double grazing : {0.1, 0.8, PI / 2}) {
        // turned about its local z by half a turn, so that the beam arrives at its back
        const auto transform = mirrorAt({0, 0, 1000}, grazing) * rigidMotion({0, 0, 1}, PI, {0, 0, 0});
        for (const auto& [behaviorName, behavior] : behaviors) {
            for (const auto& [curvatureName, curvature] : curvatures) {
                for (const bool sequential : {true, false}) {
                    SCOPED_TRACE(std::string(behaviorName) + ", " + curvatureName + ", grazing " + std::to_string(grazing) +
                                 (sequential ? ", sequential" : ", non-sequential"));
                    Beamline b;
                    b.objects.push_back(spreadSource(numRays, glm::dmat4(1.0), 0.002));
                    b.objects.push_back(surface(transform, behavior, curvature, RectArea{100, 100}));
                    b.objects.push_back(detector(screenAt({0, 0, 3000})));
                    const auto transforms = transformsOf(b);

                    auto params = TraceParams{.seed             = 1,
                                              .traceMode        = TraceModeSequential{},
                                              .objectRecordMask = {},
                                              .attrRecordMask   = RayAttrMask::All,
                                              .maxBatchSize     = std::nullopt};
                    if (!sequential) params.traceMode = TraceModeNonSequential{.maxEvents = std::nullopt};
                    const auto rays = Tracer(DeviceConfig(GetParam())).trace(b, params);

                    ASSERT_EQ(rays.size(), 2 * numRays) << "the emissions and the hits from behind";
                    for (const auto& [id, events] : groupPaths(rays)) {
                        const int e = events.at(1);
                        ASSERT_EQ(rays.objectId[e], 1);
                        ASSERT_EQ(rays.eventType[e], EventType::Absorbed);
                        ASSERT_EQ(rays.order[e], 0);
                        const auto ray = emitted(rays, transforms, events);
                        ASSERT_NEAR(glm::length(globalDirection(rays, transforms, e) - ray.direction), 0.0, DIR_TOL);
                        ASSERT_NEAR(intensity(field(rays, e)), 1.0, 1e-12);
                        ASSERT_LT(glm::length(position(rays, e)), 5 / std::sin(grazing));
                    }
                }
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(, Invariant_Mirror, testing::ValuesIn(backends()), backendName);

// ---- areas ----

class Invariant_Area : public testing::TestWithParam<DeviceType> {};

namespace {

/// a source of a single ray that starts at `origin` towards `target`
PointSource singleRay(const glm::dvec3 origin, const glm::dvec3 target) {
    const auto z        = glm::normalize(target - origin);
    const auto x        = glm::normalize(glm::cross(std::abs(z.x) < 0.9 ? glm::dvec3(1, 0, 0) : glm::dvec3(0, 1, 0), z));
    auto ray            = pointSource(1);
    ray.globalTransform = glm::dmat4(glm::dvec4(x, 0), glm::dvec4(glm::cross(z, x), 0), glm::dvec4(z, 0), glm::dvec4(origin, 1));
    return ray;
}

/// traces a single ray to `element`: its event there, or nullopt if it misses
struct SingleHit {
    glm::dvec3 position;
    EventType eventType;
};
std::optional<SingleHit> hitOf(const glm::dvec3 origin, const glm::dvec3 target, const SurfaceElement& element, const DeviceType device) {
    Beamline b;
    b.objects.push_back(singleRay(origin, target));
    b.objects.push_back(element);
    const auto rays = trace(b, device);
    const auto hits = eventsAt(rays, 1);
    if (hits.empty()) return std::nullopt;
    return SingleHit{position(rays, hits[0]), rays.eventType[hits[0]]};
}

}  // namespace

/**
 *  A convex shape without an area is a whole body: from outside, a ray from any direction is reflected where it first meets the
 *  body, below and at its sides as well as on top. From inside, any ray is absorbed. Each body is x^T M x < 1 about its centre,
 *  its topmost point at the element's origin.
 */
TEST_P(Invariant_Mirror, ConvexBodiesReflectFromEveryDirection) {
    constexpr double R = 10;

    // the ellipsoid of half axes 10, 20, 30, once with each sign: its front is where the left hand side rises, or falls
    QuadricCurvature ellipsoid{};
    ellipsoid.icurv = -1;
    ellipsoid.a11   = 1.0 / 100;
    ellipsoid.a22   = 1.0 / 400;
    ellipsoid.a24   = 20.0 / 400;
    ellipsoid.a33   = 1.0 / 900;
    auto negated    = ellipsoid;
    negated.icurv   = 1;
    for (double* a : {&negated.a11, &negated.a22, &negated.a24, &negated.a33}) *a *= -1;

    struct Body {
        const char* name;
        Curvature curvature;
        double height;  ///< its centre is at y = -height
        glm::dvec3 m;   ///< the diagonal of M
    };
    const Body bodies[] = {
        {"ball", SphereCurvature{-R}, R, glm::dvec3(1 / (R * R))},
        {"rod along x", CylinderCurvature{CylinderDirection::LongRadiusR, -R, 0, 0, 0}, R, glm::dvec3(0, 1 / (R * R), 1 / (R * R))},
        {"rod along z", CylinderCurvature{CylinderDirection::ShortRadiusRho, -R, 0, 0, 0}, R, glm::dvec3(1 / (R * R), 1 / (R * R), 0)},
        {"ellipsoid", ellipsoid, 20, glm::dvec3(1.0 / 100, 1.0 / 400, 1.0 / 900)},
        {"ellipsoid, negated", negated, 20, glm::dvec3(1.0 / 100, 1.0 / 400, 1.0 / 900)},
    };
    const std::pair<const char*, Behavior> behaviors[] = {
        {"mirror", goldMirror()},
        {"grating, order 0", GratingBehavior{.diffractionOrder = 0, .lineDensity = 100, .vls = {}}},
    };

    // directions spread evenly over the sphere
    constexpr int numRays = 300;
    const auto spread     = [](const int i) {
        const double y = 1 - (2 * i + 1.0) / numRays, phi = i * PI * (3 - std::sqrt(5.0));
        return glm::dvec3(std::sqrt(1 - y * y) * std::cos(phi), y, std::sqrt(1 - y * y) * std::sin(phi));
    };

    for (const auto& body : bodies) {
        for (const auto& [behaviorName, behavior] : behaviors) {
            for (const bool outside : {true, false}) {
                SCOPED_TRACE(std::string(body.name) + ", " + behaviorName + (outside ? ", from outside" : ", from inside"));
                const auto centre = glm::dvec3(0, -body.height, 0);

                // the element is not at the world's origin. Its rays head for points well inside the body
                const auto transform = mirrorAt({3, -5, 100}, 0.7);
                Beamline b;
                std::vector<GlobalRay> local;
                for (int i = 0; i < numRays; ++i) {
                    const auto target = centre + 6.0 * spread((i * 37 + 11) % numRays);
                    const auto start  = (outside ? 200.0 : 2.0) * spread(i);
                    const auto origin = centre + start;
                    if (outside && glm::dot(start, body.m * start) < 1) continue;  // within the rod, which has no ends
                    local.push_back({origin, glm::normalize(target - origin)});
                    b.objects.push_back(singleRay(glm::dvec3(transform * glm::dvec4(origin, 1)), glm::dvec3(transform * glm::dvec4(target, 1))));
                }
                const int numSources = static_cast<int>(local.size());
                ASSERT_GT(numSources, 0.9 * numRays);
                b.objects.push_back(surface(transform, behavior, body.curvature));
                const auto rays = trace(b, GetParam(), {.sequential = false});

                ASSERT_EQ(eventsAt(rays, numSources).size(), numSources) << "every ray hits once";
                for (const auto& [id, events] : groupPaths(rays)) {
                    const int e              = events.at(1);
                    const auto [origin, dir] = local[rays.objectId[events[0]]];

                    // the crossing into the body from outside, out of it from inside
                    const auto o      = origin - centre;
                    const double qa   = glm::dot(dir, body.m * dir);
                    const double qb   = glm::dot(o, body.m * dir);
                    const double qc   = glm::dot(o, body.m * o) - 1;
                    const double root = std::sqrt(qb * qb - qa * qc);
                    const auto hit    = origin + dir * ((-qb + (outside ? -root : root)) / qa);
                    ASSERT_NEAR(glm::length(position(rays, e) - hit), 0.0, CURVED_POS_TOL) << "path " << id;

                    const auto normal = glm::normalize(body.m * (hit - centre));
                    ASSERT_EQ(rays.eventType[e], outside ? EventType::HitElement : EventType::Absorbed) << "normal " << normal.y;
                    ASSERT_NEAR(glm::length(direction(rays, e) - (outside ? reflect(dir, normal) : dir)), 0.0, 1e-9) << "path " << id;
                }
            }
        }
    }
}

/**
 *  An area bounds x and z only. A shape with one is the half at its origin, as is every shape that is not a convex body: the
 *  other half is not there, and of the half the ray takes the first hit.
 */
TEST_P(Invariant_Mirror, ShapesWithAnAreaAreTheirHalfAtTheOrigin) {
    const auto element = [](const Curvature& curvature, const Area& area) { return surface(glm::dmat4(1.0), goldMirror(), curvature, area); };
    const auto expect  = [&](const std::optional<SingleHit>& hit, const EventType type, const double y) {
        ASSERT_TRUE(hit);
        EXPECT_EQ(hit->eventType, type);
        EXPECT_NEAR(hit->position.y, y, CURVED_POS_TOL);
    };
    const auto device = GetParam();

    {
        SCOPED_TRACE("the upper half of a ball R = 10");
        const auto cap = element(SphereCurvature{-10}, RectArea{100, 100});
        expect(hitOf({0, 50, 0}, {0, 0, 0}, cap, device), EventType::HitElement, 0);
        expect(hitOf({0, -6, -50}, {0, -6, 0}, cap, device), EventType::HitElement, -6);  // enters at the side, and leaves as far away
        // slightly upwards, along y = z / 10 - 4
        expect(hitOf({0, -9, -50}, {0, -4, 0}, cap, device), EventType::HitElement, -4 - 0.1 * (0.6 + std::sqrt(0.36 + 1.01 * 64)) / 1.01);
        expect(hitOf({0, -70, 0}, {0, 0, 0}, cap, device), EventType::Absorbed, 0);
        EXPECT_FALSE(hitOf({0, -14, -50}, {0, -14, 0}, cap, device)) << "the lower half";
    }
    {
        SCOPED_TRACE("a hollow half ball R = 10");
        for (const auto& area : {Area{UnlimitedArea{}}, Area{RectArea{100, 100}}}) {
            const auto bowl = element(SphereCurvature{10}, area);
            expect(hitOf({0, 50, 0}, {0, 0, 0}, bowl, device), EventType::HitElement, 0);
            expect(hitOf({0, -50, 0}, {0, 0, 0}, bowl, device), EventType::Absorbed, 0);
        }
    }
    {
        // the ray to the origin passes the bowl's rim, at z = -2 R sin(0.1) cos(0.1), from behind
        SCOPED_TRACE("a flat ray to a hollow half ball R = 5000");
        const auto origin = glm::dvec3(0, 3000 * std::sin(0.1), -3000 * std::cos(0.1));
        expect(hitOf(origin, {0, 0, 0}, element(SphereCurvature{5000}, UnlimitedArea{}), device), EventType::HitElement, 0);
        expect(hitOf(origin, {0, 0, 0}, element(SphereCurvature{5000}, RectArea{100, 1000}), device), EventType::HitElement, 0);
        const double rim = 2 * 5000 * std::sin(0.1) * std::sin(0.1);
        expect(hitOf(origin, {0, 0, 0}, element(SphereCurvature{5000}, RectArea{100, 3000}), device), EventType::Absorbed, rim);
    }
    {
        // x^2 + z^2 - (y - 10)^2 + 100 = 0: one half bulges up to the origin, the other hangs at y = 20 above it
        SCOPED_TRACE("a hyperboloid");
        QuadricCurvature hyperboloid{};
        hyperboloid.icurv = -1;
        hyperboloid.a11 = hyperboloid.a33 = 1;
        hyperboloid.a22                   = -1;
        hyperboloid.a24                   = 10;
        expect(hitOf({0, 50, 0}, {0, 0, 0}, element(hyperboloid, UnlimitedArea{}), device), EventType::HitElement, 0);
        expect(hitOf({0, 10, 0}, {0, 0, 0}, element(hyperboloid, UnlimitedArea{}), device), EventType::HitElement, 0);
        EXPECT_FALSE(hitOf({0, 10, 0}, {0, 20, 0}, element(hyperboloid, UnlimitedArea{}), device)) << "the other half";
    }
}

namespace {

/**
 *  traces a wide beam onto a flat mirror of limited `area` (0.05 rad grazing, 1 m away) and a detector behind it, and
 *  checks every ray against straight-line geometry: if its line meets the mirror plane inside the area (`inside`),
 *  the ray hits the mirror there; otherwise it records no hit at the mirror, and if it is traced on at all, it reaches
 *  the detector undeflected.
 */
template <typename Inside>
void checkArea(const Area& area, Inside inside, const DeviceType device) {
    Beamline b;
    b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), 0.04));
    b.objects.push_back(surface(mirrorAt({0, 0, 1000}, 0.05), goldMirror(), FlatCurvature{}, area));
    b.objects.push_back(detector(screenAt({0, 0, 3000})));
    const auto transforms = transformsOf(b);
    const auto rays       = trace(b, device);

    int hitCount = 0, missCount = 0;
    for (const auto& [id, events] : groupPaths(rays)) {
        const auto ray      = emitted(rays, transforms, events);
        const auto expected = hitOnLocalPlane(ray, transforms[1]);
        const int e         = eventAt(rays, events, 1);
        if (expected && inside(*expected)) {
            ++hitCount;
            ASSERT_GE(e, 0) << "path " << id << " should hit the mirror at " << expected->x << " " << expected->z;
            ASSERT_NEAR(glm::length(position(rays, e) - *expected), 0.0, FLAT_POS_TOL) << "path " << id;
        } else {
            ++missCount;
            if (e >= 0) {
                const auto p = position(rays, e);
                ASSERT_NE(rays.eventType[e], EventType::HitElement)
                    << "path " << id << " recorded a hit outside the area at x = " << p.x << ", z = " << p.z;
            }
            // whether a ray that misses an element is still traced on is up to the sequential mode; if it is, it must
            // not have been deflected by the element it missed
            const int d = eventAt(rays, events, 2);
            if (d >= 0) { ASSERT_NEAR(glm::length(globalDirection(rays, transforms, d) - ray.direction), 0.0, DIR_TOL) << "path " << id; }
        }
    }
    EXPECT_GT(hitCount, NUM_RAYS / 20) << "the beam should partly hit the area";
    EXPECT_GT(missCount, NUM_RAYS / 10) << "the beam should partly miss the area";
}

}  // namespace

/**
 *  A mirror with a RectArea is hit exactly by the rays whose straight line meets its plane inside the rectangle.
 *  Assumption: the rectangle is centred on the local origin, width along local x, height along local z (the
 *  in-plane axis along the beam), in mm.
 */
TEST_P(Invariant_Area, RectAreaBoundsHits) {
    const double w = 20.0, h = 100.0;
    checkArea(RectArea{w, h}, [&](const glm::dvec3 p) { return std::abs(p.x) <= w / 2 && std::abs(p.z) <= h / 2; }, GetParam());
}

/**
 *  A mirror with an EllipseArea is hit exactly by the rays whose straight line meets its plane inside the ellipse.
 *  Assumption: centred on the local origin, horizontal diameter along local x, vertical diameter along local z.
 */
TEST_P(Invariant_Area, EllipseAreaBoundsHits) {
    const double dx = 20.0, dz = 100.0;
    checkArea(
        EllipseArea{dx, dz},
        [&](const glm::dvec3 p) {
            const double u = p.x / (dx / 2), v = p.z / (dz / 2);
            return u * u + v * v <= 1.0;
        },
        GetParam());
}

INSTANTIATE_TEST_SUITE_P(, Invariant_Area, testing::ValuesIn(backends()), backendName);

// ---- elements a beam passes through ----

class Invariant_Transmission : public testing::TestWithParam<DeviceType> {};

namespace {

/// traces source -> `element` (a screen 1 m downstream) -> detector at 2 m
struct ThroughRun {
    Rays rays;
    std::vector<glm::dmat4> transforms;
};

ThroughRun traceThrough(const glm::dmat4& elementTransform, const Behavior& behavior, const double angleWidth, const DeviceType device) {
    Beamline b;
    b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), angleWidth));
    b.objects.push_back(surface(elementTransform, behavior));
    b.objects.push_back(detector(screenAt({0, 0, 2000})));
    return {trace(b, device), transformsOf(b)};
}

/// a rectangular opening centred on the local origin, width along local x, height along local z
bool insideRect(const glm::dvec3 p, const double w, const double h) { return std::abs(p.x) <= w / 2 && std::abs(p.z) <= h / 2; }

}  // namespace

/**
 *  A slit stops every ray outside its opening, and every ray inside it continues (diffracted, so its direction is not
 *  checked). Assumption: slitArea is the opening, centred, width along x, height along z.
 */
TEST_P(Invariant_Transmission, SlitStopsOutsideOpening) {
    const double w = 4.0, h = 2.0;
    const auto run   = traceThrough(screenAt({0, 0, 1000}), SlitBehavior{RectArea{w, h}, std::nullopt}, 0.01, GetParam());
    const auto& rays = run.rays;
    int passed = 0, stopped = 0;
    for (const auto& [id, events] : groupPaths(rays)) {
        const auto expected = hitOnLocalPlane(emitted(rays, run.transforms, events), run.transforms[1]);
        ASSERT_TRUE(expected.has_value());
        const int d = eventAt(rays, events, 2);
        if (insideRect(*expected, w, h)) {
            ++passed;
            ASSERT_GE(d, 0) << "path " << id << " passes the opening and must reach the detector";
        } else {
            ++stopped;
            ASSERT_LT(d, 0) << "path " << id << " hits the slit blade at x = " << expected->x << ", z = " << expected->z;
        }
    }
    EXPECT_GT(passed, NUM_RAYS / 10);
    EXPECT_GT(stopped, NUM_RAYS / 10);
}

/**
 *  A foil is a plane-parallel plate with vacuum on both sides, so by Snell's law at both faces a transmitted ray
 *  leaves in the direction it arrived in, also at oblique incidence (here 0.5 rad grazing).
 *  Assumption: the direction recorded at the foil is the one the ray leaves with.
 */
TEST_P(Invariant_Transmission, FoilDoesNotDeflect) {
    const auto run   = traceThrough(mirrorAt({0, 0, 1000}, 0.5), FoilBehavior{materials::bulk::Be, 1e-3, {}}, 0.01, GetParam());
    const auto& rays = run.rays;
    int transmitted  = 0;
    for (const auto& [id, events] : groupPaths(rays)) {
        const auto ray = emitted(rays, run.transforms, events);
        for (const int objectId : {1, 2}) {
            const int e = eventAt(rays, events, objectId);
            if (e < 0 || rays.eventType[e] != EventType::HitElement) continue;
            if (objectId == 2) ++transmitted;
            ASSERT_NEAR(glm::length(globalDirection(rays, run.transforms, e) - ray.direction), 0.0, DIR_TOL)
                << "path " << id << " at object " << objectId;
        }
    }
    EXPECT_GT(transmitted, 0) << "a thin Be foil should transmit something";
}

namespace {

/// source -> perpendicular detector at 0.5 m -> tilted detector at 1.5 m
Beamline twoDetectors() {
    Beamline b;
    b.objects.push_back(spreadSource(NUM_RAYS, glm::dmat4(1.0), 0.01));
    b.objects.push_back(detector(screenAt({0, 0, 500})));
    b.objects.push_back(detector(mirrorAt({0, 0, 1500}, 0.7)));
    return b;
}

using ComplexVec = std::array<std::complex<double>, 3>;

/// a recorded field, rotated into the global frame
ComplexVec globalField(const Rays& rays, const std::vector<glm::dmat4>& transforms, const int i) {
    const auto e  = field(rays, i);
    const auto& m = transforms[rays.objectId[i]];
    const auto re = toGlobalDir(m, {e[0].real(), e[1].real(), e[2].real()});
    const auto im = toGlobalDir(m, {e[0].imag(), e[1].imag(), e[2].imag()});
    return {std::complex<double>(re.x, im.x), std::complex<double>(re.y, im.y), std::complex<double>(re.z, im.z)};
}

/// <a, b> with a conjugated
std::complex<double> inner(const ComplexVec& a, const ComplexVec& b) {
    return std::conj(a[0]) * b[0] + std::conj(a[1]) * b[1] + std::conj(a[2]) * b[2];
}

}  // namespace

/**
 *  A detector only records: passing two detectors, one perpendicular to the beam and one tilted, leaves the direction
 *  unchanged, keeps the hit on the straight line from the source, and leaves the polarization state and intensity
 *  unchanged -- the global field is the emitted one times a common unit-modulus factor (free propagation only adds a
 *  phase, see FieldPhaseFollowsOpticalPath). Tolerances: round-off, 1e-12 on unit-size quantities, 1e-9 mm on positions.
 */
TEST_P(Invariant_Transmission, DetectorsDoNotChangeRays) {
    const auto b          = twoDetectors();
    const auto transforms = transformsOf(b);
    const auto rays       = trace(b, GetParam());

    int complete = 0;
    for (const auto& [id, events] : groupPaths(rays)) {
        ASSERT_EQ(events.size(), 3u) << "path " << id << ": unlimited detectors across the beam are always hit";
        ++complete;
        const auto ray = emitted(rays, transforms, events);
        const auto e0  = globalField(rays, transforms, events[0]);
        for (size_t k = 1; k < events.size(); ++k) {
            const int e = events[k];
            ASSERT_NEAR(glm::length(globalDirection(rays, transforms, e) - ray.direction), 0.0, DIR_TOL) << "path " << id;
            const auto ek = globalField(rays, transforms, e);
            const auto c  = inner(e0, ek) / inner(e0, e0).real();
            ASSERT_NEAR(std::abs(c), 1.0, 1e-12) << "path " << id << ": the intensity is unchanged";
            for (int j = 0; j < 3; ++j) ASSERT_NEAR(std::abs(ek[j] - c * e0[j]), 0.0, 1e-12) << "path " << id << ": the polarization is unchanged";
            // distance of the hit from the emitted line
            const auto v = globalPosition(rays, transforms, e) - ray.origin;
            ASSERT_NEAR(glm::length(v - glm::dot(v, ray.direction) * ray.direction), 0.0, FLAT_POS_TOL) << "path " << id;
            ASSERT_GT(glm::dot(v, ray.direction), 0.0) << "path " << id << ": rays travel forward";
        }
    }
    EXPECT_EQ(complete, NUM_RAYS);
}

/**
 *  In free space a ray's field advances in phase by k L over an optical path L, k = 2 pi / lambda: between two
 *  detector events the global field is multiplied by exp(s i k dL), dL the growth of the optical path length, with one
 *  sign s (the e^{+ikL} / e^{-ikL} convention) for all rays. lambda[mm] = 1239.841984332e-6 / E[eV].
 *  Tolerance 1e-4 rad: k dL is ~1e8 rad here, so double round-off of the path length (~1e-12 mm) costs ~1e-6 rad;
 *  1e-4 rad is lambda / 60000, still far below any random phase.
 */
TEST_P(Invariant_Transmission, FieldPhaseFollowsOpticalPath) {
    const auto b          = twoDetectors();
    const auto transforms = transformsOf(b);
    const auto rays       = trace(b, GetParam());

    double sign = 0;
    for (const auto& [id, events] : groupPaths(rays))
        for (size_t k = 1; k < events.size(); ++k) {
            const int a = events[k - 1], e = events[k];
            const auto ea = globalField(rays, transforms, a), ek = globalField(rays, transforms, e);
            const double phase  = std::arg(inner(ea, ek));
            const double lambda = 1239.841984332e-6 / rays.energy[a];
            const double kdl    = 2 * PI / lambda * (rays.opticalPathLength[e] - rays.opticalPathLength[a]);
            const double plus = std::remainder(phase - kdl, 2 * PI), minus = std::remainder(phase + kdl, 2 * PI);
            if (sign == 0) sign = std::abs(plus) < std::abs(minus) ? 1 : -1;
            ASSERT_NEAR(sign > 0 ? plus : minus, 0.0, 1e-4)
                << "path " << id << " to object " << rays.objectId[e] << ": phase " << phase << ", k dL " << kdl << ", convention "
                << (sign > 0 ? "e^{+ikL}" : "e^{-ikL}") << " (other sign leaves " << (sign > 0 ? minus : plus) << ")";
        }
}

// ---- sources ----

/**
 *  A source's globalTransform places it like any object: a ray emitted from the local origin along local +z starts at
 *  M (0, 0, 0) and travels along M (0, 0, 1). So the hit on a detector across the beam, at the global z = 1000 mm plane,
 *  is where that global line meets the plane, and the optical path length there is the length of the line segment.
 *  Several placements: translations along each axis and a rotation.
 */
TEST_P(Invariant_Transmission, SourceFollowsItsGlobalTransform) {
    struct Placement {
        const char* name;
        glm::dmat4 m;
    };
    const Placement placements[] = {
        {"shifted up", rigidMotion({0, 0, 1}, 0.0, {0, 10, 0})},
        {"shifted sideways and back", rigidMotion({0, 0, 1}, 0.0, {5, 0, -100})},
        {"tilted up", placeRotatedAboutX({0, 0, 0}, -0.02)},
        {"rotated and shifted", rigidMotion({1, 1, 0}, 0.03, {2, -3, 50})},
    };
    for (const auto& placement : placements) {
        SCOPED_TRACE(placement.name);
        Beamline b;
        auto source            = pointSource(1);
        source.globalTransform = placement.m;
        b.objects.push_back(source);
        b.objects.push_back(detector(screenAt({0, 0, 1000})));
        const auto transforms = transformsOf(b);
        const auto rays       = trace(b, GetParam());

        const auto origin = toGlobalPoint(placement.m, {0, 0, 0});
        const auto dir    = toGlobalDir(placement.m, {0, 0, 1});
        const double t    = (1000.0 - origin.z) / dir.z;
        const auto hit    = origin + t * dir;

        const auto paths = groupPaths(rays);
        ASSERT_EQ(paths.size(), 1u);
        const auto& events = paths.begin()->second;
        ASSERT_EQ(events.size(), 2u);
        const auto p = globalPosition(rays, transforms, events[1]);
        EXPECT_NEAR(p.x, hit.x, FLAT_POS_TOL);
        EXPECT_NEAR(p.y, hit.y, FLAT_POS_TOL);
        EXPECT_NEAR(p.z, hit.z, FLAT_POS_TOL);
        EXPECT_NEAR(rays.opticalPathLength[events[1]] - rays.opticalPathLength[events[0]], t, FLAT_POS_TOL);
    }
}

INSTANTIATE_TEST_SUITE_P(, Invariant_Transmission, testing::ValuesIn(backends()), backendName);
