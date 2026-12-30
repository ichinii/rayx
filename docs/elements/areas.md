# Areas

The area is the outline of an element. It is centred on the local origin and lies in the local xz plane.

![rectangle, ellipse and trapezoid with their dimensions, seen from +y](../res/elements/areas-shapes-light.svg#only-light)
![rectangle, ellipse and trapezoid with their dimensions, seen from +y](../res/elements/areas-shapes-dark.svg#only-dark)
/// caption
Seen from +y, the side the beam arrives from; it travels towards +z
///

| Area | Field | Size along |
|---|---|---|
| `UnlimitedArea` | none | no outline, the surface never ends. Some convex shapes, such as a sphere, are [whole bodies](index.md#front-and-back) |
| `RectArea` | `width` | x |
| | `height` | z |
| `EllipseArea` | `horizontalDiameter` | x |
| | `verticalDiameter` | z |
| `TrapezoidArea` | `topWidth` | x, of the edge at z = −`height` / 2 |
| | `bottomWidth` | x, of the edge at z = +`height` / 2 |
| | `height` | z |

All are full sizes in mm and must be above 0. For a mirror, `height` is its length along the beam.

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    area = rayx.RectArea(width=50.0, height=200.0)
    ```

=== "C++"

    ```cpp
    const rayx::Area area = rayx::RectArea{.width = 50.0, .height = 200.0};
    ```

## Rays outside the area

- A ray outside the area **misses** the element. It is not absorbed: the element has no frame around it.
    - [Sequential](../guide/tracing.md#sequential) tracing: the ray ends, its last event is the one before.
    - [Non-sequential](../guide/tracing.md#non-sequential) tracing: it flies past, to the next element ahead.
- To absorb rays instead, use a [slit](slits-and-detectors.md#slits): its area is the blade, with a smaller opening.

## Curved surfaces

Only x and z of the hit are compared, not y. On a [curved surface](curvatures.md) the area is thus the outline seen
from +y, and lengths are measured along the tangent plane, not along the surface. Of a closed shape, only the
[half at the origin](index.md#front-and-back) is there.

At grazing incidence the beam's footprint is long: a beam of height $h$ covers $h / \sin\theta$ along z.

Reference: [`RectArea`](../rayxLib/structrayx_1_1model__api_1_1RectArea.md),
[`EllipseArea`](../rayxLib/structrayx_1_1model__api_1_1EllipseArea.md),
[`TrapezoidArea`](../rayxLib/structrayx_1_1model__api_1_1TrapezoidArea.md),
[`UnlimitedArea`](../rayxLib/structrayx_1_1model__api_1_1UnlimitedArea.md)
