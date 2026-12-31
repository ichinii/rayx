/**
 *  @file
 *  @brief traceBeam: that the ray goes where a Tracer's rays go, and the rules for its way.
 */

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include "invariant/InvariantHelpers.h"
#include "reference/RayUi.h"
#include "support/Backends.h"
#include "support/BeamSetup.h"

using namespace rayx;
using namespace rayx::test;

namespace {

/// `beamline` with the source of `path` emitting only the ray that traceBeam follows, and nothing random at the elements
Beamline onlyTheBeam(Beamline beamline, const BeamPath& path, const double energy) {
    const auto& ray = path.start.outgoing;
    for (auto& child : beamline.objects) {
        child.pose         = toPose(globalTransform(child));  // `path` went where they are
        child.offset       = {};
        child.misalignment = {};
        if (auto* e = std::get_if<SurfaceElement>(&child.object)) e->slopeError = {0, 0};
    }
    auto& source  = beamline[path.start.name];
    source.object = pointSource(1, energy);
    source.pose   = toPose(glm::dmat4(glm::dvec4(ray.right, 0), glm::dvec4(ray.up(), 0), glm::dvec4(ray.forward, 0), glm::dvec4(ray.position, 1)));

    // a slit that lets the ray pass diffracts it, which traceBeam does not
    for (const auto& hit : path.hits) {
        auto& e = std::get<SurfaceElement>(beamline[hit.name].object);
        if (!hit.blocked && std::holds_alternative<SlitBehavior>(e.behavior)) e.behavior = DetectorBehavior{};
    }
    return beamline;
}

/// the events of a Tracer's only ray are the hits of `path`, as far as light gets
void expectSameWay(const Beamline& beamline, const BeamPath& path, const double energy, const bool sequential, const double tolerance) {
    auto setup          = onlyTheBeam(beamline, path, energy);
    const auto rays     = trace(setup, DeviceType::CpuSerial, {.sequential = sequential, .maxEvents = 40});
    const auto events   = invariant::groupPaths(rays).at(0);
    std::size_t reached = 0;
    while (reached < path.hits.size() && !path.hits[reached].blocked) ++reached;
    const bool absorbed = reached < path.hits.size();

    ASSERT_EQ(events.size() - 1, reached + (absorbed ? 1 : 0)) << path;
    for (std::size_t k = 0; k + 1 < events.size(); ++k) {
        const auto& hit = path.hits[k];
        const int e     = events[k + 1];
        ASSERT_EQ(rays.objectId[e], rays.idByName.at(hit.name)) << "hit " << k << "\n" << path;
        ASSERT_NEAR(glm::length(position(rays, e) - hit.localPosition), 0, tolerance) << "hit " << k << "\n" << path;
        if (k == reached) {
            const bool noOrder = path.ending == BeamEnding::NoSuchOrder && k + 1 == path.hits.size();
            ASSERT_EQ(rays.eventType[e], noOrder ? EventType::BeyondHorizon : EventType::Absorbed) << "hit " << k << "\n" << path;
        } else {
            ASSERT_EQ(rays.eventType[e], EventType::HitElement) << "hit " << k << "\n" << path;
        }
        const auto m = globalTransform(setup[hit.name]);
        ASSERT_NEAR(glm::length(direction(rays, e) - invariant::toLocalDir(m, hit.outgoing.forward)), 0, tolerance) << "hit " << k << "\n" << path;
    }
}

}  // namespace

//////////////////////////////////////////////////////////////
// against the tracer
//////////////////////////////////////////////////////////////

/**
 *  Random beamlines of up to six elements of every behavior and many shapes, built along the beam. Then every element is shifted and turned
 *  at random, some so far that the ray misses them, hits a slit's blade or an element's back. The Tracer finds the same way.
 *  1e-7 mm: round-off of a few metres, 1e-12 mm, magnified by up to four curved mirrors at grazing angles.
 */
