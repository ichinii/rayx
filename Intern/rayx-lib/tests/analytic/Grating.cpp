#include <gtest/gtest.h>

#include <cmath>
#include <map>
#include <vector>

#include "analytic/Optics.h"
#include "support/Backends.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;
using namespace rayx::test::analytic;

namespace {

constexpr double ALPHA        = 0.2;    ///< grazing angle of incidence [rad]
constexpr double LINE_DENSITY = 600.0;  ///< lines per mm

const std::vector<double> ENERGIES = {100.0, 200.0, 400.0, 800.0};

/// one ray per energy onto a flat plane grating at grazing angle ALPHA, diffracting into order m
Rays traceGrating(const int m, const DeviceType device) {
    // the rays leave the origin downwards at psi = ALPHA and meet a horizontal grating below, at grazing angle ALPHA
    const auto source  = productSource({0.0}, {ALPHA}, ENERGIES, horizontalPolarization());
    const auto grating = surface(horizontalAt({0, -10, 0}), GratingBehavior{.diffractionOrder = m, .lineDensity = LINE_DENSITY, .vls = {}});
    return trace(beamlineOf({source, grating}), device);
}

}  // namespace

class Analytic_Grating : public testing::TestWithParam<DeviceType> {};

/**
 *  The grating equation for a plane grating with straight grooves across the beam (along local x), in grazing angles:
 *  cos(beta) = cos(alpha) + s m N lambda, N the line density and s = +1 or -1 a sign convention for the order. It is
 *  the conservation of the wave vector along the surface up to m grating vectors: k cos beta = k cos alpha + s m 2 pi N.
 *
 *  For orders +-1 and +-2 at 100 to 800 eV (N lambda = 0.0074 at 100 eV) the outgoing direction in the grating's frame
 *  is (0, sin beta, cos beta): it must stay in the plane of incidence, leave the surface, and satisfy the equation with
 *  one sign s for every order and energy. The geometry is exact, so the tolerance is the arithmetic: 1e-9 on
 *  (cos beta - cos alpha) / (m N lambda), about 1e-11 on cos beta.
 */
TEST_P(Analytic_Grating, DiffractionFollowsTheGratingEquation) {
    double sign = 0;
    for (const int m : {1, -1, 2, -2}) {
        const auto rays = traceGrating(m, GetParam());
        const auto hits = eventsAt(rays, 1);
        ASSERT_EQ(hits.size(), ENERGIES.size()) << "order " << m;

        for (const int i : hits) {
            const auto d          = direction(rays, i);
            const double lambda   = wavelength(rays.energy[i]);
            const double observed = (d.z - std::cos(ALPHA)) / (m * LINE_DENSITY * lambda);
            EXPECT_NEAR(d.x, 0.0, 1e-12) << "order " << m << " at " << rays.energy[i] << " eV leaves the plane of incidence";
            EXPECT_GT(d.y, 0.0) << "order " << m << " at " << rays.energy[i] << " eV goes into the grating";
            EXPECT_NEAR(std::abs(observed), 1.0, 1e-9) << "order " << m << " at " << rays.energy[i] << " eV: cos beta = " << d.z;
            if (sign == 0) sign = observed > 0 ? 1 : -1;
            EXPECT_NEAR(observed, sign, 1e-9) << "order " << m << " at " << rays.energy[i] << " eV has the other sign convention";
        }
    }
}

/**
 *  Order 0 of a grating is specular reflection at any energy: with m = 0 the grating equation gives beta = alpha, and
 *  the outgoing direction in the grating's frame is (0, sin alpha, cos alpha) to the precision of the arithmetic.
 */
TEST_P(Analytic_Grating, ZerothOrderIsSpecular) {
    const auto rays = traceGrating(0, GetParam());
    const auto hits = eventsAt(rays, 1);
    ASSERT_EQ(hits.size(), ENERGIES.size());
    for (const int i : hits) {
        const auto d = direction(rays, i);
        EXPECT_NEAR(d.x, 0.0, 1e-12);
        EXPECT_NEAR(d.y, std::sin(ALPHA), 1e-12) << "at " << rays.energy[i] << " eV";
        EXPECT_NEAR(d.z, std::cos(ALPHA), 1e-12) << "at " << rays.energy[i] << " eV";
    }
}

/**
 *  The lines of a zone plate are fixed by its design, for the design order. So another order m changes the direction's component
 *  along the surface by m times as much as order 1 at every point, and only the design order goes from the design's source
 *  point to its image point: along (0, sin beta, cos beta) at the origin, if designed for the energy of the ray.
 */
TEST_P(Analytic_Grating, ZonePlateLinesAreThoseOfTheDesignOrder) {
    const double alpha = 0.1, beta = 0.12, arm = 1000, energy = 100;
    const int designOrder = -1;
    const auto changesOf  = [&](const int m) {
        const RzpBehavior plate{.imageType                         = 0,
                                 .rzpType                           = 0,
                                 .derivationMethod                  = 0,
                                 .designDiffractionOrder            = designOrder,
                                 .diffractionOrder                  = m,
                                 .additionalOrder                   = 0,
                                 .designWavelength                  = wavelength(energy) * 1e6,
                                 .fresnelZOffset                    = 0,
                                 .designSagittalEntranceArmLength   = arm,
                                 .designSagittalExitArmLength       = arm,
                                 .designMeridionalEntranceArmLength = arm,
                                 .designMeridionalExitArmLength     = arm,
                                 .designAlphaAngle                  = alpha,
                                 .designBetaAngle                   = beta};
        // the chief ray, and two beside it
        const auto source = productSource({-1e-3, 0.0, 1e-3}, {0.0}, {energy}, horizontalPolarization());
        const auto at     = mirrorAt({0, 0, arm}, alpha);
        const auto rays   = trace(beamlineOf({source, surface(at, plate)}), GetParam());
        const auto emit   = emissionEventByPath(rays);
        std::map<int, glm::dvec3> changes;
        for (const int i : eventsAt(rays, 1)) {
            EXPECT_EQ(rays.eventType[i], EventType::HitElement);
            changes[rays.pathId[i]] = direction(rays, i) - glm::transpose(glm::dmat3(at)) * direction(rays, emit.at(rays.pathId[i]));
        }
        return changes;
    };

    const auto design = changesOf(designOrder);
    ASSERT_EQ(design.size(), 3u);
    EXPECT_NEAR(design.at(1).z, std::cos(beta) - std::cos(alpha), 1e-9) << "the chief ray leaves at the design's angle";
    for (const int m : {-2, 0, 1, 2}) {
        const auto changes = changesOf(m);
        ASSERT_EQ(changes.size(), 3u) << "order " << m;
        for (const auto& [id, change] : changes) {
            EXPECT_NEAR(change.x, design.at(id).x * m / designOrder, 1e-12) << "order " << m << ", ray " << id;
            EXPECT_NEAR(change.z, design.at(id).z * m / designOrder, 1e-12) << "order " << m << ", ray " << id;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(, Analytic_Grating, testing::ValuesIn(backends()), backendName);
