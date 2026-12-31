# Changelog

The changes users of rayx notice, per release. A pull request adds its entry under `## Unreleased`; `Scripts/release.py`
turns that section into the next version's. The release notes on GitHub are a version's section here, followed by the
list of merged pull requests, which GitHub generates. The sections up to v1.1.0 are the notes of those releases on
GitHub.

## Unreleased

rayx is now a C++ library, and only that. The executables are dropped: the command line interface `rayx`, to be
reimplemented, and the GUI `rayx-ui`. What is left is the library, rewritten around a new, statically typed api, with
its tests; code using v1.1.0 has to be ported.

rayx is used from source, in three officially supported ways: as a git submodule with `add_subdirectory`, with CMake's
`FetchContent`, or through the nix flake. A release is therefore a tag, without binaries.

### The new api

* One header, `#include <rayx/rayx.h>`. A beamline is plain data: `rayx::Beamline` holds a flat list of sources and
  elements, each with a name and a place. There is no tree of nodes and groups and no string keyed design values
  anymore. A new system for grouping will be introduced later.
* An object's place stands beside it: `pose` is where it is planned to be, a position and three angles, `offset` a
  deliberate deviation from it, and `misalignment` a flaw. `rayx::toTransform` and `rayx::toPose` convert a pose to a
  matrix and back, and a quaternion to a pose
* Names instead of indices: `beamline["m1"]` is the object, and `TraceParams::recordedObjects` names the objects to
  record. `rayx::Rays::idByName` maps a name to the `objectId` of its events, and `writeH5` writes the names
* Types instead of parameters: every element is a `SurfaceElement` composed of an area, a curvature, a slope error and a
  behavior, the sources are `PointSource`, `ProductSource`, `SimpleUndulatorSource` and `DipoleSource`, and each choice
  is a `std::variant`, so the compiler checks what fits together. Every field documents its unit, its valid range and
  its rules
* Every curvature can be given in the ways it is used: by its radii, its half axes, or the arms and the grazing angle it
  images at. A beamline keeps the one it was given, and `rayx::convert` turns one into another. New are the hyperboloid,
  the cylinders with an elliptic, parabolic or hyperbolic section, and the ellipsoid of three half axes
* `rayx::Tracer` traces a beamline on a device chosen with `rayx::DeviceConfig`, with `TraceParams`: the seed,
  sequential or non-sequential tracing, and which objects and attributes to record. It returns `rayx::Rays`, one column
  per attribute, which `writeCsv` and `writeH5` write to files
* `rayx::traceBeam` follows one ideal ray through a beamline, to see where the beam runs and to place elements on it.
  `traceBeam(beamline)["m1"].after(2000, direction, grazing)` is the pose 2 m behind m1, turned by these angles against
  the axes of the beam, and an error if the beam misses m1 or hits it several times. It reads a placed element back in
  the same coordinates, distance, direction and grazing angle, and `poseWith` changes some of them. It gives the focus
  behind any element, follows a chosen order of a grating, and tells what the beam misses, where it is blocked, and
  where sequential tracing would end. It follows the plan, or the objects where they actually are
* `rayx::importRml` reads a RAY-UI beamline into this model and logs whatever it skips. Alignment errors become the
  objects' `misalignment`

### New

* `ProductSource`: one ray per combination of the values of its distributions, which can be coupled to step together.
  RAY-UI's matrix source is imported as one
* `LinSpaceDistribution`, and `WeightedValuesDistribution`s that are smooth, drawn from a linear density between their
  values
* RML files: an energy spread can be gaussian (soft edge) or a number of separate energies, and be given in percent
* A material is a chemical formula with a density, or a constant refractive index. `rayx::materials` has the common
  ones, and `IdealConductor` and `Vacuum` for mirrors and foils without loss
* Mirrors and foils take a coating of any number of layers. Before, it was up to 1000 for mirrors and none for foils
* A closed convex surface without an area is a whole body, a ball or a rod, which rays hit from every side
* Tracing is faster, and more so the more elements there are: all rays of a batch go from hit to hit together, with small
  kernels for one kind of surface each. Before, one large kernel followed each ray to its end. A trace also needs less
  memory, as it no longer reserves room for every event a ray could have
* Within a batch, the events come hit by hit, and those on one element stand together. The order is not part of the api:
  select events by `objectId` and `pathId`
* New documentation: the sources, the elements, placing them, tracing and evaluating the results, with examples and
  figures that are computed with rayx

### Fixed

These change results.

* Every element absorbs the rays that hit it from behind, with the event `Absorbed`. In v1.1.0, mirrors reflected them,
  and gratings and zone plates let them pass
