# Electric field and polarization

Every ray carries a complex electric field. It holds the ray's intensity, its phase and its polarization.

## The field

The field is recorded in `electric_field_x`, `_y` and `_z`: three complex numbers, in the local frame of the object where the
[event](results.md) happened. It is always perpendicular to the ray's direction. A source sets it from two amplitudes,
[horizontal and vertical](../sources/index.md#polarization).

The [intensity](results.md#intensity) of a ray is $|E|^2$. Mirrors, foils and crystals lower it instead of removing rays, so
counting rays misses their losses.

## Phase and optical path

The field is the amplitude of $e^{i(\mathbf{k} \cdot \mathbf{r} - \omega t)}$. A flight of length $L$ through free space
multiplies it by $e^{+2\pi i L / \lambda}$ and adds $L$ to `optical_path_length`.

| | `electric_field_*` | `optical_path_length` |
|---|---|---|
| at the source | the given polarization | 0 |
| free flight | phase grows by $2\pi L / \lambda$ | grows by $L$ |
| reflection, transmission | phase of the material | unchanged |

So the field has the complete phase, up to multiples of 2π. The optical path length is the geometric distance only.

## At a mirror

A surface treats the two directions of the field differently: s, perpendicular to the plane of incidence, and p, within it.

![s points along x for both rays, p lies in the plane of incidence and turns with the ray](../res/guide/polarization-mirror-light.svg#only-light)
![s points along x for both rays, p lies in the plane of incidence and turns with the ray](../res/guide/polarization-mirror-dark.svg#only-dark)

RAYX splits the field into s and p, multiplies each by its complex [reflection amplitude](../elements/mirrors.md#reflectivity),
and puts them together again for the new direction:

$$
E_s' = r_s E_s \qquad E_p' = r_p E_p
$$

If only $|r_s|$ and $|r_p|$ differ, linear light turns, and circular light becomes elliptical. If their phases differ, linear
light becomes elliptical.

| Element | Its effect on the field |
|---|---|
| [mirror](../elements/mirrors.md), [crystal](../elements/crystals.md) | $r_s$ and $r_p$ |
| [foil](../elements/foils.md) | $t_s$ and $t_p$ |
| [grating](../elements/gratings.md), [zone plate](../elements/zone-plates.md), [slit](../elements/slits-and-detectors.md#slits) | turned with the ray, otherwise unchanged |
| [detector](../elements/slits-and-detectors.md#detectors) | none |

## Stokes parameters

Take the components $E_1$ and $E_2$ along two axes $\mathbf{e}_1$ and $\mathbf{e}_2$ that form a right-handed system with the
ray's direction $\mathbf{d}$:

$$
\begin{aligned}
I &= |E_1|^2 + |E_2|^2 & Q &= |E_1|^2 - |E_2|^2 \\
U &= 2\,\text{Re}(E_1^* E_2) & V &= 2\,\text{Im}(E_1^* E_2)
\end{aligned}
$$

With $\mathbf{e}_1$ to the +x side, $\mathbf{e}_2$ up and the light coming towards you, the field turns counterclockwise for
$V > 0$ and clockwise for $V < 0$. The names left and right circular differ between textbooks, the sign of $V$ here does not.

$\mathbf{e}_2 = \mathbf{d} \times \hat{\mathbf{x}}$ (normalized) and $\mathbf{e}_1 = \mathbf{e}_2 \times \mathbf{d}$ work in the
local frame of every source and element, unless a ray travels along x. For rays in the local yz plane they are:

| At | $\mathbf{e}_1$ | $\mathbf{e}_2$ |
|---|---|---|
| a source | horizontal | vertical |
| a mirror, grating, ... | s | p |
| a detector perpendicular to the beam | local x | local z |

A single ray is always fully polarized: $Q^2 + U^2 + V^2 = I^2$. For a beam, add up each parameter over the rays. Its degree
of polarization is

$$
P = \frac{\sqrt{Q^2 + U^2 + V^2}}{I}
$$

Unpolarized light is the sum of two traces, one with polarization $(1, 0)$ and one with $(0, 1)$: add up the Stokes parameters
of both.

## Example: circular light from linear light

Four molybdenum mirrors at 18° shift the phase of p against s by about 90° in total at 60 eV. Linear light leaves them nearly circular,
with 9 % of its intensity:

![the polarization ellipse opens from a line to nearly a circle over four mirrors](../res/guide/polarization-shifter-light.svg#only-light)
![the polarization ellipse opens from a line to nearly a circle over four mirrors](../res/guide/polarization-shifter-dark.svg#only-dark)
/// caption
The field after each mirror, light coming towards you, scaled to the same intensity
///

??? example "The whole program"

    === "Python"

        ```python
        # preview, not released yet
        import numpy as np
        import rayx

        source = rayx.PointSource(
            numRays=1,
            originShiftAlongDirection=0.0,
            rayOrigin=(0.0, 0.0, 0.0),
            rayAngle=(0.0, 0.0),
            rayEnergy=60.0,
            # linear, more p than s, since p is reflected less
            polarization=(0.6, 0.8),
        )

        # four mirrors, 100 mm apart, that deflect up, down, up, down
        mirror = rayx.SurfaceElement(
            area=rayx.RectArea(width=50.0, height=100.0),
            curvature=rayx.FlatCurvature(),
            slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=0.0),
            behavior=rayx.MirrorBehavior(substrate=rayx.materials.bulk.Mo, coating=[]),
        )
        theta = np.radians(18)
        up, down = rayx.BeamDirection.Up, rayx.BeamDirection.Down

        beamline = rayx.Beamline()
        beamline.add("source", source)
        last = "source"
        for name, direction in (("m1", up), ("m2", down), ("m3", up), ("m4", down)):
            beam = rayx.trace_beam(beamline)
            beamline.add(name, mirror, beam[last].after(100, direction, theta))
            last = name

        rays = rayx.Tracer().trace(
            beamline,
            rayx.TraceParams(
                seed=1,
                traceMode=rayx.TraceModeSequential(),
                recordedObjects=None,
                attrRecordMask=rayx.RayAttrMask.All,
                maxBatchSize=None,
            ),
        )

        # one row per event
        d = np.stack([rays.direction_x, rays.direction_y, rays.direction_z], axis=1)
        field = np.stack(
            [rays.electric_field_x, rays.electric_field_y, rays.electric_field_z],
            axis=1,
        )

        e2 = np.cross(d, (1, 0, 0))
        e2 /= np.linalg.norm(e2, axis=1, keepdims=True)
        e1 = np.cross(e2, d)
        E1 = (field * e1).sum(axis=1)
        E2 = (field * e2).sum(axis=1)

        I = np.abs(E1) ** 2 + np.abs(E2) ** 2
        V = 2 * (np.conj(E1) * E2).imag
        for object_id, i, v in zip(rays.object_id, I, V):
            print(f"{beamline.objects[object_id].name}: I = {i:.3f}, V/I = {v / i:.2f}")
        ```

    === "C++"

        ```cpp
        const auto source = rayx::PointSource{
            .numRays                   = 1,
            .originShiftAlongDirection = 0.0,
            .rayOrigin                 = {0.0, 0.0, 0.0},
            .rayAngle                  = {0.0, 0.0},
            .rayEnergy                 = 60.0,
            // linear, more p than s, since p is reflected less
            .polarization = {0.6, 0.8},
        };

        // four mirrors, 100 mm apart, that deflect up, down, up, down
        const auto mirror = rayx::SurfaceElement{
            .area       = rayx::RectArea{.width = 50.0, .height = 100.0},
            .curvature  = rayx::FlatCurvature{},
            .slopeError = {.saggitalRms = 0.0, .meridionalRms = 0.0},
            .behavior   = rayx::MirrorBehavior{
                .substrate = rayx::materials::bulk::Mo,
                .coating   = {},
            },
        };
        const double theta = 18.0 * std::numbers::pi / 180.0;
        const double up = rayx::BeamDirection::Up, down = rayx::BeamDirection::Down;

        auto beamline = rayx::Beamline{};
        beamline.add("source", source);
        auto last = std::string("source");
        for (const auto& [name, direction] : std::vector<std::pair<std::string, double>>{
                 {"m1", up}, {"m2", down}, {"m3", up}, {"m4", down}}) {
            const auto beam = rayx::traceBeam(beamline);
            beamline.add(name, mirror, beam[last].after(100, direction, theta));
            last = name;
        }

        const auto params = rayx::TraceParams{
            .seed            = 1,
            .traceMode       = rayx::TraceModeSequential{},
            .recordedObjects = std::nullopt,
            .attrRecordMask  = rayx::RayAttrMask::All,
            .maxBatchSize    = std::nullopt,
        };
        const auto rays = rayx::Tracer().trace(beamline, params);

        for (int i = 0; i < rays.size(); ++i) {
            const auto d = glm::dvec3(
                rays.directionX[i], rays.directionY[i], rays.directionZ[i]);
            const auto e2 = glm::normalize(glm::cross(d, glm::dvec3(1, 0, 0)));
            const auto e1 = glm::cross(e2, d);

            // the component of the field along e
            const auto along = [&](const glm::dvec3 e) {
                return rays.electricFieldX[i] * e.x
                     + rays.electricFieldY[i] * e.y
                     + rays.electricFieldZ[i] * e.z;
            };
            const auto E1  = along(e1);
            const auto E2  = along(e2);
            const double I = std::norm(E1) + std::norm(E2);
            const double V = 2 * (std::conj(E1) * E2).imag();
            const auto& name = beamline.objects[rays.objectId[i]].name;
            std::printf("%s: I = %.3f, V/I = %.2f\n", name.c_str(), I, V / I);
        }
        ```

## Interference

RAYX never adds up the fields of different rays, so it shows no interference between them. The interference inside a
[coating](../elements/mirrors.md#coatings) is included.

You can add up the fields yourself. This is light that reaches a detector directly and over a mirror (Lloyd's mirror). The sum of
the fields in each pixel, squared, shows the fringes; the sum of $|E|^2$ does not:

![the squared sum of the fields oscillates between 0 and 1, the sum of the squares is flat](../res/guide/polarization-coherent-light.svg#only-light)
![the squared sum of the fields oscillates between 0 and 1, the sum of the squares is flat](../res/guide/polarization-coherent-dark.svg#only-dark)
/// caption
1 keV, a point source 0.05 mm above the mirror's plane, the detector 10 m away. Traced with 1e6 rays; the fringes agree with theory
to 1 % of their height
///

### The middle of the pixel { #pixel-middle }

A field has the phase of the point where its ray hits. Within a pixel, the phase turns by $2\pi$ every $\lambda / \sin\theta$: at 1 keV, a
ray 0.1 mrad off the normal turns it within 12 µm. Fields from all over a larger pixel then cancel, and the fringes vanish. So bring
all of them to the same point first, the middle of the pixel:

![the path from the hit along the ray to the wavefront through the middle of the pixel](../res/guide/polarization-pixel-light.svg#only-light)
![the path from the hit along the ray to the wavefront through the middle of the pixel](../res/guide/polarization-pixel-dark.svg#only-dark)

$$
\text{path} = \mathbf{d} \cdot (\mathbf{r}_\text{middle} - \mathbf{r}_\text{hit}) \qquad E \to E \, e^{2\pi i \, \text{path} / \lambda}
$$

Here the path is negative: the wave passes the middle before it reaches the hit. A histogram of intensities does not need this.

=== "Python"

    ```python
    # preview, not released yet
    # events on a detector, one wave; `pixel` and `wavelength` in mm
    ix = np.floor(rays.position_x / pixel)
    iz = np.floor(rays.position_z / pixel)
    path = (rays.direction_x * ((ix + 0.5) * pixel - rays.position_x)
            + rays.direction_z * ((iz + 0.5) * pixel - rays.position_z))
    phase = np.exp(2j * np.pi * path / wavelength)
    # add up phase * electric_field_x, _y and _z per pixel (ix, iz), then square
    ```

=== "C++"

    <!-- no-check -->

    ```cpp
    // events on a detector, one wave; `pixel` and `wavelength` in mm
    const double ix   = std::floor(rays.positionX[i] / pixel);
    const double iz   = std::floor(rays.positionZ[i] / pixel);
    const double path = rays.directionX[i] * ((ix + 0.5) * pixel - rays.positionX[i])
                      + rays.directionZ[i] * ((iz + 0.5) * pixel - rays.positionZ[i]);
    const auto phase  = std::polar(1.0, 2 * std::numbers::pi * path / wavelength);
    // add up phase * electricFieldX[i], Y and Z per pixel (ix, iz), then square
    ```

### Partially coherent light { #partial-coherence }

One sum of fields is one wave, and always fully coherent. Light from independent points needs one sum per wave. Square each, then add the squares:

$$
I = \sum_\text{waves} \Big| \sum_\text{rays} E \Big|^2
$$

Each wave then has strong fringes, in slightly different places, and together they are weaker:

![with one sum per wave the fringes get weaker with the height, with one sum for all waves they stay strong](../res/guide/polarization-partial-light.svg#only-light)
![with one sum per wave the fringes get weaker with the height, with one sum for all waves they stay strong](../res/guide/polarization-partial-dark.svg#only-dark)
/// caption
Lloyd's mirror again, the source now 0.02 mm high: 12 point sources above each other. One sum per wave agrees with theory to 0.02, one sum for
all is wrong
///

| Source | Fields can be added up |
|---|---|
| one [coherent source](../sources/point-and-product-source.md#coherent-waves) | yes, in one sum |
| several of them in one [non-sequential](tracing.md#non-sequential) trace | yes, one sum per `source_id` |
| one that draws a new position *and* direction, or a new energy, for every ray, as the [dipole](../sources/dipole-source.md) and [undulator](../sources/simple-undulator-source.md) do | no: nothing tells which rays are one wave. Use it for intensities |

[Stokes parameters](#stokes-parameters) of such light follow the same way: compute them from the sum of each wave, then add them up.

A detector changes nothing on a ray. So look at the light anywhere on the way, and trace on: the waves only meet in the picture.

### When the sum is right

- all rays of a sum belong to one wave, see [above](#partial-coherence)
- there are only mirrors and foils on the way, without slope errors. Gratings, zone plates and slits change a ray's direction without
  the matching change of its phase
- the pixels are much smaller than the fringes
- every pixel gets many rays, and equally many from each path. The sum weighs a path by its number of rays, which follows the intensity of the light
  and not its amplitude. Paths that spread the light differently, as over a flat and a curved mirror, do not compare

Add up each of the three components, then square. This is no wave propagation: light does not bend around edges.
