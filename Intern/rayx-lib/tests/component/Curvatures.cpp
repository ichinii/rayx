/**
 *  @file
 *  @brief Converting a curvature between the representations of its shape. That they describe the same surface, and image what they
 *  promise, is traced in analytic/Curvatures.cpp.
 */

#include <gtest/gtest.h>

#include <cmath>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "rayx/rayx.h"

using namespace rayx;

namespace {

constexpr double PI = 3.14159265358979323846;

/// relative; double round-off through a few square roots and inverse sines
constexpr double TOLERANCE = 1e-9;

void expectNear(const double actual, const double expected, const char* what) {
    EXPECT_NEAR(actual, expected, TOLERANCE * std::max(1.0, std::abs(expected))) << what;
}

void expectNear(const ArmLength& actual, const ArmLength& expected, const char* what) {
    ASSERT_EQ(actual.index(), expected.index()) << what << ": one is parallel, the other is not";
    if (const auto* length = std::get_if<double>(&actual)) expectNear(*length, std::get<double>(expected), what);
}

std::string name(const ArmLength& arm) {
    const auto* length = std::get_if<double>(&arm);
    return length ? std::to_string(*length) : "parallel";
}

template <typename To, typename From>
concept Convertible = requires(const From& from) { convert<To>(from); };
template <typename To, typename From, typename Given>
concept ConvertibleWith = requires(const From& from, const Given& given) { convert<To>(from, given); };

// within a shape, and from a curvature, whatever it holds
static_assert(Convertible<EllipsoidAxes, EllipsoidArms> && Convertible<EllipsoidAxes, Curvature>);
static_assert(Convertible<EllipsoidArms, EllipsoidArms> && Convertible<SphereRadius, SphereArms>);
// not to another shape
static_assert(!Convertible<SphereRadius, EllipsoidArms> && !Convertible<EllipticCylinderArms, EllipsoidArms>);
// not where the shape leaves something open, unless that is given
static_assert(!Convertible<SphereArms, SphereRadius> && ConvertibleWith<SphereArms, SphereRadius, EntranceArmAndAngle>);
static_assert(!Convertible<ConeRadii, ConeAngle> && ConvertibleWith<ConeRadii, ConeAngle, ConeLength>);
static_assert(!Convertible<ToroidSeparateArms, ToroidRadii> && Convertible<ToroidSeparateArms, ToroidArms>);
static_assert(ConvertibleWith<SphereArms, Curvature, EntranceArmAndAngle> && !ConvertibleWith<SphereArms, Curvature, ConeLength>);
static_assert(!ConvertibleWith<SphereArms, SphereRadius, ConeLength> && !ConvertibleWith<ToroidArms, ToroidRadii, GrazingAngle>);

}  // namespace

/// a representation is stored as it is given, directly in a Curvature
TEST(Component_Curvatures, KeepTheirRepresentation) {
    Curvature curvature                              = EllipsoidAxes{.longHalfAxis = 1500, .shortHalfAxis = 70, .entranceArmLength = 2000};
    auto& axes                                       = std::get<EllipsoidAxes>(curvature);
    axes.shortHalfAxis                               = 60;
    EXPECT_EQ(std::get<EllipsoidAxes>(curvature).shortHalfAxis, 60);
}

/// a curvature converts without a look at what it holds, as long as it is the right shape
TEST(Component_Curvatures, ConvertsWhateverItHolds) {
    Curvature curvature = EllipsoidArms{.entranceArmLength = 2000, .exitArmLength = 1000, .grazingAngle = 0.05};
    curvature           = convert<EllipsoidAxes>(curvature);
    const auto axes     = std::get<EllipsoidAxes>(curvature);
    expectNear(axes.longHalfAxis, 1500, "long half axis");
    EXPECT_EQ(convert<EllipsoidAxes>(curvature).shortHalfAxis, axes.shortHalfAxis) << "unchanged, as it is one already";
    expectNear(convert<EllipsoidArms>(curvature).exitArmLength, 1000, "exit arm");
    EXPECT_THROW(convert<SphereRadius>(curvature), InvalidInputError) << "another shape";
    EXPECT_THROW(convert<FlatCurvature>(curvature), InvalidInputError);
    EXPECT_THROW(convert<SphereArms>(curvature, EntranceArmAndAngle{2000.0, 0.05}), InvalidInputError);

    curvature = SphereRadius{26678, Bend::Concave};
    EXPECT_THROW(convert<SphereArms>(curvature), InvalidInputError) << "the arms are open";
    curvature = convert<SphereArms>(curvature, EntranceArmAndAngle{2000.0, 0.05});
    EXPECT_EQ(std::get<double>(convert<SphereArms>(curvature).entranceArmLength), 2000) << "these are arms";

    curvature = FlatCurvature{};
    EXPECT_NO_THROW(convert<FlatCurvature>(curvature));
}

