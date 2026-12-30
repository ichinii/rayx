# Reference

The main types of `#include <rayx/rayx.h>`, each with its page in the C++ reference and in these docs. The C++ reference is
generated from the comments in the headers. They state the unit, the valid range and the rules of the fields.

## Beamline

| Type | Is | Explained in |
|---|---|---|
| [`Beamline`](../rayxLib/structrayx_1_1model__api_1_1Beamline.md) | the list of sources and elements | [How RAYX works](../guide/index.md) |
| [`SurfaceElement`](../rayxLib/structrayx_1_1model__api_1_1SurfaceElement.md) | an element: a surface that acts on rays | [Elements](../elements/index.md) |

## Sources

| Type | Is | Explained in |
|---|---|---|
| [`PointSource`](../rayxLib/structrayx_1_1model__api_1_1PointSource.md) | random rays of an artificial beam | [Point and product source](../sources/point-and-product-source.md#pointsource) |
| [`ProductSource`](../rayxLib/structrayx_1_1model__api_1_1ProductSource.md) | a grid of rays | [Point and product source](../sources/point-and-product-source.md#productsource) |
| [`SimpleUndulatorSource`](../rayxLib/structrayx_1_1model__api_1_1SimpleUndulatorSource.md) | an undulator | [Simple undulator source](../sources/simple-undulator-source.md) |
| [`DipoleSource`](../rayxLib/structrayx_1_1model__api_1_1DipoleSource.md) | a bending magnet | [Dipole source](../sources/dipole-source.md) |

Distributions of their values: [`UniformDistribution`](../rayxLib/structrayx_1_1model__api_1_1UniformDistribution.md),
[`GaussianDistribution`](../rayxLib/structrayx_1_1model__api_1_1GaussianDistribution.md),
[`WeightedValuesDistribution`](../rayxLib/structrayx_1_1model__api_1_1WeightedValuesDistribution.md) for the point source,
[`LinSpaceDistribution`](../rayxLib/structrayx_1_1model__api_1_1LinSpaceDistribution.md),
[`ValuesDistribution`](../rayxLib/structrayx_1_1model__api_1_1ValuesDistribution.md) for the product source.

## Elements

| Type | Is | Explained in |
|---|---|---|
| [`MirrorBehavior`](../rayxLib/structrayx_1_1model__api_1_1MirrorBehavior.md) | reflects | [Mirrors and coatings](../elements/mirrors.md) |
| [`FoilBehavior`](../rayxLib/structrayx_1_1model__api_1_1FoilBehavior.md) | transmits | [Foils](../elements/foils.md) |
| [`GratingBehavior`](../rayxLib/structrayx_1_1model__api_1_1GratingBehavior.md) | diffracts by lines | [Gratings](../elements/gratings.md) |
| [`RzpBehavior`](../rayxLib/structrayx_1_1model__api_1_1RzpBehavior.md) | diffracts by a zone plate | [Reflection zone plates](../elements/zone-plates.md) |
| [`CrystalBehavior`](../rayxLib/structrayx_1_1model__api_1_1CrystalBehavior.md) | reflects by Bragg diffraction | [Crystals](../elements/crystals.md) |
| [`SlitBehavior`](../rayxLib/structrayx_1_1model__api_1_1SlitBehavior.md) | cuts and diffracts | [Slits](../elements/slits-and-detectors.md#slits) |
| [`DetectorBehavior`](../rayxLib/structrayx_1_1model__api_1_1DetectorBehavior.md) | records | [Detectors](../elements/slits-and-detectors.md#detectors) |
| [`CoatingLayer`](../rayxLib/structrayx_1_1model__api_1_1CoatingLayer.md) | a layer of a coating | [Coatings](../elements/mirrors.md#coatings) |
| [`SlopeError`](../rayxLib/structrayx_1_1model__api_1_1SlopeError.md) | random tilts of the surface | [Slope errors](../elements/slope-errors.md) |

Areas: [`UnlimitedArea`](../rayxLib/structrayx_1_1model__api_1_1UnlimitedArea.md), [`RectArea`](../rayxLib/structrayx_1_1model__api_1_1RectArea.md), [`EllipseArea`](../rayxLib/structrayx_1_1model__api_1_1EllipseArea.md),
[`TrapezoidArea`](../rayxLib/structrayx_1_1model__api_1_1TrapezoidArea.md), see [Areas](../elements/areas.md).

Curvatures: [`FlatCurvature`](../rayxLib/structrayx_1_1model__api_1_1FlatCurvature.md), [`SphereArms`](../rayxLib/structrayx_1_1model__api_1_1SphereArms.md), [`SphereRadius`](../rayxLib/structrayx_1_1model__api_1_1SphereRadius.md),
[`CylinderArms`](../rayxLib/structrayx_1_1model__api_1_1CylinderArms.md), [`CylinderRadius`](../rayxLib/structrayx_1_1model__api_1_1CylinderRadius.md), [`ToroidArms`](../rayxLib/structrayx_1_1model__api_1_1ToroidArms.md),
[`ToroidSeparateArms`](../rayxLib/structrayx_1_1model__api_1_1ToroidSeparateArms.md), [`ToroidRadii`](../rayxLib/structrayx_1_1model__api_1_1ToroidRadii.md), [`EllipsoidArms`](../rayxLib/structrayx_1_1model__api_1_1EllipsoidArms.md),
[`EllipsoidAxes`](../rayxLib/structrayx_1_1model__api_1_1EllipsoidAxes.md), [`EllipticCylinderArms`](../rayxLib/structrayx_1_1model__api_1_1EllipticCylinderArms.md), [`EllipticCylinderAxes`](../rayxLib/structrayx_1_1model__api_1_1EllipticCylinderAxes.md),
[`TriaxialEllipsoidArms`](../rayxLib/structrayx_1_1model__api_1_1TriaxialEllipsoidArms.md), [`TriaxialEllipsoidAxes`](../rayxLib/structrayx_1_1model__api_1_1TriaxialEllipsoidAxes.md), [`ParaboloidArm`](../rayxLib/structrayx_1_1model__api_1_1ParaboloidArm.md),
[`ParaboloidVertex`](../rayxLib/structrayx_1_1model__api_1_1ParaboloidVertex.md), [`ParabolicCylinderArm`](../rayxLib/structrayx_1_1model__api_1_1ParabolicCylinderArm.md), [`ParabolicCylinderVertex`](../rayxLib/structrayx_1_1model__api_1_1ParabolicCylinderVertex.md),
[`HyperboloidArms`](../rayxLib/structrayx_1_1model__api_1_1HyperboloidArms.md), [`HyperboloidAxes`](../rayxLib/structrayx_1_1model__api_1_1HyperboloidAxes.md), [`HyperbolicCylinderArms`](../rayxLib/structrayx_1_1model__api_1_1HyperbolicCylinderArms.md),
[`HyperbolicCylinderAxes`](../rayxLib/structrayx_1_1model__api_1_1HyperbolicCylinderAxes.md), [`ConeArms`](../rayxLib/structrayx_1_1model__api_1_1ConeArms.md), [`ConeAngle`](../rayxLib/structrayx_1_1model__api_1_1ConeAngle.md),
[`ConeRadii`](../rayxLib/structrayx_1_1model__api_1_1ConeRadii.md), [`QuadricCurvature`](../rayxLib/structrayx_1_1model__api_1_1QuadricCurvature.md), [`CubicCurvature`](../rayxLib/structrayx_1_1model__api_1_1CubicCurvature.md),
see [Curvatures](../elements/curvatures.md). `convert` and what it takes are in [`model_api_convert.h`](../rayxLib/model__api__convert_8h.md), see
[Converting](../elements/curvatures.md#converting).

## Tracing and results

| Type | Is | Explained in |
|---|---|---|
| [`Tracer`](../rayxLib/classrayx_1_1Tracer.md) | traces a beamline on a device | [Tracing](../guide/tracing.md) |
| [`TraceParams`](../rayxLib/structrayx_1_1TraceParams.md) | seed, mode, what to record | [Tracing](../guide/tracing.md) |
| [`DeviceConfig`](../rayxLib/classrayx_1_1DeviceConfig.md) | selects the device | [Devices](../guide/tracing.md#devices) |
| [`TraceModeSequential`](../rayxLib/structrayx_1_1TraceModeSequential.md), [`TraceModeNonSequential`](../rayxLib/structrayx_1_1TraceModeNonSequential.md) | how a ray finds the next element | [Which mode](../guide/tracing.md#which-mode) |
| [`Rays`](../rayxLib/structrayx_1_1Rays.md) | the recorded events, one column per attribute | [Results](../guide/results.md) |
| [`ChemicalMaterial`](../rayxLib/structrayx_1_1ChemicalMaterial.md), [`ConstantRefractiveIndex`](../rayxLib/structrayx_1_1ConstantRefractiveIndex.md) | a `Material`: a compound and its density, or a refractive index | [Materials](../guide/materials.md) |
| `RayAttrMask`, `EventType`, `DeviceType` | enums, [listed here](../rayxLib/namespacerayx.md) | [What is recorded](../guide/tracing.md#what-is-recorded), [Event types](../guide/results.md#event-types), [Devices](../guide/tracing.md#devices) |
| [`InvalidInputError`](../rayxLib/structrayx_1_1InvalidInputError.md) | thrown for input RAYX cannot work with; like all its errors an [`Error`](../rayxLib/classrayx_1_1Error.md) | [Limitations](../limitations.md) |

## Everything else

- [Enums and functions](../rayxLib/namespacerayx.md) of `rayx`, and the [enums](../rayxLib/namespacerayx_1_1model__api.md) of the model
- [Classes](../rayxLib/annotated.md), [functions](../rayxLib/functions.md), [files](../rayxLib/files.md): the generated C++
  reference, the internals in `rayx::detail` included
- [Glossary](glossary.md): the terms of these docs
- [Literature](literature.md): papers about RAYX and the physics in it
