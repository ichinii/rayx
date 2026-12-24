# Foils

`FoilBehavior` is a thin foil that light passes through: a filter, a window or a membrane, bare or coated.

![side view: the coating lies on the face towards +y; the ray goes straight on, the reflected part is lost](../res/elements/foils-stack-light.svg#only-light)
![side view: the coating lies on the face towards +y; the ray goes straight on, the reflected part is lost](../res/elements/foils-stack-dark.svg#only-dark)

| Field | Unit | Meaning |
|---|---|---|
| `substrate` | | the foil's [material](../guide/materials.md) |
| `substrateThickness` | **nm** | its thickness, at least 0 |
| `coating` | | the layers on the face towards local +y, the outermost first, as on a [mirror](mirrors.md#coatings); empty for a bare foil |

The transmission is the same from [either face](index.md#front-and-back). For films on both faces, give the last film as
`substrate`, and the other film and the foil itself as `coating`.

## What happens to a ray

- It keeps its direction and its position. The foil has a thickness only for the transmission.
- Its $|E|^2$ drops to the transmitted part. Reflected and absorbed light are both lost: RAYX makes no second ray for the
  reflection, and does not tell the two losses apart.
- It is never stopped, however weak it gets. Rays outside the element's [area](areas.md) miss the foil.

## Transmission

For a bare foil at grazing angle θ, away from total reflection, the transmission is close to

$$
T \approx \exp\left(-\frac{4\pi \beta d}{\lambda \sin\theta}\right)
$$

with β from the [refractive index](../guide/materials.md#refractive-index). RAYX computes it exactly: the Fresnel amplitudes
of all interfaces and the reflections back and forth between them, separately for s and p polarization.

![transmission against photon energy: it drops at the L edge at 73 eV and the K edge at 1560 eV](../res/elements/foils-transmission-light.svg#only-light)
![transmission against photon energy: it drops at the L edge at 73 eV and the K edge at 1560 eV](../res/elements/foils-transmission-dark.svg#only-dark)
/// caption
1 µm of aluminium at normal incidence, traced
///

## Example

A 200 nm aluminium filter:

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    behavior = rayx.FoilBehavior(
        substrate=rayx.materials.bulk.Al,
        substrateThickness=200.0,
        coating=[],
    )
    ```

=== "C++"

    ```cpp
    const auto behavior = rayx::FoilBehavior{
        .substrate          = rayx::materials::bulk::Al,
        .substrateThickness = 200.0,
        .coating            = {},
    };
    ```

[Placing objects](../guide/placement.md#along-the-beam) shows how to place it perpendicular to the beam. The transmission is
$|E|^2$ at the foil over that at the event before, read off as [for a mirror](mirrors.md#reading-the-reflectivity-off-a-trace).

## Limitations

No roughness, as on a [mirror](mirrors.md#limitations), no scattering, no fluorescence and no supporting grid.

!!! warning "The phase behind a foil has an offset"
    The field's phase counts the foil's thickness twice, once in the foil and once in the free flight. It matters only when
    you [compare phases](../guide/polarization.md#interference) with rays that went around the foil.

Reference: [`FoilBehavior`](../rayxLib/structrayx_1_1model__api_1_1FoilBehavior.md)