TEST(Pipeline_TraceBeam, SameWayAsTheTracer) {
    std::mt19937 rng(5);
    std::uniform_real_distribution<double> unit(-1, 1);
    const auto pick = [&](const int n) { return std::uniform_int_distribution<int>(0, n - 1)(rng); };

    const std::vector<Curvature> curvatures = {FlatCurvature{},
                                               FlatCurvature{},
                                               sphere(30000),
                                               sphere(-20000),
                                               toroid(40000, 900),
                                               toroid(-40000, 900),
                                               cylinder(CylinderDirection::Sagittal, 2000),
                                               EllipsoidArms{6000, 4000, 0.1},
                                               ParabolicCylinderArm{5000, 0.1, ParabolaFocus::Source}};
    const std::vector<Behavior> behaviors   = {
        MirrorBehavior{materials::bulk::Au, {}},
        MirrorBehavior{materials::bulk::Au, {}},
        GratingBehavior{.diffractionOrder = 1, .lineDensity = 600, .vls = {1e-5, 0, 0, 0, 0, 0}},
        GratingBehavior{.diffractionOrder = -2, .lineDensity = 900, .vls = {}},
        RzpBehavior{.imageType                         = 0,
                      .rzpType                           = 0,
                      .derivationMethod                  = 0,
                      .designDiffractionOrder            = -1,
                      .diffractionOrder                  = -1,
                      .additionalOrder                   = 0,
                      .designWavelength                  = 1.2398419843320026,
                      .fresnelZOffset                    = 0,
                      .designSagittalEntranceArmLength   = 3000,
                      .designSagittalExitArmLength       = 2000,
                      .designMeridionalEntranceArmLength = 3000,
                      .designMeridionalExitArmLength     = 2000,
                      .designAlphaAngle                  = 0.04,
                      .designBetaAngle                   = 0.03},
        CrystalBehavior{.dSpacing2            = 3,
                          .unitCellVolume       = 0.16,
                          .offsetAngle          = 0.05,
                          .structureFactorReF0  = 115,
                          .structureFactorImF0  = 0.4,
                          .structureFactorReFH  = 60,
                          .structureFactorImFH  = 0.3,
                          .structureFactorReFHC = 60,
                          .structureFactorImFHC = 0.3},
        SlitBehavior{.slitArea = RectArea{4, 4}, .beamstopArea = EllipseArea{1, 1}},
        FoilBehavior{.substrate = materials::bulk::Al, .substrateThickness = 100, .coating = {}},
        DetectorBehavior{},
    };

    int blocked = 0, missed = 0, noOrder = 0, compared = 0;
    for (int run = 0; run < 1500; ++run) {
        const double energy = 1000 + 300 * unit(rng);
        auto b              = beamlineOf({divergentSource(energy)});
        const int n         = 2 + pick(5);
        for (int i = 0; i < n; ++i) {
            const auto behavior = behaviors[pick(static_cast<int>(behaviors.size()))];
            const bool straight = std::holds_alternative<SlitBehavior>(behavior) || std::holds_alternative<FoilBehavior>(behavior) ||
                                  std::holds_alternative<DetectorBehavior>(behavior);
            const auto path = traceBeam(b);
            if (path.ending != BeamEnding::NothingAhead) break;
            addToBeam(
                b,
                element(behavior, RectArea{60, 200}, straight ? Curvature{FlatCurvature{}} : curvatures[pick(static_cast<int>(curvatures.size()))]),
                {.distance  = 600 + 400 * unit(rng),
                 .direction = PI * unit(rng),
                 .grazing   = straight ? 1.2 + 0.3 * unit(rng) : 0.3 + 0.28 * unit(rng),
                 .hitX      = 2 * unit(rng),
                 .hitZ      = 10 * unit(rng),
                 .spin      = straight ? unit(rng) : 0});
        }
        if (run % 2)
            for (std::size_t i = 1; i < b.objects.size(); ++i)
                b.objects[i].misalignment = {.position = 2.0 * glm::dvec3(unit(rng), unit(rng), unit(rng)),
                                             .roll     = 0.01 * unit(rng),
                                             .pitch    = (pick(8) == 0 ? 1.0 : 0.01) * unit(rng),
                                             .yaw      = 0.01 * unit(rng)};

        const auto path = traceBeam(b, {.actual = true});
        SCOPED_TRACE("run " + std::to_string(run));
        expectSameWay(b, path, energy, false, 1e-7);
        if (HasFatalFailure()) return;
        ++compared;
        blocked += std::any_of(path.hits.begin(), path.hits.end(), [](const BeamHit& h) { return h.blocked; });
        missed += path.missed.size() > 0;
        noOrder += path.ending == BeamEnding::NoSuchOrder;
    }
    std::cout << compared << " beamlines, " << blocked << " blocked, " << missed << " with a missed element, " << noOrder << " without the order\n";
    EXPECT_GT(blocked, 100);
    EXPECT_GT(missed, 100);
    EXPECT_GT(noOrder, 10);
}

