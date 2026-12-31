#include "rayx/detail/Model/model_api_to_ir.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <variant>
#include <vector>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Io/Logging.h"
#include "rayx/detail/Material/Nff.h"
#include "rayx/detail/Model/conic.h"
#include "rayx/detail/Model/model_api_convert.h"

namespace rayx::detail {

namespace {

class Context {
  public:
    Context()               = default;
    Context(const Context&) = delete;
    Context(Context&&)      = default;

    Context& operator=(const Context&) = delete;
    Context& operator=(Context&&)      = default;

    std::vector<Material> releaseMaterials() { return std::move(m_materials); }

    /**
     *  the index `material` gets in the baked material set. equal materials share one. the same formula
     *  at two densities is two materials, with two different refractive index tables.
     */
    int registerMaterial(const Material& material) {
        auto it = std::find(m_materials.begin(), m_materials.end(), material);
        if (it != m_materials.end())
            return static_cast<int>(std::distance(m_materials.begin(), it));
        else {
            m_materials.push_back(material);
            return static_cast<int>(m_materials.size() - 1);
        }
    }

  private:
    std::vector<Material> m_materials;
};

// deleted function, that catches missing implementations of toIr() and prevents infinite recursion
// when compiller tries to call this function, it is probably because an implementation of toIr() is missing for a type
template <typename T>
void toIr(Context&, const T&) = delete;

//////////////////////////////////////////////////////////////
// element building blocks
//////////////////////////////////////////////////////////////

model_ir::Curvature toIr(Context&, const model_api::FlatCurvature&) {
    static_assert(std::is_empty_v<model_api::FlatCurvature> && std::is_empty_v<model_ir::FlatCurvature>);
    return model_ir::FlatCurvature{};
}

model_ir::Curvature toIr(Context&, const model_api::QuadricCurvature& curv) {
    const auto& [front, a11, a12, a13, a14, a22, a23, a24, a33, a34, a44] = curv;
    return model_ir::QuadricCurvature{
        .icurv = front == model_api::QuadricFront::Negative ? 1 : -1,
        .a11   = a11,
        .a12   = a12,
        .a13   = a13,
        .a14   = a14,
        .a22   = a22,
        .a23   = a23,
        .a24   = a24,
        .a33   = a33,
        .a34   = a34,
        .a44   = a44,
    };
}

model_ir::Curvature toIr(Context&, const model_api::CubicCurvature& curv) {
    const auto& [a11, a12, a13, a14, a22, a23, a24, a33, a34, a44, b12, b13, b21, b23, b31, b32, psi] = curv;
    return model_ir::CubicCurvature{
        .a11 = a11,
        .a12 = a12,
        .a13 = a13,
        .a14 = a14,
        .a22 = a22,
        .a23 = a23,
        .a24 = a24,
        .a33 = a33,
        .a34 = a34,
        .a44 = a44,
        .b12 = b12,
        .b13 = b13,
        .b21 = b21,
        .b23 = b23,
        .b31 = b31,
        .b32 = b32,
        .psi = psi,
    };
}

// Each shape is lowered from one of its representations, which `convert` gives: its equation is written once.
// All but the toroid are quadrics.

/// `acrossX` x^2 + y^2 + `alongZ` z^2 = +-2 `radius` y, with + for concave
model_api::QuadricCurvature circularQuadric(const double acrossX, const double alongZ, const double radius, const model_api::Bend bend) {
    const bool concave = bend == model_api::Bend::Concave;
    return model_api::QuadricCurvature{
        .front = concave ? model_api::QuadricFront::Negative : model_api::QuadricFront::Positive,
        .a11   = acrossX,
        .a12   = 0,
        .a13   = 0,
        .a14   = 0,
        .a22   = 1,
        .a23   = 0,
        .a24   = concave ? -radius : radius,
        .a33   = alongZ,
        .a34   = 0,
        .a44   = 0,
    };
}

template <SphereCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [radius, bend] = model_api::convert<model_api::SphereRadius>(curv);
    return toIr(ctx, circularQuadric(1, 1, radius, bend));
}

template <CylinderCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [direction, radius, bend] = model_api::convert<model_api::CylinderRadius>(curv);
    const bool meridional                 = direction == model_api::CylinderDirection::Meridional;
    return toIr(ctx, circularQuadric(meridional ? 0 : 1, meridional ? 1 : 0, radius, bend));
}

