# Crystals

`CrystalBehavior` reflects a narrow band of angles or energies around the Bragg condition, for example in a monochromator. It
models a perfect, thick crystal by the dynamical theory of diffraction, in the first order.

$$
\lambda = 2d \sin\theta_B
$$

With a symmetric cut no ray ends here: each is reflected, and its [intensity](../guide/results.md#intensity) becomes the reflectivity at its angle and
energy. Away from the Bragg condition that is almost 0.

![rocking curve of Si(111) at 10 keV for s and p polarization](../res/elements/crystals-rocking-curve-light.svg#only-light)
![rocking curve of Si(111) at 10 keV for s and p polarization](../res/elements/crystals-rocking-curve-dark.svg#only-dark)
/// caption
Si(111) at 10 keV, traced. $\theta_B$ = 11.403°. For s polarization, the curve is centred 25 µrad above it and 29 µrad wide at half maximum
///

The centre lies above $\theta_B$, because the crystal refracts the beam. For p polarization the curve is narrower, by
$|\cos 2\theta_B|$. At a fixed angle, this crystal reflects a band of 1.4 eV.

## Fields

| Field | Unit | Meaning |
|---|---|---|
| `dSpacing2` | **nm** | $2d$, **twice** the distance of the lattice planes |
| `unitCellVolume` | **nm³** | volume of the unit cell |
| `offsetAngle` | rad | α between lattice planes and surface, see [Asymmetric cut](#asymmetric-cut) |
| `structureFactorReF0`, `structureFactorImF0` | electrons | $F_0$, forward: refraction and absorption |
| `structureFactorReFH`, `structureFactorImFH` | electrons | $F_H$, of the reflection |
| `structureFactorReFHC`, `structureFactorImFHC` | electrons | $F_{\bar H}$, of its reverse side |

RAYX has no crystal database. Look the structure factors up for your crystal, reflection and energy.

## Example

Si(111) at 10 keV, hit at the centre of the rocking curve. The structure factors are those RAY-UI uses at this energy.

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    si111 = rayx.CrystalBehavior(
        dSpacing2=0.62712,
        unitCellVolume=0.16019,
        offsetAngle=0.0,
        structureFactorReF0=113.681,
        structureFactorImF0=1.730,
        structureFactorReFH=43.850,
        structureFactorImFH=-42.119,
        structureFactorReFHC=42.119,
        structureFactorImFHC=43.850,
    )

    energy = 10000.0  # eV
    bragg = np.arcsin(1239.842 / energy / si111.dSpacing2)
    grazing = bragg + 25e-6
    ```

=== "C++"

    ```cpp
    const auto si111 = rayx::CrystalBehavior{
        .dSpacing2            = 0.62712,
        .unitCellVolume       = 0.16019,
        .offsetAngle          = 0.0,
        .structureFactorReF0  = 113.681,
        .structureFactorImF0  = 1.730,
        .structureFactorReFH  = 43.850,
        .structureFactorImFH  = -42.119,
        .structureFactorReFHC = 42.119,
        .structureFactorImFHC = 43.850,
    };

    const double energy  = 10000.0;  // eV
    const double bragg   = std::asin(1239.842 / energy / si111.dSpacing2);
    const double grazing = bragg + 25e-6;
    ```

[Place](../guide/placement.md#along-the-beam) the crystal at this `grazing` angle, as a mirror.

## Asymmetric cut

![lattice planes that rise along the beam by the angle alpha](../res/elements/crystals-geometry-light.svg#only-light)
![lattice planes that rise along the beam by the angle alpha](../res/elements/crystals-geometry-dark.svg#only-dark)

With a positive `offsetAngle` α, the lattice planes rise along +z. The beam then meets the Bragg condition at the smaller
grazing angle $\theta = \theta_B - \alpha$ to the surface, and leaves at $\theta_B + \alpha$. The rocking curve changes its width, by $1/\sqrt{b}$:

$$
b = \frac{\sin(\theta_B - \alpha)}{\sin(\theta_B + \alpha)}
$$

| Si(111), 10 keV | $b$ | Width |
|---|---|---|
| α = 5° | 0.40 | 46 µrad |
| α = 0 | 1 | 29 µrad |
| α = −5° | 2.5 | 18 µrad |

The height of the beam changes too, by $1/b$. A ray along −z meets the planes from the other side: it arrives at
$\theta_B + \alpha$ and leaves at $\theta_B - \alpha$. If no reflected ray can leave the crystal, the path ends as
[`BeyondHorizon`](../guide/results.md#event-types).

## Limitations

- **First order only.** Harmonics are not reflected: at three times the energy, a real Si(111) also reflects as Si(333), in RAYX the
  intensity is practically 0.
- **Fixed structure factors.** They change with the energy. For a wide energy range, trace in parts with their own values.
- **Lowest energy.** Rays with $\lambda > 2d$, below 1977 eV for Si(111), have no Bragg angle. They do not end either, but leave with
  a meaningless, tiny intensity.
- **Curved crystals** are perfect and flat at each hit: only the angle to the surface changes, bending does not strain them.
- **Not modelled:** transmission through the crystal, thin or mosaic crystals, gradients of $d$, thermal vibration (unless
  it is part of your structure factors), and the shift of the beam along the surface.

After [Batterman and Cole](../reference/literature.md).

Reference: [`CrystalBehavior`](../rayxLib/structrayx_1_1model__api_1_1CrystalBehavior.md)
