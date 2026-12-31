# Testing

All tests are in one binary, `rayx-lib-tests`, built with `-DRAYX_BUILD_TESTS=ON`:

```bash
ctest --test-dir build                                      # everything
ctest --test-dir build -L Analytic                          # one layer
build/bin/release/rayx-lib-tests --gtest_filter=Pipeline_*  # by name
build/bin/release/rayx-lib-tests --rayx-verbose             # with rayx's verbose log
```

A test states what must be true, from physics or the documented api. It is never written from what the code returns, because it would
then agree with the code's bugs. A failing test is a finding: no tolerance is loosened to make it pass.

## Which layer? { #which-layer }

The name of each suite begins with its layer, such as `Invariant_Mirror`. The files of a layer are in `tests/<layer>/`.

| You check | Layer |
|---|---|
| one building block against an independent truth: random numbers, a material table, reading back a file | `Component` |
| a law that holds for any input: unit directions, the law of reflection | `Invariant` |
| the logic of tracing: batches, seeds, masks, order of events, the [wavefront](wavefront.md) against the megakernel | `Pipeline` |
| a small beamline against a closed formula: Fresnel, the grating equation | `Analytic` |
| an import, or numbers, against RAY-UI | `Reference` |
| that wrong input is rejected | `Validation`, disabled until RAYX validates its input |

[The tests' README](https://github.com/ichinii/rayx/blob/statically_typed_api_doc/Intern/rayx-lib/tests/README.md) has the principles in full, the conventions,
and the helpers. Differences to RAY-UI that are intended are explained in
[`RAYUI_DEVIATIONS.md`](https://github.com/ichinii/rayx/blob/statically_typed_api_doc/Intern/rayx-lib/tests/reference/RAYUI_DEVIATIONS.md).

## Writing a test

Put a `.cpp` below `tests/` and run CMake again. The helpers place the elements and trace on each backend:

```cpp
#include <gtest/gtest.h>

#include "support/Backends.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;

class Invariant_Example : public testing::TestWithParam<DeviceType> {};

/// a detector perpendicular to the beam is hit by every ray, 100 mm from the source
TEST_P(Invariant_Example, EveryRayArrives) {
    const auto beamline = Beamline{{pointSource(1000), detector(screenAt({0, 0, 100}))}};
    const auto rays     = trace(beamline, GetParam(), {.seed = 1});

    const auto hits = eventsAt(rays, 1);
    ASSERT_EQ(hits.size(), 1000u);
    for (const int i : hits) EXPECT_NEAR(rays.opticalPathLength[i], 100.0, 1e-9);
}

INSTANTIATE_TEST_SUITE_P(, Invariant_Example, testing::ValuesIn(backends()), backendName);
```

- `backends()` lists the backends that are compiled in and have a device. `runOnDevice` in `support/DeviceRun.h` tests a single kernel
  function inside a real kernel.
- Random results: a fixed seed, and a tolerance of `K_SIGMA` standard errors for the number of samples.
- Look up events with `eventsAt` or by `pathId` and `pathEventId`. Their [order](pipeline.md#events) is not fixed.

## Continuous integration

| Workflow | Checks |
|---|---|
| `testNix` | GCC 14 with CUDA and Clang 21, each in Release and Debug; the nix package |
| `testUbuntuGccCudaOpenmpHdf5`, `testUbuntuClangOpenmpHdf5`, `testWindowsMsvcCudaOpenmpHdf5` | build and tests outside of nix |
| `testConsumer` | the program of [Your first beamline](../getting-started.md), built as a project of its own that includes RAYX |
| `testMkdocsBuild` | this documentation, with `--strict` |
| `checkChangelog` | that a pull request changes `CHANGELOG.md`; does not block |

The test builds treat warnings as errors. They run for pushes to every branch, except those named `*_doc`, and for pull requests from forks.

!!! warning "No GPU in the CI"
    The CUDA builds compile there, but the tests run on the CPU. After a change to the kernel, run the tests on a machine with an NVIDIA
    GPU yourself.

## Coverage

With Clang, in a Debug build:

```bash
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug \
    -DRAYX_ENABLE_CUDA=OFF -DRAYX_BUILD_TESTS=ON -DRAYX_ENABLE_COVERAGE=ON
cmake --build build --target rayx-lib-tests
ctest --test-dir build

llvm-profdata merge -o build/coverage/rayx.profdata build/coverage/*.profraw
llvm-cov report build/bin/debug/rayx-lib-tests -instr-profile=build/coverage/rayx.profdata Intern/rayx-lib/src
llvm-cov show build/bin/debug/rayx-lib-tests -instr-profile=build/coverage/rayx.profdata -format=html \
    -output-dir=build/coverage/html Intern/rayx-lib/src
```

An instrumented program started without `ctest` writes its profile to the directory it runs in.
