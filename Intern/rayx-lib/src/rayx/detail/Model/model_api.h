/**
 *  @file
 *  @brief The model as a user of rayx writes it.
 *
 *  Conventions of the whole model:
 *  - Units: lengths in mm, angles in rad, photon energies in eV. Exceptions are marked where they occur: thicknesses of
 *    coating layers and foils and the crystal's lattice in nm, slope errors in arcsec, and the electron beams of the
 *    undulator and the dipole in the units of RAY-UI.
 *  - Coordinates are right-handed: the beam travels along +z, y is up, and x points to the right as seen by whoever the beam travels
 *    towards.
 *  - Where an object is stands beside it, in Child, not in it. Moving every object of a beamline by the same rigid motion changes no result
 *    recorded in the objects' own frames.
 *  - A source emits along its local +z. A ray's direction is built from a horizontal angle phi and a vertical angle
 *    psi: (cos psi sin phi, -sin psi, cos psi cos phi).
 *  - An element's surface lies in its local xz plane with its normal along local +y. A ray arriving at grazing angle
 *    theta travels along local (0, -sin theta, cos theta); a mirror reflects it to (0, sin theta, cos theta).
 *  - The front of an element is its +y side, and that of a whole body, see UnlimitedArea, its outside. A ray that hits an
 *    element from behind is absorbed, whatever the element's behavior.
 *  - Fields are complex amplitudes of e^{i(k.r - omega t)}: in free space a ray's phase grows by +k times its optical
 *    path. Refractive indices are n = 1 - delta + i beta, beta >= 0 absorbing.
 *  - Every number must be finite: no NaN, no infinity.
 *
 *  Field documentation reads: what it is [unit]; its valid range and rules. Every range and rule stated there, and every
 *  "must" elsewhere, is part of the input's contract. Input breaking one is invalid.
 *
 *  Keeping to the contract is the user's responsibility: rayx does not validate its input yet, and invalid input gives
 *  undefined results, possibly a crash or a silently wrong result. A validation layer that rejects invalid input with
 *  rayx::InvalidInputError (Io/Error.h) is planned; tests/validation/InvalidInput.cpp specifies it.
 *
 *  Every type here is declared in this header, independently of the internal model (model_ir.h), so that this is the
 *  one place documenting what a user writes. model_api_to_ir.cpp converts it to the internal model, written so that the
 *  two cannot drift apart unnoticed: a field added to or removed from either side fails to compile there, or warns.
 */

#pragma once

#include <array>
#include <complex>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

#include "rayx/detail/BuildConfig.h"
#include "rayx/detail/ElectricField.h"
#include "rayx/detail/Material/Material.h"
#include "rayx/detail/Misc.h"
#include "rayx/detail/Model/Pose.h"