/// A ray that runs along the inside of a hollow cylinder hits the same element again and again. The axis is 95 above the beam, the radius
/// 100: each hit is acos(0.95) * 2 = 36 degrees further on, and the element covers 144 of them from 12 degrees before the lowest point
TEST(Pipeline_TraceBeam, SameWayAlongAConcaveMirror) {
    auto b          = beamlineOf({divergentSource()});
    const auto id   = add(b, element(MirrorBehavior{materials::bulk::Au, {}}, RectArea{50, 190}, cylinder(CylinderDirection::Meridional, 100)),
                          {.position = {0, 45, 200 + 100 * std::sin(60 * DEGREE)}, .pitch = 60 * DEGREE});
    const auto path = traceBeam(b);
    EXPECT_EQ(path.hits.size(), 4u) << path;
    for (const auto& hit : path.hits) EXPECT_EQ(hit.name, id);
    expectSameWay(b, path, 400, false, 1e-9);
}

/// The imported RAY-UI beamlines, those that the beam finds its way through
TEST(Pipeline_TraceBeam, SameWayAsTheTracerThroughImportedBeamlines) {
    int compared = 0;
    for (const auto& entry : std::filesystem::directory_iterator(reference::input(""))) {
        if (entry.path().extension() != ".rml") continue;
        SCOPED_TRACE(entry.path().filename().string());
        Beamline b;
        BeamPath path;
        try {
            b    = importRml(entry.path());
            path = traceBeam(b, {.energy = 500.0, .actual = true});
        } catch (const Error&) { continue; }
        if (path.start.name.empty()) continue;
        expectSameWay(b, path, 500, false, 1e-7);
        if (HasFatalFailure()) return;
        ++compared;
    }
    std::cout << compared << " files\n";
    EXPECT_GE(compared, 40);
}

//////////////////////////////////////////////////////////////
// building along the beam
//////////////////////////////////////////////////////////////

/// source, mirror, screen: 10 m, 2 degrees up, 2 m
TEST(Pipeline_TraceBeam, SourceMirrorScreen) {
    auto b        = beamlineOf({divergentSource()});
    const auto m1 = addToBeam(b, flatMirror(), {.distance = 10000, .direction = BeamDirection::Up, .grazing = 2 * DEGREE});
    const auto s  = addToBeam(b, screen(), {.distance = 2000, .grazing = PI / 2});

    const auto path = traceBeam(b);
    EXPECT_EQ(namesOf(path), (Names{m1, s}));
    EXPECT_NEAR(path[m1].coordinates.grazing, 2 * DEGREE, 1e-14);
    EXPECT_NEAR(glm::length(endOf(path).forward - beamDirection(4 * DEGREE)), 0, 1e-14);
    EXPECT_NEAR(glm::length(endOf(path).right - glm::dvec3(1, 0, 0)), 0, 1e-14);
    EXPECT_TRUE(path.missed.empty());
    EXPECT_FALSE(path.sequentialEnd);

    std::ostringstream table;
    table << path;
    EXPECT_EQ(table.str(), "o1     10000.0 mm  up        2.0000\no2      2000.0 mm  head on\n");
}

/// after up and right by twice 2 degrees each, the axes are turned about the beam, after right and up they are not (posing.md: by 0.28 degrees)
TEST(Pipeline_TraceBeam, TheAxesTurnAboutTheBeam) {
    const auto endAfter = [](const double first, const double second) {
        auto b = beamlineOf({pointSource(1)});
        addToBeam(b, flatMirror(), {.distance = 1000, .direction = first, .grazing = 2 * DEGREE});
        addToBeam(b, flatMirror(), {.distance = 1000, .direction = second, .grazing = 2 * DEGREE});
        return endOf(traceBeam(b));
    };
    // the angle between `right` and the horizontal plane
    EXPECT_NEAR(std::asin(endAfter(BeamDirection::Up, BeamDirection::Right).right.y) / DEGREE, -0.28, 0.005);
    EXPECT_NEAR(endAfter(BeamDirection::Right, BeamDirection::Up).right.y, 0, 1e-15);
}