template <ToroidCurvature T>
model_ir::Curvature toIr(Context&, const T& curv) {
    const auto& [meridionalRadius, sagittalRadius, meridionalBend, sagittalBend] = model_api::convert<model_api::ToroidRadii>(curv);
    // the type is the way both radii bend; the sagittal one bends the other way if it is negative
    return model_ir::ToroidCurvature{
        .longRadius  = meridionalRadius,
        .shortRadius = sagittalBend == meridionalBend ? sagittalRadius : -sagittalRadius,
        .toroidType  = meridionalBend == model_api::Bend::Concave ? model_ir::ToroidType::Concave : model_ir::ToroidType::Convex,
    };
}

/// the ellipse or hyperbola with these arms, see conicQuadric
model_api::QuadricCurvature twoArmQuadric(const double entranceArm, const double exitArm, const double grazingAngle, const double a11) {
    const double sum = entranceArm + exitArm;
    if (sum == 0)
        throw InvalidInputError() << "a curvature with arms of " << entranceArm << " mm and " << exitArm << " mm focuses nowhere, it is flat";
    return conicQuadric(entranceArm * exitArm / sum, (exitArm - entranceArm) / sum, grazingAngle, a11);
}

/// the parabola with this arm to its focus, see conicQuadric
model_api::QuadricCurvature oneArmQuadric(const double focusArm, const double grazingAngle, const model_api::ParabolaFocus focus, const double a11) {
    return conicQuadric(focusArm, focus == model_api::ParabolaFocus::Source ? 1 : -1, grazingAngle, a11);
}

template <EllipsoidCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [entranceArm, exitArm, grazingAngle] = model_api::convert<model_api::EllipsoidArms>(curv);
    return toIr(ctx, twoArmQuadric(entranceArm, exitArm, grazingAngle, 1));
}

template <EllipticCylinderCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [entranceArm, exitArm, grazingAngle] = model_api::convert<model_api::EllipticCylinderArms>(curv);
    return toIr(ctx, twoArmQuadric(entranceArm, exitArm, grazingAngle, 0));
}

template <TriaxialEllipsoidCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [entranceArm, exitArm, grazingAngle, sagittalRadius] = model_api::convert<model_api::TriaxialEllipsoidArms>(curv);
    auto quadric                                                     = twoArmQuadric(entranceArm, exitArm, grazingAngle, 1);
    quadric.a11 = std::abs(quadric.a24) / sagittalRadius;  // near the origin, a11 x^2 = 2 |a24| y = 2 a11 rho y
    return toIr(ctx, quadric);
}

template <ParaboloidCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [focusArm, grazingAngle, focus] = model_api::convert<model_api::ParaboloidArm>(curv);
    return toIr(ctx, oneArmQuadric(focusArm, grazingAngle, focus, 1));
}

template <ParabolicCylinderCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [focusArm, grazingAngle, focus] = model_api::convert<model_api::ParabolicCylinderArm>(curv);
    return toIr(ctx, oneArmQuadric(focusArm, grazingAngle, focus, 0));
}

template <HyperboloidCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [entranceArm, exitArm, grazingAngle] = model_api::convert<model_api::HyperboloidArms>(curv);
    return toIr(ctx, twoArmQuadric(entranceArm, exitArm, grazingAngle, 1));
}

template <HyperbolicCylinderCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [entranceArm, exitArm, grazingAngle] = model_api::convert<model_api::HyperbolicCylinderArms>(curv);
    return toIr(ctx, twoArmQuadric(entranceArm, exitArm, grazingAngle, 0));
}

template <ConeCurvature T>
model_ir::Curvature toIr(Context& ctx, const T& curv) {
    const auto& [sagittalRadius, halfOpeningAngle, bend] = model_api::convert<model_api::ConeAngle>(curv);

    // With the axis u = (0, sin(delta), -cos(delta)) through the tip A = (0, 0, rho / tan(delta)), the points P at the angle delta to it:
    // cos^2(delta) |P - A|^2 = ((P - A) . u)^2. The z axis is a line of the cone, so no terms of z alone remain
    const double s = std::sin(halfOpeningAngle), c = std::cos(halfOpeningAngle);
    const bool concave = bend == model_api::Bend::Concave;
    return toIr(ctx, model_api::QuadricCurvature{
                         .front = concave ? model_api::QuadricFront::Negative : model_api::QuadricFront::Positive,
                         .a11   = c * c,
                         .a12   = 0,
                         .a13   = 0,
                         .a14   = 0,
                         .a22   = c * c - s * s,
                         .a23   = concave ? s * c : -s * c,
                         .a24   = concave ? -c * c * sagittalRadius : c * c * sagittalRadius,
                         .a33   = 0,
                         .a34   = 0,
                         .a44   = 0,
                     });
}

