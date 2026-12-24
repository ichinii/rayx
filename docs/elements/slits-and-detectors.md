# Slits and detectors

A slit cuts the beam and diffracts it. A detector lets it pass and records it.

## Slits

`SlitBehavior` splits the element's [area](areas.md) into three parts:

![a blade, an opening and a beamstop, seen along the surface normal](../res/elements/slits-and-detectors-front-light.svg#only-light)
![a blade, an opening and a beamstop, seen along the surface normal](../res/elements/slits-and-detectors-front-dark.svg#only-dark)

| Field | Unit | Meaning |
|---|---|---|
| `slitArea` | mm | the opening, a `RectArea` or an `EllipseArea` |
| `beamstopArea` | mm | a stop inside the opening, the same shapes, or none |

Both are centred on the origin. A blocked ray ends with the [event type](../guide/results.md#event-types) `Absorbed` and keeps its
field: leave these events out when you sum intensities. A ray that
misses the blade is [not absorbed](areas.md#rays-outside-the-area): in non-sequential tracing, use an `UnlimitedArea` for a blade
that nothing gets around.

A 20 µm × 50 µm opening:

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    behavior = rayx.SlitBehavior(
        slitArea=rayx.RectArea(width=0.02, height=0.05),
        beamstopArea=None,
    )
    ```

=== "C++"

    ```cpp
    const auto behavior = rayx::SlitBehavior{
        .slitArea     = rayx::RectArea{.width = 0.02, .height = 0.05},
        .beamstopArea = std::nullopt,
    };
    ```

[Place](../guide/placement.md#along-the-beam) a slit perpendicular to the beam. Local x is then the width of the opening and local z its
height.

### Diffraction

A slit always diffracts. Every ray that passes is deflected by a random angle, drawn from the Fraunhofer (far field) pattern of the opening. Its intensity stays the
same: the pattern appears in the number of rays. Behind a rectangle, the deflections in x and z are independent, each
following

$$
\left( \frac{\sin u}{u} \right)^2 \qquad u = \frac{\pi w \sin\theta}{\lambda}
$$

with $w$ the width or the height.

![traced angles behind a rectangular opening against the formula](../res/elements/slits-and-detectors-rectangle-light.svg#only-light)
![traced angles behind a rectangular opening against the formula](../res/elements/slits-and-detectors-rectangle-dark.svg#only-dark)
/// caption
400 000 rays at 100 eV through a width of 20 µm. Angles beyond 5 λ / width are never drawn
///

An `EllipseArea` diffracts as a circle of its `verticalDiameter`.

!!! warning "Circular openings diffract too little"
    The traced pattern is narrower than the Airy pattern, by a factor of $\sqrt 2$: the first dark ring lies at 0.86 instead of
    1.22 λ / diameter.

    ![traced angles behind a circular opening, narrower than the Airy pattern](../res/elements/slits-and-detectors-circle-light.svg#only-light)
    ![traced angles behind a circular opening, narrower than the Airy pattern](../res/elements/slits-and-detectors-circle-dark.svg#only-dark)

The central peak reaches to λ / width on either side. Diffraction matters when this is not small against the divergence of your beam.
The pattern is right only far behind the slit, well beyond the distance $w^2 / \lambda$:

| Width $w$ | 100 eV | 1 keV | 10 keV |
|---|---|---|---|
| 10 µm | 1240 µrad, beyond 8 mm | 124 µrad, beyond 8 cm | 12 µrad, beyond 0.8 m |
| 100 µm | 124 µrad, beyond 0.8 m | 12 µrad, beyond 8 m | 1.2 µrad, beyond 81 m |
| 1 mm | 12 µrad, beyond 81 m | 1.2 µrad, beyond 810 m | 0.12 µrad, beyond 8 km |

### Limits of the model

- **No interference between openings.** Each ray only knows the opening it passes. Behind a double slit, the number of rays shows no fringes.
  The sum of the rays' fields has them in the right places, but with wrong heights.
- **The beamstop does not diffract.** The pattern is always that of the whole opening.
- **The whole opening counts**, even if the beam is narrower. A thin beam through a wide opening is deflected too, by the wide opening's
  pattern.
- **Far field only.** Closer than $w^2 / \lambda$, the real pattern is about as wide as the opening, with fringes of its own.
- **Perpendicular to the beam only.** On a slit tilted to the grazing angle θ the deflections are too small: along x by a factor of
  $\sin\theta$, and in the plane of the tilt the shorter projection of the opening is ignored.

### A slit without diffraction

To only cut the beam:

- In sequential tracing, use a detector with the opening as its `area`. Rays that miss it end there.
- In non-sequential tracing, build the slit from blades with a gap between them. A blade that absorbs everything is a `SlitBehavior` whose
  `slitArea` and `beamstopArea` are the same.

## Detectors

`DetectorBehavior` has no fields. It changes neither direction nor field, and records where the rays cross its area.

Every element [records its hits](../guide/tracing.md#what-is-recorded), so you need no detector to see the beam on a mirror. Use one where there is
no other element: in a focus, behind the last element, or between two elements. Several in a row show how the beam develops.

Place it [perpendicular to the beam](../guide/placement.md#along-the-beam), usually with an `UnlimitedArea`: in sequential tracing,
rays that [miss the area](areas.md#rays-outside-the-area) do not reach the elements behind it.

Positions are in the detector's frame: x and z on its surface, y = 0. A detector has no pixels and no efficiency.

Reference: [`SlitBehavior`](../rayxLib/structrayx_1_1model__api_1_1SlitBehavior.md),
[`DetectorBehavior`](../rayxLib/structrayx_1_1model__api_1_1DetectorBehavior.md)
