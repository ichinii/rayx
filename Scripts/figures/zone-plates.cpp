// The traced data of zone-plates.py. Prints csv: <energy, eV>,<x, mm>,<z, mm> of rays on the detector of the page's example,
// from a source point that lights 2.4 mm x 50 mm of the plate
#include "beamline.h"

int main() {
    const double alpha = 2.2 * PI / 180, beta = 1.0 * PI / 180, entrance = 90.0, exit = 400.0;
    const auto behavior = rayx::RzpBehavior{
        .imageType                         = 0,
        .rzpType                           = 0,
        .derivationMethod                  = 0,
        .designOrderOfDiffraction          = -1,
        .orderOfDiffraction                = -1,
        .additionalOrder                   = 0,
        .designWavelength                  = HC_EV_NM / 640.0,
        .fresnelZOffset                    = 0.0,
        .designSagittalEntranceArmLength   = entrance,
        .designSagittalExitArmLength       = exit,
        .designMeridionalEntranceArmLength = entrance,
        .designMeridionalExitArmLength     = exit,
        .designAlphaAngle                  = alpha,
        .designBetaAngle                   = beta,
    };
    const auto plate = place({0, 0, entrance}, FORWARD, UP, alpha);
    const auto beam  = outgoing(plate, beta);

    for (const double energy : {630.0, 640.0, 650.0}) {
        auto source         = pointSource(300, energy);
        source.rayAngle     = {rayx::UniformDistribution{0, 0.02}, rayx::UniformDistribution{0, 0.02}};
        const auto detector = element(place(dvec3(0, 0, entrance) + exit * beam, beam, UP, PI / 2), rayx::DetectorBehavior{});
        const auto rays     = trace({{source, element(plate, behavior), detector}});
        for (int i = 0; i < rays.size(); ++i)
            if (rays.objectId[i] == 2) std::printf("%.0f,%.5f,%.5f\n", energy, rays.positionX[i], rays.positionZ[i]);
    }
}
