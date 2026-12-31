# The tracing pipeline

What happens between `Tracer::trace` and the returned [`Rays`](../guide/results.md). The code is in `Tracer/TracerImpl.h`,
`Tracer/Pipeline/` and `Tracer/Kernel/`.

## Batches

The rays of each source are cut into batches of at most `maxBatchSize` rays, 131072 by default. The rays of a batch are traced together, from
one hit to the next:

```mermaid
graph TD
  B["createBatches<br>host"] --> G["RayGenerator<br>every ray leaves its source"]
  G -->|row 0| W["SequentialWavefrontTracer or<br>NonSequentialWavefrontTracer<br>every ray goes on to its next hit"]
  W -->|next row| W
  W -->|each row| C["RowCollector<br>copies its events to Rays"]
  W -->|"no ray left: next batch"| G
```

The step in the middle has two pages of its own: [Why it is fast](performance.md) tells the idea, [The wavefront](wavefront.md) how it is cut into
kernels.

A stage owns the buffers it fills and keeps them for the next batch. It hands on a view, a struct of pointers.

## The life of a ray { #the-life-of-a-ray }

What a step does, seen from one ray:

```mermaid
graph TD
  A["event 0, Emitted<br>source's frame"] --> B
  subgraph search
    B[to the global frame] --> F{"next hit?"}
  end
  F -->|no| Z[ray ends]
  F -->|yes| M
  subgraph shade
    M["move to the hit<br>element's frame<br>path length, phase"] --> N["slope error:<br>tilt the normal"]
    N --> H["behave:<br>new direction and field"]
  end
  H --> S[event]
  S --> Q{absorbed,<br>beyond horizon,<br>too many events?}
  Q -->|yes| Z
  Q -->|no| B
```

