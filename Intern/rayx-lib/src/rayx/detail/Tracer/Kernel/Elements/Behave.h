/**
 *  @file
 *  @brief What happens to a ray at the element it hit, one function per behavior.
 *
 *  Each `behave*` function gets a `Ray ray` (in element-coords), the element's behavior and the `CollisionPoint col`.
 *  `col.hitpoint` expresses where the given ray will hit the element (in element-coords).
 *  `col.normal` expresses the normal of the surface, at `col.hitpoint` (in element-coords).
 *  The ray has already been moved to the hitpoint, and its object_id has been set accordingly.
 *
 *  The `behave*` functions will
 *  - change the rays direction, typically by reflecting using the normal
 *  - change the rays electric field
 *  - potentially absorb the ray (by calling `terminateRay(_, EventType::Absorbed)`)
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <cmath>
#include <type_traits>
#include <variant>

#include "rayx/detail/Tracer/Kernel/Elements/AreaFns.h"
#include "rayx/detail/Tracer/Kernel/Elements/Collision.h"
#include "rayx/detail/Tracer/Kernel/Elements/Crystal.h"
#include "rayx/detail/Tracer/Kernel/Elements/Diffraction.h"
#include "rayx/detail/Tracer/Kernel/Elements/Efficiency.h"
#include "rayx/detail/Tracer/Kernel/Elements/LineDensity.h"
#include "rayx/detail/Tracer/Kernel/Elements/Refrac.h"
#include "rayx/detail/Tracer/Kernel/Elements/RefractiveIndex.h"
#include "rayx/detail/Tracer/Kernel/EventType.h"
#include "rayx/detail/Tracer/Kernel/Ray.h"
#include "rayx/detail/Tracer/Kernel/Rng.h"
#include "rayx/detail/Tracer/Kernel/Throw.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

ALPAKA_FN_ACC void behaveCrystal(Ray& __restrict ray, const model_core::CrystalBehavior& __restrict crystal, const CollisionPoint& __restrict col);
ALPAKA_FN_ACC void behaveSlit(Ray& __restrict ray, const model_core::SlitBehavior& __restrict slit);
ALPAKA_FN_ACC void behaveRZP(Ray& __restrict ray, const model_core::RzpBehavior& __restrict rzp, const CollisionPoint& __restrict col);
ALPAKA_FN_ACC void behaveGrating(Ray& __restrict ray, const model_core::GratingBehavior& __restrict grating, const CollisionPoint& __restrict col);
ALPAKA_FN_ACC void behaveMirror(Ray& __restrict ray, const model_core::MirrorBehavior& __restrict mirror, const CollisionPoint& __restrict col,
                                const model_core::MaterialTable& __restrict materials);
ALPAKA_FN_ACC void behaveFoil(Ray& __restrict ray, const model_core::FoilBehavior& __restrict foil, const CollisionPoint& __restrict col,
                              const model_core::MaterialTable& __restrict materials);
ALPAKA_FN_ACC void behaveDetector(Ray& __restrict ray);

/**
 *  What the element does to the ray that hit it.
 *
 *  @tparam BehaviorT an alternative of model_core::Behavior, so that a kernel for one behavior holds no code of the others, or the variant
 *                    itself
 */
template <typename BehaviorT>
ALPAKA_FN_ACC void behave(Ray& __restrict ray, const CollisionPoint& __restrict col, const BehaviorT& __restrict behavior,
                          const model_core::MaterialTable& __restrict materials);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

static_assert(std::variant_size_v<model_core::DiffractiveArea> == 2, "toArea and behaveSlit handle every DiffractiveArea alternative");

ALPAKA_FN_ACC inline model_core::Area toArea(const model_core::DiffractiveArea& __restrict area) {
    if (const auto* rect = std::get_if<model_core::RectArea>(&area)) return *rect;
    return *std::get_if<model_core::EllipseArea>(&area);
}

