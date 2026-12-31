// The traced data of slits-and-detectors.py, 100 eV. Prints csv:
//   rectangle,<deflection in lambda / width>,<share of the rays per unit of it>
#include <vector>

#include "beamline.h"

static rayx::Rays behind(const rayx::DiffractiveArea& opening, const int numRays) {
    const auto slit = rayx::SlitBehavior{.slitArea = opening, .beamstopArea = std::nullopt};
    return trace({{{"source", pointSource(numRays, 100.0)}, {"slit", element(slit), {.position = {0, 0, 1000}, .pitch = PI / 2}}}});
}

int main() {
    const double lambda = 1e-6 * HC_EV_NM / 100.0;  // mm
    const int numRays = 400000, bins = 200;
    const double width = 0.02, range = 5.0;
    std::vector<int> count(bins);
    const auto rays = behind(rayx::RectArea{.width = width, .height = 0.05}, numRays);
    for (int i = 0; i < rays.size(); ++i) {
        if (rays.objectId[i] != 1) continue;
        const double u = std::atan2(rays.directionX[i], -rays.directionY[i]) * width / lambda;
        const int bin  = static_cast<int>(std::floor((u + range) / (2 * range) * bins));
        if (0 <= bin && bin < bins) ++count[bin];
    }
    for (int k = 0; k < bins; ++k) std::printf("rectangle,%.3f,%.5f\n", -range + 2 * range * (k + 0.5) / bins, count[k] / (2 * range / bins) / numRays);
}