namespace rayx::model_api {

//////////////////////////////////////////////////////////////
// element building blocks
//////////////////////////////////////////////////////////////

/// An area bounds an element's surface. It lies in the element's local xz plane, centred on its origin, and is tested
/// against the x and z of a ray's hit point: a ray hitting the surface outside the area misses the element.

/// No bound: the surface extends without end. A convex sphere or cylinder is the whole body then, a ball or a rod, which rays
/// hit on its outside from every direction. So is any quadric with its front on the outside of a convex body. Of all other
/// closed shapes, and with any other area, only the half at the element's origin is there
struct UnlimitedArea {};

/// a rectangle
struct RectArea {
    double width;   ///< extent along local x [mm]; > 0
    double height;  ///< extent along local z [mm]; > 0
};

/// an ellipse
struct EllipseArea {
    double horizontalDiameter;  ///< diameter along local x [mm]; > 0
    double verticalDiameter;    ///< diameter along local z [mm]; > 0
};

/// a trapezoid, symmetric about local z
struct TrapezoidArea {
    double topWidth;     ///< width along local x of the edge at z = -`height` / 2 [mm]; > 0
    double bottomWidth;  ///< width along local x of the edge at z = +`height` / 2 [mm]; > 0
    double height;       ///< extent along local z [mm]; > 0
};

using Area = std::variant<UnlimitedArea, RectArea, EllipseArea, TrapezoidArea>;

/// the areas a slit's opening and beamstop can take
using DiffractiveArea = std::variant<RectArea, EllipseArea>;

/**
 *  The curvature is the shape of an element's surface. It goes through the local origin, with its normal along +y there. Only
 *  coefficients can say otherwise.
 *
 *  A shape can be given in several ways: by its radii, by its half axes, or by what it images. Each way is a struct of its own, and
 *  Curvature is the variant of all of them. A beamline keeps the struct it was given. `convert` turns one into another of the same
 *  shape, see model_api_convert.h.
 *
 *  Words used throughout:
 *  - meridional: along the beam, local z; sagittal: across it, local x.
 *  - arms: the entrance arm is the distance from the source to the origin, the exit arm the one from the origin to the image, both
 *    along the chief ray. An arm is > 0 if real and < 0 if virtual: the beam arrives converging towards a point beyond the mirror,
 *    or leaves as if it came from a point before it. Never 0.
 *  - grazing angle: the one between the chief ray and the surface at the origin the shape is designed for [rad]; in (0, pi / 2].
 *    It does not place the element, the pose of its Child does.
 */

/// which way a surface bends at the origin
enum class Bend {
    Concave,  ///< towards +y, the side the beam arrives from: it focuses
    Convex,   ///< away from it
};

/// in place of an arm: parallel light, whose source or image is infinitely far away
struct Parallel {};

/// the length of an arm [mm], see above, or parallel light. Not both arms of an element can be parallel
using ArmLength = std::variant<double, Parallel>;

struct FlatCurvature {};

//////////////////////////////////////////////////////////////
// sphere
//////////////////////////////////////////////////////////////

struct SphereRadius {
    double radius;  ///< [mm]; > 0
    Bend bend;
};

/// the sphere that focuses meridionally: its radius is 2 / (sin(theta) (1 / p + 1 / q))
struct SphereArms {
    ArmLength entranceArmLength;  ///< p [mm]
    ArmLength exitArmLength;      ///< q [mm]
    double grazingAngle;          ///< theta [rad]
};

//////////////////////////////////////////////////////////////
// circular cylinder
//////////////////////////////////////////////////////////////

/// the direction a cylinder is bent along, and focuses in. It is straight along the other one
enum class CylinderDirection {
    Meridional,
    Sagittal,
};

struct CylinderRadius {
    CylinderDirection direction;
    double radius;  ///< [mm]; > 0
    Bend bend;
};

/// the cylinder that focuses in its direction: its radius is 2 / (sin(theta) (1 / p + 1 / q)) if meridional and
/// 2 sin(theta) / (1 / p + 1 / q) if sagittal
struct CylinderArms {
    CylinderDirection direction;
    ArmLength entranceArmLength;  ///< p [mm]
    ArmLength exitArmLength;      ///< q [mm]
    double grazingAngle;          ///< theta [rad]
};

//////////////////////////////////////////////////////////////
// toroid
//////////////////////////////////////////////////////////////

/// Radii of curvature at the origin. Bent opposite ways, they give a saddle
struct ToroidRadii {
    double meridionalRadius;  ///< [mm]; > 0
    double sagittalRadius;    ///< [mm]; > 0. The surface ends at x = +-`sagittalRadius`
    Bend meridionalBend;
    Bend sagittalBend;
};

/// the toroid that focuses both ways onto the same point: its radii are those of the two CylinderArms
struct ToroidArms {
    ArmLength entranceArmLength;  ///< [mm]
    ArmLength exitArmLength;      ///< [mm]
    double grazingAngle;          ///< [rad]
};

/// the toroid that focuses each way from a source and onto an image of its own
struct ToroidSeparateArms {
    ArmLength meridionalEntranceArmLength;  ///< [mm]
    ArmLength meridionalExitArmLength;      ///< [mm]
    ArmLength sagittalEntranceArmLength;    ///< [mm]
    ArmLength sagittalExitArmLength;        ///< [mm]
    double grazingAngle;                    ///< [rad]
};

//////////////////////////////////////////////////////////////
// ellipse. It images one focus onto the other without aberrations
//////////////////////////////////////////////////////////////

/// an ellipsoid of revolution about the line through its foci, the source and the image
struct EllipsoidArms {
    double entranceArmLength;  ///< [mm]. Both arms are > 0, or both < 0 for the outside of the ellipsoid
    double exitArmLength;      ///< [mm]
    double grazingAngle;       ///< [rad]
};

struct EllipsoidAxes {
    double longHalfAxis;       ///< along the line through the foci [mm]; >= `shortHalfAxis`
    double shortHalfAxis;      ///< [mm]; > 0
    double entranceArmLength;  ///< tells where on the ellipsoid the origin lies [mm]; between -2 and 2 `longHalfAxis`, as in EllipsoidArms
};

/// an ellipse along the beam, straight across it: focuses meridionally only, as one of a pair of Kirkpatrick-Baez mirrors
struct EllipticCylinderArms {
    double entranceArmLength;  ///< as in EllipsoidArms
    double exitArmLength;      ///< as in EllipsoidArms
    double grazingAngle;       ///< [rad]
};

struct EllipticCylinderAxes {
    double longHalfAxis;       ///< as in EllipsoidAxes
    double shortHalfAxis;      ///< as in EllipsoidAxes
    double entranceArmLength;  ///< as in EllipsoidAxes
};

/// the ellipse along the beam, with any radius across it: an ellipsoid of three half axes
struct TriaxialEllipsoidArms {
    double entranceArmLength;  ///< as in EllipsoidArms
    double exitArmLength;      ///< as in EllipsoidArms
    double grazingAngle;       ///< [rad]
    double sagittalRadius;     ///< the radius of curvature across the beam at the origin [mm]; > 0. It bends the same way as the ellipse
};

struct TriaxialEllipsoidAxes {
    double longHalfAxis;       ///< as in EllipsoidAxes
    double shortHalfAxis;      ///< the one perpendicular to it in the plane of the beam, as in EllipsoidAxes
    double sagittalHalfAxis;   ///< along local x [mm]; > 0
    double entranceArmLength;  ///< as in EllipsoidAxes
};

//////////////////////////////////////////////////////////////
// parabola. It images its focus onto infinity, or parallel light onto its focus, without aberrations
//////////////////////////////////////////////////////////////

/// what lies in the focus of a parabola. The light is parallel on the other side
enum class ParabolaFocus {
    Source,  ///< it collimates
    Image,   ///< it focuses
};

/// a paraboloid of revolution about the direction of the parallel light
struct ParaboloidArm {
    double focusArmLength;  ///< the arm between the focus and the origin [mm]; < 0 for the outside of the paraboloid
    double grazingAngle;    ///< [rad]
    ParabolaFocus focus;
};

struct ParaboloidVertex {
    double vertexRadius;    ///< radius of curvature at the paraboloid's tip, twice the distance from there to the focus [mm]; > 0
    double focusArmLength;  ///< tells where on the paraboloid the origin lies, as in ParaboloidArm [mm]; at least half of `vertexRadius`
    ParabolaFocus focus;
};

/// a parabola along the beam, straight across it: acts meridionally only
struct ParabolicCylinderArm {
    double focusArmLength;  ///< as in ParaboloidArm
    double grazingAngle;    ///< [rad]
    ParabolaFocus focus;
};

struct ParabolicCylinderVertex {
    double vertexRadius;    ///< as in ParaboloidVertex
    double focusArmLength;  ///< as in ParaboloidVertex
    ParabolaFocus focus;
};

//////////////////////////////////////////////////////////////
// hyperbola. It images one focus onto the other without aberrations, one of them virtual: it moves the focus of a beam
//////////////////////////////////////////////////////////////

/// one half of a hyperboloid of revolution about the line through its foci, the source and the image
struct HyperboloidArms {
    /// [mm]. One arm is > 0 and the other < 0, of different lengths. It is concave if the virtual arm is the longer one, else convex
    double entranceArmLength;
    double exitArmLength;  ///< [mm]
    double grazingAngle;   ///< [rad]
};

struct HyperboloidAxes {
    double transverseHalfAxis;  ///< half the distance between the tips of the two halves [mm]; > 0
    double conjugateHalfAxis;   ///< [mm]; > 0. With the other one it gives the slope of the asymptotes, conjugate / transverse
    double entranceArmLength;   ///< tells where on the hyperboloid the origin lies, as in HyperboloidArms [mm]
    Bend bend;                  ///< whether the reflecting side is the inside of its half, or the outside
};

/// a hyperbola along the beam, straight across it: acts meridionally only
struct HyperbolicCylinderArms {
    double entranceArmLength;  ///< as in HyperboloidArms
    double exitArmLength;      ///< as in HyperboloidArms
    double grazingAngle;       ///< [rad]
};

struct HyperbolicCylinderAxes {
    double transverseHalfAxis;  ///< as in HyperboloidAxes
    double conjugateHalfAxis;   ///< as in HyperboloidAxes
    double entranceArmLength;   ///< as in HyperboloidAxes
    Bend bend;                  ///< as in HyperboloidAxes
};

//////////////////////////////////////////////////////////////
// cone
//////////////////////////////////////////////////////////////

/// A circular cone, its axis in the plane of the beam. Along the beam it is straight, across it its radius changes linearly
struct ConeAngle {
    double sagittalRadius;    ///< radius of curvature across the beam at the origin [mm]; > 0
    double halfOpeningAngle;  ///< between the surface and the cone's axis [rad]; > 0 if it narrows downstream, < 0 upstream, 0 is a cylinder
    Bend bend;
};

/// the cone that focuses sagittally, along its whole length to first order: its radius is that of the sagittal CylinderArms, and
/// the tangent of its half opening angle sin(2 theta) p / (p + q)
struct ConeArms {
    ArmLength entranceArmLength;  ///< p [mm]
    ArmLength exitArmLength;      ///< q [mm]
    double grazingAngle;          ///< theta [rad]
};

/// by its radii of curvature across the beam at the ends of a length centred on the origin
struct ConeRadii {
    double upstreamRadius;    ///< at z = -`length` / 2 [mm]; > 0
    double downstreamRadius;  ///< at z = +`length` / 2 [mm]; > 0
    double length;            ///< [mm]; > 0. It does not bound the surface, the element's area does
    Bend bend;
};

//////////////////////////////////////////////////////////////
// by coefficients
//////////////////////////////////////////////////////////////

/// the side of a quadric that is its front, by the sign of its equation's left hand side there
enum class QuadricFront {
    Negative,  ///< as inside a concave mirror, with a24 < 0
    Positive,  ///< as outside a convex one, with a24 > 0
};

/// The surface a11 x^2 + a22 y^2 + a33 z^2 + 2 (a12 x y + a13 x z + a23 y z + a14 x + a24 y + a34 z) + a44 = 0 [mm]. For the front to
/// face +y at the origin, a24 < 0 needs QuadricFront::Negative, and a24 > 0 Positive
struct QuadricCurvature {
    QuadricFront front;
    double a11;
    double a12;
    double a13;
    double a14;
    double a22;
    double a23;
    double a24;
    double a33;
    double a34;
    double a44;
};

/// The quadric with b12 x^2 y + b13 x^2 z + b21 x y^2 + b23 y^2 z + b31 x z^2 + b32 y z^2 added to its left hand side [mm]. Of its
/// surfaces, the element is the one at the origin
struct CubicCurvature {
    double a11;
    double a12;
    double a13;
    double a14;
    double a22;
    double a23;
    double a24;
    double a33;
    double a34;
    double a44;

