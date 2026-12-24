# Sources

A source emits the rays of a beamline.

| Source | Models | Rays are | Use it for |
|---|---|---|---|
| [`PointSource`](Point-and-Product-Source.md#pointsource) | an artificial beam | random | simple beams, coherent waves |
| [`ProductSource`](Point-and-Product-Source.md#productsource) | an artificial beam | a fixed grid | scans, reproducible patterns |
| [`SimpleUndulatorSource`](Simple-Undulator-Source.md) | an undulator | random | a realistic beam of one energy |
| [`DipoleSource`](Dipole-Source.md) | a bending magnet | random | a realistic beam with a spectrum |

```mermaid
graph TD
  A{Which beam?} -->|undulator| U[SimpleUndulatorSource]
  A -->|bending magnet| D[DipoleSource]
  A -->|artificial| S{Which rays?}
  S -->|random| P[PointSource]
  S -->|on a grid| Q[ProductSource]
```

## Common to all sources

### Direction

A source emits along its local +z. Two angles tilt a ray away from it:

![phi above 0 turns a ray to the left, psi above 0 turns it down](../../res/sources/frame-light.svg#only-light)
![phi above 0 turns a ray to the left, psi above 0 turns it down](../../res/sources/frame-dark.svg#only-dark)

$$
\text{direction} = (\cos\psi \sin\varphi,\; -\sin\psi,\; \cos\psi \cos\varphi)
$$

!!! warning "ψ > 0 points down"

`globalTransform` places the source in the beamline and turns its +z into the beam's direction.

### Polarization

`polarization` is the ray's electric field, `{horizontal, vertical}`, as complex amplitudes. Every ray of the source
gets the same one, except for the dipole, which computes it. The ray's intensity is $|E_h|^2 + |E_v|^2$.

| Polarization | Value |
|---|---|
| horizontal | `{1.0, 0.0}` |
| vertical | `{0.0, 1.0}` |
| linear, 45° | `{std::sqrt(0.5), std::sqrt(0.5)}` |
| circular | `{std::sqrt(0.5), std::complex(0.0, std::sqrt(0.5))}`, `-` for the other handedness |

### Energy

Energies are in eV, above 0, and must lie within the tables of every material in the beamline. rayx does not check this.

### Reproducibility

The same beamline and seed give the same rays. Changing the number of rays changes all random rays: a run with more
rays does not continue a smaller one.

## Coming from RAY-UI

| RAY-UI | rayx |
|---|---|
| Point Source | `PointSource`; hard edge is `UniformDistribution`, soft edge `GaussianDistribution` |
| Matrix Source | `ProductSource` |
| Simple Undulator | `SimpleUndulatorSource` |
| Dipole Source | `DipoleSource` |
| Circle Source, Pixel Source | not supported, `importRml` skips them |
