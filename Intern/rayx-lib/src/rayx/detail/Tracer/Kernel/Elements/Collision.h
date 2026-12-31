/**
 *  @file
 *  @brief Finding where a ray meets an element's surface.
 *
 *  An element's SurfaceElementGeometry carries its area, curvature and slope error; its transform is
 *  looked up by object id through surfaceElementObjectIds.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <cmath>
#include <glm/glm.hpp>
#include <limits>
#include <optional>
#include <type_traits>
#include <variant>

#include "rayx/detail/Tracer/Kernel/Elements/AreaFns.h"
#include "rayx/detail/Tracer/Kernel/Elements/Cubic.h"
#include "rayx/detail/Tracer/Kernel/Throw.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"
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

/**
 *  Where a ray meets an element's surface, without slope error, all in the element's coordinates.
 *
 *  @tparam CurvatureT an alternative of model_core::Curvature, so that a kernel for one curvature holds no code of the others, or the
 *                     variant itself
 */
template <typename CurvatureT>
ALPAKA_FN_ACC OptCollisionPoint findCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                              const CurvatureT& __restrict curvature, const model_core::Area& __restrict area);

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

/// whether a ray hits `a` before `b`: the nearer one; of two at the same place the one it hits from the front, then the one listed first.
/// So two hits have an order that does not depend on which is found first
ALPAKA_FN_ACC inline bool isHitBefore(const CollisionWithElement& __restrict a, const CollisionWithElement& __restrict b) {
    if (glm::abs(a.distance - b.distance) > SAME_PLACE) return a.distance < b.distance;
    if (a.point.fromBehind != b.point.fromBehind) return b.point.fromBehind;
    return a.elementIndex < b.elementIndex;
}

/**
 *  Where the ray meets the element `elementIndex` ahead of it, without slope error. All in the element's coordinates.
 *
 *  An element may stand right where the ray is: a detector on a mirror, or in the plane of a slit. Round-off then puts it before or behind
 *  the ray. So the search starts a little behind the ray, by SAME_PLACE. Only for the element the ray leaves, it starts as much ahead.
 *
 *  @param isLeaving whether the element is the one the ray hit last
 */
template <typename CurvatureT>
ALPAKA_FN_ACC OptCollisionWithElement findCollisionAhead(bool isLeaving, const glm::dvec3& __restrict rayPosition,
                                                         const glm::dvec3& __restrict rayDirection, const CurvatureT& __restrict curvature,
                                                         const model_core::Area& __restrict area, int elementIndex);

/// whether `col` is where the ray is, at the place of its last hit, but on another element. That is rare, and isOnlyTouched() then tells
/// whether it is a hit
ALPAKA_FN_ACC inline bool isAtLastHit(const int lastElementIndex, const CollisionWithElement& __restrict col) {
    return col.distance <= SAME_PLACE && lastElementIndex >= 0 && col.elementIndex != lastElementIndex;
}

/// whether a collision for which isAtLastHit() was listed before the last hit, so that the ray is done with it at this place. The backs come after
/// all fronts
ALPAKA_FN_ACC inline bool isTurnOver(const int lastElementIndex, const CollisionWithElement& __restrict col) {
    return !col.point.fromBehind && col.elementIndex < lastElementIndex;
}

/**
 *  Of the elements at the place of the last hit, the ray meets those that it goes through there. If the last element sent it off, it
 *  only touches one that it comes from and goes back to the same side of.
 *
 *  @param col       a collision for which isAtLastHit()
 *  @param transform of the element of `col`
 */
ALPAKA_FN_ACC inline bool isOnlyTouched(const LastHit& __restrict last, const CollisionWithElement& __restrict col,
                                        const model_core::Transform& __restrict transform) {
    // The normal goes to the global frame, not `arriving` to the element's: that would keep `transform.in` in registers for the whole search
    const auto globalNormal = glm::fmat3(transform.out) * glm::fvec3(col.point.normal);

    // the normal is on the side the ray comes from. It goes through if it also arrived from there
    if (!(glm::dot(last.arriving, globalNormal) < 0.0f)) return true;
    // sent off here, the ray is before every element that sent it: it does not come to their backs
    return last.elementDeflects && col.point.fromBehind;
}

/// findCollisionAhead() for an element of any curvature, without what the ray only touches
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
 *  - Which of three or more elements a ray hits first that are not all, but one after the other, within SAME_PLACE.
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

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