    double b12;
    double b13;
    double b21;
    double b23;
    double b31;
    double b32;

    /// turns the surface about x: the equation is one of y' = y cos(psi) - z sin(psi) and z' = z cos(psi) + y sin(psi) [rad]
    double psi;
};

}  // namespace rayx::model_api

namespace rayx::detail {

/**
 *  Which representations belong to the same shape. These tuples are only lists of types, nobody makes one: the variant Curvature and the
 *  concepts below come from them. Shapes with a single representation need none.
 */
using SphereTypes             = std::tuple<model_api::SphereRadius, model_api::SphereArms>;
using CylinderTypes           = std::tuple<model_api::CylinderRadius, model_api::CylinderArms>;
using ToroidTypes             = std::tuple<model_api::ToroidRadii, model_api::ToroidArms, model_api::ToroidSeparateArms>;
using EllipsoidTypes          = std::tuple<model_api::EllipsoidArms, model_api::EllipsoidAxes>;
using EllipticCylinderTypes   = std::tuple<model_api::EllipticCylinderArms, model_api::EllipticCylinderAxes>;
using TriaxialEllipsoidTypes  = std::tuple<model_api::TriaxialEllipsoidArms, model_api::TriaxialEllipsoidAxes>;
using ParaboloidTypes         = std::tuple<model_api::ParaboloidArm, model_api::ParaboloidVertex>;
using ParabolicCylinderTypes  = std::tuple<model_api::ParabolicCylinderArm, model_api::ParabolicCylinderVertex>;
using HyperboloidTypes        = std::tuple<model_api::HyperboloidArms, model_api::HyperboloidAxes>;
using HyperbolicCylinderTypes = std::tuple<model_api::HyperbolicCylinderArms, model_api::HyperbolicCylinderAxes>;
using ConeTypes               = std::tuple<model_api::ConeAngle, model_api::ConeArms, model_api::ConeRadii>;

template <typename T>
concept SphereCurvature = contains_type_v<T, SphereTypes>;
template <typename T>
concept CylinderCurvature = contains_type_v<T, CylinderTypes>;
template <typename T>
concept ToroidCurvature = contains_type_v<T, ToroidTypes>;
template <typename T>
concept EllipsoidCurvature = contains_type_v<T, EllipsoidTypes>;
template <typename T>
concept EllipticCylinderCurvature = contains_type_v<T, EllipticCylinderTypes>;
template <typename T>
concept TriaxialEllipsoidCurvature = contains_type_v<T, TriaxialEllipsoidTypes>;
template <typename T>
concept ParaboloidCurvature = contains_type_v<T, ParaboloidTypes>;
template <typename T>
concept ParabolicCylinderCurvature = contains_type_v<T, ParabolicCylinderTypes>;
template <typename T>
concept HyperboloidCurvature = contains_type_v<T, HyperboloidTypes>;
template <typename T>
concept HyperbolicCylinderCurvature = contains_type_v<T, HyperbolicCylinderTypes>;
template <typename T>
concept ConeCurvature = contains_type_v<T, ConeTypes>;

}  // namespace rayx::detail

