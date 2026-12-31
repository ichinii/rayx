# Poses

What [`after`](placement.md) computes is a `Pose`: a position and three angles in the global frame. The beamline stores only that. It does not
remember the distance, nor the beam:

```mermaid
graph LR
  B["trace_beam<br/>the beam at m1"] --> A["after<br/>distance and angles"]
  A --> P["Pose<br/>global"]
  H["written by hand"] --> P
  P --> C["Beamline<br/>name, object, pose"]
  C --> T["Tracer"]
```

So everything also works without the beam.

## By hand

| Field | Turns | Unit |
|---|---|---|
| `position` | | mm |
| `pitch` | z to y | rad |
| `yaw` | z to x | rad |
| `roll` | x to y | rad |

![roll turns x to y, pitch turns z to y and yaw turns z to x](../res/guide/poses-angles-light.svg#only-light)
![roll turns x to y, pitch turns z to y and yaw turns z to x](../res/guide/poses-angles-dark.svg#only-dark)

An object is turned by `pitch` first, then `yaw`, then `roll`, always about the global axes. While the beam still travels along +z, `pitch` is
the `grazing` of `after`, and `roll` its `direction`. These two are the same:

=== "Python"

    ```python
    # preview, not released yet
    # 10 m behind the source, deflects up
    trace_beam(beamline)["source"].after(10000, BeamDirection.Up, np.radians(2))
    rayx.Pose(position=(0, 0, 10000), pitch=np.radians(2))
    ```

=== "C++"

    ```cpp
    // 10 m behind the source, deflects up
    traceBeam(beamline)["source"].after(10000, BeamDirection::Up, 2 * DEG);
    rayx::Pose{.position = {0, 0, 10000}, .pitch = 2 * DEG};
    ```

Behind the first mirror the numbers get unhandy: that is what the beam is for. In [this beamline](beam.md#step-by-step), the detector is at
(−261.68, 557.57, 17973.7) mm with a `pitch` of 94.01°, a `yaw` of −2.99° and a `roll` of 0.21°.

If you prefer other numbers, `to_pose` takes a position and a unit quaternion, or a 4×4 matrix. A quaternion follows the right hand rule, so
+2° about x is a `pitch` of −2°.

## In the beamline

`add` stores the object under its name. `beamline["m1"]` finds it again:

| Field of `beamline["m1"]` | |
|---|---|
| `object` | the source or element. It does not know where it is |
| `pose` | where it is planned to be |
| `offset` | a deliberate deviation from the plan, such as a step of a scan |
| `misalignment` | an error, such as a mirror that is not mounted exactly |

## Offset and misalignment

Both are poses along the axes of the object itself: `position.y` of an element moves it along its normal, and `pitch` adds to its grazing angle.

=== "Python"

    ```python
    # preview, not released yet
    # 0.1 mm along its normal, and 0.001 degrees too steep
    beamline["m1"].misalignment = rayx.Pose(position=(0, 0.1, 0), pitch=np.radians(0.001))
    ```

=== "C++"

    ```cpp
    // 0.1 mm along its normal, and 0.001 degrees too steep
    beamline["m1"].misalignment = {.position = {0, 0.1, 0}, .pitch = 0.001 * DEG};
    ```

The rays of a [`Tracer`](tracing.md) see both. `trace_beam` follows the plan, so what you place behind a misaligned mirror stands where it was
planned. `trace_beam(beamline, actual=True)` follows the objects where they really are.

## From local to global { #local-to-global }

[Recorded events](results.md) are in the frame of the object they happened at. `global_transform(beamline["m1"])` is the 4×4 matrix that brings
them to the global frame: multiply it with $(x, y, z, 1)$ for a position, with $(x, y, z, 0)$ for a direction. It includes `offset` and
`misalignment`.

![the columns of the transform are the local axes and the position of the element in the global frame](../res/guide/poses-columns-light.svg#only-light)
![the columns of the transform are the local axes and the position of the element in the global frame](../res/guide/poses-columns-dark.svg#only-dark)

numpy indexes `m[row, column]`, so local y is `m[:3, 1]`. glm indexes `m[column][row]`, so local y is `m[1]`.

## Coming from other programs

| | RAYX | [SHADOW](https://goldberg.lbl.gov/papers/SanchezdelRio_srXiv2406.04079v1.pdf) | [xrt](https://xrt.readthedocs.io/raycing-intro.html) |
|---|---|---|---|
| along the beam | z | y | y |
| up, surface normal | y | z | z |

- **xrt**: its $(x, y, z)$ is $(-x, z, y)$ in RAYX.
- **RAY-UI**: its azimuthal angle χ is `direction`. [`import_rml`](ray-ui.md) computes the poses for you.

Reference: [`Pose`](../rayxLib/structrayx_1_1model__api_1_1Pose.md), [`Child`](../rayxLib/structrayx_1_1model__api_1_1Child.md),
[`Beamline`](../rayxLib/structrayx_1_1model__api_1_1Beamline.md)
