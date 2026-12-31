#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "analytic/Optics.h"
#include "support/Backends.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;
using namespace rayx::test::analytic;

namespace {

constexpr double ENERGY = 10000;  // [eV]

/// for directions that depend on the wavelength: `wavelength` here and in rayx differ by 3e-10, the digits of h c
constexpr double WAVELENGTH_TOL = 1e-9;

/// Si(111) at 10 keV, its lattice planes rising along +z by `offsetAngle`
CrystalBehavior si111(const double offsetAngle) {
    return CrystalBehavior{
        .dSpacing2            = 0.62712,
        .unitCellVolume       = 0.16019,
        .offsetAngle          = offsetAngle,
        .structureFactorReF0  = 113.681,
        .structureFactorImF0  = 1.730,
        .structureFactorReFH  = 43.850,
        .structureFactorImFH  = -42.119,
        .structureFactorReFHC = 42.119,
        .structureFactorImFHC = 43.850,
    };
}

double braggAngle() { return std::asin(wavelength(ENERGY) * 1e6 / si111(0).dSpacing2); }

}  // namespace

class Analytic_Crystal : public testing::TestWithParam<DeviceType> {};

/**
 *  A crystal whose lattice planes make the angle alpha with its surface reflects at the lattice planes: a ray that meets them at
 *  the Bragg angle theta_B arrives at theta_B - alpha to the surface and leaves at theta_B + alpha. A ray from the other side,
 *  along -z, arrives at theta_B + alpha and leaves at theta_B - alpha. It is so reflected nearly completely: the centre of the
 *  rocking curve lies a few 10 urad above theta_B, by refraction, so the best of a few angles there is taken.
 */
TEST_P(Analytic_Crystal, AsymmetricCutReflectsAtTheLatticePlanes) {
    const double bragg = braggAngle();
    for (const double alpha : {0.0, 5 * PI / 180, -5 * PI / 180}) {
        for (const bool reversed : {false, true}) {
            SCOPED_TRACE("alpha " + std::to_string(alpha) + (reversed ? ", along -z" : ", along +z"));
            const double offset = reversed ? -alpha : alpha;
            double best         = 0;
            for (int step = 0; step <= 40; ++step) {
                const double excess = step * 5e-6;
                auto transform      = mirrorAt({0, 0, 1000}, bragg - offset + excess);
                if (reversed) transform[0] = -transform[0], transform[2] = -transform[2];
                const auto rays = trace(beamlineOf({pointSource(1, ENERGY), surface(transform, si111(alpha))}), GetParam());
                const auto hits = eventsAt(rays, 1);
                ASSERT_EQ(hits.size(), 1u);
                best = std::max(best, intensity(field(rays, hits[0])));

                // at an excess over theta_B the ray leaves by about as much below, times the ratio of the sines
                const auto d         = direction(rays, hits[0]);
                const double leaving = std::atan2(d.y, (reversed ? -1 : 1) * d.z);
                EXPECT_NEAR(leaving, bragg + offset, 3 * excess + WAVELENGTH_TOL);
                EXPECT_NEAR(d.x, 0.0, 1e-12);
            }
            EXPECT_GT(best, 0.9) << "the peak of the rocking curve";
        }
    }
}

/**
 *  For any direction, the surface conserves the wave vector's component along itself, up to that of the reciprocal lattice vector
 *  H = 2 pi / d (0, cos alpha, -sin alpha). And the field stays perpendicular to the ray, with an intensity of at most 1.
 */
TEST_P(Analytic_Crystal, WaveVectorAlongTheSurfaceChangesByTheLattice) {
    const double alpha = 0.1, bragg = braggAngle();
    auto source     = pointSource(2000, ENERGY);
    source.rayAngle = {UniformDistribution{0.0, 0.1}, UniformDistribution{0.0, 0.1}};
    // the transform is a rotation, so the direction in the crystal's frame is its transpose times the emitted one
    const auto transform = mirrorAt({0, 0, 1000}, bragg - alpha + 0.06);
    const auto toLocal   = glm::transpose(glm::dmat3(transform));
    const auto rays      = trace(beamlineOf({source, surface(transform, si111(alpha))}), GetParam());

    const auto emitted = emissionEventByPath(rays);
    const auto hits    = eventsAt(rays, 1);
    ASSERT_EQ(hits.size(), 2000u);
    const double latticeStep = 2 * wavelength(ENERGY) * 1e6 / si111(alpha).dSpacing2 * std::sin(alpha);
    for (const int i : hits) {
        const auto in  = toLocal * direction(rays, emitted.at(rays.pathId[i]));
        const auto out = direction(rays, i);
        ASSERT_NEAR(out.x, in.x, 1e-12);
        ASSERT_NEAR(out.z, in.z - latticeStep, WAVELENGTH_TOL);
        ASSERT_GT(out.y, 0.0);
        ASSERT_NEAR(glm::length(out), 1.0, 1e-12);
        const auto e = field(rays, i);
        ASSERT_NEAR(std::abs(e[0] * out.x + e[1] * out.y + e[2] * out.z), 0.0, 1e-12);
        ASSERT_LE(intensity(e), 1.0 + 1e-9);
    }
}

INSTANTIATE_TEST_SUITE_P(, Analytic_Crystal, testing::ValuesIn(backends()), backendName);
