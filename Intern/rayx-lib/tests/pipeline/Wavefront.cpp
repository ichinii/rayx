/**
 *  @file
 *  @brief The wavefront form of tracing against the megakernel.
 *
 *  Both state the same physics, one bounce of all rays at a time or one ray at a time. The megakernel is the plain form
 *  of it: one loop over the hits of a ray. So the two must record the same events for every beamline, in both trace
 *  modes. The other tests trace with the wavefront only; these are the ones that hold it against the megakernel.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "pipeline/PipelineSupport.h"
#include "rayx/detail/Io/Rml.h"
#include "rayx/detail/Model/model_api_to_ir.h"
#include "rayx/detail/Tracer/Backends.h"
#include "rayx/detail/Tracer/TracerImpl.h"
#include "support/Backends.h"
#include "support/BeamSetup.h"

using namespace rayx;
using namespace rayx::test;
using namespace rayx::test::pipeline;
using rayx::detail::TraceAlgorithm;

namespace {

/// the tolerance the backend comparison uses, see Pipeline_Backends: the compiler may round differently in the two kernels
constexpr double TOLERANCE = 1e-9;

Rays traceWith(const TraceAlgorithm algorithm, const Beamline& beamline, const DeviceType device, const TraceOptions& options) {
    TraceMode traceMode = TraceModeSequential{};
    if (!options.sequential) traceMode = TraceModeNonSequential{.maxEvents = options.maxEvents};

    const auto params = TraceParams{
        .seed            = options.seed,
        .traceMode       = traceMode,
        .recordedObjects = std::nullopt,  // goes to the tracer behind the api as a mask
        .attrRecordMask  = options.attrRecordMask,
        .maxBatchSize    = options.maxBatchSize,
    };
    std::vector<bool> objectRecordMask(beamline.objects.size(), !options.recordedObjects);
    if (options.recordedObjects)
        for (const auto& name : *options.recordedObjects) objectRecordMask[&beamline[name] - beamline.objects.data()] = true;

    std::unique_ptr<rayx::detail::ITracerImpl> tracer;
#define X(TYPE, TAG) \
    if (device == TYPE) tracer = std::make_unique<rayx::detail::TracerImpl<TAG>>(0, algorithm);
    RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X
    if (!tracer) throw std::invalid_argument("this build has no such backend");
    return tracer->trace(rayx::detail::toIr(beamline), params, objectRecordMask);
}

/// traces both ways, expects the same events, and returns the wavefront's
Rays expectAlgorithmsAgree(const Beamline& beamline, const DeviceType device, const TraceOptions& options = {}) {
    const auto wavefront  = traceWith(TraceAlgorithm::Wavefront, beamline, device, options);
    const auto megakernel = traceWith(TraceAlgorithm::Megakernel, beamline, device, options);
    EXPECT_TRUE(wavefront.isValid());
    EXPECT_EQ(firstDifference(megakernel, wavefront, TOLERANCE), "");
    return wavefront;
}

Behavior gold() { return MirrorBehavior{materials::bulk::Au, {}}; }

/// a random beam on one element at grazing 0.05 rad, and a detector in the reflected beam
Beamline withElement(const int numRays, Behavior behavior, Curvature curvature, const SlopeError slopeError = {0.0, 0.0}) {
    auto e       = element(std::move(behavior), RectArea{50.0, 200.0}, std::move(curvature));
    e.slopeError = slopeError;
    return beamlineOf({randomPointSource(numRays), placed(mirrorAt({0, 0, 1000}, GRAZING), e), detectorBehindMirror()});
}

/// a sphere of radius 100 m as a cubic without cubic terms, turned by `psi`, and with a small cubic term
CubicCurvature cubic() {
    CubicCurvature c{};
    c.a11 = 1.0;
    c.a22 = 1.0;
    c.a33 = 1.0;
    c.a24 = -100000.0;
    c.b12 = 1e-6;
    c.psi = 1e-3;
    return c;
}

/// the RAY-UI codes and design of a reflection zone plate
RzpBehavior zonePlate() {
    return {.imageType                         = 0,
            .rzpType                           = 0,
            .derivationMethod                  = 0,
            .designDiffractionOrder            = -1,
            .diffractionOrder                  = -1,
            .additionalOrder                   = 1,
            .designWavelength                  = 12.4,
            .fresnelZOffset                    = 0,
            .designSagittalEntranceArmLength   = 1000,
            .designSagittalExitArmLength       = 1000,
            .designMeridionalEntranceArmLength = 1000,
            .designMeridionalExitArmLength     = 1000,
            .designAlphaAngle                  = GRAZING,
            .designBetaAngle                   = GRAZING};
}

/// Si(111), its lattice planes rising along +z by `offsetAngle`
CrystalBehavior si111(const double offsetAngle) {
    return {.dSpacing2            = 0.62712,
            .unitCellVolume       = 0.16019,
            .offsetAngle          = offsetAngle,
            .structureFactorReF0  = 113.681,
            .structureFactorImF0  = 1.730,
            .structureFactorReFH  = 43.850,
            .structureFactorImFH  = -42.119,
            .structureFactorReFHC = 42.119,
            .structureFactorImFHC = 43.850};
}

/// the xz plane as a quadric, facing up as a flat surface does
QuadricCurvature flatQuadric() {
    QuadricCurvature plane{};
    plane.front = QuadricFront::Positive;
    plane.a24   = 1.0;
    return plane;
}

}  // namespace

/// in both trace modes, on every backend
class Pipeline_Wavefront : public testing::TestWithParam<std::tuple<DeviceType, bool>> {
  protected:
    static DeviceType device() { return std::get<0>(GetParam()); }

    static TraceOptions withMode(TraceOptions options) {
        options.sequential = std::get<1>(GetParam());
        return options;
    }

    static Rays expectAgree(const Beamline& beamline, const TraceOptions& options = {}) {
        return expectAlgorithmsAgree(beamline, device(), withMode(options));
    }
};

/**
 *  Every curvature the tracer knows has its own intersection kernel: flat, quadric (here a sphere), toroid and cubic.
 *  Most rays must reach the detector, or the case would only compare misses.
 */
