/**
 *  @file
 *  @brief Generating rays from a dipole (bending magnet) source: positions on the bending arc, energies after the
 *  Schwinger spectrum, and vertical angles and polarization after the synchrotron radiation's angular distribution.
 */

#pragma once

#include <algorithm>
#include <alpaka/core/Common.hpp>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <utility>

#include "rayx/detail/Tracer/Kernel/Constants.h"
#include "rayx/detail/Tracer/Kernel/ElectricField.h"
#include "rayx/detail/Tracer/Kernel/EventType.h"
#include "rayx/detail/Tracer/Kernel/Ray.h"
#include "rayx/detail/Tracer/Kernel/Rng.h"
#include "rayx/detail/Tracer/Kernel/Sources/Bits.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

/// the ray with index `rayPathIndex` of a dipole source, emitted by the object `objectId`
ALPAKA_FN_ACC Ray genRay(int rayPathIndex, int objectId, const model_core::DipoleSource& __restrict source, Rng& __restrict rng);

/// the dipole source as the kernel needs it: its parameters, plus the bounds its rejection sampling needs, derived on the host
model_core::DipoleSource toCoreDipoleSource(const model_ir::DipoleSource& source);

/// the standard deviation of the vertical angles that the source emits at its photon energy [rad]
double verticalSpread(const model_ir::DipoleSource& source);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

struct PsiAndStokes {
    Stokes stokes;
    double psi;
};

// the universal function G0(y) of the Schwinger spectrum, as ln(y) and ln(G0(y)) for interpolation. H. Winick,
// S. Doniach, Synchrotron Radiation Research, p. 23f
// TODO: the tables are local arrays, so that host and device can both read them; on the device they may be built in
// local memory on every call. Constant memory would be faster, but needs a separate copy for the host.
inline constexpr int SCHWINGER_TABLE_SIZE = 59;

ALPAKA_FN_ACC inline double schwingerLogX(const int i) {
    constexpr double table[SCHWINGER_TABLE_SIZE] = {
        -9.210340371976182,   -6.907755278982137,   -6.214608098422191,
        -5.521460917862246,   -5.115995809754082,   -4.8283137373023015,
        -4.605170185988091,   -3.912023005428146,   -3.506557897319982,
        -3.2188758248682006,  -2.995732273553991,   -2.8134107167600364,
        -2.659260036932778,   -2.5257286443082556,  -2.4079456086518722,
        -2.3025850929940455,  -1.8971199848858813,  -1.6094379124341003,
        -1.3862943611198906,  -1.2039728043259361,  -1.0498221244986778,
        -0.916290731874155,   -0.7985076962177716,  -0.6931471805599453,
        -0.5978370007556204,  -0.5108256237659907,  -0.4307829160924542,
        -0.35667494393873245, -0.2876820724517809,  -0.2231435513142097,
        -0.16251892949777494, -0.10536051565782628, 0,
        0.22314355131420976,  0.4054651081081644,   0.5596157879354227,
        0.6931471805599453,   0.8109302162163288,   0.9162907318741551,
        1.0116009116784799,   1.0986122886681098,   1.1786549963416462,
        1.252762968495368,    1.3217558399823195,   1.3862943611198906,
        1.4469189829363254,   1.5040773967762742,   1.55814461804655,
        1.6094379124341003,   1.7047480922384253,   1.791759469228055,
        1.8718021769015913,   1.9459101490553132,   2.0149030205422647,
        2.0794415416798357,   2.1400661634962708,   2.1972245773362196,
        2.2512917986064953,   2.302585092994046,
    };
    return table[i];
}