/// order 0 goes elsewhere, and `choose` follows it. An absorber stands there
TEST(Pipeline_TraceBeam, ChoosingAnOrder) {
    auto b          = beamlineOf({divergentSource(400)});
    const auto g    = addToBeam(b, grating(), {.distance = 10000, .grazing = 2 * DEGREE});
    const auto s    = addToBeam(b, screen(), {.distance = 1000, .grazing = PI / 2});
    const auto zero = BeamParams{.choose = {{g, 0}}};
    const auto stop = add(b, screen(RectArea{20, 20}), traceBeam(b, zero)[g].after(500, BeamDirection::Up, PI / 2));

    EXPECT_EQ(namesOf(traceBeam(b)), (Names{g, s}));
    EXPECT_EQ(namesOf(traceBeam(b, zero)), (Names{g, stop, s}));
    EXPECT_NEAR(glm::length(traceBeam(b, zero)[g].outgoing.forward - beamDirection(4 * DEGREE)), 0, 1e-14) << "order 0 reflects";

    EXPECT_THROW(traceBeam(b, {.choose = {{s, 0}}}), InvalidInputError) << "a screen does not divide the beam";
    EXPECT_THROW(traceBeam(b, {.choose = {{"o0", 0}}}), InvalidInputError) << "a source";
    EXPECT_THROW(traceBeam(b, {.choose = {{"m99", 0}}}), InvalidInputError) << "no object";
}

/// both sources reach the sample, the second one by a mirror placed with `toward`
TEST(Pipeline_TraceBeam, TwoSources) {
    auto b = beamlineOf({divergentSource(400)});
    addToBeam(b, flatMirror(), {.distance = 5000, .grazing = 1 * DEGREE});
    const auto sample = addToBeam(b, screen(RectArea{50, 50}), {.distance = 5000, .grazing = PI / 2});

    const std::string laser = "laser";
    b.add(laser, divergentSource(700), {.position = {500, 0, 0}});
    EXPECT_THROW(traceBeam(b), InvalidInputError) << "which source?";
    EXPECT_THROW(traceBeam(b, {.source = sample}), InvalidInputError) << "no source";

    const auto start  = traceBeam(b, {.source = laser})[laser];
    const auto target = b[sample].pose.position;
    const auto mirror = add(b, flatMirror(), start.after(start.outgoing.toward(target, 5000)));
    const auto path   = traceBeam(b, {.source = laser});
    EXPECT_EQ(namesOf(path), (Names{mirror, sample}));
    // as in the proposal
    EXPECT_NEAR(path[mirror].coordinates.direction / DEGREE, 70.76, 0.005);
    EXPECT_NEAR(path[mirror].coordinates.grazing / DEGREE, 3.0248, 5e-5);
    EXPECT_NEAR(path[sample].coordinates.distance, 5024.9, 0.05);
    EXPECT_NEAR(path[sample].coordinates.hitX, 0, 1e-9);
    EXPECT_NEAR(path[sample].coordinates.hitZ, 0, 1e-9);

    const auto all = traceBeamAll(b);
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].start.name, "o0");
    EXPECT_EQ(all[1].start.name, laser);
    EXPECT_TRUE(path.missed.empty()) << "what the other source's ray hits is not missed";
}

/// four mirrors at 45 degrees send the beam round and round: it has no end, but each mirror is found
TEST(Pipeline_TraceBeam, InCircles) {
    auto b = beamlineOf({divergentSource()});
    Names mirrors;
    for (const double distance : {500.0, 1000.0, 1000.0, 1000.0})
        mirrors.push_back(addToBeam(b, flatMirror(RectArea{100, 100}), {.distance = distance, .direction = BeamDirection::Right, .grazing = PI / 4}));
    const auto path = traceBeam(b);
    EXPECT_EQ(path.ending, BeamEnding::MaxHits);
    EXPECT_EQ(path.hits.size(), 1000u);
    for (const auto& m : mirrors) {
        EXPECT_THROW(path[m], InvalidInputError) << "which of its hits?";
        EXPECT_EQ(path.hitsOn(m).size(), 250u);
        for (const auto& hit : path.hitsOn(m)) EXPECT_NEAR(hit.coordinates.grazing, PI / 4, 1e-12);
    }
}

