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
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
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
#include "support/Beamline.h"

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

    auto params = TraceParams{
        .seed             = options.seed,
        .traceMode        = traceMode,
        .objectRecordMask = options.objectRecordMask,
        .attrRecordMask   = options.attrRecordMask,
        .maxBatchSize     = options.maxBatchSize,
    };
    if (params.objectRecordMask.empty()) params.objectRecordMask.assign(beamline.objects.size(), true);

    std::unique_ptr<rayx::detail::ITracerImpl> tracer;
#define X(TYPE, TAG) \
    if (device == TYPE) tracer = std::make_unique<rayx::detail::TracerImpl<TAG>>(0, algorithm);
    RAYX_DETAIL_FOR_EACH_COMPILED_BACKEND(X)
#undef X
    if (!tracer) throw std::invalid_argument("this build has no such backend");
    return tracer->trace(rayx::detail::toIr(beamline), params);
}

/// traces both ways, expects the same events, and returns the wavefront's
Rays expectAlgorithmsAgree(const Beamline& beamline, const DeviceType device, const TraceOptions& options = {}) {
    const auto wavefront  = traceWith(TraceAlgorithm::Wavefront, beamline, device, options);
    const auto megakernel = traceWith(TraceAlgorithm::Megakernel, beamline, device, options);
    EXPECT_TRUE(wavefront.isValid());
    EXPECT_EQ(firstDifference(megakernel, wavefront, TOLERANCE), "");
    return wavefront;
}

Object sourceObject(const int numRays) { return randomPointSource(numRays); }

Behavior gold() { return MirrorBehavior{materials::bulk::Au, {}}; }

