// The traced data of gratings.py. Prints csv:
//   orders,<order>,<exit angle, rad>             1500 lines/mm at 0.1 rad, 500 eV
//   focus,<distance, m>,<rms x, um>,<rms z, um>  a converging beam behind the grating of the page's example
#include <string>

#include "beamline.h"

int main() {
    for (const int order : {-1, 0, 1, 2}) {
        const auto grating = element(rayx::GratingBehavior{order, 1500.0, {}});
        const auto rays    = trace({{{"source", pointSource(1, 500.0)}, {"grating", grating, {.position = {0, 0, 1000}, .pitch = 0.1}}}});
        std::printf("orders,%d,%.6f\n", order, std::atan2(rays.directionY[1], rays.directionZ[1]));
    }

    // 400 eV, 600 lines/mm, deflected by 6 degrees. Without the grating the beam would meet 2 m behind it
    const double half  = std::asin(1e-6 * HC_EV_NM / 400 * 600 / (2 * std::sin(PI / 60)));
    const double alpha = PI / 60 - half;
    double distance    = 5000;  // not const: gcc 13 crashes on it
    auto source                      = pointSource(4000, 400.0);
    source.rayOrigin                 = {0.0, 0.0, distance + 2000};
    source.originShiftAlongDirection = -(distance + 2000);
    source.rayAngle                  = {rayx::UniformDistribution{0, 2.5e-4}, rayx::UniformDistribution{0, 2.5e-4}};

    auto beamline = rayx::Beamline{};
    beamline.add("source", source);
    beamline.add("grating", element(rayx::GratingBehavior{1, 600.0, {}}, rayx::RectArea{50, 500}), {.position = {0, 0, distance}, .pitch = alpha});
    const auto grating = rayx::traceBeam(beamline)["grating"];
    for (int k = 1; k <= 50; ++k)
        beamline.add("detector_" + std::to_string(k), element(rayx::DetectorBehavior{}), grating.after(200.0 * k, rayx::BeamDirection::Up, PI / 2));
    const auto rays = trace(beamline);

    for (int k = 1; k <= 50; ++k) {
        double n = 0, x = 0, z = 0, xx = 0, zz = 0;
        for (int i = 0; i < rays.size(); ++i) {
            if (rays.objectId[i] != k + 1) continue;
            const double px = rays.positionX[i], pz = rays.positionZ[i];
            n += 1, x += px, z += pz, xx += px * px, zz += pz * pz;
        }
        const auto rms = [n](double sum, double squares) { return 1e3 * std::sqrt(std::max(0.0, squares / n - sum * sum / n / n)); };
        std::printf("focus,%.1f,%.3f,%.3f\n", 0.2 * k, rms(x, xx), rms(z, zz));
    }
}