/// a^2 = b^2 + c^2 and a tangent that makes equal angles with both arms: the axes of ellipses, and back
TEST(Component_Curvatures, Ellipses) {
    for (const double sign : {1.0, -1.0}) {
        for (const auto& [p, q, theta] : std::vector<std::tuple<double, double, double>>{
                 {2000.0, 1000.0, 0.05}, {800.0, 20000.0, 0.002}, {1000.0, 1000.0, 0.3}, {500.0, 700.0, PI / 2}}) {
            SCOPED_TRACE(std::to_string(sign * p) + ", " + std::to_string(sign * q) + ", " + std::to_string(theta));
            const auto arms = EllipsoidArms{sign * p, sign * q, theta};
            const auto axes = convert<EllipsoidAxes>(arms);

            // half the distance between the foci, by the law of cosines
            const double c = std::sqrt(p * p + q * q - 2 * p * q * std::cos(PI - 2 * theta)) / 2;
            expectNear(axes.longHalfAxis, (p + q) / 2, "long half axis");
            expectNear(axes.shortHalfAxis, std::sqrt(std::pow((p + q) / 2, 2) - c * c), "short half axis");

            const auto back = convert<EllipsoidArms>(axes);
            expectNear(back.entranceArmLength, sign * p, "entrance arm");
            expectNear(back.exitArmLength, sign * q, "exit arm");
            EXPECT_NEAR(back.grazingAngle, theta, 1e-7);  // the sine is flat at pi / 2

            // the cylinder is the same ellipse
            const auto cylinder = convert<EllipticCylinderAxes>(EllipticCylinderArms{sign * p, sign * q, theta});
            EXPECT_EQ(cylinder.longHalfAxis, axes.longHalfAxis);
            EXPECT_EQ(cylinder.shortHalfAxis, axes.shortHalfAxis);
            EXPECT_EQ(convert<EllipticCylinderArms>(cylinder).grazingAngle, back.grazingAngle);
        }
    }
}

/// with the sagittal radius of the ellipsoid of revolution, the third half axis is the short one; it grows with the root of the radius
TEST(Component_Curvatures, TriaxialEllipsoids) {
    const double p = 2000, q = 1000, theta = 0.05, revolution = 2 * std::sin(theta) / (1 / p + 1 / q);
    for (const double factor : {1.0, 4.0, 0.25}) {
        const auto axes = convert<TriaxialEllipsoidAxes>(TriaxialEllipsoidArms{p, q, theta, factor * revolution});
        expectNear(axes.sagittalHalfAxis, std::sqrt(factor) * axes.shortHalfAxis, "sagittal half axis");

        const auto arms = convert<TriaxialEllipsoidArms>(axes);
        expectNear(arms.exitArmLength, q, "exit arm");
        expectNear(arms.grazingAngle, theta, "grazing angle");
        expectNear(arms.sagittalRadius, factor * revolution, "sagittal radius");
    }
}

/// the parabola z = y^2 / (2 R) has its focus at R / 2, and the point at the distance r from it where z = r - R / 2
TEST(Component_Curvatures, Parabolas) {
    for (const auto focus : {ParabolaFocus::Source, ParabolaFocus::Image}) {
        for (const double r : {1500.0, -1500.0}) {
            for (const double theta : {0.002, 0.05, 1.0}) {
                const auto vertex = convert<ParaboloidVertex>(ParaboloidArm{r, theta, focus});
                const double R = vertex.vertexRadius, z = std::abs(r) - R / 2, y = std::sqrt(2 * R * z);
                expectNear(std::atan2(R, y), theta, "slope against the axis");  // dy / dz = R / y

                const auto arm = convert<ParaboloidArm>(vertex);
                expectNear(arm.focusArmLength, r, "arm");
                expectNear(arm.grazingAngle, theta, "grazing angle");
                EXPECT_EQ(arm.focus, focus);
                EXPECT_EQ(convert<ParabolicCylinderVertex>(ParabolicCylinderArm{r, theta, focus}).vertexRadius, R);
            }
        }
    }
}

