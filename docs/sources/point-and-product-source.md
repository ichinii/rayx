# Point and product source

Two artificial sources: they model no device, you choose the origin, direction and energy of the rays yourself.

![400 rays on a detector, random from a PointSource, a grid from a ProductSource](../res/sources/random-grid-light.svg#only-light)
![400 rays on a detector, random from a PointSource, a grid from a ProductSource](../res/sources/random-grid-dark.svg#only-dark)

| | `PointSource` | `ProductSource` |
|---|---|---|
| Rays | drawn at random | every combination of given values |
| Number of rays | `numRays` | product of the numbers of values |
| Depends on the seed | yes | no |
| Good for | simple beams, a simple coherent source | scans of angle, position or energy |

Both share these fields:

| Field | Unit | Meaning |
|---|---|---|
| `rayOrigin` | mm | start x, y, z |
| `rayAngle` | rad | φ, ψ, see [Coordinate system](index.md#coordinate-system-and-direction) |
| `rayEnergy` | eV | photon energy |
| `originShiftAlongDirection` | mm | moves each start along its ray, see [Coherent waves](#coherent-waves) |
| `polarization` | | see [Polarization](index.md#polarization) |
| `globalTransform` | | places the source |

Each origin coordinate, each angle and the energy has a distribution of its own. A plain number is a fixed value.

## PointSource

Draws every value independently, for each ray:

![histograms of the four distributions](../res/sources/distributions-light.svg#only-light)
![histograms of the four distributions](../res/sources/distributions-dark.svg#only-dark)

| Distribution | Draws |
|---|---|
| `UniformDistribution{center, width}` | evenly, `width` is the full width |
| `GaussianDistribution{mean, standardDeviation}` | normally distributed, not cut off |
| `WeightedValuesDistribution{values, weights}` | only the listed values, by weight; equally often without `weights` |
| the same with `smooth = true` | anything between sorted values, the density linear in between |

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    # 1 keV, from one point into 1 mrad x 1 mrad
    source = rayx.PointSource(
        globalTransform=np.eye(4),
        numRays=10000,
        originShiftAlongDirection=0.0,
        rayOrigin=(0.0, 0.0, 0.0),
        rayAngle=(
            rayx.UniformDistribution(center=0.0, width=1e-3),
            rayx.UniformDistribution(center=0.0, width=1e-3),
        ),
        rayEnergy=1000.0,
        polarization=(1.0, 0.0),
    )
    ```

=== "C++"

    ```cpp
    // 1 keV, from one point into 1 mrad x 1 mrad
    const auto source = rayx::PointSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRays                   = 10000,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {rayx::UniformDistribution{.center = 0.0, .width = 1e-3},
                                      rayx::UniformDistribution{.center = 0.0, .width = 1e-3}},
        .rayEnergy                 = 1000.0,
        .polarization              = {1.0, 0.0},
    };
    ```

## ProductSource

Emits one ray per combination of values, nothing is random.

| Distribution | Values |
|---|---|
| `LinSpaceDistribution{couplingId, from, to, numSamples}` | evenly spaced, both ends included |
| `ValuesDistribution{couplingId, values}` | as listed |

Distributions with the same `couplingId` step together instead of being combined. They must have the same number of
values. Without a `couplingId` (`None`, in C++ `std::nullopt`) a distribution is independent.

![nine rays from two independent distributions, three from two coupled ones, numbered in the order they are emitted](../res/sources/product-order-light.svg#only-light)
![nine rays from two independent distributions, three from two coupled ones, numbered in the order they are emitted](../res/sources/product-order-dark.svg#only-dark)

The numbers are the order of the rays: x varies fastest, then y, z, φ, ψ, and the energy slowest. `numRays()` returns
how many there are. `numRaysPerCombination` repeats the whole pattern, useful when elements act at random, such as
slope errors.

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    # 100 x 100 directions x 3 energies
    source = rayx.ProductSource(
        globalTransform=np.eye(4),
        numRaysPerCombination=1,
        originShiftAlongDirection=0.0,
        rayOrigin=(0.0, 0.0, 0.0),
        rayAngle=(
            rayx.LinSpaceDistribution(couplingId=None, from_=-5e-4, to=5e-4, numSamples=100),
            rayx.LinSpaceDistribution(couplingId=None, from_=-5e-4, to=5e-4, numSamples=100),
        ),
        rayEnergy=rayx.ValuesDistribution(couplingId=None, values=[800.0, 900.0, 1000.0]),
        polarization=(1.0, 0.0),
    )
    ```

=== "C++"

    ```cpp
    // 100 x 100 directions x 3 energies
    const auto angles = rayx::LinSpaceDistribution{
        .couplingId = std::nullopt, .from = -5e-4, .to = 5e-4, .numSamples = 100};
    const auto energies = rayx::ValuesDistribution{
        .couplingId = std::nullopt, .values = {800.0, 900.0, 1000.0}};

    const auto source = rayx::ProductSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {angles, angles},
        .rayEnergy                 = energies,
        .polarization              = {1.0, 0.0},
    };
    ```

## Coherent waves

All rays start with the same phase. If they also belong to one wave, the source is coherent. The shift is
`originShiftAlongDirection`:

![rays and wavefronts of a spherical, a plane and a converging wave](../res/sources/waves-light.svg#only-light)
![rays and wavefronts of a spherical, a plane and a converging wave](../res/sources/waves-dark.svg#only-dark)

| Wave | Origin | Angles | Shift |
|---|---|---|---|
| spherical | fixed | any | 0 |
| plane | x, y any, z fixed | 0 | 0 |
| converging onto the origin | fixed | any | negative: the distance to the focus |

The energy must be fixed too. `isCoherent()` checks these rules on either source.

!!! warning "Tilt a plane wave with `globalTransform`"
    With angles other than 0, the rays are tilted but the wavefront is not. `isCoherent()` returns true nonetheless.

Reference: [`PointSource`](../rayxLib/structrayx_1_1model__api_1_1PointSource.md),
[`ProductSource`](../rayxLib/structrayx_1_1model__api_1_1ProductSource.md)
