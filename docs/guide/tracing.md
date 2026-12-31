# Tracing

A `Tracer` belongs to one device and traces any number of beamlines on it. `TraceParams` sets the mode, the seed and
what is recorded.

??? example "The beamline of the examples on this page"

    === "Python"

        ```python
        # preview, not released yet
        import numpy as np
        import rayx

        source = rayx.PointSource(
            numRays=10000,
            originShiftAlongDirection=0.0,
            rayOrigin=(0.0, 0.0, 0.0),
            rayAngle=(rayx.UniformDistribution(center=0.0, width=1e-3), 0.0),
            rayEnergy=1000.0,
            polarization=(1.0, 0.0),
        )
        detector = rayx.SurfaceElement(
            area=rayx.UnlimitedArea(),
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
            behavior=rayx.DetectorBehavior(),
        )

        beamline = rayx.Beamline()
        beamline.add("source", source)
        # across the beam, 1 m behind the source
        beam = rayx.trace_beam(beamline)
        beamline.add("detector", detector,
                     beam["source"].after(1000, rayx.BeamDirection.Up, np.pi / 2))
        ```

    === "C++"

        ```cpp
        const auto source = rayx::PointSource{
            .numRays                   = 10000,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {rayx::UniformDistribution{.center = 0.0, .width = 1e-3}, 0.0},
            .rayEnergy                 = 1000.0,
            .polarization              = {1.0, 0.0},
        };
        const auto detector = rayx::SurfaceElement{
            .area       = rayx::UnlimitedArea{},
            .curvature  = rayx::FlatCurvature{},
            .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior   = rayx::DetectorBehavior{},
        };

        auto beamline = rayx::Beamline{};
        beamline.add("source", source);
        // across the beam, 1 m behind the source
        const auto beam = rayx::traceBeam(beamline);
        beamline.add("detector", detector,
                     beam["source"].after(1000, rayx::BeamDirection::Up, std::numbers::pi / 2));
        ```

=== "Python"

    ```python
    # preview, not released yet
    params = rayx.TraceParams(
        seed=42,
        traceMode=rayx.TraceModeSequential(),
        recordedObjects=None,
        attrRecordMask=rayx.RayAttrMask.All,
        maxBatchSize=None,
    )
    tracer = rayx.Tracer()
    rays = tracer.trace(beamline, params)
    ```

=== "C++"

    ```cpp
    const auto params = rayx::TraceParams{
        .seed            = 42,
        .traceMode       = rayx::TraceModeSequential{},
        .recordedObjects = std::nullopt,
        .attrRecordMask  = rayx::RayAttrMask::All,
        .maxBatchSize    = std::nullopt,
    };
    auto tracer     = rayx::Tracer();
    const auto rays = tracer.trace(beamline, params);
    ```