ALPAKA_FN_ACC inline void behaveCrystal(Ray& __restrict ray, const model_core::CrystalBehavior& __restrict crystal,
                                        const CollisionPoint& __restrict col) {
    ray.order = 0;

    const auto latticeNormal = getLatticeNormal(col.normal, crystal.offsetAngle);

    // the angle to the lattice planes, and by how much it exceeds the one to the surface: the offset angle, if the ray travels
    // along +z
    double theta0      = getTheta(ray.direction, latticeNormal);
    double offsetAngle = crystal.offsetAngle == 0 ? 0 : theta0 - getTheta(ray.direction, col.normal);
    double bragg       = getBraggAngle(ray.energy, crystal.dSpacing2);
    double asymmetry   = -getAsymmetryFactor(bragg, offsetAngle);

    double polFactorS = 1.0;
    double polFactorP = std::fabs(cos(2 * bragg));

    double wavelength = energyToWaveLength(ray.energy);
    double gamma      = getDiffractionPrefactor(wavelength, crystal.unitCellVolume);

    auto etaS = computeEta(theta0, bragg, asymmetry, crystal.structureFactorReFH, crystal.structureFactorImFH, crystal.structureFactorReFHC,
                           crystal.structureFactorImFHC, crystal.structureFactorReF0, crystal.structureFactorImF0, polFactorS, gamma);

    auto etaP = computeEta(theta0, bragg, asymmetry, crystal.structureFactorReFH, crystal.structureFactorImFH, crystal.structureFactorReFHC,
                           crystal.structureFactorImFHC, crystal.structureFactorReF0, crystal.structureFactorImF0, polFactorP, gamma);

    auto RS = computeR(etaS, crystal.structureFactorReFH, crystal.structureFactorImFH, crystal.structureFactorReFHC, crystal.structureFactorImFHC);
    auto RP = computeR(etaP, crystal.structureFactorReFH, crystal.structureFactorImFH, crystal.structureFactorReFHC, crystal.structureFactorImFHC);

    const auto incident_vec = ray.direction;
    glm::dvec3 reflect_vec;
    if (!getDiffractedDirection(incident_vec, col.normal, latticeNormal, wavelength, crystal.dSpacing2, reflect_vec)) {
        terminateRay(ray.event_type, EventType::BeyondHorizon);
        return;
    }
    ray.direction = reflect_vec;

    ComplexFresnelCoeffs fresnelCoeff = {RS, RP};

    // s and p refer to the plane of both directions. For a symmetric crystal that is the plane of incidence
    const auto bisector      = crystal.offsetAngle == 0 ? col.normal : glm::normalize(reflect_vec - incident_vec);
    const auto reflect_field = interceptReflectCrystal(ray.electric_field, incident_vec, reflect_vec, bisector, fresnelCoeff);
    ray.electric_field       = reflect_field;
}

// Implementation based on dynamical diffraction theory from:
// Batterman, B. W., & Cole, H. (1964). "Dynamical Diffraction of X Rays by Perfect Crystals".
// Reviews of Modern Physics, 36(3), 681-717. https://doi.org/10.1103/RevModPhys.36.681
ALPAKA_FN_ACC inline void behaveSlit(Ray& __restrict ray, const model_core::SlitBehavior& __restrict slit) {
    ray.order = 0;

    const auto& openingArea = slit.slitArea;
    bool withinOpening      = inArea(toArea(openingArea), ray.position.x, ray.position.z);
    bool withinBeamstop     = slit.hasBeamstop && inArea(toArea(slit.beamstopArea), ray.position.x, ray.position.z);

    if (!withinOpening || withinBeamstop) {
        terminateRay(ray.event_type, EventType::Absorbed);
        return;
    }

    // An opening in the xz plane spreads the components of the wave vector in this plane, each by the pattern of the opening's
    // full extent, also if it is tilted against the ray. The component along y follows from the wavelength. In units of the
    // wave number, these are the components of the direction.
    const auto incident     = ray.direction;
    const double wavelength = energyToWaveLength(ray.energy);
    if (!(wavelength > 0)) return;

    double x, z, y2;
    do {
        double dx = 0;
        double dz = 0;
        if (const auto* rect = std::get_if<model_core::RectArea>(&openingArea)) {
            fraun_diff(rect->width, wavelength, dx, ray.rng);
            fraun_diff(rect->height, wavelength, dz, ray.rng);
        } else if (const auto* ellipse = std::get_if<model_core::EllipseArea>(&openingArea)) {
            bessel_diff(ellipse->verticalDiameter, wavelength, dx, dz, ray.rng);
        }
        x  = incident.x + dx;
        z  = incident.z + dz;
        y2 = 1 - x * x - z * z;
    } while (!(y2 > 0));  // such a wave does not leave the slit

    ray.direction      = glm::dvec3(x, incident.y < 0 ? -glm::sqrt(y2) : glm::sqrt(y2), z);
    ray.electric_field = rotateFieldWithDirection(ray.electric_field, incident, ray.direction);
}