TEST_P(Pipeline_Wavefront, EveryCurvature) {
    const std::vector<std::pair<std::string, Curvature>> curvatures = {
        {"flat", FlatCurvature{}},
        {"quadric", sphere(100000)},
        {"toroid", toroid(100000, 1000)},
        {"cubic", cubic()},
    };
    for (const auto& [name, curvature] : curvatures) {
        SCOPED_TRACE(name);
        const auto rays = expectAgree(withElement(500, gold(), curvature, SlopeError{1.0, 2.0}), {.seed = 31});
        EXPECT_GT(eventsAt(rays, 1).size(), 250u);
        EXPECT_GT(eventsAt(rays, 2).size(), 250u);
    }
}

/**
 *  Every behavior has its own shading kernel. All of them on a flat surface with slope errors, so that the kernels also
 *  draw random numbers. The ideal mirror and the empty foil have constant refractive indices.
 */
TEST_P(Pipeline_Wavefront, EveryBehavior) {
    const std::vector<std::pair<std::string, Behavior>> behaviors = {
        {"detector", DetectorBehavior{}},
        {"slit", SlitBehavior{RectArea{1.0, 20.0}, std::nullopt}},
        {"slit, round with beamstop", SlitBehavior{EllipseArea{20.0, 40.0}, DiffractiveArea{RectArea{0.2, 2.0}}}},
        {"foil", FoilBehavior{.substrate = materials::bulk::Al, .substrateThickness = 50.0, .coating = {{materials::bulk::Au, 2.0}}}},
        {"foil of nothing", FoilBehavior{.substrate = materials::Vacuum, .substrateThickness = 0.0, .coating = {}}},
        {"mirror", gold()},
        {"mirror, ideal", MirrorBehavior{materials::IdealConductor, {}}},
        {"mirror, coated", MirrorBehavior{materials::bulk::Si, {{materials::bulk::Au, 5.0}, {materials::bulk::Cr, 3.0}}}},
        {"grating", GratingBehavior{.diffractionOrder = 1, .lineDensity = 100.0, .vls = {}}},
        {"grating, beyond the horizon", GratingBehavior{.diffractionOrder = -1, .lineDensity = 1000.0, .vls = {}}},
        {"zone plate", zonePlate()},
    };
    for (const auto& [name, behavior] : behaviors) {
        SCOPED_TRACE(name);
        const auto rays = expectAgree(withElement(500, behavior, FlatCurvature{}, SlopeError{1.0, 2.0}), {.seed = 32});
        EXPECT_GT(eventsAt(rays, 1).size(), 250u);
    }
}

