# Installation

=== "Python"

    ```bash
    pip install rayx
    ```

    For Linux x86_64 with Python 3.12 or newer. The released package has the old api of
    [rayx-python](https://github.com/hz-b/rayx-python). Bindings for the api these docs describe are not released yet.
    The rest of this page is about the C++ library.

=== "C++"

    RAYX is built from source, as part of the project that uses it.

## Requirements

- Linux or Windows; macOS is not supported
- CMake 3.25 or newer and a C++20 compiler: GCC 14, Clang 21 and MSVC are tested
- optional: OpenMP, for tracing on all cores of the CPU
- optional: CUDA, for tracing on an NVIDIA GPU. The host compiler is then GCC, on Windows MSVC
- optional: HDF5, for writing results to hdf5 files

Without OpenMP and CUDA, RAYX traces on a single CPU thread.

## Including RAYX

With `FetchContent`, which downloads RAYX and its submodules at configure time:

```cmake
include(FetchContent)
FetchContent_Declare(rayx
    GIT_REPOSITORY https://github.com/ichinii/rayx.git
    GIT_TAG        statically_typed_api_fix_curvatures_poseandgroup)  # hz-b/rayx still has the old api
FetchContent_MakeAvailable(rayx)

target_link_libraries(my_program PRIVATE rayx::lib)
```

Or as a git submodule (`git submodule add -b statically_typed_api_fix_curvatures_poseandgroup https://github.com/ichinii/rayx.git`, then `git submodule update --init
--recursive`) with `add_subdirectory(rayx)` in place of the FetchContent lines.

Linking `rayx::lib` gives your target RAYX's headers, `#include <rayx/rayx.h>`, and glm, whose vector and matrix types
the api uses. Include only `rayx/rayx.h`: every other header is internal and may change.

### Options

Set them before `FetchContent_MakeAvailable` or `add_subdirectory`, e.g. `set(RAYX_ENABLE_CUDA OFF)`:

| Option | Default | |
|---|---|---|
| `RAYX_ENABLE_OPENMP` | `ON` | trace on the CPU with OpenMP, if found |
| `RAYX_REQUIRE_OPENMP` | `OFF` | fail the configuration if OpenMP is not found |
| `RAYX_ENABLE_CUDA` | `ON` | trace on the GPU with CUDA, if found |
| `RAYX_REQUIRE_CUDA` | `OFF` | fail the configuration if CUDA is not found |
| `CMAKE_CUDA_ARCHITECTURES` | `all-major` | the GPU architectures to compile for. `native` compiles for your GPU only, which is faster |
| `RAYX_ENABLE_H5` | `ON` | write hdf5 files, if HDF5 is found |
| `RAYX_REQUIRE_H5` | `OFF` | fail the configuration if HDF5 is not found |
| `RAYX_STATIC_LIB` | `OFF` | build `librayx.a` instead of the shared `librayx.so` / `rayx.dll` |
| `RAYX_CUSTOM_DATA_DIR` | empty | the directory the data is installed to and looked up in, instead of `share/RAYX` |
| `RAYX_INSTALL` | `OFF` when included | add RAYX's install rules to your install: the library and its data |

Which backends a build has is visible to your code as `RAYX_OPENMP_ENABLED`, `RAYX_CUDA_ENABLED` and
`RAYX_H5_ENABLED`.

### glm

RAYX's api uses glm's types, so RAYX and your project must use the same glm. If your project has its own glm, define
the target `glm::glm` before including RAYX, and RAYX is compiled against it. Otherwise RAYX brings its own as
`glm::glm`, which your project can link too.

## RAYX's data

RAYX reads the material tables from a directory `Data/`, which holds `nff/`, at runtime. It looks, in this order,

1. in the directories added with `rayx::addDataDirectory("path/to/Data")` before the first trace
2. next to the RAYX library, where building RAYX puts them
3. at `<prefix>/share/RAYX/Data` next to an installed `<prefix>/lib/librayx.so`
4. next to the running executable

With RAYX as a shared library, this works without anything to do. Linked statically, RAYX is part of your executable,
so the data has to be next to that: `rayx_copy_data(my_program)` in your CMake copies it there after each build. The
same goes for anything you move or package along with RAYX, e.g. a Python module.

If no directory holds the data, the first trace throws `rayx::InvalidInputError`, naming every directory it searched.

## nix

The repository's flake builds the library: `nix build "git+https://github.com/ichinii/rayx?ref=statically_typed_api_fix_curvatures_poseandgroup"` (built with CUDA) gives
`lib/librayx.so` and `share/RAYX/Data`.
