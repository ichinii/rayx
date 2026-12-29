/**
 *  @file
 *  @brief The two halves of a bounce as wavefront kernels run them: finding a ray's hit, and what the hit does to the ray.
 *
 *  Both work on the ray state in structure of arrays form, one ray per slot, and are instantiated for the one curvature
 *  or behavior they handle, so that a kernel needs registers for nothing else.
 *
 *  The state doubles as the events: after shading, a slot holds the ray as it is recorded, in the frame of the element
 *  it hit. So intersecting starts by bringing the ray from the frame of the previous object into the next element's.
 *
 *  There are two states, and while a ray is intersected from one, the other still holds its event before that. This is
 *  where the direction comes from that a ray arrived at its last hit with, see LastHit.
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

/// the events all rays of a batch have at one object of a sequential trace, each in the slot of its ray
struct SequentialRowView {
    RaysView state;
    bool* isHit;  ///< whether the slot's ray hit the object, i.e. whether the slot holds an event
};

/// where the rays hit, indexed by the slot of the ray: a CollisionWithElement in structure of arrays form
struct HitsView {
    double* distance;
    double* normalX;  ///< without slope error
    double* normalY;
    double* normalZ;
    bool* fromBehind;
};

/// the element of a sequential bounce, and the objects the rays come from
struct SequentialStep {
    const model_core::Transform* before;  ///< of the object before `from`; only read if `elementIndex` > 0
    const model_core::Transform* from;    ///< of the object the rays are at
    const model_core::Transform* to;      ///< of the element
    const model_core::SurfaceElementGeometry* geometry;
    const model_core::Behavior* behavior;
    int elementIndex;
    bool lastDeflects;  ///< whether the element before this one does, see LastHit
};

}  // namespace rayx::detail

namespace rayx::detail::kernel {

/// what a sequential bounce writes. The other attributes are the same for the whole row, or for all rows
constexpr RayAttrMask SEQUENTIAL_STATE_ATTRS = RayAttrMask::Position | RayAttrMask::Direction | RayAttrMask::ElectricField |
                                               RayAttrMask::OpticalPathLength | RayAttrMask::Order | RayAttrMask::EventType | RayAttrMask::RngCtr;

ALPAKA_FN_ACC inline glm::dvec3 loadPosition(const int i, const RaysView& __restrict state) {
    return {state.positionX[i], state.positionY[i], state.positionZ[i]};
}
ALPAKA_FN_ACC inline glm::dvec3 loadDirection(const int i, const RaysView& __restrict state) {
    return {state.directionX[i], state.directionY[i], state.directionZ[i]};
}

ALPAKA_FN_ACC inline void storeHit(const int i, const HitsView& __restrict hits, const CollisionWithElement& __restrict col) {
    hits.distance[i]   = col.distance;
    hits.normalX[i]    = col.point.normal.x;
    hits.normalY[i]    = col.point.normal.y;
    hits.normalZ[i]    = col.point.normal.z;
    hits.fromBehind[i] = col.point.fromBehind;
}

/**
 *  Intersects the ray in slot `i` with the element of `step`, which has the curvature `CurvatureT`.
 *
 *  On a hit, writes its position and the ray's incident direction, both in the element's frame, to the new row `dst`. If
 *  the ray already ended or misses, the slot is marked as holding no event.
 *
 *  @param dst still holds the row before `src`
 */
template <typename CurvatureT>
ALPAKA_FN_ACC void intersectElement(const int i, const SequentialRowView& dst, const SequentialRowView& src, const HitsView& __restrict hits,
                                    const SequentialStep& __restrict step) {
    if (!src.isHit[i] || isRayTerminated(src.state.eventType[i])) {
        dst.isHit[i] = false;
        return;
    }

    auto position  = loadPosition(i, src.state);
    auto direction = loadDirection(i, src.state);
    rayMatrixMult(step.from->out, position, direction);
    rayMatrixMult(step.to->in, position, direction);

    auto col =
        findCollisionAhead(false, position, direction, *std::get_if<CurvatureT>(&step.geometry->curvature), step.geometry->area, step.elementIndex);
    if (col && isAtLastHit(step.elementIndex - 1, *col)) {
        const auto last = LastHit{.arriving        = glm::dmat3(step.before->out) * loadDirection(i, dst.state),
                                  .elementIndex    = step.elementIndex - 1,
                                  .elementDeflects = step.lastDeflects};
        if (isOnlyTouched(last, *col, *step.to)) col = std::nullopt;
    }

    dst.isHit[i] = col.has_value();
    if (!col) return;

    storeHit(i, hits, *col);
    dst.state.positionX[i]  = col->point.hitpoint.x;
    dst.state.positionY[i]  = col->point.hitpoint.y;
    dst.state.positionZ[i]  = col->point.hitpoint.z;
    dst.state.directionX[i] = direction.x;
    dst.state.directionY[i] = direction.y;
    dst.state.directionZ[i] = direction.z;
}

/**
 *  What the hit in slot `i` of `hits` does to the ray: the way to it, the slope error, and the element's behavior.
 *
 *  @param ray has the hit's position and the incident direction, both in the element's frame, and the electric field of
 *             its previous event, in the frame of the object that one happened at
 */
template <typename BehaviorT>
ALPAKA_FN_ACC void applyHit(Ray& __restrict ray, const int i, const HitsView& __restrict hits, const model_core::Transform& __restrict from,
                            const model_core::Transform& __restrict to, const model_core::SlopeError& __restrict slopeError,
                            const BehaviorT& __restrict behavior, const model_core::MaterialTable& __restrict materials) {
    const auto distance = hits.distance[i];
    ray.optical_path_length += distance;
    ray.electric_field = glm::dmat3(to.in) * (glm::dmat3(from.out) * ray.electric_field);
    ray.electric_field = advanceElectricField(ray.electric_field, energyToWaveLength(ray.energy), distance);
    ray.event_type     = EventType::HitElement;

    const auto normal = glm::dvec3(hits.normalX[i], hits.normalY[i], hits.normalZ[i]);
    const auto col    = CollisionPoint{
           .hitpoint   = ray.position,
           .normal     = applySlopeError(normal, slopeError, SlopeErrorOrientation::Cartesian, ray.rng),
           .fromBehind = hits.fromBehind[i],
    };
    behave(ray, col, behavior, materials);
}

/// applies the element of `step`, which has the behavior `BehaviorT`, to the ray in slot `i` if intersectElement() found that it hits
/// it, and completes its event in the new row
template <typename BehaviorT>
ALPAKA_FN_ACC void shadeElement(const int i, const SequentialRowView& dst, const SequentialRowView& src, const HitsView& __restrict hits,
                                const SequentialStep& __restrict step, const model_core::MaterialTable& __restrict materials) {
    if (!dst.isHit[i]) return;

    Ray ray;
    loadRayAttrs<RayAttrMask::Position | RayAttrMask::Direction>(i, dst.state, ray);
    loadRayAttrs<RayAttrMask::ElectricField | RayAttrMask::OpticalPathLength | RayAttrMask::Energy | RayAttrMask::RngCtr>(i, src.state, ray);
    applyHit(ray, i, hits, *step.from, *step.to, step.geometry->slopeError, *std::get_if<BehaviorT>(step.behavior), materials);
    storeRayAttrs<SEQUENTIAL_STATE_ATTRS & ~RayAttrMask::Position>(i, dst.state, ray);
}

}  // namespace rayx::detail::kernel
