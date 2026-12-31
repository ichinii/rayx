# How RAYX works

You describe a **beamline**, a list of objects: sources and elements. A **tracer** sends rays through it. Whenever a ray is
emitted or hits an element, that is an **event**. The result, `Rays`, is a table with one row per event.

```mermaid
graph LR
  B["Beamline<br/>sources, elements"] --> T["Tracer<br/>on a CPU or GPU"]
  P["TraceParams<br/>seed, mode, what to record"] --> T
  T --> R["Rays<br/>one row per event"]
```

One ray through three objects gives three events:

![one ray with event 0 at the source, event 1 at the mirror and event 2 at the detector](../res/guide/index-events-light.svg#only-light)
![one ray with event 0 at the source, event 1 at the mirror and event 2 at the detector](../res/guide/index-events-dark.svg#only-dark)
/// caption
A traced ray, the numbers are its `path_event_id`. A gold mirror 200 mm from the source, hit at 20° grazing, and a
detector 190 mm behind it
///

The rows of this ray, with some of the columns:

| `path_event_id` | `event_type` | object | `position_x`, `_y`, `_z` [mm] |
|---|---|---|---|
| 0 | `Emitted` | source | 0.0, 0.0, 0.0 |
| 1 | `HitElement` | mirror | 7.4, 0.0, −16.2 |
| 2 | `HitElement` | detector | 15.6, 0.0, 11.7 |

- **Every object has a name and a [place](placement.md)**, and its own coordinate system. Positions and directions in the
  result are relative to the object of the event. A flat element lies in its local xz plane, so its hits have y = 0.
- **`rays.id_by_name["mirror"]`** is the `object_id` of the events at the mirror.
- **An event shows the ray as it leaves**: behind a mirror with the new direction and the electric field after the
  reflection.
- **Elements lower a ray's intensity**, they do not remove rays at random. A ray ends where a slit stops it, where it
  misses the next element (sequential tracing) or meets no further one. See
  [How a path ends](results.md#how-a-path-ends).

## Units

Lengths are in mm, angles in rad, energies in eV. The exceptions:

| Unit | Where |
|---|---|
| nm | thickness of [coatings](../elements/mirrors.md#coatings) and [foils](../elements/foils.md), `designWavelength` of [zone plates](../elements/zone-plates.md), `dSpacing2` of [crystals](../elements/crystals.md); nm³ for `unitCellVolume` |
| arcsec | [slope errors](../elements/slope-errors.md) |
| m, µm, µrad | [undulator](../sources/simple-undulator-source.md): length; size and divergence of the electron beam |
| m, GeV, keV, µrad | [dipole](../sources/dipole-source.md): radius, electron energy, critical energy, divergence of the electron beam |
| 1/mm, g/cm³ | line density of [gratings](../elements/gratings.md), density of [materials](materials.md) |

## Names in Python and C++

Functions, methods and the columns of the result are in snake_case in Python and in camelCase in C++: `import_rml` and
`importRml`, `position_x` and `positionX`. Types and their fields have the same names in both. The text of these pages uses
the Python names.

## Read on

| Page | Answers |
|---|---|
| [Placing objects](placement.md) | Which coordinates and angles are there? |
| [Building along the beam](beam.md) | How do I put one object after the other? |
| [Poses](poses.md) | How do I place something by hand, or misalign it? |
| [Tracing](tracing.md) | Which mode, device and seed? What is recorded? |
| [Results](results.md) | What do the columns mean? How do I get a transmission or an image? |
| [Electric field and polarization](polarization.md) | What are the intensity, phase and polarization of a ray? |
| [Materials](materials.md) | Which materials are there, and for which energies? |
| [Recipes](recipes.md) | How do I scan an energy, find a focus, ...? |
| [Coming from RAY-UI](ray-ui.md) | How do I import an RML file, and what differs? |

The objects themselves: [Sources](../sources/index.md) and [Elements](../elements/index.md). A first program, step by step:
[Your first beamline](../getting-started.md).

Reference: [`Beamline`](../rayxLib/structrayx_1_1model__api_1_1Beamline.md),
[`Tracer`](../rayxLib/classrayx_1_1Tracer.md), [`Rays`](../rayxLib/structrayx_1_1Rays.md)