ALPAKA_FN_ACC inline double schwingerLogY(const int i) {
    constexpr double table[SCHWINGER_TABLE_SIZE] = {
        -2.3299562897901778,  -1.5436501718960973,  -1.3197578373196464,  -1.0967340536563375,  -0.968268470966868,   -0.8786096649064665,
        -0.8096809968158968,  -0.6029409126737963,  -0.48857501483117105, -0.4112819934297291,  -0.3545343794396214,  -0.31033676301658714,
        -0.2750949569463094,  -0.2456959557847213,  -0.22133269191024715, -0.2006484734868388,  -0.1337599901795244,  -0.10158985576163317,
        -0.08801187732321335, -0.08588473915716963, -0.09162198954731303, -0.10314075891951337, -0.11895246917729328, -0.13811330212963427,
        -0.1602274393208889,  -0.1844037229982793,  -0.21084449572719277, -0.23800341422123386, -0.2678794451556012,  -0.2978670975101462,
        -0.329164006906722,   -0.36154392105023625, -0.42863138614000396, -0.6071988684235804,  -0.797175250983993,   -0.9948605664247034,
        -1.198653642848336,   -1.4063950328268935,  -1.618730959345693,   -1.8338166012166428,  -2.0512040002685965,  -2.2712075573017905,
        -2.492898499717553,   -2.7158303884211725,  -2.9404867993280126,  -3.1667875340740523,  -3.3939884287164857,  -3.6222119508679222,
        -3.851398383611711,   -4.312649836896061,   -4.776670504150463,   -5.242854277848891,   -5.6871023644050025,  -6.18201990882904,
        -6.654043726101509,   -7.12800925913115,    -7.603165017196341,   -8.07929316216491,    -8.556974061428082,
    };
    return table[i];
}

/// ln(G0) at `logY` = ln(y), by quadratic interpolation through three neighbouring table entries
ALPAKA_FN_ACC inline double schwingerInterpolation(const double logY) {
    int x0Position = 0;
    while (x0Position < SCHWINGER_TABLE_SIZE && logY >= schwingerLogX(x0Position)) ++x0Position;
    // keep the three entries inside the table; beyond its ends this extrapolates from the outermost three
    x0Position = glm::clamp(x0Position, 1, SCHWINGER_TABLE_SIZE - 2);

    const double dx0 = logY - schwingerLogX(x0Position - 1);
    const double dx1 = logY - schwingerLogX(x0Position);
    const double dx2 = logY - schwingerLogX(x0Position + 1);

    const double functionOne = (dx0 * schwingerLogY(x0Position) - dx1 * schwingerLogY(x0Position - 1)) / (dx0 - dx1);
    const double functionTwo = (dx0 * schwingerLogY(x0Position + 1) - dx2 * schwingerLogY(x0Position - 1)) / (dx0 - dx2);
    return (dx1 * functionTwo - dx2 * functionOne) / (dx1 - dx2);
}

/// the flux at `energy` [eV], after the Schwinger spectrum. H. Wiedemann, Synchrotron Radiation, p. 259 (D.21)
ALPAKA_FN_ACC inline double schwinger(const double energy, const double gamma, const double criticalEnergy) {
    const double preFactor = FACTOR_SCHWINGER_RAY * 1.e-3;

    const double y0 = energy / criticalEnergy / 1000;  // critical energy in keV
    double g0       = 0.0;
    if (y0 > 0) {
        // beyond the table the first terms of G0's series at 0 and at infinity, within 0.2 % of it. The first series starts
        // at the table's second entry already: the entry at 1e-4 is 2 % too small
        if (y0 < 1.e-3)
            g0 = 2.1495282 * glm::pow(y0, 1.0 / 3.0) - PI / glm::sqrt(3.0) * y0;
        else if (y0 > 10)
            g0 = glm::sqrt(PI / 2 * y0) * glm::exp(-y0) * (1 + 55.0 / 72.0 / y0 - 10151.0 / 10368.0 / (y0 * y0));
        else
            g0 = glm::exp(schwingerInterpolation(glm::log(y0)));
    }
    return preFactor * gamma * g0;
}

/// the modified Bessel function K_nu(zeta), by integrating its integral representation
ALPAKA_FN_ACC inline double dipoleBessel(const double nu, const double zeta) {
    const double h = 0.1;
    double result  = h / 2.0 * glm::exp(-zeta);
    double c1      = 1;
    double c2      = 0;
    for (int i = 1; c1 > c2; i++) {
        const double cosh1 = (glm::exp(h * i) + glm::exp(-h * i)) / 2.0;
        const double cosh2 = (glm::exp(h * i * nu) + glm::exp(-h * i * nu)) / 2.0;
        c1                 = h * glm::exp(-zeta * cosh1) * cosh2;

        if ((zeta * cosh1) > 225) return result;
        result = result + c1;
        c2     = result / 1e6;
    }
    return result;
}

