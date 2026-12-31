# Why it is fast

A trace follows millions of rays, each from one element to the next. A GPU can work on tens of thousands of them at the same time, if the work suits
it. This page tells the idea behind RAYX: what a GPU wants, what a beam brings along, and how the two fit together. The next page, [The
wavefront](wavefront.md), opens the machine and shows its buffers, kernels and queues.

## What a GPU wants { #gpu }

| A GPU likes | Because | So RAYX |
|---|---|---|
| threads side by side that run the same code | 32 threads, a **warp**, get each instruction together. If they need different code, one part waits for the other | [cuts the paths into steps](#steps) |
| few registers per thread | while one warp waits for memory, another one computes. All of them share the registers of their processor | has [a kernel for each kind of work](#kinds) |
| neighbours in memory | it reads pieces of 32 bytes, four `double`s. Side by side, 32 threads need 8 pieces, scattered up to 32 | [keeps a beam together](#beam) |
| a queue that never runs empty | whenever the host has to look at a result first, the GPU has nothing to do | [works ahead](#waiting) |
| `float` | an RTX card computes `double`s at 1/64 of that speed, one for data centers at 1/2 | needs `double` for x-rays, so it [computes less](#less) |

/// caption
The speed of `double`s is that of RTX 30 and 40, and of A100 and H100, from
[NVIDIA](https://docs.nvidia.com/cuda/cuda-programming-guide/05-appendices/compute-capabilities.html)
///

## What a beam brings along { #gifts }

In a film, light goes everywhere. In a beamline it is a beam, and that is a gift:

- **Rays fly together.** The one beside a ray most likely hits the same element next, and the one after that too.
- **Many elements, few kinds.** The kernels know four curvatures and seven behaviors. All else about an element is data.
- **No ray needs another.** Each has [random numbers](pipeline.md#random-numbers) of its own. So it does not matter when a ray is traced, or where it
  is in memory.
- **Rays only get fewer.** No element makes two out of one. So what had room once always has room.

## Cut the paths into steps { #steps }

The obvious way is one thread per ray, from the source to the end. RAYX did that, in a [megakernel](wavefront.md#megakernel). But the rays of a warp
part ways, and then most of its threads wait:

![a warp whose threads follow a ray each, against the same work in full warps](../res/development/performance-lockstep-light.svg#only-light)
![a warp whose threads follow a ray each, against the same work in full warps](../res/development/performance-lockstep-dark.svg#only-dark)
/// caption
Left: [ten traced rays](wavefront.md#one-bounce) as one warp. Right: their work, if each kernel had enough rays to
fill its warps, as in a batch of 131,072. Drawn as if all steps took the same time
///

So now all rays take one step together: **search** the next hit, then **shade**, which is what the element does to the ray. After each step, the
threads are handed out anew. This is the wavefront. A ray that has ended gets no thread anymore:

![the number of threads falls from bounce to bounce](../res/development/performance-threads-light.svg#only-light)
![the number of threads falls from bounce to bounce](../res/development/performance-threads-dark.svg#only-dark)
/// caption
Threads that shade each bounce, for 10,000 rays through the same scene. Dashed: rays that have ended
///

## A kernel for each kind { #kinds }

A kernel that can do everything reserves registers for the worst that can happen, for every ray. A kernel for one kind of surface, or one kind of
element, needs less. So more warps fit on a processor, and it finds one that can go on while others wait:

![how many warps of each kernel fit into the registers of a processor](../res/development/performance-registers-light.svg#only-light)
![how many warps of each kernel fit into the registers of a processor](../res/development/performance-registers-dark.svg#only-dark)
/// caption
Non-sequential kernels, registers per thread as nvcc 12.9 [reports](debugging.md#on-the-gpu) them for `sm_89`. A processor has 65,536 registers, a
quarter for each of its schedulers, and at most 48 warps
///

The kinds are few, so the launches are few: at most four searches and seven shadings per bounce. A thousand mirrors are still one launch.

## Keep the beam together { #beam }

A beam that splits is the hard case. Rays that are side by side in memory then fly to different places, and from there on each warp has to do with
many elements at once. So RAYX sorts them. A telescope shows it best, with a mirror of 18 parts like that of the James Webb:

![a warp before and after the first bounce, and the rays in memory](../res/development/performance-beam-light.svg#only-light)
![a warp before and after the first bounce, and the rays in memory](../res/development/performance-beam-dark.svg#only-dark)
/// caption
1,200 traced rays, in the order of their slots in memory. In a batch of 131,072 rays, the rays of a warp hit 12 different mirrors at first.
From then on, they come from one
///

Now the threads of a warp load the same mirror, skip the same elements in their next search, and most likely hit the same one again. For that, the
rays are [grouped by the element](wavefront.md#grouping) they hit, after every search. It costs little:

- **Sorting rides along.** Shading writes every ray to a new place anyway. The grouping only tells it which one. The rays are read from scattered
  places once, and lie side by side from then on.
- **Sorted once is sorted for good.** Rays that hit the same element keep their order. At the second mirror all 18 beams meet, and each is still in
  one piece.
- **Lost rays vanish by the way.** They get no place in the new row.
- **No thread waits for another.** Each counts its own block of rays, and a prefix sum tells it where to write. No queues, no atomics.

A ray needs one bounce to find its new neighbours. That is the price of a split, paid once.

[Sequential](wavefront.md#sequential) tracing goes without all this: every ray is at the same element, so the beam cannot split.

## Never wait { #waiting }

- **The ray is the event.** What a trace records is the state of the ray, as the element left it. It is written once, and two rows are enough, however
  long the paths are.
- **Copying runs beside tracing.** While one row goes to the host, the next bounce is already computed, in [another queue](wavefront.md#queues).
- **The host asks for next to nothing.** Per bounce, it needs the number of hits per element to know how many threads to launch.

## Compute less { #less }

- **Skip what a ray passes beside.** Newton's method on a toroid is expensive. A test against the outline of the element comes first. With it, a scene
  of 40 elements takes about a third of the time.
- **Cosines instead of angles.** Fresnel's equations only need cosines, so the angles are never computed. This saves 38 % of the `double` instructions
  that shade a mirror, and is more accurate at grazing incidence.

## What it brings { #measured }

![runtimes before and with the wavefront](../res/development/performance-runtime-light.svg#only-light)
![runtimes before and with the wavefront](../res/development/performance-runtime-dark.svg#only-dark)
/// caption
One core of a Xeon, all attributes recorded, against the last version without the wavefront
///

Behind the slit, most of the gain comes from the wavefront, among many elements from skipping them.

It also takes less than a tenth of the memory. For this beamline, a batch needs [46 MB](pipeline.md#memory) on the device. The megakernel needs 600 MB,
because it keeps room for every event a ray could have.

!!! note "Not measured on a GPU yet"
    These are times of a CPU, which has no warps. What the pictures above promise for a GPU follows from the trace and from the compiler.
    Nobody has stopped the time yet.

## Where time still goes { #costs }

- **The search tries every element.** With 1,000 mirrors, it takes 97 % of the time on a CPU. A tree of bounding boxes would find the few that matter.
- **Every batch runs dry.** Its last bounces launch their kernels for a few rays only, and each source starts a batch of its own. New rays could take
  the free places.
- **Sequential tracing keeps its gaps.** The thread of a lost ray returns at once, but its place in the warp stays empty.
- **All attributes are traced**, recorded or not, even the electric field and its phase.
- **Two choices wait for a GPU:** blocks of 64 rays in the grouping, and one search per curvature instead of one for all.
