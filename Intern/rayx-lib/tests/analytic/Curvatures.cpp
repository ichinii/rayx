/**
 *  @file
 *  @brief What the curvatures promise about their surface: the conics image without aberrations, the radii are those at the origin, and
 *  every representation of a shape traces the same.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "support/Backends.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;

namespace {

struct LocalRay {
    glm::dvec3 origin, direction;
};

struct LocalHit {
    glm::dvec3 position, direction;
};

PointSource singleRay(const LocalRay& ray) {
    const auto z = glm::normalize(ray.direction);
    const auto x = glm::normalize(glm::cross(std::abs(z.x) < 0.9 ? glm::dvec3(1, 0, 0) : glm::dvec3(0, 1, 0), z));

    auto source            = pointSource(1);
    source.globalTransform = glm::dmat4(glm::dvec4(x, 0), glm::dvec4(glm::cross(z, x), 0), glm::dvec4(z, 0), glm::dvec4(ray.origin, 1));
    return source;
}

/// what becomes of rays at a mirror whose frame is the global one. All of them are expected to be reflected
std::vector<LocalHit> reflectAll(const std::vector<LocalRay>& rays, const Curvature& curvature, const DeviceType device) {
    Beamline b;
    for (const auto& ray : rays) b.objects.push_back(singleRay(ray));
    b.objects.push_back(surface(glm::dmat4(1.0), MirrorBehavior{materials::bulk::Au, {}}, curvature, RectArea{100, 100}));
    const auto result = trace(b, device, {.sequential = false});

    std::vector<LocalHit> hits(rays.size(), LocalHit{glm::dvec3(NAN), glm::dvec3(NAN)});
    for (const int e : eventsAt(result, static_cast<int>(rays.size())))
        if (result.eventType[e] == EventType::HitElement) hits.at(result.pathId[e]) = {position(result, e), direction(result, e)};
    return hits;
}

/// the points within 20 mm of the origin that the rays are aimed at. Those of a cylinder's plane have x = 0
std::vector<glm::dvec3> targets(const bool planar) {
    std::vector<glm::dvec3> result;
    for (const double x : planar ? std::vector<double>{0} : std::vector<double>{-3, 0, 2})
        for (const double z : {-20.0, -7.0, 0.0, 11.0, 20.0}) result.emplace_back(x, 0, z);
    return result;
}

double distanceToLine(const glm::dvec3& point, const glm::dvec3& onLine, const glm::dvec3& direction) {
    return glm::length(glm::cross(point - onLine, direction));
}

/// the end of an arm: the source of the entrance arm p, side -1, or the image of the exit arm q, side 1. A virtual one lies beyond the mirror
glm::dvec3 endOf(const double arm, const double theta, const int side) { return arm * glm::dvec3(0, std::sin(theta), side * std::cos(theta)); }

/// rays through the source of the entrance arm p, which start 500 mm before the mirror if that is virtual
std::vector<LocalRay> raysThrough(const glm::dvec3& source, const double p, const bool planar) {
    std::vector<LocalRay> rays;
    for (const auto& target : targets(planar)) {
        const auto direction = glm::normalize(p > 0 ? target - source : source - target);
        rays.push_back({p > 0 ? source : target - 500.0 * direction, direction});
    }
    return rays;
}

}  // namespace

class Analytic_Curvatures : public testing::TestWithParam<DeviceType> {};

/**
 *  An ellipse images one focus onto the other, and so does a hyperbola if one of them is virtual: every ray that passes through the
 *  source, or would without the mirror, leaves on a line through the image. Exactly, so what remains is round-off, on lengths of
 *  some metres. The surfaces of revolution do so for all rays, the cylinders for those in the plane of the beam.
 */
