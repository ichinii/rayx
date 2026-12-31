// The traced data of crystals.py. Prints csv: <grazing angle - Bragg angle, urad>,<reflectivity s>,<reflectivity p>
// of Si(111) at 10 keV, with the structure factors of tests/reference/input/crystal.rml
#include "beamline.h"

int main() {
    const auto si111 = rayx::CrystalBehavior{
        .dSpacing2            = 0.6271178623937715,
        .unitCellVolume       = 0.160191477991,
        .offsetAngle          = 0.0,
        .structureFactorReF0  = 113.6807956531886,
        .structureFactorImF0  = 1.730370664482074,
        .structureFactorReFH  = 43.84963536529425,
        .structureFactorImFH  = -42.1192476771696,
        .structureFactorReFHC = 42.11926492772296,
        .structureFactorImFHC = 43.8496187954731,
    };
    const double energy = 10000.0, bragg = std::asin(HC_EV_NM / energy / si111.dSpacing2);

    for (int k = 0; k <= 350; ++k) {
        const double offset = -40.0 + 0.4 * k;
        double intensity[2];
        for (const int p : {0, 1}) {
            auto source         = pointSource(1, energy);
            source.polarization = {1.0 - p, 0.0 + p};  // horizontal is s, vertical is p
            const auto rays     = trace({{{"source", source}, {"crystal", element(si111), {.position = {0, 0, 1000}, .pitch = bragg + 1e-6 * offset}}}});
            intensity[p] = std::norm(rays.electricFieldX[1]) + std::norm(rays.electricFieldY[1]) + std::norm(rays.electricFieldZ[1]);
        }
        std::printf("%.1f,%.5f,%.5f\n", offset, intensity[0], intensity[1]);
    }
}
