# Dipole source

A bending magnet: electrons on a circular arc emit synchrotron radiation along the arc's tangent.

![the arc bends towards -x for clockwise and towards +x for counterclockwise electrons](../res/sources/dipole-geometry-light.svg#only-light)
![the arc bends towards -x for clockwise and towards +x for counterclockwise electrons](../res/sources/dipole-geometry-dark.svg#only-dark)
/// caption
Seen from above
///

Each ray is drawn like this:

```mermaid
graph TD
  A["φ, uniform"] --> B[start on the arc]
  E["energy, from the spectrum"] --> P["ψ, from the radiation at this energy"]
  P --> F["polarization, from energy and ψ"]
```

## Fields

| Field | Unit | Meaning |
|---|---|---|
| `numRays` | | number of rays |
| `bendingRadius` | **m** | radius $R$ of the arc |
| `electronEnergyOrientation` | | `Clockwise` or `Counterclockwise`, seen from above |
| `width`, `height` | mm | size of the electron beam, standard deviation, cut off at 4.5 of them |
| `electronEnergy` | **GeV** | $E_e$ |
| `criticalEnergy` | **keV** | $E_c$, must match $E_e$ and $R$, see below |
| `photonEnergy` | eV | centre of the energy band |
| `energySpread` | eV | full width of the energy band, 0 for a single energy |
| `horizontalDivergence` | rad | full width of φ |
| `verticalElectronBeamDivergence` | mrad | standard deviation; currently practically without effect, see [Limitations](#limitations) |
| `globalTransform` | | places the source |

RAYX does not derive the critical energy, so compute it:

$$
E_c\,[\text{keV}] = 2.218 \; \frac{E_e^3\,[\text{GeV}^3]}{R\,[\text{m}]}
$$

## Spectrum

Within the band, energies follow the flux per relative bandwidth:

$$
G_1(y) = y \int_y^\infty K_{5/3}(x)\, dx \qquad y = E / E_c
$$

It is largest at $0.29\,E_c$. Every ray therefore stands for the same radiated power, not for the same number of photons.
Within a narrow band there is no difference. In a wide one, weigh each ray with $1/E$ to count photons.

## Vertical angle and polarization

![vertical angles are narrower at higher photon energies; the light is linear in the orbit plane and circular far off it](../res/sources/dipole-psi-light.svg#only-light)
![vertical angles are narrower at higher photon energies; the light is linear in the orbit plane and circular far off it](../res/sources/dipole-psi-dark.svg#only-dark)
/// caption
Traced with 1.7 GeV and R = 4.35 m
///

- The higher the photon energy, the narrower the beam.
- In the orbit plane the light is linearly polarized, horizontally. Off it, it becomes circular, with opposite
  handedness above and below. $V = 2\,\text{Im}(E_h^* E_v)$, $I = |E_h|^2 + |E_v|^2$.

## Example

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    electronEnergy = 1.7  # GeV
    bendingRadius = 4.35  # m

    source = rayx.DipoleSource(
        globalTransform=np.eye(4),
        numRays=10000,
        bendingRadius=bendingRadius,
        electronEnergyOrientation=rayx.ElectronEnergyOrientation.Clockwise,
        width=0.05,
        height=0.02,
        electronEnergy=electronEnergy,
        criticalEnergy=2.218 * electronEnergy**3 / bendingRadius,
        photonEnergy=1000.0,
        verticalElectronBeamDivergence=0.0,
        energySpread=100.0,
        horizontalDivergence=1e-3,
    )
    ```

=== "C++"

    ```cpp
    const double electronEnergy = 1.7;   // GeV
    const double bendingRadius  = 4.35;  // m

    const auto source = rayx::DipoleSource{
        .globalTransform                = glm::dmat4(1.0),
        .numRays                        = 10000,
        .bendingRadius                  = bendingRadius,
        .electronEnergyOrientation      = rayx::ElectronEnergyOrientation::Clockwise,
        .width                          = 0.05,
        .height                         = 0.02,
        .electronEnergy                 = electronEnergy,
        .criticalEnergy                 = 2.218 * std::pow(electronEnergy, 3) / bendingRadius,
        .photonEnergy                   = 1000.0,
        .verticalElectronBeamDivergence = 0.0,
        .energySpread                   = 100.0,
        .horizontalDivergence           = 1e-3,
    };
    ```

## Limitations

!!! warning "Weigh the rays with I / I₀, not with |E|²"
    Both the number of rays and each ray's $|E|^2$ follow the radiation's intensity. The sum of $|E|^2$ counts it twice and makes
    the beam look too narrow. Divide by the emitted intensity of the same ray, see [Intensity](../guide/results.md#intensity).

!!! warning "`verticalElectronBeamDivergence` has practically no effect"
    Realistic values in mrad do not widen the beam yet.

- **Keep the energy band narrow.** Vertical angles end at three standard deviations of the band's centre energy. In a band from
  20 eV to 10 keV this cuts the wide angles of the low energies: the rms below 500 eV is 0.42 instead of 0.49 mrad.

Reference: [`DipoleSource`](../rayxLib/structrayx_1_1model__api_1_1DipoleSource.md)
