// The data of polarization.py, written to the directory argv[1]: the field after each of four mirrors, and the fringes
// of Lloyd's mirror, for one source and for one of several waves. Prints how far the fringes are from theory.

#include <rayx/rayx.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <fstream>
#include <map>
#include <numbers>
#include <string>
#include <vector>

rayx::SurfaceElement element(const rayx::Area& area, const rayx::Behavior& behavior) {
    return rayx::SurfaceElement{
        .area       = area,
        .curvature  = rayx::FlatCurvature{},
        .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior   = behavior,
    };
}

rayx::Rays trace(const rayx::Beamline& beamline, const rayx::TraceMode& mode) {
    return rayx::Tracer().trace(beamline, rayx::TraceParams{
                                              .seed            = 1,
                                              .traceMode       = mode,
                                              .recordedObjects = std::nullopt,
                                              .attrRecordMask  = rayx::RayAttrMask::All,
                                              .maxBatchSize    = std::nullopt,
                                          });
}

/// the beamline of docs/guide/polarization.md; writes E1 and E2 per event
void shifter(const std::string& file) {
    const double theta = 18.0 * std::numbers::pi / 180.0;

    auto beamline = rayx::Beamline{};
    beamline.add("source", rayx::PointSource{
                               .numRays                   = 1,
                               .originShiftAlongDirection = 0.0,
                               .rayOrigin                 = {0.0, 0.0, 0.0},
                               .rayAngle                  = {0.0, 0.0},
                               .rayEnergy                 = 60.0,
                               .polarization              = {0.6, 0.8},
                           });
    // parallel mirrors: the beam goes up by 2 theta, meets the next one from below, and is horizontal again
    const auto mirror = element(rayx::RectArea{50, 100}, rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Mo, .coating = {}});
    auto last         = std::string("source");
    for (const auto& name : {"m1", "m2", "m3", "m4"}) {
        const bool up = beamline.objects.size() % 2 == 1;
        beamline.add(name, mirror,
                     rayx::traceBeam(beamline)[last].after(100, up ? rayx::BeamDirection::Up : rayx::BeamDirection::Down, theta));
        last = name;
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
        .numRays                   = 1'000'000,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, height, 0.0},
        .rayAngle                  = {0.0, rayx::UniformDistribution{.center = 0.0, .width = 1e-4}},
        .rayEnergy                 = energy,
        .polarization              = {1.0, 0.0},
    };
    const auto silicon = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Si, .coating = {}};
    const auto mirror  = element(rayx::RectArea{.width = 10.0, .height = distance - 10.0}, silicon);
    const auto screen  = element(rayx::RectArea{.width = 10.0, .height = 10.0}, rayx::DetectorBehavior{});
    const auto rays    = trace({{{"source", source},
                                 {"mirror", mirror, {.position = {0, 0, distance / 2 - 1}}},
                                 {"screen", screen, {.position = {0, 0, distance}, .pitch = std::numbers::pi / 2}}}},
                               rayx::TraceModeNonSequential{.maxEvents = std::nullopt});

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

/// Lloyd's mirror with a source of some height, as point sources above each other that know nothing of each other. Writes the height on the
/// screen, the sum of each wave squared and then added, and all waves in one sum squared, both with the same total light
void partiallyCoherent(const std::string& file) {
    constexpr double energy = 1000.0, wavelength = 1239.841984e-6 / energy;  // eV, mm
    constexpr double distance = 10000.0, middle = 0.05, size = 0.02;         // mm
    constexpr int waves = 12;

    const auto heightOf = [](const int wave) { return middle + size * ((wave + 0.5) / waves - 0.5); };
    auto beamline       = rayx::Beamline{};
    for (int wave = 0; wave < waves; ++wave)
        beamline.add("source" + std::to_string(wave), rayx::PointSource{
                                                          .numRays                   = 400'000,
                                                          .originShiftAlongDirection = 0.0,
                                                          .rayOrigin                 = {0.0, heightOf(wave), 0.0},
                                                          .rayAngle                  = {0.0, rayx::UniformDistribution{.center = 0.0, .width = 1e-4}},
                                                          .rayEnergy                 = energy,
                                                          .polarization              = {1.0, 0.0},
                                                      });
    const auto silicon = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Si, .coating = {}};
    beamline.add("mirror", element(rayx::RectArea{.width = 10.0, .height = distance - 10.0}, silicon), {.position = {0, 0, distance / 2 - 1}});
    beamline.add("screen", element(rayx::RectArea{.width = 10.0, .height = 10.0}, rayx::DetectorBehavior{}),
                 {.position = {0, 0, distance}, .pitch = std::numbers::pi / 2});
    const auto rays = trace(beamline, rayx::TraceModeNonSequential{.maxEvents = std::nullopt});

    constexpr int pixels   = 200;
    constexpr double pixel = 0.002;
    const int screen       = rays.idByName.at("screen");
    auto fields            = std::map<int, std::vector<std::complex<double>>>{};  // per source
    auto numRays           = std::vector<double>(pixels);
    for (int i = 0; i < rays.size(); ++i) {
        const auto k = static_cast<int>(std::floor(rays.positionZ[i] / pixel));
        if (rays.objectId[i] != screen || k < 0 || k >= pixels) continue;
        // to the middle of the pixel, along the ray
        const double path = rays.directionX[i] * (0 - rays.positionX[i]) + rays.directionZ[i] * ((k + 0.5) * pixel - rays.positionZ[i]);
        auto& field       = fields[rays.sourceId[i]];
        field.resize(pixels);
        field[k] += rays.electricFieldX[i] * std::polar(1.0, 2 * std::numbers::pi * std::fmod(path, wavelength) / wavelength);
        ++numRays[k];
    }

    auto separate = std::vector<double>(pixels), together = separate;
    double worst = 0, sumSeparate = 0, sumTogether = 0;
    for (int k = 0; k < pixels; ++k) {
        std::complex<double> all = 0;
        for (const auto& [source, field] : fields) separate[k] += std::norm(field[k]), all += field[k];
        separate[k] *= waves / std::pow(numRays[k], 2);  // 1 where the two ways of every wave are in phase
        together[k] = std::norm(all) / std::pow(numRays[k], 2);
        sumSeparate += separate[k];
        sumTogether += together[k];

        double theory = 0;
        for (int wave = 0; wave < waves; ++wave)
            theory += std::pow(std::sin(2 * std::numbers::pi * (k + 0.5) * pixel * heightOf(wave) / distance / wavelength), 2) / waves;
        worst = std::max(worst, std::abs(separate[k] - theory));
    }
    auto out = std::ofstream(file);
    for (int k = 0; k < pixels; ++k) out << (k + 0.5) * pixel << ' ' << separate[k] << ' ' << together[k] * sumSeparate / sumTogether << '\n';
    std::printf("%d waves: at most %.4f from theory\n", waves, worst);
}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    shifter(std::string(argv[1]) + "/shifter.txt");
    coherent(std::string(argv[1]) + "/coherent.txt");
    partiallyCoherent(std::string(argv[1]) + "/partial.txt");
}