/// a random beam on one element at grazing 0.05 rad, and a detector in the reflected beam
Beamline withElement(const int numRays, Behavior behavior, Curvature curvature, const SlopeError slopeError = {0.0, 0.0}) {
    auto element       = surface(mirrorAt({0, 0, 1000}, GRAZING), std::move(behavior), std::move(curvature), RectArea{50.0, 200.0});
    element.slopeError = slopeError;
    return Beamline{{sourceObject(numRays), element, detectorBehindMirror()}};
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
        {"quadric", SphereCurvature{100000.0}},
        {"toroid", ToroidCurvature{100000.0, 1000.0, ToroidType::Concave}},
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
 *  draw random numbers. The crystal's values are those of a Si 111 reflection; whether it reflects much at 100 eV does
 *  not matter for the comparison.
 */
TEST_P(Pipeline_Wavefront, EveryBehavior) {
    RzpBehavior rzp{};
    rzp.imageType                         = 0;
    rzp.rzpType                           = 0;
    rzp.designOrderOfDiffraction          = -1;
    rzp.orderOfDiffraction                = -1;
    rzp.additionalOrder                   = 1;
    rzp.designWavelength                  = 12.4;
    rzp.designSagittalEntranceArmLength   = 1000;
    rzp.designSagittalExitArmLength       = 1000;
    rzp.designMeridionalEntranceArmLength = 1000;
    rzp.designMeridionalExitArmLength     = 1000;
    rzp.designAlphaAngle                  = GRAZING;
    rzp.designBetaAngle                   = GRAZING;

    CrystalBehavior crystal{};
    crystal.dSpacing2            = 0.62712;
    crystal.unitCellVolume       = 0.16;
    crystal.structureFactorReF0  = 115.0;
    crystal.structureFactorReFH  = 60.0;
    crystal.structureFactorReFHC = 60.0;

    const std::vector<std::pair<std::string, Behavior>> behaviors = {
        {"detector", DetectorBehavior{}},
        {"slit", SlitBehavior{RectArea{1.0, 20.0}, std::nullopt}},
        {"slit, round with beamstop", SlitBehavior{EllipseArea{20.0, 40.0}, DiffractiveArea{RectArea{0.2, 2.0}}}},
        {"foil", FoilBehavior{.substrate = materials::bulk::Al, .substrateThickness = 50.0, .coating = {{materials::bulk::Au, 2.0}}}},
        {"mirror", gold()},
        {"mirror, coated", MirrorBehavior{materials::bulk::Si, {{materials::bulk::Au, 5.0}, {materials::bulk::Cr, 3.0}}}},
        {"grating", GratingBehavior{.orderOfDiffraction = 1, .lineDensity = 100.0, .vls = {}}},
        {"grating, beyond the horizon", GratingBehavior{.orderOfDiffraction = -1, .lineDensity = 1000.0, .vls = {}}},
        {"rzp", rzp},
        {"crystal", crystal},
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

        const auto isSource = [](const Object& object) { return !std::holds_alternative<SurfaceElement>(object); };
        if (beamline.objects.empty() || !isSource(beamline.objects[0]) || std::ranges::count_if(beamline.objects, isSource) != 1) continue;

        // the files ask for up to millions of rays
        for (auto& object : beamline.objects)
            std::visit(
                [](auto& o) {
                    // an assignment: ProductSource::numRays is a function
                    if constexpr (requires { o.numRays = 500; }) o.numRays = std::min(o.numRays, 500);
                },
                object);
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
    const auto slit     = surface(screenAt({0, 0, 100}), SlitBehavior{RectArea{0.4, 0.4}, std::nullopt});
    const auto beamline = Beamline{{sourceObject(1000), slit, detector(screenAt({0, 0, 200}), RectArea{0.2, 0.2}), detector(screenAt({0, 0, 300}))}};

    const std::vector<std::vector<bool>> objectMasks = {{}, {false, true, true, true}, {true, false, false, true}, {false, false, false, true}};
    for (const auto& objectMask : objectMasks)
        for (const int batchSize : {1000, 64, 1}) {
            SCOPED_TRACE(batchSize);
            const auto rays = expectAgree(beamline, {.seed = 34, .maxBatchSize = batchSize, .objectRecordMask = objectMask});
            EXPECT_GT(eventsAt(rays, 3).size(), 0u);
            EXPECT_LT(eventsAt(rays, 3).size(), 500u);
        }
}

/**
 *  No ray gets past a closed slit: nothing is recorded behind it, whether or not the slit itself is recorded.
 */
TEST_P(Pipeline_Wavefront, EveryRayEnds) {
    const auto slit     = surface(screenAt({0, 0, 100}), SlitBehavior{RectArea{10.0, 10.0}, DiffractiveArea{RectArea{10.0, 10.0}}});
    const auto beamline = Beamline{{pointSource(50), slit, detector(screenAt({0, 0, 200})), detector(screenAt({0, 0, 300}))}};
    for (const bool recordSlit : {true, false}) {
        const auto rays = expectAgree(beamline, {.objectRecordMask = {true, recordSlit, true, true}});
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
 *  A ray that a slit absorbs after a grating keeps the grating's order at the slit, where no order is chosen: every
 *  attribute of an event is defined, also those the element does not set.
 */
TEST_P(Pipeline_Wavefront, AbsorbedRayKeepsTheOrderBefore) {
    auto beamline = withElement(500, GratingBehavior{.orderOfDiffraction = 1, .lineDensity = 0.0, .vls = {}}, FlatCurvature{});
    std::get<SurfaceElement>(beamline.objects[2]).behavior = SlitBehavior{RectArea{0.1, 0.1}, std::nullopt};

    const auto rays = expectAgree(beamline, {.seed = 36});
    int absorbed    = 0;
    for (const int i : eventsAt(rays, 2)) {
        if (rays.eventType[i] != EventType::Absorbed) continue;
        ++absorbed;
        EXPECT_EQ(rays.order[i], 1);
    }
    EXPECT_GT(absorbed, 0);
}

/// without any element there is only the emission
TEST_P(Pipeline_Wavefront, NoElements) { EXPECT_EQ(expectAgree(Beamline{{pointSource(10)}}).size(), 10); }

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
        auto s            = pointSource(numRays);
        s.globalTransform = placeRotatedAboutX(position, 0.0);
        s.rayAngle        = {UniformDistribution{0.0, 1.5}, UniformDistribution{0.0, 1.5}};
        return s;
    };

    const std::vector<Curvature> curvatures = {FlatCurvature{}, SphereCurvature{2000.0}, ToroidCurvature{3000.0, 2000.0, ToroidType::Concave}};
    const std::vector<Behavior> behaviors   = {
        GratingBehavior{.orderOfDiffraction = 0, .lineDensity = 0.0, .vls = {}},
        GratingBehavior{.orderOfDiffraction = 1, .lineDensity = 50.0, .vls = {}},
        DetectorBehavior{},
        gold(),
        SlitBehavior{EllipseArea{150.0, 150.0}, std::nullopt},
    };

    Beamline beamline;
    beamline.objects.emplace_back(source({0, 0, -700}));
    for (int i = 0; i < numElements; ++i) {
        const auto x = uniform(-500, 500), y = uniform(-500, 500), z = uniform(-500, 500);
        const auto axis      = glm::normalize(glm::dvec3(x, y, z));
        const auto transform = glm::rotate(glm::translate(glm::dmat4(1.0), glm::dvec3(y, z, x)), uniform(0, 2 * PI), axis);
        const auto side      = uniform(100, 400);
        auto element         = surface(transform, behaviors[rng() % behaviors.size()], curvatures[rng() % curvatures.size()], RectArea{side, 300.0});
        element.slopeError   = SlopeError{1.0, 1.0};
        beamline.objects.emplace_back(element);
        if (i == numElements / 2) beamline.objects.emplace_back(source({0, 0, 0}));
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

        std::vector<bool> mask(beamline.objects.size());
        for (size_t i = 0; i < mask.size(); ++i) mask[i] = i % 3 != 0;
        expectAlgorithmsAgree(beamline, GetParam(), {.seed = 41, .sequential = false, .maxBatchSize = 177, .maxEvents = 6, .objectRecordMask = mask});
    }
}

/**
 *  Two elements in the same place are hit at the same distance. The one listed first takes the hit, although the kernel
 *  of the other's curvature may run earlier; the other is not hit at all, since the ray starts behind it then.
 */
TEST_P(Pipeline_NonSequentialWavefront, FirstListedOfTwoCoincidingElementsIsHit) {
    const auto place = screenAt({0, 0, 100});
    const auto flat  = detector(place);
    QuadricCurvature plane{};
    plane.a24          = 1.0;  // y = 0
    const auto quadric = surface(place, DetectorBehavior{}, plane);

    using Pair = std::pair<SurfaceElement, SurfaceElement>;
    for (const auto& [first, second] : {Pair{flat, flat}, Pair{flat, quadric}, Pair{quadric, flat}, Pair{quadric, quadric}}) {
        const auto rays = expectAlgorithmsAgree(Beamline{{pointSource(10), first, second}}, GetParam(), {.sequential = false});
        EXPECT_EQ(eventsAt(rays, 1).size(), 10u);
        EXPECT_EQ(eventsAt(rays, 2).size(), 0u);
    }
}

INSTANTIATE_TEST_SUITE_P(, Pipeline_NonSequentialWavefront, testing::ValuesIn(backends()), backendName);
