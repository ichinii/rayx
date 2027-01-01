# Limitations

What RAYX leaves out, what has been tested, what is wrong today, and what to do about it.

## What the model leaves out

RAYX traces independent rays. Each carries its own electric field, and no ray knows of any other.

| Left out | Consequence | Instead |
|---|---|---|
| **Interference of rays** | no fringes, no measure of coherence | [sum the fields yourself](guide/polarization.md#interference), behind mirrors only |
| **Interference behind slits** | the intensities are right, the fields do not add up to the pattern | do not sum the fields of rays behind slits |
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
| **Intensity** of mirrors, coatings, foils | Fresnel, Parratt, thin films | one coated mirror; mirrors, gratings and zone plates without loss |
| **Polarization** | amplitudes and phases of s and p | no, and the sign of RAY-UI's circular light is not known |
| **Crystals** | direction, peak reflectivity | direction, reflectivity at one angle and energy |
| **Diffraction at slits** | angles behind rectangles and circles, also tilted | no |
| **Sources** | point source; spectrum and vertical angles of the dipole; not the undulator | only the matrix source |

The table lists the automatic tests. For these pages, slits, rocking curves and the undulator's formulas were also compared
with theory by hand. What did not agree is in the next section.

## What is wrong today

| Where | Problem | Until it is fixed |
|---|---|---|
| [Gratings](elements/gratings.md#limitations), [zone plates](elements/zone-plates.md#limitations) | the lines do not add their phase to the field | do not sum the fields of rays behind them |

## What RAYX does not check

These mistakes are easy to make, and give a wrong result without a message:

- a detector or slit without its [90°](guide/placement.md#detectors-and-foils): the beam passes along its edge
- an energy outside the [tables of a material](guide/materials.md#energy-range)
- an [`attrRecordMask`](guide/tracing.md#what-is-recorded) left out in C++: nothing is recorded
- a source that does not come first in [sequential](guide/tracing.md#sequential) tracing
- negative lengths and counts
- objects of a RAY-UI file that are [skipped on import](guide/ray-ui.md#what-is-skipped): only the verbose log names them

A cheap check of any beamline: `print(rayx.trace_beam(beamline))` lists what the beam hits, and
[what it misses](guide/beam.md#if-an-object-is-missed).

## The api is not stable yet

It was rewritten after version 1.1. Groups of objects and scans are still to come.

The bugs behind this page, with their places in the code, are listed in
[`bugs.md`](https://github.com/ichinii/rayx/blob/statically_typed_api_doc/bugs.md).
