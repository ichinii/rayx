# Your first beamline

This page builds a beamline, traces it, and reads the result: a point source, a gold mirror, and a detector.

![side view: the source, the mirror 1 m behind it at 2 degrees grazing, the detector another 1 m along the reflected beam](res/home/first-beamline-light.svg#only-light)
![side view: the source, the mirror 1 m behind it at 2 degrees grazing, the detector another 1 m along the reflected beam](res/home/first-beamline-dark.svg#only-dark)

## Get RAYX

=== "Python"

    !!! note "The Python program below does not run yet"
        `pip install rayx` gives RAYX 1.1, which has [another api](https://github.com/hz-b/rayx-python). The Python examples
        of these docs are a preview of the next one. To trace today, use C++.

=== "C++"

    RAYX is built from source as part of your project, with CMake 3.25 or newer and a C++20 compiler:

    ```cmake
    cmake_minimum_required(VERSION 3.25)
    project(my_beamline CXX)
    set(CMAKE_CXX_STANDARD 20)

    include(FetchContent)
    FetchContent_Declare(rayx
        GIT_REPOSITORY https://github.com/ichinii/rayx.git
        GIT_TAG        statically_typed_api_fix_curvatures_poseandgroup)  # hz-b/rayx still has the old api
    FetchContent_MakeAvailable(rayx)

    add_executable(my_beamline main.cpp)
    target_link_libraries(my_beamline PRIVATE rayx::lib)
    ```

    Save this as `CMakeLists.txt` and the program below as `main.cpp` beside it. Then build and run:

    ```bash
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    build/my_beamline
    ```

    [Installation](installation.md) has the options, and what to do for a static build.

## The program

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    # 10000 rays of 1 keV, spread over 1 mrad
    source = rayx.PointSource(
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

    mirror = rayx.SurfaceElement(
        area=rayx.RectArea(width=50.0, height=200.0),
        curvature=rayx.FlatCurvature(),
        slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
        behavior=rayx.MirrorBehavior(substrate=rayx.materials.bulk.Au, coating=[]),
    )

    detector = rayx.SurfaceElement(
        area=rayx.UnlimitedArea(),
        curvature=rayx.FlatCurvature(),
        slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
        behavior=rayx.DetectorBehavior(),
    )

    # the source stands at the origin and emits along +z
    beamline = rayx.Beamline()
    beamline.add("source", source)

    # the mirror 1 m behind it, hit at 2 degrees: it deflects the beam up
    up = rayx.BeamDirection.Up
    beam = rayx.trace_beam(beamline)
    beamline.add("mirror", mirror, beam["source"].after(1000, up, np.radians(2)))

    # the detector 1 m behind the mirror, across the reflected beam
    beam = rayx.trace_beam(beamline)
    beamline.add("detector", detector, beam["mirror"].after(1000, up, np.radians(90)))

    rays = rayx.Tracer().trace(
        beamline,
        rayx.TraceParams(
            seed=1,
            traceMode=rayx.TraceModeSequential(),
            recordedObjects=None,
            attrRecordMask=rayx.RayAttrMask.All,
            maxBatchSize=None,
        ),
    )

    # the part of the light that arrives: each ray starts with the intensity 1
    at = rays.object_id == rays.id_by_name["detector"]
    field = np.stack([rays.electric_field_x, rays.electric_field_y, rays.electric_field_z])
    arrived = (np.abs(field[:, at]) ** 2).sum() / source.numRays
    print(f"{len(rays.path_id)} events, {100 * arrived:.1f} % of the light reaches the detector")

    rayx.write_csv("events.csv", rays)
    ```

=== "C++"

    ```cpp
    #include <cmath>
    #include <cstdio>
    #include <numbers>

    #include <rayx/rayx.h>

    int main() {
        // 10000 rays of 1 keV, spread over 1 mrad
        const auto spread = rayx::UniformDistribution{.center = 0.0, .width = 1e-3};
        const auto source = rayx::PointSource{
            .numRays                   = 10000,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {spread, spread},
            .rayEnergy                 = 1000.0,
            .polarization              = {1.0, 0.0},
        };

        const auto mirror = rayx::SurfaceElement{
            .area       = rayx::RectArea{.width = 50.0, .height = 200.0},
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

        // the source stands at the origin and emits along +z
        auto beamline = rayx::Beamline{};
        beamline.add("source", source);

        // the mirror 1 m behind it, hit at 2 degrees: it deflects the beam up
        constexpr double DEG = std::numbers::pi / 180;
        const double up      = rayx::BeamDirection::Up;
        auto beam            = rayx::traceBeam(beamline);
        beamline.add("mirror", mirror, beam["source"].after(1000, up, 2 * DEG));

        // the detector 1 m behind the mirror, across the reflected beam
        beam = rayx::traceBeam(beamline);
        beamline.add("detector", detector, beam["mirror"].after(1000, up, 90 * DEG));

        const auto params = rayx::TraceParams{
            .seed            = 1,
            .traceMode       = rayx::TraceModeSequential{},
            .recordedObjects = std::nullopt,
            .attrRecordMask  = rayx::RayAttrMask::All,
            .maxBatchSize    = std::nullopt,
        };
        const auto rays = rayx::Tracer().trace(beamline, params);

        // the part of the light that arrives: each ray starts with the intensity 1
        const int detectorId = rays.idByName.at("detector");
        double arrived       = 0;
        for (int i = 0; i < rays.size(); ++i)
            if (rays.objectId[i] == detectorId)
                arrived += std::norm(rays.electricFieldX[i]) + std::norm(rays.electricFieldY[i])
                         + std::norm(rays.electricFieldZ[i]);
        arrived /= source.numRays;
        std::printf("%d events, %.1f %% of the light reaches the detector\n", rays.size(),
                    100 * arrived);

        rayx::writeCsv("events.csv", rays);
    }
    ```

It prints

```text
30000 events, 59.1 % of the light reaches the detector
```

Every ray hits both elements, so the loss is what the gold absorbs.

## What it does

**Describe.** A [`Beamline`](guide/index.md) is a list of objects in the order the rays visit them. A
[source](sources/index.md) says which rays start. An [element](elements/index.md) is a surface: its area, its curvature,
its slope errors, and its behavior, here a [mirror](elements/mirrors.md) and a
[detector](elements/slits-and-detectors.md#detectors).

**Place.** Objects are placed along the beam, one after the other: `trace_beam` follows it, and `after` puts the next object at a distance
and an angle. [Placing objects](guide/placement.md) explains the angles, [Building along the beam](guide/beam.md) the rest.

**Trace.** The [`Tracer`](guide/tracing.md) runs on the best device there is: an NVIDIA GPU, all cores of the CPU, or one
thread.

**Read.** Every ray at every object is one *event*, one row of the result. These are the three events of the first ray:

| `path_event_id` | at | position x, y, z [mm] | $\lvert E \rvert^2$ |
|---|---|---|---|
| 0 | source | 0, 0, 0 | 1 |
| 1 | mirror | −0.38, 0, −7.53 | 0.588 |
| 2 | detector | −0.76, 0, 0.53 | 0.588 |

Positions are in the frame of the object. [Results](guide/results.md) describes all columns.

## Next

- Try it: make the mirror steeper, or replace gold by `Si`. How much light is left?
- [How RAYX works](guide/index.md), the ideas behind all this
- [Recipes](guide/recipes.md): scan an energy, find a focus, make a large trace fit into memory
- [Coming from RAY-UI](guide/ray-ui.md): import a beamline you already have
- [Limitations](limitations.md), before you rely on a result
