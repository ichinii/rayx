/**
 *  @file
 *  @brief Turning a curvature into another representation of the same shape.
 *
 *      const auto axes = rayx::convert<rayx::EllipsoidAxes>(rayx::EllipsoidArms{2000.0, 1000.0, 0.05});
 *
 *  Of a beamline's curvature, nobody needs to know which representation it holds. If it is another shape, that throws:
 *
 *      mirror.curvature = rayx::convert<rayx::EllipsoidAxes>(mirror.curvature);
 *
 *  From a representation itself, converting to another shape is a compile error.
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
 *  A curvature that is a `To` already is returned as it is. Throws InvalidInputError if there is no such representation: no angle focuses
 *  the sphere at the arms asked for, for example.
 */

#pragma once

#include <concepts>
#include <utility>
#include <variant>

#include "rayx/detail/BuildConfig.h"
#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Misc.h"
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

// Each shape has one main representation. The others are converted to it, and from it to where they are wanted.

RAYX_API model_api::SphereRadius toMain(const model_api::SphereRadius& curvature);
RAYX_API model_api::SphereRadius toMain(const model_api::SphereArms& curvature);
RAYX_API model_api::CylinderRadius toMain(const model_api::CylinderRadius& curvature);
RAYX_API model_api::CylinderRadius toMain(const model_api::CylinderArms& curvature);
RAYX_API model_api::ToroidRadii toMain(const model_api::ToroidRadii& curvature);
RAYX_API model_api::ToroidRadii toMain(const model_api::ToroidArms& curvature);
RAYX_API model_api::ToroidRadii toMain(const model_api::ToroidSeparateArms& curvature);
RAYX_API model_api::EllipsoidArms toMain(const model_api::EllipsoidArms& curvature);
RAYX_API model_api::EllipsoidArms toMain(const model_api::EllipsoidAxes& curvature);
RAYX_API model_api::EllipticCylinderArms toMain(const model_api::EllipticCylinderArms& curvature);
RAYX_API model_api::EllipticCylinderArms toMain(const model_api::EllipticCylinderAxes& curvature);
RAYX_API model_api::TriaxialEllipsoidArms toMain(const model_api::TriaxialEllipsoidArms& curvature);
RAYX_API model_api::TriaxialEllipsoidArms toMain(const model_api::TriaxialEllipsoidAxes& curvature);
RAYX_API model_api::ParaboloidArm toMain(const model_api::ParaboloidArm& curvature);
RAYX_API model_api::ParaboloidArm toMain(const model_api::ParaboloidVertex& curvature);
RAYX_API model_api::ParabolicCylinderArm toMain(const model_api::ParabolicCylinderArm& curvature);
RAYX_API model_api::ParabolicCylinderArm toMain(const model_api::ParabolicCylinderVertex& curvature);
RAYX_API model_api::HyperboloidArms toMain(const model_api::HyperboloidArms& curvature);
RAYX_API model_api::HyperboloidArms toMain(const model_api::HyperboloidAxes& curvature);
RAYX_API model_api::HyperbolicCylinderArms toMain(const model_api::HyperbolicCylinderArms& curvature);
RAYX_API model_api::HyperbolicCylinderArms toMain(const model_api::HyperbolicCylinderAxes& curvature);
RAYX_API model_api::ConeAngle toMain(const model_api::ConeAngle& curvature);
RAYX_API model_api::ConeAngle toMain(const model_api::ConeArms& curvature);
RAYX_API model_api::ConeAngle toMain(const model_api::ConeRadii& curvature);

template <typename Main>
void fromMain(const Main& main, Main& to) {
    to = main;
}
RAYX_API void fromMain(const model_api::EllipsoidArms& main, model_api::EllipsoidAxes& to);
RAYX_API void fromMain(const model_api::EllipticCylinderArms& main, model_api::EllipticCylinderAxes& to);
RAYX_API void fromMain(const model_api::TriaxialEllipsoidArms& main, model_api::TriaxialEllipsoidAxes& to);
RAYX_API void fromMain(const model_api::HyperboloidArms& main, model_api::HyperboloidAxes& to);
RAYX_API void fromMain(const model_api::HyperbolicCylinderArms& main, model_api::HyperbolicCylinderAxes& to);
RAYX_API void fromMain(const model_api::ParaboloidArm& main, model_api::ParaboloidVertex& to);
RAYX_API void fromMain(const model_api::ParabolicCylinderArm& main, model_api::ParabolicCylinderVertex& to);

