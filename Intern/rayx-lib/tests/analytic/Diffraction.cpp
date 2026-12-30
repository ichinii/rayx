#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "analytic/Optics.h"
#include "support/Backends.h"
#include "support/Beamline.h"
#include "support/Statistics.h"

using namespace rayx;
using namespace rayx::test;
using namespace rayx::test::analytic;

namespace {

/// the Bessel function J_n(x), n an integer, by its integral 1/pi int_0^pi cos(n t - x sin t) dt. The integrand is
/// periodic, so the trapezoidal rule converges faster than any power of the number of steps
double besselJ(const int n, const double x) {
    const int steps = 200;
    double sum      = 0;
    for (int i = 0; i <= steps; ++i) sum += (i == 0 || i == steps ? 0.5 : 1.0) * std::cos(n * PI * i / steps - x * std::sin(PI * i / steps));
    return sum / steps;
}

/// the fraction of the light behind a circular opening within `u` = pi D sin(theta) / lambda of the axis (Born and Wolf,
/// Principles of Optics, 8.5.2)
double encircledEnergy(const double u) { return 1 - besselJ(0, u) * besselJ(0, u) - besselJ(1, u) * besselJ(1, u); }

}  // namespace

class Analytic_Diffraction : public testing::TestWithParam<DeviceType> {};

/**
 *  Behind a circular opening of diameter D the rays follow the Airy pattern (2 J1(u) / u)^2, u = pi D sin(theta) / lambda, whose
 *  first dark ring is at 1.22 lambda / D. Angles are drawn up to a limit only, so the fractions are taken of the rays within
 *  4 lambda / D: the pattern within a circle does not depend on what is cut off outside of it.
 */
TEST_P(Analytic_Diffraction, CircularOpeningFollowsTheAiryPattern) {
    const double diameter = 0.05, energy = 100;
    const double unit = wavelength(energy) / diameter;

    const auto slit = surface(screenAt({0, 0, 100}), SlitBehavior{EllipseArea{diameter, diameter}, std::nullopt});
    const auto rays = trace(Beamline{{pointSource(100000, energy), slit}}, GetParam());

    std::vector<double> angles;  // in lambda / D
    for (const int i : eventsAt(rays, 1)) {
        // the beam arrives along the slit's -y, and the angles are small
        const auto d       = direction(rays, i);
        const double angle = std::hypot(d.x, d.z) / unit;
        if (angle < 4) angles.push_back(angle);
    }
    ASSERT_GT(angles.size(), 80000u);

    for (const double limit : {0.3, 0.5, 0.8, 1.22, 1.6, 2.23, 3.0}) {
        const auto inside     = std::count_if(angles.begin(), angles.end(), [&](const double a) { return a < limit; });
        const double fraction = static_cast<double>(inside) / static_cast<double>(angles.size());
        const double expected = encircledEnergy(PI * limit) / encircledEnergy(PI * 4);
        EXPECT_NEAR(fraction, expected, K_SIGMA * standardErrorOfFraction(expected, angles.size())) << "within " << limit << " lambda / D";
    }
}

INSTANTIATE_TEST_SUITE_P(, Analytic_Diffraction, testing::ValuesIn(backends()), backendName);
