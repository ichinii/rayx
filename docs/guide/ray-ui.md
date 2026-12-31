# Coming from RAY-UI

`import_rml` reads a beamline saved by RAY-UI (`.rml`) and returns a `Beamline` that you can trace, change and combine with
your own objects.

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    rayx.set_log_verbose_enabled(True)  # lists what is skipped
    beamline = rayx.import_rml("beamline.rml")
    rayx.set_log_verbose_enabled(False)

    # a Point Source, Simple Undulator or Dipole Source
    beamline.objects[0].object.numRays = 100000

    rays = rayx.Tracer().trace(beamline, rayx.TraceParams(
        seed=1,
        traceMode=rayx.TraceModeSequential(),
        recordedObjects=None,
        attrRecordMask=rayx.RayAttrMask.All,
        maxBatchSize=None,
    ))
    ```

=== "C++"

    <!-- no-run -->

    ```cpp
    rayx::setLogVerboseEnabled(true);  // lists what is skipped
    auto beamline = rayx::importRml("beamline.rml");
    rayx::setLogVerboseEnabled(false);

    // the type of the source depends on the file
    if (auto* source = std::get_if<rayx::PointSource>(&beamline.objects[0].object))
        source->numRays = 100000;

    const auto params = rayx::TraceParams{
        .seed            = 1,
        .traceMode       = rayx::TraceModeSequential{},
        .recordedObjects = std::nullopt,
        .attrRecordMask  = rayx::RayAttrMask::All,
        .maxBatchSize    = std::nullopt,
    };
    const auto rays = rayx::Tracer().trace(beamline, params);
    ```

A Matrix Source becomes a [`ProductSource`](../sources/point-and-product-source.md#productsource), a grid of n × n rays. To change
their number, set `numSamples` to n in all four distributions of `rayOrigin` and `rayAngle`.

!!! warning "Read the log on the first import"
    What RAYX does not support is skipped, and only the verbose log says so.

- **Order:** sources first, then the elements in the order of the file. Their names are kept, in small letters: `Plane Mirror`
  becomes `plane_mirror`, a second one `plane_mirror_2`.
- **Several sources:** [sequential tracing](tracing.md#sequential) needs exactly one. Remove the others, or trace
  [non-sequentially](tracing.md#non-sequential).
- **Placement** comes only from `worldPosition` and `worldXdirection`, `Y` and `Z`, which RAY-UI computes when it saves.
  Alignment errors are taken out of it again, and become the [`misalignment`](poses.md#offset-and-misalignment) of the object. Change angles and distances in RAY-UI, not in the file: there, `distancePreceding` moves
  nothing, and `grazingIncAngle` does not turn the element.
- **Curvatures** come from what RAY-UI writes out: the radii, or an ellipsoid's or paraboloid's arms. If an ellipsoid's design angle does
  not belong to its arms, it gets the arms that belong to its half axes.
- **Figure rotation** of an ellipsoid or paraboloid: "Yes" gives the shape itself, "plane" its
  [cylinder](../elements/curvatures.md#ellipsoid-paraboloid-hyperboloid), and "a11" an ellipsoid of three half axes or a quadric.
- **Groups** are resolved: the objects in them stand where they belong, one by one.

## Objects

| RAY-UI | RAYX |
|---|---|
| Point Source | [`PointSource`](../sources/point-and-product-source.md#pointsource); hard edge is `UniformDistribution`, soft edge `GaussianDistribution` |
| Matrix Source | [`ProductSource`](../sources/point-and-product-source.md#productsource), an n × n grid with n = ⌊√(number of rays)⌋ |
| Simple Undulator | [`SimpleUndulatorSource`](../sources/simple-undulator-source.md) |
| Dipole Source | [`DipoleSource`](../sources/dipole-source.md), its critical energy computed from the electron energy and radius |
| Plane Mirror, Sphere, Toroid, Cylinder, Cone, Ellipsoid, Paraboloid | [mirror](../elements/mirrors.md) with the [curvature](../elements/curvatures.md) of that name |
| Experts Optics | mirror with a quadric curvature, or a cubic one if a cubic coefficient is not 0 |
| Plane, Spherical, Toroidal Grating | [grating](../elements/gratings.md), flat, spherical or toroidal |
| Reflection Zoneplate | [reflection zone plate](../elements/zone-plates.md), flat, spherical or toroidal |
| Crystal | [crystal](../elements/crystals.md) |
| Foil | [foil](../elements/foils.md) |
| Slit | [slit](../elements/slits-and-detectors.md#slits) |
| ImagePlane | [detector](../elements/slits-and-detectors.md#detectors), unlimited unless the file gives it a shape |
| Circle Source, Pixel Source, any other type | skipped |

Where a file gives no density for a material, RAYX takes RAY-UI's value, not the one of `rayx.materials`.

## Differences in the results

| | RAY-UI | RAYX |
|---|---|---|
| Position at an image plane, slit or foil | X, Y in the plane, beam along Z | `x`, `z` in the plane, beam along −`y`: X = `x`, Y = `z`, Z = −`y` |
| Position at any other object | | the same axes |
| Grating, zone plate | efficiency, material | no loss, every ray goes into the order |
| Crystal | removes rays at random | keeps every ray and lowers its [intensity](results.md#intensity) |
| Matrix source, number of rays not a square | repeats the first rays | emits the grid only |

A mirror or foil set to "100%" loses nothing in RAYX either. It becomes an [`IdealConductor` or `Vacuum`](materials.md#constant-index)
without a coating.

## What is not imported { #what-is-skipped }

Each of these is a line in the verbose log.

| In the file | RAYX does this instead |
|---|---|
| **Sources** | |
| pulse length | all rays start at once |
| unpolarized light | horizontal polarization |
| partially polarized light | fully polarized light of the same kind, at full intensity |
| energy file (`.DAT`) that cannot be read | the photon energy |
| matrix source: energy spread, weighted energies, depth | the photon energy, depth 0 |
| undulator: energy spread, electron beam from other than manual sizes | the photon energy, the manual sizes |
| dipole: energy file or other spread than white band | its own spectrum within the energy spread |
| dipole: vertical divergence, depth, photon flux | ignored |
| **Mirrors, foils, coatings** | |
| a reflectivity from elsewhere than the material | the reflectivity or transmission of the material |
| roughness, lateral thickness gradient | smooth, even layers |
| coating file | the layers given in the RML file |
| paraboloid: `secondSurface` | ignored, its meaning is not known |
| cubic surface: second tangent angle | the first one only |
| **Surface errors** | |
| profile file, thermal distortion, cylindrical bowing | the rms [slope error](../elements/slope-errors.md) only |
| **Gratings, zone plates** | |
| material, coating, efficiency, groove profile | no loss |
| grating: additional zeroth order | the given order only |
| grating: line spacing not defined as "RAY Standard" | constant line spacing |
| zone plate: design by Fresnel center offset | design by the angle beta |
| zone plate: coefficients file, "two gratings" method | formulas, 2D method |
| zone plate: offset of the pattern | the pattern is centered |
| **Others** | |
| crystal: gradient of the lattice spacing | constant spacing |
| slit: an opening or stop that is neither rectangle nor ellipse | the whole slit is skipped |
| any other enabled parameter | ignored |

## Errors

`import_rml` throws `InvalidInputError` for a file it cannot read, and for parameters that are missing or make no sense. The message
names the object and the parameter.

## How exact it is

The tests import RAY-UI files, trace them, and compare with RAY-UI's own exports ray by ray: 37 comparisons from 35
beamlines, covering matrix sources and every element of the table but the paraboloid, Experts Optics and slits. Positions
agree within about 10⁻⁸ mm and directions within 10⁻¹⁰, with these exceptions:

| Case | Deviation | Reason |
|---|---|---|
| toroids | 10⁻⁶ to 10⁻⁵ mm on the image plane, 4 × 10⁻³ mm behind a toroidal zone plate | deliberate: RAYX finds the hit on the surface to 10⁻⁹ mm, RAY-UI stops earlier |
| cones | 0.3 mm on the image plane, at 10° grazing | deliberate: RAY-UI's cone focuses too far, by 0.3 % at 50 mrad and 6 % at 10° |
| one export at a crystal | 7 × 10⁻⁵ mm in x | RAY-UI's export contradicts its own export at the image plane |

Intensities agree, too. Nearly all of these files are set to "100%", so only two say something about a material:

| Compared | Agree within |
|---|---|
| everything without loss: mirrors, gratings, zone plates | 10⁻⁹ |
| a mirror with two layers of gold | 10⁻³ |
| a crystal, at one angle and energy | 10⁻⁵ |
| a foil | not compared: RAY-UI's export shows no loss, although the file asks for one |

Random sources are not compared with RAY-UI exports.

!!! note "Open: the sign of circular polarization"
    It is not known which handedness RAY-UI's `circularPol` has. An imported beam with circular polarization may have the
    opposite one.

Reference: `importRml` in the [list of functions](../rayxLib/namespacerayx.md)
