# Placing objects

Every source and element has a `globalTransform`: a 4×4 matrix that maps its local frame to the global frame of the
beamline. There are no distances to the previous element and no groups: each object is placed on its own.

![the columns of globalTransform are the local axes and the position of the element in the global frame](../res/guide/placement-columns-light.svg#only-light)
![the columns of globalTransform are the local axes and the position of the element in the global frame](../res/guide/placement-columns-dark.svg#only-dark)

| Column | Holds, in global coordinates | Source | Element |
|---|---|---|---|
| 0 | local x | perpendicular to the beam | across the surface |
| 1 | local y | perpendicular to the beam | surface normal |
| 2 | local z | the beam's direction | along the surface |
| 3 | position, mm | where it emits | centre of the surface |

- The axes are unit vectors, perpendicular to each other and right-handed, $x = y \times z$. The last row is (0, 0, 0, 1).
  A scale or a mirror image gives wrong results, and RAYX does not check it.
- The identity matrix is a source at the origin, emitting along global +z.
- **numpy** indexes `m[row, column]`, so local y is `m[:3, 1]`. **glm** indexes `m[column][row]`, so local y is `m[1]`, and
  the constructor takes columns.

## Axes

With y up and the beam along +z, **+x is to the left** when you look downstream. Figures in these docs show x to the right,
because you look against the beam. Other programs use other axes:

| | RAYX | [SHADOW](https://goldberg.lbl.gov/papers/SanchezdelRio_srXiv2406.04079v1.pdf) | [xrt](https://xrt.readthedocs.io/raycing-intro.html) |
|---|---|---|---|
| along the beam | z | y | y |
| up, surface normal | y | z | z |

xrt's x is to the right, so its $(x, y, z)$ is $(-x, z, y)$ in RAYX.

## Along the beam

RAYX has no function to place objects yet, one is planned. Copy this one. A beam that arrives at `position` along `direction`
meets a surface at the [grazing angle](../reference/glossary.md#grazing-angle) θ, `toward` is the side the mirror deflects
it to:

![the mirror is tilted by theta and turns the beam by two theta towards toward](../res/guide/placement-toward-light.svg#only-light)
![the mirror is tilted by theta and turns the beam by two theta towards toward](../res/guide/placement-toward-dark.svg#only-dark)

=== "Python"

    ```python
    # preview, not released yet
    import numpy as np

    def place(position, direction, toward, grazing):
        """the transform of a surface that the beam meets at a grazing angle"""
        d = np.asarray(direction) / np.linalg.norm(direction)
        # the part of `toward` perpendicular to the beam
        u = np.asarray(toward) - np.dot(toward, d) * d
        u /= np.linalg.norm(u)
        y = np.cos(grazing) * u - np.sin(grazing) * d
        z = np.cos(grazing) * d + np.sin(grazing) * u
        m = np.eye(4)
        m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = np.cross(y, z), y, z, position
        return m

    def outgoing(transform, exit_angle):
        """the direction of the beam that leaves the surface at `exit_angle`"""
        y, z = transform[:3, 1], transform[:3, 2]
        return np.cos(exit_angle) * z + np.sin(exit_angle) * y
    ```

=== "C++"

    <!-- no-check -->

    ```cpp
    // the transform of a surface that the beam meets at a grazing angle
    glm::dmat4 place(glm::dvec3 position, glm::dvec3 direction, glm::dvec3 toward,
                     double grazing) {
        const auto d = glm::normalize(direction);
        // the part of `toward` perpendicular to the beam
        const auto u = glm::normalize(toward - glm::dot(toward, d) * d);
        const auto y = std::cos(grazing) * u - std::sin(grazing) * d;
        const auto z = std::cos(grazing) * d + std::sin(grazing) * u;
        return glm::dmat4(glm::dvec4(glm::cross(y, z), 0), glm::dvec4(y, 0),
                          glm::dvec4(z, 0), glm::dvec4(position, 1));
    }

    // the direction of the beam that leaves the surface at `exitAngle`
    glm::dvec3 outgoing(const glm::dmat4& transform, double exitAngle) {
        const auto y = glm::dvec3(transform[1]), z = glm::dvec3(transform[2]);
        return std::cos(exitAngle) * z + std::sin(exitAngle) * y;
    }
    ```

| To | Call |
|---|---|
| deflect up, down | `toward` = (0, 1, 0), (0, −1, 0) |
| deflect sideways | `toward` = (1, 0, 0), (−1, 0, 0) |
| place a detector, slit or foil perpendicular to the beam | `grazing` = π/2; local z then points to `toward` |
| place a source | `grazing` = 0; local y then points to `toward` |
| continue after a mirror | `outgoing(transform, grazing)` |
| continue after a [grating](../elements/gratings.md) | `outgoing(transform, beta)`, $\cos\beta = \cos\theta - m N \lambda$ |

$m$ is `orderOfDiffraction`, $N$ `lineDensity` in 1/mm, λ the wavelength in mm. `toward` must not be parallel to the
beam.

!!! note "Sideways, local x is vertical"
    A mirror that deflects towards ±x has its local x along ∓y. Light that is polarized horizontally is s-polarized on a mirror
    that deflects up or down, but p-polarized on this one.

## Example

One mirror deflects upwards, the next one towards +x, then a detector
perpendicular to the beam:

=== "Python"

    ```python
    # preview, not released yet
    position = np.array([0.0, 0.0, 0.0])
    direction = np.array([0.0, 0.0, 1.0])

    position = position + 10000.0 * direction
    mirror1 = place(position, direction, toward=(0, 1, 0), grazing=0.02)
    direction = outgoing(mirror1, 0.02)

    position = position + 3000.0 * direction
    mirror2 = place(position, direction, toward=(1, 0, 0), grazing=0.03)
    direction = outgoing(mirror2, 0.03)

    position = position + 5000.0 * direction
    detector = place(position, direction, toward=(0, 1, 0), grazing=np.pi / 2)
    ```

=== "C++"

    ```cpp
    auto position  = glm::dvec3(0, 0, 0);
    auto direction = glm::dvec3(0, 0, 1);

    position += 10000.0 * direction;
    const auto mirror1 = place(position, direction, {0, 1, 0}, 0.02);
    direction          = outgoing(mirror1, 0.02);

    position += 3000.0 * direction;
    const auto mirror2 = place(position, direction, {1, 0, 0}, 0.03);
    direction          = outgoing(mirror2, 0.03);

    position += 5000.0 * direction;
    const auto detector =
        place(position, direction, {0, 1, 0}, std::numbers::pi / 2);
    ```

Check a beamline by tracing a single ray along the axis: it must hit every element at the local position (0, 0, 0).

## Moving and misaligning

Multiply with another transform $T$. The side decides the frame it acts in:

| | $T$ acts in |
|---|---|
| `globalTransform` · $T$ | the object's own frame: misalign one element |
| $T$ · `globalTransform` | the global frame: move or turn a whole beamline, object by object |

=== "Python"

    ```python
    # preview, not released yet
    offset = np.eye(4)
    # 0.1 mm along the mirror's normal
    offset[:3, 3] = (0.0, 0.1, 0.0)
    misaligned = mirror1 @ offset
    ```

=== "C++"

    ```cpp
    auto offset = glm::dmat4(1.0);
    // 0.1 mm along the mirror's normal
    offset[3] = glm::dvec4(0.0, 0.1, 0.0, 1.0);
    const auto misaligned = mirror1 * offset;
    ```

## From local to global

[Recorded events](results.md) are in the frame of the object they happened at. `globalTransform` brings them to the
global frame: multiply it with $(x, y, z, 1)$ for a position, with $(x, y, z, 0)$ for a direction.

## Coming from RAY-UI

[`import_rml`](ray-ui.md) computes the transforms for you. By hand, for a beam along +z, RAY-UI's azimuthal angle χ is
`toward` = (−sin χ, cos χ, 0).
