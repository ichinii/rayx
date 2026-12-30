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
    const auto& ray        = path.start;
    auto source            = pointSource(1, energy);
    source.globalTransform = glm::dmat4(glm::dvec4(ray.right, 0), glm::dvec4(ray.up(), 0), glm::dvec4(ray.forward, 0), glm::dvec4(ray.position, 1));
    beamline.objects[*path.source] = source;

    for (auto& object : beamline.objects)
        if (auto* e = std::get_if<SurfaceElement>(&object)) e->slopeError = {0, 0};
    // a slit that lets the ray pass diffracts it, which traceBeam does not
    for (const auto& hit : path.hits) {
        auto& e = std::get<SurfaceElement>(beamline.objects[hit.objectId]);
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
        ASSERT_EQ(rays.objectId[e], hit.objectId) << "hit " << k << "\n" << path;
        ASSERT_NEAR(glm::length(position(rays, e) - hit.localPosition), 0, tolerance) << "hit " << k << "\n" << path;
        if (k == reached) {
            const bool noOrder = path.ending == BeamEnding::NoSuchOrder && k + 1 == path.hits.size();
            ASSERT_EQ(rays.eventType[e], noOrder ? EventType::BeyondHorizon : EventType::Absorbed) << "hit " << k << "\n" << path;
        } else {
            ASSERT_EQ(rays.eventType[e], EventType::HitElement) << "hit " << k << "\n" << path;
        }
        const auto& m = std::get<SurfaceElement>(setup.objects[hit.objectId]).globalTransform;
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
        Beamline b{{divergentSource(energy)}};
        const int n = 2 + pick(5);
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
            for (std::size_t i = 1; i < b.objects.size(); ++i) {
                auto& m = std::get<SurfaceElement>(b.objects[i]).globalTransform;
                m       = m * toTransform({.position = 2.0 * glm::dvec3(unit(rng), unit(rng), unit(rng)),
                                           .roll     = 0.01 * unit(rng),
                                           .pitch    = (pick(8) == 0 ? 1.0 : 0.01) * unit(rng),
                                           .yaw      = 0.01 * unit(rng)});
            }

        const auto path = traceBeam(b);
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
    Beamline b{{divergentSource()}};
    const int id    = add(b, element(MirrorBehavior{materials::bulk::Au, {}}, RectArea{50, 190}, cylinder(CylinderDirection::Meridional, 100)),
                          {.position = {0, 45, 200 + 100 * std::sin(60 * DEGREE)}, .pitch = 60 * DEGREE});
    const auto path = traceBeam(b);
    EXPECT_EQ(path.hits.size(), 4u) << path;
    for (const auto& hit : path.hits) EXPECT_EQ(hit.objectId, id);
    expectSameWay(b, path, 400, false, 1e-9);
}

