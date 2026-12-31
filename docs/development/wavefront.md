# The wavefront

All rays of a [batch](pipeline.md#batches) take one step together: find the next hit, then apply it. This page shows how a step is cut into
kernels, how the rays move through memory, and what to watch when you change it. What a step does to a ray is under
[The life of a ray](pipeline.md#the-life-of-a-ray).

## Why

![the number of threads falls from bounce to bounce](../res/development/wavefront-threads-light.svg#only-light)
![the number of threads falls from bounce to bounce](../res/development/wavefront-threads-dark.svg#only-dark)
/// caption
The threads that shade each bounce, for 10,000 rays through the scene [below](#one-bounce). Dashed: rays that have ended
///

| One kernel for whole paths, the [megakernel](#megakernel) | The wavefront |
|---|---|
| a thread lives until the last ray around it has ended | each bounce launches one thread per hit |
| threads side by side do different things | all threads of a kernel handle the same curvature, or the same behavior |
| 195 registers, for all that could happen to a ray | 64 to 144 registers for a search or a shading |
| room for every event a ray could have | room for two events per ray |

/// caption
Registers per thread, non-sequential, as nvcc 12.9 reports them for `sm_89` with [`RAYX_KERNEL_DEBUG`](debugging.md#on-the-gpu)
///

## One bounce { #one-bounce }

Ten rays, traced non-sequentially:

![ten rays between two mirrors, a slit and a detector](../res/development/wavefront-rays-light.svg#only-light)
![ten rays between two mirrors, a slit and a detector](../res/development/wavefront-rays-dark.svg#only-dark)
/// caption
Traced with RAYX, seen from the side. Heights are stretched
///

The same ten rays in memory. A **row** has one slot per ray that hit something:

![the rows of events, grouped by element](../res/development/wavefront-rows-light.svg#only-light)
![the rows of events, grouped by element](../res/development/wavefront-rows-dark.svg#only-dark)
/// caption
The numbers are the `path_id`s, in the order in which the events of this trace came out
///

- **A row is state and events at once.** A slot holds the ray just as it is recorded, in the frame of the element it hit. So nothing is
  written twice.
- **Rays are grouped by element**, and the elements of one behavior lie side by side. So each kernel shades one stretch of the new row.
- **A ray that ends has no slot in the next row.** An absorbed one, like ray 1 in row 2, still has its event in this one.

The kernels between two rows:

```mermaid
graph TD
  A[("row k")] --> I["IntersectNearestKernel<br>one per curvature<br>a thread per ray of row k<br>keeps the nearest hit so far"]
  I --> H[("hits<br>one per slot of row k")]
  H --> G["HitGrouper<br>a thread per block of rays"]
  G --> S[("sourceSlots<br>one per slot of row k + 1")]
  A --> K["ShadeIntoKernel<br>one per behavior<br>a thread per hit"]
  H --> K
  S --> K
  K --> B[("row k + 1")]
```

A shading thread belongs to a slot of the **new** row. `sourceSlots` tells it which slot of row k its ray is in. So it writes to slots side by
side and reads from scattered ones.

## Grouping the hits { #grouping }

A counting sort, with the element as the key. This is the step from row 1 to row 2 above:

![count, scan, enter](../res/development/wavefront-grouping-light.svg#only-light)
![count, scan, enter](../res/development/wavefront-grouping-dark.svg#only-dark)
/// caption
Blocks of five rays. In `HitGrouper.h` they are 64 rays long
///

1. **Count.** One thread per block counts its hits, per element. A ray that hits nothing is not counted, so it gets no slot.
2. **Scan.** Each counter becomes the sum of all before it: the first slot for this element's hits from this block.
3. **Enter.** Each thread goes through its block again, and enters every ray at its counter, which then moves on by one.

No two threads write to the same place, so there are no atomics. The rays of an element keep their order. `groupStarts` also goes to the host:
it says how many threads each shading kernel gets.

## Two states, two queues { #queues }

Only two rows exist on the device. While one is copied to the host, the next bounce already goes on:

![host, trace queue and copy queue](../res/development/wavefront-queues-light.svg#only-light)
![host, trace queue and copy queue](../res/development/wavefront-queues-dark.svg#only-dark)
/// caption
A sketch, not to scale. "Hits" is the search and the grouping
///

- **Two `RowEvents` per state keep the order.** The copy queue waits for `complete`: the row is written. The trace queue waits for `copied`
  before it shades the next but one row into the same state.
- **A row is copied only when its next hits are known.** At `maxEvents` they decide which events become `TooManyEvents`.
- **One row is copied at a time.** To append a row, `RowCollector` makes the columns of `Rays` longer. That can move them, so it first waits
  for the copy before.

## Sequential { #sequential }

All rays of a row are at the same element, so there is nothing to search and nothing to group. A ray keeps its slot, and lost rays leave gaps:

![rows with gaps, closed by the host](../res/development/wavefront-sequential-light.svg#only-light)
![rows with gaps, closed by the host](../res/development/wavefront-sequential-dark.svg#only-dark)
/// caption
The ten rays from above, traced sequentially
///

| | Sequential | Non-sequential |
|---|---|---|
| Kernels per bounce | `IntersectElementKernel`, `ShadeElementKernel` | one search per curvature, the grouping, one shading per behavior |
| Lost rays | an empty slot, `isHit` is false. Its thread returns at once | no slot, no thread |
| Position and direction at the hit | go straight into the new row | wait among the hits for their slot |
| The host waits for | the copy before, and `isHit` of a recorded row. If it has gaps, also its columns | the copy before, and the sizes of the groups |
| `object_id`, `path_id` and other columns that follow from the row or slot | filled in by the host | in the state |

## When you change it { #changing }

- **A new behavior or curvature gets its kernels by itself.** `variant_dispatch` compiles one for each alternative. See
  [Extending RAYX](extending.md).
- **The search must not depend on the order of the kernels.** `isHitBefore` alone decides which of two hits comes first.
- **The row before is still needed**, until the next one is shaded into its place: it has the direction a ray arrived with at its last hit. The search
  needs it where [two elements are at the same place](pipeline.md#precision).
- **Between `collect` and `finish`, nobody touches `events`.** The copies are still running.
- **Do not instantiate a stage's class yourself**, but its `make…` function. `Backends.h` says why, and how a new stage is compiled.
- **Test it** with `--gtest_filter='*Wavefront*:*HitGrouping*'`: every curvature, every behavior and random scenes, against the megakernel. Then
  [on a GPU](testing.md#continuous-integration).

### The megakernel { #megakernel }

`TraceAlgorithm::Megakernel` follows each ray to its end in one kernel: `BatchTracer`, then `EventCompactor` to close the gaps between the
events. Only the tests use it, as the plain form of the same physics. Both share `Collision.h` and `Behave.h`.

### What it still costs { #costs }

- **All attributes are traced**, recorded or not, even the electric field and its phase.
- **Small batches.** Each source starts a batch of its own, and every bounce launches all its kernels, even for a few rays.
- **Unknown on a GPU.** The blocks of 64, and one search per curvature instead of one for all, are not measured there yet.

## Where things are

Below `Intern/rayx-lib/src/rayx/detail/Tracer/`:

| File | What |
|---|---|
| `TracerImpl.h` | the loop over the batches, both queues, and room for the result |
| `model_core.h` | `TraceParams`: the elements by curvature, and the order of the groups |
| `Kernel/Elements/Bounce.h` | what the kernels do for one ray, and the layout of rows and hits |

In `Pipeline/`:

| File | What |
|---|---|
| `SequentialWavefrontTracer.cpp`<br>`NonSequentialWavefrontTracer.cpp` | the loop over the bounces, and the kernels it launches |
| `HitGrouper.h`, `ExclusiveScan.h` | the grouping |
| `RowCollector.h` | copying rows, `RowEvents` |
| `Device.h` | queues, buffers, and `forEachIndex`, which launches a kernel |
