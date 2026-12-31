# Style guide

What the code of RAYX has in common. Where this page is silent, do as the surrounding code does.

## Formatting

`.clang-format` decides: Google style with 4 spaces and lines of up to 150 characters. Format before you commit:

```bash
./format.sh                                    # everything below Intern/, from the root of the clone
ln -s ../../.pre-commit .git/hooks/pre-commit  # once: do it on every commit
```

The hook stops the commit if it changed a file: add the file again. The CI does not check the formatting.

Take `clang-format` from the [nix shell](building.md#prerequisites). Version 18, as in Ubuntu 24.04, also changes lines that nobody touched.
With another version, format only your own changes: `git clang-format`.

`// clang-format off` is fine around tables that read better by hand, such as `RAYX_RAY_ATTRS`.

## Names

| What | How | Example |
|---|---|---|
| types, enumerators | PascalCase | `SurfaceElement`, `EventType::Absorbed` |
| functions, variables, fields | camelCase | `importRml`, `lineDensity` |
| private members of a class | `m_` in front, but not in `Tracer/Pipeline/` | `m_selectedDevice` |
| constants | UPPER_CASE | `SAME_PLACE` |
| device and host buffers | `d_` and `h_` in front | `d_transforms`, `h_transforms` |
| macros | `RAYX_`, internal ones `RAYX_DETAIL_` | `RAYX_WARN` |

- A name says what a thing is, without abbreviations: `wavelength`, not `wl`. A formula's symbol needs a comment that says what it stands
  for and where the formula comes from.
- Booleans read as a statement: `isCoherent`, `withinOpening`, `hasBeamstop`.
- The members of the kernel's `Ray` are in snake_case, because the ray attributes are named like their columns in Python.

Older parts of the kernel, taken over from RAY-UI, still differ. Adapt them when you work on them.

## Files and namespaces

- `#pragma once`. Includes in quotes for RAYX with the full path, `"rayx/detail/Rays.h"`, in angle brackets for everything else.
- [Kernel functions](pipeline.md#kernel-rules) are only in headers. A longer one lists first what it offers, then comes the implementation.
- `rayx` is the public api and `rayx::detail` everything internal. Kernel functions are in `rayx::detail::kernel`. What only one `.cpp`
  needs goes into an unnamed namespace there.
- Export with `RAYX_API` what a user calls and that is not defined in a header. Nothing else.
- No `using namespace` in headers. The one exception is `rayx.h`, which puts `model_api` into `rayx`.

## Comments

Headers say what something means and what may be relied on. Sources say why it is done this way. Neither repeats the code.

```cpp
/// a rectangle
struct RectArea {
    double width;   ///< extent along local x [mm]; > 0
    double height;  ///< extent along local z [mm]; > 0
};
```

- Api fields: what it is, the unit in `[ ]`, then the valid range. The [reference](../reference/index.md) is generated from this.
- A header with more than one obvious purpose begins with `@file` and `@brief`.
- Cite the source of a formula: paper, author, year.
- Say so if something looks wrong but is intended, such as `complex::sqrt` instead of `sqrt` in `Crystal.h`.

## Code

- **Keep it simple.** Code is written for the next person who reads it.
- **`const` by default**, `auto` where the type is clear from the right side.
- **Types instead of flags.** A choice is a `std::variant` or an `enum class`, something optional a `std::optional`.
- **Fill structs with designated initializers**, `.width = 50.0`. A forgotten field then gives a warning.
- **No `new` or `delete`.** Raw pointers appear only in kernels and in the structs that go to the device, and never own anything.
- **Let the compiler check completeness.** A `switch` that must handle every enumerator has no `default`. Next to a chain of `std::get_if` stands a
  `static_assert` on the number of alternatives.
- **Report errors** as [below](#errors-and-logging).
- **In a kernel**, keep to [its rules](pipeline.md#kernel-rules).

## Errors and logging

| Situation | On the host | In a kernel |
|---|---|---|
| the input is wrong | `throw InvalidInputError()` | not reported |
| RAYX is wrong | `throw InternalError()`, with the source location | a [debug assert](debugging.md#checks-inside-a-kernel) |
| a feature is missing | `throw UnimplementedError()` | |
| the result is usable, but the user should know | `RAYX_WARN` | an event type |
| of interest while debugging | `RAYX_VERB`, off by default | |

- Every exception RAYX throws derives from `rayx::Error`. RAYX does not catch its own: a call that throws has produced nothing.
- Build the message by streaming: `throw InvalidInputError() << "the density is " << density;`.
- The arguments of a switched off `RAYX_VERB` are not evaluated, so an expensive message costs nothing.

Reference: [`Error.h`](../rayxLib/Error_8h.md), [`Logging.h`](../rayxLib/Logging_8h.md), [`Throw.h`](../rayxLib/Throw_8h.md)