/// the Stokes vector of the synchrotron radiation at `energy` [eV], summed over the vertical angles [mrad] psi1 to psi2
ALPAKA_FN_ACC inline Stokes synchrotronStokes(const double energy, const double psi1, const double psi2, const double electronEnergy,
                                              const double criticalEnergy, const model_core::ElectronEnergyOrientation electronEnergyOrientation) {
    const double fak = 3453345200000000.0;  // the distribution factor

    const double gamma = glm::abs(electronEnergy) * FACTOR_ELECTRON_ENERGY_SC;
    const double y0    = energy / criticalEnergy / 1000.0;
    const double xnue1 = 1.0 / 3.0;
    const double xnue2 = 2.0 / 3.0;

    double dpsi = (psi2 - psi1) / 101.0;
    double psi  = psi1 + dpsi / 2.0;
    if (dpsi < 0.001) dpsi = 0.001;

    Stokes stokes = Stokes(0.0);
    while (psi <= psi2) {
        const double sign1 = (electronEnergyOrientation == model_core::ElectronEnergyOrientation::Clockwise ? PI : -PI) / 2;
        const double sign2 = psi >= 0.0 ? 1.0 : -1.0;
        const double phase = -(sign1 * sign2);
        const double x     = gamma * psi * 0.001;
        const double zeta  = glm::pow(1.0 + x * x, 3.0 / 2.0) * 0.5 * y0;
        const double xkn2  = dipoleBessel(xnue2, zeta);
        const double xkn1  = dipoleBessel(xnue1, zeta);
        const double xint  = fak * gamma * gamma * y0 * y0 * glm::pow(1.0 + x * x, 2.0);
        const double xintp = xint * xkn2 * xkn2 * dpsi * 1e-6;
        const double xints = xint * (x * x / (1.0 + x * x) * xkn1 * xkn1) * dpsi * 1e-6;

        stokes[0] += xintp - xints;
        stokes[1] += 2.0 * glm::sqrt(xintp * xints) * glm::sin(phase);
        stokes[2] += xintp;
        stokes[3] += xints;
        psi += dpsi;
    }
    return stokes;
}

/// the Stokes vector of the radiation of a single electron at vertical angle `psi` [mrad] to its direction
ALPAKA_FN_ACC inline Stokes radiationStokes(const double psi, const double energy, const double electronEnergy, const double criticalEnergy,
                                            const model_core::ElectronEnergyOrientation electronEnergyOrientation) {
    const Stokes s = synchrotronStokes(energy, psi, psi, electronEnergy, criticalEnergy, electronEnergyOrientation);

    // I, Q, U, V from the parallel and perpendicular components. The sum computes V with the opposite sign to the
    // textbook convention that stokesToLocalElectricField uses, hence the minus
    return Stokes(s[2] + s[3], s[0], 0.0, -s[1]);
}

/// a measure of the vertical divergence [mrad] of the radiation at `energy` [eV] of a single electron: 2 to 4 of its standard deviations
ALPAKA_FN_ACC inline double verticalDivergence(const double energy, const double gamma, const double criticalEnergy) {
    constexpr double factorOmega = 3 * FINE_STRUCTURE_CONSTANT /
                                   (4.0 * PI * PI * ELEMENTARY_CHARGE * (SPEED_OF_LIGHT * SPEED_OF_LIGHT * ELECTRON_MASS / (ELECTRON_VOLT * 1.0e9)) *
                                    (SPEED_OF_LIGHT * SPEED_OF_LIGHT * ELECTRON_MASS / (ELECTRON_VOLT * 1.0e9)));

    if (gamma == 0.0 || criticalEnergy == 0.0) return 0;
    return factorOmega * 1.e-18 * 0.1 / gamma * glm::pow(criticalEnergy * 1000.0 / energy, 0.43);
}

/// the angles of the radiation are drawn within this many vertical divergences
inline constexpr double MAX_VERTICAL_DIVERGENCES = 3;

