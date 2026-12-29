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
#include <limits>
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

/// the hits of a sequential bounce, indexed by the slot of the ray, where it hits. The hit's position is in the new row
struct HitsView {
    double* distance;  ///< travelled since the previous event
    double* normalX;   ///< of the surface at the hit, in the element's frame, without slope error
    double* normalY;
    double* normalZ;
};

/// the nearest hits of a non-sequential bounce, indexed by the slot of the ray
struct NearestHitsView {
    int* elementIndex;  ///< NO_ELEMENT: the ray ended or hits nothing

    // only valid where an element is hit
    double* distance;   ///< travelled since the previous event
    double* hitpointX;  ///< in the element's frame, as the normal
    double* hitpointY;
    double* hitpointZ;
    double* normalX;  ///< without slope error
    double* normalY;
    double* normalZ;
};

constexpr int NO_ELEMENT = -1;

}  // namespace rayx::detail

namespace rayx::detail::kernel {

/// what the state of a non-sequential trace holds. All rays of a batch are from the same source, so that is left out
constexpr RayAttrMask STATE_ATTRS = RayAttrMask::All & ~RayAttrMask::SourceId;

/// what a sequential bounce writes. The other attributes are the same for the whole row, or for all rows
constexpr RayAttrMask SEQUENTIAL_STATE_ATTRS = RayAttrMask::Position | RayAttrMask::Direction | RayAttrMask::ElectricField |
                                               RayAttrMask::OpticalPathLength | RayAttrMask::Order | RayAttrMask::EventType | RayAttrMask::RngCtr;

/**
 *  Intersects the ray in slot `i` with one element of curvature `CurvatureT`.
 *
 *  On a hit, writes its position and the ray's incident direction, both in the element's frame, to the new row. If the
 *  ray already ended or misses, the slot is marked as holding no event. `dst` may be `src`.
 *
 *  @param fromTransform of the object the ray's last event happened at
 *  @param toTransform   of the element
 */
template <typename CurvatureT>
ALPAKA_FN_ACC void intersectElement(const int i, const SequentialRowView& dst, const SequentialRowView& src, const HitsView& __restrict hits,
                                    const model_core::Transform& __restrict fromTransform, const model_core::Transform& __restrict toTransform,
                                    const model_core::SurfaceElementGeometry& __restrict geometry) {
    if (!src.isHit[i] || isRayTerminated(src.state.eventType[i])) {
        dst.isHit[i] = false;
        return;
    }

    auto position  = glm::dvec3(src.state.positionX[i], src.state.positionY[i], src.state.positionZ[i]);
    auto direction = glm::dvec3(src.state.directionX[i], src.state.directionY[i], src.state.directionZ[i]);
    rayMatrixMult(fromTransform.out, position, direction);
    rayMatrixMult(toTransform.in, position, direction);

    const auto col = findCollisionWithCurvature(position, direction, *std::get_if<CurvatureT>(&geometry.curvature), geometry.area);
    dst.isHit[i]   = col.has_value();
    if (!col) return;

    hits.distance[i] = glm::length(position - col->hitpoint);
    hits.normalX[i]  = col->normal.x;
    hits.normalY[i]  = col->normal.y;
    hits.normalZ[i]  = col->normal.z;

    dst.state.positionX[i]  = col->hitpoint.x;
    dst.state.positionY[i]  = col->hitpoint.y;
    dst.state.positionZ[i]  = col->hitpoint.z;
    dst.state.directionX[i] = direction.x;
    dst.state.directionY[i] = direction.y;
    dst.state.directionZ[i] = direction.z;
}

/**
 *  Searches the elements `elements[0 .. numElements)`, all of curvature `CurvatureT`, for the nearest hit of the ray in
 *  slot `i`, and keeps it if it is nearer than the one found so far. Launched once per curvature; `isFirst` marks the
 *  launch that finds the hits uninitialized. Of hits at equal distance, the element listed first in the beamline wins.
 */
template <typename CurvatureT>
ALPAKA_FN_ACC void intersectNearest(const int i, const RaysView& __restrict state, const NearestHitsView& __restrict hits,
                                    const model_core::Transform* __restrict objectTransforms, const int* __restrict elementObjectIds,
                                    const model_core::SurfaceElementGeometry* __restrict geometries, const int* __restrict elements,
                                    const int numElements, const bool isFirst) {
    if (isRayTerminated(state.eventType[i])) {
        if (isFirst) hits.elementIndex[i] = NO_ELEMENT;
        return;
    }

    auto rayPosition  = glm::dvec3(state.positionX[i], state.positionY[i], state.positionZ[i]);
    auto rayDirection = glm::dvec3(state.directionX[i], state.directionY[i], state.directionZ[i]);
    rayMatrixMult(objectTransforms[state.objectId[i]].out, rayPosition, rayDirection);
    const auto searchStart = rayPosition + rayDirection * COLLISION_EPSILON;

    const auto previousElement = isFirst ? NO_ELEMENT : hits.elementIndex[i];
    auto bestElement           = previousElement;
    auto bestDistance          = previousElement == NO_ELEMENT ? std::numeric_limits<double>::max() : hits.distance[i];
    auto best                  = CollisionPoint{};

    for (int k = 0; k < numElements; ++k) {
        const auto elementIndex = elements[k];
        const auto& geometry    = geometries[elementIndex];
        const auto& transform   = objectTransforms[elementObjectIds[elementIndex]];

        auto position  = searchStart;
        auto direction = rayDirection;
        rayMatrixMult(transform.in, position, direction);

        const auto col = findCollisionWithCurvature(position, direction, *std::get_if<CurvatureT>(&geometry.curvature), geometry.area);
        if (!col) continue;

        // only ahead of the ray: a quadric's or toroid's intersection may lie on the line behind it
        if (glm::dot(col->hitpoint - position, direction) <= 0.0) continue;

        // from where the ray is, not from where the search starts
        const auto distance = glm::length(glm::dvec3(transform.in * glm::dvec4(rayPosition, 1)) - col->hitpoint);
        if (distance < bestDistance || (distance == bestDistance && elementIndex < bestElement)) {
            bestElement  = elementIndex;
            bestDistance = distance;
            best         = *col;
        }
    }

    if (bestElement == previousElement) {
        if (isFirst) hits.elementIndex[i] = NO_ELEMENT;
        return;
    }

    hits.elementIndex[i] = bestElement;
    hits.distance[i]     = bestDistance;
    hits.hitpointX[i]    = best.hitpoint.x;
    hits.hitpointY[i]    = best.hitpoint.y;
    hits.hitpointZ[i]    = best.hitpoint.z;
    hits.normalX[i]      = best.normal.x;
    hits.normalY[i]      = best.normal.y;
    hits.normalZ[i]      = best.normal.z;
}

/**
 *  What hitting an element does to a ray: the way to it, the slope error, and the element's behavior.
 *
 *  @param ray has the hit's position and the incident direction, both in the element's frame, and the electric field of
 *             its previous event, in the frame of the object that one happened at
 */
template <typename BehaviorT>
ALPAKA_FN_ACC void applyHit(Ray& __restrict ray, const double distance, const glm::dvec3& __restrict normal,
                            const model_core::Transform& __restrict fromTransform, const model_core::Transform& __restrict toTransform,
                            const model_core::SlopeError& __restrict slopeError, const BehaviorT& __restrict behavior,
                            const model_core::MaterialTable& __restrict materials) {
    ray.electric_field = glm::dmat3(toTransform.in) * (glm::dmat3(fromTransform.out) * ray.electric_field);
    ray.optical_path_length += distance;
    ray.electric_field = advanceElectricField(ray.electric_field, energyToWaveLength(ray.energy), distance);
    ray.event_type     = EventType::HitElement;

    const auto col = CollisionPoint{
        .hitpoint = ray.position,
        .normal   = applySlopeError(normal, slopeError, SlopeErrorOrientation::Cartesian, ray.rng),
    };
    behaveAs(ray, col, behavior, materials);
}

/// applies the element of behavior `BehaviorT` that intersectElement() found the ray in slot `i` to hit, and completes its
/// event in the new row. `dst` may be `src`
template <typename BehaviorT>
ALPAKA_FN_ACC void shadeElement(const int i, const SequentialRowView& dst, const SequentialRowView& src, const HitsView& __restrict hits,
                                const model_core::Transform& __restrict fromTransform, const model_core::Transform& __restrict toTransform,
                                const model_core::SlopeError& __restrict slopeError, const BehaviorT& __restrict behavior,
                                const model_core::MaterialTable& __restrict materials) {
    if (!dst.isHit[i]) return;

    constexpr auto INTERSECT_ATTRS = RayAttrMask::Position | RayAttrMask::Direction;
    // the order is loaded, too: an event at which a ray is absorbed keeps the order of the one before
    constexpr auto PREVIOUS_ATTRS =
        RayAttrMask::ElectricField | RayAttrMask::OpticalPathLength | RayAttrMask::Energy | RayAttrMask::Order | RayAttrMask::RngCtr;

    Ray ray;
    loadRayAttrs<INTERSECT_ATTRS>(i, dst.state, ray);
    loadRayAttrs<PREVIOUS_ATTRS>(i, src.state, ray);
    const auto normal = glm::dvec3(hits.normalX[i], hits.normalY[i], hits.normalZ[i]);
    applyHit(ray, hits.distance[i], normal, fromTransform, toTransform, slopeError, behavior, materials);
    storeRayAttrs<SEQUENTIAL_STATE_ATTRS & ~RayAttrMask::Position>(i, dst.state, ray);
}

/// applies the element of behavior `BehaviorT` that the ray in slot `src` of `srcState` hits, and writes its new event to
/// slot `dst` of `dstState`
template <typename BehaviorT>
ALPAKA_FN_ACC void shadeInto(const int dst, const int src, const RaysView& __restrict dstState, const RaysView& __restrict srcState,
                             const NearestHitsView& __restrict hits, const model_core::Transform* __restrict objectTransforms,
                             const bool* __restrict objectRecordMask, const int* __restrict elementObjectIds,
                             const model_core::SurfaceElementGeometry* __restrict geometries, const model_core::Behavior* __restrict behaviors,
                             const model_core::MaterialTable& __restrict materials) {
    Ray ray;
    loadRayAttrs<STATE_ATTRS & ~(RayAttrMask::Position | RayAttrMask::EventType)>(src, srcState, ray);

    const auto elementIndex   = hits.elementIndex[src];
    const auto objectId       = elementObjectIds[elementIndex];
    const auto& fromTransform = objectTransforms[ray.object_id];
    const auto& toTransform   = objectTransforms[objectId];

    // events that are not recorded do not count
    if (objectRecordMask[ray.object_id]) ++ray.path_event_id;

    ray.object_id = objectId;
    ray.position  = glm::dvec3(hits.hitpointX[src], hits.hitpointY[src], hits.hitpointZ[src]);
    ray.direction = glm::dvec3(toTransform.in * (fromTransform.out * glm::dvec4(ray.direction, 0)));

    const auto normal = glm::dvec3(hits.normalX[src], hits.normalY[src], hits.normalZ[src]);
    applyHit(ray, hits.distance[src], normal, fromTransform, toTransform, geometries[elementIndex].slopeError,
             *std::get_if<BehaviorT>(&behaviors[elementIndex]), materials);

    storeRayAttrs<STATE_ATTRS>(dst, dstState, ray);
}

}  // namespace rayx::detail::kernel
