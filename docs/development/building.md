# Building

For working on RAYX itself. To use RAYX in your own program, see [Installation](../installation.md).

```bash
git clone --recurse-submodules -b statically_typed_api_fix_curvatures_poseandgroup https://github.com/ichinii/rayx.git
cd rayx
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DRAYX_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build
```

The library lands in `build/lib/release/`, the test binary in `build/bin/release/`, each with the material data `Data/` beside it. On Windows,
`rayx.dll` is in `bin/` too. Other [build types](#build-types) have other directories.

## Prerequisites

As in [Installation](../installation.md#requirements), and preferably Ninja. What is optional and missing is switched off with a warning. The
CI uses CUDA 12.8 and 12.9.

=== "nix"

    ```bash
    nix develop -i            # GCC 14 and nvcc
    nix develop -i .#clang21  # Clang 21, no CUDA
    ```

    The shells bring every dependency, gdb, valgrind and `clang-format`. `-i` hides the libraries of your system, which CMake would
    otherwise mix in.

=== "Ubuntu"

    ```bash
    sudo apt install cmake ninja-build g++ libhdf5-dev
    ```

=== "Fedora"

    ```bash
    sudo dnf install cmake ninja-build gcc-c++ hdf5-devel
    ```

=== "Windows"

    Install [CMake](https://cmake.org/download/) and [Visual Studio](https://visualstudio.microsoft.com/downloads/) with its C++
    compiler. Optionally, install [HDF5](https://github.com/HDFGroup/hdf5/releases) and
    [CUDA](https://developer.nvidia.com/cuda-downloads).

## Build types

| `CMAKE_BUILD_TYPE` | Use it for | Below `build/` |
|---|---|---|
| `Release` | tracing and testing | `lib/release/`, `bin/release/` |
| `Debug` | stepping through code. [Checks in the kernel](debugging.md#checks-inside-a-kernel) print and abort | `lib/debug/`, `bin/debug/` |
| `RelWithDebInfo` | profiling. The checks only print | `Intern/rayx-lib/`, its `tests/` |

## Options for developers

The options that choose backends and file formats are listed in [Installation](../installation.md#options).

| Option | Default | |
|---|---|---|
| `RAYX_BUILD_TESTS` | `OFF` | build `rayx-lib-tests` |
| `RAYX_WERROR` | `OFF` | treat warnings as errors, as the CI does |
| `RAYX_ENABLE_COVERAGE` | `OFF` | see [Coverage](testing.md#coverage) |
| `RAYX_KERNEL_DEBUG` | `OFF` | see [On the GPU](debugging.md#on-the-gpu) |

## Good to know

- **A new `.cpp` file** is only found after running `cmake -S . -B build` again.
- **The test binary compiles RAYX's sources a second time**, to reach what the shared library hides. While you work, build only what you
  need: `cmake --build build --target rayx-lib` or `rayx-lib-tests`.
- **A CUDA build also runs without a GPU** and traces on the CPU there.
- **Submodules** missing or outdated: `git submodule update --init --recursive`.
