// Shared by the programs that trace the data of figures: elements, sources and tracing with one call each.
#pragma once

#include <rayx/rayx.h>

#include <cmath>
#include <cstdio>
#include <numbers>

using glm::dvec3;

constexpr double PI       = std::numbers::pi;
constexpr double HC_EV_NM = 1239.841984;  // wavelength in nm = HC_EV_NM / energy in eV

/// a flat element. rayx::traceBeam needs an area for what deflects the beam
inline rayx::SurfaceElement element(const rayx::Behavior& behavior, const rayx::Area& area = rayx::UnlimitedArea{}) {
    return {
        .area       = area,
        .curvature  = rayx::FlatCurvature{},
        .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior   = behavior,
    };
}

/// emits from its origin along its +z
inline rayx::PointSource pointSource(const int numRays, const double energy) {
    return {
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
                                              .recordedObjects  = std::nullopt,
                                              .attrRecordMask   = rayx::RayAttrMask::All,
                                              .maxBatchSize     = std::nullopt,
                                          });
}