/**
 *  The RAY-UI beamlines of the reference tests: every one that can be imported and traced in either mode.
 */
TEST_P(Pipeline_Wavefront, ReferenceBeamlines) {
    int compared = 0;
    for (const auto& entry : std::filesystem::directory_iterator(RAYX_TEST_REFERENCE_INPUT_DIR)) {
        if (entry.path().extension() != ".rml") continue;
        SCOPED_TRACE(entry.path().filename().string());

        Beamline beamline;
        try {
            beamline = importRml(entry.path());
        } catch (const std::exception&) {
            continue;  // inputs of the import error tests
        }

        const auto isSource = [](const Child& child) { return !std::holds_alternative<SurfaceElement>(child.object); };
        if (beamline.objects.empty() || !isSource(beamline.objects[0]) || std::ranges::count_if(beamline.objects, isSource) != 1) continue;

        // the files ask for up to millions of rays
        for (auto& child : beamline.objects)
            std::visit(
                [](auto& o) {
                    // an assignment: ProductSource::numRays is a function
                    if constexpr (requires { o.numRays = 500; }) o.numRays = std::min(o.numRays, 500);
                },
                child.object);
        expectAgree(beamline, {.seed = 33});
        ++compared;
    }
    EXPECT_GT(compared, 20);
}

/**
 *  A slit that absorbs most rays, then a detector smaller than the beam, then one that sees what is left: slots go empty
 *  for both reasons a ray can end. Whatever is recorded, and in batches of any size, both forms record the same.
 */
TEST_P(Pipeline_Wavefront, LossesMasksAndBatches) {
    const auto slit = surface(screenAt({0, 0, 100}), SlitBehavior{RectArea{0.4, 0.4}, std::nullopt});
    const auto beamline =
        beamlineOf({randomPointSource(1000), slit, detector(screenAt({0, 0, 200}), RectArea{0.2, 0.2}), detector(screenAt({0, 0, 300}))});

    const std::vector<std::optional<std::vector<std::string>>> recorded = {std::nullopt, {{"o1", "o2", "o3"}}, {{"o0", "o3"}}, {{"o3"}}};
    for (const auto& recordedObjects : recorded)
        for (const int batchSize : {1000, 64, 1}) {
            SCOPED_TRACE(batchSize);
            const auto rays = expectAgree(beamline, {.seed = 34, .maxBatchSize = batchSize, .recordedObjects = recordedObjects});
            EXPECT_GT(eventsAt(rays, 3).size(), 0u);
            EXPECT_LT(eventsAt(rays, 3).size(), 500u);
        }
}

/**
 *  No ray gets past a closed slit: nothing is recorded behind it, whether or not the slit itself is recorded.
 */
TEST_P(Pipeline_Wavefront, EveryRayEnds) {
    const auto slit     = surface(screenAt({0, 0, 100}), SlitBehavior{RectArea{10.0, 10.0}, DiffractiveArea{RectArea{10.0, 10.0}}});
    const auto beamline = beamlineOf({pointSource(50), slit, detector(screenAt({0, 0, 200})), detector(screenAt({0, 0, 300}))});
    for (const bool recordSlit : {true, false}) {
        auto recorded = std::vector<std::string>{"o0", "o2", "o3"};
        if (recordSlit) recorded.push_back("o1");
        const auto rays = expectAgree(beamline, {.recordedObjects = recorded});
        EXPECT_EQ(rays.size(), recordSlit ? 100 : 50);
    }
}

/**
 *  Where the rays meet the objects in order, the events of a batch are ordered by object, and by path within an object, so
 *  that whoever looks at one object reads one contiguous block per batch.
 */
TEST_P(Pipeline_Wavefront, EventsAreGroupedByObject) {
    const auto rays = traceWith(TraceAlgorithm::Wavefront, randomBeamline(randomPointSource(500)), device(), withMode({.seed = 35}));
    ASSERT_GT(rays.size(), 500);
    for (int i = 1; i < rays.size(); ++i)
        ASSERT_LT(std::pair(rays.objectId[i - 1], rays.pathId[i - 1]), std::pair(rays.objectId[i], rays.pathId[i])) << "event " << i;
}

