# Debugging

RAYX is a library, so you debug a program that uses it: your own or `rayx-lib-tests`.

## First: narrow it down

1. **Turn on the log.** `rayx::setLogVerboseEnabled(true)`, or `--rayx-verbose` for the tests, prints the device, the data directory, the
   materials, and per batch the rays and events:

    ```
    [verb] creating tracer on device 0 - type: CpuSerial, name: ...
    [verb] read 439 scattering factors of 'Au' from au.nff, covering 29.3 - 30000 eV (67 row(s) without an f1 value skipped)
    [verb] tracing sequentially through 2 object(s): 1 source(s) and 1 surface element(s)
    [verb] traced 100 ray(s) in 1 batch(es), recording 200 event(s)
    ```

2. **Look at the events.** Follow one `pathId` through its events. Where does its position, direction or field go wrong? Remember that they
   are in the [frame of the element](../guide/poses.md#local-to-global).
3. **Trace on `DeviceType::CpuSerial`.** It runs the same kernels as the GPU, one ray after the other, and any debugger can step
   through them.

## Stop at one ray

With a Debug build of RAYX and `CpuSerial`, stop at the ray whose `pathId` is wrong:

```bash
gdb ./my_program
(gdb) set breakpoint pending on
(gdb) break rayx::detail::kernel::behaveMirror if ray.path_id == 42
(gdb) run
(gdb) print ray.position
```

In sequential tracing, the kernels do not load the `path_id`, and this breakpoint never stops. Stop by the ray's slot instead, its number within the
[batch](pipeline.md#batches), and from there go on to `behaveMirror`:

```bash
(gdb) break rayx::detail::kernel::shadeElement if i == 42
```

Good places to stop, in `rayx::detail::kernel`:

| | Sequential | Non-sequential |
|---|---|---|
| finding the hit | `intersectElement` | `intersectNearest` |
| what it does to the ray | `shadeElement` | `shadeInto` |
| the ray in question | `i`, the same slot at every element | `i`, or `src` and `dst`: a [new slot](wavefront.md#one-bounce) after every hit |

The rays leave their source in `genRay`.

For one test: `gdb --args build/bin/debug/rayx-lib-tests --gtest_filter=Analytic_Foil*`. In VS Code, use the same two values in a
[launch configuration](https://code.visualstudio.com/docs/cpp/launch-json-reference):

```json
"program": "${workspaceFolder}/build/bin/debug/rayx-lib-tests",
"args": ["--gtest_filter=Analytic_Foil*"]
```

## Checks inside a kernel

A kernel can neither throw nor log. `Kernel/Throw.h` has macros that print instead. They take a `printf` format:

```cpp
RAYX_DETAIL_KERNEL_DEBUG_ASSERT(min <= max, "min %f must not exceed max %f", min, max);
```

| `RAYX_DETAIL_KERNEL_...` | Release | RelWithDebInfo | Debug |
|---|---|---|---|
| `THROW`, `ASSERT` | prints | prints | prints and aborts |
| `DEBUG_THROW`, `DEBUG_ASSERT` | nothing | prints | prints and aborts |
| `WARN` | prints | prints | prints |
| `DEBUG_WARN` | nothing | prints | prints |

A program that is wrong in Release but aborts in Debug has probably failed one of these checks.

## On the GPU

- Do the results differ from the CPU? By more than round-off in many rays, that is a bug; in a single ray
  [not necessarily](pipeline.md#backends). Run the `Pipeline_Backends` tests on the machine with the GPU.
- `cuda-gdb` comes with the default nix shell.
- `-DRAYX_KERNEL_DEBUG=ON` makes nvcc report the registers and memory of each kernel, and adds line numbers for profiling with
  NVIDIA Nsight Compute.
