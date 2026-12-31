/**
 *  @file
 *  @brief Names and places of the objects of a beamline, and finding events by these names.
 */

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "support/BeamSetup.h"

using namespace rayx;
using namespace rayx::test;

namespace {

Names namesOf(const Beamline& b) {
    Names names;
    for (const auto& child : b.objects) names.push_back(child.name);
    return names;
}

}  // namespace

TEST(Component_Beamline, AddAndFind) {
    Beamline b;
    b.add("source", pointSource(1));
    b.add("screen", screen(), {.position = {0, 0, 2000}});
    b.add("m2", flatMirror(), {}, {.after = "source"});
    b.add("m1", flatMirror(), {}, {.index = 1});
    b.add("camera", screen(), {}, {.after = "screen"});
    EXPECT_EQ(namesOf(b), (Names{"source", "m1", "m2", "screen", "camera"}));

    EXPECT_EQ(b["screen"].pose.position.z, 2000);
    b["screen"].pose.position.z = 3000;
    EXPECT_EQ(b.objects[3].pose.position.z, 3000);
}

TEST(Component_Beamline, NamesAreValidAndUnique) {
    Beamline b;
    b.add("m1", flatMirror());
    for (const char* name : {"", "M1", "m 1", "mono/m1", "m-1", "\xc3\xa4"}) EXPECT_THROW(b.add(name, flatMirror()), InvalidInputError) << name;
    EXPECT_THROW(b.add("m1", flatMirror()), InvalidInputError) << "taken";
    EXPECT_THROW(b.add("m2", flatMirror(), {}, {.after = "m3"}), InvalidInputError);
    EXPECT_THROW(b.add("m2", flatMirror(), {}, {.index = 2}), InvalidInputError);
    EXPECT_THROW(b.add("m2", flatMirror(), {}, {.after = "m1", .index = 0}), InvalidInputError);
    EXPECT_THROW(b["m2"], InvalidInputError);
    EXPECT_EQ(b.objects.size(), 1u) << "nothing changed";

    // written past `add`, a name is checked before tracing
    auto twice            = beamlineOf({pointSource(1), screen()});
    twice.objects[1].name = "o0";
    EXPECT_THROW(trace(twice, DeviceType::CpuSerial), InvalidInputError);
    EXPECT_THROW(traceBeam(twice), InvalidInputError);
}

/// offset and misalignment act along the object's own axes, one after the other
TEST(Component_Beamline, PlannedAndActualPlace) {
    // turned head on, local y points against the beam and local z up
    const auto child = Child{.name         = "screen",
                             .object       = screen(),
                             .pose         = {.position = {0, 0, 1000}, .pitch = PI / 2},
                             .offset       = {.position = {0, 0, 5}, .yaw = PI / 2},
                             .misalignment = {.position = {0, 0, 1}}};
    EXPECT_NEAR(glm::length(glm::dvec3(globalTransform(child, false)[3]) - glm::dvec3(0, 0, 1000)), 0, 1e-12);
    // 5 up, and after the quarter turn about the normal, local z is the old local x
    EXPECT_NEAR(glm::length(glm::dvec3(globalTransform(child)[3]) - glm::dvec3(1, 5, 1000)), 0, 1e-12);
}

TEST(Component_Beamline, EventsByName) {
    Rays rays;
    rays.objectNames = {"source", "m1", "screen"};
    rays.objectId    = {0, 1, 0, 2, 1};
    rays.positionX   = {1, 2, 3, 4, 5};
    const auto m1    = rays["m1"];
    EXPECT_EQ(m1.positionX, (std::vector<double>{2, 5}));
    EXPECT_EQ(m1.objectId, (std::vector<int>{1, 1}));
    EXPECT_EQ(m1.objectNames, rays.objectNames);
    EXPECT_TRUE(m1.positionY.empty()) << "what was not recorded still is not";
    EXPECT_THROW(rays["m2"], InvalidInputError);

    rays.objectId.clear();
    EXPECT_THROW(rays["m1"], InvalidInputError) << "OBJECT_ID was not recorded";
}
