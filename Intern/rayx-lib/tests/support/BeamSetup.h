/**
 *  @file
 *  @brief Building beamlines along the beam, for the tests of traceBeam.
 */

#pragma once

#include <utility>

#include "support/Beamline.h"

namespace rayx::test {

constexpr double DEGREE = PI / 180;

inline SurfaceElement element(Behavior behavior, Area area = UnlimitedArea{}, Curvature curvature = FlatCurvature{}) {
    return surface(glm::dmat4(1.0), std::move(behavior), std::move(curvature), std::move(area));
}

inline SurfaceElement flatMirror(const Area area = RectArea{50, 300}) { return element(MirrorBehavior{materials::bulk::Au, {}}, area); }
inline SurfaceElement grating(const int order = 1, const double lineDensity = 1200, const Area area = RectArea{50, 120}) {
    return element(GratingBehavior{.diffractionOrder = order, .lineDensity = lineDensity, .vls = {}}, area);
}
inline SurfaceElement screen(const Area area = UnlimitedArea{}) { return element(DetectorBehavior{}, area); }

/// puts `e` at `pose`, last in the list, and returns its object id
inline int add(Beamline& b, SurfaceElement e, const Pose& pose) {
    e.globalTransform = toTransform(pose);
    b.objects.emplace_back(std::move(e));
    return static_cast<int>(b.objects.size()) - 1;
}

/// puts `e` at the end of the beam
inline int addToBeam(Beamline& b, SurfaceElement e, const BeamCoordinates& coordinates, const BeamParams& params = {}) {
    const auto pose = traceBeam(b, params).end().pose(coordinates, e.curvature);
    return add(b, std::move(e), pose);
}

/// a source with a small spread, so that it has a focus
inline PointSource divergentSource(const double energy = 400) {
    auto source     = pointSource(1, energy);
    source.rayAngle = {UniformDistribution{0, 1e-4}, UniformDistribution{0, 1e-4}};
    return source;
}

inline std::vector<int> idsOf(const BeamPath& path) {
    std::vector<int> ids;
    for (const auto& hit : path.hits) ids.push_back(hit.objectId);
    return ids;
}

}  // namespace rayx::test
