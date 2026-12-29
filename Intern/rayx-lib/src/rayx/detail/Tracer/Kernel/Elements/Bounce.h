/**
 *  @file
 *  @brief The two halves of a bounce as wavefront kernels run them: finding a ray's hit, and what the hit does to the ray.
 *
 *  Both work on the ray state in structure of arrays form, one ray per slot, and are instantiated for the one curvature
 *  or behavior they handle, so that a kernel needs registers for nothing else.
 *
 *  The state doubles as the events: after shading, a slot holds the ray as it is recorded, in the frame of the element
 *  it hit. So intersecting starts by bringing the ray from the frame of the previous object into the next element's.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>
#include <variant>

#include "rayx/detail/Rays.h"
#include "rayx/detail/Tracer/Kernel/ElectricField.h"
#include "rayx/detail/Tracer/Kernel/Elements/ApplySlopeError.h"
#include "rayx/detail/Tracer/Kernel/Elements/Behave.h"
#include "rayx/detail/Tracer/Kernel/Elements/Collision.h"
#include "rayx/detail/Tracer/Kernel/EventType.h"
#include "rayx/detail/Tracer/Kernel/RaysView.h"
#include "rayx/detail/Tracer/Kernel/RecordEvent.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail {

/// what intersecting hands to shading besides the state, indexed by slot
struct HitsView {
    /// whether the slot's ray hit an object in the current bounce, i.e. whether the slot holds an event
    bool* isHit;

    // only valid where isHit
    double* distance;  ///< travelled since the previous event
    double* normalX;   ///< of the surface at the hit, in the element's frame, without slope error
    double* normalY;
    double* normalZ;
};

}  // namespace rayx::detail

namespace rayx::detail::kernel {

/// the order is loaded, too: an event at which a ray is absorbed keeps the order of the one before
constexpr RayAttrMask SHADE_LOAD_ATTRS = RayAttrMask::Position | RayAttrMask::Direction | RayAttrMask::ElectricField |
                                         RayAttrMask::OpticalPathLength | RayAttrMask::Energy | RayAttrMask::Order |
                                         RayAttrMask::RngCtr;

constexpr RayAttrMask SHADE_STORE_ATTRS = RayAttrMask::Direction | RayAttrMask::ElectricField | RayAttrMask::OpticalPathLength | RayAttrMask::Order |
                                          RayAttrMask::EventType | RayAttrMask::RngCtr;

/**
 *  Intersects the ray in slot `i` with one element of curvature `CurvatureT`.
 *
 *  On a hit, moves the ray to it, in the element's frame. A ray that already ended or that misses keeps its state, and
 *  its slot is marked as holding no event.
 *
 *  @param fromTransform of the object the ray's last event happened at
 *  @param toTransform   of the element
 */
template <typename CurvatureT>
ALPAKA_FN_ACC void intersectElement(const int i, const RaysView& __restrict state, const HitsView& __restrict hits,
                                    const model_core::Transform& __restrict fromTransform, const model_core::Transform& __restrict toTransform,
                                    const model_core::SurfaceElementGeometry& __restrict geometry) {
    if (!hits.isHit[i]) return;

    if (isRayTerminated(state.eventType[i])) {
        hits.isHit[i] = false;
        return;
    }

    auto position  = glm::dvec3(state.positionX[i], state.positionY[i], state.positionZ[i]);
    auto direction = glm::dvec3(state.directionX[i], state.directionY[i], state.directionZ[i]);
    rayMatrixMult(fromTransform.out, position, direction);
    rayMatrixMult(toTransform.in, position, direction);

    const auto col = findCollisionWithCurvature(position, direction, *std::get_if<CurvatureT>(&geometry.curvature), geometry.area);
    if (!col) {
        hits.isHit[i] = false;
        return;
    }

    hits.distance[i] = glm::length(position - col->hitpoint);
    hits.normalX[i]  = col->normal.x;
    hits.normalY[i]  = col->normal.y;
    hits.normalZ[i]  = col->normal.z;

    state.positionX[i]  = col->hitpoint.x;
    state.positionY[i]  = col->hitpoint.y;
    state.positionZ[i]  = col->hitpoint.z;
    state.directionX[i] = direction.x;
    state.directionY[i] = direction.y;
    state.directionZ[i] = direction.z;
}

/**
 *  Applies the behavior `BehaviorT` of the element that the ray in slot `i` was moved to by intersectElement(). Slots
 *  without a hit stay untouched.
 */
template <typename BehaviorT>
ALPAKA_FN_ACC void shadeHit(const int i, const RaysView& __restrict state, const HitsView& __restrict hits,
                            const model_core::Transform& __restrict fromTransform, const model_core::Transform& __restrict toTransform,
                            const model_core::SlopeError& __restrict slopeError, const BehaviorT& __restrict behavior,
                            const model_core::MaterialTable& __restrict materials) {
    if (!hits.isHit[i]) return;

    Ray ray;
    loadRayAttrs<SHADE_LOAD_ATTRS>(i, state, ray);

    // intersecting left the field alone, so it is still in the previous object's frame
    ray.electric_field = glm::dmat3(toTransform.in) * (glm::dmat3(fromTransform.out) * ray.electric_field);

    const auto distance = hits.distance[i];
    ray.optical_path_length += distance;
    ray.electric_field = advanceElectricField(ray.electric_field, energyToWaveLength(ray.energy), distance);
    ray.event_type     = EventType::HitElement;

    const auto normal = glm::dvec3(hits.normalX[i], hits.normalY[i], hits.normalZ[i]);
    const auto col    = CollisionPoint{
           .hitpoint = ray.position,
           .normal   = applySlopeError(normal, slopeError, SlopeErrorOrientation::Cartesian, ray.rng),
    };

    behaveAs(ray, col, behavior, materials);

    storeRayAttrs<SHADE_STORE_ATTRS>(i, state, ray);
}

}  // namespace rayx::detail::kernel