/// The imported RAY-UI beamlines, along their listed elements, as sequential tracing. Their elements mostly have no area to find a way by
TEST(Pipeline_TraceBeam, SameWayAsTheTracerThroughImportedBeamlines) {
    int compared = 0;
    for (const auto& entry : std::filesystem::directory_iterator(reference::input(""))) {
        if (entry.path().extension() != ".rml") continue;
        SCOPED_TRACE(entry.path().filename().string());
        Beamline b;
        try {
            b = importRml(entry.path());
        } catch (const Error&) { continue; }
        int sources = 0;
        for (const auto& object : b.objects) sources += isSource(object);
        if (sources != 1 || entry.path().filename() == "ObjectsOutOfOrder.rml") continue;

        const auto path = traceBeam(b, {.energy = 500.0, .path = listedPath(b)});
        // on a given path the ray hits elements beside their area, which a Tracer's ray misses
        const auto end = path.sequentialEnd;
        if (end) std::cout << entry.path().filename().string() << ": a sequential trace ends at object " << *end << "\n" << path;
        if (end) continue;
        expectSameWay(b, path, 500, true, 1e-7);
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
    Beamline b{{divergentSource()}};
    const int m1 = addToBeam(b, flatMirror(), {.distance = 10000, .direction = BeamDirection::Up, .grazing = 2 * DEGREE});
    const int s  = addToBeam(b, screen(), {.distance = 2000});

    const auto path = traceBeam(b);
    EXPECT_EQ(idsOf(path), (std::vector<int>{m1, s}));
    EXPECT_NEAR(path.at(m1).coordinates.grazing, 2 * DEGREE, 1e-14);
    EXPECT_NEAR(glm::length(path.end().forward - beamDirection(4 * DEGREE)), 0, 1e-14);
    EXPECT_NEAR(glm::length(path.end().right - glm::dvec3(1, 0, 0)), 0, 1e-14);
    EXPECT_TRUE(path.missed.empty());
    EXPECT_FALSE(path.sequentialEnd);

    std::ostringstream table;
    table << path;
    EXPECT_EQ(table.str(), "object 1       10000.0 mm  up        2.0000\nobject 2        2000.0 mm  head on\n");
}

/// after up and right by twice 2 degrees each, the axes are turned about the beam, after right and up they are not (posing.md: by 0.28 degrees)
TEST(Pipeline_TraceBeam, TheAxesTurnAboutTheBeam) {
    const auto endOf = [](const double first, const double second) {
        Beamline b{{pointSource(1)}};
        addToBeam(b, flatMirror(), {.distance = 1000, .direction = first, .grazing = 2 * DEGREE});
        addToBeam(b, flatMirror(), {.distance = 1000, .direction = second, .grazing = 2 * DEGREE});
        return traceBeam(b).end();
    };
    // the angle between `right` and the horizontal plane
    EXPECT_NEAR(std::asin(endOf(BeamDirection::Up, BeamDirection::Right).right.y) / DEGREE, -0.28, 0.005);
    EXPECT_NEAR(endOf(BeamDirection::Right, BeamDirection::Up).right.y, 0, 1e-15);
}

/// order 0 goes elsewhere, and `choose` follows it. An absorber stands there, and a mirror moved into the way sends the ray off
TEST(Pipeline_TraceBeam, ChoosingAnOrder) {
    Beamline b{{divergentSource(400)}};
    const int g     = addToBeam(b, grating(), {.distance = 10000, .grazing = 2 * DEGREE});
    const int s     = addToBeam(b, screen(), {.distance = 1000});
    const auto zero = BeamParams{.choose = {{g, 0}}};
    const int stop  = add(b, screen(RectArea{20, 20}), traceBeam(b, zero).at(g).outgoing.pose({.distance = 500}));

    EXPECT_EQ(idsOf(traceBeam(b)), (std::vector<int>{g, s}));
    EXPECT_EQ(idsOf(traceBeam(b, zero)), (std::vector<int>{g, stop, s}));
    EXPECT_NEAR(glm::length(traceBeam(b, zero).at(g).outgoing.forward - beamDirection(4 * DEGREE)), 0, 1e-14) << "order 0 reflects";

    add(b, flatMirror(), traceBeam(b, zero).at(g).outgoing.pose({.distance = 300, .grazing = 5 * DEGREE}));
    EXPECT_EQ(idsOf(traceBeam(b, {.choose = {{g, 0}}, .path = std::vector{g, stop}})), (std::vector<int>{g, stop}));

    EXPECT_THROW(traceBeam(b, {.choose = {{s, 0}}}), InvalidInputError) << "a screen does not divide the beam";
    EXPECT_THROW(traceBeam(b, {.choose = {{0, 0}}}), InvalidInputError) << "a source";
    EXPECT_THROW(traceBeam(b, {.choose = {{99, 0}}}), InvalidInputError) << "no object";
}

/// both sources reach the sample, the second one by a mirror placed with `toward`
TEST(Pipeline_TraceBeam, TwoSources) {
    Beamline b{{divergentSource(400)}};
    addToBeam(b, flatMirror(), {.distance = 5000, .grazing = 1 * DEGREE});
    const int sample = addToBeam(b, screen(RectArea{50, 50}), {.distance = 5000});

    auto second            = divergentSource(700);
    second.globalTransform = toTransform({.position = {500, 0, 0}});
    b.objects.emplace_back(second);
    const int laser = static_cast<int>(b.objects.size()) - 1;
    EXPECT_THROW(traceBeam(b), InvalidInputError) << "which source?";
    EXPECT_THROW(traceBeam(b, {.source = sample}), InvalidInputError) << "no source";

    const auto ray    = traceBeam(b, {.source = laser}).end();
    const auto target = glm::dvec3(std::get<SurfaceElement>(b.objects[sample]).globalTransform[3]);
    const int mirror  = add(b, flatMirror(), ray.pose(ray.toward(target, 5000)));
    const auto path   = traceBeam(b, {.source = laser});
    EXPECT_EQ(idsOf(path), (std::vector<int>{mirror, sample}));
    // as in the proposal
    EXPECT_NEAR(path.at(mirror).coordinates.direction / DEGREE, 70.76, 0.005);
    EXPECT_NEAR(path.at(mirror).coordinates.grazing / DEGREE, 3.0248, 5e-5);
    EXPECT_NEAR(path.at(sample).coordinates.distance, 5024.9, 0.05);
    EXPECT_NEAR(path.at(sample).coordinates.hitX, 0, 1e-9);
    EXPECT_NEAR(path.at(sample).coordinates.hitZ, 0, 1e-9);

    const auto all = traceBeamAll(b);
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].source, 0);
    EXPECT_EQ(all[1].source, laser);
    EXPECT_TRUE(path.missed.empty()) << "what the other source's ray hits is not missed";
}

