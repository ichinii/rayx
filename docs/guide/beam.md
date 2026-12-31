# Building along the beam

`trace_beam` follows one ideal ray through the beamline: from the source along its z axis, from element to element, without any losses. You
place the next object on it, trace the beam again, and so on.

## Step by step

A source, two mirrors and a detector:

![four steps: the beam of the source alone, then with a first mirror that deflects it up, a second one that deflects it to the left, and a detector across the beam](../res/guide/beam-steps-light.svg#only-light)
![four steps: the beam of the source alone, then with a first mirror that deflects it up, a second one that deflects it to the left, and a detector across the beam](../res/guide/beam-steps-dark.svg#only-dark)
/// caption
The beam as `trace_beam` finds it, with shorter distances and larger angles than below
///

??? example "The objects"

    === "Python"

        ```python
        # preview, not released yet
        import numpy as np
        import rayx

        spread = rayx.UniformDistribution(center=0.0, width=1e-4)
        source = rayx.PointSource(
            numRays=1000,
            originShiftAlongDirection=0.0,
            rayOrigin=(0.0, 0.0, 0.0),
            rayAngle=(spread, spread),
            rayEnergy=400.0,
            polarization=(1.0, 0.0),
        )
        flat = dict(
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
        )
        mirror = rayx.SurfaceElement(
            area=rayx.RectArea(width=50.0, height=300.0),
            behavior=rayx.MirrorBehavior(substrate=rayx.materials.bulk.Au, coating=[]),
            **flat,
        )
        detector = rayx.SurfaceElement(
            area=rayx.UnlimitedArea(), behavior=rayx.DetectorBehavior(), **flat
        )
        ```

    === "C++"

        ```cpp
        constexpr double DEG = std::numbers::pi / 180;

        const auto spread = rayx::UniformDistribution{.center = 0.0, .width = 1e-4};
        const auto source = rayx::PointSource{
            .numRays                   = 1000,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {spread, spread},
            .rayEnergy                 = 400.0,
            .polarization              = {1.0, 0.0},
        };
        const auto mirror = rayx::SurfaceElement{
            .area       = rayx::RectArea{.width = 50.0, .height = 300.0},
            .curvature  = rayx::FlatCurvature{},
            .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior   = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au,
                                               .coating   = {}},
        };
        const auto detector = rayx::SurfaceElement{
            .area       = rayx::UnlimitedArea{},
            .curvature  = rayx::FlatCurvature{},
            .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior   = rayx::DetectorBehavior{},
        };
        ```

=== "Python"

    ```python
    # preview, not released yet
    from rayx import BeamDirection, trace_beam

    beamline = rayx.Beamline()

    # 1. at the origin, along +z
    beamline.add("source", source)

    # 2. 10 m after the source, deflects up
    beam = trace_beam(beamline)
    beamline.add("m1", mirror, beam["source"].after(10000, BeamDirection.Up, np.radians(2)))

    # 3. 3 m after m1, deflects left
    beam = trace_beam(beamline)
    beamline.add("m2", mirror, beam["m1"].after(3000, BeamDirection.Left, np.radians(1.5)))

    # 4. 5 m after m2, across the beam
    beam = trace_beam(beamline)
    beamline.add("detector", detector, beam["m2"].after(5000, BeamDirection.Up, np.pi / 2))

    print(trace_beam(beamline))
    ```

=== "C++"

    ```cpp
    using rayx::BeamDirection, rayx::traceBeam;

    auto beamline = rayx::Beamline{};

    // 1. at the origin, along +z
    beamline.add("source", source);

    // 2. 10 m after the source, deflects up
    auto beam = traceBeam(beamline);
    beamline.add("m1", mirror, beam["source"].after(10000, BeamDirection::Up, 2 * DEG));

    // 3. 3 m after m1, deflects left
    beam = traceBeam(beamline);
    beamline.add("m2", mirror, beam["m1"].after(3000, BeamDirection::Left, 1.5 * DEG));

    // 4. 5 m after m2, across the beam
    beam = traceBeam(beamline);
    beamline.add("detector", detector, beam["m2"].after(5000, BeamDirection::Up, 90 * DEG));

    std::cout << traceBeam(beamline);
    ```

It prints the beam, with angles in degrees. *Head on* is 90°:

```text
m1           10000.0 mm  up        2.0000
m2            3000.0 mm  left      1.5000
detector      5000.0 mm  head on
```

- **Names** are yours: a to z, 0 to 9 and _, each one once. The [result](results.md) uses them, too.
- **`mirror` stands in the beamline twice.** An object is copied when you add it, only its name and its place are new.
- **`beam["m1"]`** is the beam at `m1`. The distance counts from there, along the beam that leaves it.
- **What deflects needs an [area](../elements/areas.md).** An endless mirror could cross the beam a second time, so `trace_beam` refuses it.
- **The order** in which you add objects is the one in which [sequential tracing](tracing.md#sequential) visits them.

## If an object is missed

Without its 90°, the detector lies along the beam, see [Placing objects](placement.md#start). The table says so, and `beam["detector"]` is
an error, so nothing gets placed behind it by mistake:

```text
m1           10000.0 mm  up        2.0000
m2            3000.0 mm  left      1.5000
detector      missed
(a sequential trace ends at detector)
```

If the beam hits an element several times, `beam["m1"]` is an error, too. `beam.hits_on("m1")` returns all these hits.

## Placing at a focus

A narrow bundle of rays around the beam tells where it is focused. Behind a mirror that focuses:

=== "Python"

    ```python
    # preview, not released yet
    beam = trace_beam(beamline)
    focus = beam["toroid"].focus()
    beamline.add("screen", detector,
                 beam["toroid"].after(focus.vertical(), BeamDirection.Up, np.pi / 2))
    ```

=== "C++"

    <!-- no-check -->

    ```cpp
    beam             = traceBeam(beamline);
    const auto focus = beam["toroid"].focus();
    beamline.add("screen", detector,
                 beam["toroid"].after(focus.vertical(), BeamDirection::Up, 90 * DEG));
    ```

| Distance to | Method |
|---|---|
| the focus of one direction | `vertical()`, `horizontal()`, `along(direction)` |
| the two focal lines, wherever they point | `lines()` |
| the roundest and the smallest spot between them | `round()`, `smallest()`. They use the angles that the source emits |

There may be none: behind a flat mirror, `after` then throws an error.

!!! note "An ideal, narrow beam"
    The size of the source, aberrations and the edges of mirrors can move the smallest real spot. Trace rays to
    [find it](recipes.md#find-the-focus).

## Where the beam divides

At a grating or a zone plate, the beam goes into the `diffractionOrder` of the element, at the energy of the source, the middle one if there
are several. To follow another order or energy:

=== "Python"

    ```python
    # preview, not released yet
    zero = trace_beam(beamline, rayx.BeamParams(choose={"grating": 0}))
    soft = trace_beam(beamline, rayx.BeamParams(energy=200.0))
    ```

=== "C++"

    <!-- no-check -->

    ```cpp
    const auto zero = traceBeam(beamline, {.choose = {{"grating", 0}}});
    const auto soft = traceBeam(beamline, {.energy = 200.0});
    ```

## Changing a beamline

`pose_with` gives the pose of an element with some of its coordinates changed. What stands behind it stays where it is, so place it again:

=== "Python"

    ```python
    # preview, not released yet
    m2 = trace_beam(beamline)["m2"]
    beamline["m2"].pose = m2.pose_with(rayx.BeamChange(grazing=np.radians(1)))

    m2 = trace_beam(beamline)["m2"]
    beamline["detector"].pose = m2.after(5000, BeamDirection.Up, np.pi / 2)
    ```

=== "C++"

    ```cpp
    beam                = traceBeam(beamline);
    beamline["m2"].pose = beam["m2"].poseWith({.grazing = 1 * DEG});

    beam                      = traceBeam(beamline);
    beamline["detector"].pose = beam["m2"].after(5000, BeamDirection::Up, 90 * DEG);
    ```

An object in between is added with the name of the one before it, so that the order for sequential tracing is right:

=== "Python"

    ```python
    # preview, not released yet
    pose = trace_beam(beamline)["m1"].after(1000, BeamDirection.Up, np.pi / 2)
    beamline.add("monitor", detector, pose, rayx.AddParams(after="m1"))
    ```

=== "C++"

    ```cpp
    const auto pose = traceBeam(beamline)["m1"].after(1000, BeamDirection::Up, 90 * DEG);
    beamline.add("monitor", detector, pose, {.after = "m1"});
    ```

## Reading the beam

Everything `trace_beam` knows about a hit:

| Of `beam["m1"]` | |
|---|---|
| `coordinates` | `distance` from the last hit, `direction`, `grazing`, `spin`, and `hitX`, `hitZ`: the point that is hit, in mm from the element's origin |
| `incoming`, `outgoing` | the beam before and behind: `position`, `forward`, `right`, `up()`, all global |
| `blocked` | a real ray would end here: at the blade of a slit or the back of an element |

`beam.hits` lists all hits, `beam.missed` the elements that the beam does not hit.

`after` also takes these coordinates, for an element that is hit off its origin. `outgoing.toward(target, distance)` finds the ones of a
mirror that sends the beam to a given point.

Reference: [`BeamPath`](../rayxLib/structrayx_1_1BeamPath.md), [`BeamHit`](../rayxLib/structrayx_1_1BeamHit.md),
[`BeamFocus`](../rayxLib/structrayx_1_1BeamFocus.md), [`BeamParams`](../rayxLib/structrayx_1_1BeamParams.md)
