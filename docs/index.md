---
hide:
  - navigation
---

# RAYX

RAYX traces light through the optics of synchrotron beamlines. You describe a beamline, or import one from RAY-UI, and
get back every hit of every ray, with its position, direction, energy and electric field. It runs on NVIDIA GPUs
and on CPUs.

![side view of a traced monochromator: a mirror, a grating that splits three photon energies, a slit that lets one of them pass to the detector](res/home/monochromator-light.svg#only-light)
![side view of a traced monochromator: a mirror, a grating that splits three photon energies, a slit that lets one of them pass to the detector](res/home/monochromator-dark.svg#only-dark)
/// caption
A small monochromator, traced with RAYX: the grating splits the energies, the slit picks one
///

[Get started](getting-started.md){ .md-button .md-button--primary }
[How RAYX works](guide/index.md){ .md-button }
[Work on RAYX](development/index.md){ .md-button }

=== "Python"

    ```python
    # preview, not released yet
    import rayx

    beamline = rayx.import_rml("my_beamline.rml")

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

    rayx.write_csv("events.csv", rays)
    ```

=== "C++"

    <!-- no-run -->
    ```cpp
    #include <rayx/rayx.h>

    int main() {
        const auto beamline = rayx::importRml("my_beamline.rml");

        const auto params = rayx::TraceParams{
            .seed            = 1,
            .traceMode       = rayx::TraceModeSequential{},
            .recordedObjects = std::nullopt,
            .attrRecordMask  = rayx::RayAttrMask::All,
            .maxBatchSize    = std::nullopt,
        };
        const auto rays = rayx::Tracer().trace(beamline, params);

        rayx::writeCsv("events.csv", rays);
    }
    ```

## What it can do

| | |
|---|---|
| [**Sources**](sources/index.md) | undulator, bending magnet, and artificial beams, random or on a grid |
| [**Optics**](elements/index.md) | [mirrors](elements/mirrors.md) and [foils](elements/foils.md) with coatings of any number of layers, [gratings](elements/gratings.md), [reflection zone plates](elements/zone-plates.md), [crystals](elements/crystals.md), [slits](elements/slits-and-detectors.md#slits) |
| [**Shapes**](elements/curvatures.md) | flat and [curved](elements/curvatures.md#which-one) surfaces, given by their arms, radii or half axes, with a rectangular, elliptic or trapezoid [outline](elements/areas.md), [slope errors](elements/slope-errors.md) |
| [**Light**](guide/polarization.md) | the complex electric field of each ray: intensity, polarization and phase |
| [**Tracing**](guide/tracing.md) | [sequential](guide/tracing.md#sequential), or [non-sequential](guide/tracing.md#non-sequential) where rays find their own way; the same seed gives the same result |
| [**Speed**](development/performance.md) | made for GPUs: all rays take their steps together, sorted by what happens to them |
| [**Results**](guide/results.md) | every event as a table in memory, as csv or hdf5 |
| [**RAY-UI**](guide/ray-ui.md) | import of its beamline files. Positions and directions are [tested](limitations.md#what-is-tested) ray by ray against RAY-UI |

## What it cannot do

- **Waves.** Rays do not interfere, and only [slits](elements/slits-and-detectors.md#slits) diffract, approximately. A focus can
  come out smaller than the diffraction limit.
- **Real undulators.** The undulator is a Gaussian beam of one energy, without harmonics or a spectrum. There is no wiggler.
- **Efficiency** of gratings and zone plates, surface roughness, height profiles, lenses, heat load.
- **Checking your input.** It does so in few cases only. Most mistakes give a wrong result without a message.

Read the [limitations](limitations.md) before you rely on a result.

## What belongs to RAYX

| | |
|---|---|
| **rayx-lib** ([this repository](https://github.com/hz-b/rayx)) | the C++ library, which these docs are about: it does all the tracing |
| **RAYX for Python** ([repository](https://github.com/hz-b/rayx-python), [PyPI](https://pypi.org/project/rayx/)) | the bindings. The released package has the api of RAYX 1.1, the new api follows |
| **RAYX web app** ([repository](https://github.com/hz-b/rayx-webapp)) | upload a RAY-UI file, trace it, look at the result |

RAYX is free software under the [MIT license](https://github.com/hz-b/rayx/blob/master/LICENSE), developed at the
[Helmholtz-Zentrum Berlin](https://www.helmholtz-berlin.de) as the successor of RAY-UI. Its api was
rewritten after version 1.1 and still changes.

## Where to go from here

| You want to | Read |
|---|---|
| trace a first beamline | [Your first beamline](getting-started.md) |
| build RAYX into a project | [Installation](installation.md) |
| understand the ideas | [How RAYX works](guide/index.md) |
| solve one task | [Recipes](guide/recipes.md) |
| use a RAY-UI file | [Coming from RAY-UI](guide/ray-ui.md) |
| look up a type or a term | [Reference](reference/index.md), [Glossary](reference/glossary.md) |
| change RAYX itself | [Development](development/index.md), starting with the [Architecture](development/architecture.md) |

## Cite and contact

If you use RAYX in your work, please cite: S. Erdem et al., *RAYX – An optics simulation software for synchrotron
applications*, [Rev. Sci. Instrum. 96, 061302 (2025)](https://doi.org/10.1063/5.0253857). More in
[Literature](reference/literature.md).

Questions and bugs: [GitHub issues](https://github.com/hz-b/rayx/issues) or
[rayx-support@helmholtz-berlin.de](mailto:rayx-support@helmholtz-berlin.de).
