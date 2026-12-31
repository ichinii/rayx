#include "rayx/detail/Tracer/Kernel/Elements/Collision.h"

#include <cmath>
#include <limits>
#include <variant>

#include "rayx/detail/Tracer/Kernel/Elements/AreaFns.h"
#include "rayx/detail/Tracer/Kernel/Elements/Cubic.h"
#include "rayx/detail/Tracer/Kernel/Throw.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"

namespace rayx::detail::kernel {

namespace {

/**
 *  Where a ray passes the element's origin, to start searching for its hit there: a curved surface can be met several times,
 *  and the element is the part of it at the origin. It is a point in the plane y = 0, near which the surface lies, unless the
 *  ray is so flat that it crosses this plane far away; then it is one in the plane x = 0 or z = 0.
 */
ALPAKA_FN_ACC glm::dvec3 passingOrigin(const glm::dvec3& __restrict position, const glm::dvec3& __restrict direction) {
    const auto d         = glm::abs(direction);
    const int horizontal = d.z >= d.x ? 2 : 0;
    const int axis       = d.y > 0.3 * d[horizontal] ? 1 : horizontal;
    return position - direction * (position[axis] / direction[axis]);
}

}  // namespace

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
ALPAKA_FN_ACC
OptCollisionPoint getQuadricCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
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
ALPAKA_FN_ACC
OptCollisionPoint getCubicCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                    const model_core::CubicCurvature& __restrict cu) {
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
ALPAKA_FN_ACC
OptCollisionPoint getToroidCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                     const model_core::ToroidCurvature& __restrict toroid, bool isTriangul) {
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

    if (isTriangul)  // TODO: Hack, Triangulation sensetive to direction apparently. Actual fix or func rework is needed!
        return col;

    // behind the ray
    if (glm::dot(hitpoint - rayPosition, rayDirection) <= 0.0) return std::nullopt;

    return col;
}

ALPAKA_FN_ACC
OptCollisionPoint getPlaneCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection) {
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

// TODO: remove parameter isTriangul, which is required by RAY-UI
ALPAKA_FN_ACC
OptCollisionPoint findCollisionInElementCoordsWithoutSlopeError(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                                                const model_core::Curvature& __restrict curvature,
                                                                const model_core::Area& __restrict area, const bool isTriangul) {
    // without std::visit there is no exhaustiveness check, so this stands in for one
    static_assert(std::variant_size_v<model_core::Curvature> == 4, "an alternative was added to Curvature -- extend the dispatch below");

    OptCollisionPoint col = std::nullopt;

    if (std::holds_alternative<model_core::FlatCurvature>(curvature)) {
        col = getPlaneCollision(rayPosition, rayDirection);
    } else if (const auto* quadric = std::get_if<model_core::QuadricCurvature>(&curvature)) {
        col = getQuadricCollision(rayPosition, rayDirection, *quadric, area);
    } else if (const auto* cubic = std::get_if<model_core::CubicCurvature>(&curvature)) {
        col = getCubicCollision(rayPosition, rayDirection, *cubic);
    } else if (const auto* toroid = std::get_if<model_core::ToroidCurvature>(&curvature)) {
        col = getToroidCollision(rayPosition, rayDirection, *toroid, isTriangul);
    } else {
        RAYX_DETAIL_KERNEL_THROW("invalid curvature type!");
        return std::nullopt;
    }

    if (!col) return std::nullopt;

    // the area is applied in the XZ plane.
    if (!inArea(area, col->hitpoint.x, col->hitpoint.z)) { return std::nullopt; }

    // Turn the normal to the element's front, to see which face the ray hits, and then against the ray. A quadric gives it there
    // already, as its front may face any way. The front of the others is their +y side, and their normal points to either side.
    if (!std::holds_alternative<model_core::QuadricCurvature>(curvature) && col->normal.y < 0.0) col->normal *= -1.0;
    col->fromBehind = glm::dot(rayDirection, col->normal) > 0.0;
    if (col->fromBehind) col->normal *= -1.0;
    return col;
}

ALPAKA_FN_ACC
OptCollisionWithElement findCollisionAhead(const LastHit& __restrict last, const glm::dvec3& __restrict rayPosition,
                                           const glm::dvec3& __restrict rayDirection, const model_core::Curvature& __restrict curvature,
                                           const model_core::Area& __restrict area, const model_core::Transform& __restrict transform,
                                           const int elementIndex) {
    const bool isLeaving = elementIndex == last.elementIndex;
    const double ahead   = isLeaving ? SAME_PLACE : -SAME_PLACE;
    const auto start     = rayPosition + ahead * rayDirection;

    const auto col = findCollisionInElementCoordsWithoutSlopeError(start, rayDirection, curvature, area, false);
    if (!col) return std::nullopt;

    // only ahead of the start: a quadric's or toroid's intersection may lie on the line behind it
    const double fromStart = glm::dot(col->hitpoint - start, rayDirection);
    if (!(fromStart >= 0.0)) return std::nullopt;
    const double distance = fromStart + ahead;

    if (distance <= SAME_PLACE && !isLeaving && last.elementIndex >= 0) {
        // Rare. The normal goes to the global frame, not `arriving` to the element's: that would keep `transform.in` in registers for the
        // whole search.
        const auto globalNormal = glm::fmat3(transform.out) * glm::fvec3(col->normal);

        // the normal is on the side the ray comes from. It goes through if it also arrived from there
        if (!(glm::dot(last.arriving, globalNormal) < 0.0f)) return std::nullopt;
        // sent off here, the ray is before every element that sent it: it does not come to their backs
        if (last.elementDeflects && col->fromBehind) return std::nullopt;
    }
    return CollisionWithElement{.point = *col, .distance = distance, .elementIndex = elementIndex};
}

ALPAKA_FN_ACC
OptCollisionWithElement findNearestCollision(const LastHit& __restrict last, const glm::dvec3& __restrict rayPosition,
                                             const glm::dvec3& __restrict rayDirection,
                                             const model_core::SurfaceElementGeometry* __restrict geometries,
                                             const model_core::Transform* __restrict objectTransforms, const int* __restrict objectIds,
                                             const int numSurfaceElements) {
    OptCollisionWithElement best = std::nullopt;

    for (int elementIndex = 0; elementIndex < numSurfaceElements; ++elementIndex) {
        const auto& geometry  = geometries[elementIndex];
        const auto& transform = objectTransforms[objectIds[elementIndex]];

        auto position  = rayPosition;
        auto direction = rayDirection;
        rayMatrixMult(transform.in, position, direction);

        const auto col = findCollisionAhead(last, position, direction, geometry.curvature, geometry.area, transform, elementIndex);
        if (!col) continue;

        const bool isFront = !col->point.fromBehind;
        if (isFront && elementIndex < last.elementIndex && col->distance <= SAME_PLACE) continue;  // its turn at this place is over

        if (best) {
            const bool isSamePlace = glm::abs(col->distance - best->distance) <= SAME_PLACE;
            const bool isBetter    = isSamePlace ? isFront && best->point.fromBehind : col->distance < best->distance;
            if (!isBetter) continue;
        }
        best = col;
    }
    return best;
}

}  // namespace rayx::detail::kernel