/// a group on its own has no source: the ray enters at the origin along z. Here a pair of mirrors, the first one at the origin
TEST(Pipeline_TraceBeam, WithoutASource) {
    Beamline kb;
    const auto m1 = addToBeam(kb, flatMirror(), {.distance = 0, .direction = BeamDirection::Up, .grazing = 1 * DEGREE});
    const auto m2 = addToBeam(kb, flatMirror(), {.distance = 500, .direction = BeamDirection::Right, .grazing = 1 * DEGREE});
    EXPECT_EQ(namesOf(traceBeam(kb)), (Names{m1, m2}));
    EXPECT_EQ(traceBeam(kb).start.name, "");

    add(kb, grating(), traceBeam(kb)[m2].after(500, BeamDirection::Up, 2 * DEGREE));
    EXPECT_THROW(traceBeam(kb), InvalidInputError) << "a grating needs an energy";
    EXPECT_EQ(traceBeam(kb, {.energy = 400.0}).hits.size(), 3u);
}

/// elements at the same place are all hit, each once
TEST(Pipeline_TraceBeam, AtTheSamePlace) {
    auto b          = beamlineOf({divergentSource()});
    const auto s1   = addToBeam(b, screen(), {.distance = 1000, .grazing = PI / 2});
    const auto s2   = addToBeam(b, screen(), {.distance = 0, .grazing = PI / 2});
    const auto m    = addToBeam(b, flatMirror(), {.distance = 0, .grazing = 2 * DEGREE});
    const auto path = traceBeam(b);
    ASSERT_EQ(path.hits.size(), 3u) << path;
    for (const auto& name : {s1, s2, m}) EXPECT_NO_THROW(path[name]);
}

/// What is placed on the beam does not move with a flaw or an offset before it: the beam follows the plan. The actual one misses the screen
TEST(Pipeline_TraceBeam, PlannedAndActual) {
    auto b = beamlineOf({divergentSource()});
    b.add("m1", flatMirror(), traceBeam(b)["o0"].after(1000, BeamDirection::Up, 2 * DEGREE));
    b["m1"].offset       = {.pitch = 1 * DEGREE};
    b["m1"].misalignment = {.position = {0, 0.1, 0}, .pitch = 0.5 * DEGREE};
    b.add("screen", screen(RectArea{20, 20}), traceBeam(b)["m1"].after(1000, BeamDirection::Up, PI / 2));

    EXPECT_NEAR(traceBeam(b)["screen"].coordinates.hitZ, 0, 1e-9);
    EXPECT_NEAR(traceBeam(b)["m1"].coordinates.grazing, 2 * DEGREE, 1e-12);

    const auto actual = traceBeam(b, {.actual = true});
    EXPECT_EQ(namesOf(actual), Names{"m1"});
    EXPECT_NEAR(actual["m1"].coordinates.grazing, 3.5 * DEGREE, 1e-12);
    EXPECT_NEAR(glm::length(actual["m1"].outgoing.forward - beamDirection(7 * DEGREE)), 0, 1e-12);
    // rays of a Tracer go the actual way
    EXPECT_TRUE(eventsAt(trace(b, DeviceType::CpuSerial), "screen").empty());
}

/// `after` asks for the name of the element before, so an element beside the beam is noticed at the next one
TEST(Pipeline_TraceBeam, AfterAnElementThatIsNotHit) {
    auto b = beamlineOf({divergentSource()});
    b.add("m1", flatMirror(RectArea{10, 10}), {.position = {100, 0, 1000}, .pitch = 2 * DEGREE});
    EXPECT_THROW(traceBeam(b)["m1"].after(500), InvalidInputError);
    EXPECT_THROW(traceBeam(b)["m2"], InvalidInputError) << "no such element";
    EXPECT_THROW(traceBeam(b).hitsOn("m2"), InvalidInputError);
    EXPECT_TRUE(traceBeam(b).hitsOn("m1").empty());
    EXPECT_THROW(traceBeam(b)["o0"].poseWith({.grazing = 0.1}), InvalidInputError) << "the source is not hit";
}

