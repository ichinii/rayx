# Sources

A source emits the rays of a beamline.

| Source | Models | Use it for |
|---|---|---|
| [`PointSource`](point-and-product-source.md#pointsource) | an artificial beam, random rays | simple beams, coherent waves |
| [`ProductSource`](point-and-product-source.md#productsource) | an artificial beam, a fixed grid of rays | scans, reproducible patterns |
| [`SimpleUndulatorSource`](simple-undulator-source.md) | an undulator, as a Gaussian beam of one energy | the size and divergence of an undulator's beam |
| [`DipoleSource`](dipole-source.md) | a bending magnet | a beam with a spectrum, vertical angles and polarization |

## Common to all sources

### Coordinate system and direction

Every source has its own right-handed coordinate system: x to the right, y up, z towards you.
Rays travel along z, so you look against the beam. Two
angles tilt a ray away from it, φ towards +x and ψ towards −y:

![the axes of a source with rays along z, and a ray tilted by phi and psi](../res/sources/frame-light.svg#only-light)
![the axes of a source with rays along z, and a ray tilted by phi and psi](../res/sources/frame-dark.svg#only-dark)

$$
\text{direction} = (\cos\psi \sin\varphi,\; -\sin\psi,\; \cos\psi \cos\varphi)
$$

A source that stands nowhere in particular is at the origin and emits along +z. [Placing objects](../guide/placement.md#sources) shows
how to put it elsewhere.

### Polarization

`polarization` is the ray's electric field, horizontal and vertical, as complex amplitudes $(E_h, E_v)$. Every ray of the source
gets the same one, except for the dipole, which computes it. The ray's intensity is $|E_h|^2 + |E_v|^2$.

| Polarization | $(E_h, E_v)$ |
|---|---|
| horizontal | $(1, 0)$ |
| vertical | $(0, 1)$ |
| linear, 45° | $(1, 1) / \sqrt{2}$ |
| circular | $(1, \pm i) / \sqrt{2}$ |

With $+i$ the field turns counterclockwise for someone who looks against the beam, see
[Stokes parameters](../guide/polarization.md#stokes-parameters).

### Energy

In eV, above 0, and within the [tables of all materials](../guide/materials.md#energy-range). RAYX does not check it.

## What is missing

Wigglers, harmonics and the spectrum of an undulator, sources read from a file, and unpolarized light in one trace: for that,
[add up two traces](../guide/polarization.md#stokes-parameters).

For the names of the sources in RAY-UI, see [Coming from RAY-UI](../guide/ray-ui.md#objects).
