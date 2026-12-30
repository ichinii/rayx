After fixing a bug here, check that the documentation in `docs/` still tells the truth; each entry names the pages it affects.

# Known bugs

Found while writing the documentation. The numbers stay when a bug is [fixed](#fixed). Paths are relative to `Intern/rayx-lib/src/rayx/detail/`, line
numbers as of e8b8da3. "Measured" values are from traces on the CPU.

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

### 14. `ParaboloidCurvature` type 1 needs a negative `parameterP`

- **Expected:** documented in the api, or the sign derived from the type.
- **Actual:** with a positive one every ray misses. RAY-UI writes it negative, so imports are fine. The type is a `double`, too.
- **Where:** `toIr(ParaboloidCurvature)`; `Model/model_api.h`
- **Docs:** `docs/elements/curvatures.md`, "Paraboloid"; `docs/limitations.md`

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

### 25. The order of a zone plate has no effect on the direction

- **Expected:** a plate designed for order −1 sends order −2 elsewhere.
- **Actual:** the pattern is derived for `orderOfDiffraction` itself: −2, −1, 1 and 2 give the same spot. `model_api.h:241` says so,
  but it surprises, and `importRml` does not report a file in which the two orders differ.
- **Where:** `Tracer/Kernel/Elements/LineDensity.cpp:57`, `Io/Rml/RmlElements.cpp:635`
- **Docs:** `docs/elements/zone-plates.md`, table "Fields"; `docs/limitations.md`

## Others

### 30. `maxBatchSize` × `maxEvents` overflows 32 bits

- **Expected:** a trace, or an `InvalidInputError`.
- **Actual:** with the default batch size, `maxEvents` above 8192 throws `std::bad_alloc`, 32770 is a segmentation fault.
- **Where:** `Tracer/Pipeline/Batch.h`, `eventsCapacity`; `Tracer/Pipeline/Device.h`, `nextPowerOfTwo` returns `int`
- **Docs:** `docs/development/pipeline.md`, "Memory"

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
- No test covers: the undulator, crystal intensities other than the peak, the convex cylinder, `FigureRotation::Plane` and `A11`, the effect of slope errors, hits on a
  `TrapezoidArea`.

# Fixed

On the branch `statically_typed_api_fix`, each with a test unless noted.

| | Bug |
|---|---|
| 1 | `verticalElectronBeamDivergence` has practically no effect |
| 2 | The intensity counts twice |
| 3 | The spectrum drops by about 37 % below 1e-4 critical energies |
| 4 | `isCoherent()` is true for tilted plane waves |
| 8 | `CubicCurvature`: every ray is treated as if it were at x = 0 |
| 9 | `CubicCurvature`: the normal ignores the terms of third order |
| 10 | `CubicCurvature`: wrong hits when a ray travels mainly along local y |
| 11 | `CubicCurvature`: hits behind the ray count in sequential tracing |
| 12 | `SphereCurvature` with a negative radius is hit on the far side |
| 13 | `CylinderCurvature` with radius 0: every ray misses |
| 15 | `EllipsoidCurvature` with `designGrazingIncidenceAngle` 0 is a wrong ellipsoid |
| 16 | `ToroidType::Convex` is a saddle |
| 17 | Toroid: rays with |x| above `shortRadius` hit instead of missing |
| 18 | Toroid: rays miss it near normal incidence, or hit at NaN |
| 21 | A ray in or parallel to a flat element's plane hits at NaN or infinity |
| 24 | The recorded direction of `BeyondHorizon` is wrong on curved surfaces |
| 26 | An asymmetrically cut crystal reflects into the wrong direction |
| 27 | Circular openings diffract too little by a factor of √2 |
| 28 | `order` of an `Absorbed` event is that of the previous element |
| 29 | The phase behind a foil counts the foil's thickness twice |
| 31 | Every trace with Pt, Er or Mg warns about something the user cannot change (no test) |
| 32 | A new field of `model_ir` can get lost on the way to the device (no test) |
| 33 | A release does not update the version in `flake.nix` (no test) |
| 34 | Dipole: in a wide energy band the vertical angles of low energies are cut |
| 35 | Rays miss large toroids at random |
| 36 | A tilted slit deflects too little |

# Cleanup

No bugs, but to be done before this branch is merged.

- [ ] Run the code tests for branches named `*_doc` again: revert "ci: branches named *_doc do not run the code tests, they only write documentation"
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
