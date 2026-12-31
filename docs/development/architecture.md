# Architecture

RAYX is one C++20 library with one public header. This page says what is where, how the parts relate, and which rules hold
everywhere. Details are in the header comments.

## Bird's eye view

```mermaid
graph TD
  subgraph pub["public: rayx.h"]
    A["model_api<br>a Beamline as plain data"]
    R["Rays<br>the recorded events"]
  end
  subgraph host["host code"]
    I["model_ir<br>simplified, materials resolved"]
  end
  subgraph dev["Tracer/, compiled by nvcc for CUDA"]
    C["model_core<br>buffers on the device"]
    P["Pipeline<br>batches of rays"]
    K["Kernel<br>the physics of one ray"]
  end
  A -->|toIr| I
  I -->|toCore| C
  C --> P
  P <--> K
  P -->|events| R
```

`Tracer::trace` runs this from top to bottom, once per call. The next pages follow it, each one level deeper:

| Page | Answers |
|---|---|
| [The three models](model-layers.md) | how does a beamline get onto the device? |
| [The tracing pipeline](pipeline.md) | what happens to a ray? |
| [Why it is fast](performance.md) | what does a GPU want, and how does a beam give it that? |
| [The wavefront](wavefront.md) | which kernels run, and where is each ray in memory? |

## Codemap

Below `Intern/rayx-lib/src/rayx/detail/`:

| Where | What |
|---|---|
| `Model/` | `model_api.h`, what a user writes and its documentation; `model_ir.h`; `model_api_to_ir.cpp` between them; `model_api_convert.h`, one way to give a curvature into another |
| `Rays.h` | the result, and `RAYX_RAY_ATTRS`, the list that generates everything per ray attribute |
| `Material/` | constants like `materials::bulk::Au`; the nff tables and how they become refractive indices |
| `Io/` | csv and hdf5 writers, errors, logging, finding `Data/` |
| `Io/Rml/` | the import of RAY-UI files. Produces a `model_api::Beamline`, nothing else knows about RML |
| `Tracer/` | `Tracer`, `DeviceConfig`, `traceBeam`, which follows one ray on the host with the geometry of the kernel, `model_core.h`, `model_ir_to_core.h`, the list of backends |
| `Tracer/Pipeline/` | batches, device buffers, launching kernels, copying the events. [File by file](wavefront.md#where-things-are) |
| `Tracer/Kernel/` | what one ray does: random numbers, field, `Sources/`, `Elements/` |

The public header `rayx.h` is one level above. It includes the public parts of `detail/` and flattens `model_api` into `rayx`. The
[tests](testing.md) are in `Intern/rayx-lib/tests/`. At the top, `Data/nff/` holds the scattering factors, `Extern/` the
dependencies, `Scripts/` the release script and what this documentation is made with, `docs/` its pages.

Where to start reading, below `Tracer/Kernel/`:

| You look for | Start at |
|---|---|
| the way of a ray from hit to hit | `Elements/Bounce.h` |
| where a ray meets a surface | `findCollision` in `Elements/Collision.h` |
| what an element does to a ray that hits it | `behave` in `Elements/Behave.h` |
| how a source makes a ray | `genRay` in `Sources/Source.h` |

## Invariants

| Rule | Kept by |
|---|---|
| The public headers use only the standard library and glm | all other dependencies are private in CMake, and the CI builds a [consumer project](testing.md#continuous-integration) |
| alpaka appears only below `Tracer/` | in a CUDA build alpaka refuses to compile in any other file. **A CPU build does not notice** |
| Kernel code keeps to the [rules for device code](pipeline.md#kernel-rules) | mostly nvcc. **A CPU build does not notice** |
| What is copied to the device is trivially copyable | `static_assert` in `model_core.h` |
| A `Ray` and its `Rng` are never copied: a copy would draw the same random numbers again | deleted copy constructors |
| The batch size changes no event, only their [order](pipeline.md#events) | design of the [random numbers](pipeline.md#random-numbers), `Pipeline_Batching` tests |
| The [wavefront](wavefront.md) records the same events as a kernel that follows each ray to its end | `Pipeline_Wavefront` tests |
| The same seed on the same device gives the same bits | `Pipeline_Determinism` tests |
| Backends agree up to round-off, [a few rays excepted](pipeline.md#backends) | `Pipeline_Backends` tests, within 1e-9, the phase of the field more loosely. **The CI has no GPU: run them on one** |
| A `Tracer` carries nothing from one trace to the next | `TracerReuseGivesSameRays` test |
| Directions are unit vectors, the field is transverse to them, no element adds intensity or changes the energy | `Invariant_*` tests, on a beamline with several kinds of elements |
| Hidden symbols: only what is marked `RAYX_API` leaves the shared library | `-fvisibility=hidden` |

## Deliberately absent

- **Almost no input validation.** The rules are in the comments of `model_api.h`, keeping them is up to the user. The planned
  validation is already specified in `tests/validation/InvalidInput.cpp`.
- **No tree of objects.** A beamline is a flat list, each object with its own [pose](../guide/poses.md).
- **No message from kernel to host**, except through the events. A ray that goes wrong says so in its
  [event type](../guide/results.md#event-types).
- **No strings as keys, no parameter maps.** What fits together is a type, see [the three models](model-layers.md).
- **No GUI, no command line.** RAYX is only a library.
- **Little global state**: the log settings, the data directory, and the cache of the material tables. The rest belongs to a
  `Tracer`, which is not thread safe. Use one per thread.

## Dependencies

Git submodules in `Extern/`, built with RAYX.

| Library | Used for | Visible to users |
|---|---|---|
| [glm](https://github.com/g-truc/glm) | vectors and matrices, on host and device | yes, the position of a `Pose` is a `glm::dvec3` |
| [alpaka](https://github.com/alpaka-group/alpaka) 2.1 | one kernel source for the serial, OpenMP and CUDA backends; complex numbers that work on a GPU | no |
| [HighFive](https://github.com/highfive-devs/highfive) | hdf5 files; needs an installed HDF5, optional | no |
| [RapidXML](https://github.com/Ext3h/rapidxml) | parsing RML files | no |
| [googletest](https://github.com/google/googletest) | the tests | no |

How RAYX reports errors and what it logs is in the [style guide](style-guide.md#errors-and-logging).