/// four mirrors at 45 degrees send the beam round and round: it has no end, but each mirror is found
TEST(Pipeline_TraceBeam, InCircles) {
    Beamline b{{divergentSource()}};
    std::vector<int> mirrors;
    for (const double distance : {500.0, 1000.0, 1000.0, 1000.0})
        mirrors.push_back(addToBeam(b, flatMirror(RectArea{100, 100}), {.distance = distance, .direction = BeamDirection::Right, .grazing = PI / 4}));
    const auto path = traceBeam(b);
    EXPECT_EQ(path.ending, BeamEnding::MaxHits);
    EXPECT_EQ(path.hits.size(), 1000u);
    EXPECT_THROW(path.end(), InvalidInputError);
    EXPECT_THROW(path.focus(), InvalidInputError);
    for (const int m : mirrors) EXPECT_NEAR(path.at(m).coordinates.grazing, PI / 4, 1e-12);
}

/// a group on its own has no source: the ray enters at the origin along z. Here a pair of mirrors, the first one at the origin
TEST(Pipeline_TraceBeam, WithoutASource) {
    Beamline kb;
    const int m1 = addToBeam(kb, flatMirror(), {.distance = 0, .direction = BeamDirection::Up, .grazing = 1 * DEGREE});
    const int m2 = addToBeam(kb, flatMirror(), {.distance = 500, .direction = BeamDirection::Right, .grazing = 1 * DEGREE});
    EXPECT_EQ(idsOf(traceBeam(kb)), (std::vector<int>{m1, m2}));
    EXPECT_FALSE(traceBeam(kb).source);

    add(kb, grating(), traceBeam(kb).end().pose({.distance = 500, .grazing = 2 * DEGREE}));
    EXPECT_THROW(traceBeam(kb), InvalidInputError) << "a grating needs an energy";
    EXPECT_EQ(traceBeam(kb, {.energy = 400.0}).hits.size(), 3u);
}

/// elements at the same place are all hit, each once
TEST(Pipeline_TraceBeam, AtTheSamePlace) {
    Beamline b{{divergentSource()}};
    const int s1    = addToBeam(b, screen(), {.distance = 1000});
    const int s2    = addToBeam(b, screen(), {.distance = 0});
    const int m     = addToBeam(b, flatMirror(), {.distance = 0, .grazing = 2 * DEGREE});
    const auto path = traceBeam(b);
    ASSERT_EQ(path.hits.size(), 3u) << path;
    for (const int id : {s1, s2, m}) EXPECT_NO_THROW(path.at(id));
}

//////////////////////////////////////////////////////////////
// where no light goes on
//////////////////////////////////////////////////////////////