namespace rayx::model_api {

/// any representation of any shape
using Curvature = rayx::detail::variant_of_t<FlatCurvature, rayx::detail::SphereTypes, rayx::detail::CylinderTypes, rayx::detail::ToroidTypes,
                                             rayx::detail::EllipsoidTypes, rayx::detail::EllipticCylinderTypes, rayx::detail::TriaxialEllipsoidTypes,
                                             rayx::detail::ParaboloidTypes, rayx::detail::ParabolicCylinderTypes, rayx::detail::HyperboloidTypes,
                                             rayx::detail::HyperbolicCylinderTypes, rayx::detail::ConeTypes, QuadricCurvature, CubicCurvature>;

/// random tilts of the surface normal, drawn per hit
struct SlopeError {
    double saggitalRms;    ///< standard deviation of the normal's tilt about local z [arcsec]; >= 0, 0 for none
    double meridionalRms;  ///< standard deviation of the normal's tilt about local x [arcsec]; >= 0, 0 for none
};

/// a layer of a coating
struct CoatingLayer {
    /// the layer's material (rayx::Material): a formula of known elements with a density > 0 [g/cm^3], or a constant refractive
    /// index. Its energy range limits the source's energies, see Beamline
    Material material;
    double thickness;  ///< [nm]; >= 0, 0 is no layer
};

/**
 *  The layers on a mirror's or foil's substrate, from layer 0, facing vacuum, down to the one on the substrate; empty
 *  for the bare substrate. The stack reflects and transmits as the textbook recursion over sharp interfaces does
 *  (Parratt for reflection, Airy for transmission), for any number of layers, s and p alike.
 */
using Coating = std::vector<CoatingLayer>;

/// records the rays hitting it, and lets them pass unchanged, from the front as every element
struct DetectorBehavior {};

/**
 *  a slit: the element's area is its blade. A ray outside the area misses the slit; a ray inside the area but outside
 *  the opening, or inside the beamstop, is absorbed; the others pass, diffracted by the opening.
 */
struct SlitBehavior {
    /// the opening, in the local xz plane centred on the origin; should lie within the element's area. A RectArea
    /// diffracts by its `width` and `height`, an EllipseArea as a circle of its `verticalDiameter`
    DiffractiveArea slitArea;
    /// a stop within the opening, in the local xz plane centred on the origin; nullopt for none
    std::optional<DiffractiveArea> beamstopArea;
};

/// a reflection grating, diffracting every ray without loss. It has no material
struct GratingBehavior {
    int diffractionOrder;    ///< the order every ray is diffracted into; any integer, 0 reflects, the sign picks the side
    double lineDensity;      ///< line density at the local origin [lines/mm]; >= 0
    /// the line density's variation along local z [mm]: `lineDensity * (1 + 2 vls[0] z + 3 vls[1] z^2 + ... + 7 vls[5] z^6)`.
    /// `vls[k]` in [mm^-(k+1)]; all 0 for constant line spacing
    std::array<double, 6> vls;
};

/// a reflection zone plate, diffracting without loss, its local line density derived by formulas from its design: the
/// source and image points it images onto each other. It has no material
struct RzpBehavior {
    /// what it images, RAY-UI's codes: 0 point to point, 4 point to horizontal line, 5 point to horizontal divergent
    /// line, 12 astigmatic to astigmatic; no other value
    int imageType;
    int rzpType;                   ///< 0 elliptical, 1 meridional (lines vary along z only, as a VLS grating's); no other value
    int derivationMethod;          ///< 0, derived by formulas; no other value. Not used by the tracer
    int designDiffractionOrder;    ///< the order the pattern images the design's source point onto its image point in; != 0
    int diffractionOrder;          ///< the order every ray is diffracted into; any integer, 0 reflects
    int additionalOrder;           ///< 0 none, 1 each ray is reflected in order 0 instead with probability 1/2; no other value
    double designWavelength;       ///< [nm]; > 0
    double fresnelZOffset;         ///< [mm]. Not used by the tracer, which designs by `designBetaAngle`
    double designSagittalEntranceArmLength;    ///< sagittal distance from the source to the origin [mm]
    double designSagittalExitArmLength;        ///< sagittal distance from the origin to the image [mm]
    double designMeridionalEntranceArmLength;  ///< meridional distance from the source to the origin [mm]; used by `imageType` 12 only
    double designMeridionalExitArmLength;      ///< meridional distance from the origin to the image [mm]; used by `imageType` 12 only
    double designAlphaAngle;                   ///< grazing angle of incidence at the origin [rad]
    double designBetaAngle;                    ///< grazing angle of diffraction at the origin [rad]
};

/// a perfect crystal, reflecting by dynamical Bragg diffraction (Batterman and Cole, 1964) in the first order
struct CrystalBehavior {
    /// twice the spacing of the diffracting lattice planes [nm]; > 0. Only rays of wavelength <= `dSpacing2` have a Bragg angle
    double dSpacing2;
    double unitCellVolume;  ///< [nm^3]; > 0
    double offsetAngle;     ///< angle between the lattice planes and the surface [rad]; 0 for a symmetric reflection
    double structureFactorReF0;   ///< real part of the unit cell's structure factor F0 [electrons]
    double structureFactorImF0;   ///< imaginary part of F0 [electrons]
    double structureFactorReFH;   ///< real part of the structure factor FH of the reflection H [electrons]
    double structureFactorImFH;   ///< imaginary part of FH [electrons]
    double structureFactorReFHC;  ///< real part of the structure factor of -H [electrons]
    double structureFactorImFHC;  ///< imaginary part of the structure factor of -H [electrons]
};

/**
 *  A foil transmits through the stack vacuum | coating | substrate | vacuum.
 */
struct FoilBehavior {
    Material substrate;         ///< as `CoatingLayer::material`
    double substrateThickness;  ///< [nm]; >= 0
    Coating coating;            ///< the layers on the substrate's face towards local +y
};

/// A mirror reflects off the stack vacuum | coating | substrate
struct MirrorBehavior {
    Material substrate;  ///< infinitely thick; as `CoatingLayer::material`
    Coating coating;     ///< the layers on the substrate
};

using Behavior =
    std::variant<DetectorBehavior, SlitBehavior, FoilBehavior, MirrorBehavior, GratingBehavior, RzpBehavior, CrystalBehavior>;

//////////////////////////////////////////////////////////////
// elements
//////////////////////////////////////////////////////////////

struct SurfaceElement {
    Area area;               ///< bounds the surface; a ray outside it misses the element
    Curvature curvature;     ///< the surface's shape
    SlopeError slopeError;   ///< tilts the normal at each hit, before the behavior acts
    Behavior behavior;       ///< what the element does to a ray hitting it
};

//////////////////////////////////////////////////////////////
// source building blocks
//////////////////////////////////////////////////////////////

/**
 *  The distributions of a PointSource, each drawn independently per ray, in the unit of the field they are given for.
 *  A double is that value, always; as a `rayEnergy` it must lie within every material's energy range (see Beamline),
 *  and above 0.
 */

/// uniform on [center - width / 2, center + width / 2]
struct UniformDistribution {
    double center;  ///< [unit of the field]
    /// full width [unit of the field]; >= 0. As a `rayEnergy`: the whole interval must lie within every material's energy
    /// range (see Beamline), and above 0
    double width;
};

/// normal
struct GaussianDistribution {
    /// [unit of the field]. As a `rayEnergy`: must lie within every material's energy range (see Beamline)
    double mean;
    double standardDeviation;  ///< [unit of the field]; >= 0
};

/// draws from `values`, weighted by `weights`
struct WeightedValuesDistribution {
    /// the weights of the values, and how a value is drawn from them. Below, `values` is `WeightedValuesDistribution::values`
    struct Weighted {
        /// `weights[i]` is the weight of `values[i]`; must be the same size as `values`. Each >= 0, at least one > 0; need not
        /// sum to 1. Not sorted on their own: `weights[i]` stays at the index of its value
        std::vector<double> weights;
        /// false: only the values themselves are drawn, `values[i]` with probability `weights[i]` / (sum of the weights); the
        /// pairs may be in any order.
        /// true: `weights[i]` is the density at `values[i]`, linear between `values[i]` and `values[i + 1]`; any value
        /// from `values.front()` to `values.back()` can be drawn. `values` must be sorted ascending, `values[i] <= values[i + 1]`
        bool smooth;
    };