/**
 *  Every element absorbs a ray that hits it from behind, whatever it is and whatever its curvature: the search has to tell the shading.
 */
TEST_P(Pipeline_Wavefront, HitsFromBehind) {
    const std::vector<Behavior> behaviors   = {DetectorBehavior{},
                                               SlitBehavior{RectArea{40, 150}, std::nullopt},
                                               FoilBehavior{materials::bulk::Al, 50.0, {}},
                                               gold(),
                                               GratingBehavior{.diffractionOrder = 1, .lineDensity = 100.0, .vls = {}},
                                               zonePlate(),
                                               si111(0.02)};
    const std::vector<Curvature> curvatures = {FlatCurvature{}, sphere(100000), toroid(100000, 1000), cubic()};
    for (const auto& behavior : behaviors)
        for (const auto& curvature : curvatures) {
            SCOPED_TRACE("behavior " + std::to_string(behavior.index()) + ", curvature " + std::to_string(curvature.index()));
            const auto facingAway = mirrorAt({0, 0, 1000}, -GRAZING);
            const auto beamline   = beamlineOf(
                {randomPointSource(200), placed(facingAway, element(behavior, RectArea{50, 200}, curvature)), detector(screenAt({0, 0, 2000}))});
            const auto rays = expectAgree(beamline, {.seed = 37});
            const auto hits = eventsAt(rays, 1);
            EXPECT_GT(hits.size(), 100u);
            for (const int i : hits) EXPECT_EQ(rays.eventType[i], EventType::Absorbed);
            EXPECT_EQ(hits.size() + eventsAt(rays, 2).size(), 200u) << "nothing is reflected";
        }
}

/// crystals cut along their lattice planes and at an angle to them, at the Bragg angle
TEST_P(Pipeline_Wavefront, Crystals) {
    const double bragg = std::asin(1239.841984 / 5000 / si111(0).dSpacing2);
    for (const double offset : {0.0, 0.1, -0.1}) {
        SCOPED_TRACE(offset);
        auto source      = randomPointSource(500);
        source.rayAngle  = {UniformDistribution{0, 1e-4}, UniformDistribution{0, 1e-4}};
        source.rayEnergy = UniformDistribution{5000, 0.1};
        const auto rays =
            expectAgree(beamlineOf({source, surface(mirrorAt({0, 0, 1000}, bragg - offset), si111(offset), FlatCurvature{}, RectArea{50, 50}),
                                    detector(screenAt({0, 1000 * std::sin(2 * bragg), 1000 + 1000 * std::cos(2 * bragg)}, 2 * bragg))}),
                        {.seed = 38});
        EXPECT_GT(eventsAt(rays, 2).size(), 450u);
    }
}

/**
 *  Detectors of different curvatures at the same place, met by the same ray: each has its own intersection kernel, and which runs first
 *  must not matter. Both record it, in the order they are listed.
 */
TEST_P(Pipeline_Wavefront, DifferentCurvaturesAtTheSamePlace) {
    const auto flat    = detector(screenAt({0, 0, 100}));
    const auto quadric = surface(screenAt({0, 0, 100}), DetectorBehavior{}, flatQuadric());
    for (const auto& [first, second] : {std::pair{flat, flat}, std::pair{flat, quadric}, std::pair{quadric, flat}, std::pair{quadric, quadric}}) {
        const auto rays = expectAgree(beamlineOf({pointSource(10), first, second}));
        EXPECT_EQ(rays.size(), 30);
        for (int i = 0; i < rays.size(); ++i) EXPECT_EQ(rays.pathEventId[i], rays.objectId[i]);
    }
}

/**
 *  The two sides of a mirror, and a detector on it, of different curvatures. A ray that the front has sent off is not absorbed by the back
 *  of what else is there, and of a front and a back at the same place it hits the front, whichever is searched first.
 */