| Field | Meaning |
|---|---|
| `seed` | start of the random numbers, see [Seed](#seed) |
| `traceMode` | [`TraceModeSequential`](#sequential) or [`TraceModeNonSequential`](#non-sequential) |
| `recordedObjects` | the names of the objects whose events are recorded. `None`, in C++ `std::nullopt`, records all, see [What is recorded](#what-is-recorded) |
| `attrRecordMask` | the columns to record. There is no default: left out in C++, nothing is recorded and the result is empty |
| `maxBatchSize` | rays per batch, see [Batches](#batches) |

The result is described in [Results](results.md).

## Which mode

![four rays through two facing mirrors, traced sequentially and non-sequentially](../res/guide/tracing-modes-light.svg#only-light)
![four rays through two facing mirrors, traced sequentially and non-sequentially](../res/guide/tracing-modes-dark.svg#only-dark)
/// caption
The same source and elements in both modes, seen from the side
///

| Ray | Sequential | Non-sequential |
|---|---|---|
| green, misses a mirror | ends there | goes on to the detector |
| blue, hits each mirror once | reaches the detector | the same |
| orange, hits M1 twice | passes through M1 the second time | bounces again |

### Sequential

Each ray visits the elements in the order of the list, each at most once, and ends at the first one it misses. Use it for
beamlines with one intended path. It is the faster mode, it does not search for the next element.

- Exactly one source, and it comes first in the list.
- Only the next element in the list counts. Whatever else stands in the way is ignored.

### Non-sequential

Each ray goes on to the nearest element ahead of it, any number of times, until nothing is ahead or it is absorbed. Elements
[absorb rays from behind](../elements/index.md#front-and-back). Use it for
stray light, multiple reflections, several sources, or a beam of which parts hit different elements. RAYX never splits a
ray.

- There may be any number of sources. The order of the objects matters only for elements at the same place, such as a detector in the
  plane of a slit: a ray hits them one after the other, as they are listed. List a detector on a mirror before the mirror.
- `maxEvents` limits the events of a path, the emission included; it must be at least 1. By default it is 8 + 2 × the
  number of objects. A ray that would still hit something at the limit ends with the event `TooManyEvents`: if you see it,
  raise the limit.

=== "Python"

    ```python
    # preview, not released yet
    params.traceMode = rayx.TraceModeNonSequential(maxEvents=50)
    ```

=== "C++"

    ```cpp
    auto nonSequential      = params;
    nonSequential.traceMode = rayx::TraceModeNonSequential{.maxEvents = 50};
    ```

## Devices

| `DeviceType` | Runs on | Available if |
|---|---|---|
| `Cuda` | an NVIDIA GPU | RAYX is [built with CUDA](../installation.md) and a GPU is found |
| `CpuParallel` | all CPU threads | RAYX is built with OpenMP |
| `CpuSerial` | one CPU thread | always |

`Tracer()` takes the first of these that is available. Without a GPU it uses the CPU without a message. If you need the GPU,
ask for `DeviceType.Gpu`: that throws `InvalidInputError` instead of falling back. `DeviceType.Cpu` means the best CPU
type.

=== "Python"

    ```python
    # preview, not released yet
    devices = rayx.DeviceConfig()
    for i in range(devices.device_count()):
        print(i, devices.device_type(i), devices.device_name(i))
    print("used by default:", devices.selected_device_index())

    # the best CPU device
    tracer = rayx.Tracer(rayx.DeviceConfig(rayx.DeviceType.Cpu))
    # by index in the list above
    tracer = rayx.Tracer(rayx.DeviceConfig().select_device(1))
    ```

=== "C++"

    ```cpp
    const auto devices = rayx::DeviceConfig();
    for (size_t i = 0; i < devices.deviceCount(); ++i)
        std::cout << i << " " << devices.deviceType(i) << " " << devices.deviceName(i) << "\n";
    std::cout << "used by default: " << devices.selectedDeviceIndex() << "\n";

    // the best CPU device
    auto onCpu = rayx::Tracer(rayx::DeviceConfig(rayx::DeviceType::Cpu));
    // by index in the list above
    auto onDevice = rayx::Tracer(rayx::DeviceConfig().selectDevice(1));
    ```

On a machine without a GPU this prints:

```text
0 CpuSerial Intel(R) Xeon(R) Processor @ 2.10GHz
1 CpuParallel Intel(R) Xeon(R) Processor @ 2.10GHz
used by default: 1
```

- **The slowest device comes first**: index 0 is the single CPU thread.
- An index is only valid for the types it was listed with: device 0 of `DeviceConfig()` is not device 0 of
  `DeviceConfig(DeviceType.Gpu)`.
- `OMP_NUM_THREADS` in the environment sets the number of threads of `CpuParallel`.
- A `Tracer` must not be used by several threads at once. Give each thread its own, see
  [Trace in parallel](recipes.md#trace-in-parallel).

## Seed

All randomness comes from `seed`: random sources, slope errors, diffraction at slits. The same beamline, parameters and seed
give the same rays.

| Change | Random numbers |
|---|---|
| `seed` | new for every ray |
| the number of rays of any source | new for almost every ray |
| `maxBatchSize`, the record masks | the same |
| the device | the same; results agree up to rounding, in rare cases a single ray differs |
| an element | the source emits the same rays; an added slope error, slit or other random element shifts the numbers of what follows |

- **Comparing two beamlines:** use the same seed and number of rays. Both get the same emitted rays, and the difference is
  the effect of the change. See [Compare two settings](recipes.md#compare-two-settings).
- **More rays:** a run with more rays does not continue a smaller one. To improve the statistics, trace again with another
  seed and put the results together.

## What is recorded

Both fields reduce what is returned, not what is traced.

- `recordedObjects` lists objects by name, sources too. A name that does not exist is an error.
- `attrRecordMask` combines columns with `|`. `Position`, `Direction` and `ElectricField` stand for three columns each.
  Columns left out are empty.

=== "Python"

    ```python
    # preview, not released yet
    # only the detector
    params.recordedObjects = ["detector"]
    params.attrRecordMask = rayx.RayAttrMask.Position | rayx.RayAttrMask.EventType
    ```

=== "C++"

    ```cpp
    auto lean            = params;
    // only the detector
    lean.recordedObjects = {{"detector"}};
    lean.attrRecordMask  = rayx::RayAttrMask::Position | rayx::RayAttrMask::EventType;
    ```

An event takes 144 bytes with all columns, 28 with these four ([sizes](results.md#columns)). For 10⁶ rays through 5 objects
that is 720 MB for everything against 28 MB for the detector alone.

!!! note "`path_event_id` counts recorded events"
    If an object is not recorded, the count skips it: without the source, event 0 is the first recorded hit. Use
    `object_id` to find out where an event happened.

## Batches

RAYX traces the rays in batches, by default 131072 at a time, so that the device's memory does not limit their number.
If a GPU runs out of memory, lower `maxBatchSize` or, in non-sequential mode, `maxEvents`: a batch reserves room for that
many events per ray. A batch with room for more than 2^30 events is an `InvalidInputError`. The batch size changes no event, only the [order of the rows](results.md#order-of-the-rows).

Reference: [`Tracer`](../rayxLib/classrayx_1_1Tracer.md), [`TraceParams`](../rayxLib/structrayx_1_1TraceParams.md),
[`DeviceConfig`](../rayxLib/classrayx_1_1DeviceConfig.md)