* Where two elements cross, as two mirrors that form a corner, rays that hit right at the edge no longer slip through
* Gratings, zone plates and slits turn the electric field along with the ray. It kept its old direction, so that part of
  it pointed along the ray
* Dipole source: `verticalElectronBeamDivergence` had practically no effect. The bound for drawing the vertical angles
  was too low, which distorted their distribution. Every ray has the intensity 1 now, as the radiation's intensity was
  counted twice, in the number of rays and in their fields. The spectrum is right below 1e-4 and above 10 critical
  energies
* Crystals with an asymmetric cut deflect a ray by the direction of their lattice planes, so it leaves at another angle
  to the surface than it arrives. Before, both were the same
* The lines of a zone plate follow from its design order, and only that order is focused onto the design's image point.
  Before, they changed with the order traced, so that every order was
* Slits: a circular opening diffracts more, by a factor of sqrt(2), as its Airy pattern says. A tilted slit deflects by
  the right amount
* Foils count the phase of their thickness once instead of twice
* Cones focus at their exit arm, not behind it: 0.3 % too far at 50 mrad, 6 % at 10 degrees. RAY-UI has the same error,
  so rayx differs from it here
* Toroids: rays near normal incidence hit them, and rays beyond the short radius miss them
* RML files: spheres with a negative radius are convex, cylinders without a radius image their arms onto each other, and
  so do ellipsoids without a design angle. Cubic surfaces are traced as such, not as planes
* A ray parallel to a flat surface misses it. Before, it was recorded there with a position of infinity or NaN
* `BeyondHorizon` events record the direction the ray arrives with, on curved surfaces too

### Removed

* The circle, pixel and ray list sources, and the roughness of coatings and foils
* The Palik, Cromer and Molec material tables: rayx reads the nff tables only
* `compile.sh`, and the binaries of a release: deb, rpm, zip, the installer and the docker images

### Build and integration

* Included by another CMake project, with `add_subdirectory` or `FetchContent`, rayx keeps its dependencies private,
  leaves the project's cmake cache alone, and takes the project's `glm::glm` if it has one
* rayx finds its material data next to the library, in an install, next to the executable, or in directories added with
  `rayx::addDataDirectory`; `rayx_copy_data(target)` copies the data next to a program linking rayx statically
* The library target is `rayx::lib` (was rayx-core), the option `RAYX_BUILD_RAYX_TESTS` is `RAYX_BUILD_TESTS`, and rayx
  needs C++20 instead of C++23
* The nix package builds with CUDA by default, replacing `rayx-cuda`, and there are dev shells for GCC 14 and Clang 21

### Tests and CI

* A new test suite in layers, from the building blocks against independent results up to reference beamlines against
  RAY-UI
* The CI builds with GCC, Clang and MSVC, with CUDA and with warnings as errors, and builds and runs the getting started
  program as a project using rayx would. A release is a tag, with its notes from this changelog and versioned docs

## v1.1.0 - 2025-10-24

### RAYX-CORE

* New optical element: **Multi Layer Mirror**
    * support for up to 1000 coatings
* New source: **Ray List Source**
    * user can provide a list of rays to be taced
* Generate rays on selected device
    before, rays were generated from sources on the cpu, singlethreaded
    now, ray generation will take place on the selected device, gpu or cpu, multithreaded
    * record generated rays, so they can be analyzed and plotted by the user
* Changes in Ray attributes
    * refactor `path_length` to `optical_path_length`
        before, represented the geometrical path length
        now, represents the optical path length
    * refactor `element_id` to `object_id`
        before, an event refered to an element
        now an event may relate to generated rays from a source or element
* Drop support for misalignment
    * misalignment was an artifact from RAY-UI, which was incomplete in rayx, incapable of applying translational and rotational adjustments correctly. now it is removed, making space for a new design of this concept
* Rework reading and writing rays to csv file
    * improve readability of csv files
        * allow scientific notation
        * use precise number of digits for floating point numbers
        * add ability to write integers and strings
    * use ray attribute mask, to determine what attributes are written
* Extend beamline tree (`class BeamlineNode`, `class Group`)
    * add node to tree, release node from tree, reparent node, find node
    * add bijection between sources/elements and object_id
