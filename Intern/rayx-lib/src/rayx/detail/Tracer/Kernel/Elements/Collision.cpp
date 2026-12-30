#include "rayx/detail/Tracer/Kernel/Elements/Collision.h"

#include <cmath>
#include <limits>
#include <variant>

#include "rayx/detail/Tracer/Kernel/Elements/ApplySlopeError.h"
#include "rayx/detail/Tracer/Kernel/Elements/AreaFns.h"
#include "rayx/detail/Tracer/Kernel/Elements/Cubic.h"
#include "rayx/detail/Tracer/Kernel/Throw.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"

namespace {
constexpr double COLLISION_EPSILON = 1e-6;
}  // unnamed namespace

namespace rayx::detail::kernel {

/**************************************************************
 *                    Quadric collision
 **************************************************************/
ALPAKA_FN_ACC
OptCollisionPoint getQuadricCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                      const model_core::QuadricCurvature& __restrict q) {
    CollisionPoint col;
    col.hitpoint = glm::dvec3(0, 0, 0);
    col.normal   = glm::dvec3(0, 0, 0);

    int cs     = 1;
    int d_sign = q.icurv;
    if (glm::abs(rayDirection[1]) >= glm::abs(rayDirection[0]) && glm::abs(rayDirection[1]) >= glm::abs(rayDirection[2])) {
        cs = 2;
    } else if (glm::abs(rayDirection[2]) >= glm::abs(rayDirection[0]) && glm::abs(rayDirection[2]) >= glm::abs(rayDirection[1])) {
        cs = 3;
    }

    double x = 0;
    double y = 0;
    double z = 0;
    double a = 0;
    double b = 0;
    double c = 0;

    if (cs == 1) {
        double aml = rayDirection[1] / rayDirection[0];
        double anl = rayDirection[2] / rayDirection[0];
        y          = rayPosition[1] - aml * rayPosition[0];
        z          = rayPosition[2] - anl * rayPosition[0];
        d_sign     = int(glm::sign(rayDirection[0]) * q.icurv);

        a = q.a11 + 2 * q.a12 * aml + q.a22 * aml * aml + 2 * q.a13 * anl + 2 * q.a23 * aml * anl + q.a33 * anl * anl;
        b = q.a14 + q.a24 * aml + q.a34 * anl + (q.a12 + q.a22 * aml + q.a23 * anl) * y + (q.a13 + q.a23 * aml + q.a33 * anl) * z;
        c = q.a44 + q.a22 * y * y + 2 * q.a34 * z + q.a33 * z * z + 2 * y * (q.a24 + q.a23 * z);

        double bbac = b * b - a * c;
        if (bbac < 0) {
            return std::nullopt;
        } else {
            if (glm::abs(a) > glm::abs(c) * 1e-10) {
                x = (-b + d_sign * sqrt(bbac)) / a;
            } else {
                x = (-c / 2) / b;
            }
        }
        y = y + aml * x;
        z = z + anl * x;
    } else if (cs == 2) {
        double alm = rayDirection[0] / rayDirection[1];
        double anm = rayDirection[2] / rayDirection[1];
        x          = rayPosition[0] - alm * rayPosition[1];
        z          = rayPosition[2] - anm * rayPosition[1];
        d_sign     = int(glm::sign(rayDirection[1]) * q.icurv);

        a = q.a22 + 2 * q.a12 * alm + q.a11 * alm * alm + 2 * q.a23 * anm + 2 * q.a13 * alm * anm + q.a33 * anm * anm;
        b = q.a24 + q.a14 * alm + q.a34 * anm + (q.a12 + q.a11 * alm + q.a13 * anm) * x + (q.a23 + q.a13 * alm + q.a33 * anm) * z;
        c = q.a44 + q.a11 * x * x + 2 * q.a34 * z + q.a33 * z * z + 2 * x * (q.a14 + q.a13 * z);

        double bbac = b * b - a * c;
        if (bbac < 0) {
            return std::nullopt;
        } else {
            if (glm::abs(a) > glm::abs(c) * 1e-10) {
                y = (-b + d_sign * sqrt(bbac)) / a;
            } else {
                y = (-c / 2) / b;
            }
        }
        x = x + alm * y;
        z = z + anm * y;
    } else {
        double aln = rayDirection[0] / rayDirection[2];
        double amn = rayDirection[1] / rayDirection[2];
        // firstParam = aln;
        // secondParam = amn;
        x      = rayPosition[0] - aln * rayPosition[2];
        y      = rayPosition[1] - amn * rayPosition[2];
        d_sign = int(glm::sign(rayDirection[2]) * q.icurv);

        a = q.a33 + 2 * q.a13 * aln + q.a11 * aln * aln + 2 * q.a23 * amn + 2 * q.a12 * aln * amn + q.a22 * amn * amn;
        b = q.a34 + q.a14 * aln + q.a24 * amn + (q.a13 + q.a11 * aln + q.a12 * amn) * x + (q.a23 + q.a12 * aln + q.a22 * amn) * y;
        c = q.a44 + q.a11 * x * x + 2 * q.a24 * y + q.a22 * y * y + 2 * x * (q.a14 + q.a12 * y);

        double bbac = b * b - a * c;
        if (bbac < 0) {
            return std::nullopt;
        } else {
            if (glm::abs(a) > glm::abs(c) * 1e-10) {  // pow(10, double(-10))) {
                z = (-b + d_sign * sqrt(bbac)) / a;
            } else {
                z = (-c / 2) / b;
            }
        }
        x = x + aln * z;
        y = y + amn * z;
        // rayPosition = glm::dvec3(a, b, c);
    }

    // intersection point is in the negative direction (behind the position when the direction is followed forwards), set weight to 0
    if ((x - rayPosition.x) / rayDirection.x < 0 || (y - rayPosition.y) / rayDirection.y < 0 || (z - rayPosition.z) / rayDirection.z < 0) {
        return std::nullopt;
    }

    col.hitpoint = glm::dvec3(x, y, z);

    double fx  = 2 * q.a14 + 2 * q.a11 * x + 2 * q.a12 * y + 2 * q.a13 * z;
    double fy  = 2 * q.a24 + 2 * q.a12 * x + 2 * q.a22 * y + 2 * q.a23 * z;
    double fz  = 2 * q.a34 + 2 * q.a13 * x + 2 * q.a23 * y + 2 * q.a33 * z;
    col.normal = normalize(glm::dvec3(fx, fy, fz));
    return col;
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

    // where the ray crosses the plane through the origin that it is steepest to
    const auto steepness = glm::abs(direction);
    const int axis       = steepness.y >= steepness.x && steepness.y >= steepness.z ? 1 : steepness.z >= steepness.x ? 2 : 0;
    auto hitpoint        = position - direction * (position[axis] / direction[axis]);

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
// this uses newton to approximate a solution.
ALPAKA_FN_ACC
OptCollisionPoint getToroidCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                     const model_core::ToroidCurvature& __restrict toroid, bool isTriangul) {
    // Constants
    const double NEW_TOLERANCE   = 1e-9;  // mm
    const int NEW_MAX_ITERATIONS = 50;

    double longRad  = toroid.longRadius;
    double shortRad = (toroid.toroidType == model_core::ToroidType::Convex) ? -toroid.shortRadius : toroid.shortRadius;

    // sign radius: +1 = concave, -1 = convex
    double isigro = glm::sign(shortRad);

    // double aln = rayDirection.x / rayDirection.z;
    // double amn = rayDirection.y / rayDirection.z;

    glm::dvec4 normal         = glm::dvec4(0, 0, 0, 0);
    double xx                 = 0.0;
    double zz                 = 0.0;
    double yy                 = 0.0;
    double dz                 = 0.0;
    glm::dvec3 normalized_dir = glm::dvec3(rayDirection) / rayDirection.z;

    // the point on the ray at depth z, the toroid's (unnormalized) normal there, and the toroid's equation, which is
    // zero on the surface
    const auto evaluate = [&](const double z) {
        zz = z;
        xx = rayPosition.x + normalized_dir.x * (zz - rayPosition.z);
        if (xx * xx > shortRad * shortRad) { xx = xx / glm::abs(xx) * 0.95 * shortRad; }
        yy        = rayPosition.y + normalized_dir.y * (zz - rayPosition.z);
        double sq = sqrt(shortRad * shortRad - xx * xx);
        double rx = (longRad - shortRad + isigro * sq);

        normal.x = (-2 * xx * isigro / sq) * rx;
        normal.y = -2 * (yy - longRad);
        normal.z = -2 * zz;

        // zz^2 + (yy - longRad)^2 - rx^2, with the difference of squares factored. Both squares are about longRad^2, and
        // for a large toroid the rounding of their difference alone would keep the steps above the tolerance.
        // `sag` is longRad - rx, the depth of the short arc at xx, written without a difference of large numbers, too
        const double sag = isigro * xx * xx / (glm::abs(shortRad) + sq);
        return (sag - yy) * (2 * longRad - sag - yy) + zz * zz;
    };

    // Newton's method along the ray. It converges quadratically, so the point after the last step is far closer to the
    // surface than the one before it: take that step too
    int n = 0;
    do {
        const double func = evaluate(zz + dz);
        const double df   = normalized_dir.x * normal.x + normalized_dir.y * normal.y + normal.z;  // dot(normalized_dir, glm::dvec3(normal));
        dz                = func / df;
        n += 1;
        if (n >= NEW_MAX_ITERATIONS) { return std::nullopt; }
    } while (glm::abs(dz) > NEW_TOLERANCE);
    evaluate(zz + dz);

    CollisionPoint col;
    col.normal   = normalize(glm::dvec3(normal));
    col.hitpoint = glm::dvec3(xx, yy, zz);

    if (isTriangul)  // TODO: Hack, Triangulation sensetive to direction apparently. Actual fix or func rework is needed!
        return col;

    glm::dvec3 rayToHitpoint = col.hitpoint - rayPosition;
    // edit: if ray points away from the hitpoint, no collision can be found.
    // Note that multiplying the rays direction with -1 SHOULD totally have an effect on the collision detection - in most cases this 180° rotation
    // will make the ray point away from the toroid, and hence preventing a Collision completely. The above code however, is unaffected when
    // multiplying the ray direction with -1. Due to it having no effect on `glm::dvec3 normalized_dir = glm::dvec3(rayDirection) / rayDirection.z;`
    if (dot(rayToHitpoint, rayDirection) <= 0.0) return std::nullopt;

    return col;
}

