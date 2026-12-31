/**
 *  @file
 *  @brief Lowering the api model to the intermediate representation.
 *
 *  what goes here:
 *  - lowering (implemented in model_api_to_ir.cpp)
 */

#pragma once

#include <array>
#include <string_view>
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
 *  lowers the api model to the intermediate representation. Checks the names, as everything recorded is found by them:
 *  - some curvatures become quadrics
 *  - materials are synthesized from the built-in nff database, see Material/Nff.h
 *  - materials become indices into the baked material set
 */
model_ir::Beamline toIr(const model_api::Beamline& beamline);

/// lowers only the objects. Their materials are indices into a set that nobody bakes: enough for where a ray goes, and it needs no data.
/// `actual`: where they are, with their offsets and misalignments, or where they are planned to be
std::vector<model_ir::Object> toIrObjects(const model_api::Beamline& beamline, bool actual);

/// whether `name` can be one of an object: a to z, 0 to 9 and _, and not empty. Implemented in model_api.cpp
bool isValidName(std::string_view name);

/// throws InvalidInputError if a name is invalid or used twice. Lowering checks it. Implemented in model_api.cpp
void checkNames(const model_api::Beamline& beamline);

/// lowers one curvature, as that of an element with an area
model_ir::Curvature toIr(const model_api::Curvature& curvature);

}  // namespace rayx::detail
