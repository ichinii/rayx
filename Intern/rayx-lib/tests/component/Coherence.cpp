#include <gtest/gtest.h>

#include <array>
#include <optional>

#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;

/**
 *  A source is coherent if all its rays belong to one point or plane wave of one energy. The rays start with the same phase, so
 *  the origins of a plane wave must lie on a wavefront, a plane perpendicular to the direction
 *  (cos psi sin phi, -sin psi, cos psi cos phi).
 */
TEST(Component_Coherence, PointSource) {
    const auto spread   = UniformDistribution{0.0, 1.0};
    const auto coherent = [](const std::array<Distribution, 3>& origin, const std::array<Distribution, 2>& angle,
                             const Distribution& energy = 100.0) {
        auto source      = pointSource(10);
        source.rayOrigin = origin;
        source.rayAngle  = angle;
        source.rayEnergy = energy;
        return source.isCoherent();
    };

    EXPECT_TRUE(coherent({0.0, 0.0, 0.0}, {spread, spread})) << "a point wave";
    EXPECT_TRUE(coherent({1.0, 2.0, 3.0}, {0.1, 0.2})) << "a single ray";
    EXPECT_TRUE(coherent({spread, spread, 0.0}, {0.0, 0.0})) << "a plane wave along z";
    EXPECT_FALSE(coherent({spread, spread, 0.0}, {1e-3, 0.0})) << "tilted along x";
    EXPECT_FALSE(coherent({spread, spread, 0.0}, {0.0, 1e-3})) << "tilted along y";
    EXPECT_TRUE(coherent({0.0, spread, 0.0}, {1e-3, 0.0})) << "spread along y only, tilted across it";
    EXPECT_TRUE(coherent({spread, 0.0, 0.0}, {0.0, 1e-3})) << "spread along x only, tilted across it";
    EXPECT_FALSE(coherent({spread, spread, 0.0}, {spread, 0.0})) << "directions differ";
    EXPECT_FALSE(coherent({0.0, 0.0, spread}, {0.0, 0.0})) << "depths differ";
    EXPECT_FALSE(coherent({0.0, 0.0, 0.0}, {spread, spread}, UniformDistribution{100.0, 1.0})) << "energies differ";

    EXPECT_TRUE(coherent({UniformDistribution{0.0, 0.0}, GaussianDistribution{0.0, 0.0}, 0.0}, {spread, spread})) << "distributions of one value";
    EXPECT_FALSE(coherent({spread, spread, 0.0}, {UniformDistribution{1e-3, 0.0}, 0.0})) << "tilted by a distribution of one value";
}

TEST(Component_Coherence, ProductSource) {
    const auto spread   = LinSpaceDistribution{.couplingId = std::nullopt, .from = -1.0, .to = 1.0, .numSamples = 3};
    const auto coherent = [](const std::array<ProductDistribution, 3>& origin, const std::array<ProductDistribution, 2>& angle) {
        ProductSource source{};
        source.globalTransform       = glm::dmat4(1.0);
        source.numRaysPerCombination = 1;
        source.rayOrigin             = origin;
        source.rayAngle              = angle;
        source.rayEnergy             = 100.0;
        source.polarization          = horizontalPolarization();
        return source.isCoherent();
    };
    EXPECT_TRUE(coherent({0.0, 0.0, 0.0}, {spread, spread}));
    EXPECT_TRUE(coherent({spread, spread, 0.0}, {0.0, 0.0}));
    EXPECT_FALSE(coherent({spread, spread, 0.0}, {1e-3, 0.0}));
    EXPECT_FALSE(coherent({spread, spread, 0.0}, {LinSpaceDistribution{.couplingId = std::nullopt, .from = 1e-3, .to = 1.0, .numSamples = 1}, 0.0}));
}
