// The traced data of slits-and-detectors.py, 100 eV. Prints csv:
//   rectangle,<deflection in lambda / width>,<share of the rays per unit of it>
//   circle,<deflection in lambda / diameter>,<share of the rays per unit of solid angle>
// Takes about a minute: the draw at the circular opening is slow
#include <vector>

#include "beamline.h"

static rayx::Rays behind(const rayx::DiffractiveArea& opening, const int numRays) {
    const auto slit = rayx::SlitBehavior{.slitArea = opening, .beamstopArea = std::nullopt};
    return trace({{pointSource(numRays, 100.0), element(place({0, 0, 1000}, FORWARD, UP, PI / 2), slit)}});
}

int main() {
    const double lambda = 1e-6 * HC_EV_NM / 100.0;  // mm

    {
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
    {
        const int numRays = 200000, bins = 40;
        const double diameter = 0.05, range = 2.6;
        std::vector<int> count(bins);
        const auto rays = behind(rayx::EllipseArea{.horizontalDiameter = diameter, .verticalDiameter = diameter}, numRays);
        for (int i = 0; i < rays.size(); ++i) {
            if (rays.objectId[i] != 1) continue;
            const int bin = static_cast<int>(std::hypot(rays.directionX[i], rays.directionZ[i]) * diameter / lambda / range * bins);
            if (bin < bins) ++count[bin];
        }
        for (int k = 0; k < bins; ++k) {
            const double r0 = range * k / bins, r1 = range * (k + 1) / bins;
            std::printf("circle,%.4f,%.5f\n", (r0 + r1) / 2, count[k] / (PI * (r1 * r1 - r0 * r0)) / numRays);
        }
    }
}