ALPAKA_FN_ACC inline void behaveRZP(Ray& __restrict ray, const model_core::RzpBehavior& __restrict rzp, const CollisionPoint& __restrict col) {
    double WL            = energyToWaveLength(ray.energy);
    double Ord           = rzp.diffractionOrder;
    int additional_order = int(rzp.additionalOrder);

    // calculate the RZP line density for the position of the intersection on the RZP
    double DX, DZ;
    RZPLineDensity(ray.position, col.normal, rzp, DX, DZ);

    // if additional zero order should be behaved, approx. half of the rays are randomly chosen to be behaved in order 0 (= ordinary reflection)
    // instead of the given order
    if (additional_order == 1 && ray.rng.nextDouble() > 0.5) Ord = 0;

    // only 2D case, not 2 1D gratings with 90 degree rotation as in old RAY
    double az           = WL * DZ * Ord * 1e-6;
    double ax           = WL * DX * Ord * 1e-6;
    const auto incident = ray.direction;
    refrac2D(ray, col.normal, az, ax);
    if (!isRayTerminated(ray.event_type)) ray.electric_field = rotateFieldWithDirection(ray.electric_field, incident, ray.direction);

    ray.order = static_cast<int>(Ord);
}

ALPAKA_FN_ACC inline void behaveGrating(Ray& __restrict ray, const model_core::GratingBehavior& __restrict grating,
                                        const CollisionPoint& __restrict col) {
    double WL               = energyToWaveLength(ray.energy);
    double lineDensity      = grating.lineDensity;
    double diffractionOrder = grating.diffractionOrder;

    // adjusted linedensity = WL * default_linedensity * order * 1e-06
    double adjustedLinedensity = vlsGrating(lineDensity, col.normal, ray.position.z, grating.vls.data()) * WL * diffractionOrder * 1e-06;
    ray.order                  = static_cast<int>(diffractionOrder);
    // no additional zero order here?

    // refraction
    const auto incident = ray.direction;
    refrac2D(ray, col.normal, adjustedLinedensity, 0);
    if (!isRayTerminated(ray.event_type)) ray.electric_field = rotateFieldWithDirection(ray.electric_field, incident, ray.direction);
}

/**
 *  The layers of `mirror.coating` are ordered from the top (the side facing vacuum) down to the
 *  substrate. The reflection amplitude is Parratt's recursion from the substrate up: the reflection
 *  at the substrate's surface, then one `reflectStep` per layer. A bare substrate takes no step.
 *
 *  Head on there is no plane of incidence, s and p are the same, and the amplitude applies to the
 *  whole transverse field.
 */
