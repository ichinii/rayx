After fixing a bug here, check that the documentation in `docs/` still tells the truth; each entry names the pages it affects.

# Known bugs

**Fix first: [35](#35-rays-miss-large-toroids-at-random), which loses flux without a message.**

Found while writing the documentation, not fixed yet. Paths are relative to `Intern/rayx-lib/src/rayx/detail/`, line
numbers as of e8b8da3. "Measured" values are from traces on the CPU.

## Dipole source

### 1. `verticalElectronBeamDivergence` has practically no effect

- **Expected:** the electron beam's divergence widens the vertical angles, its unit is mrad (`Model/model_api.h:488`).
- **Actual:** measured rms of psi at 500 eV, 1.7 GeV, R = 4.35 m:

  | Value | 0 | 1 | 100 | 500 |
  |---|---|---|---|---|
  | rms psi [mrad] | 0.339 | 0.339 | 0.373 | 0.846 |

- **Where:** `Tracer/Kernel/Sources/DipoleSource.cpp:172` cuts the draw at 0.002 standard deviations, `:200` scales the
  value by 0.001.
- **Suspicion:** the code expects µrad. The RML import passes RAY-UI's `verEbeamDiv` on unconverted
  (`Io/Rml/RmlSources.cpp:360`), so check its unit too. Even in µrad the draw is close to uniform, not Gaussian.
- **Docs:** `docs/sources/dipole-source.md`, table "Fields" and section "Limitations"; `docs/limitations.md`

### 2. The intensity counts twice

- **Expected:** either the density of the rays or their |E|² follows the radiation's intensity.
- **Actual:** both do. Summing |E|² gives a beam that is too narrow: measured rms of psi 0.284 mrad instead of 0.339 mrad,
  at 500 eV. |E|² is not normalized either, it is of the order of 1e13.
- **Where:** `Tracer/Kernel/Sources/DipoleSource.cpp:270` draws psi by intensity, `:314` gives the ray a field of that
  intensity.
- **Docs:** `docs/sources/dipole-source.md`, section "Limitations"; `docs/limitations.md`

### 3. The spectrum drops by about 37 % below 1e-4 critical energies

- **Expected:** a continuous spectrum.
- **Actual:** the approximation for low energies gives 0.062 where the table starts with 0.097. Its factor 1.333 should be
  about 2.15.
- **Where:** `Tracer/Kernel/Sources/DipoleSource.cpp:97`. The approximation for high energies in `:95` is never used,
  the table overwrites it, and it is wrong as well (see the TODO there).
- **Docs:** none

## Point and product source

### 4. `isCoherent()` is true for tilted plane waves

- **Expected:** true only if all rays belong to one wave.
- **Actual:** true for any fixed angles. All rays start with the same phase in the plane z = 0, so with angles other than 0
  the wavefront is not perpendicular to the rays. Measured at phi = 1 mrad, 1 keV, a 1 mm wide source: the optical path
  lengths on a screen across the beam differ by 806 wavelengths.
- **Where:** `Model/model_api.cpp:43`
- **Docs:** `docs/sources/point-and-product-source.md`, section "Coherent waves"

## Comments in the headers

### 5. Random draws also depend on the total number of rays

- **Expected:** they depend only on the seed and the ray's index (`Model/model_api.h:375`).
- **Actual:** they depend on the number of rays of all sources too, so a run with more rays does not continue a smaller one.
- **Where:** the constructor of `Rng` in `Tracer/Kernel/Rng.h` divides the counter's range by the total number of rays.
- **Docs:** `docs/guide/tracing.md`, "Seed", describes the actual behavior

### 6. `path_event_id` 0 is not always the emission

- **Expected:** event 0 is the emission at the source (`Rays.h:144`).
- **Actual:** if `objectRecordMask` leaves out the source, event 0 is the first recorded hit.
- **Where:** `Tracer/Kernel/Elements/Trace.cpp:27`
- **Docs:** `docs/guide/tracing.md`, "What is recorded"

### 7. The order of the events depends on `maxBatchSize`

- **Expected:** "the result is bit identical for any batch size" (`Tracer/Tracer.h`, `TraceParams::maxBatchSize`).
- **Actual:** the events are identical, their order is not: batch by batch, within a batch by event number, then by ray. The
  tests compare sets of events, so they do not see it.
- **Where:** `Tracer/TracerImpl.h`, `collectEvents`. Either sort, or correct the comment and document the order in `Rays.h`.
- **Docs:** `docs/guide/results.md`, "Order of the rows"; `docs/guide/tracing.md`, "Batches"

## Curvatures

### 8. `CubicCurvature`: every ray is treated as if it were at x = 0

- **Expected:** the hit keeps the ray's x.
- **Actual:** position and direction get x = 0. Measured, R = 20000 mm, phi = 1 mrad from 1 m: hit at x = 0 instead of 1 mm.
- **Where:** `Tracer/Kernel/Elements/Cubic.cpp:12` and `:22`
- **Docs:** `docs/elements/curvatures.md`, "Status" and "Cubic"; also for 9 to 11; `docs/limitations.md`

### 9. `CubicCurvature`: the normal ignores the terms of third order

- **Actual:** `fx, fy, fz` use only the a coefficients. Measured with y = z² / (10000 − z²) at z = −42.8 mm: the slope used
  for the reflection is −0.00856, that of the surface −0.01282.
- **Where:** `Tracer/Kernel/Elements/Collision.cpp`, end of `getCubicCollision`

### 10. `CubicCurvature`: wrong hits when a ray travels mainly along local y

- **Actual:** in the branch `cs == 2` the term `2 a24 yy + a44 + a22 yy²` is only partly multiplied by `am²`. Measured: 0.034 mm
  off the surface at 0.8 rad grazing, fine at 0.05 rad.
- **Where:** `Collision.cpp`, `getCubicCollision`. The branch `cs == 1` seems to have a similar misplaced bracket (`cu.a44 * al²`),
  not measured.

### 11. `CubicCurvature`: hits behind the ray count in sequential tracing

- **Actual:** the check is commented out. Measured: a source at z = 2000 mm emitting along +z hits an element at z = 1000 mm.
- **Where:** `Collision.cpp`, `getCubicCollision`, "intersection point is in the negative direction"

### 12. `SphereCurvature` with a negative radius is hit on the far side

- **Expected:** a convex sphere through the origin, as `CylinderCurvature` gives.
- **Actual:** `icurv` is always 1. Measured, R = −20000 mm, 50 mrad: the chief ray hits at (0, −99.9, 2000) instead of the origin.
- **Where:** `Model/model_api_to_ir.cpp`, `toIr(SphereCurvature)`
- **Docs:** `docs/elements/curvatures.md`, "Status", "Sphere and cylinder"; `docs/limitations.md`

### 13. `CylinderCurvature` with radius 0: every ray misses

- **Expected:** the radius follows from the angle and the arm lengths, as the code intends.
- **Actual:** `radius` is computed after its last use, so `incidenceAngle`, `entranceArmLength`, `exitArmLength` have no effect.
- **Where:** `Model/model_api_to_ir.cpp`, `toIr(CylinderCurvature)`, below "TODO: this is definitely wrong"
- **Docs:** as 12; `docs/limitations.md`

### 14. `ParaboloidCurvature` type 1 needs a negative `parameterP`

- **Expected:** documented in the api, or the sign derived from the type.
- **Actual:** with a positive one every ray misses. RAY-UI writes it negative, so imports are fine. The type is a `double`, too.
- **Where:** `toIr(ParaboloidCurvature)`; `Model/model_api.h`
- **Docs:** `docs/elements/curvatures.md`, "Paraboloid"; `docs/limitations.md`

### 15. `EllipsoidCurvature` with `designGrazingIncidenceAngle` 0 is a wrong ellipsoid

- **Expected:** by the comment "if design angle not given, take incidenceAngle".
- **Actual:** the origin lies at the end of the short axis, right only for equal arms. Measured, 2 m to 1 m at 50 mrad:
  1/q = 0.757e-3 instead of 1e-3 per mm.
- **Where:** `toIr(EllipsoidCurvature)`
- **Docs:** `docs/elements/curvatures.md`, "Ellipsoid"; `docs/limitations.md`

### 16. `ToroidType::Convex` is a saddle

- **Expected:** convex both ways.
- **Actual:** only the short radius changes its sign. A negative `longRadius` works and gives the missing cases.
- **Where:** `Collision.cpp`, `getToroidCollision`; the enum in `Model/model_api.h` says nothing
- **Docs:** `docs/elements/curvatures.md`, "Toroid"; also for 17 and 18; `docs/limitations.md`

### 17. Toroid: rays with |x| above `shortRadius` hit instead of missing

- **Actual:** x is clamped to 0.95 ρ. Measured, ρ = 50 mm: rays at x = 51, 60 and 200 mm all hit at (47.5, 34.8, −63.7).
- **Where:** `getToroidCollision`, `if (xx * xx > shortRad * shortRad)`

### 18. Toroid: rays miss it near normal incidence, or hit at NaN

- **Expected:** a toroid can be hit at any angle, as a sphere can.
- **Actual:** traced with R = ρ = 1000 mm at normal incidence, a fan of 2 mrad: no ray is lost with the source at 999 mm, **all** at 1001 mm,
  half of them at 2000 mm. Without any z component in the direction the position is NaN and the event `HitElement`.
- **Where:** `getToroidCollision`. It starts where the ray crosses the plane z = 0, for a ray almost along y far from the surface, and
  runs to the other side of the ring. `normalized_dir` divides by z.

### 19. `ConeCurvature` focuses slightly too far

- **Actual:** measured, p = 2000, q = 1000: 1003.3 mm at 50 mrad, 1013.4 at 100, 1054 at 200.
- **Suspicion:** the formula takes the radius across the axis for the one across the surface.
- **Where:** `toIr(ConeCurvature)`
- **Docs:** `docs/elements/curvatures.md`, "Cone"

## Hits

### 20. Quadrics can be hit from one side only

- **Expected:** "from either face" (`Tracer/Tracer.h`, `TraceModeNonSequential`).
- **Actual:** `icurv` fixes the intersection. From −y a sphere, cylinder, ellipsoid, paraboloid or cone is missed at grazing
  angles; at normal incidence the hit is on the opposite side of the closed shape: y = 10000 mm for R = 5000 mm.
- **Where:** `Collision.cpp`, `getQuadricCollision`
- **Docs:** `docs/elements/index.md`, "Front and back"; `docs/guide/tracing.md`, "Non-sequential"; `docs/limitations.md`

### 21. A ray in or parallel to a flat element's plane hits at NaN or infinity

- **Actual:** `time = -y / 0`. Exactly in the plane the hit is NaN, even with a `RectArea`, because `!(NaN <= ...)` is true.
- **Where:** `Collision.cpp`, `getPlaneCollision`; `AreaFns.cpp`, `inArea`
- **Docs:** none, rare

## Gratings and zone plates

### 22. Rays from behind pass through

- **Expected:** diffracted or reflected back, as mirrors do from either face.
- **Actual:** the ray leaves on the other side. Measured, order 0: in (0, +0.050, 0.999), out the same.
- **Where:** `Tracer/Kernel/Elements/Refrac.cpp:38`: `refrac2D` always takes the positive root
- **Docs:** `docs/elements/gratings.md`, `docs/elements/zone-plates.md`, "Limitations"; `docs/limitations.md`

### 23. The phase of the lines is missing

- **Expected:** 2π m per line, so that a plane wave stays one in order m.
- **Actual:** the field is only rotated. Measured on 1000 lines/mm: one wavelength of difference per line lit. The fields in the
  focus of a zone plate are not in phase either.
- **Where:** `Tracer/Kernel/Elements/Behave.cpp`, `behaveGrating`, `behaveRZP`
- **Docs:** as 22; `docs/guide/polarization.md`, "Interference"

### 24. The recorded direction of `BeyondHorizon` is wrong on curved surfaces

- **Expected:** the direction of the arriving ray, as on a flat grating.
- **Actual:** it stays in the rotated frame of `refrac2D`. Measured, sphere of 2 m: (0, −0.127, 0.992) instead of (0, −0.100, 0.995).
- **Where:** `Refrac.cpp:30` rotates, the `else` branch at `:44` returns without `inv_rot`
- **Docs:** `docs/guide/results.md`, "How a path ends"

### 25. The order of a zone plate has no effect on the direction

- **Expected:** a plate designed for order −1 sends order −2 elsewhere.
- **Actual:** the pattern is derived for `orderOfDiffraction` itself: −2, −1, 1 and 2 give the same spot. `model_api.h:241` says so,
  but it surprises, and `importRml` does not report a file in which the two orders differ.
- **Where:** `Tracer/Kernel/Elements/LineDensity.cpp:57`, `Io/Rml/RmlElements.cpp:635`
- **Docs:** `docs/elements/zone-plates.md`, table "Fields"; `docs/limitations.md`

## Crystals, slits, foils

### 26. An asymmetrically cut crystal reflects into the wrong direction

- **Expected:** with `offsetAngle` α, in at θB − α, out at θB + α.
- **Actual:** the reflectivity includes α, the direction does not. Measured, Si(111), 10 keV, α = 5°: in and out at 6.40°, instead
  of out at 16.40°.
- **Where:** `Tracer/Kernel/Elements/Behave.cpp:55`
- **Docs:** `docs/elements/crystals.md`, "Asymmetric cut"; `docs/limitations.md`

### 27. Circular openings diffract too little by a factor of √2

- **Expected:** the first dark ring at 1.22 λ/D.
- **Actual:** at 0.86 λ/D. Measured with D = 0.05 mm, 100 eV, 400 000 rays.
- **Where:** `Tracer/Kernel/Elements/Diffraction.cpp:60`: `sqrt(0.5 * (dphi² + dpsi²))`; `:61` uses 2π b with b the diameter
- **Docs:** `docs/elements/slits-and-detectors.md`, "Slits"; `docs/limitations.md`

### 28. `order` of an `Absorbed` event is that of the previous element

- **Expected:** 0 at a slit.
- **Where:** `Behave.cpp:74`, `behaveSlit` returns before `ray.order = 0`
- **Docs:** `docs/guide/results.md`, "Columns"

### 29. The phase behind a foil counts the foil's thickness twice

- **Expected:** a foil of vacuum changes nothing.
- **Actual:** the transmission amplitude contains the full crossing, but the free flight over the same distance is added too.
  Measured, 100 nm Be at 1 keV: k d too much. Intensity and polarization are right.
- **Where:** `Behave.cpp`, `behaveFoil`. A factor exp(−i k d sin θ) would fix it. `tests/analytic/Foil.cpp` compares with an amplitude
  that has the same error.
- **Docs:** `docs/elements/foils.md`, "Limitations"; `docs/limitations.md`

## Others

### 30. `maxBatchSize` × `maxEvents` overflows 32 bits

- **Expected:** a trace, or an `InvalidInputError`.
- **Actual:** with the default batch size, `maxEvents` above 8192 throws `std::bad_alloc`, 32770 is a segmentation fault.
- **Where:** `Tracer/Pipeline/Batch.h`, `eventsCapacity`; `Tracer/Pipeline/Device.h`, `nextPowerOfTwo` returns `int`
- **Docs:** `docs/development/pipeline.md`, "Memory"

### 31. Every trace with Pt, Er or Mg warns about something the user cannot change

- **Actual:** "dropped 1 row(s) of the nff table of 'Pt' whose energy did not increase", for rayx's own tables.
- **Where:** `Material/Nff.cpp`, `loadNffTable`. Clean the three files, or log it as verbose.
- **Docs:** `docs/guide/materials.md`, "Energy range"

### 32. A new field of `model_ir` can get lost on the way to the device

- **Expected:** drift between the models fails to compile, as in `toIr`.
- **Actual:** a field that `toCore` does not carry on compiles without a warning. The same holds for new fields and enumerators of the
  curvatures that `toIr` turns into a quadric (sphere, ellipsoid, paraboloid, cone, cylinder).
- **Where:** `Tracer/model_ir_to_core.h`, `Model/model_api_to_ir.cpp`: use structured bindings, as the other `toIr` do
- **Docs:** `docs/development/model-layers.md`, "Where the compiler is silent"

### 33. A release does not update the version in `flake.nix`

- **Where:** `Scripts/release.py`, `update_files`
- **Docs:** `docs/development/releases.md`

### 34. Dipole: in a wide energy band the vertical angles of low energies are cut

- **Expected:** each ray's vertical angle follows the radiation at its own energy.
- **Actual:** the angles are drawn within three standard deviations of the band's *centre* energy. Measured, band 20 eV to 10 keV: rms of psi
  below 500 eV 0.417 mrad instead of 0.491, nothing beyond 0.89 mrad.
- **Where:** `Tracer/Kernel/Sources/DipoleSource.cpp`
- **Docs:** `docs/sources/dipole-source.md`, "Limitations"; `docs/limitations.md`

### 35. Rays miss large toroids at random

**Serious: flux is lost without a message.**

- **Expected:** a ray aimed at a toroid hits it.
- **Actual:** if `longRadius` / sin θ, θ the grazing angle, is above about 1e7 mm, a part of the rays misses, also an
  `UnlimitedArea`. Lost of 20 000 rays on a collimating toroid at a distance p from the source:

  | θ | p = 2 m | 3 m | 5 m | 10 m | 20 m |
  |---|---|---|---|---|---|
  | 1.0° | 0.1 % | 40 % | 71 % | 85 % | 93 % |
  | 1.5° | 0 | 0 | 21 % | 55 % | 77 % |
  | 2.5° | 0 | 0 | 0 | 0 | 29 % |

  Focusing toroids too: 10 m to 10 m at 1.5° loses 21 %.
- **Where:** `Tracer/Kernel/Elements/Collision.cpp`, `getToroidCollision`. Newton stops only at a step below 1e-9 mm and returns a miss after
  50 iterations. The function is a difference of squares of about R², so rounding alone makes larger steps.
- **Fix:** factor the difference of squares, so that no two numbers of the size of R² cancel. In `evaluate`, instead of
  `return -rx * rx + (yy - longRad) * (yy - longRad) + zz * zz;`:

  ```cpp
  // the depth of the short arc at xx: longRad - rx
  const double sag = isigro * xx * xx / (glm::abs(shortRad) + sq);
  return (sag - yy) * (2 * longRad - sag - yy) + zz * zz;
  ```

  It is the same function, the tolerance stays at 1e-9 mm. Tried on the CPU: no ray is lost in any case of the table, nor from 10 m
  to 10 m, concave or convex, and all 397 tests pass. Not tried on the GPU.
- **Docs:** `docs/elements/curvatures.md`, "Status" and "Toroid"; `docs/guide/recipes.md`, "Scan a monochromator"; `docs/limitations.md`;
  `docs/development/pipeline.md`, "Precision"

### 36. A tilted slit deflects too little

- **Expected:** a slit w × h met at the grazing angle θ deflects by about λ/w in x and λ/(h sin θ) in the plane of the tilt.
- **Actual:** in x by sin θ too little, in the plane of the tilt by λ/h, without 1/sin θ. Measured at π/4 and 0.1 rad.
- **Where:** `Tracer/Kernel/Elements/Behave.cpp`, `behaveSlit` adds the deflections to spherical angles about the slit's normal, and passes the
  unprojected width and height to `fraun_diff`.
- **Docs:** `docs/elements/slits-and-detectors.md`, "Limits of the model"; `docs/limitations.md`

## Small things

- `SlopeError::saggitalRms` is misspelled (sagittal).
- Leaving out `attrRecordMask` in C++ silently records nothing. A default of `RayAttrMask::All` would avoid it.
- The public api cannot tell the energy range of a material, and an energy outside of it is clamped without a warning.
- Hits exactly on the edge count for `EllipseArea`, but not for `RectArea` and `TrapezoidArea` (`AreaFns.cpp`).
- `areaBoundingBox`, `assertAreaSubset` and `keyAreaPoints` in `AreaFns.cpp` are not used.
- Wrong comments: `Data/nff_new` (`Material/Nff.h`, now `Data/nff`), `other/Diagnostics.md` (`Tracer/Kernel/Throw.h`),
  `other/complex-and-variant.md` (`Complex.h`, `Collision.h`), `Bufs::coatings` (`Tracer/model_core.h`), "x_rad ... for the x axis"
  (`ApplySlopeError.h`: it turns the normal about z).
- `.pre-commit` uses `[[` with `#!/bin/sh`. With dash it prints an error, but still formats.
- `.github/ISSUE_TEMPLATE/bug_report.md` asks for `rayx --version`, which no longer exists.
- `clang-format` 18 formats 8 files differently than they are in the repository; the version is fixed nowhere.
- `UndulatorSigmaType::Accurate` has no source for its numbers, and its divergence is a quarter smaller than the fit that is common in the
  literature (0.53 instead of 0.69 √(λ/L)).
- No test covers: the undulator, crystal intensities, the diffraction of slits, convex shapes, `FigureRotation::Plane` and `A11`, hits on a cubic, the effect of slope errors, hits on a
  `TrapezoidArea`.

# Cleanup

No bugs, but to be done before this branch is merged.

- [ ] Run the code tests for branches named `*_doc` again: revert c53c906
- [ ] Remove `statically_typed_api_doc` from the triggers of `.github/workflows/deployDevDocs.yml`, and the job's `if` for it.
  Keep `permissions: contents: write`
- [ ] Delete the branch `release_test_doc` of the fork, once the release workflow is tested
- [ ] The docs point to `github.com/ichinii/rayx` as long as `hz-b/rayx` has the old api. After the merge, replace it by `hz-b/rayx`
  and the branches `statically_typed_api` and `statically_typed_api_doc` by `master`, later by a release: `grep -rn "ichinii\|statically_typed" docs`.
  `docs/getting-started.md` and `docs/installation.md` also mention the old api next to it

# Ideas

## Examples in Python and C++, with a link to try them

Most users will write Python. Every example in the docs is shown in Python and in C++, in tabs, and has a "Try it" link that
opens it in a Jupyter notebook: rayx is installed, the code is filled in, running it traces and plots the result.

```mermaid
graph LR
  E[one source per example] --> D[tabs in the docs]
  E --> N[notebook]
  D -->|Try it| S[RAYX server]
  N --> S
  N --> C[CI runs it]
```

**Now**

- [x] C++ examples of the sources, compiled and run by hand
- [x] Python examples of the sources, written ahead of the bindings: not tested, marked as a preview in their first line
- [x] The same for the elements, tracing, recipes and Getting Started

**Once the Python bindings exist**

- [ ] Compare the Python examples with the real api, remove the preview line. They assume that fields have the C++ names, as
  in the released package (rayx 0.4.7)
- [ ] Rename `LinSpaceDistribution::from`: `from` is a keyword in Python, it can be neither an argument nor an attribute.
  The examples use `from_` for now. `start` and `stop` would work in both languages
- [ ] A function that plots a trace, for the notebooks to show a result
- [ ] Generate the notebooks from the examples, so that each is written only once
- [ ] Test all examples in the CI: compile and run the C++ ones, run the Python ones as notebooks

**Once the RAYX server exists**, the one planned for the GUI

- [ ] JupyterHub, one container per visitor, with rayx, numpy and the plotting library installed
- [ ] Visitors run arbitrary code: isolate the containers, without access to the internal network, with limits for CPU, memory
  and time, and delete them when idle
- [ ] Decide who may use it: anyone, or only with a login
- [ ] One image per version of the docs (`dev`, `latest`), so that the examples fit the installed rayx
- [ ] Add the "Try it" links to the docs. They are plain links, the docs stay on GitHub Pages
- [ ] Start with the CPU, a GPU is not needed for examples
