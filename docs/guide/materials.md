# Materials

[Mirrors](../elements/mirrors.md), their coatings and [foils](../elements/foils.md) are made of a `Material`. There are two ways to give one:

| `Material` | You give | Refractive index |
|---|---|---|
| `ChemicalMaterial` | a formula and a density | computed for each photon energy |
| [`ConstantRefractiveIndex`](#constant-index) | the index | the same at every photon energy |

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    # 19.32 g/cm^3 and 18.3 g/cm^3
    gold_mirror = rayx.materials.bulk.Au
    gold_film = rayx.materials.thin.Au

    # your own
    measured_film = rayx.ChemicalMaterial(formula="Au", density=18.7)
    nickel_vanadium = rayx.ChemicalMaterial(formula="Ni12V", density=8.6)

    # reflects everything
    no_loss = rayx.materials.IdealConductor
    ```

=== "C++"

    ```cpp
    // 19.32 g/cm^3 and 18.3 g/cm^3
    const auto goldMirror = rayx::materials::bulk::Au;
    const auto goldFilm   = rayx::materials::thin::Au;

    // your own
    const auto measuredFilm   = rayx::ChemicalMaterial{.formula = "Au", .density = 18.7};
    const auto nickelVanadium = rayx::ChemicalMaterial{.formula = "Ni12V", .density = 8.6};

    // reflects everything
    const auto noLoss = rayx::materials::IdealConductor;
    ```

A `ChemicalMaterial` has two fields:

| Field | Unit | Meaning |
|---|---|---|
| `formula` | | element symbols and whole numbers: `Au`, `Al2O3`. No brackets, no fractions |
| `density` | g/cm³ | above 0 |

Symbols are spelled as in the periodic table: `Co` is cobalt, `CO` carbon monoxide. Write `Al2(SO4)3` as `Al2S3O12`, and
`Si0.5Ge0.5` as `SiGe`. The trace throws `InvalidInputError` for a formula it cannot read, an unknown element or a density
that is not above 0.

## Predefined materials

| Where | For | Densities |
|---|---|---|
| `materials.bulk` | substrates, foils, windows | the solid's |
| `materials.thin` | coatings, multilayers, membranes | typical for deposited films, mostly a few percent lower |

Elements are named by their symbol, compounds by their name, such as `bulk.FusedSilica`, `bulk.Zerodur`,
`thin.BoronCarbide` or `thin.SiliconNitride`. Carbon has one entry per phase, such as `bulk.Diamond` and
`thin.AmorphousCarbon`. Gases are missing, since their density depends on pressure and temperature.

A film's real density depends on how it was made. If you have measured yours, use that.

Reference: [all of `bulk`](../rayxLib/namespacerayx_1_1materials_1_1bulk.md),
[all of `thin`](../rayxLib/namespacerayx_1_1materials_1_1thin.md)

## Refractive index

$$
\begin{aligned}
n &= 1 - \delta + i\beta \\
\delta &= C\,\frac{\rho \sum_j c_j f_{1,j}(E)}{E^2 \sum_j c_j A_j} \\
\beta &= C\,\frac{\rho \sum_j c_j f_{2,j}(E)}{E^2 \sum_j c_j A_j}
\end{aligned}
$$

| Symbol | Meaning |
|---|---|
| $\rho$ | the density in g/cm³ |
| $c_j$, $A_j$ | count and atomic mass in g/mol of element $j$ in the formula |
| $f_{1,j}$, $f_{2,j}$ | its atomic scattering factors at photon energy $E$, from the tables |
| $C$ | 415.252 eV² cm³/mol, the value RAY-UI uses |

δ describes refraction, β absorption. Both are proportional to the density. Between the energies of the tables, $n$ is interpolated
linearly.

![delta and beta of gold fall steeply with the photon energy, with steps at the absorption edges](../res/guide/materials-gold-light.svg#only-light)
![delta and beta of gold fall steeply with the photon energy, with steps at the absorption edges](../res/guide/materials-gold-dark.svg#only-dark)
/// caption
`bulk.Au`, from the formula above and RAYX's tables
///

The formula treats a compound as a collection of free atoms. Close to absorption edges the chemical bonds matter, and the
tables are less reliable there.

## Energy range

The scattering factors are the tables of Henke, Gullikson and Davis (1993), with the later updates of the Center for X-Ray
Optics, for the 92 elements from hydrogen to uranium. They end at 30 keV. Where they begin depends on the element:

| Elements | Table begins at |
|---|---|
| Pt, Cr, Mg | 0.1 eV, 0.42 eV, 0.5 eV |
| Er | 9.9 eV |
| Gd, La, Mo, Ru, Sc, Ta, Ti, W, Zr | 19.1 to 19.3 eV |
| all others | 29.3 eV |

A compound covers the range that all its elements share: `Al2O3` begins at 29.3 eV. All energies of a beamline must lie
within the ranges of all its materials.

!!! warning "RAYX does not check the energy"
    Outside the range it silently uses the refractive index of the nearest end. Gold reflects the same at 1 eV as at 29.3 eV,
    and the same at 60 keV as at 30 keV.

RAYX has no function that returns the range. Its verbose log (`rayx.set_log_verbose_enabled(True)`) names the range of
each element when it first reads the table.

## A constant refractive index { #constant-index }

`ConstantRefractiveIndex` has one field, `refractiveIndex`: the complex number $n + ik$, not 0, with $k \ge 0$. It holds at every
photon energy. For any other index, the trace throws `InvalidInputError`. Two are predefined:

| `rayx.materials` | $n + ik$ | As a substrate |
|---|---|---|
| `IdealConductor` | 10⁻¹⁰ + 99999i, as RAY-UI's "100%" | a mirror without loss |
| `Vacuum` | 1 | a foil without loss |

Both also work under a [coating](../elements/mirrors.md): then only the layers absorb.

!!! warning "Circular light"
    An ideal conductor reverses the handedness of circular light at every angle: V changes its [sign](polarization.md). A real mirror
    at a grazing angle keeps it, gold at 500 eV and 2 mrad for example.

## Where the tables are

The tables are text files in `Data/nff/`, one per element, which RAYX [finds by itself](../installation.md#rayxs-data) in most
setups. To use other scattering factors, copy `nff/` into a directory of your own, edit the files, and call
`rayx.add_data_directory` with your directory, the one that holds `nff/`, before the first trace.

Reference: [`ChemicalMaterial`](../rayxLib/structrayx_1_1ChemicalMaterial.md),
[`ConstantRefractiveIndex`](../rayxLib/structrayx_1_1ConstantRefractiveIndex.md)
