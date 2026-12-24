# Curvatures

The curvature is the shape of an element's surface. Every shape touches the local xz plane at the origin, with its normal
along +y. **Concave** means bent towards +y, the side the beam arrives from: it focuses.

!!! warning "This part of the api will change"
    The curvature types will be reworked, and some do not do what their names promise. This page describes how they
    behave today. Check the [status](#status) before you use one.

![patches of a cylinder bent along z, one bent along x, a cone, a sphere, a concave and a convex toroid](../res/elements/curvatures-shapes-light.svg#only-light)
![patches of a cylinder bent along z, one bent along x, a cone, a sphere, a concave and a convex toroid](../res/elements/curvatures-shapes-dark.svg#only-dark)
/// caption
Curvature exaggerated
///

## Status

| Curvature | Works? | Caveat |
|---|---|---|
| `FlatCurvature` | verified | |
| [`SphereCurvature`](#sphere-and-cylinder) | verified, concave | **wrong** for a radius < 0 |
| [`CylinderCurvature`](#sphere-and-cylinder) | verified, both signs | **wrong** for a radius of 0 |
| [`ToroidCurvature`](#toroid) | verified for small radii | **loses rays** if `longRadius` / sin θ is above 10⁷ mm, and near normal incidence; `Convex` turns only the short radius |
| [`EllipsoidCurvature`](#ellipsoid) | verified | **wrong** for a design angle of 0 |
| [`ParaboloidCurvature`](#paraboloid) | verified | type 1 needs a negative `parameterP` |
| [`ConeCurvature`](#cone) | verified, approximate | focus slightly too far |
| [`QuadricCurvature`](#quadric) | verified | hit from one side only |
| [`CubicCurvature`](#cubic) | **wrong**, do not use | |

Verified means: traced, and the rays hit the surface, reflect about its normal and focus where theory says.

## Choosing the radii

To image a point at distance $p$ upstream to a distance $q$ downstream, at the grazing angle θ, the surface needs these
radii along z ([meridional](../reference/glossary.md#meridional), $R$) and along x
([sagittal](../reference/glossary.md#sagittal), $\rho$):

$$
R = \frac{2}{\sin\theta \, (1/p + 1/q)} \qquad \rho = \frac{2 \sin\theta}{1/p + 1/q}
$$

For a parallel beam, set $1/p$ or $1/q$ to 0. All lengths are in mm, all angles in rad.

## Toroid

A radius for each direction, so one mirror focuses both to the same point:

| Field | Unit | Value |
|---|---|---|
| `longRadius` | mm | $R$, along z |
| `shortRadius` | mm | $\rho$, along x |
| `toroidType` | | `Concave` to focus, `Convex` see below |

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    # from 2 m upstream to 1 m downstream, at 50 mrad
    p, q, theta = 2000.0, 1000.0, 0.05
    curvature = rayx.ToroidCurvature(
        longRadius=2 / np.sin(theta) / (1 / p + 1 / q),
        shortRadius=2 * np.sin(theta) / (1 / p + 1 / q),
        toroidType=rayx.ToroidType.Concave,
    )
    ```

=== "C++"

    ```cpp
    // from 2 m upstream to 1 m downstream, at 50 mrad
    const double p = 2000.0, q = 1000.0, theta = 0.05;
    const auto curvature = rayx::ToroidCurvature{
        .longRadius  = 2 / std::sin(theta) / (1 / p + 1 / q),
        .shortRadius = 2 * std::sin(theta) / (1 / p + 1 / q),
        .toroidType  = rayx::ToroidType::Concave,
    };
    ```

!!! warning "Large toroids lose rays"
    If `longRadius` / sin θ, θ the grazing angle, is above about 10⁷ mm, RAYX misses the toroid with a part of the rays, at random
    and without a message. A collimating toroid at 1.5° loses none at 3 m from the source, 21 % at 5 m and 55 % at 10 m. Check
    that every ray that must hit it has an event there. An [ellipsoid](#ellipsoid) or [paraboloid](#paraboloid) of the same size does not
    lose any.

The hits satisfy

$$
x^2 + \left(\sqrt{(y - R)^2 + z^2} - (R \mp \rho)\right)^2 = \rho^2
$$

with − for `Concave` and + for `Convex`.

- `Convex` is a saddle: convex along x, still concave along z. A negative `longRadius` makes it convex along z too.
- Keep the [area](areas.md) narrower than $2\rho$. A ray further out than $\rho$ is recorded on the surface at a wrong
  place instead of missing it.
- Do not use it near normal incidence. From further away than `longRadius`, all rays can miss it; without any z component in the
  direction, the hit position is NaN. Take a [sphere](#sphere-and-cylinder).

## Sphere and cylinder

| Shape | `radius` | Focuses |
|---|---|---|
| `SphereCurvature` | $R$ or $\rho$ | both ways, but at different distances |
| `CylinderCurvature`, `LongRadiusR` | $R$ | meridionally only |
| `CylinderCurvature`, `ShortRadiusRho` | $\rho$ | sagittally only |

The cylinder's field `direction` takes `CylinderDirection.LongRadiusR` or `CylinderDirection.ShortRadiusRho`.

A positive radius is concave. The cylinder is convex for a negative one; for a convex sphere use a
[quadric](#quadric). The other fields, `incidenceAngle`, `entranceArmLength` and `exitArmLength`, have no effect, but must be given: RAYX does not compute the
radius for you.

## Ellipsoid and paraboloid

![an ellipsoid images one focus onto the other, a paraboloid makes rays from its focus parallel](../res/elements/curvatures-conics-light.svg#only-light)
![an ellipsoid images one focus onto the other, a paraboloid makes rays from its focus parallel](../res/elements/curvatures-conics-dark.svg#only-dark)

These image without aberrations: traced with ±1 mrad, the focus is a point. Real light
[cannot be focused that sharply](../limitations.md#what-the-model-leaves-out).

### Ellipsoid

From a source at $p$ to an image at $q$:

| Field | Value |
|---|---|
| `entranceArmLength`, `exitArmLength` | $p$, $q$ |
| `shortHalfAxisB` | $\sqrt{p\,q}\, \sin\theta$ |
| `longHalfAxisA` | $(p + q) / 2$ |
| `designGrazingIncidenceAngle` | θ, never 0 |
| `figureRotation` | `Yes`: ellipsoid; `Plane`: an elliptical cylinder, bent along z only; `A11`: in between, by `parameterA11` |
| `parameterA11` | sagittal curvature, 0 none, 1 full; only used with `A11` |

A Kirkpatrick-Baez (KB) pair is two elliptical cylinders, one deflecting up or down, the other sideways. One of its mirrors:

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np
    import rayx

    p, q, theta = 20000.0, 800.0, 0.02
    curvature = rayx.EllipsoidCurvature(
        entranceArmLength=p,
        exitArmLength=q,
        shortHalfAxisB=np.sqrt(p * q) * np.sin(theta),
        longHalfAxisA=(p + q) / 2,
        designGrazingIncidenceAngle=theta,
        figureRotation=rayx.FigureRotation.Plane,
        parameterA11=0.0,
    )
    ```

=== "C++"

    ```cpp
    const double p = 20000.0, q = 800.0, theta = 0.02;
    const auto curvature = rayx::EllipsoidCurvature{
        .entranceArmLength           = p,
        .exitArmLength               = q,
        .shortHalfAxisB              = std::sqrt(p * q) * std::sin(theta),
        .longHalfAxisA               = (p + q) / 2,
        .designGrazingIncidenceAngle = theta,
        .figureRotation              = rayx::FigureRotation::Plane,
        .parameterA11                = 0.0,
    };
    ```

### Paraboloid

| Field | Point to parallel | Parallel to point |
|---|---|---|
| `armLength` | $r$, from the focus to the mirror | $r$, from the mirror to the focus |
| `parameterP` | $2 r \sin^2\theta$ | $-2 r \sin^2\theta$ |
| `parameterPType` | 0 | 1 |
| `grazingIncAngle` | θ | θ |
| `parameterA11` | 1; 0 bends along z only | the same |

With the wrong sign of `parameterP` the rays miss the mirror.

## Cone

Focuses sagittally only, like `ShortRadiusRho`. Its radius shrinks downstream, so a long mirror keeps its focus: traced
from 2 m to 1 m at 50 mrad, 400 mm long, the line is 0.004 mm wide (rms) instead of 0.2 mm with a cylinder.

| Field | Value |
|---|---|
| `incidenceAngle` | θ |
| `entranceArmLength`, `exitArmLength` | $p$, $q$ |
| `totalLength` | the mirror's length along z, as in its area |

The focus lies a little further out than $q$: by 0.3 % at 50 mrad and 1.3 % at 100 mrad, for the example above.

## Quadric

Any surface of second order:

$$
\begin{aligned}
F = {} & a_{11} x^2 + a_{22} y^2 + a_{33} z^2 \\
& + 2 a_{12} x y + 2 a_{13} x z + 2 a_{23} y z \\
& + 2 a_{14} x + 2 a_{24} y + 2 a_{34} z + a_{44} = 0
\end{aligned}
$$

For the origin on the surface and the normal along y, set $a_{14} = a_{34} = a_{44} = 0$.

A ray can meet such a surface twice. `icurv` picks the hit: 1 where the ray goes from $F < 0$ to $F > 0$, −1 where it
goes from $F > 0$ to $F < 0$; no other value. For a beam from +y, that is
1 if $a_{24} < 0$ and −1 if $a_{24} > 0$. Two examples, all other coefficients 0:

| Surface | `icurv` | Coefficients |
|---|---|---|
| concave sphere | 1 | $a_{11} = a_{22} = a_{33} = 1$, $a_{24} = -R$ |
| convex sphere | −1 | $a_{11} = a_{22} = a_{33} = 1$, $a_{24} = +R$ |

The sphere, cylinder, ellipsoid, paraboloid and cone are converted to quadrics. This is why they
cannot be hit [from behind](index.md#front-and-back).

## Cubic

A quadric with six more terms of third order.

!!! warning "Do not use `CubicCurvature`"
    Every hit is recorded at x = 0, and the normal ignores the terms of third order, so rays are reflected in wrong
    directions.

Reference: [all curvatures](../reference/index.md#elements)