/// half the difference of the distances to the foci is the transverse half axis, a^2 + b^2 = c^2 gives the other
TEST(Component_Curvatures, Hyperbolas) {
    for (const auto& [p, q] : std::vector<std::pair<double, double>>{{2000.0, -3000.0}, {2000.0, -1000.0}, {-3000.0, 2000.0}, {-1000.0, 2000.0}}) {
        for (const double theta : {0.002, 0.05, 0.7}) {
            SCOPED_TRACE(std::to_string(p) + ", " + std::to_string(q) + ", " + std::to_string(theta));
            const auto axes = convert<HyperboloidAxes>(HyperboloidArms{p, q, theta});

            const double u = std::abs(p), v = std::abs(q);
            const double c = std::sqrt(u * u + v * v - 2 * u * v * std::cos(2 * theta)) / 2;
            expectNear(axes.transverseHalfAxis, std::abs(u - v) / 2, "transverse half axis");
            EXPECT_NEAR(axes.conjugateHalfAxis, std::sqrt(c * c - std::pow((u - v) / 2, 2)), 1e-6);
            EXPECT_EQ(axes.bend, (p < 0) == (u > v) ? Bend::Concave : Bend::Convex) << "concave if the virtual arm is the longer one";

            const auto arms = convert<HyperboloidArms>(axes);
            expectNear(arms.entranceArmLength, p, "entrance arm");
            expectNear(arms.exitArmLength, q, "exit arm");
            expectNear(arms.grazingAngle, theta, "grazing angle");
            const auto cylinder = convert<HyperbolicCylinderAxes>(HyperbolicCylinderArms{p, q, theta});
            EXPECT_EQ(cylinder.conjugateHalfAxis, axes.conjugateHalfAxis);
            EXPECT_EQ(convert<HyperbolicCylinderArms>(cylinder).exitArmLength, arms.exitArmLength);
        }
    }
}

namespace {

struct Arms {
    ArmLength p, q;
};

/// real, virtual and parallel ones
const std::vector<Arms> ARMS = {
    {2000.0, 1000.0},  {800.0, 20000.0},     {2000.0, -3000.0},    {2000.0, -1000.0},
    {-1000.0, 3000.0}, {2000.0, Parallel{}}, {Parallel{}, 1000.0}, {Parallel{}, -1000.0},
};

/// exit / entrance arm, nullopt if one of them is parallel
std::optional<double> magnification(const Arms& arms) {
    const auto *p = std::get_if<double>(&arms.p), *q = std::get_if<double>(&arms.q);
    return p && q ? std::optional(*q / *p) : std::nullopt;
}

/// every way to complete a single arm
std::vector<OneArm> oneArm(const Arms& arms) {
    std::vector<OneArm> result = {EntranceArm{arms.p}, ExitArm{arms.q}};
    if (const auto m = magnification(arms)) result.push_back(Magnification{*m});
    return result;
}

std::vector<ArmsOfRadius> armsOfRadius(const Arms& arms, const double theta) {
    std::vector<ArmsOfRadius> result = {EntranceArmAndAngle{arms.p, theta}, ExitArmAndAngle{arms.q, theta}, BothArms{arms.p, arms.q}};
    if (const auto m = magnification(arms)) result.push_back(MagnificationAndAngle{*m, theta});
    return result;
}

}  // namespace

