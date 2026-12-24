// The data of mirrors.py: reflectivities against photon energy, for s polarization, written to the directory argv[1].

#include <rayx/rayx.h>

#include <cmath>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

/// traces one ray per angle and energy onto a horizontal mirror below the source: a ray at psi meets it at grazing angle psi
void scan(const std::string& file, const rayx::MirrorBehavior& behavior, const std::vector<double>& degrees, const std::vector<double>& energies) {
    constexpr double degree = std::numbers::pi / 180.0;
    auto psi                = std::vector<double>();
    for (const double d : degrees) psi.push_back(d * degree);

    const auto source = rayx::ProductSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {0.0, rayx::ValuesDistribution{.couplingId = std::nullopt, .values = psi}},
        .rayEnergy                 = rayx::ValuesDistribution{.couplingId = std::nullopt, .values = energies},
        .polarization              = {1.0, 0.0},
    };

    auto transform    = glm::dmat4(1.0);
    transform[3]      = {0, -1, 0, 1};
    const auto mirror = rayx::SurfaceElement{
        .globalTransform = transform,
        .area            = rayx::UnlimitedArea{},
        .curvature       = rayx::FlatCurvature{},
        .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior        = behavior,
    };

    const auto rays = rayx::Tracer().trace(rayx::Beamline{.objects = {source, mirror}}, rayx::TraceParams{
                                                                                            .seed             = 1,
                                                                                            .traceMode        = rayx::TraceModeSequential{},
                                                                                            .objectRecordMask = {false, true},
                                                                                            .attrRecordMask   = rayx::RayAttrMask::All,
                                                                                            .maxBatchSize     = std::nullopt,
                                                                                        });

    auto out = std::ofstream(file);
    for (int i = 0; i < rays.size(); ++i) {
        const double reflectivity = std::norm(rays.electricFieldX[i]) + std::norm(rays.electricFieldY[i]) + std::norm(rays.electricFieldZ[i]);
        out << std::asin(rays.directionY[i]) / degree << ' ' << rays.energy[i] << ' ' << reflectivity << '\n';
    }
}

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    const auto directory = std::string(argv[1]) + "/";

    auto energies = std::vector<double>();
    for (int i = 0; i < 600; ++i) energies.push_back(50.0 * std::pow(20000.0 / 50.0, i / 599.0));
    scan(directory + "gold.txt", {.substrate = rayx::materials::bulk::Au, .coating = {}}, {0.5, 1.0, 2.0}, energies);

    auto coating = rayx::Coating();
    for (int i = 0; i < 40; ++i) {
        coating.push_back({.material = rayx::materials::thin::Si, .thickness = 4.1});
        coating.push_back({.material = rayx::materials::thin::Mo, .thickness = 2.8});
    }
    energies.clear();
    for (int i = 0; i < 400; ++i) energies.push_back(80.0 + 25.0 * i / 399.0);
    scan(directory + "multilayer.txt", {.substrate = rayx::materials::bulk::Si, .coating = coating}, {85.0}, energies);
}