//////////////////////////////////////////////////////////////
// one to one conversions
//
// model_api and model_ir are declared independently, and every type is converted here explicitly, so that the two
// cannot drift apart unnoticed:
// - the api value is taken apart with a structured binding: a field added to or removed from an api struct does not
//   compile until it is converted
// - the ir value is built with designated initializers: a field of an ir struct removed or renamed does not compile,
//   one added and not set warns (-Wmissing-field-initializers, -Wmissing-designated-field-initializers)
// - an empty struct cannot be taken apart, so both sides are asserted empty
// - an enum is converted by a switch without default: an enumerator added to the api enum warns (-Wswitch)
// - a variant is converted alternative by alternative through toIr: an api alternative without a conversion hits the
//   deleted toIr above. The sizes of both variants are asserted, so that an alternative added to either side is
//   looked at here
//////////////////////////////////////////////////////////////

double toIr(Context&, const double value) { return value; }

model_ir::UnlimitedArea toIr(Context&, const model_api::UnlimitedArea&) {
    static_assert(std::is_empty_v<model_api::UnlimitedArea> && std::is_empty_v<model_ir::UnlimitedArea>);
    return {};
}

model_ir::RectArea toIr(Context&, const model_api::RectArea& area) {
    const auto& [width, height] = area;
    return model_ir::RectArea{.width = width, .height = height};
}

model_ir::EllipseArea toIr(Context&, const model_api::EllipseArea& area) {
    const auto& [horizontalDiameter, verticalDiameter] = area;
    return model_ir::EllipseArea{.horizontalDiameter = horizontalDiameter, .verticalDiameter = verticalDiameter};
}

model_ir::TrapezoidArea toIr(Context&, const model_api::TrapezoidArea& area) {
    const auto& [topWidth, bottomWidth, height] = area;
    return model_ir::TrapezoidArea{.topWidth = topWidth, .bottomWidth = bottomWidth, .height = height};
}

model_ir::Area toIr(Context& ctx, const model_api::Area& area) {
    static_assert(std::variant_size_v<model_api::Area> == 4 && std::variant_size_v<model_ir::Area> == 4);
    return std::visit([&](const auto& a) -> model_ir::Area { return toIr(ctx, a); }, area);
}

model_ir::DiffractiveArea toIr(Context& ctx, const model_api::DiffractiveArea& area) {
    static_assert(std::variant_size_v<model_api::DiffractiveArea> == 2 && std::variant_size_v<model_ir::DiffractiveArea> == 2);
    return std::visit([&](const auto& a) -> model_ir::DiffractiveArea { return toIr(ctx, a); }, area);
}

model_ir::Curvature toIr(Context& ctx, const model_api::Curvature& curv) {
    // the api has more curvatures than the ir: they are lowered above
    static_assert(std::variant_size_v<model_api::Curvature> == 27 && std::variant_size_v<model_ir::Curvature> == 4);
    return std::visit([&](const auto& c) -> model_ir::Curvature { return toIr(ctx, c); }, curv);
}

model_ir::SlopeError toIr(Context&, const model_api::SlopeError& error) {
    const auto& [saggitalRms, meridionalRms] = error;
    return model_ir::SlopeError{.saggitalRms = saggitalRms, .meridionalRms = meridionalRms};
}

//////////////////////////////////////////////////////////////
// behaviors
//////////////////////////////////////////////////////////////

model_ir::CoatingLayer toIr(Context& ctx, const model_api::CoatingLayer& layer) {
    const auto& [material, thickness] = layer;
    return model_ir::CoatingLayer{
        .thickness = thickness,
        .material  = ctx.registerMaterial(material),
    };
}

model_ir::Coating toIr(Context& ctx, const model_api::Coating& coating) {
    model_ir::Coating result;
    result.reserve(coating.size());
    for (const auto& layer : coating) result.push_back(toIr(ctx, layer));
    return result;
}