ALPAKA_FN_ACC
OptCollisionPoint getPlaneCollision(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection) {
    // a ray parallel to the plane never crosses it, and one that runs in it has no single hit point
    if (rayDirection.y == 0) return std::nullopt;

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
        col = getQuadricCollision(rayPosition, rayDirection, *quadric);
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

    // Both rayDirection and col.normal are in element coordinates.
    // The collision normal should point 'outward from the surface', meaning it should oppose the ray's direction.
    // In other words, we want `dot(rayDirection, col.normal) <= 0`.
    // The default normal may oppose the concave part of the overall shape
    // Depending on whether the element is hit on a concave or convex surface,
    // we flip the normal to ensure it points against the ray's direction.
    if (dot(rayDirection, col->normal) > 0.0) { col->normal *= -1.0; }
    return col;
}

// checks whether the ray collides with the given element, and returns a Collision accordingly.
ALPAKA_FN_ACC
OptCollisionPoint findCollisionInElementCoords(const glm::dvec3& __restrict rayPosition, const glm::dvec3& __restrict rayDirection,
                                               const model_core::SurfaceElementGeometry& __restrict geometry, Rng& __restrict rng) {
    auto col = findCollisionInElementCoordsWithoutSlopeError(rayPosition, rayDirection, geometry.curvature, geometry.area, false);

    if (!col) return std::nullopt;

    col->normal = applySlopeError(col->normal, geometry.slopeError, SlopeErrorOrientation::Cartesian, rng);

    return col;
}