    /// [unit of the field]; at least one. As a `rayEnergy`: each must lie within every material's energy range (see
    /// Beamline), and above 0. Sorted ascending if `weights->smooth`, otherwise in any order
    std::vector<double> values;
    std::optional<Weighted> weights;  ///< nullopt: all values weigh the same
};

using Distribution = std::variant<double, UniformDistribution, GaussianDistribution, WeightedValuesDistribution>;

/// `numSamples` values evenly spaced from `from` to `to`, both included: value i is `from + i (to - from) / (numSamples - 1)`
/// up to round-off, the first exactly `from`, the last exactly `to`
struct LinSpaceDistribution {
    /// distributions of one ProductSource with the same `couplingId` step through their values together, with the same
    /// index, and must have the same number of values; nullopt: a dimension of its own
    std::optional<int> couplingId;
    double from;     ///< the first value [unit of the field]. As a `rayEnergy`: within every material's energy range (see Beamline), > 0
    double to;       ///< the last value [unit of the field]; may be below `from`. As a `rayEnergy`: as `from`
    int numSamples;  ///< the number of values; >= 1, 1 gives only `from`
};

/// the values in the order they are listed, one per sample
struct ValuesDistribution {
    std::optional<int> couplingId;  ///< as `LinSpaceDistribution::couplingId`
    /// [unit of the field]; at least one. As a `rayEnergy`: each within every material's energy range (see Beamline), > 0
    std::vector<double> values;
};

/// The distributions of a ProductSource, in the unit of the field they are given for. A double is that value, always;
/// as a `rayEnergy` it must lie within every material's energy range (see Beamline), and above 0
using ProductDistribution = std::variant<double, ValuesDistribution, LinSpaceDistribution>;

//////////////////////////////////////////////////////////////
// sources
//////////////////////////////////////////////////////////////

/**
 *  randomly sampled source: every ray's attributes are drawn independently from the distributions. Can create coherent
 *  plane or spherical waves. The draws depend only on the trace's seed, the ray's index and the total number of
 *  rays of all sources, so the same trace gives the same rays. A trace with more rays does not continue one with fewer.
 */
struct PointSource {
    int numRays;  ///< the number of rays emitted; >= 0
    /// moves each ray's start along its own direction, after origin and direction are drawn [mm]. Negative starts the rays
    /// before their origin, so that rays of all directions pass through it at the same optical path length
    double originShiftAlongDirection;
    std::array<Distribution, 3> rayOrigin;  ///< the start x, y, z in the local frame [mm]
    /// the direction's horizontal angle phi and vertical angle psi [rad]: direction (cos psi sin phi, -sin psi, cos psi cos phi)
    std::array<Distribution, 2> rayAngle;
    Distribution rayEnergy;  ///< the photon energy [eV]; > 0, within every material's energy range as the distribution states
    /// the field of every ray in its own frame: horizontal, vertical [arbitrary amplitude]; its squared norm is the
    /// ray's intensity
    LocalElectricField polarization;

