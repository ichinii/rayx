/**
 *  @file
 *  @brief Building beamlines along the beam, for the tests of traceBeam.
 */

#pragma once

#include <string>
#include <utility>
#include <vector>

#include "support/Beamline.h"

namespace rayx::test {

constexpr double DEGREE = PI / 180;

inline SurfaceElement element(Behavior behavior, Area area = UnlimitedArea{}, Curvature curvature = FlatCurvature{}) {
    return SurfaceElement{.area = std::move(area), .curvature = std::move(curvature), .slopeError = {0, 0}, .behavior = std::move(behavior)};
}

inline SurfaceElement flatMirror(const Area area = RectArea{50, 300}) { return element(MirrorBehavior{materials::bulk::Au, {}}, area); }
inline SurfaceElement grating(const int order = 1, const double lineDensity = 1200, const Area area = RectArea{50, 120}) {
    return element(GratingBehavior{.diffractionOrder = order, .lineDensity = lineDensity, .vls = {}}, area);
}
inline SurfaceElement screen(const Area area = UnlimitedArea{}) { return element(DetectorBehavior{}, area); }

/// adds `e` at `pose`, and returns its name
inline std::string add(Beamline& b, SurfaceElement e, const Pose& pose) {
    append(b, placed(toTransform(pose), std::move(e)));
    return b.objects.back().name;
}

/// the last hit, or the source if there is none
inline const BeamHit& lastOf(const BeamPath& path) { return path.hits.empty() ? path.start : path.hits.back(); }

/// where the beam goes on behind its last hit
inline BeamRay endOf(const BeamPath& path) { return lastOf(path).outgoing; }

/// adds `e` behind the last hit of the beam, and returns its name
inline std::string addToBeam(Beamline& b, SurfaceElement e, const BeamCoordinates& coordinates, const BeamParams& params = {}) {
    const auto path = traceBeam(b, params);
    const auto pose = lastOf(path).after(coordinates, e.curvature);
    return add(b, std::move(e), pose);
}

/// a source with a small spread, so that it has a focus
inline PointSource divergentSource(const double energy = 400) {
    auto source     = pointSource(1, energy);
    source.rayAngle = {UniformDistribution{0, 1e-4}, UniformDistribution{0, 1e-4}};
    return source;
}

using Names = std::vector<std::string>;

inline Names namesOf(const BeamPath& path) {
    Names names;
    for (const auto& hit : path.hits) names.push_back(hit.name);
    return names;
}

}  // namespace rayx::test
