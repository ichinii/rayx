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
| [`SphereCurvature`](#sphere-and-cylinder) | verified, both signs | |
| [`CylinderCurvature`](#sphere-and-cylinder) | verified, both signs | |
| [`ToroidCurvature`](#toroid) | verified, at any angle | |
| [`EllipsoidCurvature`](#ellipsoid) | verified | |
| [`ParaboloidCurvature`](#paraboloid) | verified | |
| [`ConeCurvature`](#cone) | verified, approximate | |
| [`QuadricCurvature`](#quadric) | verified | |
| [`CubicCurvature`](#cubic) | hits and reflection verified | |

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
| `toroidType` | | `Concave` or `Convex`, along both directions |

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

The hits satisfy

$$
x^2 + \left(\sqrt{(y - R)^2 + z^2} - |R - \rho|\right)^2 = \rho^2
$$

with both radii taken negative for `Convex`.

- For a saddle, make one of the radii negative: it then bends the other way than `toroidType` says.
- A toroid ends at $x = \pm\rho$. A ray further out misses it.

## Sphere and cylinder

| Shape | `radius` | Focuses |
|---|---|---|
| `SphereCurvature` | $R$ or $\rho$ | both ways, but at different distances |
| `CylinderCurvature`, `LongRadiusR` | $R$ | meridionally only |
| `CylinderCurvature`, `ShortRadiusRho` | $\rho$ | sagittally only |

The cylinder's field `direction` takes `CylinderDirection.LongRadiusR` or `CylinderDirection.ShortRadiusRho`.

A positive radius is concave, a negative one convex.

For a cylinder with `radius` 0, RAYX [chooses the radius](#choosing-the-radii) that images `entranceArmLength` onto `exitArmLength` at the grazing
angle `incidenceAngle`; none of the three may be 0 then. With any other radius they have no effect, but must be given.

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
| `designGrazingIncidenceAngle` | θ, or 0: RAYX then takes it from the fields above |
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
| `parameterP` | $2 r \sin^2\theta$ | the same; its sign does not matter |
| `parameterPType` | 0 | 1 |
| `grazingIncAngle` | θ | θ |
| `parameterA11` | 1; 0 bends along z only | the same |

## Cone

Focuses sagittally only, like `ShortRadiusRho`. Its radius shrinks downstream, so a long mirror keeps its focus: traced
from 2 m to 1 m at 50 mrad, 400 mm long, the line is 0.0005 mm wide (rms) instead of 0.2 mm with a cylinder.

| Field | Value |
|---|---|
| `incidenceAngle` | θ |
| `entranceArmLength`, `exitArmLength` | $p$, $q$ |
| `totalLength` | the mirror's length along z, as in its area |

RAY-UI's cone [focuses a little further out](../guide/ray-ui.md#how-exact-it-is).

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

`icurv` tells which side of the surface is its [front](index.md#front-and-back): 1 the one where $F$ falls, −1 the one where it rises; no
other value. For the front to face +y at the origin, that is 1 if $a_{24} < 0$ and −1 if $a_{24} > 0$.

| Shape | The element | Of two hits, RAYX takes |
|---|---|---|
| front on the outside of a convex body, `UnlimitedArea` | the whole body | the first |
| any, with another area | the half whose front faces +y | the first within the area |
| any other, `UnlimitedArea` | the half whose front faces +y | the one nearer to the origin |

Cones and hyperboloids are never whole bodies: they have a second half beyond their tip. Two examples, all other coefficients 0:

| Surface | `icurv` | Coefficients |
|---|---|---|
| concave sphere | 1 | $a_{11} = a_{22} = a_{33} = 1$, $a_{24} = -R$ |
| convex sphere | −1 | $a_{11} = a_{22} = a_{33} = 1$, $a_{24} = +R$ |

The sphere, cylinder, ellipsoid, paraboloid and cone are converted to quadrics.

## Cubic

A [quadric](#quadric) with six more terms of third order. The surface is

$$
F + b_{12} x^2 y + b_{13} x^2 z + b_{21} x y^2 + b_{23} y^2 z + b_{31} x z^2 + b_{32} y z^2 = 0
$$

with $F$ and its coefficients $a_{ij}$ as above. `psi` turns the surface about x: the coefficients belong to coordinates that are
rotated against the element's by this angle,

$$
y' = y \cos\psi - z \sin\psi \qquad z' = z \cos\psi + y \sin\psi
$$

A ray can meet a cubic up to three times. RAYX takes the hit near the element's origin, so there is no `icurv`.

Reference: [all curvatures](../reference/index.md#elements)