/**
 *  the largest intensity over the vertical angles and photon energies that samplePsiAndStokes draws, which it rejects
 *  against: a smaller bound would flatten the peak of the angular distribution. It is searched on a grid over all of
 *  them, because the intensity is largest off axis at low energies. Angles of either sign have the same intensity.
 */
inline double maxIntensity(const double photonEnergy, const double energySpread, const double gamma, const double electronEnergy,
                           const double criticalEnergy, const model_core::ElectronEnergyOrientation electronEnergyOrientation) {
    constexpr int numEnergies = 50;
    constexpr int numAngles   = 100;

    const double emin = std::max(photonEnergy - energySpread / 2, 0.0);
    const double emax = photonEnergy + energySpread / 2;

    double result = 0.0;
    for (int i = 0; i <= (emax > emin ? numEnergies : 0); ++i) {
        const double energy = emin + (emax - emin) * i / numEnergies;
        if (energy <= 0.0) continue;
        for (int j = 0; j <= numAngles; ++j) {
            const double psi    = MAX_VERTICAL_DIVERGENCES * verticalDivergence(energy, gamma, criticalEnergy) * j / numAngles;
            const Stokes stokes = synchrotronStokes(energy, psi, psi, electronEnergy, criticalEnergy, electronEnergyOrientation);
            result              = std::max(result, stokes[2] + stokes[3]);
        }
    }
    return result;
}

/// the largest flux within the energy spread around `photonEnergy`
inline double maxFlux(const double photonEnergy, const double energySpread, const double criticalEnergy, const double gamma) {
    const double maxFluxEnergy = 285.81224786 * criticalEnergy;  // TODO: where does this number come from?
    const double emax          = photonEnergy + energySpread / 2;
    const double emin          = photonEnergy - energySpread / 2;

    if (emax < maxFluxEnergy) return schwinger(emax, gamma, criticalEnergy);
    if (emin > maxFluxEnergy) return schwinger(emin, gamma, criticalEnergy);
    return schwinger(maxFluxEnergy, gamma, criticalEnergy);
}

/// x, y, z on the bending arc at horizontal angle `phi`, with a gaussian offset across it [mm]
ALPAKA_FN_ACC inline glm::dvec3 positionOnArc(const model_core::DipoleSource& __restrict source, const double phi, Rng& __restrict rng) {
    // gaussians cut at 4.5 standard deviations
    const double x1 = rng.nextDoubleNormal(0.0, source.width, -4.5 * source.width, 4.5 * source.width);
    const double y  = rng.nextDoubleNormal(0.0, source.height, -4.5 * source.height, 4.5 * source.height);

    const double sign          = source.electronEnergyOrientation == model_core::ElectronEnergyOrientation::Clockwise ? -1.0 : 1.0;
    const double bendingRadius = source.bendingRadius * 1000;  // m -> mm
    const double x             = sign * (x1 * glm::cos(phi) + bendingRadius * (1 - glm::cos(phi)));
    const double z             = sign * (bendingRadius - x1) * glm::sin(phi);
    return glm::dvec3(x, y, z);
}

/// a photon energy after the Schwinger spectrum within the energy spread, by rejection against maxFlux
ALPAKA_FN_ACC inline double sampleEnergy(const model_core::DipoleSource& __restrict source, Rng& __restrict rng) {
    double energy, flux;
    do {
        energy = source.photonEnergy + (rng.nextDouble() - 0.5) * source.energySpread;
        flux   = schwinger(energy, source.gamma, source.criticalEnergy);
    } while (flux / source.maxFlux - rng.nextDouble() < 0);
    return energy;
}

/**
 *  a vertical angle [rad] and its Stokes vector, of intensity 1: the angle of the radiation to the electron that emits it, after the
 *  radiation's angular distribution at `energy` by rejection against maxIntensity, plus the electron's own angle
 */
