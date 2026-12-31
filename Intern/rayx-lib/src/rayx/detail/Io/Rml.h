/**
 *  @file
 *  @brief Importing beamlines from RAY-UI's beamline files (.rml).
 */

#pragma once

#include <filesystem>

#include "rayx/detail/BuildConfig.h"
#include "rayx/detail/Model/model_api.h"

namespace rayx {

/**
 *  The beamline described by the RAY-UI file `file`, translated into rayx's model: sources first, then the elements
 *  in the order of the file, so that it can be traced sequentially.
 *
 *  The objects keep their names as far as rayx allows them: "Plane Mirror" becomes plane_mirror, a second one plane_mirror_2. An alignment
 *  error in the file becomes the object's `misalignment`, so its `pose` is where it was planned to be.
 *
 *  Everything in the file that rayx does not support is skipped, and each skipped item is reported with RAYX_VERB.
 *
 *  throws InvalidInputError if the file cannot be read or is not a RAY-UI beamline.
 */
RAYX_API model_api::Beamline importRml(const std::filesystem::path& file);

}  // namespace rayx