    /// whether all rays belong to one wave of one energy: a point wave, i.e. a fixed origin, or a plane wave, i.e. fixed angles
    /// and a fixed depth, with an origin that spreads only perpendicular to the direction: along x only if phi is 0, along y
    /// only if psi is 0. For a tilted plane wave, tilt the source by its pose
    RAYX_API bool isCoherent() const;
};

/**
 *  product sampled source: one ray per combination of its distributions' values, repeated `numRaysPerCombination` times.
 *  Can create coherent plane or spherical waves.
 *
 *  Dimensions: a fixed value (a double) is none. Every other distribution is one dimension, except that distributions
 *  sharing a `couplingId` form a single dimension together. The dimensions are ordered as the distributions are listed
 *  -- origin x, y, z, angle phi, psi, energy -- and a coupled group takes the place of its first member.
 *
 *  Order of the rays: a ray's index within the source is split over the dimensions in that order, the first varying
 *  fastest; what remains after the last dimension is the repetition, which varies slowest.
 *
 *  Example: RAY-UI's matrix source, x stepping with phi and y with psi, here also scanning the energy, which gives
 *  100 * 100 * 3 rays, x and phi varying fastest:
 *
 *      ProductSource{
 *          .numRaysPerCombination = 1,
 *          .rayOrigin    = {LinSpaceDistribution{.couplingId = 0, .from = -1.0, .to = 1.0, .numSamples = 100},
 *                           LinSpaceDistribution{.couplingId = 1, .from = -1.0, .to = 1.0, .numSamples = 100},
 *                           0.0},
 *          .rayAngle     = {LinSpaceDistribution{.couplingId = 0, .from = -0.01, .to = 0.01, .numSamples = 100},
 *                           LinSpaceDistribution{.couplingId = 1, .from = -0.005, .to = 0.005, .numSamples = 100}},
 *          .rayEnergy    = ValuesDistribution{.couplingId = std::nullopt, .values = {8000.0, 9000.0, 10000.0}},
 *          ...
 *      }
 */
struct ProductSource {
    int numRaysPerCombination;                     ///< how often each combination is emitted; >= 0
    double originShiftAlongDirection;              ///< as `PointSource::originShiftAlongDirection` [mm]
    std::array<ProductDistribution, 3> rayOrigin;  ///< as `PointSource::rayOrigin` [mm]
    std::array<ProductDistribution, 2> rayAngle;   ///< as `PointSource::rayAngle` [rad]
    ProductDistribution rayEnergy;                 ///< as `PointSource::rayEnergy` [eV]
    LocalElectricField polarization;               ///< as `PointSource::polarization`

