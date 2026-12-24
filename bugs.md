After fixing a bug here, check that the documentation in `docs/` still tells the truth; each entry names the pages it affects.

# Known bugs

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
- **Docs:** `docs/Model/Sources/Dipole-Source.md`, table "Fields" and section "Limitations"

### 2. The intensity counts twice

- **Expected:** either the density of the rays or their |E|² follows the radiation's intensity.
- **Actual:** both do. Summing |E|² gives a beam that is too narrow: measured rms of psi 0.284 mrad instead of 0.339 mrad,
  at 500 eV. |E|² is not normalized either, it is of the order of 1e13.
- **Where:** `Tracer/Kernel/Sources/DipoleSource.cpp:270` draws psi by intensity, `:314` gives the ray a field of that
  intensity.
- **Docs:** `docs/Model/Sources/Dipole-Source.md`, section "Limitations"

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
- **Docs:** `docs/Model/Sources/Point-and-Product-Source.md`, section "Coherent waves"

## Comments in the headers

### 5. Random draws also depend on the total number of rays

- **Expected:** they depend only on the seed and the ray's index (`Model/model_api.h:375`).
- **Actual:** they depend on the number of rays of all sources too, so a run with more rays does not continue a smaller one.
- **Where:** the constructor of `Rng` in `Tracer/Kernel/Rng.h` divides the counter's range by the total number of rays.
- **Docs:** `docs/Model/Sources/index.md`, section "Reproducibility", describes the actual behavior

### 6. `path_event_id` 0 is not always the emission

- **Expected:** event 0 is the emission at the source (`Rays.h:144`).
- **Actual:** if `objectRecordMask` leaves out the source, event 0 is the first recorded hit.
- **Where:** `Tracer/Kernel/Elements/Trace.cpp:27`
- **Docs:** `docs/Introduction/06-How-to-analyse_rayx_output.md`, "path_event_id"

# Cleanup

No bugs, but to be done before this branch is merged.

- [ ] Run the code tests for branches named `*_doc` again: revert c53c906
- [ ] Remove `statically_typed_api_doc` from the triggers of `.github/workflows/deployDevDocs.yml`, and the job's `if` for it.
  Keep `permissions: contents: write`
- [ ] Delete the branch `release_test_doc` of the fork, once the release workflow is tested
- [ ] Delete the images in `docs/res/` that nothing uses: `cli.png`, `cli-dark.png`, `ppol.png`, `spol.png`,
  `refraction_fresnel.png`, `vscode_ninja_config.png`, `ray-coord.png`
- [ ] Delete `docs/.SUMMARY.md`: nothing reads it, `docs/.nav.yml` took its place, and 20 of its 47 links are dead
- [ ] Fix the syntax error in `docs/js/mathjax.js` (`displayMath`). The browser skips the file, formulas render with
  MathJax's defaults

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
- [ ] The same for the elements, tracing and Getting Started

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