ALPAKA_FN_ACC inline void behaveMirror(Ray& __restrict ray, const model_core::MirrorBehavior& __restrict mirror, const CollisionPoint& __restrict col,
                                       const model_core::MaterialTable& __restrict materials) {
    // calculate the new direction after the reflection
    const auto incident_vec = ray.direction;
    const auto reflect_vec  = glm::reflect(incident_vec, col.normal);
    ray.direction           = reflect_vec;

    const auto& coating = mirror.coating;
    const int numLayers = coating.numLayers;

    constexpr int vacuum_material        = -1;
    const complex::Complex vacuum_ior    = getRefractiveIndex(ray.energy, vacuum_material, materials);
    const complex::Complex substrate_ior = getRefractiveIndex(ray.energy, mirror.substrate, materials);

    // directions as the cosine of the angle to the normal, see calcRefractCosine
    const auto incidentCos  = complex::Complex(glm::dot(-incident_vec, col.normal), 0.0);
    const double wavelength = energyToWaveLength(ray.energy);

    // walk the stack from the substrate up, keeping only the current medium. Snell's law gives the angle in any
    // medium straight from the incident one, so no medium needs the one below it. The medium on top of the
    // substrate is the lowest layer, or the vacuum for a bare substrate.
    auto ior      = vacuum_ior;
    auto cosTheta = incidentCos;
    if (numLayers > 0) {
        ior      = getRefractiveIndex(ray.energy, coating.layers[numLayers - 1].material, materials);
        cosTheta = calcRefractCosine(incidentCos, vacuum_ior, ior);
    }
    const auto substrateCos = calcRefractCosine(incidentCos, vacuum_ior, substrate_ior);

    auto amplitude = calcReflectAmplitude(cosTheta, substrateCos, ior, substrate_ior);
    for (int j = numLayers - 1; j >= 0; --j) {
        auto iorAbove = vacuum_ior;
        auto cosAbove = incidentCos;
        if (j > 0) {
            iorAbove = getRefractiveIndex(ray.energy, coating.layers[j - 1].material, materials);
            cosAbove = calcRefractCosine(incidentCos, vacuum_ior, iorAbove);
        }

        const auto& layer = coating.layers[j];
        const auto top    = calcReflectAmplitude(cosAbove, cosTheta, iorAbove, ior);
        amplitude         = reflectStep(amplitude, top, layerRoundTrip(cosTheta, ior, layer.thickness, wavelength));

        ior      = iorAbove;
        cosTheta = cosAbove;
    }

    // TODO: make this more robust
    const auto isNormalIncidence = incident_vec == -col.normal;
    const auto polmat            = isNormalIncidence ? calcReflectPolarizationMatrixAtNormalIncidence(amplitude)
                                                     : calcPolaririzationMatrix(incident_vec, reflect_vec, col.normal, amplitude);

    ray.electric_field = polmat * ray.electric_field;
    ray.order          = 0;
}

/**
 *  A foil is the stack vacuum | `foil.coating` | substrate | vacuum, with the coating's layers ordered from the side
 *  the ray enters down to the substrate. The transmission amplitude is the recursion of `transmitStep` from the back
 *  up: the substrate's back surface, then the substrate as a layer of `foil.substrateThickness`, then one step per
 *  coating layer.
 */
ALPAKA_FN_ACC inline void behaveFoil(Ray& __restrict ray, const model_core::FoilBehavior& __restrict foil, const CollisionPoint& __restrict col,
                                     const model_core::MaterialTable& __restrict materials) {
    const auto& coating = foil.coating;
    const int numLayers = coating.numLayers;

    constexpr int vacuum_material        = -1;
    const complex::Complex vacuum_ior    = getRefractiveIndex(ray.energy, vacuum_material, materials);
    const complex::Complex substrate_ior = getRefractiveIndex(ray.energy, foil.substrate, materials);

    // directions as the cosine of the angle to the normal, see calcRefractCosine
    const auto incidentCos  = complex::Complex(glm::abs(glm::dot(ray.direction, col.normal)), 0.0);
    const double wavelength = energyToWaveLength(ray.energy);

    // the back surface: from the substrate out into the vacuum, which leaves at the incident angle
    const auto substrateCos = calcRefractCosine(incidentCos, vacuum_ior, substrate_ior);
    auto amplitudes         = StackAmplitudes{
                .r = calcReflectAmplitude(substrateCos, incidentCos, substrate_ior, vacuum_ior),
                .t = calcRefractAmplitude(substrateCos, incidentCos, substrate_ior, vacuum_ior),
    };

    // walk up from the substrate as on a mirror, the substrate now being a layer of its own
    auto ior       = substrate_ior;
    auto cosTheta  = substrateCos;
    auto thickness = foil.substrateThickness;
    for (int j = numLayers; j >= 0; --j) {
        auto iorAbove = vacuum_ior;
        auto cosAbove = incidentCos;
        if (j > 0) {
            iorAbove = getRefractiveIndex(ray.energy, coating.layers[j - 1].material, materials);
            cosAbove = calcRefractCosine(incidentCos, vacuum_ior, iorAbove);
        }

        const auto topR = calcReflectAmplitude(cosAbove, cosTheta, iorAbove, ior);
        const auto topT = calcRefractAmplitude(cosAbove, cosTheta, iorAbove, ior);
        // keep the temporary: assigning to `amplitudes` directly, GCC computes the new t from the new r (miscompile, GCC 13 to 16)
        const auto next = transmitStep(amplitudes, topR, topT, layerPhase(cosTheta, ior, thickness, wavelength));
        amplitudes      = next;

        if (j > 0) thickness = coating.layers[j - 1].thickness;
        ior      = iorAbove;
        cosTheta = cosAbove;
    }

    // The amplitude holds the way through the stack, from the point the ray hits to the foil's back. The ray goes on from the
    // point it hits, so it travels the same way again: take the phase of this way through vacuum back
    double totalThickness = foil.substrateThickness;
    for (int j = 0; j < numLayers; ++j) totalThickness += coating.layers[j].thickness;
    const auto freeFlight = layerPhase(incidentCos, vacuum_ior, -totalThickness, wavelength);
    const auto transmit   = ComplexFresnelCoeffs{.s = amplitudes.t.s * freeFlight, .p = amplitudes.t.p * freeFlight};

    ray.electric_field = interceptFoil(ray.electric_field, ray.direction, col.normal, transmit);
    ray.order          = 0;
}

