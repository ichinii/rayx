# Recipes

Short solutions to common tasks. All of them use the [setup](#setup); swap in your own beamline. The C++ code is
the body of `main`, one recipe after the setup.

| I want to | Recipe |
|---|---|
| know how much light arrives | [Transmission](#transmission) |
| know where the light is lost | [Separate the losses](#separate-the-losses) |
| see the beam and measure its size | [Image on a detector](#image-on-a-detector) |
| understand what happens to a ray | [Follow one ray](#follow-one-ray) |
| see how something depends on energy or angle | [Scan the photon energy](#scan-the-photon-energy), [Scan an angle](#scan-an-angle) |
| know the bandwidth behind an exit slit | [Scan a monochromator](#scan-a-monochromator) |
| make a small focus | [Focus with a KB pair](#focus-with-a-kb-pair) |
| know where the beam is smallest | [Find the focus](#find-the-focus) |
| trace many rays without running out of memory | [Record only what you need](#record-only-what-you-need) |
| use all cores for many small traces | [Trace in parallel](#trace-in-parallel) |
| see the effect of one change | [Compare two settings](#compare-two-settings) |
| keep a result | [Save and load](#save-and-load) |

## Setup

A point source, a gold toroid 2 m downstream and a detector perpendicular to the reflected beam. The toroid images the
source to 1 m behind itself at 2° grazing. `place` and `outgoing` are explained in [Placing objects](placement.md).

??? example "The setup: source, gold toroid, detector"

    === "Python"

        ```python
        # preview, not released yet
        import numpy as np
        import rayx

        def place(position, direction, toward, grazing):
            """a surface that the beam meets at a grazing angle, facing `toward`"""
            d = np.asarray(direction) / np.linalg.norm(direction)
            u = np.asarray(toward) - np.dot(toward, d) * d
            u /= np.linalg.norm(u)
            y = np.cos(grazing) * u - np.sin(grazing) * d
            z = np.cos(grazing) * d + np.sin(grazing) * u
            m = np.eye(4)
            m[:3, 0], m[:3, 1], m[:3, 2], m[:3, 3] = np.cross(y, z), y, z, position
            return m

        def outgoing(transform, exit_angle):
            """direction of the beam that leaves the surface at `exit_angle`"""
            y, z = transform[:3, 1], transform[:3, 2]
            return np.cos(exit_angle) * z + np.sin(exit_angle) * y

        def element(transform, area, curvature, behavior, slope_error=0.0):
            return rayx.SurfaceElement(
                globalTransform=transform,
                area=area,
                curvature=curvature,
                slopeError=rayx.SlopeError(saggitalRms=0.0, meridionalRms=slope_error),
                behavior=behavior,
            )

        def toroid(p, q, grazing):
            """images a point at distance p to a point at distance q"""
            return rayx.ToroidArms(entranceArmLength=p, exitArmLength=q, grazingAngle=grazing)

        gold = rayx.MirrorBehavior(substrate=rayx.materials.bulk.Au, coating=[])
        P, Q = 2000.0, 1000.0  # source to mirror, mirror to focus [mm]
        DESIGN = np.radians(2.0)  # the grazing angle the toroid is made for

        def make_beamline(energy=1000.0, grazing=DESIGN, slope_error=0.0, num_rays=10000):
            source = rayx.PointSource(
                globalTransform=np.eye(4),
                numRays=num_rays,
                originShiftAlongDirection=0.0,
                rayOrigin=(0.0, 0.0, 0.0),
                rayAngle=(
                    rayx.UniformDistribution(center=0.0, width=1e-3),
                    rayx.UniformDistribution(center=0.0, width=1e-3),
                ),
                rayEnergy=energy,
                polarization=(1.0, 0.0),
            )

            up = np.array([0.0, 1.0, 0.0])
            position, beam = np.array([0.0, 0.0, P]), np.array([0.0, 0.0, 1.0])
            mirror = place(position, beam, up, grazing)
            beam = outgoing(mirror, grazing)
            detector = place(position + Q * beam, beam, up, np.pi / 2)

            return rayx.Beamline(objects=[
                source,
                element(mirror, rayx.RectArea(width=50.0, height=200.0),
                        toroid(P, Q, DESIGN), gold, slope_error),
                element(detector, rayx.UnlimitedArea(),
                        rayx.FlatCurvature(), rayx.DetectorBehavior()),
            ])

        params = rayx.TraceParams(
            seed=1,
            traceMode=rayx.TraceModeSequential(),
            objectRecordMask=[],
            attrRecordMask=rayx.RayAttrMask.All,
            maxBatchSize=None,
        )
        tracer = rayx.Tracer()

        def arrived(rays, object_id):
            """the events of the rays that hit an object and go on"""
            hit = rays.event_type == rayx.EventType.HitElement
            return hit & (rays.object_id == object_id)
        ```

    === "C++"

        ```cpp
        #include <rayx/rayx.h>

        // a surface that the beam meets at a grazing angle, facing `toward`
        const auto place = [](glm::dvec3 position, glm::dvec3 direction, glm::dvec3 toward,
                              double grazing) {
            const auto d = glm::normalize(direction);
            const auto u = glm::normalize(toward - glm::dot(toward, d) * d);
            const auto y = std::cos(grazing) * u - std::sin(grazing) * d;
            const auto z = std::cos(grazing) * d + std::sin(grazing) * u;
            return glm::dmat4(glm::dvec4(glm::cross(y, z), 0), glm::dvec4(y, 0),
                              glm::dvec4(z, 0), glm::dvec4(position, 1));
        };

        // direction of the beam that leaves the surface at `exitAngle`
        const auto outgoing = [](const glm::dmat4& transform, double exitAngle) {
            const auto y = glm::dvec3(transform[1]), z = glm::dvec3(transform[2]);
            return std::cos(exitAngle) * z + std::sin(exitAngle) * y;
        };

        const auto element = [](glm::dmat4 transform, rayx::Area area,
                                rayx::Curvature curvature, rayx::Behavior behavior,
                                double slopeError = 0.0) {
            return rayx::SurfaceElement{
                .globalTransform = transform,
                .area            = area,
                .curvature       = curvature,
                .slopeError      = {.saggitalRms = 0.0, .meridionalRms = slopeError},
                .behavior        = behavior,
            };
        };

        // images a point at distance p to a point at distance q
        const auto toroid = [](rayx::ArmLength p, rayx::ArmLength q, double grazing) {
            return rayx::ToroidArms{
                .entranceArmLength = p, .exitArmLength = q, .grazingAngle = grazing};
        };

        const auto gold =
            rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}};
        constexpr double DEG = std::numbers::pi / 180;
        // source to mirror, mirror to focus [mm]
        constexpr double P = 2000.0, Q = 1000.0;
        // the grazing angle the toroid is made for
        constexpr double DESIGN = 2.0 * DEG;

        struct Setup {
            double energy = 1000.0, grazing = DESIGN, slopeError = 0.0;
            int numRays = 10000;
        };

        const auto makeBeamline = [&](const Setup& setup) {
            const auto source = rayx::PointSource{
                .globalTransform           = glm::dmat4(1.0),
                .numRays                   = setup.numRays,
                .originShiftAlongDirection = 0.0,
                .rayOrigin                 = {0.0, 0.0, 0.0},
                .rayAngle     = {rayx::UniformDistribution{.center = 0.0, .width = 1e-3},
                                 rayx::UniformDistribution{.center = 0.0, .width = 1e-3}},
                .rayEnergy    = setup.energy,
                .polarization = {1.0, 0.0},
            };

            const auto up       = glm::dvec3(0, 1, 0);
            const auto position = glm::dvec3(0, 0, P);
            const auto mirror   = place(position, {0, 0, 1}, up, setup.grazing);
            const auto beam     = outgoing(mirror, setup.grazing);
            const auto detector = place(position + Q * beam, beam, up, 90 * DEG);

            return rayx::Beamline{{
                source,
                element(mirror, rayx::RectArea{.width = 50.0, .height = 200.0},
                        toroid(P, Q, DESIGN), gold, setup.slopeError),
                element(detector, rayx::UnlimitedArea{}, rayx::FlatCurvature{},
                        rayx::DetectorBehavior{}),
            }};
        };

        const auto params = rayx::TraceParams{
            .seed             = 1,
            .traceMode        = rayx::TraceModeSequential{},
            .objectRecordMask = {},
            .attrRecordMask   = rayx::RayAttrMask::All,
            .maxBatchSize     = std::nullopt,
        };
        auto tracer = rayx::Tracer();

        // whether event i is a ray that hits an object and goes on
        const auto arrived = [](const rayx::Rays& rays, int i, int objectId) {
            return rays.objectId[i] == objectId &&
                   rays.eventType[i] == rayx::EventType::HitElement;
        };
        ```

## Transmission

The part of the emitted intensity that arrives at an object: the mean of $I / I_0$ over all emitted rays, see
[Intensity](results.md#intensity). The recipes below use both functions.

=== "Python"

    ```python
    # preview, not released yet
    def weights(rays):
        """I / I0 of every event, I0 being the intensity the ray was emitted with"""
        field = np.array([rays.electric_field_x, rays.electric_field_y, rays.electric_field_z])
        intensity = np.sum(abs(field) ** 2, axis=0)
        emitted = rays.event_type == rayx.EventType.Emitted
        intensity0 = np.zeros(rays.path_id.max() + 1)
        intensity0[rays.path_id[emitted]] = intensity[emitted]
        return intensity / intensity0[rays.path_id]

    def transmission(rays, object_id):
        num_emitted = np.sum(rays.event_type == rayx.EventType.Emitted)
        return weights(rays)[arrived(rays, object_id)].sum() / num_emitted

    rays = tracer.trace(make_beamline(), params)
    print(f"{transmission(rays, 2):.3f}")
    ```

=== "C++"

    ```cpp
    // I / I0 of every event, I0 being the intensity the ray was emitted with
    const auto weights = [](const rayx::Rays& rays) {
        auto result     = std::vector<double>(rays.size());
        auto intensity0 = std::vector<double>(rays.size());  // by path_id
        for (int i = 0; i < rays.size(); ++i) {
            result[i] = std::norm(rays.electricFieldX[i]) + std::norm(rays.electricFieldY[i]) +
                        std::norm(rays.electricFieldZ[i]);
            if (rays.eventType[i] == rayx::EventType::Emitted)
                intensity0[rays.pathId[i]] = result[i];
        }
        for (int i = 0; i < rays.size(); ++i) result[i] /= intensity0[rays.pathId[i]];
        return result;
    };

    const auto transmission = [&](const rayx::Rays& rays, int objectId) {
        const auto weight = weights(rays);
        double sum = 0, numEmitted = 0;
        for (int i = 0; i < rays.size(); ++i) {
            if (rays.eventType[i] == rayx::EventType::Emitted) numEmitted += 1;
            if (arrived(rays, i, objectId)) sum += weight[i];
        }
        return sum / numEmitted;
    };

    const auto rays = tracer.trace(makeBeamline({}), params);
    std::printf("%.3f\n", transmission(rays, 2));
    ```

This prints 0.591. The source must be [recorded](tracing.md#what-is-recorded). In non-sequential tracing a ray that hits
the object several times counts each time.

## Separate the losses

Light is lost beside the mirrors and in them. Trace a second time with [ideal mirrors](../elements/mirrors.md#ideal), which reflect
everything: what is still lost missed a mirror or was stopped by a slit. Here the toroid is hit at 0.5°, where the beam is longer than the mirror.

=== "Python"

    ```python
    # preview, not released yet
    import copy

    def with_ideal_mirrors(beamline):
        beamline = copy.deepcopy(beamline)
        for item in beamline.objects:
            if isinstance(getattr(item, "behavior", None), rayx.MirrorBehavior):
                item.behavior = rayx.MirrorBehavior(
                    substrate=rayx.materials.IdealConductor, coating=[])
        return beamline

    beamline = make_beamline(grazing=np.radians(0.5))
    total = transmission(tracer.trace(beamline, params), 2)
    geometry = transmission(tracer.trace(with_ideal_mirrors(beamline), params), 2)
    print(f"{total:.3f} = {geometry:.3f} geometry x {total / geometry:.3f} reflectivity")
    ```

=== "C++"

    ```cpp
    const auto withIdealMirrors = [](rayx::Beamline beamline) {
        for (auto& object : beamline.objects) {
            auto* item = std::get_if<rayx::SurfaceElement>(&object);
            if (item && std::holds_alternative<rayx::MirrorBehavior>(item->behavior))
                item->behavior = rayx::MirrorBehavior{
                    .substrate = rayx::materials::IdealConductor, .coating = {}};
        }
        return beamline;
    };

    const auto beamline   = makeBeamline({.grazing = 0.5 * DEG});
    const double total    = transmission(tracer.trace(beamline, params), 2);
    const double geometry = transmission(tracer.trace(withIdealMirrors(beamline), params), 2);
    std::printf("%.3f = %.3f geometry x %.3f reflectivity\n",
                total, geometry, total / geometry);
    ```

This prints 0.772 = 0.868 geometry × 0.889 reflectivity. For [foils](../elements/foils.md), use `materials.Vacuum` in the same way.

## Image on a detector

The image is in the detector's local x and z, y is 0 for every hit.

=== "Python"

    ```python
    # preview, not released yet
    import matplotlib.pyplot as plt

    rays = tracer.trace(make_beamline(num_rays=100000), params)
    at = arrived(rays, 2)
    x, z, weight = rays.position_x[at], rays.position_z[at], weights(rays)[at]

    def rms(values):
        mean = np.average(values, weights=weight)
        return np.sqrt(np.average((values - mean) ** 2, weights=weight))

    print(f"{rms(x) * 1e3:.1f} um x {rms(z) * 1e3:.1f} um rms")

    plt.hist2d(x, z, bins=100, weights=weight)
    plt.xlabel("x [mm]")
    plt.ylabel("z [mm]")
    plt.show()
    ```

=== "C++"

    ```cpp
    const auto rays   = tracer.trace(makeBeamline({.numRays = 100000}), params);
    const auto weight = weights(rays);

    const auto rms = [&](const std::vector<double>& position) {
        double n = 0, sum = 0, sum2 = 0;
        for (int i = 0; i < rays.size(); ++i) {
            if (!arrived(rays, i, 2)) continue;
            n += weight[i];
            sum += weight[i] * position[i];
            sum2 += weight[i] * position[i] * position[i];
        }
        return std::sqrt(sum2 / n - sum * sum / n / n);
    };
    std::printf("%.1f um x %.1f um rms\n",
                rms(rays.positionX) * 1e3, rms(rays.positionZ) * 1e3);

    // 100 x 100 bins from -0.05 mm to 0.05 mm
    auto image = std::vector<double>(100 * 100);
    for (int i = 0; i < rays.size(); ++i) {
        if (!arrived(rays, i, 2)) continue;
        const int x = static_cast<int>(std::floor((rays.positionX[i] + 0.05) / 0.001));
        const int z = static_cast<int>(std::floor((rays.positionZ[i] + 0.05) / 0.001));
        if (x >= 0 && x < 100 && z >= 0 && z < 100) image[z * 100 + x] += weight[i];
    }
    ```

This prints 3.6 µm × 5.1 µm. For a Gaussian beam, the fwhm is 2.355 × rms.

!!! note "The beam in front of a slit"
    A slit records the rays it lets through as `HitElement` and those it stops as `Absorbed`, both where they meet its
    plane. For the size of the beam that arrives, take both: `rays.object_id == slit`.

## Follow one ray

The rows of a ray are [not next to each other](results.md#order-of-the-rows). Select them by `path_id` and sort them.

=== "Python"

    ```python
    # preview, not released yet
    rays = tracer.trace(make_beamline(), params)
    path = np.flatnonzero(rays.path_id == 7)
    for i in path[np.argsort(rays.path_event_id[path])]:
        print(rays.object_id[i], rays.event_type[i], f"{rays.optical_path_length[i]:.1f} mm")
    ```

=== "C++"

    ```cpp
    const auto rays = tracer.trace(makeBeamline({}), params);
    auto path       = std::vector<int>();
    for (int i = 0; i < rays.size(); ++i)
        if (rays.pathId[i] == 7) path.push_back(i);
    std::ranges::sort(path, {}, [&](int i) { return rays.pathEventId[i]; });

    for (const int i : path)
        std::cout << rays.objectId[i] << " " << rays.eventType[i] << " "
                  << rays.opticalPathLength[i] << " mm\n";
    ```

## Scan the photon energy

One trace per energy. With the same seed every trace uses the same rays, so the curve has no noise between its points.

=== "Python"

    ```python
    # preview, not released yet
    for energy in np.arange(500.0, 3001.0, 500.0):
        rays = tracer.trace(make_beamline(energy=energy), params)
        print(f"{energy:.0f} eV: {transmission(rays, 2):.3f}")
    ```

=== "C++"

    ```cpp
    for (double energy = 500; energy <= 3000; energy += 500) {
        const auto rays = tracer.trace(makeBeamline({.energy = energy}), params);
        std::printf("%.0f eV: %.3f\n", energy, transmission(rays, 2));
    }
    ```

This prints 0.626 at 500 eV, 0.591 at 1 keV and 0.027 at 3 keV.

Each energy must lie within the [tables of the materials](materials.md#energy-range). To trace all energies at once, give a
[`ProductSource`](../sources/point-and-product-source.md#productsource) a list of them and group the result by the column
`energy`.

## Scan an angle

Turning a mirror by an angle turns the reflected beam by twice as much. Everything behind the mirror has to follow, so
compute its placement from the angle, as `make_beamline` does.

=== "Python"

    ```python
    # preview, not released yet
    for degrees in (1.0, 2.0, 3.0, 4.0):
        rays = tracer.trace(make_beamline(grazing=np.radians(degrees)), params)
        print(f"{degrees:.0f} deg: {transmission(rays, 2):.3f}")
    ```

=== "C++"

    ```cpp
    for (const double degrees : {1.0, 2.0, 3.0, 4.0}) {
        const auto rays = tracer.trace(makeBeamline({.grazing = degrees * DEG}), params);
        std::printf("%.0f deg: %.3f\n", degrees, transmission(rays, 2));
    }
    ```

This prints 0.789, 0.591, 0.373 and 0.146. Off its design angle of 2° the toroid still reflects, but
[no longer focuses](#find-the-focus) at the same place.

## Scan a monochromator

A plane grating between two toroids: the first makes the beam parallel, the second focuses it onto the exit slit. The
grating turns the beam by a fixed angle $D$, so for each energy only the grating turns, by the angles from
[Gratings](../elements/gratings.md). Emit a band of energies around the set one. One trace then gives the whole bandpass.

![transmission against the photon energy around 400 eV, for exit slits of 20 and 100 micrometres](../res/guide/recipes-monochromator-light.svg#only-light)
![transmission against the photon energy around 400 eV, for exit slits of 20 and 100 micrometres](../res/guide/recipes-monochromator-dark.svg#only-dark)
/// caption
Traced with this recipe, set to 400 eV
///

??? example "The whole program"

    === "Python"

        ```python
        # preview, not released yet
        ARM, LINES, ANGLE = 4000.0, 1200.0, np.radians(2.0)  # [mm], [1/mm], on the mirrors
        D = np.radians(8.0)

        def make_monochromator(energy, slit, num_rays=200000):
            source = rayx.PointSource(
                globalTransform=np.eye(4),
                numRays=num_rays,
                originShiftAlongDirection=0.0,
                rayOrigin=(
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=0.02),
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=0.01),
                    0.0,
                ),
                rayAngle=(
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=1e-4),
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=1e-4),
                ),
                rayEnergy=rayx.UniformDistribution(center=energy, width=2.5e-3 * energy),
                polarization=(1.0, 0.0),
            )

            half = np.arcsin(1.23984e-3 / energy * LINES / (2 * np.sin(D / 2)))
            alpha, beta = D / 2 - half, D / 2 + half
            side, up = np.array([1.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0])
            parallel = toroid(ARM, rayx.Parallel(), ANGLE)  # the same radii for both

            position, beam = np.array([0.0, 0.0, ARM]), np.array([0.0, 0.0, 1.0])
            mirror1 = place(position, beam, side, ANGLE)
            beam = outgoing(mirror1, ANGLE)
            position = position + 1000.0 * beam
            grating = place(position, beam, up, alpha)
            beam = outgoing(grating, beta)
            position = position + 1000.0 * beam
            mirror2 = place(position, beam, -side, ANGLE)
            beam = outgoing(mirror2, ANGLE)
            exit_slit = place(position + ARM * beam, beam, up, np.pi / 2)

            area = rayx.RectArea(width=50.0, height=400.0)
            return rayx.Beamline(objects=[
                source,
                element(mirror1, area, parallel, gold),
                element(grating, area, rayx.FlatCurvature(), rayx.GratingBehavior(
                    diffractionOrder=1, lineDensity=LINES, vls=[0.0] * 6)),
                element(mirror2, area, parallel, gold),
                element(exit_slit, rayx.UnlimitedArea(), rayx.FlatCurvature(), rayx.SlitBehavior(
                    slitArea=rayx.RectArea(width=2.0, height=slit), beamstopArea=None)),
            ])

        for energy in (250.0, 400.0, 600.0, 800.0):
            rays = tracer.trace(make_monochromator(energy, slit=0.05), params)
            emitted, passed = rays.event_type == rayx.EventType.Emitted, arrived(rays, 4)
            numbers, edges = np.histogram(rays.energy[emitted], bins=100)
            bandpass = np.histogram(rays.energy[passed], edges, weights=weights(rays)[passed])[0]
            bandpass /= numbers
            fwhm = np.sum(bandpass > bandpass.max() / 2) * (edges[1] - edges[0])
            print(f"{energy:.0f} eV: {bandpass.max():.2f}, fwhm {fwhm:.2f} eV")
        ```

    === "C++"

        ```cpp
        // [mm], [1/mm], grazing angle on the mirrors, deflection by the grating
        constexpr double ARM = 4000.0, LINES = 1200.0, ANGLE = 2.0 * DEG, D = 8.0 * DEG;

        const auto makeMonochromator = [&](double energy, double slit, int numRays = 200000) {
            const auto normal = [](double sigma) {
                return rayx::GaussianDistribution{.mean = 0.0, .standardDeviation = sigma};
            };
            const auto source = rayx::PointSource{
                .globalTransform           = glm::dmat4(1.0),
                .numRays                   = numRays,
                .originShiftAlongDirection = 0.0,
                .rayOrigin                 = {normal(0.02), normal(0.01), 0.0},
                .rayAngle                  = {normal(1e-4), normal(1e-4)},
                .rayEnergy    = rayx::UniformDistribution{.center = energy,
                                                          .width  = 2.5e-3 * energy},
                .polarization = {1.0, 0.0},
            };

            const double half  = std::asin(1.23984e-3 / energy * LINES / (2 * std::sin(D / 2)));
            const double alpha = D / 2 - half, beta = D / 2 + half;
            const auto side = glm::dvec3(1, 0, 0), up = glm::dvec3(0, 1, 0);
            const auto parallel = toroid(ARM, rayx::Parallel{}, ANGLE);  // the same radii for both

            auto position = glm::dvec3(0, 0, ARM), beam = glm::dvec3(0, 0, 1);
            const auto mirror1 = place(position, beam, side, ANGLE);
            beam               = outgoing(mirror1, ANGLE);
            position += 1000.0 * beam;
            const auto grating = place(position, beam, up, alpha);
            beam               = outgoing(grating, beta);
            position += 1000.0 * beam;
            const auto mirror2 = place(position, beam, -side, ANGLE);
            beam               = outgoing(mirror2, ANGLE);
            const auto exitSlit = place(position + ARM * beam, beam, up, 90 * DEG);

            const auto area = rayx::RectArea{.width = 50.0, .height = 400.0};
            return rayx::Beamline{{
                source,
                element(mirror1, area, parallel, gold),
                element(grating, area, rayx::FlatCurvature{},
                        rayx::GratingBehavior{
                            .diffractionOrder = 1, .lineDensity = LINES, .vls = {}}),
                element(mirror2, area, parallel, gold),
                element(exitSlit, rayx::UnlimitedArea{}, rayx::FlatCurvature{},
                        rayx::SlitBehavior{
                            .slitArea     = rayx::RectArea{.width = 2.0, .height = slit},
                            .beamstopArea = std::nullopt}),
            }};
        };

        for (const double energy : {250.0, 400.0, 600.0, 800.0}) {
            const auto rays    = tracer.trace(makeMonochromator(energy, 0.05), params);
            const auto weight  = weights(rays);
            const double width = 2.5e-3 * energy;

            auto numbers = std::vector<double>(100), bandpass = std::vector<double>(100);
            for (int i = 0; i < rays.size(); ++i) {
                const double t = (rays.energy[i] - energy) / width + 0.5;
                const int bin  = std::clamp(static_cast<int>(t * 100), 0, 99);
                if (rays.eventType[i] == rayx::EventType::Emitted) numbers[bin] += 1;
                if (arrived(rays, i, 4)) bandpass[bin] += weight[i];
            }
            for (int bin = 0; bin < 100; ++bin) bandpass[bin] /= numbers[bin];
            const double peak = std::ranges::max(bandpass);
            const double fwhm = width / 100 *
                std::ranges::count_if(bandpass, [&](double value) { return value > peak / 2; });
            std::printf("%.0f eV: %.2f, fwhm %.2f eV\n", energy, peak, fwhm);
        }
        ```

With the slit of 50 µm this gives:

| Set to | Transmission | Bandwidth, fwhm | $E / \Delta E$ |
|---|---|---|---|
| 250 eV | 44 % | 0.06 eV | 4200 |
| 400 eV | 40 % | 0.13 eV | 3100 |
| 600 eV | 37 % | 0.27 eV | 2300 |
| 800 eV | 35 % | 0.44 eV | 1800 |

A slit of width $w$ at the distance $q$ from the last mirror lets through
$\Delta E = E\, w \sin\beta \,/\, (q\, \lambda N)$, until the image of the source is wider than the slit.

- The transmission is that of the two mirrors. Gratings have [no efficiency](../elements/gratings.md#limitations) in RAYX.
- In a beam that is not parallel, a flat grating moves the focus, by a different distance for each energy.

## Focus with a KB pair

Two mirrors, each bent along the beam only: the first focuses vertically, the second horizontally. This is the usual way to a small
focus.

![rays from a source, focused along y by a first mirror and along x by a second one, meet in one point](../res/guide/recipes-kb-light.svg#only-light)
![rays from a source, focused along y by a first mirror and along x by a second one, meet in one point](../res/guide/recipes-kb-dark.svg#only-dark)
/// caption
Traced, with steep angles to show the principle
///

Each mirror has [arms](../elements/curvatures.md#arms) of its own: from the source to itself, and from itself to the common focus.

??? example "The whole program"

    === "Python"

        ```python
        # preview, not released yet
        # source to first mirror, to second mirror, to focus [mm]
        ENTRANCE, GAP, EXIT = 20000.0, 300.0, 500.0
        KB_ANGLE = 0.02

        def elliptic(p, q):
            return rayx.EllipticCylinderArms(
                entranceArmLength=p, exitArmLength=q, grazingAngle=KB_ANGLE)

        def circular(p, q):
            return rayx.CylinderArms(
                direction=rayx.CylinderDirection.Meridional,
                entranceArmLength=p, exitArmLength=q, grazingAngle=KB_ANGLE)

        def make_kb_pair(profile):
            source = rayx.PointSource(
                globalTransform=np.eye(4),
                numRays=100000,
                originShiftAlongDirection=0.0,
                # 50 um x 10 um, 20 urad, standard deviations
                rayOrigin=(
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=0.05),
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=0.01),
                    0.0,
                ),
                rayAngle=(
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=2e-5),
                    rayx.GaussianDistribution(mean=0.0, standardDeviation=2e-5),
                ),
                rayEnergy=1000.0,
                polarization=(1.0, 0.0),
            )

            up, side = np.array([0.0, 1.0, 0.0]), np.array([-1.0, 0.0, 0.0])
            position, beam = np.array([0.0, 0.0, ENTRANCE]), np.array([0.0, 0.0, 1.0])
            first = place(position, beam, up, KB_ANGLE)
            beam = outgoing(first, KB_ANGLE)
            position = position + GAP * beam
            second = place(position, beam, side, KB_ANGLE)
            beam = outgoing(second, KB_ANGLE)
            detector = place(position + EXIT * beam, beam, up, np.pi / 2)

            area = rayx.RectArea(width=50.0, height=200.0)
            return rayx.Beamline(objects=[
                source,
                element(first, area, profile(ENTRANCE, GAP + EXIT), gold),
                element(second, area, profile(ENTRANCE + GAP, EXIT), gold),
                element(detector, rayx.UnlimitedArea(),
                        rayx.FlatCurvature(), rayx.DetectorBehavior()),
            ])

        for profile in (elliptic, circular):
            rays = tracer.trace(make_kb_pair(profile), params)
            at = arrived(rays, 3)
            x, z = rays.position_x[at].std(), rays.position_z[at].std()
            print(f"{x * 1e3:.2f} um x {z * 1e3:.2f} um rms")
        ```

    === "C++"

        ```cpp
        // source to first mirror, to second mirror, to focus [mm]
        constexpr double ENTRANCE = 20000.0, GAP = 300.0, EXIT = 500.0;
        constexpr double KB_ANGLE = 0.02;

        const auto elliptic = [](double p, double q) -> rayx::Curvature {
            return rayx::EllipticCylinderArms{
                .entranceArmLength = p, .exitArmLength = q, .grazingAngle = KB_ANGLE};
        };
        const auto circular = [](double p, double q) -> rayx::Curvature {
            return rayx::CylinderArms{.direction         = rayx::CylinderDirection::Meridional,
                                      .entranceArmLength = p,
                                      .exitArmLength     = q,
                                      .grazingAngle      = KB_ANGLE};
        };

        const auto makeKbPair = [&](const auto& profile) {
            const auto normal = [](double sigma) {
                return rayx::GaussianDistribution{.mean = 0.0, .standardDeviation = sigma};
            };
            const auto source = rayx::PointSource{
                .globalTransform           = glm::dmat4(1.0),
                .numRays                   = 100000,
                .originShiftAlongDirection = 0.0,
                // 50 um x 10 um, 20 urad, standard deviations
                .rayOrigin    = {normal(0.05), normal(0.01), 0.0},
                .rayAngle     = {normal(2e-5), normal(2e-5)},
                .rayEnergy    = 1000.0,
                .polarization = {1.0, 0.0},
            };

            const auto up = glm::dvec3(0, 1, 0), side = glm::dvec3(-1, 0, 0);
            auto position = glm::dvec3(0, 0, ENTRANCE), beam = glm::dvec3(0, 0, 1);
            const auto first = place(position, beam, up, KB_ANGLE);
            beam             = outgoing(first, KB_ANGLE);
            position += GAP * beam;
            const auto second   = place(position, beam, side, KB_ANGLE);
            beam                = outgoing(second, KB_ANGLE);
            const auto detector = place(position + EXIT * beam, beam, up, 90 * DEG);

            const auto area = rayx::RectArea{.width = 50.0, .height = 200.0};
            return rayx::Beamline{{
                source,
                element(first, area, profile(ENTRANCE, GAP + EXIT), gold),
                element(second, area, profile(ENTRANCE + GAP, EXIT), gold),
                element(detector, rayx::UnlimitedArea{}, rayx::FlatCurvature{},
                        rayx::DetectorBehavior{}),
            }};
        };

        const auto printSpot = [&](const rayx::Beamline& beamline) {
            const auto rays = tracer.trace(beamline, params);
            const auto rms  = [&](const std::vector<double>& position) {
                double n = 0, sum = 0, sum2 = 0;
                for (int i = 0; i < rays.size(); ++i) {
                    if (!arrived(rays, i, 3)) continue;
                    n += 1, sum += position[i], sum2 += position[i] * position[i];
                }
                return std::sqrt(sum2 / n - sum * sum / n / n);
            };
            std::printf("%.2f um x %.2f um rms\n",
                        rms(rays.positionX) * 1e3, rms(rays.positionZ) * 1e3);
        };
        printSpot(makeKbPair(elliptic));
        printSpot(makeKbPair(circular));
        ```

For a source of 50 µm × 10 µm, with elliptic mirrors and with circular ones of the same arms:

| Profile | Spot, x × z, rms |
|---|---|
| elliptic | 1.23 µm × 0.40 µm |
| circular | 17.9 µm × 10.6 µm |

The ellipse images without aberrations: its spot is the source, 50 µm × 10 µm, divided by the ratio of the arms, 40.6 and 25. Such a
spot is worth [comparing with the diffraction limit](#is-the-spot-real), here 0.12 µm × 0.20 µm.

## Find the focus

Trace to one detector and move the rays along their directions. At the distance $d$ behind the detector a ray is at $x + d\,s$ with
its slope $s$, so the spot is smallest at $d = -\operatorname{cov}(x, s) / \operatorname{var}(s)$. This holds as long as no other
element is in between. The rays reach the detector along its local −y.

=== "Python"

    ```python
    # preview, not released yet
    rays = tracer.trace(make_beamline(grazing=np.radians(2.1), num_rays=100000), params)
    at = arrived(rays, 2)

    for axis, position, direction in (
        ("x", rays.position_x, rays.direction_x),
        ("z", rays.position_z, rays.direction_z),
    ):
        x, slope = position[at], direction[at] / -rays.direction_y[at]
        distance = -np.cov(x, slope)[0, 1] / np.var(slope)  # behind the detector [mm]
        rms = np.std(x + distance * slope)
        print(f"focus in {axis}: {Q + distance:.0f} mm, {rms * 1e3:.1f} um rms")
    ```

=== "C++"

    ```cpp
    const auto rays = tracer.trace(
        makeBeamline({.grazing = 2.1 * DEG, .numRays = 100000}), params);

    const auto printFocus = [&](const char* axis, const std::vector<double>& position,
                                const std::vector<double>& direction) {
        double n = 0, x = 0, s = 0, xx = 0, xs = 0, ss = 0;  // sums over the rays
        for (int i = 0; i < rays.size(); ++i) {
            if (!arrived(rays, i, 2)) continue;
            const double slope = direction[i] / -rays.directionY[i];
            n += 1, x += position[i], s += slope;
            xx += position[i] * position[i], xs += position[i] * slope, ss += slope * slope;
        }
        const double cov = xs / n - x / n * s / n, var = ss / n - s / n * s / n;
        const double distance = -cov / var;  // behind the detector [mm]
        const double rms = std::sqrt(xx / n - x / n * x / n - cov * cov / var);
        std::printf("focus in %s: %.0f mm, %.1f um rms\n", axis, Q + distance, rms * 1e3);
    };
    printFocus("x", rays.positionX, rays.directionX);
    printFocus("z", rays.positionZ, rays.directionZ);
    ```

![spot size against distance: at 2.1 degrees the focus in x is at 930 mm and the focus in z at 1080 mm, at the design angle both are at 1000 mm](../res/guide/recipes-focus-light.svg#only-light)
![spot size against distance: at 2.1 degrees the focus in x is at 930 mm and the focus in z at 1080 mm, at the design angle both are at 1000 mm](../res/guide/recipes-focus-dark.svg#only-dark)
/// caption
Traced: the toroid turned 0.1° off its design angle has two separate foci
///

### Is the spot real?

RAYX has [no diffraction](../limitations.md) at mirrors, so a traced spot can be smaller than physics allows. Compare it
with the smallest possible one:

| The beam | Compare | With |
|---|---|---|
| is Gaussian, nothing cuts it | rms | $\lambda / (4 \pi \sigma')$, $\sigma'$ the rms divergence at the focus |
| is cut by a rectangular edge or a mirror's end | fwhm | $0.89\, \lambda\, f / a$, $a$ the width of the cut beam, $f$ its distance from the focus |

A traced spot well above the limit is real, one well below it is not: take the limit instead. In between, add both in quadrature.
For a mirror, $a$ is its length times sin θ, if the beam is larger than that. A Gaussian's fwhm is 2.35 times its rms. $\sigma'$ is the standard deviation
of `direction_x` or `direction_z` at a detector perpendicular to the beam. Here it is about 0.6 mrad, and the limit at
1 keV is 0.2 µm: the traced 5 µm come from the toroid's aberrations.

## Record only what you need

For large runs, record the last object and the attributes you use, split the run into several traces with different
seeds, and add up the images. A slit also records the rays it absorbs, so keep `event_type` if the last object is one.

=== "Python"

    ```python
    # preview, not released yet
    lean = rayx.TraceParams(
        seed=0,
        traceMode=rayx.TraceModeSequential(),
        # one entry per object: only the detector
        objectRecordMask=[False, False, True],
        attrRecordMask=rayx.RayAttrMask.PositionX | rayx.RayAttrMask.PositionZ,
        maxBatchSize=None,
    )

    beamline = make_beamline(num_rays=100000)
    edges = np.linspace(-0.1, 0.1, 101)  # [mm]
    image = np.zeros((100, 100))
    for seed in range(1, 6):
        lean.seed = seed
        rays = tracer.trace(beamline, lean)
        image += np.histogram2d(rays.position_x, rays.position_z, bins=(edges, edges))[0]
    print(f"{image.sum():.0f} rays, 16 bytes each instead of 432")
    ```

=== "C++"

    ```cpp
    auto lean             = params;
    // one entry per object: only the detector
    lean.objectRecordMask = {false, false, true};
    lean.attrRecordMask   = rayx::RayAttrMask::PositionX | rayx::RayAttrMask::PositionZ;

    const auto beamline = makeBeamline({.numRays = 100000});
    auto image          = std::vector<double>(100 * 100);  // from -0.1 mm to 0.1 mm
    int inside          = 0;
    for (lean.seed = 1; lean.seed <= 5; ++lean.seed) {
        const auto rays = tracer.trace(beamline, lean);
        for (int i = 0; i < rays.size(); ++i) {
            const int x = static_cast<int>(std::floor((rays.positionX[i] + 0.1) / 0.002));
            const int z = static_cast<int>(std::floor((rays.positionZ[i] + 0.1) / 0.002));
            if (x >= 0 && x < 100 && z >= 0 && z < 100) image[z * 100 + x] += 1, ++inside;
        }
    }
    std::printf("%d rays, 16 bytes each instead of 432\n", inside);
    ```

[What is recorded](tracing.md#what-is-recorded) has the rules of both masks.

## Trace in parallel

A single trace already uses all cores or the GPU. Many small traces run faster side by side: one `Tracer` per thread or
process, each on the serial CPU device. A `Tracer` must not be shared between threads.

=== "Python"

    ```python
    # preview, not released yet
    from concurrent.futures import ProcessPoolExecutor

    def trace_energy(energy):
        tracer = rayx.Tracer(rayx.DeviceConfig(rayx.DeviceType.CpuSerial))
        return transmission(tracer.trace(make_beamline(energy=energy), params), 2)

    if __name__ == "__main__":
        energies = np.arange(500.0, 3001.0, 500.0)
        with ProcessPoolExecutor() as pool:
            print(list(pool.map(trace_energy, energies)))
    ```

=== "C++"

    ```cpp
    #include <future>

    auto results = std::vector<std::future<double>>();
    for (double energy = 500; energy <= 3000; energy += 500)
        results.push_back(std::async(std::launch::async, [&, energy] {
            auto tracer = rayx::Tracer(rayx::DeviceConfig(rayx::DeviceType::CpuSerial));
            return transmission(tracer.trace(makeBeamline({.energy = energy}), params), 2);
        }));
    for (auto& result : results) std::printf("%.3f\n", result.get());
    ```

## Compare two settings

Trace both with the same seed and the same number of rays. `path_id` then means the same emitted ray in both results, and
you can compare ray by ray, here with and without a slope error of 1 arcsec.

=== "Python"

    ```python
    # preview, not released yet
    def hits(slope_error):
        rays = tracer.trace(make_beamline(slope_error=slope_error), params)
        at = arrived(rays, 2)
        return rays.path_id[at], rays.position_z[at]

    (id_a, z_a), (id_b, z_b) = hits(0.0), hits(1.0)
    # the rays that arrive in both
    _, a, b = np.intersect1d(id_a, id_b, return_indices=True)
    print(f"{len(a)} rays shift by {np.std(z_b[b] - z_a[a]):.4f} mm rms")
    ```

=== "C++"

    ```cpp
    // z at the detector by path_id, nan for a ray that does not arrive
    const auto hits = [&](double slopeError) {
        const auto rays = tracer.trace(makeBeamline({.slopeError = slopeError}), params);
        auto z          = std::vector<double>(10000, std::nan(""));
        for (int i = 0; i < rays.size(); ++i)
            if (arrived(rays, i, 2)) z[rays.pathId[i]] = rays.positionZ[i];
        return z;
    };

    const auto a = hits(0.0), b = hits(1.0);
    double n = 0, sum = 0, sum2 = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        const double shift = b[i] - a[i];
        if (std::isnan(shift)) continue;  // did not arrive in both
        n += 1, sum += shift, sum2 += shift * shift;
    }
    std::printf("%.0f rays shift by %.4f mm rms\n", n, std::sqrt(sum2 / n - sum * sum / n / n));
    ```

This prints 0.0097 mm, as expected: 1 arcsec turns the reflected ray by 2 arcsec, over 1 m.

## Save and load

Both formats keep every digit. A csv takes about 450 bytes per event, an hdf5 file 144, but hdf5 is only available if
RAYX is [built with it](../installation.md#requirements). [Results](results.md#csv) describes the files.

=== "Python"

    ```python
    # preview, not released yet
    rays = tracer.trace(make_beamline(num_rays=100), params)

    rayx.write_csv("rays.csv", rays)
    rays = rayx.read_csv("rays.csv")

    # names of the objects in the order of the beamline, and the attributes to write
    rayx.write_h5("rays.h5", ["source", "mirror", "detector"], rays, rays.attr_mask())
    ```

=== "C++"

    ```cpp
    const auto rays = tracer.trace(makeBeamline({.numRays = 100}), params);

    rayx::writeCsv("rays.csv", rays);
    const auto loaded = rayx::readCsv("rays.csv");
    std::printf("%d events\n", loaded.size());

    #ifdef RAYX_H5_ENABLED
    // names of the objects in the order of the beamline, and the attributes to write
    rayx::writeH5("rays.h5", {"source", "mirror", "detector"}, rays, rays.attrMask());

    auto fromH5 = rayx::Rays();
    rayx::readH5Rays("rays.h5", fromH5);
    #endif
    ```