/// from arms to the radius, and with everything a radius leaves open back to the same arms
TEST(Component_Curvatures, SpheresAndCylinders) {
    for (const auto& arms : ARMS) {
        for (const double theta : {0.002, 0.05, 1.0}) {
            SCOPED_TRACE(name(arms.p) + ", " + name(arms.q) + ", " + std::to_string(theta));
            const auto sphere     = convert<SphereRadius>(SphereArms{arms.p, arms.q, theta});
            const auto meridional = convert<CylinderRadius>(CylinderArms{CylinderDirection::Meridional, arms.p, arms.q, theta});
            const auto sagittal   = convert<CylinderRadius>(CylinderArms{CylinderDirection::Sagittal, arms.p, arms.q, theta});
            EXPECT_EQ(sphere.radius, meridional.radius);
            EXPECT_EQ(sphere.bend, sagittal.bend);
            expectNear(sagittal.radius / meridional.radius, std::sin(theta) * std::sin(theta), "Coddington's radii");

            for (const auto& given : armsOfRadius(arms, theta)) {
                SCOPED_TRACE("given " + std::to_string(given.index()));
                const auto back = convert<SphereArms>(sphere, given);
                expectNear(back.entranceArmLength, arms.p, "entrance arm");
                expectNear(back.exitArmLength, arms.q, "exit arm");
                expectNear(back.grazingAngle, theta, "grazing angle");
                for (const auto& cylinder : {meridional, sagittal}) {
                    const auto cylinderBack = convert<CylinderArms>(cylinder, given);
                    EXPECT_EQ(cylinderBack.direction, cylinder.direction);
                    expectNear(cylinderBack.entranceArmLength, arms.p, "entrance arm");
                    expectNear(cylinderBack.exitArmLength, arms.q, "exit arm");
                    expectNear(cylinderBack.grazingAngle, theta, "grazing angle");
                }
            }
        }
    }
    // Coddington, by hand: 1 / p + 1 / q = 3 / 2000
    expectNear(convert<SphereRadius>(SphereArms{2000.0, 1000.0, 0.05}).radius, 4000 / 3.0 / std::sin(0.05), "radius");
    EXPECT_EQ(convert<SphereRadius>(SphereArms{2000.0, -1000.0, 0.05}).bend, Bend::Convex);
}

TEST(Component_Curvatures, Toroids) {
    for (const auto& m : ARMS) {
        const double theta = 0.05;
        const auto both    = ToroidArms{m.p, m.q, theta};
        const auto radii   = convert<ToroidRadii>(both);
        for (const auto& given : oneArm(m)) {
            SCOPED_TRACE(name(m.p) + ", " + name(m.q) + ", given " + std::to_string(given.index()));
            const auto back = convert<ToroidArms>(radii, given);
            expectNear(back.entranceArmLength, m.p, "entrance arm");
            expectNear(back.exitArmLength, m.q, "exit arm");
            expectNear(back.grazingAngle, theta, "grazing angle");
        }
        EXPECT_EQ(convert<ToroidRadii>(convert<ToroidSeparateArms>(both)).sagittalRadius, radii.sagittalRadius);

        for (const auto& s : ARMS) {
            SCOPED_TRACE("meridional " + name(m.p) + ", " + name(m.q) + ", sagittal " + name(s.p) + ", " + name(s.q));
            const auto separate      = ToroidSeparateArms{m.p, m.q, s.p, s.q, theta};
            const auto separateRadii = convert<ToroidRadii>(separate);

            std::vector<ArmsOfToroid> all;
            for (const auto& meridional : oneArm(m)) {
                all.push_back(BothSagittalArms{meridional, {s.p, s.q}});
                for (const auto& sagittal : oneArm(s)) all.push_back(SeparateArmsAndAngle{meridional, sagittal, theta});
            }
            for (const auto& sagittal : oneArm(s)) all.push_back(BothMeridionalArms{{m.p, m.q}, sagittal});
            for (const auto& given : all) {
                const auto back = convert<ToroidSeparateArms>(separateRadii, given);
                expectNear(back.meridionalEntranceArmLength, m.p, "meridional entrance arm");
                expectNear(back.meridionalExitArmLength, m.q, "meridional exit arm");
                expectNear(back.sagittalEntranceArmLength, s.p, "sagittal entrance arm");
                expectNear(back.sagittalExitArmLength, s.q, "sagittal exit arm");
                expectNear(back.grazingAngle, theta, "grazing angle");
            }
        }
    }
}

