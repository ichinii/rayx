/**
 *  @file
 *  @brief Building beamlines for tests and tracing them.
 *
 *  Geometry conventions, the ones rayx uses:
 *  - the beam travels along +z, y is up
 *  - a source emits along its local +z
 *  - an element's surface lies in its local xz plane with the normal along local +y, and a ray arriving at grazing
 *    angle theta travels along local (0, -sin theta, cos theta)
 *  - events at a source are recorded in the source's frame, events at an element in the element's frame
 *
 *  So every element here is placed by a rotation about x: `mirrorAt` tilts a surface to a grazing angle against a beam
 *  of a given elevation, `screenAt` puts a surface perpendicular to it.
 */

#pragma once

#include <cmath>
#include <complex>
#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "rayx/rayx.h"

namespace rayx::test {

constexpr double PI = 3.14159265358979323846;

/// a rotation by `angle` about the x axis, followed by a translation to `position`
inline glm::dmat4 placeRotatedAboutX(const glm::dvec3 position, const double angle) {
    const double c = std::cos(angle), s = std::sin(angle);
    glm::dmat4 m(1.0);
    m[1] = glm::dvec4(0, c, s, 0);   // local y
    m[2] = glm::dvec4(0, -s, c, 0);  // local z
    m[3] = glm::dvec4(position, 1);
    return m;
}

/// the direction of a beam travelling at `elevation` above +z, in the yz plane
inline glm::dvec3 beamDirection(const double elevation) { return glm::dvec3(0, std::sin(elevation), std::cos(elevation)); }

/// a surface at `position` that a beam of `elevation` hits at grazing angle `grazing`, reflecting it upwards
inline glm::dmat4 mirrorAt(const glm::dvec3 position, const double grazing, const double elevation = 0.0) {
    return placeRotatedAboutX(position, -(elevation + grazing));
}

/// a surface at `position`, perpendicular to a beam of `elevation`, facing it
inline glm::dmat4 screenAt(const glm::dvec3 position, const double elevation = 0.0) { return mirrorAt(position, PI / 2, elevation); }

inline LocalElectricField horizontalPolarization() { return {std::complex<double>(1, 0), std::complex<double>(0, 0)}; }
inline LocalElectricField verticalPolarization() { return {std::complex<double>(0, 0), std::complex<double>(1, 0)}; }

/// a point source at the origin, all its distributions fixed: origin 0, angles 0, the given energy
inline PointSource pointSource(const int numRays, const double energy = 100.0) {
    PointSource source{};
    source.numRays         = numRays;
    source.rayOrigin       = {0.0, 0.0, 0.0};
    source.rayAngle        = {0.0, 0.0};
    source.rayEnergy       = energy;
    source.polarization    = horizontalPolarization();
    return source;
}

/// a radius with its bend as a sign: > 0 is concave
inline Bend bendOf(const double signedRadius) { return signedRadius > 0 ? Bend::Concave : Bend::Convex; }

inline SphereRadius sphere(const double signedRadius) { return {std::abs(signedRadius), bendOf(signedRadius)}; }
inline CylinderRadius cylinder(const CylinderDirection direction, const double signedRadius) {
    return {direction, std::abs(signedRadius), bendOf(signedRadius)};
}
inline ToroidRadii toroid(const double meridional, const double sagittal) {
    return {std::abs(meridional), std::abs(sagittal), bendOf(meridional), bendOf(sagittal)};
}

/// an object in its place. It gets its name in the beamline
inline Child placed(const glm::dmat4& transform, Object object) { return Child{.name = "", .object = std::move(object), .pose = toPose(transform)}; }

/// a Child, or an object alone, which is then at the origin
struct Placed {
    Child child;
    Placed(Child c) : child(std::move(c)) {}
    template <typename T>
        requires std::is_constructible_v<Object, T>
    Placed(T object) : child(placed(glm::dmat4(1.0), std::move(object))) {}
};

/// adds an object. Without a name of its own it is called after its object id: o0, o1, ...
inline void append(Beamline& beamline, Placed object) {
    if (object.child.name.empty()) object.child.name = "o" + std::to_string(beamline.objects.size());
    beamline.objects.push_back(std::move(object.child));
}

inline Beamline beamlineOf(const std::vector<Placed>& objects) {
    Beamline beamline;
    for (const auto& object : objects) append(beamline, object);
    return beamline;
}

inline Child surface(const glm::dmat4& transform, Behavior behavior, Curvature curvature = FlatCurvature{}, Area area = UnlimitedArea{}) {
    SurfaceElement element{};
    element.area            = std::move(area);
    element.curvature       = std::move(curvature);
    element.slopeError      = SlopeError{0.0, 0.0};
    element.behavior        = std::move(behavior);
    return placed(transform, std::move(element));
}

inline Child detector(const glm::dmat4& transform, Area area = UnlimitedArea{}) {
    return surface(transform, DetectorBehavior{}, FlatCurvature{}, std::move(area));
}

struct TraceOptions {
    uint64_t seed   = 1;
    bool sequential = true;
    std::optional<int> maxBatchSize{};
    std::optional<int> maxEvents{};  ///< non-sequential only
    RayAttrMask attrRecordMask = RayAttrMask::All;
    std::optional<std::vector<std::string>> recordedObjects{};
};

/// traces `beamline` on a device of type `device`
inline Rays trace(const Beamline& beamline, const DeviceType device, const TraceOptions& options = {}) {
    TraceMode traceMode = TraceModeSequential{};
    if (!options.sequential) traceMode = TraceModeNonSequential{.maxEvents = options.maxEvents};

    const auto params = TraceParams{
        .seed            = options.seed,
        .traceMode       = traceMode,
        .recordedObjects = options.recordedObjects,
        .attrRecordMask  = options.attrRecordMask,
        .maxBatchSize    = options.maxBatchSize,
    };
    auto tracer = Tracer(DeviceConfig(device));
    return tracer.trace(beamline, params);
}

/// the indices of the events recorded at object `objectId`
inline std::vector<int> eventsAt(const Rays& rays, const int objectId) {
    std::vector<int> result;
    for (int i = 0; i < rays.size(); ++i)
        if (rays.objectId[i] == objectId) result.push_back(i);
    return result;
}
inline std::vector<int> eventsAt(const Rays& rays, const std::string& name) { return eventsAt(rays, rays.idByName.at(name)); }

inline glm::dvec3 position(const Rays& rays, const int i) { return {rays.positionX[i], rays.positionY[i], rays.positionZ[i]}; }
inline glm::dvec3 direction(const Rays& rays, const int i) { return {rays.directionX[i], rays.directionY[i], rays.directionZ[i]}; }
inline ElectricField field(const Rays& rays, const int i) { return {rays.electricFieldX[i], rays.electricFieldY[i], rays.electricFieldZ[i]}; }

/// |E|^2 summed over the components
inline double intensity(const ElectricField& e) { return std::norm(e[0]) + std::norm(e[1]) + std::norm(e[2]); }

}  // namespace rayx::test