    /// `numRaysPerCombination` times the number of values of every couple.
    /// coupled distributions must have the same number of values (see `LinSpaceDistribution::couplingId`); this does
    /// not check it
    RAYX_API int numRays() const;

    /// as `PointSource::isCoherent`
    RAYX_API bool isCoherent() const;
};

/// the formulas for the size sigma and divergence sigma' of an undulator's own radiation, from the wavelength lambda and
/// the undulator's length L
enum class UndulatorSigmaType {
    Standard,  ///< sigma = sqrt(2 lambda L) / (2 pi), sigma' = sqrt(lambda / (2 L))
    Accurate,  ///< sigma = 3 / (4 pi) sqrt(lambda L), sigma' = 0.53 sqrt(lambda / L)
};

/// an undulator: a gaussian photon beam of a single energy, its size and divergence those of the undulator's own
/// radiation and of the electron beam added in quadrature
struct SimpleUndulatorSource {
    int numRays;                            ///< the number of rays emitted; >= 0
    UndulatorSigmaType undulatorSigmaType;  ///< the formulas for the undulator's own radiation
    double undulatorLength;                 ///< [m]; > 0
    double electronSigmaX;                  ///< the electron beam's size along x, a standard deviation [um]; >= 0
    double electronSigmaXs;                 ///< the electron beam's divergence along x, a standard deviation [urad]; >= 0
    double electronSigmaY;                  ///< the electron beam's size along y, a standard deviation [um]; >= 0
    double electronSigmaYs;                 ///< the electron beam's divergence along y, a standard deviation [urad]; >= 0
    double depth;                           ///< full width of the uniform spread of the rays' start along z [mm]; >= 0
    /// the photon energy of every ray [eV]; > 0, within every material's energy range (see Beamline)
    double photonEnergy;
    LocalElectricField polarization;  ///< as `PointSource::polarization`
};

/// the direction the electrons circulate in. It sets the side (-x or +x) the arc bends to, and the handedness of the
/// circular polarization off the orbit plane
enum class ElectronEnergyOrientation { Clockwise, Counterclockwise };

/// a bending magnet: synchrotron radiation from electrons on a circular arc. The energies are drawn after the Schwinger
/// spectrum, the vertical angle and polarization after the radiation's angular distribution, folded with the electron
/// beam's vertical divergence. The density of the rays follows the radiated power, and every ray has the intensity 1
struct DipoleSource {
    int numRays;                                          ///< the number of rays emitted; >= 0
    double bendingRadius;                                 ///< [m]; > 0
    ElectronEnergyOrientation electronEnergyOrientation;  ///< the direction the electrons circulate in
    double width;           ///< the electron beam's size along x, across the arc, a standard deviation, cut at 4.5 of them [mm]; >= 0
    double height;          ///< the electron beam's size along y, a standard deviation, cut at 4.5 of them [mm]; >= 0
    double electronEnergy;  ///< [GeV]; > 0
    /// the radiation's critical energy [keV]; must equal 3/2 hbar c gamma^3 / `bendingRadius`, gamma = `electronEnergy` /
    /// (m_e c^2). rayx does not derive it
    double criticalEnergy;
    double photonEnergy;  ///< the centre of the energy band [eV]; > 0
    double verticalElectronBeamDivergence;  ///< the electron beam's vertical divergence, a standard deviation, cut at 4.5 of them [urad]; >= 0
    /// full width of the uniform energy band around `photonEnergy` [eV]; >= 0. The whole band
    /// [`photonEnergy` - `energySpread` / 2, `photonEnergy` + `energySpread` / 2] must lie within every material's energy range
    /// (see Beamline), and above 0
    double energySpread;
    double horizontalDivergence;  ///< full width of the uniform fan of horizontal angles phi along the arc [rad]; >= 0
};

// TODO:
// struct FieldSource {
// };

// TODO: maybe we dont want to support this, yet
// struct InputSource {
//     glm::dmat4 globalTransform;
//
//     Rays rays;
//     std::optional<Distribution3> rayOrigin;
//     std::optional<Distribution3> rayAangle;
//     std::optional<Distribution> photonEnergy;
//     std::optional<LocalElectricField> polarization;
// };

//////////////////////////////////////////////////////////////
// beamline
//////////////////////////////////////////////////////////////

}  // namespace rayx::model_api

