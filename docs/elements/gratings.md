# Gratings

`GratingBehavior` diffracts every ray into one order, without loss. Its lines run along the element's local x, their
density can vary along z.

![a grating in its local frame: the lines run along x, their density varies along z](../res/elements/gratings-geometry-light.svg#only-light)
![a grating in its local frame: the lines run along x, their density varies along z](../res/elements/gratings-geometry-dark.svg#only-dark)

## Fields

| Field | Unit | Meaning |
|---|---|---|
| `orderOfDiffraction` | | the order $m$ of every ray, any integer |
| `lineDensity` | lines/mm | $N_0$, the line density at the local origin |
| `vls` | mm⁻¹ to mm⁻⁶ | variable line spacing, all 0 for a constant density |

`vls` holds six coefficients $v_0 \dots v_5$. The density at $z$ is

$$
\begin{aligned}
N(z) = N_0 \,(1 & + 2 v_0 z + 3 v_1 z^2 + 4 v_2 z^3 \\
& + 5 v_3 z^4 + 6 v_4 z^5 + 7 v_5 z^6)
\end{aligned}
$$

On a [curved](curvatures.md) grating, $N$ counts the lines along the local z axis, not along the surface.

## Grating equation

With α and β the grazing angles of the incoming and the diffracted ray:

$$
\begin{aligned}
\cos\beta &= \cos\alpha - m \lambda N \\
\lambda\,[\text{mm}] &= \frac{1.23984 \cdot 10^{-3}}{E\,[\text{eV}]}
\end{aligned}
$$

A positive order leaves more steeply than the mirror reflection, a negative one closer to the surface:

![a beam at 0.1 rad and its orders -1, 0, 1 and 2](../res/elements/gratings-orders-light.svg#only-light)
![a beam at 0.1 rad and its orders -1, 0, 1 and 2](../res/elements/gratings-orders-dark.svg#only-dark)
/// caption
Traced at 500 eV with 1500 lines/mm
///

An order with $\cos\beta \geq 1$ does not exist, here −2. Such a ray ends at the grating with the
[event type](../guide/results.md#event-types) `BeyondHorizon`.

## Angles for an energy

A monochromator with a fixed deflection angle $D = \alpha + \beta$ needs

$$
\beta - \alpha = 2 \arcsin \frac{m \lambda N}{2 \sin(D/2)}
$$

For 400 eV, 600 lines/mm, order 1 and $D$ = 6°, this is α = 1.982°, β = 4.018°, as the trace confirms:

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    energy, line_density, order = 400.0, 600.0, 1
    deflection = np.radians(6.0)

    wavelength = 1.23984e-3 / energy  # mm
    sine = order * wavelength * line_density / (2 * np.sin(deflection / 2))
    alpha = deflection / 2 - np.arcsin(sine)

    behavior = rayx.GratingBehavior(
        orderOfDiffraction=order,
        lineDensity=line_density,
        vls=[0.0, 0.0, 0.0, 0.0, 0.0, 0.0],
    )
    ```

=== "C++"

    ```cpp
    const double energy = 400.0, lineDensity = 600.0;
    const int order         = 1;
    const double deflection = 6.0 * std::numbers::pi / 180;

    const double wavelength = 1.23984e-3 / energy;  // mm
    const double sine =
        order * wavelength * lineDensity / (2 * std::sin(deflection / 2));
    const double alpha = deflection / 2 - std::asin(sine);

    const auto behavior = rayx::GratingBehavior{
        .orderOfDiffraction = order,
        .lineDensity        = lineDensity,
        .vls                = {},
    };
    ```

??? example "The whole program"

    Continues the code above. `place` is the function from [Placing objects](../guide/placement.md#along-the-beam).

    === "Python"

        ```python
        # preview, not released yet
        source = rayx.PointSource(
            globalTransform=np.eye(4),
            numRays=1,
            originShiftAlongDirection=0.0,
            rayOrigin=(0.0, 0.0, 0.0),
            rayAngle=(0.0, 0.0),
            rayEnergy=energy,
            polarization=(1.0, 0.0),
        )
        grating = rayx.SurfaceElement(
            globalTransform=place((0, 0, 1000), (0, 0, 1), (0, 1, 0), alpha),
            area=rayx.RectArea(width=20.0, height=100.0),
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
            behavior=behavior,
        )

        rays = rayx.Tracer().trace(
            rayx.Beamline(objects=[source, grating]),
            rayx.TraceParams(
                seed=1,
                traceMode=rayx.TraceModeSequential(),
                objectRecordMask=[],
                attrRecordMask=rayx.RayAttrMask.All,
                maxBatchSize=None,
            ),
        )

        at_grating = rays.object_id == 1
        beta = np.arctan2(rays.direction_y[at_grating], rays.direction_z[at_grating])
        print(np.degrees(alpha), np.degrees(beta))  # 1.982 [4.018]
        ```

    === "C++"

        ```cpp
        const auto source = rayx::PointSource{
            .globalTransform           = glm::dmat4(1.0),
            .numRays                   = 1,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {0.0, 0.0},
            .rayEnergy                 = energy,
            .polarization              = {1.0, 0.0},
        };
        const auto grating = rayx::SurfaceElement{
            .globalTransform = place({0, 0, 1000}, {0, 0, 1}, {0, 1, 0}, alpha),
            .area            = rayx::RectArea{.width = 20.0, .height = 100.0},
            .curvature       = rayx::FlatCurvature{},
            .slopeError      = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior        = behavior,
        };

        const auto params = rayx::TraceParams{
            .seed             = 1,
            .traceMode        = rayx::TraceModeSequential{},
            .objectRecordMask = {},
            .attrRecordMask   = rayx::RayAttrMask::All,
            .maxBatchSize     = std::nullopt,
        };
        const auto rays =
            rayx::Tracer().trace(rayx::Beamline{{source, grating}}, params);

        for (int i = 0; i < rays.size(); ++i) {
            if (rays.objectId[i] != 1) continue;
            const double beta = std::atan2(rays.directionY[i], rays.directionZ[i]);
            // 1.982 4.018
            std::cout << alpha * 180 / std::numbers::pi << " "
                      << beta * 180 / std::numbers::pi << "\n";
        }
        ```

A scan over the energy with an exit slit is in the recipe [Scan a monochromator](../guide/recipes.md#scan-a-monochromator).

## A plane grating moves the focus

A beam that would meet at the distance $r$ behind the grating is focused there along x only. Along z, it is focused at

$$
r' = c_\text{ff}^2 \; r \qquad c_\text{ff} = \frac{\sin\beta}{\sin\alpha}
$$

![behind the grating the focus along x stays at 2 m, along z it moves to 8.2 m](../res/elements/gratings-focus-light.svg#only-light)
![behind the grating the focus along x stays at 2 m, along z it moves to 8.2 m](../res/elements/gratings-focus-dark.svg#only-dark)
/// caption
Traced for the example above, $c_\text{ff}$ = 2.03, with a beam that converges to $r$ = 2 m
///

The same holds for a diverging beam: its source seems to be at $c_\text{ff}^2$ times the distance. With a fixed deflection
angle, the focus moves with the energy. With a fixed $c_\text{ff}$ it stays, and α follows from

$$
\begin{aligned}
\cos\alpha &= \frac{\sqrt{g^2 + k\,(k + g^2)} - g}{k} \\
g &= m \lambda N, \quad k = c_\text{ff}^2 - 1
\end{aligned}
$$

for $c_\text{ff}$ > 1, with a positive order. Below 1, with a negative one, the root is subtracted.

## Limitations

- **No efficiency.** A grating has no material and no groove profile. The [intensity](../guide/results.md#intensity) stays as it was, and
  the field only turns with the ray.
- **One order per trace.** To see several orders, trace once for each.
- **No phase.** The lines do not add their phase of one wavelength per line and order. Behind a grating, rays of a coherent
  wave no longer have the right phase to each other, so do not sum their fields. Order 0 is not affected.
- **Front side only.** See [Front and back](index.md#front-and-back).

Reference: [`GratingBehavior`](../rayxLib/structrayx_1_1model__api_1_1GratingBehavior.md)
