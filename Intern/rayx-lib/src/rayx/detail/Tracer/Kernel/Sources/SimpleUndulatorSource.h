/**
 *  @file
 *  @brief Generating rays from a simple undulator source: gaussian position and angles, with the sizes derived from
 *  the electron beam and the undulator's own radiation.
 */

#pragma once

#include <alpaka/core/Common.hpp>
#include <cmath>
#include <glm/glm.hpp>
#include <utility>

#include "rayx/detail/Tracer/Kernel/Constants.h"
#include "rayx/detail/Tracer/Kernel/ElectricField.h"
#include "rayx/detail/Tracer/Kernel/EventType.h"
#include "rayx/detail/Tracer/Kernel/Ray.h"
#include "rayx/detail/Tracer/Kernel/Rng.h"
#include "rayx/detail/Tracer/Kernel/Sources/Bits.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"
#include "rayx/detail/Tracer/model_core.h"

namespace rayx::detail::kernel {

/// the ray with index `rayPathIndex` of an undulator source, emitted by the object `objectId`
ALPAKA_FN_ACC Ray genRay(int rayPathIndex, int objectId, const model_core::SimpleUndulatorSource& __restrict source, Rng& __restrict rng);

/// the undulator source as the kernel needs it: the sizes of its position and angle distributions, derived on the host
model_core::SimpleUndulatorSource toCoreSimpleUndulatorSource(const model_ir::SimpleUndulatorSource& source);

//////////////////////////////////////////////////////////////
// implementation
//////////////////////////////////////////////////////////////

/// the size of the undulator's own radiation [um], for a photon wavelength [nm] and an undulator length [m]
inline double undulatorSigma(const model_ir::UndulatorSigmaType sigmaType, const double photonWaveLength, const double undulatorLength) {
    switch (sigmaType) {
        case model_ir::UndulatorSigmaType::Standard:
            return std::sqrt(2 * photonWaveLength / 1000 * undulatorLength * 1000000) / (2 * PI);
        case model_ir::UndulatorSigmaType::Accurate:
            return 3.0 / (4 * PI) * std::sqrt(photonWaveLength / 1000 * undulatorLength * 1000000);
    }
    return 0.0;
}

/// the divergence of the undulator's own radiation [urad], for a photon wavelength [nm] and an undulator length [m]
inline double undulatorSigmaS(const model_ir::UndulatorSigmaType sigmaType, const double photonWaveLength, const double undulatorLength) {
    switch (sigmaType) {
        case model_ir::UndulatorSigmaType::Standard:
            return std::sqrt(photonWaveLength * 1000 / (2 * undulatorLength));
        case model_ir::UndulatorSigmaType::Accurate:
            return 0.53 * std::sqrt(photonWaveLength * 1000 / undulatorLength);
    }
    return 0.0;
}

/// the electron beam's size or divergence and the radiation's, added in quadrature
inline double quadratureSum(const double electron, const double radiation) { return std::sqrt(electron * electron + radiation * radiation); }

inline model_core::SimpleUndulatorSource toCoreSimpleUndulatorSource(const model_ir::SimpleUndulatorSource& source) {
    // a field added to the ir does not compile until it is looked at here, see model_ir_to_core.h
    const auto& [globalTransform, numRays, undulatorSigmaType, undulatorLength, electronSigmaX, electronSigmaXs, electronSigmaY, electronSigmaYs,
                 depth, photonEnergy, polarization] = source;

    const auto photonWaveLength = energyToWaveLength(photonEnergy);
    const auto sigma            = undulatorSigma(undulatorSigmaType, photonWaveLength, undulatorLength);
    const auto sigmaS           = undulatorSigmaS(undulatorSigmaType, photonWaveLength, undulatorLength);

    return model_core::SimpleUndulatorSource{
        .width                = quadratureSum(electronSigmaX, sigma) / 1000,  // um -> mm
        .height               = quadratureSum(electronSigmaY, sigma) / 1000,  // um -> mm
        .depth                = depth,
        .horizontalDivergence = quadratureSum(electronSigmaXs, sigmaS) / 1e6,  // urad -> rad
        .verticalDivergence   = quadratureSum(electronSigmaYs, sigmaS) / 1e6,  // urad -> rad
        .photonEnergy         = photonEnergy,
        .polarization         = polarization,
    };
}

ALPAKA_FN_ACC inline Ray genRay(const int rayPathIndex, const int objectId, const model_core::SimpleUndulatorSource& __restrict source,
                                Rng& __restrict rng) {
    // NOTE: changing call order breaks rng determinism
    const auto x   = rng.nextDoubleNormal(0.0, source.width);
    const auto y   = rng.nextDoubleNormal(0.0, source.height);
    const auto z   = rng.nextDouble(-0.5, 0.5) * source.depth;
    const auto phi = rng.nextDoubleNormal(0.0, source.horizontalDivergence);
    const auto psi = rng.nextDoubleNormal(0.0, source.verticalDivergence);

    const auto pos   = glm::dvec3(x, y, z);
    const auto frame = frameFromAngles(phi, psi);
    const auto dir   = frame[2];
    const auto pol   = localToGlobalElectricField(LocalElectricField(source.polarization[0], source.polarization[1]), frame);
    return Ray{pos,      dir,      source.photonEnergy, 0.0, pol, std::move(rng), rayPathIndex, SOURCE_PATH_EVENT_ID, 0,
               objectId, objectId, EventType::Emitted};
}

}  // namespace rayx::detail::kernel