/// Without angles an object has the axes of the beam: a source emits along it, and a screen has its edge to it. Across, it needs 90 degrees
TEST(Pipeline_TraceBeam, SourceAndScreenOnTheBeam) {
    auto b = beamlineOf({divergentSource()});
    b.add("m1", flatMirror(), traceBeam(b)["o0"].after(1000, 30 * DEGREE, 2 * DEGREE));
    b.add("screen", screen(), traceBeam(b)["m1"].after(2000, BeamDirection::Up, PI / 2));
    b.add("laser", divergentSource(), traceBeam(b)["m1"].after(500));

    const auto path = traceBeam(b, {.source = "o0"});
    EXPECT_NEAR(path["screen"].coordinates.distance, 2000, 1e-9);
    EXPECT_NEAR(path["screen"].coordinates.grazing, PI / 2, 1e-7);
    EXPECT_NEAR(path["screen"].coordinates.spin, 0, 1e-12) << "its z is up";

    // the source does not stand in the way, and its light goes the same way
    const auto laser = traceBeam(b, {.source = "laser"});
    EXPECT_NEAR(glm::length(laser["laser"].outgoing.forward - path["m1"].outgoing.forward), 0, 1e-12);
    EXPECT_NEAR(glm::length(laser["laser"].outgoing.right - path["m1"].outgoing.right), 0, 1e-12);
    EXPECT_NEAR(laser["screen"].coordinates.distance, 1500, 1e-9);

    // moved later
    b["screen"].pose = path["m1"].after(3000, BeamDirection::Up, PI / 2);
    b["laser"].pose  = path["m1"].after(100);
    EXPECT_NEAR(traceBeam(b, {.source = "laser"})["screen"].coordinates.distance, 2900, 1e-9);

    // the beam passes a screen that is seen from its edge
    b["screen"].pose = path["m1"].after(3000);
    EXPECT_TRUE(traceBeam(b, {.source = "o0"}).hitsOn("screen").empty());
}

/// Behind any mirrors the beam misses a screen whose angle was forgotten, also one without end: round-off must not let it cross the screen far
/// away. It can cross such a screen before the last mirror, though
TEST(Pipeline_TraceBeam, ScreenAlongTheBeam) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> unit(0, 1);
    for (int run = 0; run < 300; ++run) {
        auto b    = beamlineOf({pointSource(1)});
        auto last = b.objects.back().name;
        for (int i = 0; i <= run % 4; ++i)
            last = add(b, flatMirror(), traceBeam(b)[last].after(500 + 3000 * unit(rng), 2 * PI * unit(rng), 0.01 + 0.05 * unit(rng)));
        const auto alongIt = add(b, screen(), traceBeam(b)[last].after(1000 + 2000 * unit(rng)));

        ASSERT_EQ(traceBeam(b).hits.back().name, last);
        ASSERT_TRUE(eventsAt(trace(b, DeviceType::CpuSerial), alongIt).empty());
    }
}

/// a quaternion turns against the axes of the beam: without a turn an element lies along it
TEST(Pipeline_TraceBeam, TurnedByAQuaternion) {
    auto b = beamlineOf({divergentSource()});
    b.add("m1", flatMirror(), traceBeam(b)["o0"].after(1000, BeamDirection::Right, 3 * DEGREE));
    const auto m1 = traceBeam(b)["m1"];

    const auto x = glm::dvec3(1, 0, 0), y = glm::dvec3(0, 1, 0), z = glm::dvec3(0, 0, 1);
    const auto expectSamePose = [](const Pose& a, const Pose& e) {
        for (int i = 0; i < 4; ++i) EXPECT_NEAR(glm::length(toTransform(a)[i] - toTransform(e)[i]), 0, 1e-11);
    };
    // lifted by 2 degrees, which is against the right hand rule, and then turned about the beam
    const auto lift = glm::angleAxis(-2 * DEGREE, x), turn = glm::angleAxis(30 * DEGREE, z);
    expectSamePose(m1.after(500, lift), m1.after(500, BeamDirection::Up, 2 * DEGREE));
    expectSamePose(m1.after(500, turn * lift), m1.after(500, BeamDirection::Up + 30 * DEGREE, 2 * DEGREE));
    // the spin comes first, about the normal, and clockwise seen from the front: against the right hand rule, too
    const auto spin = glm::angleAxis(-10 * DEGREE, y);
    expectSamePose(m1.after(500, lift * spin), m1.after(500, BeamDirection::Up, 2 * DEGREE, 10 * DEGREE));
    expectSamePose(m1.after(500, turn * lift * spin), m1.after(500, 30 * DEGREE, 2 * DEGREE, 10 * DEGREE));
    expectSamePose(m1.after(500, glm::dquat(1, 0, 0, 0)), m1.after(500));

    EXPECT_THROW(m1.after(500, 2.0 * lift), InvalidInputError) << "no rotation";
    EXPECT_THROW(m1.after(std::nullopt, lift), InvalidInputError);
}

//////////////////////////////////////////////////////////////
// where no light goes on
//////////////////////////////////////////////////////////////