model_ir::DetectorBehavior toIr(Context&, const model_api::DetectorBehavior&) {
    static_assert(std::is_empty_v<model_api::DetectorBehavior> && std::is_empty_v<model_ir::DetectorBehavior>);
    return {};
}

model_ir::SlitBehavior toIr(Context& ctx, const model_api::SlitBehavior& behavior) {
    const auto& [slitArea, beamstopArea] = behavior;
    return model_ir::SlitBehavior{
        .slitArea     = toIr(ctx, slitArea),
        .beamstopArea = beamstopArea ? std::optional(toIr(ctx, *beamstopArea)) : std::nullopt,
    };
}

model_ir::FoilBehavior toIr(Context& ctx, const model_api::FoilBehavior& behavior) {
    const auto& [substrate, substrateThickness, coating] = behavior;
    return model_ir::FoilBehavior{
        .substrate          = ctx.registerMaterial(substrate),
        .substrateThickness = substrateThickness,
        .coating            = toIr(ctx, coating),
    };
}

model_ir::MirrorBehavior toIr(Context& ctx, const model_api::MirrorBehavior& behavior) {
    const auto& [substrate, coating] = behavior;
    return model_ir::MirrorBehavior{
        .substrate = ctx.registerMaterial(substrate),
        .coating   = toIr(ctx, coating),
    };
}

model_ir::GratingBehavior toIr(Context&, const model_api::GratingBehavior& behavior) {
    const auto& [diffractionOrder, lineDensity, vls] = behavior;
    return model_ir::GratingBehavior{.diffractionOrder = diffractionOrder, .lineDensity = lineDensity, .vls = vls};
}

model_ir::RzpBehavior toIr(Context&, const model_api::RzpBehavior& behavior) {
    const auto& [imageType, rzpType, derivationMethod, designDiffractionOrder, diffractionOrder, additionalOrder, designWavelength, fresnelZOffset,
                 designSagittalEntranceArmLength, designSagittalExitArmLength, designMeridionalEntranceArmLength, designMeridionalExitArmLength,
                 designAlphaAngle, designBetaAngle] = behavior;
    return model_ir::RzpBehavior{
        .imageType                         = imageType,
        .rzpType                           = rzpType,
        .derivationMethod                  = derivationMethod,
        .designDiffractionOrder            = designDiffractionOrder,
        .diffractionOrder                  = diffractionOrder,
        .additionalOrder                   = additionalOrder,
        .designWavelength                  = designWavelength,
        .fresnelZOffset                    = fresnelZOffset,
        .designSagittalEntranceArmLength   = designSagittalEntranceArmLength,
        .designSagittalExitArmLength       = designSagittalExitArmLength,
        .designMeridionalEntranceArmLength = designMeridionalEntranceArmLength,
        .designMeridionalExitArmLength     = designMeridionalExitArmLength,
        .designAlphaAngle                  = designAlphaAngle,
        .designBetaAngle                   = designBetaAngle,
    };
}

model_ir::CrystalBehavior toIr(Context&, const model_api::CrystalBehavior& behavior) {
    const auto& [dSpacing2, unitCellVolume, offsetAngle, structureFactorReF0, structureFactorImF0, structureFactorReFH, structureFactorImFH,
                 structureFactorReFHC, structureFactorImFHC] = behavior;
    return model_ir::CrystalBehavior{
        .dSpacing2            = dSpacing2,
        .unitCellVolume       = unitCellVolume,
        .offsetAngle          = offsetAngle,
        .structureFactorReF0  = structureFactorReF0,
        .structureFactorImF0  = structureFactorImF0,
        .structureFactorReFH  = structureFactorReFH,
        .structureFactorImFH  = structureFactorImFH,
        .structureFactorReFHC = structureFactorReFHC,
        .structureFactorImFHC = structureFactorImFHC,
    };
}

model_ir::Behavior toIr(Context& ctx, const model_api::Behavior& behavior) {
    static_assert(std::variant_size_v<model_api::Behavior> == 7 && std::variant_size_v<model_ir::Behavior> == 7);
    return std::visit([&](const auto& b) -> model_ir::Behavior { return toIr(ctx, b); }, behavior);
}

//////////////////////////////////////////////////////////////
// elements
//////////////////////////////////////////////////////////////

