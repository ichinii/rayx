/**
 *  @file
 *  @brief Rays to and from hdf5.
 *
 *  File layout, kept stable so that files stay readable across versions:
 *  - `rayx/events/<attribute>`: one dataset per written attribute, named in snake case (`position_x`).
 *    Complex attributes are compounds `{r, i}`, event types an enum of their names.
 *  - `rayx/num_events`: the number of events.
 *  - `rayx/object_names`: the names in `Rays::idByName`, ordered by id, if there are any.
 *
 *  Only available when rayx is built with HDF5, i.e. when `RAYX_H5_ENABLED` is defined.
 */

#pragma once

#ifdef RAYX_H5_ENABLED

#include <filesystem>

#include "rayx/detail/BuildConfig.h"
#include "rayx/detail/Rays.h"

namespace rayx {

/**
 *  Reads the attributes in `attr` that the file holds, and the names of the objects, into `rays`, replacing what `rays` held.
 *
 *  @return the attributes that were read. Equal to `attr` when the file held all requested ones,
 *          a subset of it otherwise -- empty for a file without events.
 */
RAYX_API RayAttrMask readH5Rays(const std::filesystem::path& filepath, Rays& rays, const RayAttrMask attr = RayAttrMask::All);

/// writes the attributes in `attr`, which `rays` must all hold, and the names of the objects. empty rays are not written, only warned about.
RAYX_API void writeH5(const std::filesystem::path& filepath, const Rays& rays, const RayAttrMask attr = RayAttrMask::All,
                      const bool overwrite = true);

}  // namespace rayx

#endif
