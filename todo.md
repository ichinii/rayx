# To do

What we want to do that is no bug. Bugs are in [bugs.md](bugs.md), checks that the input still needs in [validate.md](validate.md).

## Before this branch is merged

- [ ] Run the code tests for branches named `*_doc` again: revert "ci: branches named *_doc do not run the code tests, they only write documentation"
- [ ] Remove `statically_typed_api_doc` from the triggers of `.github/workflows/deployDevDocs.yml`, and the job's `if` for it.
  Keep `permissions: contents: write`
- [ ] Delete the branch `release_test_doc` of the fork, once the release workflow is tested
- [ ] The docs point to `github.com/ichinii/rayx` as long as `hz-b/rayx` has the old api. After the merge, replace it by `hz-b/rayx`
  and the branches `statically_typed_api_fix_curvatures_poseandgroup` and `statically_typed_api_doc` by `master`, later by a release:
  `grep -rn "ichinii\|statically_typed" docs`. `docs/getting-started.md` and `docs/installation.md` also mention the old api next to it

## Repository

- [ ] Clean up the GitHub issues of `hz-b/rayx`
- [ ] Go through the `TODO` comments in the code, 27 as of d9dc8071: do it, delete it, or write it down here
- [ ] Run the tests on a GPU in the CI. It only compiles for CUDA, no kernel ever runs there
- [ ] A `CLAUDE.md`, so that nobody has to think of the following in every prompt. The name has to be in upper case. Short, since it is read every
  time: it links to `docs/development/`, which explains most of it already, instead of repeating it
  - [ ] What RAYX is, what is where, how to build and test, and which page to read for which task. Saves searching, and tokens
  - [ ] What belongs together, see the table below
  - [ ] What a human has to confirm: the documentation, docstrings and the changelog. Claude changes them along with the code, and ends with a list of
    what it changed there and why. It never ticks a box of a pull request itself

| Who changes | also looks at |
|---|---|
| a field or type of the api, `model_api.h` | its docstring with unit and range, `model_ir.h` and the lowering, [validate.md](validate.md), its page in `docs/` with the Python and C++ examples, the changelog. Later the Python bindings |
| the physics in a kernel | both tracers and `traceBeam`, the analytic tests, the element's page and its figures, `docs/limitations.md`, the changelog if results change |
| a behavior, curvature, area, source or ray attribute: a new one | the steps in `docs/development/extending.md`, then the navigation and the glossary |
| the tracer's pipeline | `pipeline.md`, `wavefront.md` and `performance.md` in `docs/development/`, with their figures, registers and runtimes |
| something in [bugs.md](bugs.md): fixed | a test for it, the `!!! warning` and the row in `docs/limitations.md` that go with it |
| names that users see | every example, `Scripts/figures/`, the glossary, the changelog |
| the build, options or dependencies | CMake, `flake.nix`, the workflows, `building.md`, `installation.md` |

## Tracer

**Measure**

- [ ] A benchmark in the repository that one command runs: a beamline, one that loses most rays, many elements, a beam that splits
- [ ] Let it also try the tuning parameters that can be chosen per trace, for its own scenes or for a given beamline, and print the best:
  `maxBatchSize`, later the threshold for new rays. Autotuning a beamline is only worth it if the best values really differ from scene to scene
- [ ] With it, test the wavefront on a GPU, and decide whether it stays

**Delete the megakernel**, if the wavefront stays

- [ ] First, something else that the wavefront is tested against. `tests/pipeline/Wavefront.cpp` compares it with the megakernel
- [ ] Delete `TraceAlgorithm`, `BatchTracer`, `EventCompactor`, `Trace.h`, `InvocationState.h`, and what only they need in `Batch.h`, `RecordEvent.h`
  and `TracerImpl.h`
- [ ] Simplify the kernel code that had to serve both

**Make it faster**

- [ ] Non-sequential: no batches anymore. As soon as enough slots are free, a source fills them with new rays. Then a source is no longer a batch
  of its own, however small it is
  - [ ] Find a good threshold, 25 % or 50 % for example, by measuring different scenes. One number for all, not one that depends on the scene. Too few
    new rays at a time might make sub-beams that are too small
