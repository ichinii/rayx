After fixing a bug here, check that the documentation in `docs/` still tells the truth; each entry names the pages it affects.

# Known bugs

Found while writing the documentation. The numbers stay when a bug is [fixed](#fixed). Paths are relative to `Intern/rayx-lib/src/rayx/detail/`, line
numbers as of e8b8da3. "Measured" values are from traces on the CPU.

## Gratings and zone plates

### 23. The phase of the lines is missing

- **Expected:** 2π m per line, so that a plane wave stays one in order m.
- **Actual:** the field is only rotated. Measured on 1000 lines/mm: one wavelength of difference per line lit. The fields in the
  focus of a zone plate are not in phase either.
- **Where:** `Tracer/Kernel/Elements/Behave.h`, `behaveGrating`, `behaveRZP`
- **Docs:** `docs/elements/gratings.md`, `docs/elements/zone-plates.md`, "Limitations"; `docs/guide/polarization.md`, "Interference"

## Small things

- `SlopeError::saggitalRms` is misspelled (sagittal).
- Leaving out `attrRecordMask` in C++ silently records nothing. A default of `RayAttrMask::All` would avoid it.
- The public api cannot tell the energy range of a material, and an energy outside of it is clamped without a warning.
- Hits exactly on the edge count for `EllipseArea`, but not for `RectArea` and `TrapezoidArea` (`AreaFns.h`).
- Wrong comments: `Data/nff_new` (`Material/Nff.h`, now `Data/nff`), `other/Diagnostics.md` (`Tracer/Kernel/Throw.h`),
  `other/complex-and-variant.md` (`Complex.h`, `Collision.h`), `Bufs::coatings` (`Tracer/model_core.h`), "x_rad ... for the x axis"
  (`ApplySlopeError.h`: it turns the normal about z).
- `.pre-commit` uses `[[` with `#!/bin/sh`. With dash it prints an error, but still formats.
- `.github/ISSUE_TEMPLATE/bug_report.md` asks for `rayx --version`, which no longer exists.
- `clang-format` 18 formats 8 files differently than they are in the repository; the version is fixed nowhere.
- `UndulatorSigmaType::Accurate` has no source for its numbers, and its divergence is a quarter smaller than the fit that is common in the
  literature (0.53 instead of 0.69 √(λ/L)).
- Every source is a batch of its own. With hundreds of small sources, the trace launches many kernels for a few rays each
  (`Tracer/Pipeline/Batch.h`).
- No test covers: the undulator, crystal intensities other than the peak, the effect of slope errors, hits on a
  `TrapezoidArea`.

# Not a bug: a limit of rays

### 40. The fields behind a slit do not add up to its pattern

The intensities are right. The squared sum of the fields gives sinc⁶ instead of sinc²: the directions are drawn from sinc², which then acts as an
amplitude, and the rays start all over the opening, so that their phases add another sinc.

- **It can be corrected** with a phase as from the middle of the opening and a weight of λ² / (A F) per ray, for an opening of area A with the amplitude
  F of its pattern. Tried: two slits of 5 µm agree with Huygens' integral, and it costs 55 ns per ray and slit.
- **We do not do it**, as the result is only right if all paths to a pixel pass the same number of slits, at the same distances from each other and from
  the detector. Non-sequential tracing cannot promise that, and nobody would notice. The reason is general: the density of rays is an intensity. What
  amplitude it stands for depends on how much the light has spread on its way, which a single ray does not know.
- **Instead:** a beam that knows its own width, see "Interference" in [todo.md](todo.md)
- **Docs:** `docs/elements/slits-and-detectors.md`, "Limits of the model"; `docs/guide/polarization.md`, "Interference"; `docs/limitations.md`

# Fixed

On the branch `statically_typed_api_fix`, 38 and 39 on `statically_typed_api_fix_curvatures_poseandgroup`, each with a test unless noted.

| | Bug |
|---|---|
| 1 | `verticalElectronBeamDivergence` has practically no effect |
| 2 | The intensity counts twice |
| 3 | The spectrum drops by about 37 % below 1e-4 critical energies |
| 4 | `isCoherent()` is true for tilted plane waves |
| 5 | Random draws also depend on the total number of rays (the comment is corrected) |
| 6 | `path_event_id` 0 is not always the emission (the comment is corrected) |
| 7 | The order of the events depends on `maxBatchSize` (the comment is corrected) |
| 8 | `CubicCurvature`: every ray is treated as if it were at x = 0 |
| 9 | `CubicCurvature`: the normal ignores the terms of third order |
| 10 | `CubicCurvature`: wrong hits when a ray travels mainly along local y |
| 11 | `CubicCurvature`: hits behind the ray count in sequential tracing |
| 12 | `SphereCurvature` with a negative radius is hit on the far side |
| 13 | `CylinderCurvature` with radius 0: every ray misses |
| 14 | `ParaboloidCurvature` type 1 needs a negative `parameterP` |
| 15 | `EllipsoidCurvature` with `designGrazingIncidenceAngle` 0 is a wrong ellipsoid |
| 16 | `ToroidType::Convex` is a saddle |
| 17 | Toroid: rays with |x| above `shortRadius` hit instead of missing |
| 18 | Toroid: rays miss it near normal incidence, or hit at NaN |
| 19 | `ConeCurvature` focuses slightly too far |
| 20 | Quadrics can be hit from one side only |
| 21 | A ray in or parallel to a flat element's plane hits at NaN or infinity |
| 22 | Rays from behind pass through (absorbed now, as at every element) |
| 24 | The recorded direction of `BeyondHorizon` is wrong on curved surfaces |
| 25 | The order of a zone plate has no effect on the direction |
| 26 | An asymmetrically cut crystal reflects into the wrong direction |
| 27 | Circular openings diffract too little by a factor of √2 |
| 28 | `order` of an `Absorbed` event is that of the previous element |
| 29 | The phase behind a foil counts the foil's thickness twice |
| 30 | `maxBatchSize` × `maxEvents` overflows 32 bits |
| 31 | Every trace with Pt, Er or Mg warns about something the user cannot change (no test) |
| 32 | A new field of `model_ir` can get lost on the way to the device (no test) |
| 33 | A release does not update the version in `flake.nix` (no test) |
| 34 | Dipole: in a wide energy band the vertical angles of low energies are cut |
| 35 | Rays miss large toroids at random |
| 36 | A tilted slit deflects too little |
| 37 | Gratings and zone plates send rays into the surface where it faces downwards, as on the lower half of a ball |
| 38 | Of two elements at the same place, such as a detector in the plane of a slit, round-off decides which one a ray hits. It can fly through a mirror |
| 39 | Round-off decides whether a ray that runs along a flat surface without end crosses it, and where. A detector without its 90° seems to be hit |
