# The tracing pipeline

What happens between `Tracer::trace` and the returned [`Rays`](../guide/results.md). The code is in `Tracer/TracerImpl.h`,
`Tracer/Pipeline/` and `Tracer/Kernel/`.

## Batches

The rays of each source are cut into batches of at most `maxBatchSize` rays, 131072 by default. Every batch passes three stages:

```mermaid
graph TD
  B["createBatches<br>host"] --> G["RayGenerator<br>kernel: one thread per ray"]
  G -->|rays| T["BatchTracer<br>kernel: one thread per ray"]
  T -->|events, with gaps| E["EventCompactor<br>kernel: one thread per slot"]
  E -->|events, dense| C["collectEvents<br>copy to Rays"]
  C -->|next batch| G
```

A stage owns the buffers it fills and keeps them for the next batch. It hands on a view, a struct of pointers. `Pipeline/Batch.h`
declares what is passed between the stages.

## The life of a ray

`traceSequential` and `traceNonSequential` in `Kernel/Elements/Trace.cpp` differ only in how they find the next element:

```mermaid
graph TD
  A["store event 0, Emitted<br>source's frame"] --> B[to the global frame]
  B --> F{"next hit?"}
  F -->|no| Z[ray ends]
  F -->|yes| M["move to the hit<br>element's frame<br>path length, phase"]
  M --> H["behave:<br>new direction and field"]
  H --> S[store event]
  S --> Q{absorbed,<br>beyond horizon,<br>too many events?}
  Q -->|yes| Z
  Q -->|no| B
```

| | [Sequential](../guide/tracing.md#sequential) | [Non-sequential](../guide/tracing.md#non-sequential) |
|---|---|---|
| next hit | on the next element of the list, or none | the nearest on any element |
| cost per hit | one intersection | one intersection per element |
| most events per ray | number of objects | `maxEvents`, by default 8 + 2 × number of objects |

[Slope errors](../elements/slope-errors.md) tilt the normal after the hit is found and before `behave`. A miss is not recorded.
Only non-sequential tracing can end with too many events, see [Event types](../guide/results.md#event-types).

## Precision

All numbers are `double`, the phase of the field included.

| Surface | Method | Error |
|---|---|---|
| flat, quadric | closed form | round-off |
| toroid | Newton's method along the ray, to steps below 1e-9 mm. No hit after 50 steps, which [loses rays](../elements/curvatures.md#toroid) on large toroids | round-off |
| cubic | Newton's method taken over from RAY-UI, to steps below 1e-3 mm, with parts in `float` | large, see [curvatures](../elements/curvatures.md) |

Measured on a flat surface, a sphere and a toroid of 20 m radius, hit 1 m from the source: at most 6e-12 mm off the surface.

A non-sequential ray starts each search 1e-6 mm ahead of its position (`COLLISION_EPSILON`), so as not to hit the same surface again.
It therefore also passes through any other surface closer than that. Sequential tracing has no such gap.

## Events

The kernel cannot append to a list, as all rays run at once. So every ray gets a slot for each event it could record, and a flag per
slot. `EventCompactor` turns the flags into positions with a prefix sum, computed on the host, and moves the events together.

![event slots with gaps become a dense list](../res/development/pipeline-events-light.svg#only-light)
![event slots with gaps become a dense list](../res/development/pipeline-events-dark.svg#only-dark)

The k-th events of all rays lie side by side, so that neighbouring GPU threads write to neighbouring addresses. Rows are padded to a
multiple of 32 slots to start on a cache line.

The rows of the result are therefore [ordered by batch, then by event](../guide/results.md#order-of-the-rows). The events themselves do
not depend on the batches.

## Random numbers { #random-numbers }

[`Rng`](../rayxLib/structrayx_1_1detail_1_1Rng.md) is a 64 bit counter and nothing else. A draw computes a number from the counter
with the function [Squares](https://arxiv.org/abs/2004.06278) and adds one to it. There is no other state to share between threads.

![every ray gets its own stretch of the counter](../res/development/pipeline-random-numbers-light.svg#only-light)
![every ray gets its own stretch of the counter](../res/development/pipeline-random-numbers-dark.svg#only-dark)

$$
\text{counter}_0 = \text{path\_id} \cdot \left\lfloor \frac{2^{64} - 1}{\text{number of rays}} \right\rfloor + f(\text{seed})
$$

`path_id` counts over all sources and batches. So a ray draws the same numbers in any batch, on any thread. The *total* number of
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

All 18 attributes of an event take 144 bytes. Bytes per batch, with S = rays in the batch × most events per ray, and each buffer rounded
up to a power of two of elements:

| Buffer | Where | Size |
|---|---|---|
| rays | device | 144 × rays |
| event slots, with gaps and dense | device | 2 × recorded bytes × S |
| flags and positions | device and host | 5 × S each |

The result adds the recorded bytes per event, over all batches. Measured on the CPU, where host and device share the RAM: 131072 rays
through 10 detectors, 1.44 million events, peak at 660 MB. Recording fewer
[attributes](../guide/tracing.md#what-is-recorded) helps most, a smaller `maxBatchSize` helps next.

!!! warning "Very large `maxEvents`"
    The slots are allocated for `maxEvents`, even if no ray gets that far. More than 2^30 of them do not fit into the 32 bit numbers
    used, and the trace fails with `std::bad_alloc` or crashes. A full batch of the default size reaches that with a `maxEvents` above
    8192. Lower `maxBatchSize` along with it.

## Backends

[alpaka](https://github.com/alpaka-group/alpaka) compiles the same kernel for the serial CPU, OpenMP and CUDA. `Tracer/Backends.h` is the
only list of them. A `Tracer` picks one, once, from its [`DeviceConfig`](../guide/tracing.md#devices), and creates a `TracerImpl` for it.
Queues are blocking: each step finishes before the next begins.

The backends give the same events up to round-off, with one exception. Slits, truncated normal distributions and the dipole source draw
numbers until one is accepted. If a number lies within round-off of the limit, one backend accepts it and another does not. From then on,
this ray draws other numbers. That is rare and correct: compare backends by many rays, not by each.

## Rules for kernel code { #kernel-rules }

In a CUDA build, nvcc compiles all of `Tracer/`, also for the CPU backends. So these rules hold in every build:

| Rule | Why |
|---|---|
| mark functions with `ALPAKA_FN_ACC` | without it they do not exist on the GPU |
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
