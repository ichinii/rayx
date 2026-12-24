# Slope errors

A real surface is not perfectly smooth. A slope error tilts the surface normal by a random angle at every hit, which
blurs the reflected beam.

![the sagittal error tilts the normal about z, the meridional one about x](../res/elements/slope-errors-tilt-light.svg#only-light)
![the sagittal error tilts the normal about z, the meridional one about x](../res/elements/slope-errors-tilt-dark.svg#only-dark)

| Field | Unit | Tilts the normal |
|---|---|---|
| `saggitalRms`, [sagittal](../reference/glossary.md#sagittal) | arcsec | about local z, towards ±x |
| `meridionalRms`, [meridional](../reference/glossary.md#meridional) | arcsec | about local x, towards ±z |

Each is the standard deviation of a normal distribution around 0; 0 switches it off. 1 arcsec = 4.848 µrad. `saggitalRms`
is really spelled with two g.

## Effect on the beam

At the grazing angle θ, a mirror turns a tilt into a deviation of the reflected ray:

| Error | Deviation of the ray | rms |
|---|---|---|
| meridional | in the plane of incidence | $2\,\sigma_\text{mer}$ |
| sagittal | perpendicular to it | $2\,\sigma_\text{sag} \sin\theta$ |

At grazing incidence the sagittal error hardly matters:

![at 100 mrad a meridional error of 10 arcsec spreads the rays by 20 arcsec, a sagittal one by 2 arcsec](../res/elements/slope-errors-spot-light.svg#only-light)
![at 100 mrad a meridional error of 10 arcsec spreads the rays by 20 arcsec, a sagittal one by 2 arcsec](../res/elements/slope-errors-spot-dark.svg#only-dark)
/// caption
300 rays of a pencil beam after a flat mirror at θ = 100 mrad, traced
///

At a distance $q$ behind the mirror, the meridional error adds a spot of $2\,\sigma_\text{mer}\,q$ rms (σ in rad): 1 arcsec
gives 0.1 mm at 10 m.

## Example

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    slopeError = rayx.SlopeError(saggitalRms=5.0, meridionalRms=0.5)
    ```

=== "C++"

    ```cpp
    const auto slopeError = rayx::SlopeError{.saggitalRms = 5.0, .meridionalRms = 0.5};
    ```

## Good to know

- Only the normal is tilted. The hit stays on the ideal surface, so the path length does not change.
- The [behavior](index.md#behaviors) acts with the tilted normal: a mirror's reflectivity follows the tilted angle too.
  Detectors and slits do not use the normal, a slope error does nothing there.
- Every hit gets its own tilt, unrelated to its neighbours'. RAYX has no height profiles: waviness and measured figure
  errors cannot be modelled.
- If the error is not small against θ, some rays are reflected into the surface. RAYX does not stop them.

Reference: [`SlopeError`](../rayxLib/structrayx_1_1model__api_1_1SlopeError.md)
