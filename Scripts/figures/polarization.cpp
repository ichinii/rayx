// The data of polarization.py, written to the directory argv[1]: the field after each of four mirrors, and the fringes
// of Lloyd's mirror. Prints how far the fringes are from theory.

#include <rayx/rayx.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

/// a surface that a beam at `elevation` in the yz plane meets at the grazing angle, facing up
glm::dmat4 facingUp(const glm::dvec3 position, const double elevation, const double grazing) {
    const double c = std::cos(elevation + grazing), s = std::sin(elevation + grazing);
    return glm::dmat4(glm::dvec4(1, 0, 0, 0), glm::dvec4(0, c, -s, 0), glm::dvec4(0, s, c, 0), glm::dvec4(position, 1));
}

rayx::SurfaceElement element(const glm::dmat4& transform, const rayx::Area& area, const rayx::Behavior& behavior) {
    return rayx::SurfaceElement{
        .globalTransform = transform,
        .area            = area,
        .curvature       = rayx::FlatCurvature{},
        .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior        = behavior,
    };
}

rayx::Rays trace(const rayx::Beamline& beamline, const rayx::TraceMode& mode) {
    return rayx::Tracer().trace(beamline, rayx::TraceParams{
                                              .seed             = 1,
                                              .traceMode        = mode,
                                              .objectRecordMask = {},
                                              .attrRecordMask   = rayx::RayAttrMask::All,
                                              .maxBatchSize     = std::nullopt,
                                          });
}

/// the same surface turned over: the beam meets it from below. `elevation` is above the horizontal
glm::dmat4 facingDown(const glm::dvec3 position, const double elevation, const double grazing) {
    const double c = std::cos(elevation - grazing), s = std::sin(elevation - grazing);
    return glm::dmat4(glm::dvec4(-1, 0, 0, 0), glm::dvec4(0, -c, s, 0), glm::dvec4(0, s, c, 0), glm::dvec4(position, 1));
}

/// the beamline of docs/guide/polarization.md; writes E1 and E2 per event
void shifter(const std::string& file) {
    const double theta = 18.0 * std::numbers::pi / 180.0;

    auto beamline = rayx::Beamline{.objects = {rayx::PointSource{
                                       .globalTransform           = glm::dmat4(1.0),
                                       .numRays                   = 1,
                                       .originShiftAlongDirection = 0.0,
                                       .rayOrigin                 = {0.0, 0.0, 0.0},
                                       .rayAngle                  = {0.0, 0.0},
                                       .rayEnergy                 = 60.0,
                                       .polarization              = {0.6, 0.8},
                                   }}};
    auto position = glm::dvec3(0, 0, 100);
    for (int i = 0; i < 4; ++i) {
        // parallel mirrors: the beam goes up by 2 theta, meets the next one from below, and is horizontal again
        const auto molybdenum = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Mo, .coating = {}};
        const auto transform  = i % 2 == 0 ? facingUp(position, 0.0, theta) : facingDown(position, 2 * theta, theta);
        beamline.objects.push_back(element(transform, rayx::UnlimitedArea{}, molybdenum));
        const double elevation = i % 2 == 0 ? 2 * theta : 0.0;
        position += 100.0 * glm::dvec3(0, std::sin(elevation), std::cos(elevation));
    }
    const auto rays = trace(beamline, rayx::TraceModeSequential{});

    auto out = std::ofstream(file);
    for (int i = 0; i < rays.size(); ++i) {
        const auto d     = glm::dvec3(rays.directionX[i], rays.directionY[i], rays.directionZ[i]);
        const auto e2    = glm::normalize(glm::cross(d, glm::dvec3(1, 0, 0)));
        const auto e1    = glm::cross(e2, d);
        const auto along = [&](const glm::dvec3 e) {
            return rays.electricFieldX[i] * e.x + rays.electricFieldY[i] * e.y + rays.electricFieldZ[i] * e.z;
        };
        out << along(e1).real() << ' ' << along(e1).imag() << ' ' << along(e2).real() << ' ' << along(e2).imag() << '\n';
    }
}

/// Lloyd's mirror: a point source just above the plane of a mirror, a screen that sees it directly and over the mirror
void coherent(const std::string& file) {
    constexpr double energy = 1000.0, wavelength = 1239.841984e-6 / energy;  // eV, mm
    constexpr double distance = 10000.0, height = 0.05;                      // mm

    const auto source = rayx::PointSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRays                   = 1'000'000,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, height, 0.0},
        .rayAngle                  = {0.0, rayx::UniformDistribution{.center = 0.0, .width = 1e-4}},
        .rayEnergy                 = energy,
        .polarization              = {1.0, 0.0},
    };
    const auto silicon = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Si, .coating = {}};
    const auto mirror  = element(facingUp({0, 0, distance / 2 - 1}, 0, 0), rayx::RectArea{.width = 10.0, .height = distance - 10.0}, silicon);
    const auto screen =
        element(facingUp({0, 0, distance}, 0, std::numbers::pi / 2), rayx::RectArea{.width = 10.0, .height = 10.0}, rayx::DetectorBehavior{});
    const auto rays = trace({.objects = {source, mirror, screen}}, rayx::TraceModeNonSequential{.maxEvents = std::nullopt});

    constexpr int pixels   = 267;  // up to 0.4 mm, where both paths arrive
    constexpr double pixel = 0.0015;
    struct Sum {
        std::complex<double> field;
        double intensity = 0;
        int rays         = 0;
    };
    auto sums = std::vector<Sum>(pixels);
    for (int i = 0; i < rays.size(); ++i) {
        const auto k = static_cast<int>(std::floor(rays.positionZ[i] / pixel));
        if (rays.objectId[i] != 2 || k < 0 || k >= pixels) continue;
        sums[k].field += rays.electricFieldX[i];  // the only component here
        sums[k].intensity += std::norm(rays.electricFieldX[i]);
        ++sums[k].rays;
    }

    auto out     = std::ofstream(file);
    double worst = 0;
    for (int k = 0; k < pixels; ++k) {
        const double y         = (k + 0.5) * pixel;
        const double fringes   = std::norm(sums[k].field) / std::pow(sums[k].rays, 2);
        const double direct    = std::hypot(distance, y - height);
        const double reflected = std::hypot(distance, y + height);
        const double theory    = std::pow(std::sin(std::numbers::pi * 4 * y * height / (direct + reflected) / wavelength), 2);
        worst                  = std::max(worst, std::abs(fringes - theory));
        out << y << ' ' << fringes << ' ' << sums[k].intensity << '\n';
    }
    std::printf("Lloyd's mirror: at most %.4f from theory\n", worst);
}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    shifter(std::string(argv[1]) + "/shifter.txt");
    coherent(std::string(argv[1]) + "/coherent.txt");
}
