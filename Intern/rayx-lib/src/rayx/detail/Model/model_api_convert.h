/**
 *  @file
 *  @brief Turning a curvature into another representation of the same shape.
 *
 *      const auto axes = rayx::convert<rayx::EllipsoidAxes>(rayx::EllipsoidArms{2000.0, 1000.0, 0.05});
 *
 *  It takes one representation or a family, such as EllipsoidCurvature, whatever that holds. Shapes of different families do not
 *  convert, which is a compile error.
 *
 *  Some representations hold more than the shape: many arms and angles give the same radius. These need to be told what the shape
 *  leaves open, in any of several ways, each a struct of its own:
 *
 *      const auto arms = rayx::convert<rayx::SphereArms>(rayx::SphereRadius{26678.0, rayx::Bend::Concave},
 *                                                        rayx::EntranceArmAndAngle{2000.0, 0.05});
 *
 *  What each needs besides the shape:
 *  - SphereRadius, CylinderRadius, ToroidRadii, ConeAngle: nothing
 *  - every representation of an ellipse, parabola or hyperbola: nothing
 *  - SphereArms, CylinderArms: ArmsOfRadius
 *  - ToroidArms: OneArm
 *  - ToroidSeparateArms: ArmsOfToroid, or nothing if it is from ToroidArms
 *  - ConeArms: ArmsOfCone
 *  - ConeRadii: LengthOfCone
 *
 *  Throws InvalidInputError if there is no such representation: no angle focuses the sphere at the arms asked for, for example.
 */

#pragma once

#include <variant>

#include "rayx/detail/BuildConfig.h"
#include "rayx/detail/Model/model_api.h"

namespace rayx::model_api {

//////////////////////////////////////////////////////////////
// what a shape leaves open
//////////////////////////////////////////////////////////////

struct EntranceArm {
    ArmLength entranceArmLength;  ///< [mm]
};

struct ExitArm {
    ArmLength exitArmLength;  ///< [mm]
};

/// exit arm / entrance arm; not 0, < 0 if one of them is virtual
struct Magnification {
    double magnification;
};

struct GrazingAngle {
    double grazingAngle;  ///< [rad]
};

struct EntranceArmAndAngle {
    ArmLength entranceArmLength;  ///< [mm]
    double grazingAngle;          ///< [rad]
};

struct ExitArmAndAngle {
    ArmLength exitArmLength;  ///< [mm]
    double grazingAngle;      ///< [rad]
};

struct MagnificationAndAngle {
    double magnification;  ///< as in Magnification
    double grazingAngle;   ///< [rad]
};

struct BothArms {
    ArmLength entranceArmLength;  ///< [mm]
    ArmLength exitArmLength;      ///< [mm]
};

/// what the radius of a sphere or cylinder leaves open of its arms and grazing angle: any two of them
using ArmsOfRadius = std::variant<EntranceArmAndAngle, ExitArmAndAngle, MagnificationAndAngle, BothArms>;

/// what a toroid that focuses both ways onto the same point leaves open: its radii fix the grazing angle
using OneArm = std::variant<EntranceArm, ExitArm, Magnification>;

struct SeparateArmsAndAngle {
    OneArm meridional;
    OneArm sagittal;
    double grazingAngle;  ///< [rad]
};

/// the meridional arms fix the grazing angle
struct BothMeridionalArms {
    BothArms meridional;
    OneArm sagittal;
};

/// the sagittal arms fix the grazing angle
struct BothSagittalArms {
    OneArm meridional;
    BothArms sagittal;
};

/// what the radii of a toroid leave open of its separate arms
using ArmsOfToroid = std::variant<SeparateArmsAndAngle, BothMeridionalArms, BothSagittalArms>;

/// What the shape of a cone leaves open of its arms and grazing angle: any one of them. If two angles fit, it is the smaller one. A
/// cone that is a cylinder has a parallel exit arm, so only the entrance arm or the angle tell something
using ArmsOfCone = std::variant<EntranceArm, ExitArm, Magnification, GrazingAngle>;

struct ConeLength {
    double length;  ///< [mm]; > 0
};

struct ConeUpstreamRadius {
    double upstreamRadius;  ///< [mm]; > 0
};

struct ConeDownstreamRadius {
    double downstreamRadius;  ///< [mm]; > 0
};

/// what the shape of a cone leaves open of its ends: any one of them
using LengthOfCone = std::variant<ConeLength, ConeUpstreamRadius, ConeDownstreamRadius>;

}  // namespace rayx::model_api

