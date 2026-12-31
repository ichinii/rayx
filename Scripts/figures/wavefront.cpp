// The traced data of wavefront.py. Prints csv; the first column names the trace:
//   nonsequential, sequential: path_id, object_id, event_type, global y, z of ten rays, in the order of the result
//   threads: path_event_id, object_id, number of events, of 10000 rays, non-sequentially
#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#include "beamline.h"

namespace {

constexpr double DEG = PI / 180;

/// two mirrors that face each other, a slit and a detector
rayx::Beamline scene(const rayx::ProductSource& source) {
    const auto mirror   = element(rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}}, rayx::RectArea{20, 100});
    const auto slit     = element(rayx::SlitBehavior{.slitArea = rayx::RectArea{20, 12}, .beamstopArea = std::nullopt}, rayx::RectArea{40, 30});
    const auto detector = element(rayx::DetectorBehavior{}, rayx::RectArea{40, 28});
    return rayx::Beamline{{{"source", source, {.position = {0, 0, -20}}},
                           {"m1", mirror, {.position = {0, -10, 50}}},
                           {"m2", mirror, {.position = {0, 10, 50}, .roll = 180 * DEG}},
                           {"slit", slit, {.position = {0, 0, 125}, .pitch = 90 * DEG}},
                           {"detector", detector, {.position = {0, 0, 150}, .pitch = 90 * DEG}}}};
}

rayx::ProductSource fan(const rayx::ProductDistribution& psi) {
    return {
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {0.0, psi},
        .rayEnergy                 = 100.0,
        .polarization              = {1.0, 0.0},
    };
}

rayx::Rays trace(const rayx::Beamline& beamline, const rayx::TraceMode& mode) {
    return rayx::Tracer().trace(
        beamline,
        {.seed = 1, .traceMode = mode, .recordedObjects = std::nullopt, .attrRecordMask = rayx::RayAttrMask::All, .maxBatchSize = std::nullopt});
}

void printRows(const char* name, const rayx::Beamline& beamline, const rayx::Rays& rays) {
    for (int i = 0; i < rays.size(); ++i) {
        const auto position =
            rayx::globalTransform(beamline.objects[rays.objectId[i]]) * glm::dvec4(rays.positionX[i], rays.positionY[i], rays.positionZ[i], 1);
        std::printf("%s,%d,%d,%d,%.3f,%.3f\n", name, rays.pathId[i], rays.objectId[i], static_cast<int>(rays.eventType[i]), position.y, position.z);
    }
}

}  // namespace

int main() {
    // in no particular order, as the rays of a random source
    auto angles = std::vector<double>{0.02, -0.22, 0.30, -0.45, -0.12, 0.40, -0.30, 0.16, -0.36, 0.10};
    std::ranges::transform(angles, angles.begin(), [](const double slope) { return -std::atan(slope); });  // a positive psi points down

    const auto beamline = scene(fan(rayx::ValuesDistribution{std::nullopt, angles}));
    printRows("nonsequential", beamline, trace(beamline, rayx::TraceModeNonSequential{}));
    printRows("sequential", beamline, trace(beamline, rayx::TraceModeSequential{}));

    const auto steepest = std::atan(0.45);
    const auto rays     = trace(scene(fan(rayx::LinSpaceDistribution{std::nullopt, -steepest, steepest, 10000})), rayx::TraceModeNonSequential{});
    auto count          = std::map<std::pair<int, int>, int>{};
    for (int i = 0; i < rays.size(); ++i) ++count[{rays.pathEventId[i], rays.objectId[i]}];
    for (const auto& [key, n] : count) std::printf("threads,%d,%d,%d\n", key.first, key.second, n);
}
