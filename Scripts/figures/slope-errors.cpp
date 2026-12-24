// Data of the figure elements/slope-errors-spot, see slope-errors.py: a pencil beam reflected by a flat mirror at 100 mrad, with
// three slope errors. Prints one line per ray: panel, horizontal and vertical deviation of the reflected ray [arcsec].

#include <cmath>
#include <cstdio>
#include <numbers>

#include <rayx/rayx.h>

int main() {
    constexpr double theta  = 0.1;  // grazing angle [rad]
    constexpr double arcsec = std::numbers::pi / 180 / 3600;

    const auto source = rayx::PointSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRays                   = 300,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {0.0, 0.0},
        .rayEnergy                 = 100.0,
        .polarization              = {1.0, 0.0},
    };

    // the panels of the figure, left to right
    const rayx::SlopeError slopeErrors[] = {
        {.saggitalRms = 0.0, .meridionalRms = 10.0},
        {.saggitalRms = 10.0, .meridionalRms = 0.0},
        {.saggitalRms = 10.0, .meridionalRms = 10.0},
    };

    auto tracer = rayx::Tracer();
    int panel   = 0;
    for (const auto& slopeError : slopeErrors) {
        const double c = std::cos(theta), s = std::sin(theta);
        const auto mirror = rayx::SurfaceElement{
            .globalTransform = glm::dmat4(glm::dvec4(1, 0, 0, 0), glm::dvec4(0, c, -s, 0), glm::dvec4(0, s, c, 0), glm::dvec4(0, 0, 1000, 1)),
            .area            = rayx::UnlimitedArea{},
            .curvature       = rayx::FlatCurvature{},
            .slopeError      = slopeError,
            .behavior        = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}},
        };
        const auto rays = tracer.trace(rayx::Beamline{{source, mirror}}, rayx::TraceParams{
                                                                             .seed             = 1,
                                                                             .traceMode        = rayx::TraceModeSequential{},
                                                                             .objectRecordMask = {false, true},
                                                                             .attrRecordMask   = rayx::RayAttrMask::Direction,
                                                                             .maxBatchSize     = std::nullopt,
                                                                         });
        for (int i = 0; i < rays.size(); ++i) {
            const double horizontal = std::asin(rays.directionX[i]) / arcsec;
            const double vertical   = (std::atan2(rays.directionY[i], rays.directionZ[i]) - theta) / arcsec;
            std::printf("%d,%.2f,%.2f\n", panel, horizontal, vertical);
        }
        ++panel;
    }
}