ALPAKA_FN_ACC inline void behaveDetector(Ray& __restrict ray) { ray.order = 0; }

template <typename BehaviorT>
ALPAKA_FN_ACC inline void behave(Ray& __restrict ray, const CollisionPoint& __restrict col, const BehaviorT& __restrict behavior,
                                 [[maybe_unused]] const model_core::MaterialTable& __restrict materials) {
    // every element acts on its front only
    if (col.fromBehind) {
        ray.order = 0;
        terminateRay(ray.event_type, EventType::Absorbed);
        return;
    }

    if constexpr (std::is_same_v<BehaviorT, model_core::MirrorBehavior>)
        behaveMirror(ray, behavior, col, materials);
    else if constexpr (std::is_same_v<BehaviorT, model_core::GratingBehavior>)
        behaveGrating(ray, behavior, col);
    else if constexpr (std::is_same_v<BehaviorT, model_core::SlitBehavior>)
        behaveSlit(ray, behavior);
    else if constexpr (std::is_same_v<BehaviorT, model_core::RzpBehavior>)
        behaveRZP(ray, behavior, col);
    else if constexpr (std::is_same_v<BehaviorT, model_core::CrystalBehavior>)
        behaveCrystal(ray, behavior, col);
    else if constexpr (std::is_same_v<BehaviorT, model_core::DetectorBehavior>)
        behaveDetector(ray);
    else if constexpr (std::is_same_v<BehaviorT, model_core::FoilBehavior>)
        behaveFoil(ray, behavior, col, materials);
    else
        static_assert(!std::is_same_v<BehaviorT, BehaviorT>, "behave handles every Behavior alternative");
}

template <>
ALPAKA_FN_ACC inline void behave(Ray& __restrict ray, const CollisionPoint& __restrict col, const model_core::Behavior& __restrict behavior,
                                 const model_core::MaterialTable& __restrict materials) {
    static_assert(std::variant_size_v<model_core::Behavior> == 7, "behave handles every Behavior alternative");

    if (const auto* mirror = std::get_if<model_core::MirrorBehavior>(&behavior)) {
        behave(ray, col, *mirror, materials);
    } else if (const auto* grating = std::get_if<model_core::GratingBehavior>(&behavior)) {
        behave(ray, col, *grating, materials);
    } else if (const auto* slit = std::get_if<model_core::SlitBehavior>(&behavior)) {
        behave(ray, col, *slit, materials);
    } else if (const auto* rzp = std::get_if<model_core::RzpBehavior>(&behavior)) {
        behave(ray, col, *rzp, materials);
    } else if (const auto* crystal = std::get_if<model_core::CrystalBehavior>(&behavior)) {
        behave(ray, col, *crystal, materials);
    } else if (const auto* detector = std::get_if<model_core::DetectorBehavior>(&behavior)) {
        behave(ray, col, *detector, materials);
    } else if (const auto* foil = std::get_if<model_core::FoilBehavior>(&behavior)) {
        behave(ray, col, *foil, materials);
    } else {
        RAYX_DETAIL_KERNEL_THROW("invalid behavior type!");
    }
}

}  // namespace rayx::detail::kernel