* Extend `struct Rays` (structure of arrays)
* Make more types be used in type-safe manner, in preparation to make them available from rayx-python (https://github.com/hz-b/rayx/pull/415)
* Several performance optimizations
    * use rays in SoA fashion, including gpu kernels, allows for masking recorded attributes as early as possible
* Fix energy distribuition type: list of weighted values for photon energy (dat file)
* Fix single precision calculation in conversion from global to local electric field and calculation of degree of polarization. use double precision

### RAYX (cli)

* Add cli option to override the number of rays in the sources of the traced beamline
`-n,--number-of-rays INT     Override the number of rays for all sources`
* Add cli option to sort output events by object_id. This can speed-up analysis when plotting per object
`-O,--sort-by-object-id      Sort rays by object_id before writing to output file`

* Enable usage of option `-o` to specify output directory of trace results for multiple rml inputs

* rework cli parsing
    * add capability to positional arguments
        by default arguments will be treated as RML input
        e.g. `./rayx my_beamline.rml my_other_beamline.rml`
        this allows for double clicking rml files in the file manager to run rayx. just set rayx as default application for file extension `.rml`
    * add capability to array-like arguments
        e.g. `rayx my_beamline.rml -A position_x position_z`
    * use `--` to terminate the list of values to an array-like argument)
        e.g. `./rayx -A position_x position_z -- my_beamline.rml`

* Rename some of the cli arguments
* Validate output events

### Other Changes

* Fallback to single-threaded tracing on CPU when OpenMP is not available during compilation

## v1.0.0 - 2025-08-19

### Breaking Changes

* For h5 files, the internal data layout has changed. rayx/rayx-ui wont be able to write/read the old format