/// Behind a blade or a back the ray goes straight on, so that elements can be placed there, but blocked from then on
TEST(Pipeline_TraceBeam, GoesOnBlocked) {
    for (const bool back : {false, true}) {
        SCOPED_TRACE(back ? "the back of a mirror" : "the blade of a slit");
        auto b        = beamlineOf({divergentSource()});
        const auto s1 = addToBeam(b, screen(), {.distance = 1000, .grazing = PI / 2});
        const auto in = back ? add(b, flatMirror(), {.position = {0, 0, 1500}, .pitch = -10 * DEGREE})
                             : addToBeam(b, element(SlitBehavior{RectArea{1, 1}, std::nullopt}), {.distance = 500, .grazing = PI / 2, .hitZ = 3});
        const auto s2 = addToBeam(b, screen(), {.distance = 500, .grazing = PI / 2});

        const auto path = traceBeam(b);
        EXPECT_EQ(namesOf(path), (Names{s1, in, s2}));
        EXPECT_FALSE(path[s1].blocked);
        EXPECT_TRUE(path[in].blocked);
        EXPECT_TRUE(path[s2].blocked);
        EXPECT_NEAR(glm::length(endOf(path).position - glm::dvec3(0, 0, 2000)), 0, 1e-9);
        EXPECT_EQ(path.ending, BeamEnding::NothingAhead);
    }
}

/// an order that does not exist has no way to go on: the ray is blocked, and there is no end to place anything at
TEST(Pipeline_TraceBeam, NoSuchOrder) {
    auto b          = beamlineOf({divergentSource(400)});
    const auto g    = addToBeam(b, grating(-100), {.distance = 1000, .grazing = 2 * DEGREE});
    const auto path = traceBeam(b);
    EXPECT_EQ(path.ending, BeamEnding::NoSuchOrder);
    EXPECT_TRUE(path[g].blocked);
    EXPECT_THROW(path[g].focus(), InvalidInputError);
    EXPECT_THROW(path[g].after(100), InvalidInputError);
}

/// the camera stands beside the beam, but in the list before the sample
TEST(Pipeline_TraceBeam, MissedAndTheSequentialEnd) {
    auto b = beamlineOf({divergentSource()});
    addToBeam(b, flatMirror(), {.distance = 1000, .grazing = 2 * DEGREE});
    const auto camera = add(b, screen(RectArea{50, 50}), {.position = {300, 0, 1500}, .pitch = PI / 2});
    const auto sample = addToBeam(b, screen(), {.distance = 1000, .grazing = PI / 2});
    const auto path   = traceBeam(b);
    EXPECT_EQ(path.missed, Names{camera});
    EXPECT_EQ(path.sequentialEnd, camera);
    EXPECT_NO_THROW(path[sample]);
    EXPECT_THROW(path[camera], InvalidInputError);

    // sequential tracing agrees
    const auto rays = trace(b, DeviceType::CpuSerial);
    EXPECT_TRUE(eventsAt(rays, camera).empty());
    EXPECT_TRUE(eventsAt(rays, sample).empty());
}

/// without end, a mirror crosses the beam somewhere else. A whole ball has an end
TEST(Pipeline_TraceBeam, WhatDeflectsNeedsAnArea) {
    auto b = beamlineOf({divergentSource()});
    addToBeam(b, flatMirror(UnlimitedArea{}), {.distance = 1000, .grazing = 2 * DEGREE});
    EXPECT_THROW(traceBeam(b), InvalidInputError);
    EXPECT_THROW(traceBeamAll(b), InvalidInputError);

    auto ball = beamlineOf({divergentSource()});
    add(ball, element(MirrorBehavior{materials::bulk::Au, {}}, UnlimitedArea{}, sphere(-10)), {.position = {0, 5, 100}});
    EXPECT_EQ(traceBeam(ball).hits.size(), 1u);
}

