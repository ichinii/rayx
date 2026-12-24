// The data of foils.py: the transmission of 1 um of aluminium against photon energy, written to the directory argv[1].

#include <rayx/rayx.h>

#include <cmath>
#include <fstream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    if (argc != 2) return 1;

    auto energies = std::vector<double>();
    for (int i = 0; i < 900; ++i) energies.push_back(30.0 * std::pow(5000.0 / 30.0, i / 899.0));

    const auto source = rayx::ProductSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {0.0, 0.0},
        .rayEnergy                 = rayx::ValuesDistribution{.couplingId = std::nullopt, .values = energies},
        .polarization              = {1.0, 0.0},
    };

    // perpendicular to the beam, 100 mm behind the source
    auto transform  = glm::dmat4(1.0);
    transform[1]    = {0, 0, -1, 0};
    transform[2]    = {0, 1, 0, 0};
    transform[3]    = {0, 0, 100, 1};
    const auto foil = rayx::SurfaceElement{
        .globalTransform = transform,
        .area            = rayx::UnlimitedArea{},
        .curvature       = rayx::FlatCurvature{},
        .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior        = rayx::FoilBehavior{.substrate = rayx::materials::bulk::Al, .substrateThickness = 1000.0, .coating = {}},
    };

    const auto rays = rayx::Tracer().trace(rayx::Beamline{.objects = {source, foil}}, rayx::TraceParams{
                                                                                          .seed             = 1,
                                                                                          .traceMode        = rayx::TraceModeSequential{},
                                                                                          .objectRecordMask = {false, true},
                                                                                          .attrRecordMask   = rayx::RayAttrMask::All,
                                                                                          .maxBatchSize     = std::nullopt,
                                                                                      });

    auto out = std::ofstream(std::string(argv[1]) + "/aluminium.txt");
    for (int i = 0; i < rays.size(); ++i)
        out << rays.energy[i] << ' ' << std::norm(rays.electricFieldX[i]) + std::norm(rays.electricFieldY[i]) + std::norm(rays.electricFieldZ[i])
            << '\n';
}
