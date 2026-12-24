# Limitations

What RAYX leaves out, what has been tested, what is wrong today, and what to do about it.

## What the model leaves out

RAYX traces independent rays. Each carries its own electric field, and no ray knows of any other.

| Left out | Consequence | Instead |
|---|---|---|
| **Interference of rays** | no fringes, no partial coherence | [sum the fields yourself](guide/polarization.md#interference), behind mirrors only |
| **Diffraction at edges** | a focus can be smaller than the diffraction limit | [compare the spot with the limit](guide/recipes.md#is-the-spot-real) |
| **Slits without diffraction** | every slit spreads the beam by about λ / width, even a beam much narrower than the slit | [cut with the area of a detector](elements/slits-and-detectors.md#a-slit-without-diffraction) |
| **Real sources** | the [undulator](sources/simple-undulator-source.md) is a Gaussian beam of one energy; no wiggler, no sources from files | a `PointSource` with your sizes, divergences and energies |
| **Efficiency** of [gratings](elements/gratings.md#limitations) and [zone plates](elements/zone-plates.md#limitations) | the flux behind them is too high | multiply with an efficiency from another program |
| **Roughness**, uneven layers | [mirrors](elements/mirrors.md#limitations) reflect too well, no stray light | |
| **Height profiles**, waviness, thermal bumps | [slope errors](elements/slope-errors.md#good-to-know) are random from ray to ray | |
| **Splitting a ray** | an element makes one ray of one ray: one order, reflected or transmitted | trace once for each |
| **Photon flux** | [intensities](guide/results.md#intensity) are relative | flux at the sample = flux of your source × transmission |
| **Lenses**, pulses, detectors with pixels or an efficiency | | |

## What is tested

| | Against theory | Against RAY-UI |
|---|---|---|
| **Positions, directions** | grating equation, focusing | [ray by ray](guide/ray-ui.md#how-exact-it-is), all elements but slits, paraboloids and "Experts Optics" |
| **Intensity** of mirrors, coatings, foils | Fresnel, Parratt, thin films | one coated mirror |
| **Polarization** | amplitudes and phases of s and p | no, and the sign of RAY-UI's circular light is not known |
| **Crystals** | no | direction only |
| **Diffraction at slits** | no | no |
| **Sources** | point source; vertical angles of the dipole; not the undulator | only the matrix source |

The table lists the automatic tests. For these pages, slits, rocking curves and the undulator's formulas were also compared
with theory by hand. What did not agree is in the next section.

## What is wrong today

| Where | Problem | Until it is fixed |
|---|---|---|
| [Toroids](elements/curvatures.md#toroid) | **large ones lose rays**: if `longRadius` / sin θ is above about 10⁷ mm, a part of the rays misses, half of them for a collimator at 1.5° and 10 m. Near normal incidence all rays can miss | check that every ray has an event there |
| [Curvatures](elements/curvatures.md#status) | `CubicCurvature` is wrong, five others fail for certain values | check the status table |
| [Curved elements](elements/index.md#front-and-back) | from behind, all but toroids are missed or hit at a wrong place | hit them from the front |
| [Gratings, zone plates](elements/index.md#front-and-back) | rays from behind pass through | hit them from the front |
| [Zone plates](elements/zone-plates.md) | every order goes where the design order should go | trace the design order only |
| [Crystals](elements/crystals.md#asymmetric-cut) | asymmetric ones reflect into the wrong direction | use symmetric ones |
| [Circular slits](elements/slits-and-detectors.md#slits) | diffract too little, by √2; [tilted ones](elements/slits-and-detectors.md#limits-of-the-model) too | use a rectangle, perpendicular to the beam |
| [Foils](elements/foils.md#limitations) | the phase behind them has an offset | matters only for interference |
| [Dipole source](sources/dipole-source.md#limitations) | its intensity counts twice; the vertical divergence of the electron beam has practically no effect; in a wide energy band, low energies are too narrow | weigh with [I / I₀](guide/results.md#intensity), keep the band narrow |

## What RAYX does not check

These mistakes are easy to make, and give a wrong result without a message:

- a [`globalTransform`](guide/placement.md) that is scaled, mirrored or not orthogonal
- an energy outside the [tables of a material](guide/materials.md#energy-range)
- an [`objectRecordMask`](guide/tracing.md#what-is-recorded) of the wrong length, or an `attrRecordMask` left out
- a source that does not come first in [sequential](guide/tracing.md#sequential) tracing
- negative lengths and counts
- objects of a RAY-UI file that are [skipped on import](guide/ray-ui.md#what-is-skipped): only the verbose log names them

A cheap check of any beamline: trace a single ray along the axis, and see that it
[hits the centre of every element](guide/placement.md#example).

## The api is not stable yet

It was rewritten after version 1.1, and curvatures and placement will change again.

The bugs behind this page, with their places in the code, are listed in
[`bugs.md`](https://github.com/ichinii/rayx/blob/statically_typed_api_doc/bugs.md).
