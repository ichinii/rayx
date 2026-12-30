# Elements

Everything a ray can hit is a `SurfaceElement`: a mirror, a grating, a slit, a detector. It has five fields, which
you choose independently:

| Field | Answers | Page |
|---|---|---|
| `globalTransform` | where is it, how is it turned? | [Placing objects](../guide/placement.md) |
| `area` | how large is it? | [Areas](areas.md) |
| `curvature` | what shape is its surface? | [Curvatures](curvatures.md) |
| `slopeError` | how imperfect is the surface? | [Slope errors](slope-errors.md) |
| `behavior` | what does it do to a ray? | [below](#behaviors) |

## Local frame

The surface touches the element's local xz plane at the origin, its normal is +y. The beam arrives at the
[grazing angle](../reference/glossary.md#grazing-angle) θ, measured from the surface, not from the normal:

![the local frame of an element, with a ray arriving at the grazing angle theta and leaving at the same angle](../res/elements/index-frame-light.svg#only-light)
![the local frame of an element, with a ray arriving at the grazing angle theta and leaving at the same angle](../res/elements/index-frame-dark.svg#only-dark)

- ray in: $(0, -\sin\theta, \cos\theta)$, ray out of a mirror: $(0, \sin\theta, \cos\theta)$
- [Recorded events](../guide/results.md) are in this frame and show the ray as it leaves. A [miss](areas.md#rays-outside-the-area)
  is not recorded.

## Behaviors

| Behavior | What it does | Changes |
|---|---|---|
| [`MirrorBehavior`](mirrors.md) | reflects, with the reflectivity of its [material](../guide/materials.md) and coating | direction, field |
| [`FoilBehavior`](foils.md) | transmits, with the transmission of its material and coating | field |
| [`GratingBehavior`](gratings.md) | diffracts into one order, without loss, no material | direction, `order` |
| [`RzpBehavior`](zone-plates.md) | the same, with the lines of a reflection zone plate | direction, `order` |
| [`CrystalBehavior`](crystals.md) | reflects by Bragg diffraction, given structure factors | direction, field |
| [`SlitBehavior`](slits-and-detectors.md#slits) | absorbs rays outside its opening, diffracts the others | direction |
| [`DetectorBehavior`](slits-and-detectors.md#detectors) | nothing, it only records | none |

Where only the direction changes, the field turns with it and keeps its intensity. No element changes the energy.
Every element can have any area, curvature and behavior: a spherical grating is a `SphereCurvature` with a
`GratingBehavior`.

## Example

A flat gold mirror, 1 m downstream, that deflects the beam upwards. `place` is the function from
[Placing objects](../guide/placement.md#along-the-beam).

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    mirror = rayx.SurfaceElement(
        # position, direction of the beam, side it is deflected to, grazing angle
        globalTransform=place((0, 0, 1000), (0, 0, 1), (0, 1, 0), 0.05),
        area=rayx.RectArea(width=50.0, height=200.0),
        curvature=rayx.FlatCurvature(),
        slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
        behavior=rayx.MirrorBehavior(substrate=rayx.materials.bulk.Au, coating=[]),
    )
    ```

=== "C++"

    ```cpp
    const auto mirror = rayx::SurfaceElement{
        // position, direction of the beam, side it is deflected to, grazing angle
        .globalTransform = place({0, 0, 1000}, {0, 0, 1}, {0, 1, 0}, 0.05),
        .area            = rayx::RectArea{.width = 50.0, .height = 200.0},
        .curvature       = rayx::FlatCurvature{},
        .slopeError      = rayx::SlopeError{.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior        = rayx::MirrorBehavior{
            .substrate = rayx::materials::bulk::Au,
            .coating   = {},
        },
    };
    ```

## Front and back

Elements are made to be hit from the front, the +y side. From behind, the result depends on the curvature
and on the behavior, in both tracing modes:

| Curvature | From −y |
|---|---|
| flat, [toroid](curvatures.md#toroid), [cubic](curvatures.md#cubic) | hit |
| sphere, cylinder, ellipsoid, paraboloid, cone, [quadric](curvatures.md#quadric) | missed, or hit at a wrong place: a sphere near normal incidence at y = 2R |

| Behavior | If hit from −y |
|---|---|
| mirror, crystal, foil, slit, detector | acts as from the front |
| grating, zone plate | wrong: the ray passes through instead of being reflected |

Reference: [`SurfaceElement`](../rayxLib/structrayx_1_1model__api_1_1SurfaceElement.md)
