/**
 *  @file
 *  @brief Predicates and key points of an element's area.
 *
 *  An area lives in the element's (x, z) plane, so
 *  "height" is the extent along z.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <glm/glm.hpp>
#include <limits>
#include <variant>

#include "rayx/detail/Tracer/Kernel/Throw.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

/// whether the point (x, z) lies within the area
ALPAKA_FN_ACC bool inArea(const model_core::Area& __restrict area, double x, double z);

/// whether a ray passes above or below the bounding box of the area, somewhere ahead of `position`: only then can it hit an element within it
ALPAKA_FN_ACC bool passesArea(const model_core::Area& __restrict area, const glm::dvec3& __restrict position, const glm::dvec3& __restrict direction);

/**
 *  A matrix M where (M[i].x, M[i].z) are the key points of the area, typically points on its
 *  boundary. Column order is top-right, bottom-left, top-left, bottom-right -- except for an
 *  ellipse, where it is right, top, left, bottom.
 */
ALPAKA_FN_ACC glm::dmat4 keyAreaPoints(const model_core::Area& __restrict area);

/// width and height of the area's bounding box
ALPAKA_FN_ACC glm::dvec2 areaBoundingBox(const model_core::Area& __restrict area);

/**
 *  Checks that a1 is a subset of a2 and reports otherwise.
 *
 *  Might not find every violation -- it only tests a1's key points -- but should find most.
 *  Ellipse versus trapezoid is the weak case.
 */
ALPAKA_FN_ACC void assertAreaSubset(const model_core::Area& __restrict a1, const model_core::Area& __restrict a2);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

// Adding an alternative to Area must break the chains below rather than fall through them. Without
// std::visit there is no exhaustiveness check, so this stands in for one.
static_assert(std::variant_size_v<model_core::Area> == 4, "an alternative was added to Area -- extend the dispatch below");

ALPAKA_FN_ACC inline bool inArea(const model_core::Area& __restrict area, const double x, const double z) {
    if (std::holds_alternative<model_core::UnlimitedArea>(area)) return true;

    if (const auto* rect = std::get_if<model_core::RectArea>(&area)) {
        const double x_min = -rect->width / 2.0;
        const double x_max = rect->width / 2.0;
        const double z_min = -rect->height / 2.0;
        const double z_max = rect->height / 2.0;

        // false for NaN, as for the other areas
        return x > x_min && x < x_max && z > z_min && z < z_max;
    }

    if (const auto* trapezoid = std::get_if<model_core::TrapezoidArea>(&area)) {
        // Check point is within the trapezoid
        const auto P = glm::dvec2(x, z);

        // A, B, C, D are the four points on the trapezoid.
        //
        //    A--B    //
        //   /    \   //
        //  C------D  //
        const auto A = glm::dvec2(-trapezoid->topWidth / 2.0, -trapezoid->height / 2.0);
        const auto B = glm::dvec2(trapezoid->topWidth / 2.0, -trapezoid->height / 2.0);
        const auto C = glm::dvec2(trapezoid->bottomWidth / 2.0, trapezoid->height / 2.0);
        const auto D = glm::dvec2(-trapezoid->bottomWidth / 2.0, trapezoid->height / 2.0);

        const glm::dvec2 PmA = P - A;
        const glm::dvec2 BmA = B - A;
        const glm::dvec2 PmD = P - D;
        const glm::dvec2 CmD = C - D;
        const glm::dvec2 DmA = D - A;
        const glm::dvec2 PmB = P - B;
        const glm::dvec2 CmB = C - B;

        const double l1 = (PmA.x * BmA.y - PmA.y * BmA.x) * (PmD.x * CmD.y - PmD.y * CmD.x);
        const double l2 = (PmA.x * DmA.y - PmA.y * DmA.x) * (PmB.x * CmB.y - PmB.y * CmB.x);
        return l1 < 0 && l2 < 0;
    }

    if (const auto* ellipse = std::get_if<model_core::EllipseArea>(&area)) {
        const double radius_x = ellipse->horizontalDiameter / 2.0;
        const double radius_z = ellipse->verticalDiameter / 2.0;
        const double val1     = x / radius_x;
        const double val2     = z / radius_z;
        const double rd2      = val1 * val1 + val2 * val2;
        return rd2 <= 1.0;
    }

    RAYX_DETAIL_KERNEL_THROW("invalid area type in inArea!");
    return false;
}

