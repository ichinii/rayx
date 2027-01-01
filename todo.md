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
- [ ] Do not trace what is not recorded. No element looks at the electric field, the optical path length, the order, `path_id` or `path_event_id` to
  decide where a ray goes. They are about half of what a bounce reads and writes
  - [ ] The field is worth a kernel of its own, with and without it: a mirror needs Fresnel's equations and the materials for nothing else
  - [ ] For the others, a check for a missing column should do
- [ ] Sequential: close the gaps of lost rays on the device. `RowCollector` does it on the host now, and copies the gaps along
- [ ] Draw random numbers with splitmix64 instead of Squares: two 64 bit multiplications per number instead of about five, which a GPU has to emulate.
  Every number drawn for a given seed changes. See the `TODO` in `Rng.h`

**Renew**

- [ ] Update to alpaka 3, then remove our own complex numbers from the kernels, `Complex.h`
  - [ ] Check first whether it is worth it: alpaka 3.0.0 has no dynamic scheduling for OpenMP, `OmpBlocks.hpp` is a plain `#pragma omp for`. Without
    it, a trace takes as long on two equal cores, but 1.4 to 3 times as long if one of them is busy with something else. Measure it on a CPU with
    performance and efficiency cores, and on many cores
  - [ ] If it matters: let the threads fetch their blocks themselves in `forEachIndex`, or ask alpaka for it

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
