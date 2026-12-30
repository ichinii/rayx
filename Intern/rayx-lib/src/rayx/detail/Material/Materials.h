#pragma once

#include "rayx/detail/Material/Material.h"

namespace rayx {

/**
 *  The materials a beamline is actually built from: a chemical formula, and the density to
 *  synthesize it at. This is the one place in rayx where a
 *  density becomes a concrete number, so that a call site can say `materials::bulk::Sapphire`
 *  instead of repeating 3.98 and hoping it is right.
 *
 *  Every entry names a formula *and the route it was made by*, because that is the pair that fixes
 *  a density. Hence two flavours of the same formula, which are not the same material to a photon:
 *
 *  - `bulk`: the solid piece -- a substrate, a crystal, a filter foil, a window.
 *  - `thin`: the same stuff deposited as a film, which always comes out less dense than the solid.
 *
 *  And hence several formulas appearing more than once under different names, where the phase moves
 *  the density far enough to move the critical angle with it: Diamond / Graphite / GlassyCarbon are
 *  all "C", FusedSilica / Quartz are both "SiO2".
 *
 *  Gases are deliberately absent. Their density follows from pressure and temperature, not from the
 *  material, so no constant here could stand in for it -- write `ChemicalMaterial{"Ar", yourDensity}` out.
 *  Likewise, only solids that actually get used in an x-ray beamline are listed; anything else is a
 *  ChemicalMaterial you write yourself, which is all these constants are.
 *
 *  Sources:
 *  - bulk elements: CRC Handbook of Chemistry and Physics, 97th ed., "Physical Constants of
 *    Inorganic Compounds"/"The Elements"; same values the CXRO element tables use,
 *    https://henke.lbl.gov/optical_constants/pert_form.html
 *  - compounds: CRC Handbook, and the LBNL X-Ray Data Booklet, https://xdb.lbl.gov/
 *  - thin films: see the comment on namespace thin.
 */
namespace materials {

/**
 *  A mirror without loss: |r| is 1 for s and p, at any angle and energy. It is a metal that conducts all but perfectly, with the
 *  refractive index RAY-UI uses for its "100%". The phases are those of a perfect conductor, that of p up to 2 / (|n| sin(theta)): 0.01 rad
 *  at a grazing angle of 2 mrad.
 */
inline const ConstantRefractiveIndex IdealConductor{{1e-10, 99999.0}};

/// neither reflects nor absorbs: a foil without loss
inline const ConstantRefractiveIndex Vacuum{{1.0, 0.0}};

/// Solid, as-grown material at room temperature. Substrates, crystals, foils, windows.
namespace bulk {
// clang-format off

// -- low-Z: windows, filters, multilayer spacers ---------------------------------------
inline const ChemicalMaterial Be                {"Be",    1.848};
inline const ChemicalMaterial B                 {"B",     2.34};   ///< beta-rhombohedral boron
inline const ChemicalMaterial Mg                {"Mg",    1.738};
inline const ChemicalMaterial Al                {"Al",    2.699};
inline const ChemicalMaterial Si                {"Si",    2.329};

// -- carbon, one entry per phase: the density spread here is a factor of 2.4 ------------
inline const ChemicalMaterial Diamond           {"C",     3.515};  ///< natural and CVD single crystal
inline const ChemicalMaterial Graphite          {"C",     2.26};   ///< also HOPG, used as a crystal monochromator
inline const ChemicalMaterial GlassyCarbon      {"C",     1.45};   ///< 1.4-1.5 depending on the grade

// -- mirror coatings and multilayer absorbers in their solid form ----------------------
inline const ChemicalMaterial Sc                {"Sc",    2.989};  ///< Cr/Sc water-window multilayers
inline const ChemicalMaterial Ti                {"Ti",    4.506};
inline const ChemicalMaterial V                 {"V",     6.11};
inline const ChemicalMaterial Cr                {"Cr",    7.19};
inline const ChemicalMaterial Fe                {"Fe",    7.874};
inline const ChemicalMaterial Co                {"Co",    8.90};
inline const ChemicalMaterial Ni                {"Ni",    8.902};
inline const ChemicalMaterial Cu                {"Cu",    8.96};
inline const ChemicalMaterial Zn                {"Zn",    7.134};
inline const ChemicalMaterial Ge                {"Ge",    5.323};
inline const ChemicalMaterial Y                 {"Y",     4.472};
inline const ChemicalMaterial Zr                {"Zr",    6.511};
inline const ChemicalMaterial Nb                {"Nb",    8.57};
inline const ChemicalMaterial Mo                {"Mo",    10.22};
inline const ChemicalMaterial Ru                {"Ru",    12.37};
inline const ChemicalMaterial Rh                {"Rh",    12.41};
inline const ChemicalMaterial Pd                {"Pd",    12.02};
inline const ChemicalMaterial Ag                {"Ag",    10.50};
inline const ChemicalMaterial Sn                {"Sn",    7.287};  ///< white (beta) tin
inline const ChemicalMaterial La                {"La",    6.145};  ///< La/B4C multilayers
inline const ChemicalMaterial Hf                {"Hf",    13.31};
inline const ChemicalMaterial Ta                {"Ta",    16.654};
inline const ChemicalMaterial W                 {"W",     19.30};
inline const ChemicalMaterial Re                {"Re",    21.02};
inline const ChemicalMaterial Os                {"Os",    22.59};
inline const ChemicalMaterial Ir                {"Ir",    22.56};
inline const ChemicalMaterial Pt                {"Pt",    21.45};
inline const ChemicalMaterial Au                {"Au",    19.32};
inline const ChemicalMaterial Pb                {"Pb",    11.35};  ///< shielding, and leaded glass

// -- oxides, carbides, nitrides, fluorides ---------------------------------------------
inline const ChemicalMaterial Sapphire          {"Al2O3", 3.98};   ///< single-crystal alpha-Al2O3
inline const ChemicalMaterial FusedSilica       {"SiO2",  2.20};   ///< amorphous; the common mirror substrate
inline const ChemicalMaterial Quartz            {"SiO2",  2.648};  ///< single-crystal alpha-quartz
inline const ChemicalMaterial SiliconCarbide    {"SiC",   3.21};   ///< CVD SiC; sintered grades are nearer 3.10
inline const ChemicalMaterial BoronCarbide      {"B4C",   2.52};
inline const ChemicalMaterial SiliconNitride    {"Si3N4", 3.44};   ///< stoichiometric; see thin::SiliconNitride for membranes
inline const ChemicalMaterial TungstenCarbide   {"WC",    15.63};
inline const ChemicalMaterial MagnesiumFluoride {"MgF2",  3.18};
inline const ChemicalMaterial CalciumFluoride   {"CaF2",  3.18};
inline const ChemicalMaterial LithiumFluoride   {"LiF",   2.64};
inline const ChemicalMaterial Rutile            {"TiO2",  4.25};   ///< rutile TiO2; anatase is 3.89

// -- glasses and glass ceramics. no real formula, so these carry a representative one ---
inline const ChemicalMaterial Zerodur           {"Si8O26Al4Li2P", 2.53};  ///< Schott glass ceramic, formula as in Ray-UI's RHOATOM.DAT
inline const ChemicalMaterial ULE               {"SiO2",  2.21};   ///< Corning titania-doped silica, ~7 wt% TiO2

// -- semiconductors and crystal monochromator materials --------------------------------
inline const ChemicalMaterial GalliumArsenide   {"GaAs",  5.317};
inline const ChemicalMaterial GalliumPhosphide  {"GaP",   4.138};
inline const ChemicalMaterial IndiumAntimonide  {"InSb",  5.775};
inline const ChemicalMaterial IndiumPhosphide   {"InP",   4.81};
inline const ChemicalMaterial CadmiumTelluride  {"CdTe",  5.85};

// -- polymer foils, for windows and filters --------------------------------------------
inline const ChemicalMaterial Kapton            {"C22H10N2O5", 1.42};  ///< polyimide
inline const ChemicalMaterial Mylar             {"C10H8O4",    1.40};  ///< PET
inline const ChemicalMaterial Polypropylene     {"C3H6",       0.905};
inline const ChemicalMaterial PMMA              {"C5H8O2",     1.19};
inline const ChemicalMaterial ParyleneN         {"C8H8",       1.11};

// clang-format on
}  // namespace bulk

/**
 *  The same materials as deposited films: mirror coatings, multilayer layers, membranes.
 *
 *  **These are typical values, not constants of nature.** A sputtered or evaporated film comes
 *  out at roughly 90-97% of the bulk density, and the exact figure depends on the deposition
 *  method, the working pressure, the substrate temperature and the thickness. The spread is not
 *  small: iridium sputtered at 5e-3 mbar lands at 90% of bulk, and at 3e-2 mbar at 62%
 *  (Ir coatings for space based x-ray optics, SPIE 10562, https://doi.org/10.1117/12.2296167),
 *  and magnetron-sputtered platinum has been measured at 6.1-6.8 g/cm^3, a third of bulk.
 *
 *  So: use these to get a reflectivity curve in the right place, and replace them with your own
 *  x-ray reflectometry fit (`ChemicalMaterial{"Au", 18.7}`) as soon as you have one for your coating.
 *  Where a film is routinely as dense as the solid -- deposited SiO2, for one -- the bulk value
 *  is repeated unchanged, and anything not listed here has no film value worth quoting.
 */
namespace thin {
// clang-format off

// -- high-Z mirror coatings ------------------------------------------------------------
inline const ChemicalMaterial Au                {"Au",    18.3};
inline const ChemicalMaterial Pt                {"Pt",    20.4};
inline const ChemicalMaterial Ir                {"Ir",    21.3};
inline const ChemicalMaterial Rh                {"Rh",    11.9};
inline const ChemicalMaterial Ru                {"Ru",    11.8};
inline const ChemicalMaterial W                 {"W",     18.5};
inline const ChemicalMaterial Ta                {"Ta",    15.5};  ///< sputtered alpha-Ta; the beta phase is less dense still
inline const ChemicalMaterial Pd                {"Pd",    11.5};
inline const ChemicalMaterial Ag                {"Ag",    10.1};
inline const ChemicalMaterial Mo                {"Mo",    9.9};
inline const ChemicalMaterial Ni                {"Ni",    8.6};
inline const ChemicalMaterial Cu                {"Cu",    8.70};
inline const ChemicalMaterial Cr                {"Cr",    6.9};

// -- low-Z layers and multilayer spacers -----------------------------------------------
inline const ChemicalMaterial Mg                {"Mg",    1.70};
inline const ChemicalMaterial Al                {"Al",    2.60};
inline const ChemicalMaterial Si                {"Si",    2.30};  ///< amorphous silicon, as in Mo/Si multilayers
inline const ChemicalMaterial Sc                {"Sc",    2.90};
inline const ChemicalMaterial Ti                {"Ti",    4.35};
inline const ChemicalMaterial V                 {"V",     5.85};
inline const ChemicalMaterial Nb                {"Nb",    8.30};
inline const ChemicalMaterial La                {"La",    6.00};

// -- carbon films, again one entry per phase -------------------------------------------
inline const ChemicalMaterial AmorphousCarbon   {"C",     2.1};   ///< sputtered a-C, 1.9-2.2
inline const ChemicalMaterial DiamondLikeCarbon {"C",     2.9};   ///< sp3-rich DLC, 2.8-3.1

// -- compound coatings and membranes ---------------------------------------------------
inline const ChemicalMaterial BoronCarbide      {"B4C",   2.45};
inline const ChemicalMaterial SiliconCarbide    {"SiC",   3.00};  ///< amorphous sputtered SiC
inline const ChemicalMaterial SiliconNitride    {"Si3N4", 3.10};  ///< LPCVD membranes, the usual beamline window
inline const ChemicalMaterial SiliconDioxide    {"SiO2",  2.20};  ///< deposited amorphous SiO2, as dense as fused silica
inline const ChemicalMaterial Alumina           {"Al2O3", 3.10};  ///< amorphous / ALD alumina, well below sapphire
inline const ChemicalMaterial MagnesiumFluoride {"MgF2",  3.00};  ///< evaporated MgF2

// clang-format on
}  // namespace thin

}  // namespace materials

}  // namespace rayx
