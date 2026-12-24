# The three models

RAYX describes a beamline three times, each time for another reader. Every layer is free to change without the others.

| Model | Written for | So it is |
|---|---|---|
| `model_api` | the user | complete, documented, in the user's terms |
| `model_ir` | the lowering | smaller: fewer curvatures, materials by index |
| `model_core` | the device | flat: plain structs and pointers that `memcpy` can copy |

Without the middle layer, every shape and convenience of the api would have to exist in the kernel, on the GPU. Without the last
one, the kernel would need `std::vector`.

## What each step does

**`toIr`**, in `Model/model_api_to_ir.cpp`:

- turns sphere, ellipsoid, paraboloid, cone and cylinder into a quadric. Nine [curvatures](../elements/curvatures.md) become four
- collects the [materials](../guide/materials.md), each once per formula *and* density, and computes a table of refractive indices
  for each. Layers and substrates keep only an index
- turns the `couplingId`s of a [`ProductSource`](../sources/point-and-product-source.md) into numbered dimensions
- copies everything else field by field

**`toCore`**, in `Tracer/model_ir_to_core.h`:

- splits each element into transform, geometry and behavior, one buffer each. The search for the next hit reads only the first two
- computes the inverse of each `globalTransform`
- derives per source what every ray would otherwise compute again, such as the beam size of an
  [undulator](../sources/simple-undulator-source.md)
- uploads the buffers. A type that owns a `std::vector` gets a buffer of its own and keeps a pointer to it

![behaviors point to coating buffers, the layers index one material table](../res/development/model-layers-buffers-light.svg#only-light)
![behaviors point to coating buffers, the layers index one material table](../res/development/model-layers-buffers-dark.svg#only-dark)
/// caption
Device buffers of three elements. The substrates index the material table too
///

`model_core::TraceParams` owns all buffers of a trace, so the pointers stay valid as long as it lives.

## One mirror through the layers

A silicon mirror with 2 nm carbon on 30 nm platinum:

```cpp
const auto mirror = rayx::MirrorBehavior{
    .substrate = rayx::materials::bulk::Si,
    .coating   = {{rayx::materials::thin::AmorphousCarbon, 2.0}, {rayx::materials::thin::Pt, 30.0}},
};
```

| | `substrate` | `coating` |
|---|---|---|
| `model_api` | `{"Si", 2.329}` | `vector`: `{"C", 2.1}`, 2 nm; `{"Pt", 20.4}`, 30 nm |
| `model_ir` | `0` | `vector`: `1`, 2 nm; `2`, 30 nm |
| `model_core` | `0` | `layers`: a device pointer; `numLayers`: 2 |

In the kernel, `behaveMirror` calls `getRefractiveIndex(energy, material, materials)`, a binary search in the table of that material.

## Keeping the models in step

Each choice, such as area or behavior, is a `std::variant` in all three models. The types of `model_api` and `model_ir` are declared
independently. Where `toIr` converts one to one, the compiler sees a difference:

| You change | What happens |
|---|---|
| a field of an api struct | error: the structured binding in `toIr` has the wrong number of names |
| a field of an ir or core struct | warning `-Wmissing-field-initializers` |
| an api enumerator | warning `-Wswitch` |
| an alternative of a variant | errors: a `static_assert`, and the deleted fallback `toIr` or `toCore` |

The CI treats [warnings as errors](testing.md#continuous-integration).

!!! warning "Where the compiler is silent"
    - a new field or enumerator of a curvature that becomes a quadric: sphere, ellipsoid, paraboloid, cone, cylinder. Their `toIr` reads
      single fields and compares enumerators with `if`
    - a new `model_ir` field of a type with a struct of its own in `model_core`: mirror, foil, slit, `SurfaceElement` and every source.
      `toCore` does not notice that it drops the field
    - a new `model_ir` enumerator

Which places to touch when you add something is listed in [Extending RAYX](extending.md).

Reference: [`model_api.h`](../rayxLib/model__api_8h.md), [`model_ir.h`](../rayxLib/model__ir_8h.md),
[`model_core.h`](../rayxLib/model__core_8h.md)