// One overload of getCollision per curvature: where a ray meets its surface, which reaches beyond the element's area. Only a quadric looks at
// the area itself, as it has to choose between two hits.

/**
 *  Where a ray passes the element's origin, to start searching for its hit there: a curved surface can be met several times,
 *  and the element is the part of it at the origin. It is a point in the plane y = 0, near which the surface lies, unless the
 *  ray is so flat that it crosses this plane far away; then it is one in the plane x = 0 or z = 0.
 */
ALPAKA_FN_ACC inline glm::dvec3 passingOrigin(const glm::dvec3& __restrict position, const glm::dvec3& __restrict direction) {
    const auto d         = glm::abs(direction);
    const int horizontal = d.z >= d.x ? 2 : 0;
    const int axis       = d.y > 0.3 * d[horizontal] ? 1 : horizontal;
    return position - direction * (position[axis] / direction[axis]);
}

/**************************************************************
 *                    Quadric collision
 **************************************************************/
/**
 *  The surface F = 0 with
 *      F = a11 x^2 + a22 y^2 + a33 z^2 + 2 (a12 x y + a13 x z + a23 y z + a14 x + a24 y + a34 z) + a44.
 *
 *  Its front is where F falls for `icurv` 1, and where it rises for -1. The normal returned points there.
 *
 *  A ray meets the surface up to twice. If the element is the whole shape, a ball for example, the first hit counts. Otherwise the
 *  element is only the half of the shape whose front faces +y, within its area, and again the first hit on it counts. Without an
 *  area, that half reaches so far that a flat ray to a concave mirror passes its rim first, from behind. There the hit nearer to
 *  the element's origin counts.
 */
ALPAKA_FN_ACC inline OptCollisionPoint getCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                    const model_core::QuadricCurvature& __restrict q, const model_core::Area& __restrict area) {
    const bool nearestToOrigin = !q.isWholeShape && std::holds_alternative<model_core::UnlimitedArea>(area);

    const auto linear   = glm::dvec3(q.a14, q.a24, q.a34);
    const auto multiply = [&](const glm::dvec3& v) {
        return glm::dvec3(q.a11 * v.x + q.a12 * v.y + q.a13 * v.z,  //
                          q.a12 * v.x + q.a22 * v.y + q.a23 * v.z,  //
                          q.a13 * v.x + q.a23 * v.y + q.a33 * v.z);
    };

    // along the ray, a distance t from `start`: F = a t^2 + 2 b t + c
    const auto start          = passingOrigin(rayPosition, rayDirection);
    const auto Qstart         = multiply(start);
    const auto Qdir           = multiply(rayDirection);
    const double a            = glm::dot(rayDirection, Qdir);
    const double b            = glm::dot(rayDirection, Qstart + linear);
    const double c            = glm::dot(start, Qstart + 2.0 * linear) + q.a44;
    const double discriminant = b * b - a * c;
    if (!(discriminant >= 0)) return std::nullopt;

    // the two roots without a difference of nearly equal numbers. If the ray meets the surface only once, the other is infinite
    const double sum      = -(b + (b < 0 ? -1.0 : 1.0) * glm::sqrt(discriminant));
    const double roots[2] = {c / sum, sum / a};

    OptCollisionPoint best = std::nullopt;
    double bestDistance    = std::numeric_limits<double>::max();
    for (int i = 0; i < 2; ++i) {
        if (!(glm::abs(roots[i]) < std::numeric_limits<double>::max())) continue;  // NaN and infinity

        const auto hitpoint = start + roots[i] * rayDirection;
        const auto front    = -static_cast<double>(q.icurv) * (multiply(hitpoint) + linear);
        const double path   = glm::dot(hitpoint - rayPosition, rayDirection);
        if (path < 0) continue;                           // behind the ray
        if (!q.isWholeShape && !(front.y > 0)) continue;  // the other half of the shape
        if (!inArea(area, hitpoint.x, hitpoint.z)) continue;

        const double distance = nearestToOrigin ? glm::abs(roots[i]) : path;
        if (!(distance < bestDistance)) continue;
        bestDistance = distance;
        best         = CollisionPoint{.hitpoint = hitpoint, .normal = glm::normalize(front)};
    }
    return best;
}

