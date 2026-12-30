# Mirrors and coatings

`MirrorBehavior` reflects a ray and weakens it as a polished surface does: by the materials of the substrate and its
coating, the ray's energy and its grazing angle θ.

![side view: layer 0 of the coating faces vacuum, the last layer lies on the substrate; the reflections of all interfaces add up](../res/elements/mirrors-stack-light.svg#only-light)
![side view: layer 0 of the coating faces vacuum, the last layer lies on the substrate; the reflections of all interfaces add up](../res/elements/mirrors-stack-dark.svg#only-dark)

| Field | Meaning |
|---|---|
| `substrate` | the [material](../guide/materials.md) under the coating, infinitely thick |
| `coating` | the layers, from the one facing vacuum down to the substrate; empty for a bare mirror |

The mirror's [curvature](curvatures.md), [slope error](slope-errors.md) and [area](areas.md) belong to the
[element](index.md), not to the behavior. From behind, it [absorbs](index.md#front-and-back).

## Coatings

A coating is a list of any length. Each `CoatingLayer` has a `material` and a `thickness` in **nm**, at least 0. A multilayer is
the list written out, layer by layer:

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    # 40 bilayers of silicon on molybdenum, silicon facing vacuum
    coating = []
    for _ in range(40):
        coating += [
            rayx.CoatingLayer(material=rayx.materials.thin.Si, thickness=4.1),
            rayx.CoatingLayer(material=rayx.materials.thin.Mo, thickness=2.8),
        ]

    behavior = rayx.MirrorBehavior(substrate=rayx.materials.bulk.Si, coating=coating)
    ```

=== "C++"

    ```cpp
    // 40 bilayers of silicon on molybdenum, silicon facing vacuum
    auto coating = rayx::Coating();
    for (int i = 0; i < 40; ++i) {
        coating.push_back({.material = rayx::materials::thin::Si, .thickness = 4.1});
        coating.push_back({.material = rayx::materials::thin::Mo, .thickness = 2.8});
    }

    const auto behavior = rayx::MirrorBehavior{
        .substrate = rayx::materials::bulk::Si,
        .coating   = coating,
    };
    ```

## Reflectivity

For each ray, RAYX computes the Fresnel amplitudes of every interface, between a medium 1 above and a medium 2 below:

$$
\begin{aligned}
r_s &= \frac{w_1 - w_2}{w_1 + w_2} \\
r_p &= \frac{n_2^2 w_1 - n_1^2 w_2}{n_2^2 w_1 + n_1^2 w_2} \\
w &= \sqrt{n^2 - \cos^2\theta}
\end{aligned}
$$

$n$ is the medium's [refractive index](../guide/materials.md#refractive-index). From the substrate up, each layer of
thickness $d$ combines the amplitude of its upper interface with that of everything below it ([Parratt's recursion](../reference/literature.md#physics),
for s and p alike):

$$
r = \frac{r_\text{top} + r_\text{below}\, e^{4\pi i w d / \lambda}}{1 + r_\text{top}\, r_\text{below}\, e^{4\pi i w d / \lambda}}
$$

The complex $r_s$ and
$r_p$ then multiply the two components of the ray's [electric field](../guide/polarization.md#at-a-mirror), so the
reflection changes its intensity, its phase and its polarization.

Gold reflects well up to an energy that falls with the grazing angle. The steeper the angle, the less it reflects:

![reflectivity of gold against photon energy at 0.5, 1 and 2 degrees](../res/elements/mirrors-gold-light.svg#only-light)
![reflectivity of gold against photon energy at 0.5, 1 and 2 degrees](../res/elements/mirrors-gold-dark.svg#only-dark)
/// caption
Bare gold, s polarization, traced
///

The multilayer from above reflects at 85° grazing, close to normal incidence, but only in a narrow band. Bare silicon reflects less
than 0.02 % there:

![reflectivity of the multilayer against photon energy, a peak of 73 percent at 92 eV](../res/elements/mirrors-multilayer-light.svg#only-light)
![reflectivity of the multilayer against photon energy, a peak of 73 percent at 92 eV](../res/elements/mirrors-multilayer-dark.svg#only-dark)
/// caption
Mo/Si multilayer at 85°, s polarization, traced
///

## Reading the reflectivity off a trace

A mirror removes no rays, it lowers their [intensity](../guide/results.md#intensity) $|E|^2$. A ray's reflectivity is its
$|E|^2$ at the mirror over that at the event before. The program scans the energy with rays that start with $|E|^2 = 1$, and
records only the mirror, so $|E|^2$ is the reflectivity itself.

??? example "The whole program"

    `place` is the function from [Placing objects](../guide/placement.md#along-the-beam).

    === "Python"

        ```python
        # preview, not released yet
        import numpy as np
        import rayx

        # one ray for each energy, along +z
        source = rayx.ProductSource(
            globalTransform=np.eye(4),
            numRaysPerCombination=1,
            originShiftAlongDirection=0.0,
            rayOrigin=(0.0, 0.0, 0.0),
            rayAngle=(0.0, 0.0),
            rayEnergy=rayx.ValuesDistribution(
                couplingId=None, values=np.linspace(100, 2000, 20)
            ),
            # s, since the mirror deflects upwards; (0, 1) is p
            polarization=(1.0, 0.0),
        )

        # 30 nm of rhodium on silicon, hit at 1 degree
        mirror = rayx.SurfaceElement(
            globalTransform=place(
                position=(0, 0, 1000),
                direction=(0, 0, 1),
                toward=(0, 1, 0),
                grazing=np.radians(1),
            ),
            area=rayx.UnlimitedArea(),
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
            behavior=rayx.MirrorBehavior(
                substrate=rayx.materials.bulk.Si,
                coating=[
                    rayx.CoatingLayer(material=rayx.materials.thin.Rh, thickness=30.0)
                ],
            ),
        )

        rays = rayx.Tracer().trace(
            rayx.Beamline(objects=[source, mirror]),
            rayx.TraceParams(
                seed=1,
                traceMode=rayx.TraceModeSequential(),
                objectRecordMask=[False, True],
                attrRecordMask=rayx.RayAttrMask.All,
                maxBatchSize=None,
            ),
        )

        reflectivity = (
            np.abs(rays.electric_field_x) ** 2
            + np.abs(rays.electric_field_y) ** 2
            + np.abs(rays.electric_field_z) ** 2
        )
        for energy, r in zip(rays.energy, reflectivity):
            print(f"{energy:6.0f} eV  {r:.3f}")
        ```

    === "C++"

        ```cpp
        // one ray for each energy, along +z
        const auto source = rayx::ProductSource{
            .globalTransform           = glm::dmat4(1.0),
            .numRaysPerCombination     = 1,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {0.0, 0.0},
            .rayEnergy                 = rayx::LinSpaceDistribution{
                .couplingId = std::nullopt,
                .from       = 100.0,
                .to         = 2000.0,
                .numSamples = 20,
            },
            // s, since the mirror deflects upwards; {0, 1} is p
            .polarization = {1.0, 0.0},
        };

        // 30 nm of rhodium on silicon, hit at 1 degree
        const double theta = std::numbers::pi / 180.0;
        const auto mirror  = rayx::SurfaceElement{
            .globalTransform = place({0, 0, 1000}, {0, 0, 1}, {0, 1, 0}, theta),
            .area            = rayx::UnlimitedArea{},
            .curvature       = rayx::FlatCurvature{},
            .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior        = rayx::MirrorBehavior{
                .substrate = rayx::materials::bulk::Si,
                .coating   = {{.material = rayx::materials::thin::Rh, .thickness = 30.0}},
            },
        };

        const auto beamline = rayx::Beamline{.objects = {source, mirror}};
        const auto params   = rayx::TraceParams{
            .seed             = 1,
            .traceMode        = rayx::TraceModeSequential{},
            .objectRecordMask = {false, true},
            .attrRecordMask   = rayx::RayAttrMask::All,
            .maxBatchSize     = std::nullopt,
        };
        const auto rays = rayx::Tracer().trace(beamline, params);

        for (int i = 0; i < rays.size(); ++i) {
            const double reflectivity = std::norm(rays.electricFieldX[i])
                                      + std::norm(rays.electricFieldY[i])
                                      + std::norm(rays.electricFieldZ[i]);
            std::printf("%6.0f eV  %.3f\n", rays.energy[i], reflectivity);
        }
        ```

## A mirror without loss { #ideal }

The substrate [`materials.IdealConductor`](../guide/materials.md#constant-index) reflects everything, at any angle and photon energy.
Use it where only the geometry matters, or to [separate the losses](../guide/recipes.md#separate-the-losses) of a beamline.

## Limitations

- Interfaces are perfectly sharp and smooth: no roughness, no interdiffusion, no diffuse scattering. Real mirrors reflect
  less.
- A layer has the same thickness everywhere on the mirror.
- The ray turns at the surface. Its path through the coating shows in the phase of the field, not in its position or
  `optical_path_length`.
- An energy outside the [materials' tables](../guide/materials.md#energy-range) gives a wrong reflectivity without a warning.

Reference: [`MirrorBehavior`](../rayxLib/structrayx_1_1model__api_1_1MirrorBehavior.md),
[`CoatingLayer`](../rayxLib/structrayx_1_1model__api_1_1CoatingLayer.md)
