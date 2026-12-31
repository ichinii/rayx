# Getting Started

rayx is a C++ library. A program uses it in three steps: it describes a beamline, traces it, and reads the events the
trace recorded. This page shows each, with a complete program you can build and run.

## Adding rayx to your project

rayx is built from source as part of your project, with CMake (3.25 or newer) and a C++20 compiler. With
`FetchContent`:

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_beamline CXX)
set(CMAKE_CXX_STANDARD 20)

include(FetchContent)
FetchContent_Declare(rayx
    GIT_REPOSITORY https://github.com/hz-b/rayx.git
    GIT_TAG        <a release tag or commit>)
FetchContent_MakeAvailable(rayx)

add_executable(my_beamline main.cpp)
target_link_libraries(my_beamline PRIVATE rayx::lib)
```

A git submodule with `add_subdirectory(rayx)` works the same way. [Using rayx in your project](02-How-to-install.md)
lists the options, how rayx finds its data, and what to do for a static build.

Include only `rayx/rayx.h`. Every other header lives under `rayx/detail/` and may move or change; those headers do
document the api, though: `rayx/detail/Model/model_api.h` the beamline, `rayx/detail/Tracer/Tracer.h` tracing,
`rayx/detail/Rays.h` the result.

## A first beamline

A point source, a gold mirror at 2 degrees grazing incidence 1 m downstream, and a detector another 1 m behind it,
facing the reflected beam:

```cpp
#include <algorithm>
#include <complex>
#include <cstdio>
#include <numbers>

#include <rayx/rayx.h>

int main() {
    // a point source: 10000 rays of 1 keV, 1 mrad divergence
    auto source         = rayx::PointSource{};
    source.numRays      = 10000;
    source.rayOrigin    = {0.0, 0.0, 0.0};
    source.rayAngle     = {rayx::UniformDistribution{.center = 0.0, .width = 1e-3}, rayx::UniformDistribution{.center = 0.0, .width = 1e-3}};
    source.rayEnergy    = 1000.0;
    source.polarization = {std::complex<double>(1, 0), std::complex<double>(0, 0)};  // horizontal

    const auto mirror = rayx::SurfaceElement{
        .area       = rayx::RectArea{.width = 50.0, .height = 200.0},
        .curvature  = rayx::FlatCurvature{},
        .slopeError = rayx::SlopeError{.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior   = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}},
    };

    const auto detector = rayx::SurfaceElement{
        .area       = rayx::UnlimitedArea{},
        .curvature  = rayx::FlatCurvature{},
        .slopeError = rayx::SlopeError{.saggitalRms = 0.0, .meridionalRms = 0.0},
        .behavior   = rayx::DetectorBehavior{},
    };

    // the source stands at the origin and emits along +z. The mirror comes 1 m behind it, at 2 degrees grazing, and sends the beam up.
    // The detector comes 1 m behind the mirror, facing the reflected beam
    const double grazing = 2.0 * std::numbers::pi / 180.0;
    const double across  = std::numbers::pi / 2.0;

    auto beamline = rayx::Beamline{};
    beamline.add("source", source);
    beamline.add("mirror", mirror, rayx::traceBeam(beamline)["source"].after(1000, rayx::BeamDirection::Up, grazing));
    beamline.add("detector", detector, rayx::traceBeam(beamline)["mirror"].after(1000, rayx::BeamDirection::Up, across));

    auto tracer     = rayx::Tracer();  // on the best device this build of rayx supports
    const auto rays = tracer.trace(beamline, rayx::TraceParams{
                                                 .seed            = 1,
                                                 .traceMode       = rayx::TraceModeSequential{},
                                                 .recordedObjects = std::nullopt,  // every object
                                                 .attrRecordMask  = rayx::RayAttrMask::All,
                                                 .maxBatchSize    = std::nullopt,
                                             });

    const auto arrived = std::ranges::count(rays.objectId, rays.idByName.at("detector"));
    std::printf("%d events, %d of them at the detector\n", rays.size(), static_cast<int>(arrived));

    rayx::writeCsv("events.csv", rays);
}
```

It prints `30000 events, 10000 of them at the detector`: each ray is recorded at the source, at the mirror and at the
detector.

## Describing a beamline

A `rayx::Beamline` is a list of objects, sources and elements, in the order the rays visit them. Sequential tracing,
the mode rayx implements, takes exactly one source, first.

- **Sources**: `PointSource` draws every ray's origin, direction and energy from distributions; `ProductSource` emits
  one ray per combination of given values; `SimpleUndulatorSource` and `DipoleSource` model those sources.
- **Elements**: a `SurfaceElement` is a surface (`curvature`), bounded by an `area`, that acts on the rays hitting it
  (`behavior`: mirror, foil, grating, zone plate, crystal, slit or detector).
- **Placement**: every object has a name and a `pose`, a position and three angles. The beam travels along +z with y up,
  and x points to the right as seen by whoever the beam travels towards. A source emits along its local +z, an element's
  surface lies in its local xz plane with the normal along local +y. `rayx::traceBeam` finds poses on the beam, as above:
  a distance, and angles that turn the object against the axes of the beam. Without angles a source emits along the beam,
  but an element has its edge to it: a slit or detector needs 90 degrees. A pose can also be written out:
  `{.position = {0, 0, 1000}, .pitch = grazing}` is the mirror's.
- **Deviations** from the `pose` are kept apart, in `offset` if they are deliberate, and in `misalignment` if they are
  flaws. Rays see both, `traceBeam` follows the plan.

`rayx/detail/Model/model_api.h` documents every field: its unit, its valid range and its rules. Keeping to them is up to your
program, rayx does not validate its input yet.

A beamline designed in RAY-UI can be imported instead:

```cpp
const auto beamline = rayx::importRml("my_beamline.rml");
```

Whatever rayx does not support in the file is skipped and reported in rayx's verbose log
(`rayx::setLogVerboseEnabled(true)`).

## Tracing

`rayx::Tracer` traces on one device, by default the best one this build of rayx supports: a CUDA GPU, else the CPU
with OpenMP, else a single CPU thread. `rayx::DeviceConfig` selects another. `TraceParams` sets

- `seed`: on one device, the same seed gives the same events, for any batch size; the cpu backends agree with each
  other up to round-off
- `recordedObjects`: the names of the objects whose events are recorded; `std::nullopt` records all of them
- `attrRecordMask`: which attributes of an event are recorded, e.g. `RayAttrMask::Position | RayAttrMask::Energy`

## Reading the result

`rayx::Rays` holds the recorded events, one column per attribute (`rays.positionX[i]`, `rays.energy[i]`, ...). An
event is a ray emitted at a source or hitting an element, and positions and directions are in that object's own frame.
The events at the mirror are those whose `objectId` is `rays.idByName.at("mirror")`. The image on a detector is in x and z, as in the plane of every element: x is
to the right and z up, and y is about 0. `rayx/detail/Rays.h` documents every attribute.

`rayx::writeCsv` writes them to a csv file, `rayx::writeH5` to an hdf5 file when rayx is built with HDF5; see
[rayx output](06-How-to-analyse_rayx_output.md).
