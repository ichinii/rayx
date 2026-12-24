# Simple undulator source

An undulator's beam, approximated as a Gaussian in size and in divergence. All rays have the same energy: there are no
harmonics and no spectrum. For a bandwidth, use a [`PointSource`](point-and-product-source.md) with the sizes and
divergences below and a distribution of energies.

The size and divergence of the electron beam and of the radiation add in quadrature, for x and y separately:

$$
\Sigma = \sqrt{\sigma_\text{electron}^2 + \sigma^2} \qquad \Sigma' = \sqrt{\sigma_\text{electron}'^2 + \sigma'^2}
$$

The radiation's part follows from the wavelength $\lambda$ and the undulator's length $L$, by one of two formulas:

| `undulatorSigmaType` | Size $\sigma$ | Divergence $\sigma'$ |
|---|---|---|
| `Standard` | $\sqrt{2 \lambda L} \,/\, 2\pi$ | $\sqrt{\lambda / 2L}$ |
| `Accurate` | $3 \sqrt{\lambda L} \,/\, 4\pi$ | $0.53 \sqrt{\lambda / L}$ |

Take `Standard`: it agrees to about 3 % with the fit to undulator radiation that is common in the literature,
$2.74 \sqrt{\lambda L} \,/\, 4\pi$ and $0.69 \sqrt{\lambda / L}$ (Onuki and Elleaume, see
[Literature](../reference/literature.md#physics)). `Accurate` is taken over from RAY-UI. Its divergence is a quarter smaller, and where its
numbers come from is not documented.

![size and divergence of the radiation of a 3 m undulator between 100 eV and 2000 eV](../res/sources/undulator-sigma-light.svg#only-light)
![size and divergence of the radiation of a 3 m undulator between 100 eV and 2000 eV](../res/sources/undulator-sigma-dark.svg#only-dark)
/// caption
The radiation of a 3 m undulator, without the electron beam
///

## Fields

| Field | Unit | Meaning |
|---|---|---|
| `numRays` | | number of rays |
| `undulatorSigmaType` | | `Standard` or `Accurate` |
| `undulatorLength` | **m** | $L$ |
| `electronSigmaX`, `electronSigmaY` | **µm** | size of the electron beam, standard deviation |
| `electronSigmaXs`, `electronSigmaYs` | **µrad** | divergence of the electron beam, standard deviation |
| `depth` | mm | full width of the start along z, uniform |
| `photonEnergy` | eV | energy of every ray |
| `polarization` | | see [Polarization](index.md#polarization) |
| `globalTransform` | | places the source |

## Example

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    source = rayx.SimpleUndulatorSource(
        globalTransform=np.eye(4),
        numRays=10000,
        undulatorSigmaType=rayx.UndulatorSigmaType.Standard,
        undulatorLength=3.0,
        electronSigmaX=50.0,
        electronSigmaXs=20.0,
        electronSigmaY=5.0,
        electronSigmaYs=3.0,
        depth=0.0,
        photonEnergy=400.0,
        polarization=(1.0, 0.0),
    )
    ```

=== "C++"

    ```cpp
    const auto source = rayx::SimpleUndulatorSource{
        .globalTransform    = glm::dmat4(1.0),
        .numRays            = 10000,
        .undulatorSigmaType = rayx::UndulatorSigmaType::Standard,
        .undulatorLength    = 3.0,
        .electronSigmaX     = 50.0,
        .electronSigmaXs    = 20.0,
        .electronSigmaY     = 5.0,
        .electronSigmaYs    = 3.0,
        .depth              = 0.0,
        .photonEnergy       = 400.0,
        .polarization       = {1.0, 0.0},
    };
    ```

| Resulting beam | x | y |
|---|---|---|
| Size $\Sigma$ | 54.5 µm | 22.3 µm |
| Divergence $\Sigma'$ | 30.3 µrad | 22.9 µrad |

Reference: [`SimpleUndulatorSource`](../rayxLib/structrayx_1_1model__api_1_1SimpleUndulatorSource.md)
