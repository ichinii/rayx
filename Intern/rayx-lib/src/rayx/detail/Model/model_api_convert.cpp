#include "rayx/detail/Model/model_api_convert.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <variant>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Misc.h"
#include "rayx/detail/Model/conic.h"

namespace rayx::detail {

namespace {

using namespace model_api;

/// relative round-off left after a few operations: what is this close to a limit is at it
constexpr double ROUND_OFF = 1e-12;

//////////////////////////////////////////////////////////////
// arms and angles
//////////////////////////////////////////////////////////////

double inverse(const ArmLength& arm) {
    return std::visit(overload{[](const double length) { return 1 / length; }, [](const Parallel&) { return 0.0; }}, arm);
}

/// the arm of length 1 / `inverse`; parallel if that is 0 within the round-off of numbers of size `scale`
ArmLength armFromInverse(const double inverse, const double scale) {
    if (std::abs(inverse) <= ROUND_OFF * std::abs(scale)) return Parallel{};
    return 1 / inverse;
}

/// 1 / f = 1 / p + 1 / q, not 0
double inverseFocalLength(const ArmLength& entranceArm, const ArmLength& exitArm) {
    const double p = inverse(entranceArm), q = inverse(exitArm);
    if (!(std::abs(p + q) > ROUND_OFF * std::abs(p))) throw InvalidInputError() << "a curvature with these arms focuses nowhere, it is flat";
    return p + q;
}

/// the grazing angle of this sine. `sine` fails to lie in (0, 1] if the lengths it was computed from fit no angle
double grazingAngleFromSine(const double sine) {
    if (!(sine > 0 && sine <= 1 + ROUND_OFF)) throw InvalidInputError() << "no grazing angle fits these lengths, its sine would be " << sine;
    return std::asin(std::min(sine, 1.0));
}

/// a radius with its bend as a sign: > 0 is concave
double withSign(const double radius, const Bend bend) { return bend == Bend::Concave ? radius : -radius; }
Bend bendOf(const double signedRadius) { return signedRadius > 0 ? Bend::Concave : Bend::Convex; }

/// Coddington's equations: the radius that focuses with 1 / f in this direction
double radiusOf(const double inverseF, const CylinderDirection direction, const double grazingAngle) {
    const double sine = std::sin(grazingAngle);
    return (direction == CylinderDirection::Meridional ? 2 / sine : 2 * sine) / inverseF;
}

/// and solved for 1 / f
double inverseFocalLengthOf(const double signedRadius, const CylinderDirection direction, const double grazingAngle) {
    return radiusOf(1.0, direction, grazingAngle) / signedRadius;
}

/// and for the angle
double grazingAngleOf(const double signedRadius, const CylinderDirection direction, const double inverseF) {
    const double product = signedRadius * inverseF;
    return grazingAngleFromSine(direction == CylinderDirection::Meridional ? 2 / product : product / 2);
}

/// both arms, from their 1 / f and one more thing
BothArms completeArms(const double inverseF, const OneArm& given) {
    return std::visit(
        overload{
            [&](const EntranceArm& g) { return BothArms{g.entranceArmLength, armFromInverse(inverseF - inverse(g.entranceArmLength), inverseF)}; },
            [&](const ExitArm& g) { return BothArms{armFromInverse(inverseF - inverse(g.exitArmLength), inverseF), g.exitArmLength}; },
            [&](const Magnification& g) {
                const double m = g.magnification;
                if (m == 0 || m == -1) throw InvalidInputError() << "no arms have the magnification " << m;
                return BothArms{(1 + 1 / m) / inverseF, (1 + m) / inverseF};
            },
        },
        given);
}

struct ArmsAndAngle {
    BothArms arms;
    double grazingAngle;
};

ArmsAndAngle armsOfRadius(const double signedRadius, const CylinderDirection direction, const ArmsOfRadius& given) {
    const auto atAngle = [&](const OneArm& arm, const double grazingAngle) {
        return ArmsAndAngle{completeArms(inverseFocalLengthOf(signedRadius, direction, grazingAngle), arm), grazingAngle};
    };
    return std::visit(overload{
                          [&](const EntranceArmAndAngle& g) { return atAngle(EntranceArm{g.entranceArmLength}, g.grazingAngle); },
                          [&](const ExitArmAndAngle& g) { return atAngle(ExitArm{g.exitArmLength}, g.grazingAngle); },
                          [&](const MagnificationAndAngle& g) { return atAngle(Magnification{g.magnification}, g.grazingAngle); },
                          [&](const BothArms& g) {
                              return ArmsAndAngle{g,
                                                  grazingAngleOf(signedRadius, direction, inverseFocalLength(g.entranceArmLength, g.exitArmLength))};
                          },
                      },
                      given);
}

//////////////////////////////////////////////////////////////
// each family has one main representation. The others are converted to it, and from it to where they are wanted
//////////////////////////////////////////////////////////////

SphereRadius toMain(const SphereRadius& c) { return c; }
SphereRadius toMain(const SphereArms& c) {
    const double radius = radiusOf(inverseFocalLength(c.entranceArmLength, c.exitArmLength), CylinderDirection::Meridional, c.grazingAngle);
    return {.radius = std::abs(radius), .bend = bendOf(radius)};
}

CylinderRadius toMain(const CylinderRadius& c) { return c; }
CylinderRadius toMain(const CylinderArms& c) {
    const double radius = radiusOf(inverseFocalLength(c.entranceArmLength, c.exitArmLength), c.direction, c.grazingAngle);
    return {.direction = c.direction, .radius = std::abs(radius), .bend = bendOf(radius)};
}

ToroidSeparateArms separate(const ToroidArms& c) {
    return {
        .meridionalEntranceArmLength = c.entranceArmLength,
        .meridionalExitArmLength     = c.exitArmLength,
        .sagittalEntranceArmLength   = c.entranceArmLength,
        .sagittalExitArmLength       = c.exitArmLength,
        .grazingAngle                = c.grazingAngle,
    };
}

ToroidRadii toMain(const ToroidRadii& c) { return c; }
ToroidRadii toMain(const ToroidSeparateArms& c) {
    const double meridional =
        radiusOf(inverseFocalLength(c.meridionalEntranceArmLength, c.meridionalExitArmLength), CylinderDirection::Meridional, c.grazingAngle);
    const double sagittal =
        radiusOf(inverseFocalLength(c.sagittalEntranceArmLength, c.sagittalExitArmLength), CylinderDirection::Sagittal, c.grazingAngle);
    return {
        .meridionalRadius = std::abs(meridional),
        .sagittalRadius   = std::abs(sagittal),
        .meridionalBend   = bendOf(meridional),
        .sagittalBend     = bendOf(sagittal),
    };
}
ToroidRadii toMain(const ToroidArms& c) { return toMain(separate(c)); }

// Of an ellipse with the half axes a and b, |p + q| = 2 a and p q sin^2(theta) = b^2. The same holds for a hyperbola with p q < 0 and
// -b^2.

/// EllipsoidArms, or a struct like it, from the axes
template <typename Arms>
Arms ellipseArms(const double a, const double b, const double entranceArm) {
    const double exitArm = std::copysign(2 * a, entranceArm) - entranceArm;
    return {.entranceArmLength = entranceArm, .exitArmLength = exitArm, .grazingAngle = grazingAngleFromSine(b / std::sqrt(entranceArm * exitArm))};
}
template <typename Axes, typename Arms>
Axes ellipseAxes(const Arms& c) {
    const double p = c.entranceArmLength, q = c.exitArmLength;
    return {.longHalfAxis = std::abs(p + q) / 2, .shortHalfAxis = std::sqrt(p * q) * std::sin(c.grazingAngle), .entranceArmLength = p};
}

EllipsoidArms toMain(const EllipsoidArms& c) { return c; }
EllipsoidArms toMain(const EllipsoidAxes& c) { return ellipseArms<EllipsoidArms>(c.longHalfAxis, c.shortHalfAxis, c.entranceArmLength); }

EllipticCylinderArms toMain(const EllipticCylinderArms& c) { return c; }
EllipticCylinderArms toMain(const EllipticCylinderAxes& c) {
    return ellipseArms<EllipticCylinderArms>(c.longHalfAxis, c.shortHalfAxis, c.entranceArmLength);
}

/// the sagittal radius of the ellipsoid of revolution with these arms [mm]. Another half axis c across the beam scales it by c^2 / b^2
double revolutionSagittalRadius(const EllipsoidArms& c) {
    const double p = c.entranceArmLength, q = c.exitArmLength;
    return std::abs(radiusOf(inverseFocalLength(p, q), CylinderDirection::Sagittal, c.grazingAngle));
}

TriaxialEllipsoidArms toMain(const TriaxialEllipsoidArms& c) { return c; }
TriaxialEllipsoidArms toMain(const TriaxialEllipsoidAxes& c) {
    const auto arms    = ellipseArms<EllipsoidArms>(c.longHalfAxis, c.shortHalfAxis, c.entranceArmLength);
    const double ratio = c.sagittalHalfAxis / c.shortHalfAxis;
    return {
        .entranceArmLength = arms.entranceArmLength,
        .exitArmLength     = arms.exitArmLength,
        .grazingAngle      = arms.grazingAngle,
        .sagittalRadius    = revolutionSagittalRadius(arms) * ratio * ratio,
    };
}

// the vertex radius of a parabola is 2 r sin^2(theta), with r the arm to its focus

template <typename Arm, typename Vertex>
Arm parabolaArm(const Vertex& c) {
    const double sine = std::sqrt(c.vertexRadius / (2 * std::abs(c.focusArmLength)));
    return {.focusArmLength = c.focusArmLength, .grazingAngle = grazingAngleFromSine(sine), .focus = c.focus};
}
template <typename Vertex, typename Arm>
Vertex parabolaVertex(const Arm& c) {
    const double sine = std::sin(c.grazingAngle);
    return {.vertexRadius = 2 * std::abs(c.focusArmLength) * sine * sine, .focusArmLength = c.focusArmLength, .focus = c.focus};
}

ParaboloidArm toMain(const ParaboloidArm& c) { return c; }
ParaboloidArm toMain(const ParaboloidVertex& c) { return parabolaArm<ParaboloidArm>(c); }

ParabolicCylinderArm toMain(const ParabolicCylinderArm& c) { return c; }
ParabolicCylinderArm toMain(const ParabolicCylinderVertex& c) { return parabolaArm<ParabolicCylinderArm>(c); }

/// HyperboloidArms, or a struct like it. Concave means that the virtual arm is the longer one, so that the arms add up to less than 0
template <typename Arms, typename Axes>
Arms hyperbolaArms(const Axes& c) {
    const double a = c.transverseHalfAxis, b = c.conjugateHalfAxis, p = c.entranceArmLength;
    const double q = (c.bend == Bend::Concave ? -2 : 2) * a - p;
    if (!(p * q < 0))
        throw InvalidInputError() << "no hyperbola of this bend has the entrance arm " << p << " mm, its exit arm would be " << q << " mm";
    return {.entranceArmLength = p, .exitArmLength = q, .grazingAngle = grazingAngleFromSine(b / std::sqrt(-p * q))};
}
template <typename Axes, typename Arms>
Axes hyperbolaAxes(const Arms& c) {
    const double p = c.entranceArmLength, q = c.exitArmLength;
    return {
        .transverseHalfAxis = std::abs(p + q) / 2,
        .conjugateHalfAxis  = std::sqrt(-p * q) * std::sin(c.grazingAngle),
        .entranceArmLength  = p,
        .bend               = p + q < 0 ? Bend::Concave : Bend::Convex,
    };
}

HyperboloidArms toMain(const HyperboloidArms& c) { return c; }
HyperboloidArms toMain(const HyperboloidAxes& c) { return hyperbolaArms<HyperboloidArms>(c); }

HyperbolicCylinderArms toMain(const HyperbolicCylinderArms& c) { return c; }
HyperbolicCylinderArms toMain(const HyperbolicCylinderAxes& c) { return hyperbolaArms<HyperbolicCylinderArms>(c); }

ConeAngle toMain(const ConeAngle& c) { return c; }
ConeAngle toMain(const ConeArms& c) {
    const double inverseF = inverseFocalLength(c.entranceArmLength, c.exitArmLength);
    const double radius   = radiusOf(inverseF, CylinderDirection::Sagittal, c.grazingAngle);
    // p / (p + q) = (1 / q) / (1 / p + 1 / q)
    const double tangent = std::sin(2 * c.grazingAngle) * inverse(c.exitArmLength) / inverseF;
    return {.sagittalRadius = std::abs(radius), .halfOpeningAngle = std::atan(tangent), .bend = bendOf(radius)};
}
ConeAngle toMain(const ConeRadii& c) {
    return {
        .sagittalRadius   = (c.upstreamRadius + c.downstreamRadius) / 2,
        .halfOpeningAngle = std::atan((c.upstreamRadius - c.downstreamRadius) / c.length),
        .bend             = c.bend,
    };
}

template <typename... Representations>
auto toMain(const std::variant<Representations...>& family) {
    return std::visit([](const auto& c) { return toMain(c); }, family);
}

//////////////////////////////////////////////////////////////
// the arms of a cone
//////////////////////////////////////////////////////////////

/**
 *  The smaller grazing angle at which a cone with the entrance arm p has the signed radius rho and the slope T, the tangent of its
 *  half opening angle. From
 *      rho = 2 sin(theta) p q / (p + q)  and  T = sin(2 theta) p / (p + q)
 *  follows, without q,
 *      T = cos(theta) (2 sin(theta) - rho / p).
 *  The right hand side rises from -rho / p at 0 to a single maximum and falls after it.
 */
double coneGrazingAngle(const double radius, const double slope, const double inverseEntranceArm) {
    const double r        = radius * inverseEntranceArm;
    const auto difference = [&](const double theta) { return std::cos(theta) * (2 * std::sin(theta) - r) - slope; };

    // where the derivative 2 - 4 sin^2(theta) + r sin(theta) vanishes
    double low = 0, high = std::asin(std::min(1.0, (r + std::sqrt(r * r + 32)) / 8));
    if (!(difference(low) < 0 && difference(high) >= -ROUND_OFF)) throw InvalidInputError() << "this cone focuses nowhere with this entrance arm";
    while (true) {
        const double middle = (low + high) / 2;
        if (middle <= low || middle >= high) return high;
        (difference(middle) < 0 ? low : high) = middle;
    }
}

ConeArms coneArms(const ConeAngle& cone, const ArmsOfCone& given) {
    const double radius     = withSign(cone.sagittalRadius, cone.bend);
    const double slope      = std::tan(cone.halfOpeningAngle);
    const auto noExitChoice = [&] {
        if (slope == 0) throw InvalidInputError() << "a cylinder is a cone with a parallel exit arm: give the entrance arm or the grazing angle";
    };

    // T / rho = cos(theta) / q
    const auto grazingAngle = std::visit(overload{
                                             [](const GrazingAngle& g) { return g.grazingAngle; },
                                             [&](const EntranceArm& g) { return coneGrazingAngle(radius, slope, inverse(g.entranceArmLength)); },
                                             [&](const ExitArm& g) {
                                                 noExitChoice();
                                                 const double cosine = slope / (radius * inverse(g.exitArmLength));
                                                 if (!(cosine >= 0 && cosine < 1))
                                                     throw InvalidInputError() << "this cone focuses nowhere with this exit arm";
                                                 return std::acos(cosine);
                                             },
                                             [&](const Magnification& g) {
                                                 noExitChoice();
                                                 return grazingAngleFromSine(slope * (1 + g.magnification)) / 2;
                                             },
                                         },
                                         given);

    const double inverseExitArm = slope / (radius * std::cos(grazingAngle));
    const double inverseF       = inverseFocalLengthOf(radius, CylinderDirection::Sagittal, grazingAngle);
    auto arms                   = ConeArms{
                          .entranceArmLength = armFromInverse(inverseF - inverseExitArm, inverseF),
                          .exitArmLength     = armFromInverse(inverseExitArm, inverseF),
                          .grazingAngle      = grazingAngle,
    };
    // what is given stays as it is
    if (const auto* g = std::get_if<EntranceArm>(&given)) arms.entranceArmLength = g->entranceArmLength;
    if (const auto* g = std::get_if<ExitArm>(&given)) arms.exitArmLength = g->exitArmLength;
    return arms;
}

double coneLength(const ConeAngle& cone, const LengthOfCone& given) {
    const double slope = std::tan(cone.halfOpeningAngle);
    return std::visit(overload{
                          [](const ConeLength& g) { return g.length; },
                          [&](const ConeUpstreamRadius& g) { return 2 * (g.upstreamRadius - cone.sagittalRadius) / slope; },
                          [&](const ConeDownstreamRadius& g) { return 2 * (cone.sagittalRadius - g.downstreamRadius) / slope; },
                      },
                      given);
}

}  // namespace

//////////////////////////////////////////////////////////////
// conversions
//////////////////////////////////////////////////////////////

void convertCurvature(const SphereCurvature& from, SphereRadius& to) { to = toMain(from); }
void convertCurvature(const CylinderCurvature& from, CylinderRadius& to) { to = toMain(from); }
void convertCurvature(const ToroidCurvature& from, ToroidRadii& to) { to = toMain(from); }
void convertCurvature(const ToroidArms& from, ToroidSeparateArms& to) { to = separate(from); }
void convertCurvature(const EllipsoidCurvature& from, EllipsoidArms& to) { to = toMain(from); }
void convertCurvature(const EllipsoidCurvature& from, EllipsoidAxes& to) { to = ellipseAxes<EllipsoidAxes>(toMain(from)); }
void convertCurvature(const EllipticCylinderCurvature& from, EllipticCylinderArms& to) { to = toMain(from); }
void convertCurvature(const EllipticCylinderCurvature& from, EllipticCylinderAxes& to) { to = ellipseAxes<EllipticCylinderAxes>(toMain(from)); }
void convertCurvature(const TriaxialEllipsoidCurvature& from, TriaxialEllipsoidArms& to) { to = toMain(from); }

void convertCurvature(const TriaxialEllipsoidCurvature& from, TriaxialEllipsoidAxes& to) {
    const auto main = toMain(from);
    const auto arms = EllipsoidArms{main.entranceArmLength, main.exitArmLength, main.grazingAngle};
    const auto axes = ellipseAxes<EllipsoidAxes>(arms);

    to = {
        .longHalfAxis      = axes.longHalfAxis,
        .shortHalfAxis     = axes.shortHalfAxis,
        .sagittalHalfAxis  = axes.shortHalfAxis * std::sqrt(main.sagittalRadius / revolutionSagittalRadius(arms)),
        .entranceArmLength = axes.entranceArmLength,
    };
}

void convertCurvature(const ParaboloidCurvature& from, ParaboloidArm& to) { to = toMain(from); }
void convertCurvature(const ParaboloidCurvature& from, ParaboloidVertex& to) { to = parabolaVertex<ParaboloidVertex>(toMain(from)); }
void convertCurvature(const ParabolicCylinderCurvature& from, ParabolicCylinderArm& to) { to = toMain(from); }
void convertCurvature(const ParabolicCylinderCurvature& from, ParabolicCylinderVertex& to) {
    to = parabolaVertex<ParabolicCylinderVertex>(toMain(from));
}
void convertCurvature(const HyperboloidCurvature& from, HyperboloidArms& to) { to = toMain(from); }
void convertCurvature(const HyperboloidCurvature& from, HyperboloidAxes& to) { to = hyperbolaAxes<HyperboloidAxes>(toMain(from)); }
void convertCurvature(const HyperbolicCylinderCurvature& from, HyperbolicCylinderArms& to) { to = toMain(from); }
void convertCurvature(const HyperbolicCylinderCurvature& from, HyperbolicCylinderAxes& to) {
    to = hyperbolaAxes<HyperbolicCylinderAxes>(toMain(from));
}
void convertCurvature(const ConeCurvature& from, ConeAngle& to) { to = toMain(from); }

void convertCurvature(const SphereCurvature& from, const ArmsOfRadius& given, SphereArms& to) {
    const auto main          = toMain(from);
    const auto [arms, angle] = armsOfRadius(withSign(main.radius, main.bend), CylinderDirection::Meridional, given);

    to = {.entranceArmLength = arms.entranceArmLength, .exitArmLength = arms.exitArmLength, .grazingAngle = angle};
}

void convertCurvature(const CylinderCurvature& from, const ArmsOfRadius& given, CylinderArms& to) {
    const auto main          = toMain(from);
    const auto [arms, angle] = armsOfRadius(withSign(main.radius, main.bend), main.direction, given);

    to = {
        .direction         = main.direction,
        .entranceArmLength = arms.entranceArmLength,
        .exitArmLength     = arms.exitArmLength,
        .grazingAngle      = angle,
    };
}

void convertCurvature(const ToroidCurvature& from, const OneArm& given, ToroidArms& to) {
    const auto main = toMain(from);
    if (main.meridionalBend != main.sagittalBend) throw InvalidInputError() << "a saddle does not focus both ways onto the same point";

    // sin^2(theta) = rho / R
    const double grazingAngle = grazingAngleFromSine(std::sqrt(main.sagittalRadius / main.meridionalRadius));
    const double inverseF = inverseFocalLengthOf(withSign(main.meridionalRadius, main.meridionalBend), CylinderDirection::Meridional, grazingAngle);
    const auto arms       = completeArms(inverseF, given);

    to = {.entranceArmLength = arms.entranceArmLength, .exitArmLength = arms.exitArmLength, .grazingAngle = grazingAngle};
}

void convertCurvature(const ToroidCurvature& from, const ArmsOfToroid& given, ToroidSeparateArms& to) {
    const auto main         = toMain(from);
    const double meridional = withSign(main.meridionalRadius, main.meridionalBend);
    const double sagittal   = withSign(main.sagittalRadius, main.sagittalBend);

    const auto complete = [](const double signedRadius, const CylinderDirection direction, const OneArm& arm, const double grazingAngle) {
        return completeArms(inverseFocalLengthOf(signedRadius, direction, grazingAngle), arm);
    };
    const auto set = [&](const BothArms& m, const BothArms& s, const double grazingAngle) {
        to = {
            .meridionalEntranceArmLength = m.entranceArmLength,
            .meridionalExitArmLength     = m.exitArmLength,
            .sagittalEntranceArmLength   = s.entranceArmLength,
            .sagittalExitArmLength       = s.exitArmLength,
            .grazingAngle                = grazingAngle,
        };
    };
    std::visit(overload{
                   [&](const SeparateArmsAndAngle& g) {
                       set(complete(meridional, CylinderDirection::Meridional, g.meridional, g.grazingAngle),
                           complete(sagittal, CylinderDirection::Sagittal, g.sagittal, g.grazingAngle), g.grazingAngle);
                   },
                   [&](const BothMeridionalArms& g) {
                       const auto [arms, angle] = armsOfRadius(meridional, CylinderDirection::Meridional, g.meridional);
                       set(arms, complete(sagittal, CylinderDirection::Sagittal, g.sagittal, angle), angle);
                   },
                   [&](const BothSagittalArms& g) {
                       const auto [arms, angle] = armsOfRadius(sagittal, CylinderDirection::Sagittal, g.sagittal);
                       set(complete(meridional, CylinderDirection::Meridional, g.meridional, angle), arms, angle);
                   },
               },
               given);
}

void convertCurvature(const ConeCurvature& from, const ArmsOfCone& given, ConeArms& to) { to = coneArms(toMain(from), given); }

void convertCurvature(const ConeCurvature& from, const LengthOfCone& given, ConeRadii& to) {
    const auto main      = toMain(from);
    const double length  = coneLength(main, given);
    const double change  = std::tan(main.halfOpeningAngle) * length / 2;
    const double maximum = std::numeric_limits<double>::max();

    to = {
        .upstreamRadius   = main.sagittalRadius + change,
        .downstreamRadius = main.sagittalRadius - change,
        .length           = length,
        .bend             = main.bend,
    };
    if (!(length > 0 && length <= maximum && to.upstreamRadius > 0 && to.downstreamRadius > 0))
        throw InvalidInputError() << "this cone has no such ends";
}

QuadricCurvature conicQuadric(const double focalLength, const double asymmetry, const double grazingAngle, const double a11) {
    const double s = std::sin(grazingAngle), c = std::cos(grazingAngle), ks = asymmetry * s;
    return QuadricCurvature{
        .front = focalLength > 0 ? QuadricFront::Negative : QuadricFront::Positive,
        .a11   = a11,
        .a12   = 0,
        .a13   = 0,
        .a14   = 0,
        .a22   = 1 - ks * ks,
        .a23   = -ks * c,
        .a24   = -2 * focalLength * s,
        .a33   = s * s,
        .a34   = 0,
        .a44   = 0,
    };
}

}  // namespace rayx::detail