TEST_P(Analytic_Curvatures, EllipsesAndHyperbolasImageTheirFoci) {
    for (const auto& [p, q] : {std::pair{2000.0, 1000.0},
                               {800.0, 5000.0},
                               {-2000.0, -1000.0},  // ellipses, the last from outside
                               {2000.0, -3000.0},
                               {2000.0, -1000.0},
                               {-3000.0, 2000.0},
                               {-1000.0, 2000.0}}) {
        for (const double theta : {0.05, 0.5, 1.2}) {
            SCOPED_TRACE("p " + std::to_string(p) + ", q " + std::to_string(q) + ", grazing " + std::to_string(theta));
            const auto source = endOf(p, theta, -1), image = endOf(q, theta, 1);
            const bool ellipse = p * q > 0;

            const auto check = [&](const Curvature& curvature, const bool planar) {
                SCOPED_TRACE(planar ? "cylinder" : "of revolution");
                for (const auto& hit : reflectAll(raysThrough(source, p, planar), curvature, GetParam())) {
                    ASSERT_LT(glm::length(hit.position), 60.0) << "the hit is on the part of the surface at the origin";
                    ASSERT_LT(distanceToLine(image, hit.position, hit.direction), 1e-7);
                    ASSERT_EQ(glm::dot(image - hit.position, hit.direction) > 0, q > 0) << "ahead if real, behind if virtual";
                }
            };
            check(ellipse ? Curvature{EllipsoidArms{p, q, theta}} : Curvature{HyperboloidArms{p, q, theta}}, false);
            check(ellipse ? Curvature{EllipticCylinderArms{p, q, theta}} : Curvature{HyperbolicCylinderArms{p, q, theta}}, true);
        }
    }
}

/// a parabola turns the rays through its focus, or away from a virtual one, into parallel light, and the other way round
TEST_P(Analytic_Curvatures, ParabolasImageTheirFocusOntoInfinity) {
    for (const double r : {1500.0, -1500.0}) {
        for (const double theta : {0.05, 0.5, 1.2}) {
            for (const bool planar : {false, true}) {
                SCOPED_TRACE("arm " + std::to_string(r) + ", grazing " + std::to_string(theta) + (planar ? ", cylinder" : ", of revolution"));
                const auto curvature = [&](const ParabolaFocus focus) {
                    return planar ? Curvature{ParabolicCylinderArm{r, theta, focus}} : Curvature{ParaboloidArm{r, theta, focus}};
                };

                const glm::dvec3 leaving(0, std::sin(theta), std::cos(theta)), arriving(0, -std::sin(theta), std::cos(theta));
                for (const auto& hit : reflectAll(raysThrough(endOf(r, theta, -1), r, planar), curvature(ParabolaFocus::Source), GetParam()))
                    ASSERT_LT(glm::length(hit.direction - leaving), 1e-10);

                std::vector<LocalRay> parallel;
                for (const auto& target : targets(planar)) parallel.push_back({target - 500.0 * arriving, arriving});
                for (const auto& hit : reflectAll(parallel, curvature(ParabolaFocus::Image), GetParam()))
                    ASSERT_LT(distanceToLine(endOf(r, theta, 1), hit.position, hit.direction), 1e-7);
            }
        }
    }
}

/// a surface of the radius of curvature rho across the beam lies at y = x^2 / (2 rho) next to the origin, up to order x^4
TEST_P(Analytic_Curvatures, SagittalRadiiAreThoseOfTheSurface) {
    const auto radiusAt = [&](const Curvature& curvature, const double z) {
        const double x  = 0.1;
        const auto hits = reflectAll({{{x, 5, z}, {0, -1, 0}}, {{0, 5, z}, {0, -1, 0}}}, curvature, GetParam());
        return x * x / (2 * (hits[0].position.y - hits[1].position.y));
    };
    for (const double rho : {20.0, 66.0, 1000.0}) EXPECT_NEAR(radiusAt(TriaxialEllipsoidArms{2000, 1000, 0.05, rho}, 0) / rho, 1, 1e-4);
    EXPECT_NEAR(radiusAt(toroid(20000, -80), 0) / -80, 1, 1e-4);

    // the cone's changes linearly along the beam, and it stays straight there
    for (const auto bend : {Bend::Concave, Bend::Convex}) {
        const auto cone   = ConeRadii{.upstreamRadius = 120, .downstreamRadius = 80, .length = 80, .bend = bend};
        const double sign = bend == Bend::Concave ? 1 : -1;
        EXPECT_NEAR(radiusAt(cone, -40) / (sign * 120), 1, 1e-4);
        EXPECT_NEAR(radiusAt(cone, 0) / (sign * 100), 1, 1e-4);
        EXPECT_NEAR(radiusAt(cone, 40) / (sign * 80), 1, 1e-4);
        for (const auto& hit : reflectAll({{{0, 5, -40}, {0, -1, 0}}, {{0, 5, 40}, {0, -1, 0}}}, cone, GetParam()))
            EXPECT_NEAR(hit.position.y, 0, 1e-12);
    }
}

