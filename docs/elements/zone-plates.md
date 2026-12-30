# Reflection zone plates

`RzpBehavior` is a grating that focuses: its curved lines image a source point onto an image point. As the angle depends on the
wavelength, it also separates energies.

![a reflection zone plate images a source point onto an image point](../res/elements/zone-plates-geometry-light.svg#only-light)
![a reflection zone plate images a source point onto an image point](../res/elements/zone-plates-geometry-dark.svg#only-dark)
/// caption
Drawn with steep angles. At grazing angles a plate usually covers only the arcs on one side of the rings
///

You do not give the line density. RAYX computes it at every hit from the design: energy, angles and distances. The ray then
follows the [grating equation](gratings.md#grating-equation), in x and z.

## Fields

| Field | Meaning |
|---|---|
| **Design** | |
| `designWavelength` | in **nm**: 1239.842 / energy in eV |
| `designAlphaAngle`<br>`designBetaAngle` | grazing angles of the incoming and the diffracted beam at the local origin, rad |
| `designSagittalEntranceArmLength`<br>`designSagittalExitArmLength` | distances from the origin to the source and to the image, mm |
| `designMeridionalEntranceArmLength`<br>`designMeridionalExitArmLength` | the same along the beam, mm, only for `imageType` 12 |
| **Pattern** | |
| `designDiffractionOrder` | the order $m_d$ that goes to the design's image, not 0 |
| `imageType` | what is imaged onto what, see below |
| `rzpType` | 0: curved lines. 1: straight lines along x, focuses in z only |
| **Use** | |
| `diffractionOrder` | the order $m$ of every ray, any integer, 0 reflects |
| `additionalOrder` | 1: a random half of the rays is reflected in order 0 instead. 0: none |
| **Not used** | |
| `derivationMethod` | set to 0 |
| `fresnelZOffset` | no effect |

The lines are fixed by the design. Another order $m$ changes a ray's direction along the surface by $m / m_d$ times as much as the
design order, so it misses the design's image: at the origin it leaves at

$$
\cos\beta_m = \cos\alpha + \frac{m}{m_d} (\cos\beta - \cos\alpha)
$$

## Image types

| `imageType` | Images a point onto | In x | In z |
|---|---|---|---|
| 0 | a point | focused | focused |
| 4 | a horizontal line | parallel | focused |
| 5 | a horizontal, divergent line | diverges as after a flat mirror | focused |
| 12 | two line foci | focused at the sagittal distance | focused at the meridional distance |

The local x is horizontal here. Types 0, 4 and 5 use the sagittal distances for both directions.

## Example

A plate for 640 eV, 90 mm behind the source and 400 mm before the image:

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    alpha, beta = np.radians(2.2), np.radians(1.0)
    entrance_arm, exit_arm = 90.0, 400.0  # mm

    behavior = rayx.RzpBehavior(
        imageType=0,
        rzpType=0,
        derivationMethod=0,
        designDiffractionOrder=-1,
        diffractionOrder=-1,
        additionalOrder=0,
        designWavelength=1239.842 / 640.0,
        fresnelZOffset=0.0,
        designSagittalEntranceArmLength=entrance_arm,
        designSagittalExitArmLength=exit_arm,
        designMeridionalEntranceArmLength=entrance_arm,
        designMeridionalExitArmLength=exit_arm,
        designAlphaAngle=alpha,
        designBetaAngle=beta,
    )
    ```

=== "C++"

    ```cpp
    const double alpha = 2.2 * std::numbers::pi / 180;
    const double beta  = 1.0 * std::numbers::pi / 180;
    const double entranceArm = 90.0, exitArm = 400.0;  // mm

    const auto behavior = rayx::RzpBehavior{
        .imageType                         = 0,
        .rzpType                           = 0,
        .derivationMethod                  = 0,
        .designDiffractionOrder            = -1,
        .diffractionOrder                  = -1,
        .additionalOrder                   = 0,
        .designWavelength                  = 1239.842 / 640.0,
        .fresnelZOffset                    = 0.0,
        .designSagittalEntranceArmLength   = entranceArm,
        .designSagittalExitArmLength       = exitArm,
        .designMeridionalEntranceArmLength = entranceArm,
        .designMeridionalExitArmLength     = exitArm,
        .designAlphaAngle                  = alpha,
        .designBetaAngle                   = beta,
    };
    ```

??? example "The whole program"

    Images a source of 5 µm (standard deviation) onto a detector and prints the size of the image. Continues the code above.
    `place` and `outgoing` are the functions from [Placing objects](../guide/placement.md#along-the-beam).

    === "Python"

        ```python
        # preview, not released yet
        source = rayx.PointSource(
            globalTransform=np.eye(4),
            numRays=20000,
            originShiftAlongDirection=0.0,
            rayOrigin=(
                rayx.GaussianDistribution(mean=0.0, standardDeviation=0.005),
                rayx.GaussianDistribution(mean=0.0, standardDeviation=0.005),
                0.0,
            ),
            rayAngle=(
                rayx.UniformDistribution(center=0.0, width=2e-3),
                rayx.UniformDistribution(center=0.0, width=2e-3),
            ),
            rayEnergy=640.0,
            polarization=(1.0, 0.0),
        )

        position, up = np.array([0.0, 0.0, entrance_arm]), (0, 1, 0)
        zone_plate = rayx.SurfaceElement(
            globalTransform=place(position, (0, 0, 1), up, alpha),
            area=rayx.RectArea(width=4.0, height=80.0),
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
            behavior=behavior,
        )

        # in the image, perpendicular to the diffracted beam
        beam = outgoing(zone_plate.globalTransform, beta)
        detector = rayx.SurfaceElement(
            globalTransform=place(position + exit_arm * beam, beam, up, np.pi / 2),
            area=rayx.UnlimitedArea(),
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
            behavior=rayx.DetectorBehavior(),
        )

        rays = rayx.Tracer().trace(
            rayx.Beamline(objects=[source, zone_plate, detector]),
            rayx.TraceParams(
                seed=1,
                traceMode=rayx.TraceModeSequential(),
                objectRecordMask=[],
                attrRecordMask=rayx.RayAttrMask.All,
                maxBatchSize=None,
            ),
        )
        arrived = rays.object_id == 2
        print(rays.position_x[arrived].std(), rays.position_z[arrived].std())
        ```

    === "C++"

        ```cpp
        const auto spread =
            rayx::GaussianDistribution{.mean = 0.0, .standardDeviation = 0.005};
        const auto fan    = rayx::UniformDistribution{.center = 0.0, .width = 2e-3};
        const auto source = rayx::PointSource{
            .globalTransform           = glm::dmat4(1.0),
            .numRays                   = 20000,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {spread, spread, 0.0},
            .rayAngle                  = {fan, fan},
            .rayEnergy                 = 640.0,
            .polarization              = {1.0, 0.0},
        };

        const auto position = glm::dvec3(0, 0, entranceArm), up = glm::dvec3(0, 1, 0);
        const auto zonePlate = rayx::SurfaceElement{
            .globalTransform = place(position, {0, 0, 1}, up, alpha),
            .area            = rayx::RectArea{.width = 4.0, .height = 80.0},
            .curvature       = rayx::FlatCurvature{},
            .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior        = behavior,
        };

        // in the image, perpendicular to the diffracted beam
        const auto beam     = outgoing(zonePlate.globalTransform, beta);
        const auto detector = rayx::SurfaceElement{
            .globalTransform =
                place(position + exitArm * beam, beam, up, std::numbers::pi / 2),
            .area       = rayx::UnlimitedArea{},
            .curvature  = rayx::FlatCurvature{},
            .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior   = rayx::DetectorBehavior{},
        };

        const auto beamline = rayx::Beamline{{source, zonePlate, detector}};
        const auto params   = rayx::TraceParams{
              .seed             = 1,
              .traceMode        = rayx::TraceModeSequential{},
              .objectRecordMask = {},
              .attrRecordMask   = rayx::RayAttrMask::All,
              .maxBatchSize     = std::nullopt,
        };
        const auto rays = rayx::Tracer().trace(beamline, params);

        double n = 0, xx = 0, zz = 0;
        for (int i = 0; i < rays.size(); ++i) {
            if (rays.objectId[i] != 2) continue;
            n += 1;
            xx += rays.positionX[i] * rays.positionX[i];
            zz += rays.positionZ[i] * rays.positionZ[i];
        }
        std::cout << std::sqrt(xx / n) << " " << std::sqrt(zz / n) << "\n";
        ```

Traced with a source of 5 µm, standard deviation:

| Image | x | z |
|---|---|---|
| Magnification | $r' / r$ = 4.4 | $r' \sin\alpha \,/\, (r \sin\beta)$ = 9.8 |
| Expected | 22.2 µm | 48.9 µm |
| Traced | 22.2 µm | 48.9 µm |

$r$ and $r'$ are the entrance and exit distances. A single source point is imaged onto a single point, to less than a
nanometre. Other energies are focused elsewhere:

![640 eV hits one point, 630 and 650 eV are shifted along z and blurred](../res/elements/zone-plates-spots-light.svg#only-light)
![640 eV hits one point, 630 and 650 eV are shifted along z and blurred](../res/elements/zone-plates-spots-dark.svg#only-dark)
/// caption
The detector of the example, traced from a source point that lights 2.4 mm × 50 mm of the plate
///

## Curved plates

The surface may be [curved](curvatures.md). The lines are then computed for the curved surface, and the plate still images point onto
point: on a sphere of 5 m radius, a point source lighting 2.4 mm × 48 mm of the plate gives a
spot of less than 0.5 µm. Tested with spheres and toroids.

## Limitations

- **No efficiency, no material, no phase**, as for [gratings](gratings.md#limitations). In particular, the fields of the rays that meet in the
  focus are not in phase, so do not sum them.
- The beam must arrive as designed: [place](../guide/placement.md) the plate at `designAlphaAngle` and at the entrance distance.
  RAYX does not check it.

Reference: [`RzpBehavior`](../rayxLib/structrayx_1_1model__api_1_1RzpBehavior.md)
