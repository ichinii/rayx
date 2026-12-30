/**
 *  @file
 *  @brief Finding where a ray meets an element's surface.
 *
 *  An element's SurfaceElementGeometry carries its area, curvature and slope error; its transform is
 *  looked up by object id through surfaceElementObjectIds.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>
#include <optional>
#include <variant>

#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

/// Two points of a ray's way this close together are the same place [mm]. Far above round-off, 1e-11 for a coordinate of 100 m
constexpr double SAME_PLACE = 1e-6;

struct CollisionPoint {
    glm::dvec3 hitpoint;
    glm::dvec3 normal;        ///< on the side the ray comes from
    bool fromBehind = false;  ///< whether that is the back of the element
};
static_assert(std::is_trivially_copyable_v<CollisionPoint>);

/**
 *  NOTE: reading these on the device needs --expt-relaxed-constexpr, and only through
 *  `operator bool`/`has_value`/`operator*`. `value()` pulls in a throw helper that is not constexpr.
 *  See other/complex-and-variant.md.
 */
using OptCollisionPoint = std::optional<CollisionPoint>;

struct CollisionWithElement {
    CollisionPoint point;
    double distance;  ///< along the ray [mm]; down to -SAME_PLACE for an element at the place the ray is at
    int elementIndex;
};
static_assert(std::is_trivially_copyable_v<CollisionWithElement>);
using OptCollisionWithElement = std::optional<CollisionWithElement>;

ALPAKA_FN_ACC OptCollisionPoint getQuadricCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                    const model_core::QuadricCurvature& __restrict q, const model_core::Area& __restrict area);

ALPAKA_FN_ACC OptCollisionPoint getCubicCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                  const model_core::CubicCurvature& __restrict cu);

ALPAKA_FN_ACC OptCollisionPoint getToroidCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                   const model_core::ToroidCurvature& __restrict toroid, bool isTriangul);

ALPAKA_FN_ACC OptCollisionPoint getPlaneCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection);

ALPAKA_FN_ACC OptCollisionPoint findCollisionInElementCoordsWithoutSlopeError(const glm::dvec3& __restrict rayPosition,
                                                                              const glm::dvec3& __restrict rayDirection,
                                                                              const model_core::Curvature& __restrict curvature,
                                                                              const model_core::Area& __restrict area, bool isTriangul);

/// how a ray got to where it is
struct LastHit {
    glm::fvec3 arriving  = {0, 0, 0};  ///< the global direction it arrived there with
    int elementIndex     = -1;         ///< the element it hit there; -1: none, it is still at the source
    bool elementDeflects = false;      ///< whether this element sends rays elsewhere
};

/// whether an element sends rays elsewhere. A slit does not: diffraction takes a ray through it all the same
ALPAKA_FN_ACC inline bool deflects(const model_core::Behavior& __restrict behavior) {
    static_assert(std::variant_size_v<model_core::Behavior> == 7, "deflects knows every Behavior alternative");
    return !std::holds_alternative<model_core::DetectorBehavior>(behavior) && !std::holds_alternative<model_core::SlitBehavior>(behavior) &&
           !std::holds_alternative<model_core::FoilBehavior>(behavior);
}

/**
 *  Where the ray meets the element `elementIndex` ahead of it, without slope error. All but `last` is in the element's coordinates.
 *
 *  An element may stand right where the ray is: a detector on a mirror, or in the plane of a slit. Round-off then puts it before or behind
 *  the ray. So the search starts a little behind the ray, by SAME_PLACE. Only for the element the ray leaves, it starts as much ahead.
 *
 *  Of the elements at the place of the last hit, the ray meets those that it goes through there. If the last element sent it off, it
 *  only touches one that it comes from and goes back to the same side of.
 *
 *  @param transform the element's
 */
ALPAKA_FN_ACC OptCollisionWithElement findCollisionAhead(const LastHit& __restrict last, const glm::dvec3& __restrict rayPosition,
                                                         const glm::dvec3& __restrict rayDirection, const model_core::Curvature& __restrict curvature,
                                                         const model_core::Area& __restrict area, const model_core::Transform& __restrict transform,
                                                         int elementIndex);

/**
 *  The nearest element the ray collides with, searching all of them, without slope error. Draws no random number.
 *
 *  Elements at the same place, within SAME_PLACE along the ray, are hit one after the other: those that the ray hits from the front in the
 *  order they are listed, then the others. A hit from behind ends the ray.
 *
 *  Guaranteed:
 *  - A ray does not pass through an element because another one is at the same place, and is not absorbed by the back of one it never went
 *    through. So its way is right, whichever of the elements record it.
 *  - A ray hits an element at most once at a place, so it never goes round in circles there.
 *
 *  Not guaranteed:
 *  - Which elements record the ray where a mirror or grating is among them: it hides those listed after it.
 *  - The edge between two mirrors. A ray that has to go back there to one listed earlier, or already hit, passes through it. This takes a
 *    hit within a few SAME_PLACE of the edge, at an edge of any angle, and gets more likely the sharper it is.
 *  - An edge within a single element. The search for the element the ray leaves starts SAME_PLACE ahead, which can skip the other side. No
 *    curvature has an edge today; one that does is better split into faces, each with its own index.
 *
 *  @param rayPosition      global, as `rayDirection`
 *  @param objectTransforms indexed by object id, so element `i` uses `objectTransforms[objectIds[i]]`
 *  @param objectIds        maps an element index to its object id
 */
ALPAKA_FN_ACC OptCollisionWithElement findNearestCollision(const LastHit& __restrict last, const glm::dvec3& __restrict rayPosition,
                                                           const glm::dvec3& __restrict rayDirection,
                                                           const model_core::SurfaceElementGeometry* __restrict geometries,
                                                           const model_core::Transform* __restrict objectTransforms, const int* __restrict objectIds,
                                                           int numSurfaceElements);

}  // namespace rayx::detail::kernel