/// Behind a blade or a back the ray goes straight on, so that elements can be placed there, but blocked from then on
TEST(Pipeline_TraceBeam, GoesOnBlocked) {
    for (const bool back : {false, true}) {
        SCOPED_TRACE(back ? "the back of a mirror" : "the blade of a slit");
        Beamline b{{divergentSource()}};
        const int s1 = addToBeam(b, screen(), {.distance = 1000});
        const int in = back ? add(b, flatMirror(), {.position = {0, 0, 1500}, .pitch = -10 * DEGREE})
                            : addToBeam(b, element(SlitBehavior{RectArea{1, 1}, std::nullopt}), {.distance = 500, .hitZ = 3});
        const int s2 = addToBeam(b, screen(), {.distance = 500});

        const auto path = traceBeam(b);
        EXPECT_EQ(idsOf(path), (std::vector<int>{s1, in, s2}));
        EXPECT_FALSE(path.at(s1).blocked);
        EXPECT_TRUE(path.at(in).blocked);
        EXPECT_TRUE(path.at(s2).blocked);
        EXPECT_NEAR(glm::length(path.end().position - glm::dvec3(0, 0, 2000)), 0, 1e-9);
        EXPECT_EQ(path.ending, BeamEnding::NothingAhead);
    }
}

/// an order that does not exist has no way to go on: the ray is blocked, and there is no end to place anything at
TEST(Pipeline_TraceBeam, NoSuchOrder) {
    Beamline b{{divergentSource(400)}};
    const int g     = addToBeam(b, grating(-100), {.distance = 1000, .grazing = 2 * DEGREE});
    const auto path = traceBeam(b);
    EXPECT_EQ(path.ending, BeamEnding::NoSuchOrder);
    EXPECT_TRUE(path.at(g).blocked);
    EXPECT_FALSE(path.at(g).focus);
    EXPECT_THROW(path.end(), InvalidInputError);
}

/// the camera stands beside the beam, but in the list before the sample
TEST(Pipeline_TraceBeam, MissedAndTheSequentialEnd) {
    Beamline b{{divergentSource()}};
    addToBeam(b, flatMirror(), {.distance = 1000, .grazing = 2 * DEGREE});
    const int camera = add(b, screen(RectArea{50, 50}), {.position = {300, 0, 1500}, .pitch = PI / 2});
    const int sample = addToBeam(b, screen(), {.distance = 1000});
    const auto path  = traceBeam(b);
    EXPECT_EQ(path.missed, std::vector<int>{camera});
    EXPECT_EQ(path.sequentialEnd, camera);
    EXPECT_NO_THROW(path.at(sample));
    EXPECT_THROW(path.at(camera), InvalidInputError);

    // sequential tracing agrees
    const auto rays = trace(b, DeviceType::CpuSerial);
    EXPECT_TRUE(eventsAt(rays, camera).empty());
    EXPECT_TRUE(eventsAt(rays, sample).empty());
}

/// without end, a mirror crosses the beam somewhere else. A whole ball has an end
TEST(Pipeline_TraceBeam, WhatDeflectsNeedsAnArea) {
    Beamline b{{divergentSource()}};
    const int m = addToBeam(b, flatMirror(UnlimitedArea{}), {.distance = 1000, .grazing = 2 * DEGREE});
    EXPECT_THROW(traceBeam(b), InvalidInputError);
    EXPECT_THROW(traceBeamAll(b), InvalidInputError);
    EXPECT_EQ(idsOf(traceBeam(b, {.path = listedPath(b)})), std::vector<int>{m});

    Beamline ball{{divergentSource()}};
    add(ball, element(MirrorBehavior{materials::bulk::Au, {}}, UnlimitedArea{}, sphere(-10)), {.position = {0, 5, 100}});
    EXPECT_EQ(traceBeam(ball).hits.size(), 1u);
}