TEST_P(Pipeline_Wavefront, SidesOfAMirror) {
    const auto front                                              = toTransform({.position = {0, 0, 1000}, .pitch = GRAZING});
    const auto back                                               = toTransform({.position = {0, 0, 1000}, .roll = PI, .pitch = -GRAZING});
    const auto area                                               = RectArea{50, 200};
    const std::vector<std::pair<Curvature, Curvature>> curvatures = {{FlatCurvature{}, flatQuadric()}, {flatQuadric(), FlatCurvature{}}};
    for (const auto& [a, b] : curvatures) {
        SCOPED_TRACE("curvature " + std::to_string(a.index()) + " before " + std::to_string(b.index()));
        const auto beam = randomPointSource(500);

        const auto detectorBehind =
            expectAgree(beamlineOf({beam, placed(front, element(gold(), area, a)), placed(front, element(DetectorBehavior{}, area, b))}));
        EXPECT_GT(eventsAt(detectorBehind, 1).size(), 250u);
        EXPECT_EQ(eventsAt(detectorBehind, 2).size(), 0u);

        const auto frontFirst = expectAgree(beamlineOf({beam, placed(front, element(gold(), area, a)), placed(back, element(gold(), area, b))}));
        EXPECT_EQ(std::ranges::count(frontFirst.eventType, EventType::Absorbed), 0);
        EXPECT_EQ(eventsAt(frontFirst, 2).size(), 0u);

        const auto backFirst = expectAgree(beamlineOf({beam, placed(back, element(gold(), area, a)), placed(front, element(gold(), area, b))}));
        if (!std::get<1>(GetParam())) {  // sequentially, the back is hit first, as it is listed first
            EXPECT_EQ(std::ranges::count(backFirst.eventType, EventType::Absorbed), 0);
            EXPECT_EQ(eventsAt(backFirst, 1).size(), 0u);
        }
    }
}

/// without any element there is only the emission
TEST_P(Pipeline_Wavefront, NoElements) { EXPECT_EQ(expectAgree(beamlineOf({pointSource(10)})).size(), 10); }

std::string deviceAndModeName(const testing::TestParamInfo<std::tuple<DeviceType, bool>>& info) {
    const auto device = testing::TestParamInfo<DeviceType>(std::get<0>(info.param), info.index);
    return backendName(device) + (std::get<1>(info.param) ? "Sequential" : "NonSequential");
}

INSTANTIATE_TEST_SUITE_P(, Pipeline_Wavefront, testing::Combine(testing::ValuesIn(backends()), testing::Bool()), deviceAndModeName);

// ---- non-sequential only ----

namespace {

/**
 *  A box of 1 m with `numElements` elements of all curvatures but cubic, and most behaviors, at random places and
 *  orientations, and two sources that emit into it in a wide cone. Neighbouring rays hit different elements, in any
 *  order and repeatedly.
 */
Beamline randomScene(const int numRays, const int numElements, const unsigned seed) {
    std::mt19937 rng(seed);
    const auto uniform = [&](const double min, const double max) { return min + (max - min) * (rng() / 4294967296.0); };
    const auto source  = [&](const glm::dvec3 position) {
        auto s     = pointSource(numRays);
        s.rayAngle = {UniformDistribution{0.0, 1.5}, UniformDistribution{0.0, 1.5}};
        return placed(placeRotatedAboutX(position, 0.0), s);
    };

    const std::vector<Curvature> curvatures = {FlatCurvature{}, sphere(2000), toroid(3000, 2000)};
    const std::vector<Behavior> behaviors   = {
        GratingBehavior{.diffractionOrder = 0, .lineDensity = 0.0, .vls = {}},
        GratingBehavior{.diffractionOrder = 1, .lineDensity = 50.0, .vls = {}},
        DetectorBehavior{},
        gold(),
        SlitBehavior{EllipseArea{150.0, 150.0}, std::nullopt},
    };

    Beamline beamline;
    append(beamline, source({0, 0, -700}));
    for (int i = 0; i < numElements; ++i) {
        const Pose pose = {.position = {uniform(-500, 500), uniform(-500, 500), uniform(-500, 500)},
                           .roll     = uniform(-3, 3),
                           .pitch    = uniform(-1.5, 1.5),
                           .yaw      = uniform(-3, 3)};
        const auto size = RectArea{uniform(100, 400), 300.0};
        auto e          = element(behaviors[rng() % behaviors.size()], size, curvatures[rng() % curvatures.size()]);
        e.slopeError    = SlopeError{1.0, 1.0};
        append(beamline, placed(toTransform(pose), e));
        if (i == numElements / 2) append(beamline, source({0, 0, 0}));
    }
    return beamline;
}

}  // namespace