| | [Sequential](../guide/tracing.md#sequential) | [Non-sequential](../guide/tracing.md#non-sequential) |
|---|---|---|
| next hit | on the next element of the list, or none | the nearest on any element |
| cost per hit | one intersection | one intersection per element. Curved ones are skipped if the ray passes beside them |
| most events per ray | number of objects | `maxEvents`, by default 8 + 2 × number of objects |

A miss is not recorded. Only non-sequential tracing can end with too many events, see [Event types](../guide/results.md#event-types).

## Precision

All numbers are `double`, the phase of the field included.

| Surface | Method | Error |
|---|---|---|
| flat, quadric | closed form | round-off |
| toroid, cubic | Newton's method along the ray, to steps below 1e-9 mm. No hit after 50 steps | round-off |

Measured on a flat surface, a sphere and a toroid of 20 m radius, hit 1 m from the source: at most 6e-12 mm off the surface.

Two elements can be at the same place, such as a detector on a mirror. Round-off would then decide whether the second one is before or behind the
ray. So each search starts 1e-6 mm behind the ray (`SAME_PLACE`), and as much ahead only for the element the ray is leaving. What holds
for elements this close to each other, and what does not, is written at `findNearestCollision` in
[`Collision.h`](../rayxLib/Collision_8h.md).

## Events { #events }

The events come to the host [row by row](wavefront.md#one-bounce): the k-th hits of all rays of a batch, grouped by element. The result is
these rows, one after the other, so its order depends on the batches. The events themselves do not.

## Random numbers { #random-numbers }

[`Rng`](../rayxLib/structrayx_1_1detail_1_1Rng.md) is a 64 bit counter and nothing else. A draw computes a number from the counter
with the function [Squares](https://arxiv.org/abs/2004.06278) and adds one to it. There is no other state to share between threads.

![every ray gets its own stretch of the counter](../res/development/pipeline-random-numbers-light.svg#only-light)
![every ray gets its own stretch of the counter](../res/development/pipeline-random-numbers-dark.svg#only-dark)

$$
\text{counter}_0 = i \left\lfloor \frac{2^{64} - 1}{\text{number of rays}} \right\rfloor + f(\text{seed})
$$

$i$ is the `path_id`, which counts over all sources and batches. So a ray draws the same numbers in any batch, on any thread. The *total* number of
rays is part of the formula, so a trace with more rays does not continue a smaller one. What this means for users is under
[Seed](../guide/tracing.md#seed).

A million rays leave 1.8e13 draws for each. The `rng_ctr` column records where a ray's counter stands after an event.

**In a kernel**, draw from the ray:

```cpp
ray.rng.nextDouble();                // uniform in [0, 1)
ray.rng.nextDouble(-1.0, 1.0);       // uniform in [-1, 1)
ray.rng.nextDoubleNormal(0.0, 2.0);  // mean 0, standard deviation 2
ray.rng.nextInt32(0, 9);             // 0 to 9, both included
```

- Never create a second `Rng` for a ray and never copy one: both would draw the same numbers.
- Draw into named variables, one statement each. C++ does not fix the order in which function arguments are evaluated.
- Changing the number or order of draws changes the result of every seed. Users notice that, so it belongs in the changelog.
- Integers and `nextDouble()` are the same on all [backends](#backends). Everything computed from them can differ in the last bits.

## Memory

Bytes on the device per ray of a batch, each buffer rounded up to a power of two of elements:

| Buffer | Sequential | Non-sequential |
|---|---|---|
| the emitted rays, which become [state](wavefront.md#queues) A | 144 | 144 |
| state B | 120 | 140 |
| the hits, and which rays have one | 35 | 61 |
| the [grouping](wavefront.md#grouping) | | 4 + elements / 16 |
| **together** | 299 | 349 + elements / 16 |

That is about 40 to 50 MB for a batch of the default size, however many events its rays have. A smaller `maxBatchSize` lowers it.

The result takes the recorded bytes per event on the host, at most 144. After the first batch, room for all others is reserved at once. Measured
on the CPU, where host and device share the RAM: 131072 rays through 10 detectors, 1.44 million events of together 208 MB, peak at 240 MB. Recording
[less](../guide/tracing.md#what-is-recorded) helps most.

A batch whose rays could have more than 2^30 events, its size times `maxEvents`, is an `InvalidInputError`. At the default size, that is a
`maxEvents` above 8192. Only the [megakernel](wavefront.md#megakernel) needs this limit.

## Backends

[alpaka](https://github.com/alpaka-group/alpaka) compiles the same kernels for the serial CPU, OpenMP and CUDA. `Tracer/Backends.h` is the
only list of them. A `Tracer` picks one, once, from its [`DeviceConfig`](../guide/tracing.md#devices), and creates a `TracerImpl` for it.

- **Queues do not block**, on any backend. The host only waits where it needs data, or reuses a buffer that is still read.
- **Threads:** on a GPU one per ray. On a CPU, each takes up to 256 rays at a time and comes back for more, so that expensive rays do not hold up the
  others.

The backends give the same events up to round-off, with one exception. Slits, truncated normal distributions and the dipole source draw
numbers until one is accepted. If a number lies within round-off of the limit, one backend accepts it and another does not. From then on,
this ray draws other numbers. That is rare and correct: compare backends by many rays, not by each.

## Rules for kernel code { #kernel-rules }

In a CUDA build, nvcc compiles all of `Tracer/`, also for the CPU backends. So these rules hold in every build:

| Rule | Why |
|---|---|
| mark functions with `ALPAKA_FN_ACC` | without it they do not exist on the GPU |
| define them in a header, `inline` or as a template | a kernel cannot call into another `.cpp` |
| no exceptions, `std::vector`, `std::string` | not available on a GPU. [Report](style-guide.md#errors-and-logging) with an event type or the macros in `Throw.h` |
| no `std::visit`, `std::get`, `optional::value()` | they can throw. Use `std::get_if`, `std::holds_alternative`, `if (opt)` and `*opt` |
| a `static_assert` on the number of alternatives next to each chain of `std::get_if` | nothing else checks that it is complete |
| no `new`, no `malloc` | rays share fixed buffers. nvcc accepts them, so this one is up to the review |
| `alpaka::Complex`, not `std::complex` | the same memory layout, but works on the GPU. Helpers are in `Kernel/Complex.h` |
| functions of `glm` rather than of `std` | some of `std` are missing: `std::isnan` is, see `behaveFoil` |
| references with `__restrict` | tells the compiler that they do not overlap |
| compute in `double` | |

A CPU build does not notice what the GPU lacks. Build with CUDA before you open a pull request: the default
[nix shell](building.md#prerequisites) has nvcc, and compiling needs no GPU.
