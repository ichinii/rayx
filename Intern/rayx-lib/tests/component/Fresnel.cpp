#include <gtest/gtest.h>

#include <cmath>

#include "rayx/detail/Tracer/Kernel/Elements/Efficiency.h"
#include "support/Backends.h"
#include "support/DeviceRun.h"

using namespace rayx::test;
namespace kernel = rayx::detail::kernel;
using rayx::detail::complex::Complex;

namespace {

struct RefractCase {
    double cosI;
    double n[2];         ///< index of the medium entered from vacuum, real and imaginary part
    double expected[2];  ///< cosine of the refracted angle
};

constexpr int NUM_REFRACT_CASES = 9;

/**
 *  The relative error of calcRefractCosine in case `i`. Expected is sqrt(n^2 - 1 + cosI^2) / n, with the root of the
 *  non-negative imaginary part, evaluated with 40 digits (mpmath). The cases go from grazing incidence on materials for
 *  hard x-rays to normal incidence on soft x-ray ones. Without absorption, the fifth and sixth are totally reflected.
 */
struct RefractErrorAt {
    ALPAKA_FN_ACC double operator()(const int i) const {
        constexpr RefractCase cases[NUM_REFRACT_CASES] = {
            {0.0005, {0.99999, 1e-06}, {0.00022473544458678419, 0.004449808762606366}},
            {0.001, {0.999996, 2e-08}, {7.559320161040653e-06, 0.0026457696691770585}},
            {0.003, {0.99998, 3e-06}, {0.0005363534951415963, 0.005593611363964611}},
            {0.02, {0.999, 0.0004}, {0.009736653094304862, 0.041188875742994846}},
            {0.02, {0.999, 0.0}, {0.0, 0.04002752557183627}},
            {0.001, {0.99999, 0.0}, {0.0, 0.0043589310620390665}},
            {0.05, {0.999, 0.0}, {0.022405434720319677, 0.0}},
            {0.7, {0.95, 0.05}, {0.6644989248695462, 0.0445115117676599}},
            {1.0, {0.99, 0.001}, {1.0, 0.0}},
        };
        const auto& c     = cases[i];
        const auto cosT   = kernel::calcRefractCosine(Complex(c.cosI, 0.0), Complex(1.0, 0.0), Complex(c.n[0], c.n[1]));
        const auto wanted = Complex(c.expected[0], c.expected[1]);
        return rayx::detail::complex::abs(cosT - wanted) / rayx::detail::complex::abs(wanted);
    }
};

}  // namespace

class Component_Fresnel : public testing::TestWithParam<rayx::DeviceType> {};

/**
 *  At grazing incidence, the cosine of the refracted angle is a small difference of numbers close to 1. It must not lose
 *  digits there. Its imaginary part must have the sign for which the transmitted wave decays with depth.
 */
TEST_P(Component_Fresnel, RefractedCosineIsAccurateAtGrazingIncidence) {
    const auto errors = runOnDevice<double>(GetParam(), RefractErrorAt{}, NUM_REFRACT_CASES);
    for (int i = 0; i < NUM_REFRACT_CASES; ++i) EXPECT_LT(errors[i], 1e-14) << "case " << i;
}

INSTANTIATE_TEST_SUITE_P(, Component_Fresnel, testing::ValuesIn(backends()), backendName);