- [ ] Do not trace what is not needed, because nobody records it or computes with it. No element looks at the electric field, the optical path length,
  the order, `path_id` or `path_event_id` to decide where a ray goes. They are about half of what a bounce reads and writes
  - [ ] The field is worth a kernel of its own, with and without it: a mirror needs Fresnel's equations and the materials for nothing else
  - [ ] For the others, a check for a missing column should do
  - [ ] Three levels would fit: geometry, intensities, interference. Only the last one needs the phase that the way adds
- [ ] Draw the directions behind a circular opening faster. It takes 50 µs per ray, ten times a whole beamline: `bessel_diff` accepts about one in 80
  draws and adds up 31 terms of a series for each. Draw the radius under an envelope that falls as the pattern does, with a shorter approximation of J1
- [ ] Diffract at an ellipse as an ellipse. `behaveSlit` lets the right rays pass, but draws their directions as behind a circle of `verticalDiameter`.
  Scaling the drawn change in x by `verticalDiameter / horizontalDiameter` is enough: the narrower side then spreads more. With it, a test, and the
  sentence on `EllipseArea` in `docs/elements/slits-and-detectors.md` and in `model_api.h`
- [ ] Sequential: close the gaps of lost rays on the device. `RowCollector` does it on the host now, and copies the gaps along
- [ ] Draw random numbers with splitmix64 instead of Squares: two 64 bit multiplications per number instead of about five, which a GPU has to emulate.
  Every number drawn for a given seed changes. See the `TODO` in `Rng.h`

**Renew**

- [ ] Update to alpaka 3, then remove our own complex numbers from the kernels, `Complex.h`
  - [ ] Check first whether it is worth it: alpaka 3.0.0 has no dynamic scheduling for OpenMP, `OmpBlocks.hpp` is a plain `#pragma omp for`. Without
    it, a trace takes as long on two equal cores, but 1.4 to 3 times as long if one of them is busy with something else. Measure it on a CPU with
    performance and efficiency cores, and on many cores
  - [ ] If it matters: let the threads fetch their blocks themselves in `forEachIndex`, or ask alpaka for it

## Analysis in the core and on the GPU

Most traces end as a picture or a few numbers. Today every event goes to the host first: a million rays at ten elements are 1.4 GB, a picture of
1000 x 1000 pixels is 8 MB. On the GPU, the data is already where it can be added up quickly. Above all the GUI needs this. Whoever wants the events
still gets them.

- [ ] How to ask for it: a list of outputs in `TraceParams`, such as the events, numbers or a histogram, each with its object, and a histogram with
  its axes, range and number of pixels. Defined in C++, so that Python, the GUI and files say it the same way