/**
 *  Whether a quadric's front is the outside of a convex body, such as a ball or a rod: then the body can be hit from everywhere.
 *  With F < 0 inside, the matrix of its terms of second order has no negative eigenvalue. That leaves out the cone and the
 *  hyperboloid, which have a second half beyond their tip.
 */
bool isConvexBody(const model_ir::QuadricCurvature& q) {
    if (q.icurv == 0) return false;

    // the front is where F rises for icurv -1
    const double s  = q.icurv < 0 ? 1 : -1;
    const double xx = s * q.a11, xy = s * q.a12, xz = s * q.a13, yy = s * q.a22, yz = s * q.a23, zz = s * q.a33;

    // no principal minor is negative, but for round-off
    const double scale = std::max({std::abs(xx), std::abs(xy), std::abs(xz), std::abs(yy), std::abs(yz), std::abs(zz)});
    const double e1 = -1e-12 * scale, e2 = e1 * scale, e3 = e2 * scale;
    const double det = xx * (yy * zz - yz * yz) - xy * (xy * zz - yz * xz) + xz * (xy * yz - yy * xz);
    return xx >= e1 && yy >= e1 && zz >= e1 && xx * yy - xy * xy >= e2 && xx * zz - xz * xz >= e2 && yy * zz - yz * yz >= e2 && det >= e3;
}

/// An area bounds x and z only, so it cannot tell the upper half of a shape from the lower: with one, the element is no whole body
model_ir::Curvature toIr(Context& ctx, const model_api::Curvature& curvature, const model_api::Area& area) {
    auto result = toIr(ctx, curvature);
    if (auto* quadric = std::get_if<model_ir::QuadricCurvature>(&result))
        quadric->isWholeShape = std::holds_alternative<model_api::UnlimitedArea>(area) && isConvexBody(*quadric);
    return result;
}

model_ir::SurfaceElement toIr(Context& ctx, const model_api::SurfaceElement& element, const glm::dmat4& transform) {
    const auto& [area, curvature, slopeError, behavior] = element;
    return model_ir::SurfaceElement{
        .globalTransform = transform,
        .area            = toIr(ctx, area),
        .curvature       = toIr(ctx, curvature, area),
        .slopeError      = toIr(ctx, slopeError),
        .behavior        = toIr(ctx, behavior),
    };
}

//////////////////////////////////////////////////////////////
// source building blocks
//////////////////////////////////////////////////////////////

model_ir::UniformDistribution toIr(Context&, const model_api::UniformDistribution& dist) {
    const auto& [center, width] = dist;
    return model_ir::UniformDistribution{.center = center, .width = width};
}

model_ir::GaussianDistribution toIr(Context&, const model_api::GaussianDistribution& dist) {
    const auto& [mean, standardDeviation] = dist;
    return model_ir::GaussianDistribution{.mean = mean, .standardDeviation = standardDeviation};
}

model_ir::WeightedValuesDistribution::Weights toIr(Context&, const model_api::WeightedValuesDistribution::Weighted& weights) {
    const auto& [weightValues, smooth] = weights;
    return model_ir::WeightedValuesDistribution::Weights{.values = weightValues, .smooth = smooth};
}

model_ir::WeightedValuesDistribution toIr(Context& ctx, const model_api::WeightedValuesDistribution& dist) {
    const auto& [values, weights] = dist;
    return model_ir::WeightedValuesDistribution{
        .values  = values,
        .weights = weights ? std::optional(toIr(ctx, *weights)) : std::nullopt,
    };
}

model_ir::Distribution toIr(Context& ctx, const model_api::Distribution& dist) {
    static_assert(std::variant_size_v<model_api::Distribution> == 4 && std::variant_size_v<model_ir::Distribution> == 4);
    return std::visit([&](const auto& d) -> model_ir::Distribution { return toIr(ctx, d); }, dist);
}

template <std::size_t N>
std::array<model_ir::Distribution, N> toIr(Context& ctx, const std::array<model_api::Distribution, N>& dists) {
    std::array<model_ir::Distribution, N> result;
    for (std::size_t i = 0; i < N; ++i) result[i] = toIr(ctx, dists[i]);
    return result;
}