/**************************************************************
 *                    Cubic collision
 **************************************************************/
/**
 *  The surface F = 0 with
 *      F = a11 x^2 + a22 y^2 + a33 z^2 + 2 (a12 x y + a13 x z + a23 y z + a14 x + a24 y + a34 z) + a44
 *          + b12 x^2 y + b13 x^2 z + b21 x y^2 + b23 y^2 z + b31 x z^2 + b32 y z^2,
 *  in a frame turned about x by psi.
 *
 *  Of up to three intersections it finds the one near the element's origin, by Newton's method along the ray, from the point
 *  where the ray passes the origin.
 */
ALPAKA_FN_ACC inline OptCollisionPoint getCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                    const model_core::CubicCurvature& __restrict cu, const model_core::Area&) {
    const double TOLERANCE   = 1e-9;  // mm
    const int MAX_ITERATIONS = 50;

    const auto position  = rotateIntoCubic(rayPosition, cu.psi);
    const auto direction = rotateIntoCubic(rayDirection, cu.psi);

    // F and its gradient, which is the normal
    glm::dvec3 gradient;
    const auto evaluate = [&](const glm::dvec3& p) {
        // half the gradient of the quadric, without its constant part
        const double qx = cu.a11 * p.x + cu.a12 * p.y + cu.a13 * p.z;
        const double qy = cu.a12 * p.x + cu.a22 * p.y + cu.a23 * p.z;
        const double qz = cu.a13 * p.x + cu.a23 * p.y + cu.a33 * p.z;

        // the terms of third order are xx (b12 y + b13 z) + yy (b21 x + b23 z) + zz (b31 x + b32 y)
        const double sx = cu.b12 * p.y + cu.b13 * p.z;
        const double sy = cu.b21 * p.x + cu.b23 * p.z;
        const double sz = cu.b31 * p.x + cu.b32 * p.y;
        const auto pp   = p * p;

        gradient = glm::dvec3(2 * (qx + cu.a14 + p.x * sx) + cu.b21 * pp.y + cu.b31 * pp.z,  //
                              2 * (qy + cu.a24 + p.y * sy) + cu.b12 * pp.x + cu.b32 * pp.z,  //
                              2 * (qz + cu.a34 + p.z * sz) + cu.b13 * pp.x + cu.b23 * pp.y);
        return p.x * (qx + 2 * cu.a14 + p.x * sx) + p.y * (qy + 2 * cu.a24 + p.y * sy) + p.z * (qz + 2 * cu.a34 + p.z * sz) + cu.a44;
    };

    auto hitpoint = passingOrigin(position, direction);

    // it converges quadratically, so the last step taken leaves an error far below the tolerance
    double step = 0;
    int n       = 0;
    do {
        const double value = evaluate(hitpoint);  // sets the gradient, so it must come first
        step               = value / glm::dot(gradient, direction);
        hitpoint -= step * direction;
        ++n;
        // written so that NaN is a miss
        if (n >= MAX_ITERATIONS || !(glm::abs(step) < std::numeric_limits<double>::max())) return std::nullopt;
    } while (glm::abs(step) > TOLERANCE);
    evaluate(hitpoint);

    // behind the ray
    if (glm::dot(hitpoint - position, direction) < 0) return std::nullopt;

    return CollisionPoint{
        .hitpoint = rotateIntoCubic(hitpoint, -cu.psi),
        .normal   = rotateIntoCubic(glm::normalize(gradient), -cu.psi),
    };
}

/**************************************************************
 *                    Toroid Collision
 **************************************************************/
/**
 *  With h(y, z) the height above the circle of the long radius R about (y, z) = (R, 0), the toroid is the circle of the short
 *  radius rho through the origin of the (x, h) plane:
 *      F = x^2 + h^2 - 2 rho h = 0,   h = sign(R) (|R| - r),   r = sqrt((y - R)^2 + z^2).
 *  Both radii are positive for a surface bent towards +y, negative for one bent away. F is defined everywhere, so the search
 *  may leave the surface on its way, and is written without a difference of large numbers: their rounding would keep the steps
 *  above the tolerance on a large toroid.
 *
 *  Of up to four intersections it finds the one near the element's origin, by Newton's method along the ray.
 */
