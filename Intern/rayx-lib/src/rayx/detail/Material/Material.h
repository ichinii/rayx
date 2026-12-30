#pragma once

#include <complex>
#include <string>
#include <variant>

namespace rayx {

/// a material by what it is made of. Its refractive index follows from the scattering factors of its elements in Data/nff
struct ChemicalMaterial {
    using Formula = std::string;  ///< a chemical formula
    using Density = double;       ///< a density in g/cm^3

    Formula formula;  ///< e.g. "Au" or "Al2O3". element symbols as in the periodic table: "Au", not "AU"
    Density density;  ///< g/cm^3 of the material, must be positive

    bool operator==(const ChemicalMaterial&) const = default;
};

/// a material by its refractive index, the same at every photon energy
struct ConstantRefractiveIndex {
    std::complex<double> refractiveIndex;  ///< n + ik; not 0, k >= 0 absorbs

    bool operator==(const ConstantRefractiveIndex&) const = default;
};

/// what mirrors, foils and coatings are made of. Materials.h has the common ones
using Material = std::variant<ChemicalMaterial, ConstantRefractiveIndex>;

}  // namespace rayx