TEST(Component_Curvatures, Cones) {
    for (const auto& arms : ARMS) {
        for (const double theta : {0.002, 0.05, 0.2}) {
            SCOPED_TRACE(name(arms.p) + ", " + name(arms.q) + ", " + std::to_string(theta));
            const auto cone = convert<ConeAngle>(ConeArms{arms.p, arms.q, theta});

            std::vector<ArmsOfCone> all = {GrazingAngle{theta}, EntranceArm{arms.p}};
            if (cone.halfOpeningAngle != 0) {
                all.push_back(ExitArm{arms.q});
                if (const auto m = magnification(arms)) all.push_back(Magnification{*m});
            }
            for (const auto& given : all) {
                SCOPED_TRACE("given " + std::to_string(given.index()));
                // The angle comes from its cosine if the exit arm is given, and that of 0.002 rad is only 2e-6 below 1
                const double tolerance = std::holds_alternative<ExitArm>(given) ? 1e-7 : TOLERANCE;
                const auto back        = convert<ConeArms>(cone, given);
                EXPECT_NEAR(back.grazingAngle, theta, tolerance * theta);
                // by their inverse, as an arm that is parallel but for round-off is one of 1e15 mm
                const auto inverse = [](const ArmLength& arm) { return std::holds_alternative<double>(arm) ? 1 / std::get<double>(arm) : 0; };
                EXPECT_NEAR(inverse(back.entranceArmLength), inverse(arms.p), tolerance / 100);
                EXPECT_NEAR(inverse(back.exitArmLength), inverse(arms.q), tolerance / 100);
            }
        }
    }

    // the ends: the radius changes by the slope per length
    const auto cone = ConeAngle{.sagittalRadius = 100, .halfOpeningAngle = std::atan(0.1), .bend = Bend::Convex};
    for (const LengthOfCone& given : {LengthOfCone{ConeLength{400}}, LengthOfCone{ConeUpstreamRadius{120}}, LengthOfCone{ConeDownstreamRadius{80}}}) {
        const auto radii = convert<ConeRadii>(cone, given);
        expectNear(radii.upstreamRadius, 120, "upstream radius");
        expectNear(radii.downstreamRadius, 80, "downstream radius");
        expectNear(radii.length, 400, "length");
        EXPECT_EQ(radii.bend, Bend::Convex);
        expectNear(convert<ConeAngle>(radii).halfOpeningAngle, cone.halfOpeningAngle, "half opening angle");
    }
}

/// where nothing fits, it says so instead of returning NaN
TEST(Component_Curvatures, NoSuchRepresentationThrows) {
    const auto concave = [](const double radius) { return SphereRadius{radius, Bend::Concave}; };
    EXPECT_THROW(convert<SphereRadius>(SphereArms{1000.0, -1000.0, 0.05}), InvalidInputError) << "flat";
    EXPECT_THROW(convert<SphereRadius>(SphereArms{Parallel{}, Parallel{}, 0.05}), InvalidInputError) << "flat";
    EXPECT_THROW(convert<SphereArms>(concave(100), BothArms{2000.0, 1000.0}), InvalidInputError) << "a sine above 1";
    EXPECT_THROW(convert<SphereArms>(concave(1e5), BothArms{2000.0, -1000.0}), InvalidInputError) << "the arms of a convex sphere";
    EXPECT_THROW(convert<SphereArms>(concave(1e5), MagnificationAndAngle{-1, 0.05}), InvalidInputError);
    EXPECT_THROW(convert<EllipsoidArms>(EllipsoidAxes{1500, 1600, 1500}), InvalidInputError) << "the short axis is the longer one";
    EXPECT_THROW(convert<EllipsoidArms>(EllipsoidAxes{1500, 70, 3100}), InvalidInputError) << "an arm longer than the ellipsoid";
    EXPECT_THROW(convert<ParaboloidArm>(ParaboloidVertex{100, 40, ParabolaFocus::Image}), InvalidInputError) << "nearer to the focus than its tip";
    EXPECT_THROW(convert<HyperboloidArms>(HyperboloidAxes{500, 10, 800, Bend::Convex}), InvalidInputError) << "both arms real";
    EXPECT_THROW(convert<ToroidArms>(ToroidRadii{50, 100, Bend::Concave, Bend::Concave}, EntranceArm{1000.0}), InvalidInputError);
    EXPECT_THROW(convert<ToroidArms>(ToroidRadii{100, 50, Bend::Concave, Bend::Convex}, EntranceArm{1000.0}), InvalidInputError) << "a saddle";

    const auto cone     = ConeAngle{100, 0.1, Bend::Concave};
    const auto cylinder = ConeAngle{100, 0, Bend::Concave};
    EXPECT_THROW(convert<ConeArms>(cone, ExitArm{Parallel{}}), InvalidInputError);
    EXPECT_THROW(convert<ConeArms>(cone, ExitArm{1e6}), InvalidInputError);
    EXPECT_THROW(convert<ConeArms>(cone, EntranceArm{10.0}), InvalidInputError);
    EXPECT_THROW(convert<ConeArms>(cylinder, ExitArm{1000.0}), InvalidInputError);
    EXPECT_THROW(convert<ConeRadii>(cylinder, ConeUpstreamRadius{120}), InvalidInputError);
    EXPECT_THROW(convert<ConeRadii>(cone, ConeLength{1e6}), InvalidInputError) << "beyond the cone's tip";
}