### RAYX-CORE
* New optical element: **Crystal** (https://github.com/hz-b/rayx/pull/380)
    * For more information visit our [wiki](https://hz-b.github.io): https://hz-b.github.io/rayx/Model/BeamlineObjects/OpticalElements/Crystal.html
* New optical element: **Single layer foil** (https://github.com/hz-b/rayx/pull/391)
    * For more information visit our [wiki](https://hz-b.github.io): https://hz-b.github.io/rayx/Model/BeamlineObjects/OpticalElements/Foil.html
* Beamlines are now represented as a tree graph (improved support for grouping of elements) (https://github.com/hz-b/rayx/pull/350)
* For h5 files, the internal data layout has changed (https://github.com/hz-b/rayx/pull/374)
    * Each attribute is stored separately
    * Each attribute may or may not be stored, depending on format options set (`--format ...` flag)
* May record events from a single element only (https://github.com/hz-b/rayx/pull/365)
* May record specific attributes of events only (https://github.com/hz-b/rayx/pull/374)
* Advance electric field using optical path length (https://github.com/hz-b/rayx/pull/394)
* Rework verbose mode console output (`--verbose` flag)
* Fix efficiency calculation
* Updated dependency `alpaka` to version `2.0.0` (https://github.com/alpaka-group/alpaka/releases/tag/2.0.0) (https://github.com/hz-b/rayx/pull/399)
    * Inherently, the build dependency `boost` was dropped in rayx
* By default, rayx-core now compiles for all major cuda architectures (https://github.com/hz-b/rayx/pull/399)

### RAYX (cli)

* Rename cli format options
`-F,--format TEXT            Write specific Ray attributes to output H5 files. Provide a space-separated list of attributes. default value: "path_id position_x position_y position_z event_type direction_x direction_y direction_z energy electric_field_x electric_field_y electric_field_z path_length order element_id source_id "`
* Add cli option to dump meta data of h5 and rml files
`-D,--dump TEXT              Dump the meta data of a file (h5 or rml)`
* Add cli option to record events from a single element only
`-R,--record-element INT     Record events only for a specifc element`
* Add cli option to specify output filepath of csv or h5 files (https://github.com/hz-b/rayx/pull/366)
`-o,--output TEXT            Output path or filename`

### RAYX-UI

* Improve Wayland support on Linux (https://github.com/hz-b/rayx/pull/353)
* Add flag to run in verbose mode (`--verbose` flag) (https://github.com/hz-b/rayx/pull/351)

### Other Changes
* Improved ease of compilation using `compile.sh` script (https://github.com/hz-b/rayx/pull/385)
* Add CMake option to enable/disable OpenMP backend (https://github.com/hz-b/rayx/pull/357)
* Add CMake option to build `rayx-core` as static lib (https://github.com/hz-b/rayx/pull/343)
* Enable use of rayx as a submodule in another project (https://github.com/hz-b/rayx/pull/359)
* Add shell.nix file, for starting a nix-shell environment, containing all dependencies required to build (https://github.com/hz-b/rayx/pull/389)

### New Contributors
* @JonasTrenkler made their first contribution (https://github.com/hz-b/rayx/pull/357)

## v0.21.2 - 2024-08-28

### RAYX-CORE
* Improve tests on correctness for gratings by @fannyzotter in https://github.com/hz-b/rayx/pull/307
* Rework Refrac2D by @fannyzotter in https://github.com/hz-b/rayx/pull/308
* Exchange Vulkan GPU tracer with Alpaka (using Cuda) and enable multithreaded CPU tracing. by @ichinii in https://github.com/hz-b/rayx/pull/304
* adapt compile.sh by @ichinii in https://github.com/hz-b/rayx/pull/317
* Rework/core classes by @Atraxus in https://github.com/hz-b/rayx/pull/316
* Exchange custom math library with std math library for complex numbers and trigonometry
* Minor bug fixes

### RAYX-UI
* RAYX-UI Cleanup by @Atraxus in https://github.com/hz-b/rayx/pull/292
* RAYX-UI Optimization by @EnricoAhlers in https://github.com/hz-b/rayx/pull/305
* Rework file dialog by @Atraxus in https://github.com/hz-b/rayx/pull/290
* New: UI for beamline design by @EnricoAhlers in https://github.com/hz-b/rayx/pull/296

### New Contributors
* @ichinii made their first contribution in https://github.com/hz-b/rayx/pull/304

## v0.20.0 - 2024-05-23

### RAYX-UI
- UI restyling
- Added dockspace for more flexibility
- UI Scale slider
- Improvements for tracing with RAYX-UI
- Loading witout h5

### RAYX-CORE
- Improved flexibility for optical elements (cutout, surface, behaviour)

### Known Bugs
- RAYX-UI can crash on ubuntu when opening the file dialog
  - use -i CLI argument for now if that is the case, we are working on a fix

## v0.19.4 - 2024-03-07

- Improve robustness of rayx-ui optical element rendering
- Fixing asset distribution for rayx-ui
- Fixing script distribution for rayx

## v0.19.3 - 2024-03-02

- Fixing shader distribution with binaries again

## v0.19.2 - 2024-03-02

- Fixing shader distribution with binaries
- Fixing material data distribution with binaries
- Documentaion improvements

## v0.19.1 - 2024-02-20

- Fixing shader distribution with binaries

## v0.19.0 - 2024-02-19

- rayx-core:
  - Added optical elements
    - Paraboloid 
  - Added light sources
    - Simple Undulator
    - Pixel Source
    - Dipole Source
  - Improved code consistency for optical elements and light sources
  - Improved test suite
  - Fixes for RZP tracing
- rayx:
  - Added more options to customize the export of rays and speed up the tracing
  - Added option to choose GPU
  - Improved runtime by optimizing data handling
- rayx-ui:
  - Added orthographic camera
  - Added footprints/heatmaps/histograms for simple optical elements
  - Changed default camera position and orientation
  - Jump to light source is possible now
  - Correctly render slits
  - Fixed positioning of light sources
  - Fixed triangulation bugs
  - Fixed general rendering bugs
- General bugfixes and documentation updates

## v0.18.0 - 2023-10-05

- Addition of first prototype for RAYX-UI, which allows rendering of beamlines
- Added -s option for sequential tracing
- Added option for specific h5 format when exporting rays
- Bug fixes for the RZP (but still being worked on)
- Added additional benchmarking tools
- Exposed additional RAYX-CORE features for outside use
- Improved documentation
- Improved software testing

## v0.17.1 - 2023-05-04

- Jupyter notebook for visualizing tracing footprints
- CMake updates and fixes
- Documentation refactor and updates

## v0.17.0 - 2023-03-29

- API
  - Added PushConstant support to VulkanEngine
  - Cutouts and curvatures are now modular and any one can be added to any object
- Documentation
  - Some general documentation improvements
- Improved Windows stability
- General bufixes and improvements

## v0.16.0 - 2023-03-04

- Major shader and VULKAN reworks for:
  - More stability and readability
  - Adding Snapshot system to save all ray paths
- Plotting rework
  - Adding a new plotting system
  - Adding footprints for all objects
  - Plotting now uses python script, which can be run from command line without RAY-X
- MultiRZP script now produces correct rml files 
  - takes in file with a single RZP, number of rzps and angle
- Beamline elements:
  - Slit now has a colliding surface (infinite)
  - Lightsources now correctly apply their position and direction
- CLI
  - random seed can now be set
- Build
  - Can now be built without VULKAN
- Bugfixing and stability improvements
  - Fixed some bugs with METRIX beamline

## v0.15.7 - 2022-09-01

- Introduce SemVer
- Introduced new Testsuite, improvements include
    - performance
    - readability
    - some bug fixes
- Bugfix wiki math display
- Bugfix Metrix Beamline Tracing
- Bugfix Toroid & Ellipsoid
- Bugfix multi rzp script
- Minor code reworks

## Older versions

The versions before v0.15.7 have no release notes.