namespace rayx::detail {

// one overload per conversion there is
RAYX_API void convertCurvature(const model_api::SphereCurvature& from, model_api::SphereRadius& to);
RAYX_API void convertCurvature(const model_api::CylinderCurvature& from, model_api::CylinderRadius& to);
RAYX_API void convertCurvature(const model_api::ToroidCurvature& from, model_api::ToroidRadii& to);
RAYX_API void convertCurvature(const model_api::ToroidArms& from, model_api::ToroidSeparateArms& to);
RAYX_API void convertCurvature(const model_api::EllipsoidCurvature& from, model_api::EllipsoidArms& to);
RAYX_API void convertCurvature(const model_api::EllipsoidCurvature& from, model_api::EllipsoidAxes& to);
RAYX_API void convertCurvature(const model_api::EllipticCylinderCurvature& from, model_api::EllipticCylinderArms& to);
RAYX_API void convertCurvature(const model_api::EllipticCylinderCurvature& from, model_api::EllipticCylinderAxes& to);
RAYX_API void convertCurvature(const model_api::TriaxialEllipsoidCurvature& from, model_api::TriaxialEllipsoidArms& to);
RAYX_API void convertCurvature(const model_api::TriaxialEllipsoidCurvature& from, model_api::TriaxialEllipsoidAxes& to);
RAYX_API void convertCurvature(const model_api::ParaboloidCurvature& from, model_api::ParaboloidArm& to);
RAYX_API void convertCurvature(const model_api::ParaboloidCurvature& from, model_api::ParaboloidVertex& to);
RAYX_API void convertCurvature(const model_api::ParabolicCylinderCurvature& from, model_api::ParabolicCylinderArm& to);
RAYX_API void convertCurvature(const model_api::ParabolicCylinderCurvature& from, model_api::ParabolicCylinderVertex& to);
RAYX_API void convertCurvature(const model_api::HyperboloidCurvature& from, model_api::HyperboloidArms& to);
RAYX_API void convertCurvature(const model_api::HyperboloidCurvature& from, model_api::HyperboloidAxes& to);
RAYX_API void convertCurvature(const model_api::HyperbolicCylinderCurvature& from, model_api::HyperbolicCylinderArms& to);
RAYX_API void convertCurvature(const model_api::HyperbolicCylinderCurvature& from, model_api::HyperbolicCylinderAxes& to);
RAYX_API void convertCurvature(const model_api::ConeCurvature& from, model_api::ConeAngle& to);

RAYX_API void convertCurvature(const model_api::SphereCurvature& from, const model_api::ArmsOfRadius& given, model_api::SphereArms& to);
RAYX_API void convertCurvature(const model_api::CylinderCurvature& from, const model_api::ArmsOfRadius& given, model_api::CylinderArms& to);
RAYX_API void convertCurvature(const model_api::ToroidCurvature& from, const model_api::OneArm& given, model_api::ToroidArms& to);
RAYX_API void convertCurvature(const model_api::ToroidCurvature& from, const model_api::ArmsOfToroid& given, model_api::ToroidSeparateArms& to);
RAYX_API void convertCurvature(const model_api::ConeCurvature& from, const model_api::ArmsOfCone& given, model_api::ConeArms& to);
RAYX_API void convertCurvature(const model_api::ConeCurvature& from, const model_api::LengthOfCone& given, model_api::ConeRadii& to);

}  // namespace rayx::detail

namespace rayx::model_api {

/// `curvature` as a `To`, a representation of the same family that its shape determines
template <typename To, typename From>
    requires requires(const From& curvature, To& to) { detail::convertCurvature(curvature, to); }
To convert(const From& curvature) {
    To to{};
    detail::convertCurvature(curvature, to);
    return to;
}

/// `curvature` as a `To`, a representation of the same family that its shape and `given` determine together
template <typename To, typename From, typename Given>
    requires requires(const From& curvature, const Given& given, To& to) { detail::convertCurvature(curvature, given, to); }
To convert(const From& curvature, const Given& given) {
    To to{};
    detail::convertCurvature(curvature, given, to);
    return to;
}

}  // namespace rayx::model_api