- [ ] Numbers of an object: rays, flux, relative flux (throughput), center, RMS, full width at half maximum, divergence, bandwidth
- [ ] Histograms over one or two attributes, of rays or of intensity
- [ ] Interference, polarization and coherence, see [below](#interference)
- [ ] First as functions on `Rays` in C++, then the same code as a kernel after each bounce. The wavefront has the events of an element side by side,
  so the kernel only goes over those, and a batch adds to the same picture as the one before
- [ ] Trace and copy only what the outputs need
- [ ] To find out: the range of a picture if nobody gives one, such as the area of the element; how threads add to the same pixel, with atomics or a
  picture each

## Interference

Two kinds of output, for two kinds of source:

| | Intensity | Interference |
|---|---|---|
| sources | any, also those that draw each ray anew | coherent ones only, one per wave |
| adds up | the intensities of all rays | the fields of each wave, squares them, then adds the waves |
| right behind | every element | mirrors and foils only, until the optics below are done |

**Pictures**, as outputs of the [analysis](#analysis-in-the-core-and-on-the-gpu)

- [ ] One sum of fields per wave and pixel, a wave being a `source_id`. [Why](docs/guide/polarization.md#partial-coherence)
- [ ] Before adding a field, bring it to the [middle of its pixel](docs/guide/polarization.md#pixel-middle), by the phase of the path
  `dot(direction, middle - position)`. Easy to forget: without it, the fringes vanish
- [ ] An error if a source is not coherent, `isCoherent()`, instead of fringes that are wrong
- [ ] Intensity and polarization: I, Q, U, V per pixel, from the sum of each wave, then added up. They also give the degree of polarization,
  √(Q² + U² + V²) / I
- [ ] Coherence between two points: γ = Σₘ Eₘ\*(r₁) · Eₘ(r₂) / √(I(r₁) I(r₂)), with the field Eₘ of wave m. With r₁ in the middle of the beam, |γ| is a
  picture, and its width the coherence length
- [ ] Coherence of the whole beam: Σₘₙ |⟨Eₘ, Eₙ⟩|² / (Σ I)², 1 for a single wave, 1/M for M independent ones of the same strength. Before and behind a
  beamline, it tells what became of the coherence
- [ ] To find out: how many waves and rays are enough. Too few rays per pixel look like a loss of coherence

**Sources**

- [ ] An undulator that is coherent per electron: draw position and direction of each electron, not of each ray. All rays of an electron are one
  wave. Then there are many waves, so a wave needs an id of its own instead of a source

**Optics**

- [ ] Gaussian beamlets: a beam that carries its width and curvature along with the field. Fields then add up behind slits, edges and in a focus, where
  they do not today, see 40 in [bugs.md](bugs.md)
- [ ] The phase of gratings, 23 in [bugs.md](bugs.md). Without it, nothing adds up behind a monochromator
- [ ] Slope errors that belong to the surface, not to the ray. Drawn per ray, they look like a loss of coherence, while a real one only bends the wavefront
- [ ] Tests against Huygens' integral: one slit, two of different width, two behind a first one, circular openings, light at an angle
- [ ] Compare an undulator beamline with SRW

## One text per field, for doxygen and Python

The descriptions of the api's fields are comments now, and Python's docstrings need them as strings. The macros of the reflection can hold
them once: the compiler never sees a comment inside a macro, but doxygen fills it in. `Rays` works this way already. If the macro only lists
the fields of an ordinary struct, doxygen needs an alias, tested with 1.9.8:

```cpp
#define DESCRIBE(Struct, field, doc) /** @fielddoc{Struct::field} doc */ ...  // and `doc` as a string
```

```
ALIASES = "fielddoc{1}=@var \1 ^^ @brief "
```

- [ ] A text per field in the reflection macro, from the start

## Examples in Python and C++, with a link to try them

Most users will write Python. Every example in the docs is shown in Python and in C++, in tabs, and has a "Try it" link that
opens it in a Jupyter notebook: rayx is installed, the code is filled in, running it traces and plots the result.

```mermaid
graph LR
  E[one source per example] --> D[tabs in the docs]
  E --> N[notebook]
  D -->|Try it| S[RAYX server]
  N --> S
  N --> C[CI runs it]
```

**Now**

- [x] C++ examples of the sources, compiled and run by hand
- [x] Python examples of the sources, written ahead of the bindings: not tested, marked as a preview in their first line
- [x] The same for the elements, tracing, recipes and Getting Started

**Once the Python bindings exist**

- [ ] Compare the Python examples with the real api, remove the preview line. They assume that fields have the C++ names, as
  in the released package (rayx 0.4.7)
- [ ] Rename `LinSpaceDistribution::from`: `from` is a keyword in Python, it can be neither an argument nor an attribute.
  The examples use `from_` for now. `start` and `stop` would work in both languages
- [ ] A function that plots a trace, for the notebooks to show a result
- [ ] Trace the data of the figures in Python, in the scripts that draw them, and drop the C++ programs in `Scripts/figures/`. The CI can then run
  `all.py` and show which figures a change alters
- [ ] Generate the notebooks from the examples, so that each is written only once
- [ ] Test all examples in the CI: compile and run the C++ ones, run the Python ones as notebooks

**Once the RAYX server exists**, the one planned for the GUI

- [ ] JupyterHub, one container per visitor, with rayx, numpy and the plotting library installed
- [ ] Visitors run arbitrary code: isolate the containers, without access to the internal network, with limits for CPU, memory
  and time, and delete them when idle
- [ ] Decide who may use it: anyone, or only with a login
- [ ] One image per version of the docs (`dev`, `latest`), so that the examples fit the installed rayx
- [ ] Add the "Try it" links to the docs. They are plain links, the docs stay on GitHub Pages
- [ ] Start with the CPU, a GPU is not needed for examples