ALPAKA_FN_ACC inline OptCollisionPoint getCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                    const model_core::ToroidCurvature& __restrict toroid, const model_core::Area&) {
    const double TOLERANCE   = 1e-9;  // mm
    const int MAX_ITERATIONS = 50;

    const double bend     = toroid.toroidType == model_core::ToroidType::Convex ? -1.0 : 1.0;
    const double longRad  = bend * toroid.longRadius;
    const double shortRad = bend * toroid.shortRadius;
    const double signLong = longRad < 0 ? -1.0 : 1.0;

    glm::dvec3 gradient;
    double height       = 0;
    const auto evaluate = [&](const glm::dvec3& p) {
        const double y  = p.y - longRad;
        const double r  = glm::sqrt(y * y + p.z * p.z);
        height          = signLong * (2 * longRad * p.y - p.y * p.y - p.z * p.z) / (glm::abs(longRad) + r);
        const double dh = -2 * signLong * (height - shortRad) / r;

        gradient = glm::dvec3(2 * p.x, dh * y, dh * p.z);
        return p.x * p.x + height * (height - 2 * shortRad);
    };

    auto hitpoint = passingOrigin(rayPosition, rayDirection);

    // it converges quadratically, so the last step taken leaves an error far below the tolerance
    double step = 0;
    int n       = 0;
    do {
        const double value = evaluate(hitpoint);  // sets the gradient, so it must come first
        step               = value / glm::dot(gradient, rayDirection);
        hitpoint -= step * rayDirection;
        ++n;
        // written so that NaN is a miss
        if (n >= MAX_ITERATIONS || !(glm::abs(step) < std::numeric_limits<double>::max())) return std::nullopt;
    } while (glm::abs(step) > TOLERANCE);
    evaluate(hitpoint);

    // the element is the half of both circles that holds the origin, the other half faces away
    if (height / shortRad > 1 || hitpoint.y / longRad > 1) return std::nullopt;

    const auto col = CollisionPoint{.hitpoint = hitpoint, .normal = glm::normalize(gradient)};

    // behind the ray
    if (glm::dot(hitpoint - rayPosition, rayDirection) <= 0.0) return std::nullopt;

    return col;
}

ALPAKA_FN_ACC inline OptCollisionPoint getCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                    const model_core::FlatCurvature&, const model_core::Area&) {
    // A ray parallel to the plane never crosses it, and one that runs in it has no single hit point. Within round-off: below this slope, it
    // leaves the plane by less than SAME_PLACE over 1 km, and where it crosses is chance
    constexpr double PARALLEL = 1e-12;
    if (glm::abs(rayDirection.y) < PARALLEL) return std::nullopt;

    // the `time` that it takes for the ray to hit the plane (if we understand the rays direction as its velocity).
    // velocity = distance/time <-> time = distance/velocity from school physics.
    // (We need to negate the position, as with positive velocity, you need a negative position to eventually reach the zero point (aka the
    // plane). Having positive position & positive velocity means that we never hit the plane as we move away from it.)
    double time = -rayPosition.y / rayDirection.y;

    // the ray should not face away from the plane (or equivalently, the ray should not come *from* the plane)
    if (time < 0) return std::nullopt;

    CollisionPoint col;
    col.normal     = glm::dvec3(0, -glm::sign(rayDirection.y), 0);
    col.hitpoint.x = rayPosition.x + rayDirection.x * time;
    col.hitpoint.z = rayPosition.z + rayDirection.z * time;
    col.hitpoint.y = 0;
    return col;
}

/**************************************************************
 *                    Collision Finder
 **************************************************************/

template <typename CurvatureT>
ALPAKA_FN_ACC inline OptCollisionPoint findCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                     const CurvatureT& __restrict curvature, const model_core::Area& __restrict area) {
    // most elements of a scene are not in the way of a ray, and searching a curved surface for a hit that is not there is expensive
    if constexpr (!std::is_same_v<CurvatureT, model_core::FlatCurvature>)
        if (!passesArea(area, rayPosition, rayDirection)) return std::nullopt;

    auto col = getCollision(rayPosition, rayDirection, curvature, area);
    if (!col) return std::nullopt;

    // Turn the normal to the element's front, to see which face the ray hits, and then against the ray. A quadric gives it there
    // already, as its front may face any way. The front of the others is their +y side, and their normal points to either side.
    if constexpr (!std::is_same_v<CurvatureT, model_core::QuadricCurvature>) {
        // the area is applied in the XZ plane.
        if (!inArea(area, col->hitpoint.x, col->hitpoint.z)) return std::nullopt;
        if (col->normal.y < 0.0) col->normal *= -1.0;
    }
    col->fromBehind = glm::dot(rayDirection, col->normal) > 0.0;
    if (col->fromBehind) col->normal *= -1.0;
    return col;
}