/// a distribution of a product source, which steps along the source's dimension `dimension`. Its couplingId is
/// resolved into `dimension` by productDimensions
model_ir::ProductDistribution toIr(const model_api::ProductDistribution& dist, const int dimension) {
    static_assert(std::variant_size_v<model_api::ProductDistribution> == 3 && std::variant_size_v<model_ir::ProductDistribution> == 3);
    return std::visit(overload{
                          [](const double d) -> model_ir::ProductDistribution { return d; },
                          [&](const model_api::ValuesDistribution& d) -> model_ir::ProductDistribution {
                              const auto& [couplingId, values] = d;
                              return model_ir::ValuesDistribution{.values = values, .dimension = dimension};
                          },
                          [&](const model_api::LinSpaceDistribution& d) -> model_ir::ProductDistribution {
                              const auto& [couplingId, from, to, numSamples] = d;
                              return model_ir::LinSpaceDistribution{.from = from, .to = to, .numSamples = numSamples, .dimension = dimension};
                          },
                      },
                      dist);
}

//////////////////////////////////////////////////////////////
// sources
//////////////////////////////////////////////////////////////

model_ir::PointSource toIr(Context& ctx, const model_api::PointSource& source, const glm::dmat4& transform) {
    const auto& [numRays, originShiftAlongDirection, rayOrigin, rayAngle, rayEnergy, polarization] = source;
    return model_ir::PointSource{
        .globalTransform           = transform,
        .numRays                   = numRays,
        .originShiftAlongDirection = originShiftAlongDirection,
        .rayOrigin                 = toIr(ctx, rayOrigin),
        .rayAngle                  = toIr(ctx, rayAngle),
        .rayEnergy                 = toIr(ctx, rayEnergy),
        .polarization              = polarization,
    };
}

/// resolves the couplings into dimensions, see model_api::ProductSource
model_ir::ProductSource toIr(Context&, const model_api::ProductSource& source, const glm::dmat4& transform) {
    const auto& [numRaysPerCombination, originShiftAlongDirection, rayOrigin, rayAngle, rayEnergy, polarization] = source;
    const auto dims = detail::productDimensions(source);

    return model_ir::ProductSource{
        .globalTransform           = transform,
        .numRaysPerCombination     = numRaysPerCombination,
        .originShiftAlongDirection = originShiftAlongDirection,
        .rayOrigin      = {toIr(rayOrigin[0], dims.dimensionOf[0]), toIr(rayOrigin[1], dims.dimensionOf[1]), toIr(rayOrigin[2], dims.dimensionOf[2])},
        .rayAngle       = {toIr(rayAngle[0], dims.dimensionOf[3]), toIr(rayAngle[1], dims.dimensionOf[4])},
        .rayEnergy      = toIr(rayEnergy, dims.dimensionOf[5]),
        .polarization   = polarization,
        .dimensionSizes = dims.sizes,
        .numRays        = source.numRays(),
    };
}

model_ir::UndulatorSigmaType toIr(const model_api::UndulatorSigmaType type) {
    switch (type) {
        case model_api::UndulatorSigmaType::Standard:
            return model_ir::UndulatorSigmaType::Standard;
        case model_api::UndulatorSigmaType::Accurate:
            return model_ir::UndulatorSigmaType::Accurate;
    }
    throw InvalidInputError() << "invalid UndulatorSigmaType " << static_cast<int>(type);
}

model_ir::SimpleUndulatorSource toIr(Context&, const model_api::SimpleUndulatorSource& source, const glm::dmat4& transform) {
    const auto& [numRays, undulatorSigmaType, undulatorLength, electronSigmaX, electronSigmaXs, electronSigmaY, electronSigmaYs, depth, photonEnergy,
                 polarization] = source;
    return model_ir::SimpleUndulatorSource{
        .globalTransform    = transform,
        .numRays            = numRays,
        .undulatorSigmaType = toIr(undulatorSigmaType),
        .undulatorLength    = undulatorLength,
        .electronSigmaX     = electronSigmaX,
        .electronSigmaXs    = electronSigmaXs,
        .electronSigmaY     = electronSigmaY,
        .electronSigmaYs    = electronSigmaYs,
        .depth              = depth,
        .photonEnergy       = photonEnergy,
        .polarization       = polarization,
    };
}