/// at a zone plate with an additional order 0, the light takes two ways
TEST(Pipeline_TraceBeam, AllWaysOfAZonePlate) {
    const auto rzp = RzpBehavior{.imageType                         = 0,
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
    Beamline b{{divergentSource(1000)}};
    const int plate = addToBeam(b, element(rzp, RectArea{20, 100}), {.distance = 1000, .grazing = 0.04});
    const auto all  = traceBeamAll(b);
    ASSERT_EQ(all.size(), 2u);
    EXPECT_EQ(all[0].choose.at(plate), -1);
    EXPECT_EQ(all[1].choose.at(plate), 0);
    EXPECT_NEAR(glm::length(all[1].end().forward - beamDirection(0.08)), 0, 1e-14) << "order 0 reflects";
    EXPECT_NEAR(glm::length(all[0].end().forward - beamDirection(0.06)), 0, 1e-9) << "the design order leaves at the design angle";
}

//////////////////////////////////////////////////////////////
// where the ray starts
//////////////////////////////////////////////////////////////

TEST(Pipeline_TraceBeam, StartsInTheMiddleOfTheSource) {
    auto source      = pointSource(1);
    source.rayOrigin = {
        UniformDistribution{1, 5}, GaussianDistribution{2, 3},
        WeightedValuesDistribution{.values = {0, 4}, .weights = WeightedValuesDistribution::Weighted{.weights = {1, 3}, .smooth = false}}};
    EXPECT_NEAR(glm::length(traceBeam({{source}}).start.position - glm::dvec3(1, 2, 3)), 0, 1e-15);

    // density 0 at 0 and 1 at 3: a triangle, its centre of mass at 2
    source.rayOrigin = {
        WeightedValuesDistribution{.values = {0, 3}, .weights = WeightedValuesDistribution::Weighted{.weights = {0, 1}, .smooth = true}}, 0.0, 0.0};
    EXPECT_NEAR(traceBeam({{source}}).start.position.x, 2, 1e-15);

    source.rayOrigin                 = {0.0, 0.0, 0.0};
    source.rayAngle                  = {0.1, -0.2};
    source.originShiftAlongDirection = -100;
    const auto direction             = glm::dvec3(std::cos(0.2) * std::sin(0.1), std::sin(0.2), std::cos(0.2) * std::cos(0.1));
    const auto start                 = traceBeam({{source}}).start;
    EXPECT_NEAR(glm::length(start.forward - direction), 0, 1e-15);
    EXPECT_NEAR(glm::length(start.position + 100.0 * direction), 0, 1e-13);

    ProductSource product{};
    product.globalTransform       = glm::dmat4(1.0);
    product.numRaysPerCombination = 1;
    product.rayOrigin             = {LinSpaceDistribution{std::nullopt, 1, 4, 7}, LinSpaceDistribution{std::nullopt, 5, 9, 1}, 0.0};
    product.rayAngle              = {0.0, 0.0};
    product.rayEnergy             = 100.0;
    EXPECT_NEAR(glm::length(traceBeam({{product}}).start.position - glm::dvec3(2.5, 5, 0)), 0, 1e-15) << "a single sample is `from`";
}

/// the middle of a band is an energy of the source, that of a list is not
TEST(Pipeline_TraceBeam, AListOfEnergiesHasNoMiddle) {
    const auto endAt = [](const Distribution& energy, const std::optional<double> chosen = {}) {
        auto source      = divergentSource();
        source.rayEnergy = energy;
        Beamline b{{source}};
        add(b, grating(), {.position = {0, 0, 1000}, .pitch = 2 * DEGREE});
        return traceBeam(b, {.energy = chosen}).end().forward;
    };
    const auto at400 = endAt(400.0);
    EXPECT_EQ(endAt(UniformDistribution{400, 50}), at400);
    EXPECT_EQ(endAt(GaussianDistribution{400, 50}), at400);
    EXPECT_EQ(endAt(WeightedValuesDistribution{.values = {400, 400}, .weights = std::nullopt}), at400);
    EXPECT_THROW(endAt(WeightedValuesDistribution{.values = {300, 500}, .weights = std::nullopt}), InvalidInputError);
    EXPECT_EQ(endAt(WeightedValuesDistribution{.values = {300, 500}, .weights = std::nullopt}, 400.0), at400);
    EXPECT_THROW(endAt(400.0, -1.0), InvalidInputError);
}