namespace rayx::detail {

// which objects are elements, and which sources. Lists of types only, as those of the curvatures
using ElementTypes = std::tuple<model_api::SurfaceElement>;
using SourceTypes  = std::tuple<model_api::PointSource, model_api::ProductSource, model_api::SimpleUndulatorSource, model_api::DipoleSource>;

}  // namespace rayx::detail

namespace rayx::model_api {

using Object = rayx::detail::variant_of_t<rayx::detail::ElementTypes, rayx::detail::SourceTypes>;

template <typename T>
constexpr bool isElement() {
    return rayx::detail::contains_type_v<T, rayx::detail::ElementTypes>;
}

template <typename T>
constexpr bool isSource() {
    return rayx::detail::contains_type_v<T, rayx::detail::SourceTypes>;
}

constexpr bool isElement(const Object& object) {
    return std::visit([]<typename T>(const T&) { return isElement<std::decay_t<T>>(); }, object);
}

constexpr bool isSurfaceElement(const Object& object) { return std::holds_alternative<SurfaceElement>(object); }

constexpr bool isSource(const Object& object) {
    return std::visit([]<typename T>(const T&) { return isSource<std::decay_t<T>>(); }, object);
}

/**
 *  An object in its place, and under its name. A mirror as such is nowhere: the same one can stand in several places.
 *
 *  It is at `pose * offset * misalignment`. The three are kept apart because they mean different things: the plan, a deliberate deviation
 *  from it, and a flaw. Rays of a Tracer see all three. traceBeam follows the plan, unless asked for the actual beam: so what is placed on
 *  the beam does not move with a flaw before it.
 */
struct Child {
    /// a to z, 0 to 9 and _, not empty, and unique in the beamline
    std::string name;
    Object object;
    Pose pose         = {};  ///< where it is planned to be; global
    Pose offset       = {};  ///< deliberate, such as a scan's; along the axes of the object at `pose`
    Pose misalignment = {};  ///< a flaw; along the axes of the object at `pose * offset`
};

/// where the object is. `actual`: with its offset and misalignment
RAYX_API glm::dmat4 globalTransform(const Child& child, bool actual = true);

/// where Beamline::add puts an object. At most one of them; none: at the end
struct AddParams {
    std::optional<std::string> after{};  ///< right behind the object of this name
    std::optional<int> index{};          ///< before the object that has this index now
};

/**
 *  A material's energy range: its refractive index is known only within the energy range of its table in Data/nff; a
 *  compound's range is the one all its elements share. A constant refractive index holds at any energy. "Within every material's
 *  energy range" means within the range shared by every material of the beamline: the substrate and every coating layer
 *  of every mirror and foil.
 */
struct Beamline {
    /// the sources and elements. must not be empty.
    /// - Sequential tracing: in the order the rays visit them, exactly one source, at index 0, and no other source.
    /// - Non-sequential tracing: in any order, any number of sources
    std::vector<Child> objects;

    /// adds an object. Throws InvalidInputError if the name is invalid or taken, and if there is no `after`. The reference holds until the
    /// next one is added
    RAYX_API Child& add(std::string name, Object object, const Pose& pose = {}, const AddParams& params = {});

    /// the object of this name. Throws InvalidInputError if there is none
    RAYX_API Child& operator[](std::string_view name);
    RAYX_API const Child& operator[](std::string_view name) const;
};

}  // namespace rayx::model_api