/// at a zone plate with an additional order 0, the light takes two ways
TEST(Pipeline_TraceBeam, AllWaysOfAZonePlate) {
    const auto rzp   = RzpBehavior{.imageType                         = 0,
                                   .rzpType                           = 0,
                                   .derivationMethod                  = 0,
                                   .designDiffractionOrder            = -1,
                                   .diffractionOrder                  = -1,
                                   .additionalOrder                   = 1,
                                   .designWavelength                  = 1.2398419843320026,
                                   .fresnelZOffset                    = 0,
                                   .designSagittalEntranceArmLength   = 1000,
                                   .designSagittalExitArmLength       = 1000,
                                   .designMeridionalEntranceArmLength = 1000,
                                   .designMeridionalExitArmLength     = 1000,
                                   .designAlphaAngle                  = 0.04,
                                   .designBetaAngle                   = 0.02};
    auto b           = beamlineOf({divergentSource(1000)});
    const auto plate = addToBeam(b, element(rzp, RectArea{20, 100}), {.distance = 1000, .grazing = 0.04});
    const auto all   = traceBeamAll(b);
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].choose.at(plate), -1);
    EXPECT_EQ(all[1].choose.at(plate), 0);
    EXPECT_NEAR(glm::length(endOf(all[1]).forward - beamDirection(0.08)), 0, 1e-14) << "order 0 reflects";
    EXPECT_NEAR(glm::length(endOf(all[0]).forward - beamDirection(0.06)), 0, 1e-9) << "the design order leaves at the design angle";
}

//////////////////////////////////////////////////////////////
// where the ray starts
//////////////////////////////////////////////////////////////

TEST(Pipeline_TraceBeam, StartsInTheMiddleOfTheSource) {
    auto source      = pointSource(1);
    source.rayOrigin = {
        UniformDistribution{1, 5}, GaussianDistribution{2, 3},
        WeightedValuesDistribution{.values = {0, 4}, .weights = WeightedValuesDistribution::Weighted{.weights = {1, 3}, .smooth = false}}};
    EXPECT_NEAR(glm::length(traceBeam(beamlineOf({source})).start.outgoing.position - glm::dvec3(1, 2, 3)), 0, 1e-15);

    // density 0 at 0 and 1 at 3: a triangle, its centre of mass at 2
    source.rayOrigin = {
        WeightedValuesDistribution{.values = {0, 3}, .weights = WeightedValuesDistribution::Weighted{.weights = {0, 1}, .smooth = true}}, 0.0, 0.0};
    EXPECT_NEAR(traceBeam(beamlineOf({source})).start.outgoing.position.x, 2, 1e-15);

    source.rayOrigin                 = {0.0, 0.0, 0.0};
    source.rayAngle                  = {0.1, -0.2};
    source.originShiftAlongDirection = -100;
    const auto direction             = glm::dvec3(std::cos(0.2) * std::sin(0.1), std::sin(0.2), std::cos(0.2) * std::cos(0.1));
    const auto start                 = traceBeam(beamlineOf({source})).start.outgoing;
    EXPECT_NEAR(glm::length(start.forward - direction), 0, 1e-15);
    EXPECT_NEAR(glm::length(start.position + 100.0 * direction), 0, 1e-13);

    ProductSource product{};
    product.numRaysPerCombination = 1;
    product.rayOrigin             = {LinSpaceDistribution{std::nullopt, 1, 4, 7}, LinSpaceDistribution{std::nullopt, 5, 9, 1}, 0.0};
    product.rayAngle              = {0.0, 0.0};
    product.rayEnergy             = 100.0;
    EXPECT_NEAR(glm::length(traceBeam(beamlineOf({product})).start.outgoing.position - glm::dvec3(2.5, 5, 0)), 0, 1e-15)
        << "a single sample is `from`";
}

/// the middle of a band is an energy of the source, that of a list is not
TEST(Pipeline_TraceBeam, AListOfEnergiesHasNoMiddle) {
    const auto endAt = [](const Distribution& energy, const std::optional<double> chosen = {}) {
        auto source      = divergentSource();
        source.rayEnergy = energy;
        auto b           = beamlineOf({source});
        add(b, grating(), {.position = {0, 0, 1000}, .pitch = 2 * DEGREE});
        return endOf(traceBeam(b, {.energy = chosen})).forward;
    };
    const auto at400 = endAt(400.0);
    EXPECT_EQ(endAt(UniformDistribution{400, 50}), at400);
    EXPECT_EQ(endAt(GaussianDistribution{400, 50}), at400);
    EXPECT_EQ(endAt(WeightedValuesDistribution{.values = {400, 400}, .weights = std::nullopt}), at400);
    EXPECT_THROW(endAt(WeightedValuesDistribution{.values = {300, 500}, .weights = std::nullopt}), InvalidInputError);
    EXPECT_EQ(endAt(WeightedValuesDistribution{.values = {300, 500}, .weights = std::nullopt}, 400.0), at400);
    EXPECT_THROW(endAt(400.0, -1.0), InvalidInputError);
}
