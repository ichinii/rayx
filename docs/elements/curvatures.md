# Curvatures

The curvature is the shape of an element's surface. Every shape touches the local xz plane at the origin, with its normal
along +y. **Concave** means bent towards +y, the side the beam arrives from: it focuses. **Convex** is the other way.

![patches of a cylinder bent along z, one bent along x, a cone, a sphere, a concave and a convex toroid](../res/elements/curvatures-shapes-light.svg#only-light)
![patches of a cylinder bent along z, one bent along x, a cone, a sphere, a concave and a convex toroid](../res/elements/curvatures-shapes-dark.svg#only-dark)
/// caption
Curvature exaggerated
///

## Which one?

| The mirror should | Take |
|---|---|
| image a point onto a point | [`EllipsoidArms`](#ellipsoid), sharp; or [`ToroidArms`](#toroid), easier to make, with aberrations |
| make the beam parallel, or focus a parallel one | [`ParaboloidArm`](#paraboloid), or a toroid with a `Parallel` arm |
| focus along the beam only, as in a [KB pair](../guide/recipes.md#focus-with-a-kb-pair) | [`EllipticCylinderArms`](#ellipsoid), or [`CylinderArms`](#sphere-and-cylinder), `Meridional` |
| focus across the beam only | [`CylinderArms`](#sphere-and-cylinder), `Sagittal`; or [`ConeArms`](#cone) for a long mirror |
| focus differently along and across | [`ToroidSeparateArms`](#toroid) |
| move the focus of a beam that already converges | [`HyperboloidArms`](#hyperboloid) |

## One shape, several structs

A shape can be given by what it images, by its radii or by its half axes. Take the one you have the numbers for:

| Shape | by its arms | by its radii or half axes |
|---|---|---|
| flat | | `FlatCurvature` |
| [sphere](#sphere-and-cylinder) | `SphereArms` | `SphereRadius` |
| [cylinder](#sphere-and-cylinder) | `CylinderArms` | `CylinderRadius` |
| [toroid](#toroid) | `ToroidArms`, `ToroidSeparateArms` | `ToroidRadii` |
| [ellipsoid](#ellipsoid) | `EllipsoidArms` | `EllipsoidAxes` |
| [elliptic cylinder](#ellipsoid) | `EllipticCylinderArms` | `EllipticCylinderAxes` |
| [ellipsoid of three half axes](#ellipsoid) | `TriaxialEllipsoidArms` | `TriaxialEllipsoidAxes` |
| [paraboloid](#paraboloid) | `ParaboloidArm` | `ParaboloidVertex` |
| [parabolic cylinder](#paraboloid) | `ParabolicCylinderArm` | `ParabolicCylinderVertex` |
| [hyperboloid](#hyperboloid) | `HyperboloidArms` | `HyperboloidAxes` |
| [hyperbolic cylinder](#hyperboloid) | `HyperbolicCylinderArms` | `HyperbolicCylinderAxes` |
| [cone](#cone) | `ConeArms` | `ConeAngle`, `ConeRadii` |
| [quadric](#quadric), [cubic](#cubic) | | `QuadricCurvature`, `CubicCurvature`: coefficients |

The beamline keeps the struct you give it. [`convert`](#converting) turns it into another one of the same shape.

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    # a KB mirror: from 20 m upstream to 0.8 m downstream, at 20 mrad
    curvature = rayx.EllipticCylinderArms(entranceArmLength=20000.0, exitArmLength=800.0, grazingAngle=0.02)
    ```

=== "C++"

    ```cpp
    // a KB mirror: from 20 m upstream to 0.8 m downstream, at 20 mrad
    const auto curvature = rayx::EllipticCylinderArms{.entranceArmLength = 20000.0, .exitArmLength = 800.0, .grazingAngle = 0.02};
    ```

## Arms

| | |
|---|---|
| entrance arm $p$ | from the source to the origin |
| exit arm $q$ | from the origin to the image |
| `grazingAngle` θ | between the beam and the surface at the origin |

- All lengths are in mm, all angles in rad.
- θ belongs to the shape. It does not [place](../guide/placement.md#mirrors) the element: give its `grazing` there again.
- An arm below 0 is **virtual**: the beam arrives converging towards a source beyond the mirror, or leaves as if it came from an image
  there. Arms are never 0.
- For a parallel beam, give a sphere, cylinder, toroid or cone `Parallel` instead of a length. The ellipsoid becomes a
  [paraboloid](#paraboloid).

The signs of the arms also tell the bend:

| Shape | Concave | Convex |
|---|---|---|
| sphere, cylinder, toroid, cone | $1/p + 1/q > 0$ | $1/p + 1/q < 0$ |
| [ellipsoid](#ellipsoid) and its cylinders | both arms > 0 | both arms < 0 |
| [paraboloid](#paraboloid) | arm > 0 | arm < 0 |
| [hyperboloid](#hyperboloid) | the virtual arm is the longer one | the real arm is the longer one |

If $1/p + 1/q = 0$, two `Parallel` arms included, the surface would be flat: the trace throws `InvalidInputError`.

At the origin, the radii along z ([meridional](../reference/glossary.md#meridional), $R$) and along x
([sagittal](../reference/glossary.md#sagittal), $\rho$) that focus from $p$ to $q$ are

$$
R = \frac{2}{\sin\theta \, (1/p + 1/q)} \qquad \rho = \frac{2 \sin\theta}{1/p + 1/q}
$$

## Sphere and cylinder

| Struct | Bent | Focuses |
|---|---|---|
| `SphereArms` | by $R$ | meridionally from $p$ to $q$, sagittally elsewhere |
| `CylinderArms`, `Meridional` | by $R$ along z | meridionally only |
| `CylinderArms`, `Sagittal` | by $\rho$ along x | sagittally only |

`SphereRadius` and `CylinderRadius` take a `radius` above 0 and a `bend`, `Concave` or `Convex`.

## Toroid

A radius for each direction, so one mirror focuses both.

| Struct | |
|---|---|
| `ToroidArms` | both ways from the same source onto the same image |
| `ToroidSeparateArms` | each way from its own source onto its own image, for example collimating along z and focusing along x |
| `ToroidRadii` | $R$, $\rho$ and a bend for each. Opposite bends make a saddle |

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    # both ways from 2 m upstream to 1 m downstream, at 50 mrad
    both = rayx.ToroidArms(entranceArmLength=2000.0, exitArmLength=1000.0, grazingAngle=0.05)

    # parallel along z, focused along x
    separate = rayx.ToroidSeparateArms(
        meridionalEntranceArmLength=2000.0, meridionalExitArmLength=rayx.Parallel(),
        sagittalEntranceArmLength=2000.0, sagittalExitArmLength=1000.0,
        grazingAngle=0.05,
    )
    ```

=== "C++"

    ```cpp
    // both ways from 2 m upstream to 1 m downstream, at 50 mrad
    const auto both = rayx::ToroidArms{.entranceArmLength = 2000.0, .exitArmLength = 1000.0, .grazingAngle = 0.05};

    // parallel along z, focused along x
    const auto separate = rayx::ToroidSeparateArms{
        .meridionalEntranceArmLength = 2000.0, .meridionalExitArmLength = rayx::Parallel{},
        .sagittalEntranceArmLength   = 2000.0, .sagittalExitArmLength   = 1000.0,
        .grazingAngle                = 0.05,
    };
    ```

The hits satisfy

$$
x^2 + \left(\sqrt{(y - R)^2 + z^2} - |R - \rho|\right)^2 = \rho^2
$$

with a convex radius taken negative. A toroid ends at $x = \pm\rho$: a ray further out misses it.

## Ellipsoid, paraboloid, hyperboloid

![an ellipsoid images one focus onto the other, a paraboloid makes rays from its focus parallel, a hyperboloid has one virtual focus](../res/elements/curvatures-conics-light.svg#only-light)
![an ellipsoid images one focus onto the other, a paraboloid makes rays from its focus parallel, a hyperboloid has one virtual focus](../res/elements/curvatures-conics-dark.svg#only-dark)

These image without aberrations: every ray through one focus leaves through the other. Real light
[cannot be focused that sharply](../limitations.md#what-the-model-leaves-out).

Each also comes as a cylinder with the same profile along z, straight along x. It focuses meridionally only: a Kirkpatrick-Baez (KB)
pair is two elliptic cylinders, one deflecting up or down, the other sideways.

### Ellipsoid

Both arms real, or both virtual for its outside. In `EllipsoidAxes`, `entranceArmLength` tells where on the ellipsoid the mirror lies:

$$
a = \frac{|p + q|}{2} \qquad b = \sqrt{p \, q} \, \sin\theta
$$

`TriaxialEllipsoidArms` has the same profile along z, and any `sagittalRadius` along x.

### Paraboloid

One arm, to the focus. `focus` tells what lies there: with `Source` it collimates, with `Image` it focuses parallel light. In
`ParaboloidVertex`, the radius at the tip replaces the angle: $2 \, |r| \sin^2\theta$ for the arm $r$.

### Hyperboloid

One arm real, the other virtual. It moves the focus of a beam.

$$
a = \frac{|p + q|}{2} \qquad b = \sqrt{-p \, q} \, \sin\theta
$$

In `HyperboloidAxes`, $a$ is the `transverseHalfAxis` and $b$ the `conjugateHalfAxis`.

## Cone

Focuses sagittally only, like a sagittal cylinder. Its radius shrinks downstream, so a long mirror keeps its focus: traced
from 2 m to 1 m at 50 mrad, 400 mm long, the line is 0.0006 mm wide (rms) instead of 0.19 mm with a cylinder.

| Struct | |
|---|---|
| `ConeArms` | $\rho$ at the origin, half opening angle $\delta$ with $\tan\delta = \sin 2\theta \, p / (p + q)$ |
| `ConeAngle` | $\rho$ and $\delta$. $\delta > 0$ narrows downstream |
| `ConeRadii` | $\rho$ at both ends of a `length` centred on the origin |

RAY-UI's cone [focuses a little further out](../guide/ray-ui.md#how-exact-it-is).

## Converting

`convert` gives another struct of the same shape. Many arms make the same radius, so on the way back, say what is missing:

=== "Python"

    ```python
    # preview, not released yet
    # whatever struct of an ellipsoid the mirror has
    mirror.curvature = rayx.convert(rayx.EllipsoidAxes, mirror.curvature)

    # which image does this sphere have, for a source at 2 m and 50 mrad?
    sphere = rayx.SphereRadius(radius=26678.0, bend=rayx.Bend.Concave)
    arms = rayx.convert(rayx.SphereArms, sphere, rayx.EntranceArmAndAngle(2000.0, 0.05))
    ```

=== "C++"

    ```cpp
    // whatever struct of an ellipsoid the mirror has
    mirror.curvature = rayx::convert<rayx::EllipsoidAxes>(mirror.curvature);

    // which image does this sphere have, for a source at 2 m and 50 mrad?
    const auto sphere = rayx::SphereRadius{.radius = 26678.0, .bend = rayx::Bend::Concave};
    const auto arms   = rayx::convert<rayx::SphereArms>(sphere, rayx::EntranceArmAndAngle{2000.0, 0.05});
    ```

| To | give one of |
|---|---|
| `SphereArms`, `CylinderArms` | `EntranceArmAndAngle`, `ExitArmAndAngle`, `MagnificationAndAngle`, `BothArms` |
| `ToroidArms` | `EntranceArm`, `ExitArm`, `Magnification` |
| `ToroidSeparateArms` | `SeparateArmsAndAngle`, `BothMeridionalArms`, `BothSagittalArms`; nothing from `ToroidArms` |
| `ConeArms` | `EntranceArm`, `ExitArm`, `Magnification`, `GrazingAngle` |
| `ConeRadii` | `ConeLength`, `ConeUpstreamRadius`, `ConeDownstreamRadius` |
| any other | nothing |

The magnification is $q / p$. `convert` throws `InvalidInputError` if the curvature is another shape, if something is missing, or if no arms and
angle fit. In C++, what can never work does not even compile, such as making an ellipsoid from a `SphereRadius`.

Reference: [`model_api_convert.h`](../rayxLib/model__api__convert_8h.md)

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

`front` tells which side of the surface is its [front](index.md#front-and-back): the one where $F$ is `Negative` or `Positive`. For it to
face +y at the origin, that is `Negative` if $a_{24} < 0$ and `Positive` if $a_{24} > 0$.

| Shape | The element | Of two hits, RAYX takes |
|---|---|---|
| front on the outside of a convex body, `UnlimitedArea` | the whole body | the first |
| any, with another area | the half whose front faces +y | the first within the area |
| any other, `UnlimitedArea` | the half whose front faces +y | the one nearer to the origin |

Cones and hyperboloids are never whole bodies: they have a second half beyond their tip. Two examples, all other coefficients 0:

| Surface | `front` | Coefficients |
|---|---|---|
| concave sphere | `Negative` | $a_{11} = a_{22} = a_{33} = 1$, $a_{24} = -R$ |
| convex sphere | `Positive` | $a_{11} = a_{22} = a_{33} = 1$, $a_{24} = +R$ |

All shapes above but the toroid are traced as quadrics.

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

A ray can meet a cubic up to three times. RAYX takes the hit near the element's origin. Its front is its +y side.

Reference: [all curvatures](../reference/index.md#elements)