model_ir::ElectronEnergyOrientation toIr(const model_api::ElectronEnergyOrientation orientation) {
    switch (orientation) {
        case model_api::ElectronEnergyOrientation::Clockwise:
            return model_ir::ElectronEnergyOrientation::Clockwise;
        case model_api::ElectronEnergyOrientation::Counterclockwise:
            return model_ir::ElectronEnergyOrientation::Counterclockwise;
    }
    throw InvalidInputError() << "invalid ElectronEnergyOrientation " << static_cast<int>(orientation);
}

model_ir::DipoleSource toIr(Context&, const model_api::DipoleSource& source, const glm::dmat4& transform) {
    const auto& [numRays, bendingRadius, electronEnergyOrientation, width, height, electronEnergy, criticalEnergy, photonEnergy,
                 verticalElectronBeamDivergence, energySpread, horizontalDivergence] = source;
    return model_ir::DipoleSource{
        .globalTransform                = transform,
        .numRays                        = numRays,
        .bendingRadius                  = bendingRadius,
        .electronEnergyOrientation      = toIr(electronEnergyOrientation),
        .width                          = width,
        .height                         = height,
        .electronEnergy                 = electronEnergy,
        .criticalEnergy                 = criticalEnergy,
        .photonEnergy                   = photonEnergy,
        .verticalElectronBeamDivergence = verticalElectronBeamDivergence,
        .energySpread                   = energySpread,
        .horizontalDivergence           = horizontalDivergence,
    };
}

//////////////////////////////////////////////////////////////
// beamline
//////////////////////////////////////////////////////////////

model_ir::Object toIr(Context& ctx, const model_api::Object& object, const glm::dmat4& transform) {
    static_assert(std::variant_size_v<model_api::Object> == 5 && std::variant_size_v<model_ir::Object> == 5);
    return std::visit([&](const auto& o) -> model_ir::Object { return toIr(ctx, o, transform); }, object);
}

//////////////////////////////////////////////////////////////
// materials
//////////////////////////////////////////////////////////////

MaterialRefractiveIndices toIr(const ChemicalMaterial& material) { return getBuiltinScatteringFactorDatabase()->getRefractiveIndices(material); }

MaterialRefractiveIndices toIr(const ConstantRefractiveIndex& material) {
    const auto n = material.refractiveIndex;
    if (!std::isfinite(n.real()) || !std::isfinite(n.imag()) || n == 0.0 || n.imag() < 0.0)
        throw InvalidInputError() << "a constant refractive index n + ik must be finite and not 0, with k >= 0, but is " << n.real() << " + "
                                  << n.imag() << "i";

    // beyond the ends of its table a material keeps the index at the end, so one entry holds at every energy
    return MaterialRefractiveIndices{.energies = {0.0}, .refractiveIndices = {n}};
}

model_ir::BakedMaterialSet toIr(Context ctx) {
    const auto materials = ctx.releaseMaterials();

    auto entries = std::vector<MaterialRefractiveIndices>();
    entries.reserve(materials.size());
    for (const auto& material : materials) entries.push_back(std::visit([](const auto& m) { return toIr(m); }, material));

    return model_ir::BakedMaterialSet{
        .entries = std::move(entries),
    };
}

std::vector<model_ir::Object> toIrObjects(Context& ctx, const model_api::Beamline& beamline, const bool actual) {
    checkNames(beamline);
    std::vector<model_ir::Object> objects;
    const auto& [children] = beamline;
    objects.reserve(children.size());
    for (const auto& child : children) objects.push_back(toIr(ctx, child.object, model_api::globalTransform(child, actual)));
    return objects;
}

}  // namespace

//////////////////////////////////////////////////////////////
// tacing
//////////////////////////////////////////////////////////////

model_ir::Beamline toIr(const model_api::Beamline& beamline) {
    Context ctx;
    auto objects          = toIrObjects(ctx, beamline, true);
    auto bakedMaterialSet = toIr(std::move(ctx));

    RAYX_VERB << "lowered to " << objects.size() << " object(s) and " << bakedMaterialSet.entries.size() << " material(s)";

    return model_ir::Beamline{
        .objects          = std::move(objects),
        .bakedMaterialSet = std::move(bakedMaterialSet),
    };
}

std::vector<model_ir::Object> toIrObjects(const model_api::Beamline& beamline, const bool actual) {
    Context ctx;
    return toIrObjects(ctx, beamline, actual);
}

model_ir::Curvature toIr(const model_api::Curvature& curvature) {
    Context ctx;
    return toIr(ctx, curvature);
}

}  // namespace rayx::detail
