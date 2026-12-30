# What to validate

Rules that input has to keep and nothing checks yet. For a later validation layer that throws `InvalidInputError`. Specified so far by the disabled
tests in `Intern/rayx-lib/tests/validation/InvalidInput.cpp`, and by the comments in `model_api.h`.

**Where:** on the IR, one place serves tracing and `traceBeam` alike. But lowering resolves some things for good. These have to be checked before or
while lowering, and are marked with **L**.

## Every object

- [ ] All numbers are finite. No NaN, no infinity
- [ ] `globalTransform` is a rigid motion: orthonormal, right-handed, last row (0, 0, 0, 1). `toPose` checks this already, the tracer does not
- [ ] The beamline is not empty

## Elements

- [ ] Areas: every width, height and diameter > 0
- [ ] Slope errors >= 0
- [ ] Coatings and foils: thickness >= 0
- [ ] **L** Curvatures: radii and half axes > 0, arms not 0, grazing angles in (0, pi / 2], long half axis >= short one, both arms not parallel. The IR only
  has coefficients left
- [ ] Quadrics and cubics: the front faces +y at the origin (sign of a24 and `front`), and the surface goes through the origin (a44 = 0)?
- [ ] Gratings: line density >= 0. With VLS, the density stays >= 0 within the area
- [ ] Zone plates: `imageType` is 0, 4, 5 or 12, `rzpType` 0 or 1, `derivationMethod` 0, `additionalOrder` 0 or 1, `designDiffractionOrder` not 0,
  `designWavelength` > 0
- [ ] Crystals: `dSpacing2` > 0, `unitCellVolume` > 0

## Sources

- [ ] Numbers of rays >= 0, and the sum over all sources fits into 32 bits. `TracerImpl::trace` adds them up as `int`
- [ ] Widths, standard deviations, sizes and divergences >= 0; lengths, radii and the electron energy > 0
- [ ] Energies > 0
- [ ] Lists have at least one value, `numSamples` >= 1
- [ ] Weights: as many as values, each >= 0, one > 0. If smooth, the values ascend
- [ ] **L** Distributions with the same `couplingId` have the same number of values. The IR has only the dimension left
- [ ] Dipole: `criticalEnergy` fits `electronEnergy` and `bendingRadius`. Or drop the field and derive it

## Energies and materials

- [ ] **Decided:** every energy the sources can emit lies in the range of every material, else it is an error. Outside, the index at the end of the
  table is used without a word: gold is known from 29.3 eV, and at 1.96 eV it reflects 8 % head on. The disabled tests still ask only for the mean
- [ ] **Decided:** every source counts at every material, also at one that its rays never reach. In non-sequential tracing this refuses beamlines that
  would work, a laser beside a gold mirror for example. Checking at each hit instead needs a way for the tracer to report such a ray. Later, if at all
- [ ] **Decided:** a constant refractive index is used as it is, at every energy. Its table has one entry, so a material needs a range of its own,
  apart from its table's ends. With that, a measured index can be given an optional range, too: `ConstantRefractiveIndex{n, valid = 395 to 405 eV}`
- [ ] **Most likely:** a gaussian is cut at 4.5 standard deviations, as the dipole's distributions are, in the tracer as well. It leaves out 7 rays in a
  million, and the range can be checked exactly

## Tracing

- [ ] Sequential: exactly one source, at index 0
- [ ] `objectRecordMask`: empty, or one entry per object
- [ ] `maxBatchSize` >= 1

## With posing and groups

None of these is left in the IR.

- [ ] **L** Names are unique within their group, not empty, and made of a-z, 0-9 and `_`. `add` can check it, but children can also be changed directly
- [ ] **L** `pose`, `offset` and `misalignment` are finite

## Valid, but probably not meant

Warnings rather than errors.

- [ ] Two elements closer than 1e-6 mm, a detector in the plane of a slit for example. Sequential tracing then loses rays at random, by round-off, and
  non-sequential tracing records only one of the two. More of a bug in the tracer than in the input
- [ ] Something that deflects without an `area`, in non-sequential tracing. `traceBeam` refuses it already
- [ ] A slit's opening or beamstop reaches beyond the blade
- [ ] A detector or a slit with a slope error
- [ ] A crystal far off its Bragg angle: it reflects next to nothing, and `traceBeam` does not notice
- [ ] In sequential tracing, an element that the beam misses, or one that stands in the way before its turn. `BeamPath::sequentialEnd` tells the first