ALPAKA_FN_ACC inline PsiAndStokes samplePsiAndStokes(const model_core::DipoleSource& __restrict source, const double energy, Rng& __restrict rng) {
    // the angle to the electron's direction
    const double maxPsi = MAX_VERTICAL_DIVERGENCES * verticalDivergence(energy, source.gamma, source.criticalEnergy);
    PsiAndStokes result;
    do {
        result.psi    = (2 * rng.nextDouble() - 1) * maxPsi;
        result.stokes = radiationStokes(result.psi, energy, source.electronEnergy, source.criticalEnergy, source.electronEnergyOrientation);
    } while (result.stokes[0] / source.maxIntensity < rng.nextDouble());

    // the electron's direction, a gaussian cut at 4.5 standard deviations as the beam's size [urad]
    const double sigma       = source.verticalElectronBeamDivergence;
    const double electronPsi = rng.nextDoubleNormal(0.0, sigma, -4.5 * sigma, 4.5 * sigma);

    result.psi = result.psi * 1e-3 + electronPsi * 1e-6;  // mrad, urad -> rad
    // the density of the rays follows the radiation's intensity, so every ray carries the same one
    result.stokes /= result.stokes[0];
    return result;
}

inline model_core::DipoleSource toCoreDipoleSource(const model_ir::DipoleSource& source) {
    // a field added to the ir does not compile until it is looked at here, see model_ir_to_core.h
    const auto& [globalTransform, numRays, bendingRadius, electronEnergyOrientation, width, height, electronEnergy, criticalEnergy, photonEnergy,
                 verticalElectronBeamDivergence, energySpread, horizontalDivergence] = source;

    const double factorElectronEnergy = ELECTRON_VOLT * 1.0e9 / (ELECTRON_MASS * std::pow(SPEED_OF_LIGHT, 2));

    auto core = model_core::DipoleSource{
        .bendingRadius                  = bendingRadius,
        .electronEnergyOrientation      = electronEnergyOrientation,
        .width                          = width,
        .height                         = height,
        .electronEnergy                 = electronEnergy,
        .criticalEnergy                 = criticalEnergy,
        .photonEnergy                   = photonEnergy,
        .verticalElectronBeamDivergence = verticalElectronBeamDivergence,
        .energySpread                   = energySpread,
        .horizontalDivergence           = horizontalDivergence,
        .gamma                          = std::fabs(electronEnergy) * factorElectronEnergy,
        .maxFlux                        = 0.0,
        .maxIntensity                   = 0.0,
    };
    core.maxIntensity = maxIntensity(photonEnergy, energySpread, core.gamma, electronEnergy, criticalEnergy, electronEnergyOrientation);
    core.maxFlux      = maxFlux(photonEnergy, energySpread, criticalEnergy, core.gamma);
    return core;
}

inline double verticalSpread(const model_ir::DipoleSource& source) {
    // the angles that samplePsiAndStokes draws, by their density
    const auto core     = toCoreDipoleSource(source);
    const double maxPsi = MAX_VERTICAL_DIVERGENCES * verticalDivergence(source.photonEnergy, core.gamma, source.criticalEnergy);
    double total = 0, squares = 0;
    for (int i = 0; i <= 500; ++i) {
        const double psi = maxPsi * i / 500;
        const double intensity =
            radiationStokes(psi, source.photonEnergy, core.electronEnergy, core.criticalEnergy, core.electronEnergyOrientation)[0];
        total += intensity;
        squares += intensity * psi * psi;
    }
    return std::hypot(std::sqrt(squares / total) * 1e-3, source.verticalElectronBeamDivergence * 1e-6);  // mrad, urad -> rad
}

ALPAKA_FN_ACC inline Ray genRay(const int rayPathIndex, const int objectId, const model_core::DipoleSource& __restrict source, Rng& __restrict rng) {
    // NOTE: changing call order breaks rng determinism
    const auto phi          = (rng.nextDouble() - 0.5) * source.horizontalDivergence;
    const auto pos          = positionOnArc(source, phi, rng);
    const auto energy       = sampleEnergy(source, rng);
    const auto psiAndStokes = samplePsiAndStokes(source, energy, rng);

    const auto frame = frameFromAngles(phi, psiAndStokes.psi);
    const auto dir   = frame[2];
    const auto field = localToGlobalElectricField(stokesToLocalElectricField(psiAndStokes.stokes), frame);
    return Ray{pos, dir, energy, 0.0, field, std::move(rng), rayPathIndex, SOURCE_PATH_EVENT_ID, 0, objectId, objectId, EventType::Emitted};
}

}  // namespace rayx::detail::kernel