namespace {

/// the nearest collision ahead of the ray among all elements, in its element's coordinates, without slope error
ALPAKA_FN_ACC OptCollisionWithElement nearestCollision(glm::dvec3 rayPosition, glm::dvec3 rayDirection,
                                                       const model_core::SurfaceElementGeometry* __restrict geometries,
                                                       const model_core::Transform* __restrict objectTransforms, const int* __restrict objectIds,
                                                       const int numSurfaceElements) {
    // global coordinates of first intersection point of ray among all elements in beamline
    OptCollisionPoint best_col = std::nullopt;

    // the distance the ray has to travel to reach `best_col`.
    auto best_dist = std::numeric_limits<double>::max();

    // best element so far
    auto best_element = 0;

    // move ray slightly forward.
    // -> prevents hitting an element very close to the previous collision.
    // -> prevents self-intersection.
    rayPosition += rayDirection * COLLISION_EPSILON;

    // Find intersection point through all elements
    for (int elementIndex = 0; elementIndex < numSurfaceElements; ++elementIndex) {
        const auto& transform = objectTransforms[objectIds[elementIndex]];
        const auto& geometry  = geometries[elementIndex];

        rayMatrixMult(transform.in, rayPosition, rayDirection);

        const auto current_col = findCollisionInElementCoordsWithoutSlopeError(rayPosition, rayDirection, geometry.curvature, geometry.area, false);
        if (current_col) {
            // calculate distance from ray start to intersection point. doing this in element coordinates is totally fine.
            const auto offset       = current_col->hitpoint - rayPosition;
            const auto current_dist = glm::length(offset);

            // only ahead of the ray: a quadric's or toroid's intersection may lie on the line behind it
            if (glm::dot(offset, rayDirection) > 0.0 && current_dist < best_dist) {
                best_col     = current_col;
                best_dist    = current_dist;
                best_element = elementIndex;
            }
        }

        rayMatrixMult(transform.out, rayPosition, rayDirection);
    }

    if (!best_col) return std::nullopt;
    return CollisionWithElement{.point = *best_col, .elementIndex = best_element};
}

}  // namespace