template <>
ALPAKA_FN_ACC inline OptCollisionPoint findCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                     const model_core::Curvature& __restrict curvature, const model_core::Area& __restrict area) {
    // without std::visit there is no exhaustiveness check, so this stands in for one
    static_assert(std::variant_size_v<model_core::Curvature> == 4, "an alternative was added to Curvature -- extend the dispatch below");

    if (const auto* flat = std::get_if<model_core::FlatCurvature>(&curvature)) return findCollision(rayPosition, rayDirection, *flat, area);
    if (const auto* quadric = std::get_if<model_core::QuadricCurvature>(&curvature)) return findCollision(rayPosition, rayDirection, *quadric, area);
    if (const auto* cubic = std::get_if<model_core::CubicCurvature>(&curvature)) return findCollision(rayPosition, rayDirection, *cubic, area);
    if (const auto* toroid = std::get_if<model_core::ToroidCurvature>(&curvature)) return findCollision(rayPosition, rayDirection, *toroid, area);
    RAYX_DETAIL_KERNEL_THROW("invalid curvature type!");
    return std::nullopt;
}

template <typename CurvatureT>
ALPAKA_FN_ACC inline OptCollisionWithElement findCollisionAhead(const bool isLeaving, const glm::dvec3& __restrict rayPosition,
                                                                const glm::dvec3& __restrict rayDirection, const CurvatureT& __restrict curvature,
                                                                const model_core::Area& __restrict area, const int elementIndex) {
    const double ahead = isLeaving ? SAME_PLACE : -SAME_PLACE;
    const auto start   = rayPosition + ahead * rayDirection;

    const auto col = findCollision(start, rayDirection, curvature, area);
    if (!col) return std::nullopt;

    // only ahead of the start: a quadric's or toroid's intersection may lie on the line behind it
    const double fromStart = glm::dot(col->hitpoint - start, rayDirection);
    if (!(fromStart >= 0.0)) return std::nullopt;
    return CollisionWithElement{.point = *col, .distance = fromStart + ahead, .elementIndex = elementIndex};
}

ALPAKA_FN_ACC inline OptCollisionWithElement findCollisionAhead(const LastHit& __restrict last, const glm::dvec3& __restrict rayPosition,
                                                                const glm::dvec3& __restrict rayDirection,
                                                                const model_core::Curvature& __restrict curvature,
                                                                const model_core::Area& __restrict area,
                                                                const model_core::Transform& __restrict transform, const int elementIndex) {
    const auto col = findCollisionAhead(elementIndex == last.elementIndex, rayPosition, rayDirection, curvature, area, elementIndex);
    if (col && isAtLastHit(last.elementIndex, *col) && isOnlyTouched(last, *col, transform)) return std::nullopt;
    return col;
}

ALPAKA_FN_ACC inline OptCollisionWithElement findNearestCollision(const LastHit& __restrict last, const glm::dvec3& __restrict rayPosition,
                                                                  const glm::dvec3& __restrict rayDirection,
                                                                  const model_core::SurfaceElementGeometry* __restrict geometries,
                                                                  const model_core::Transform* __restrict objectTransforms,
                                                                  const int* __restrict objectIds, const int numSurfaceElements) {
    OptCollisionWithElement best = std::nullopt;

    for (int elementIndex = 0; elementIndex < numSurfaceElements; ++elementIndex) {
        const auto& geometry  = geometries[elementIndex];
        const auto& transform = objectTransforms[objectIds[elementIndex]];

        auto position  = rayPosition;
        auto direction = rayDirection;
        rayMatrixMult(transform.in, position, direction);

        const auto col = findCollisionAhead(last, position, direction, geometry.curvature, geometry.area, transform, elementIndex);
        if (!col) continue;

        if (isAtLastHit(last.elementIndex, *col) && isTurnOver(last.elementIndex, *col)) continue;
        if (!best || isHitBefore(*col, *best)) best = col;
    }
    return best;
}

}  // namespace rayx::detail::kernel