// where the main representation leaves something open
RAYX_API void fromMain(const model_api::SphereRadius& main, const model_api::ArmsOfRadius& given, model_api::SphereArms& to);
RAYX_API void fromMain(const model_api::CylinderRadius& main, const model_api::ArmsOfRadius& given, model_api::CylinderArms& to);
RAYX_API void fromMain(const model_api::ToroidRadii& main, const model_api::OneArm& given, model_api::ToroidArms& to);
RAYX_API void fromMain(const model_api::ToroidRadii& main, const model_api::ArmsOfToroid& given, model_api::ToroidSeparateArms& to);
RAYX_API void fromMain(const model_api::ConeAngle& main, const model_api::ArmsOfCone& given, model_api::ConeArms& to);
RAYX_API void fromMain(const model_api::ConeAngle& main, const model_api::LengthOfCone& given, model_api::ConeRadii& to);

/// the one conversion that does not need the main representation, which holds less than both
RAYX_API model_api::ToroidSeparateArms separateArms(const model_api::ToroidArms& curvature);

/// the main representation of the shape that `T` belongs to
template <typename T>
using MainOf = decltype(toMain(std::declval<const T&>()));

template <typename From, typename To>
concept SameShape = requires { requires std::same_as<MainOf<From>, MainOf<To>>; };

template <typename From, typename To>
concept Determines = std::same_as<From, To> || (std::same_as<From, model_api::ToroidArms> && std::same_as<To, model_api::ToroidSeparateArms>) ||
                     (SameShape<From, To> && requires(const MainOf<From>& main, To& to) { fromMain(main, to); });

template <typename From, typename Given, typename To>
concept DeterminesWith = SameShape<From, To> && requires(const MainOf<From>& main, const Given& given, To& to) { fromMain(main, given, to); };

template <typename Given, typename To>
concept Completes = requires(const MainOf<To>& main, const Given& given, To& to) { fromMain(main, given, to); };

}  // namespace rayx::detail

namespace rayx::model_api {

/// `curvature` as a `To`, a representation that its shape determines
template <typename To, typename From>
    requires detail::Determines<From, To>
To convert(const From& curvature) {
    if constexpr (std::same_as<From, To>) {
        return curvature;
    } else if constexpr (std::same_as<From, ToroidArms> && std::same_as<To, ToroidSeparateArms>) {
        return detail::separateArms(curvature);
    } else {
        To to{};
        detail::fromMain(detail::toMain(curvature), to);
        return to;
    }
}

/// `curvature` as a `To`, a representation that its shape and `given` determine together
template <typename To, typename From, typename Given>
    requires detail::DeterminesWith<From, Given, To>
To convert(const From& curvature, const Given& given) {
    To to{};
    detail::fromMain(detail::toMain(curvature), given, to);
    return to;
}

/// the same for whatever representation `curvature` holds. Throws InvalidInputError if that is another shape, or leaves something open.
/// `From` is exactly Curvature: a representation of its own must not become one here, and its error wait until it runs
template <typename To, std::same_as<Curvature> From>
    requires detail::contains_type_v<To, Curvature>
To convert(const From& curvature) {
    return std::visit(
        []<typename Held>(const Held& c) -> To {
            if constexpr (detail::Determines<Held, To>)
                return convert<To>(c);
            else if constexpr (detail::SameShape<Held, To>)
                throw InvalidInputError() << "the curvature's shape leaves open what is asked for, convert needs to be given more";
            else
                throw InvalidInputError() << "the curvature is another shape than the one asked for";
        },
        curvature);
}

template <typename To, std::same_as<Curvature> From, typename Given>
    requires detail::Completes<Given, To>
To convert(const From& curvature, const Given& given) {
    return std::visit(
        [&]<typename Held>(const Held& c) -> To {
            if constexpr (detail::DeterminesWith<Held, Given, To>)
                return convert<To>(c, given);
            else
                throw InvalidInputError() << "the curvature is another shape than the one asked for";
        },
        curvature);
}

}  // namespace rayx::model_api
