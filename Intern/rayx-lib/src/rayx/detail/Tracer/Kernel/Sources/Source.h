/**
 *  @file
 *  @brief Generating a ray from any source: dispatching to the source types.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <variant>

#include "rayx/detail/Tracer/Kernel/Ray.h"
#include "rayx/detail/Tracer/Kernel/Rng.h"
#include "rayx/detail/Tracer/Kernel/Sources/DipoleSource.h"
#include "rayx/detail/Tracer/Kernel/Sources/PointSource.h"
#include "rayx/detail/Tracer/Kernel/Sources/ProductSource.h"
#include "rayx/detail/Tracer/Kernel/Sources/SimpleUndulatorSource.h"
#include "rayx/detail/Tracer/Kernel/Throw.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

/**
 *  the ray with index `rayPathIndex` of the whole trace and index `sourceRayIndex` within `source`, emitted by the
 *  object `objectId`.
 *  `sourceRayIndex` only matters to sources that enumerate their rays, the product source.
 */
ALPAKA_FN_ACC Ray genRay(int rayPathIndex, int sourceRayIndex, int objectId, const model_core::Source& __restrict source, Rng& __restrict rng);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

ALPAKA_FN_ACC inline Ray genRay(const int rayPathIndex, const int sourceRayIndex, const int objectId, const model_core::Source& __restrict source,
                                Rng& __restrict rng) {
    static_assert(std::variant_size_v<model_core::Source> == 4, "genRay handles every Source alternative");

    if (const auto* s = std::get_if<model_core::PointSource>(&source)) return genRay(rayPathIndex, objectId, *s, rng);
    if (const auto* s = std::get_if<model_core::ProductSource>(&source)) return genRay(rayPathIndex, sourceRayIndex, objectId, *s, rng);
    if (const auto* s = std::get_if<model_core::SimpleUndulatorSource>(&source)) return genRay(rayPathIndex, objectId, *s, rng);
    if (const auto* s = std::get_if<model_core::DipoleSource>(&source)) return genRay(rayPathIndex, objectId, *s, rng);
    RAYX_DETAIL_KERNEL_THROW("invalid source type!");
    return Ray{};
}

}  // namespace rayx::detail::kernel
