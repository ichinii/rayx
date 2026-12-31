// The data of placement.py: where BeamHit::after puts objects, and how the beam runs through them. Prints csv; the first column names the
// figure, the second one its panel:
//   <figure>, <panel>, object, <name>, position, local x, y, z   global [mm], from globalTransform
//   <figure>, <panel>, beam, position                            of every hit, the source first
//   <figure>, <panel>, end, direction                            behind the last hit
#include <cmath>
#include <string>

#include "beamline.h"

namespace {

using rayx::BeamDirection;

constexpr double DEG = PI / 180;

const auto MIRROR   = element(rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}}, rayx::RectArea{50, 110});
const auto DETECTOR = element(rayx::DetectorBehavior{}, rayx::RectArea{70, 70});

/// without the noise of the last digits, so that the file only changes if something does
double rounded(const double v) { return std::round(v * 1e4) / 1e4 + 0.0; }

void print(const std::string& figure, const std::string& panel, const rayx::Beamline& beamline) {
    const auto start = figure + "," + panel + ",";
    for (const auto& child : beamline.objects) {
        const auto m = rayx::globalTransform(child);
        std::printf("%sobject,%s", start.c_str(), child.name.c_str());
        for (const int column : {3, 0, 1, 2}) std::printf(",%g,%g,%g", rounded(m[column].x), rounded(m[column].y), rounded(m[column].z));
        std::printf("\n");
    }
    const auto path     = rayx::traceBeam(beamline, {.source = "source"});
    const auto row      = [&](const char* kind, const dvec3& v) {
        std::printf("%s%s,%g,%g,%g\n", start.c_str(), kind, rounded(v.x), rounded(v.y), rounded(v.z));
    };
    row("beam", path.start.outgoing.position);
    for (const auto& hit : path.hits) row("beam", hit.outgoing.position);
    row("end", (path.hits.empty() ? path.start : path.hits.back()).outgoing.forward);
}

/// one object, 100 mm behind the source, turned by these angles
void one(const std::string& figure, const std::string& panel, const rayx::Object& object, const double direction = 0, const double grazing = 0,
         const double spin = 0) {
    auto beamline = rayx::Beamline{};
    beamline.add("source", pointSource(1, 100.0));
    beamline.add("object", object, rayx::traceBeam(beamline)["source"].after(100, direction, grazing, spin));
    print(figure, panel, beamline);
}

/// the beamline of docs/guide/beam.md, but short and with angles that can be seen
void steps() {
    auto beamline = rayx::Beamline{};
    beamline.add("source", pointSource(1, 100.0));
    print("steps", "1", beamline);
    beamline.add("m1", MIRROR, rayx::traceBeam(beamline)["source"].after(200, BeamDirection::Up, 15 * DEG));
    print("steps", "2", beamline);
    beamline.add("m2", MIRROR, rayx::traceBeam(beamline)["m1"].after(150, BeamDirection::Left, 15 * DEG));
    print("steps", "3", beamline);
    beamline.add("detector", DETECTOR, rayx::traceBeam(beamline)["m2"].after(130, BeamDirection::Up, 90 * DEG));
    print("steps", "4", beamline);
}

}  // unnamed namespace

int main() {
    // the angles one after the other
    one("angles", "0", DETECTOR);
    one("angles", "1", DETECTOR, -40 * DEG);
    one("angles", "2", DETECTOR, -40 * DEG, 25 * DEG);
    one("angles", "3", DETECTOR, -40 * DEG, 25 * DEG, 40 * DEG);

    // what they do to each kind of object
    one("mirror", "up", MIRROR, BeamDirection::Up, 13 * DEG);
    one("mirror", "right", MIRROR, BeamDirection::Right, 13 * DEG);
    one("detector", "without", DETECTOR);
    one("detector", "across", DETECTOR, BeamDirection::Up, 90 * DEG);
    const auto slit = element(rayx::SlitBehavior{.slitArea = rayx::RectArea{36, 10}, .beamstopArea = std::nullopt}, rayx::RectArea{80, 60});
    one("slit", "up", slit, BeamDirection::Up, 90 * DEG);
    one("slit", "turned", slit, 30 * DEG, 90 * DEG);
    one("source", "along", pointSource(1, 100.0));
    one("source", "tilted", pointSource(1, 100.0), BeamDirection::Up, 30 * DEG);

    steps();
}
