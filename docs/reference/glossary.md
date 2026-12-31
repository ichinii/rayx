# Glossary

### Area

The bound of an [element's](#element) surface. A ray outside it misses the element. [Areas](../elements/areas.md)

### Arm

The distance from the source to a mirror (entrance arm) or from the mirror to the image (exit arm). Below 0 it is virtual.
[Curvatures](../elements/curvatures.md#arms)

### Attribute

One property of an [event](#event), one column of the result: position, energy, order and so on. [Results](../guide/results.md#columns)

### Backend

The code compiled for one kind of [device](#device): CUDA, OpenMP or serial. [The tracing pipeline](../development/pipeline.md#backends)

### Batch

The rays traced at once. Its size limits the memory. It changes the order of the rows, nothing else. [Batches](../guide/tracing.md#batches)

### Beamline

The list of [objects](#object) that light passes, in RAYX and in a synchrotron. [How RAYX works](../guide/index.md)

### Beam

The ideal ray through a beamline that objects are placed on. [Building along the beam](../guide/beam.md)

### Behavior

What an [element](#element) does to a ray: reflect, diffract, transmit, absorb, record. [Elements](../elements/index.md)

### Coating

Thin layers on a mirror or a foil. [Coatings](../elements/mirrors.md#coatings)

### Coherent

All rays belong to one wave, with fixed phases between them. [Coherent waves](../sources/point-and-product-source.md#coherent-waves)

### Critical energy

The photon energy that halves the power a bending magnet radiates. [Dipole source](../sources/dipole-source.md)

### Curvature

The shape of an [element's](#element) surface. [Curvatures](../elements/curvatures.md)

### Detector

An [element](#element) that records rays and does nothing else to them. [Detectors](../elements/slits-and-detectors.md#detectors)

### Device

What a trace runs on: a GPU, all cores of a CPU, or one of them. [Devices](../guide/tracing.md#devices)

### Electric field

What each ray carries: three complex amplitudes, from which intensity, polarization and phase follow. [Electric field and polarization](../guide/polarization.md)

### Element

An object that light hits: a surface with an [area](#area), a [curvature](#curvature), [slope errors](#slope-error) and a [behavior](#behavior). [Elements](../elements/index.md)

### Event

A ray emitted at a source or hitting an element, one row of the result. [Event types](../guide/results.md#event-types)

### Global frame

The coordinate system all objects are placed in. [Placing objects](../guide/placement.md#coordinates)

### Grazing angle

The angle between a ray and the surface, not the normal. 0 is parallel to the surface. X-ray optics work at small ones, where mirrors still reflect.

### Intensity

|E|² of a ray, a weight without a unit. Only ratios mean something. [Intensity](../guide/results.md#intensity)

### KB pair

Two mirrors after Kirkpatrick and Baez: one focuses vertically, the other horizontally. [Focus with a KB pair](../guide/recipes.md#focus-with-a-kb-pair)

### Kernel

A function that a [device](#device) runs once per thread, for one ray each. [A kernel for each kind](../development/performance.md#kinds)

### Local frame

The coordinate system of one [object](#object). On an element y is the normal, at a source z is the beam. Events are in this frame.
[Elements](../elements/index.md#local-frame)

### Lowering

Translating the model a user writes into the one the tracer runs on. [The three models](../development/model-layers.md)

### Material

What a mirror, a foil or a layer is made of: a chemical formula and a density, or a constant refractive index. [Materials](../guide/materials.md)

### Meridional

Along the beam on an element, its local z. The other direction is [sagittal](#sagittal). [Slope errors](../elements/slope-errors.md)

### nff

The files with the atomic scattering factors of the chemical elements. RAYX computes refractive indices from them. [Materials](../guide/materials.md)

### Object

A source or an element of a [beamline](#beamline). It has a name and a [pose](#pose).

### Optical path length

The distance a ray has travelled. [Electric field and polarization](../guide/polarization.md)

### Order

The diffraction order of a [grating](../elements/gratings.md) or a [zone plate](../elements/zone-plates.md). 0 is the reflection.

### Path

A ray from its emission to its last event. All its events share a `path_id`.

### Pose

Where an [object](#object) is and how it is turned: a position and three angles. [Poses](../guide/poses.md)

### RML

The file format of [RAY-UI](../guide/ray-ui.md), the predecessor of RAYX.

### RZP

Reflection zone plate: a grating whose lines are curved and spaced so that it focuses. [Reflection zone plates](../elements/zone-plates.md)

### Sagittal

Across the beam on an element, its local x. The other direction is [meridional](#meridional)

### Seed

The number all random draws depend on. [Seed](../guide/tracing.md#seed)

### Sequential

Rays visit the elements in the order of the list. In non-sequential tracing they hit whatever is ahead of them. [Sequential](../guide/tracing.md#sequential)

### Slope error

Random tilts of a surface, from polishing. [Slope errors](../elements/slope-errors.md)

### Stokes parameters

Four numbers that describe the polarization of light. [Electric field and polarization](../guide/polarization.md)

### Substrate

The body of a mirror or foil, below its [coating](#coating)

### VLS

Variable line spacing: a grating whose line density changes along the surface. [Gratings](../elements/gratings.md)

### Warp

32 threads of a GPU that get each instruction together. [What a GPU wants](../development/performance.md#gpu)

### Wavefront

Tracing all rays of a [batch](#batch) step by step together, instead of each to its end. [Why it is fast](../development/performance.md)