ALPAKA_FN_ACC inline glm::dmat4 keyAreaPoints(const model_core::Area& __restrict area) {
    if (std::holds_alternative<model_core::UnlimitedArea>(area)) {
        const double inf = 1e100;
        return glm::dmat4(glm::dvec4(inf, 0.0, inf, 0.0),    // Top-right
                          glm::dvec4(-inf, 0.0, -inf, 0.0),  // Bottom-left
                          glm::dvec4(-inf, 0.0, inf, 0.0),   // Top-left
                          glm::dvec4(inf, 0.0, -inf, 0.0)    // Bottom-right
        );
    }

    if (const auto* rect = std::get_if<model_core::RectArea>(&area)) {
        const double w = rect->width / 2.0;
        const double l = rect->height / 2.0;
        return glm::dmat4(glm::dvec4(w, 0.0, l, 0.0),    // Top-right
                          glm::dvec4(-w, 0.0, -l, 0.0),  // Bottom-left
                          glm::dvec4(-w, 0.0, l, 0.0),   // Top-left
                          glm::dvec4(w, 0.0, -l, 0.0)    // Bottom-right
        );
    }

    if (const auto* trapezoid = std::get_if<model_core::TrapezoidArea>(&area)) {
        const auto A = glm::dvec2(-trapezoid->topWidth / 2.0, -trapezoid->height / 2.0);
        const auto B = glm::dvec2(trapezoid->topWidth / 2.0, -trapezoid->height / 2.0);
        const auto C = glm::dvec2(trapezoid->bottomWidth / 2.0, trapezoid->height / 2.0);
        const auto D = glm::dvec2(-trapezoid->bottomWidth / 2.0, trapezoid->height / 2.0);

        return glm::dmat4(glm::dvec4(B[0], 0.0, B[1], 0.0),  // Top-right
                          glm::dvec4(A[0], 0.0, A[1], 0.0),  // Bottom-left
                          glm::dvec4(D[0], 0.0, D[1], 0.0),  // Top-left
                          glm::dvec4(C[0], 0.0, C[1], 0.0)   // Bottom-right
        );
    }

    if (const auto* ellipse = std::get_if<model_core::EllipseArea>(&area)) {
        const double rx = ellipse->horizontalDiameter / 2.0;
        const double rz = ellipse->verticalDiameter / 2.0;
        return glm::dmat4(glm::dvec4(rx, 0.0, 0.0, 0.0),   // Right
                          glm::dvec4(0.0, 0.0, rz, 0.0),   // Top
                          glm::dvec4(-rx, 0.0, 0.0, 0.0),  // Left
                          glm::dvec4(0.0, 0.0, -rz, 0.0)   // Bottom
        );
    }

    RAYX_DETAIL_KERNEL_THROW("invalid area type in keyAreaPoints!");
    return glm::dmat4(0.0);
}

ALPAKA_FN_ACC inline glm::dvec2 areaBoundingBox(const model_core::Area& __restrict area) {
    if (const auto* rect = std::get_if<model_core::RectArea>(&area)) return {rect->width, rect->height};
    if (const auto* ellipse = std::get_if<model_core::EllipseArea>(&area)) return {ellipse->horizontalDiameter, ellipse->verticalDiameter};
    if (const auto* trapezoid = std::get_if<model_core::TrapezoidArea>(&area))
        return {glm::max(trapezoid->topWidth, trapezoid->bottomWidth), trapezoid->height};
    constexpr double infinity = std::numeric_limits<double>::infinity();
    return {infinity, infinity};
}

ALPAKA_FN_ACC inline bool passesArea(const model_core::Area& __restrict area, const glm::dvec3& __restrict position,
                                     const glm::dvec3& __restrict direction) {
    if (std::holds_alternative<model_core::UnlimitedArea>(area)) return true;

    // how far along the ray it comes into the box and leaves it, along x and along z. If it does not move along one of them, these are infinite or
    // NaN, and every comparison with NaN is false
    const auto half    = 0.5 * areaBoundingBox(area);
    const auto inverse = 1.0 / glm::dvec2(direction.x, direction.z);
    const auto middle  = -glm::dvec2(position.x, position.z) * inverse;
    const auto extent  = half * glm::abs(inverse);
    const auto enters  = middle - extent;
    const auto leaves  = middle + extent;
    return !(leaves.x < 0.0 || leaves.y < 0.0 || enters.x > leaves.y || enters.y > leaves.x);
}

ALPAKA_FN_ACC inline void assertAreaSubset(const model_core::Area& __restrict a1, const model_core::Area& __restrict a2) {
    const auto keypoints = keyAreaPoints(a1);
    for (int i = 0; i < 4; i++) {
        const double x = keypoints[i][0];
        const double z = keypoints[i][2];
        RAYX_DETAIL_KERNEL_ASSERT(inArea(a2, x, z), "assertAreaSubset failed!");
    }
}

}  // namespace rayx::detail::kernel