/// a shape traces the same however it is given
TEST_P(Analytic_Curvatures, RepresentationsOfAShapeTraceTheSame) {
    const double p = 2000, q = 1000, theta = 0.05, f = 1 / (1 / p + 1 / q);
    const double R = 2 * f / std::sin(theta), rho = 2 * f * std::sin(theta);
    const double rhoOther = 2 * std::sin(theta) / (1 / 3000.0 + 1 / 500.0);

    const std::pair<const char*, std::vector<Curvature>> shapes[] = {
        {"sphere", {SphereArms{p, q, theta}, sphere(R)}},
        {"convex sphere", {SphereArms{p, -500.0, theta}, sphere(-2 / std::sin(theta) / (1 / 500.0 - 1 / p))}},
        {"meridional cylinder", {CylinderArms{CylinderDirection::Meridional, p, q, theta}, cylinder(CylinderDirection::Meridional, R)}},
        {"sagittal cylinder", {CylinderArms{CylinderDirection::Sagittal, p, q, theta}, cylinder(CylinderDirection::Sagittal, rho)}},
        {"toroid", {ToroidArms{p, q, theta}, ToroidSeparateArms{p, q, p, q, theta}, toroid(R, rho)}},
        {"toroid with separate arms", {ToroidSeparateArms{p, q, 3000.0, 500.0, theta}, toroid(R, rhoOther)}},
        {"collimating toroid", {ToroidArms{p, Parallel{}, theta}, toroid(2 * p / std::sin(theta), 2 * p * std::sin(theta))}},
        {"ellipsoid",
         {EllipsoidArms{p, q, theta}, EllipsoidAxes{(p + q) / 2, std::sqrt(p * q) * std::sin(theta), p}, TriaxialEllipsoidArms{p, q, theta, rho}}},
        {"elliptic cylinder", {EllipticCylinderArms{p, q, theta}, EllipticCylinderAxes{(p + q) / 2, std::sqrt(p * q) * std::sin(theta), p}}},
        {"triaxial ellipsoid",
         {TriaxialEllipsoidArms{p, q, theta, 4 * rho},
          TriaxialEllipsoidAxes{(p + q) / 2, std::sqrt(p * q) * std::sin(theta), 2 * std::sqrt(p * q) * std::sin(theta), p}}},
        {"paraboloid",
         {ParaboloidArm{q, theta, ParabolaFocus::Image}, ParaboloidVertex{2 * q * std::sin(theta) * std::sin(theta), q, ParabolaFocus::Image}}},
        {"parabolic cylinder",
         {ParabolicCylinderArm{p, theta, ParabolaFocus::Source},
          ParabolicCylinderVertex{2 * p * std::sin(theta) * std::sin(theta), p, ParabolaFocus::Source}}},
        {"hyperboloid", {HyperboloidArms{p, -3000, theta}, HyperboloidAxes{500, std::sqrt(p * 3000) * std::sin(theta), p, Bend::Concave}}},
        {"hyperbolic cylinder",
         {HyperbolicCylinderArms{p, -3000, theta}, HyperbolicCylinderAxes{500, std::sqrt(p * 3000) * std::sin(theta), p, Bend::Concave}}},
        {"cone",
         {ConeArms{p, q, theta}, ConeAngle{rho, std::atan(std::sin(2 * theta) * p / (p + q)), Bend::Concave},
          ConeRadii{rho + 50 * std::sin(2 * theta) * p / (p + q), rho - 50 * std::sin(2 * theta) * p / (p + q), 100, Bend::Concave}}},
    };
    const auto rays = raysThrough(endOf(p, theta, -1), p, false);
    for (const auto& [name, representations] : shapes) {
        const auto expected = reflectAll(rays, representations[0], GetParam());
        for (size_t i = 1; i < representations.size(); ++i) {
            SCOPED_TRACE(std::string(name) + ", representation " + std::to_string(i));
            const auto actual = reflectAll(rays, representations[i], GetParam());
            for (size_t k = 0; k < rays.size(); ++k) {
                ASSERT_LT(glm::length(actual[k].position - expected[k].position), 1e-8);
                ASSERT_LT(glm::length(actual[k].direction - expected[k].direction), 1e-10);
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(, Analytic_Curvatures, testing::ValuesIn(backends()), backendName);
