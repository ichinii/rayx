/**
 *  @file
 *  @brief Translating one object of a RAY-UI beamline file into rayx's model.
 */

#pragma once

#include <glm/glm.hpp>
#include <optional>

#include "rayx/detail/Io/Rml/RmlReader.h"
#include "rayx/detail/Model/model_api.h"

namespace rayx::detail::rml {

/**
 *  The source that the object read by `reader` describes, or nullopt if its type is no source.
 *
 *  A source rayx cannot represent at all is skipped as a whole, reported with RAYX_VERB, and comes back as nullopt too,
 *  with `skipped` set.
 */
std::optional<model_api::Object> translateSource(ObjectReader& reader, bool& skipped);

/// as translateSource, for elements
std::optional<model_api::Object> translateElement(ObjectReader& reader, bool& skipped);

/**
 *  the transform from the frame that the object's worldPosition and world*direction parameters describe to the frame
 *  of its parent. throws if they are missing or not a right-handed orthonormal basis
 */
glm::dmat4 readPlacement(ObjectReader& reader);

/**
 *  the misalignment: it maps the frame at the misaligned object to the one at the planned place. Ray-UI has it in the object's world
 *  coordinates already. The identity if there is none
 */
glm::dmat4 readMisalignment(ObjectReader& reader);

/// maps rayx's frame of the object to the one Ray-UI places it by: they differ for screens, slits, foils and paraboloids
glm::dmat4 frameInRayUi(ObjectReader& reader);

}  // namespace rayx::detail::rml