class Pipeline_NonSequentialWavefront : public testing::TestWithParam<DeviceType> {};

/**
 *  Beams that split over and over: every bounce has to regroup the rays. Checked for several scenes, for paths cut at
 *  different lengths, with some objects unrecorded, and in batches.
 */
TEST_P(Pipeline_NonSequentialWavefront, RandomScenes) {
    for (const unsigned scene : {1u, 2u, 3u}) {
        SCOPED_TRACE(scene);
        const auto beamline = randomScene(500, 150, scene);

        const auto rays = expectAlgorithmsAgree(beamline, GetParam(), {.seed = 41, .sequential = false});
        EXPECT_GE(*std::ranges::max_element(rays.pathEventId), 5) << "the scene must bounce the rays around";

        for (const int maxEvents : {1, 2, 3, 6}) {
            const auto cut = expectAlgorithmsAgree(beamline, GetParam(), {.seed = 41, .sequential = false, .maxEvents = maxEvents});
            EXPECT_EQ(std::ranges::count(cut.eventType, EventType::TooManyEvents) > 0, maxEvents > 1) << maxEvents;
        }

        std::vector<std::string> recorded;
        for (size_t i = 0; i < beamline.objects.size(); ++i)
            if (i % 3 != 0) recorded.push_back(beamline.objects[i].name);
        expectAlgorithmsAgree(beamline, GetParam(),
                              {.seed = 41, .sequential = false, .maxBatchSize = 177, .maxEvents = 6, .recordedObjects = recorded});
    }
}

/**
 *  Two mirrors that touch or cross in a line, met by a beam into the edge between them, up to several times each. One is flat and one a
 *  quadric, so that the hits of two intersection kernels compete, down to within round-off of each other.
 */
TEST_P(Pipeline_NonSequentialWavefront, CornerOfTwoMirrors) {
    const auto mirror = [](const Curvature& curvature) {
        return element(MirrorBehavior{materials::IdealConductor, {}}, RectArea{50, 100}, curvature);
    };
    for (const double angle : {45 * DEGREE, 30 * DEGREE, 10 * DEGREE})  // of each mirror to the beam
        for (const double toTheEdge : {50.0, 0.0})                      // along each mirror from its centre
            for (const double height : {1.0, 1e-3, 1e-6}) {
                SCOPED_TRACE(std::to_string(angle) + " rad, " + std::to_string(toTheEdge) + " mm, a beam of " + std::to_string(height) + " mm");
                auto source      = pointSource(500);
                source.rayOrigin = {UniformDistribution{0, 1}, UniformDistribution{0, height}, 0.0};
                const double y = toTheEdge * std::sin(angle), z = 1000 - toTheEdge * std::cos(angle);
                const auto lower   = placed(toTransform({.position = {0, -y, z}, .pitch = angle}), mirror(FlatCurvature{}));
                const auto upper   = placed(toTransform({.position = {0, y, z}, .roll = PI, .pitch = angle}), mirror(flatQuadric()));
                const auto screens = {detector(screenAt({0, 0, 1200})), detector(screenAt({0, 0, -100}, PI))};
                for (const bool isLowerFirst : {true, false}) {
                    auto beamline = beamlineOf({source, isLowerFirst ? lower : upper, isLowerFirst ? upper : lower});
                    for (const auto& screen : screens) append(beamline, screen);
                    const auto rays = expectAlgorithmsAgree(beamline, GetParam(), {.sequential = false, .maxEvents = 32});
                    EXPECT_EQ(std::ranges::count(rays.eventType, EventType::Absorbed), 0) << "no ray gets behind a mirror";
                    if (height == 1.0) { EXPECT_EQ(eventsAt(rays, 3).size(), 0u) << "nor through the edge"; }
                }
            }
}

INSTANTIATE_TEST_SUITE_P(, Pipeline_NonSequentialWavefront, testing::ValuesIn(backends()), backendName);
