# Placing objects

You place objects along the beam: *2 m after `m1`, at 2° to the beam, deflecting up*. RAYX follows the beam and computes where that is.

=== "Python"

    ```python
    # preview, not released yet
    Up, Right = rayx.BeamDirection.Up, rayx.BeamDirection.Right

    beam = rayx.trace_beam(beamline)
    pose = beam["m1"].after(2000, Up, np.radians(2))
    beamline.add("m2", mirror, pose)
    ```

=== "C++"

    ```cpp
    using rayx::BeamDirection;

    const auto beam = rayx::traceBeam(beamline);
    const auto pose = beam["m1"].after(2000, BeamDirection::Up, 2 * DEG);
    beamline.add("m2", mirror, pose);
    ```

| Page | Answers |
|---|---|
| This one | Which coordinates are there, and which angles does an object need? |
| [Building along the beam](beam.md) | How do I build a whole beamline, step by step? |
| [Poses](poses.md) | What is stored in the end? How do I place something without the beam, or misalign it? |

## Coordinates

**The beam travels along +z, y is up and x is to the right**, as you see it when the beam comes towards you. All figures are drawn this way.
Distances are in mm, angles in rad.

The beam carries these axes along: when a mirror deflects it, they turn with it. So *up* and *right* have a meaning everywhere on the beam.

## Sources and elements { #start }

An object that you do not turn has the axes of the beam. What that means depends on the object:

![left, a source: it emits along its z axis. Right, an element: its surface is its xz plane, its normal is y, so the beam along z runs along the surface](../res/guide/placement-start-light.svg#only-light)
![left, a source: it emits along its z axis. Right, an element: its surface is its xz plane, its normal is y, so the beam along z runs along the surface](../res/guide/placement-start-dark.svg#only-dark)

- **A source is ready.** It emits along its z, so along the beam.
- **An element lies flat along the beam**, with its edge to it. It always has to be turned, also a detector or a slit.

## The three angles { #angles }

`after(distance, direction, grazing, spin)` turns the object, in this order. Each angle is 0 if you leave it out:

![an element without angles, then turned about the beam by direction, about its own x axis by grazing, and about its own y axis by spin](../res/guide/placement-angles-light.svg#only-light)
![an element without angles, then turned about the beam by direction, about its own x axis by grazing, and about its own y axis by spin](../res/guide/placement-angles-dark.svg#only-dark)
/// caption
Orange: the axis it turns about. Dashed: the element before the turn. Here `direction` = −40°, `grazing` = 25°, `spin` = 40°
///

| | Angle | For |
|---|---|---|
| 1 | `direction` | the side: where a mirror deflects the beam to, where the z axis of a slit or detector points to |
| 2 | `grazing` | the [angle](../reference/glossary.md#grazing-angle) between the beam and the surface, from 0 to 90° |
| 3 | `spin` | rarely needed: turns an element within its surface, such as the lines of a grating. Clockwise if you look at its front |

`direction` counts from up towards the left. `BeamDirection` has names for the four sides, any angle between them works too:

![seen against the beam, which comes out of the page: up is 0 degrees, left 90, down 180 and right minus 90](../res/guide/placement-directions-light.svg#only-light)
![seen against the beam, which comes out of the page: up is 0 degrees, left 90, down 180 and right minus 90](../res/guide/placement-directions-dark.svg#only-dark)

## Mirrors

`direction` is the side they deflect to, `grazing` the angle θ of the beam to the surface. The beam turns by 2θ:

![a mirror that deflects the beam up, and one that deflects it to the right, both at the grazing angle theta](../res/guide/placement-mirror-light.svg#only-light)
![a mirror that deflects the beam up, and one that deflects it to the right, both at the grazing angle theta](../res/guide/placement-mirror-dark.svg#only-dark)

=== "Python"

    ```python
    # preview, not released yet
    beam["m1"].after(2000, Up, np.radians(2))
    beam["m1"].after(2000, Right, np.radians(2))
    ```

=== "C++"

    ```cpp
    beam["m1"].after(2000, BeamDirection::Up, 2 * DEG);
    beam["m1"].after(2000, BeamDirection::Right, 2 * DEG);
    ```

[Gratings](../elements/gratings.md), [zone plates](../elements/zone-plates.md) and [crystals](../elements/crystals.md) are placed the same
way. `grazing` is the angle at which the beam arrives, the element decides at which one it leaves.

!!! note "Sideways, local x is vertical"
    Light that is polarized horizontally is s-polarized on a mirror that deflects up or down, but p-polarized on one that deflects left or
    right.

## Detectors and foils

They stand across the beam, so they need 90°. Without it, the beam passes along their edge and never hits them:

![without angles a detector lies along the beam, which passes its edge; at 90 degrees it stands across the beam and is hit](../res/guide/placement-detector-light.svg#only-light)
![without angles a detector lies along the beam, which passes its edge; at 90 degrees it stands across the beam and is hit](../res/guide/placement-detector-dark.svg#only-dark)

=== "Python"

    ```python
    # preview, not released yet
    beam["m1"].after(2000, Up, np.pi / 2)
    ```

=== "C++"

    ```cpp
    beam["m1"].after(2000, BeamDirection::Up, 90 * DEG);
    ```

With `Up`, x of the detector is to the right and its z is up. So `position_x` and `position_z` of the [result](results.md) are the image as
you see it. Its y points against the beam.

## Slits

Like detectors. The `width` of the opening is along x, its `height` along z. `direction` turns the slit about the beam:

![a slit across the beam, and one that is turned about the beam by 30 degrees to the left](../res/guide/placement-slit-light.svg#only-light)
![a slit across the beam, and one that is turned about the beam by 30 degrees to the left](../res/guide/placement-slit-dark.svg#only-dark)

=== "Python"

    ```python
    # preview, not released yet
    beam["m1"].after(2000, Up, np.pi / 2)
    beam["m1"].after(2000, np.radians(30), np.pi / 2)
    ```

=== "C++"

    ```cpp
    beam["m1"].after(2000, BeamDirection::Up, 90 * DEG);
    beam["m1"].after(2000, 30 * DEG, 90 * DEG);
    ```

## Sources

The first source needs no place: it stands at the origin and emits along +z. Another one on the beam, such as a laser for the alignment,
needs only the distance. With angles it is tilted:

![a source without angles emits along the beam, one at 30 degrees is tilted up](../res/guide/placement-source-light.svg#only-light)
![a source without angles emits along the beam, one at 30 degrees is tilted up](../res/guide/placement-source-dark.svg#only-dark)

=== "Python"

    ```python
    # preview, not released yet
    beamline.add("source", source)
    beamline.add("laser", laser, beam["m1"].after(500))
    ```

=== "C++"

    <!-- no-check -->

    ```cpp
    beamline.add("source", source);
    beamline.add("laser", laser, beam["m1"].after(500));
    ```

Several sources need [non-sequential tracing](tracing.md#non-sequential).

Reference: [`BeamHit::after`](../rayxLib/structrayx_1_1BeamHit.md), [`BeamDirection`](../rayxLib/structrayx_1_1BeamDirection.md)
