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
        GIT_TAG        statically_typed_api)  # hz-b/rayx still has the old api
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


    def place(position, direction, toward, grazing):
        """transform of a surface that the beam meets at a grazing angle, facing the side `toward`"""
        d = np.asarray(direction) / np.linalg.norm(direction)
        u = np.asarray(toward) - np.dot(toward, d) * d
        u /= np.linalg.norm(u)
        y = np.cos(grazing) * u - np.sin(grazing) * d
        z = np.cos(grazing) * d + np.sin(grazing) * u
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = np.cross(y, z), y, z, position
        return m


    # 10000 rays of 1 keV from the origin along +z, spread over 1 mrad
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

    # a gold mirror, 1 m behind the source, hit at 2 degrees: it deflects the beam upwards
    up = (0, 1, 0)
    grazing = np.radians(2)
    mirror_position = np.array([0, 0, 1000])
    mirror = rayx.SurfaceElement(
        globalTransform=place(mirror_position, (0, 0, 1), up, grazing),
        area=rayx.RectArea(width=50.0, height=200.0),
        curvature=rayx.FlatCurvature(),
        slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
        behavior=rayx.MirrorBehavior(substrate=rayx.materials.bulk.Au, coating=[]),
    )

    # a detector, 1 m further along the reflected beam and perpendicular to it
    beam = np.array([0, np.sin(2 * grazing), np.cos(2 * grazing)])
    detector = rayx.SurfaceElement(
        globalTransform=place(mirror_position + 1000 * beam, beam, up, np.pi / 2),
        area=rayx.UnlimitedArea(),
        curvature=rayx.FlatCurvature(),
        slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
        behavior=rayx.DetectorBehavior(),
    )

    beamline = rayx.Beamline(objects=[source, mirror, detector])

    rays = rayx.Tracer().trace(
        beamline,
        rayx.TraceParams(
            seed=1,
            traceMode=rayx.TraceModeSequential(),
            objectRecordMask=[],
            attrRecordMask=rayx.RayAttrMask.All,
            maxBatchSize=None,
        ),
    )

    # the part of the light that arrives: each ray starts with the intensity 1
    field = np.stack([rays.electric_field_x, rays.electric_field_y, rays.electric_field_z])
    intensity = (np.abs(field) ** 2).sum(axis=0)
    arrived = intensity[rays.object_id == 2].sum() / source.numRays
    print(f"{len(rays.path_id)} events, {100 * arrived:.1f} % of the light reaches the detector")

    rayx.write_csv("events.csv", rays)
    ```

=== "C++"

    ```cpp
    #include <cmath>
    #include <cstdio>
    #include <numbers>

    #include <rayx/rayx.h>

    // transform of a surface that the beam meets at a grazing angle, facing the side `toward`
    glm::dmat4 place(glm::dvec3 position, glm::dvec3 direction, glm::dvec3 toward, double grazing) {
        const auto d = glm::normalize(direction);
        const auto u = glm::normalize(toward - glm::dot(toward, d) * d);
        const auto y = std::cos(grazing) * u - std::sin(grazing) * d;
        const auto z = std::cos(grazing) * d + std::sin(grazing) * u;
        return glm::dmat4(glm::dvec4(glm::cross(y, z), 0), glm::dvec4(y, 0), glm::dvec4(z, 0),
                          glm::dvec4(position, 1));
    }

    int main() {
        // 10000 rays of 1 keV from the origin along +z, spread over 1 mrad
        const auto spread = rayx::UniformDistribution{.center = 0.0, .width = 1e-3};
        const auto source = rayx::PointSource{
            .globalTransform           = glm::dmat4(1.0),
            .numRays                   = 10000,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {spread, spread},
            .rayEnergy                 = 1000.0,
            .polarization              = {1.0, 0.0},
        };

        // a gold mirror, 1 m behind the source, hit at 2 degrees: it deflects the beam upwards
        const auto up             = glm::dvec3(0, 1, 0);
        const double grazing      = 2.0 * std::numbers::pi / 180.0;
        const auto mirrorPosition = glm::dvec3(0, 0, 1000);
        const auto mirror         = rayx::SurfaceElement{
            .globalTransform = place(mirrorPosition, {0, 0, 1}, up, grazing),
            .area            = rayx::RectArea{.width = 50.0, .height = 200.0},
            .curvature       = rayx::FlatCurvature{},
            .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior        = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au,
                                                    .coating   = {}},
        };

        // a detector, 1 m further along the reflected beam and perpendicular to it
        const auto beam     = glm::dvec3(0, std::sin(2 * grazing), std::cos(2 * grazing));
        const auto detector = rayx::SurfaceElement{
            .globalTransform = place(mirrorPosition + 1000.0 * beam, beam, up, std::numbers::pi / 2),
            .area            = rayx::UnlimitedArea{},
            .curvature       = rayx::FlatCurvature{},
            .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior        = rayx::DetectorBehavior{},
        };

        const auto beamline = rayx::Beamline{.objects = {source, mirror, detector}};
        const auto params   = rayx::TraceParams{
            .seed             = 1,
            .traceMode        = rayx::TraceModeSequential{},
            .objectRecordMask = {},
            .attrRecordMask   = rayx::RayAttrMask::All,
            .maxBatchSize     = std::nullopt,
        };
        const auto rays = rayx::Tracer().trace(beamline, params);

        // the part of the light that arrives: each ray starts with the intensity 1
        double arrived = 0;
        for (int i = 0; i < rays.size(); ++i) {
            if (rays.objectId[i] != 2) continue;
            arrived += std::norm(rays.electricFieldX[i]) + std::norm(rays.electricFieldY[i])
                     + std::norm(rays.electricFieldZ[i]);
        }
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

**Place.** Each object has a `globalTransform`: its columns are the object's local x, y and z axis and its position. The
beam travels along +z, the normal of an element is its local +y. [Placing objects](guide/placement.md) explains it, and
the function `place`.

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
