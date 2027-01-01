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

## Slits

### 40. The fields behind a slit do not add up to its pattern

- **Expected:** both ways to look at a detector show the same physics. The sum of the intensities gives sinc² behind a slit. The sum of the fields,
  squared, gives the same, with fringes behind a double slit.
- **Actual:** the intensities are right, the fields give sinc⁶. The pattern is in their sum three times instead of once: the directions are drawn from
  sinc², which then acts as an amplitude, and the rays start all over the opening, so that their phases add another sinc.
- **Measured:** two slits of 5 µm, 20 µm apart, 1 keV, 12 million rays on a screen 10 m away, each moved to the middle of its pixel. Corrected
  afterwards, in the recorded events:

| | Light in the first side maxima | Difference to Huygens' integral |
|---|---|---|
| Huygens | 4.9 % | |
| today | 0.01 % | 0.52 |
| phase corrected | 0.25 % | 0.36 |
| phase and weight corrected | 4.9 % | 0.005 |

- **Fix:** let a ray stand for the whole diffracted wave, as if it came from the middle of the slit, and weigh it by the amplitude that it should have
  over the density it was drawn with. All lengths in the same unit, `dx` and `dz` are the drawn change of the direction:

```cpp
ray.electric_field   = advanceElectricField(ray.electric_field, wavelength, dx * ray.position.x + dz * ray.position.z);
ray.coherent_weight *= wavelength * wavelength / (area * F);  // a new attribute. `area` of the opening
// F, with its sign: sinc(width * dx / wavelength) * sinc(height * dz / wavelength), sinc(t) = sin(pi t) / (pi t)
// of a circle: 2 J1(u) / u, u = pi * diameter * hypot(dx, dz) / wavelength
```

- **Then** count the rays for intensities as before, and sum `coherent_weight * E` for interference. Move each ray to the middle of its pixel first,
  by the path `dot(direction, center - position)`. Without it, the phase turns within a pixel and the fringes are gone: in the test above already with
  pixels of 0.05 mm, while a fringe is 0.6 mm wide.
- **Costs:** at a slit a sine, a cosine and a division, `F` is known from drawing the direction. The weight costs more: a column of 8 bytes that every
  bounce carries along, beside 140. Nobody who only wants intensities should pay for either, see "Do not trace what is not needed" in
  [todo.md](todo.md). If a trace is for interference only, the weight can go into the field instead of a new column.
- **Still not covered:** the far field of each single slit is needed (width² / λ well below the distance), not that of their distance. The arriving
  wave has to be coherent and nearly plane across the slit. The beamstop is not in `F`. For the near field, cutting a slit into strips that count as
  slits of their own might do, not tried in RAYX. Edges of mirrors are another problem. Behind gratings, 23 has to be fixed, too.
- **Where:** `Tracer/Kernel/Elements/Behave.h`, `behaveSlit`; `Diffraction.h`
- **Docs:** `docs/elements/slits-and-detectors.md`, "Limits of the model"; `docs/guide/polarization.md`, "Interference"; `docs/limitations.md`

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