ALPAKA_FN_ACC
OptCollisionWithElement findCollisionWithElements(const glm::dvec3 rayPosition, const glm::dvec3 rayDirection,
                                                  const model_core::SurfaceElementGeometry* __restrict geometries,
                                                  const model_core::Transform* __restrict objectTransforms, const int* __restrict objectIds,
                                                  const int numSurfaceElements, Rng& __restrict rng) {
    auto col = nearestCollision(rayPosition, rayDirection, geometries, objectTransforms, objectIds, numSurfaceElements);
    if (!col) return std::nullopt;

    // the slope error is drawn only for the element hit, so that a ray draws the same random numbers as in sequential
    // tracing, and no other element's normal is tilted
    col->point.normal = applySlopeError(col->point.normal, geometries[col->elementIndex].slopeError, SlopeErrorOrientation::Cartesian, rng);
    return col;
}

ALPAKA_FN_ACC
bool hitsAnyElement(const glm::dvec3 rayPosition, const glm::dvec3 rayDirection, const model_core::SurfaceElementGeometry* __restrict geometries,
                    const model_core::Transform* __restrict objectTransforms, const int* __restrict objectIds, const int numSurfaceElements) {
    return nearestCollision(rayPosition, rayDirection, geometries, objectTransforms, objectIds, numSurfaceElements).has_value();
}

}  // namespace rayx::detail::kernel
