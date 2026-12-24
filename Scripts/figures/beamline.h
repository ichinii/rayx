// Shared by the programs that trace the data of figures: placing, elements and tracing with one call each.
#pragma once

#include <rayx/rayx.h>

#include <cmath>
#include <cstdio>
#include <numbers>

using glm::dvec3;

constexpr double PI       = std::numbers::pi;
constexpr double HC_EV_NM = 1239.841984;  // wavelength in nm = HC_EV_NM / energy in eV
const dvec3 UP(0, 1, 0), FORWARD(0, 0, 1);

/// `place` and `outgoing` are those of docs/guide/placement.md
inline glm::dmat4 place(const dvec3 position, const dvec3 direction, const dvec3 toward, const double grazing) {
    const auto d = glm::normalize(direction);
    const auto u = glm::normalize(toward - glm::dot(toward, d) * d);
    const auto y = std::cos(grazing) * u - std::sin(grazing) * d;
    const auto z = std::cos(grazing) * d + std::sin(grazing) * u;
    return glm::dmat4(glm::dvec4(glm::cross(y, z), 0), glm::dvec4(y, 0), glm::dvec4(z, 0), glm::dvec4(position, 1));
}

inline dvec3 outgoing(const glm::dmat4& transform, const double exitAngle) {
    return std::cos(exitAngle) * dvec3(transform[2]) + std::sin(exitAngle) * dvec3(transform[1]);
}

/// a flat element without bounds
inline rayx::SurfaceElement element(const glm::dmat4& transform, const rayx::Behavior& behavior) {
    return {
        .globalTransform = transform,
        .area            = rayx::UnlimitedArea{},
        .curvature       = rayx::FlatCurvature{},
        .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior        = behavior,
    };
}

/// emits from the origin along +z
inline rayx::PointSource pointSource(const int numRays, const double energy) {
    return {
        .globalTransform           = glm::dmat4(1.0),
        .numRays                   = numRays,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {0.0, 0.0},
        .rayEnergy                 = energy,
        .polarization              = {1.0, 0.0},
    };
}

inline rayx::Rays trace(const rayx::Beamline& beamline) {
    return rayx::Tracer().trace(beamline, rayx::TraceParams{
                                              .seed             = 1,
                                              .traceMode        = rayx::TraceModeSequential{},
                                              .objectRecordMask = {},
                                              .attrRecordMask   = rayx::RayAttrMask::All,
                                              .maxBatchSize     = std::nullopt,
                                          });
}
