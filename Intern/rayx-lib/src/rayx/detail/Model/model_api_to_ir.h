/**
 *  @file
 *  @brief Lowering the api model to the intermediate representation.
 *
 *  what goes here:
 *  - lowering (implemented in model_api_to_ir.cpp)
 */

#pragma once

#include <array>
#include <vector>

#include "rayx/detail/Model/model_api.h"
#include "rayx/detail/Model/model_ir.h"

namespace rayx::detail {

/// the dimensions of a product source, see model_api::ProductSource
struct ProductDimensions {
    /// the dimension of each distribution, in the order origin x, y, z, angle phi, psi, energy. A fixed value has a
    /// dimension of size 1, which changes neither the order nor the number of rays
    std::array<int, 6> dimensionOf;
    /// the number of values of each dimension, in their order
    std::vector<int> sizes;
};

/// the dimensions of `source`'s distributions, see model_api::ProductSource. Does not validate: coupled distributions are
/// assumed to have the same number of values. Implemented in model_api.cpp
ProductDimensions productDimensions(const model_api::ProductSource& source);

/**
 *  lowers the api model to the intermediate representation:
 *  - some curvatures become quadrics
 *  - materials are synthesized from the built-in nff database, see Material/Nff.h
 *  - materials become indices into the baked material set
 */
model_ir::Beamline toIr(const model_api::Beamline& beamline);

/// lowers only the objects. Their materials are indices into a set that nobody bakes: enough for where a ray goes, and it needs no data
std::vector<model_ir::Object> toIrObjects(const model_api::Beamline& beamline);

/// lowers one curvature, as that of an element with an area
model_ir::Curvature toIr(const model_api::Curvature& curvature);

}  // namespace rayx::detail
