// The traced data of performance.py: a telescope whose main mirror has 18 parts and sends the light to a second one, as an example of a beam that
// splits. Prints csv; the first column names the data:
//   part: x, y and diameter of a part of the mirror
//   row: the row, slot and path_id of an event, the part its ray hits first or -1, and x, y where it crosses the main mirror. In the order of the slots
//   warps: the row, and how many parts 32 rays side by side come from, on average, in a batch of 131072 rays
#include <map>
#include <set>
#include <string>
#include <vector>

#include "beamline.h"

namespace {

constexpr int NUM_PARTS       = 18;
constexpr double PART         = 1300;   // diameter [mm]
constexpr double PITCH        = 1320;   // distance of neighbouring parts [mm]
constexpr double RADIUS       = 15880;  // of the sphere that the parts lie on [mm]
constexpr double SECONDARY_Z  = -7170;  // [mm]
constexpr double SECONDARY_R  = 1700;   // [mm]
constexpr double WIDTH        = 6600;   // of the light [mm]
constexpr double HEIGHT       = 5900;   // [mm]
constexpr int WARP            = 32;

/// a surface at `position` whose normal points along `normal`, towards -z
rayx::Pose facing(const dvec3 position, const dvec3 normal) {
    const auto x = glm::normalize(glm::cross(normal, dvec3(0, 1, 0)));
    return rayx::toPose(glm::dmat4(glm::dvec4(x, 0), glm::dvec4(normal, 0), glm::dvec4(glm::cross(x, normal), 0), glm::dvec4(position, 1)));
}

rayx::Beamline telescope(const int numRays) {
    auto star      = pointSource(numRays, 100.0);
    star.rayOrigin = {rayx::UniformDistribution{0.0, WIDTH}, rayx::UniformDistribution{0.0, HEIGHT}, 0.0};

    auto beamline = rayx::Beamline{{{"star", star, {.position = {0, 0, -9000}}}}};

    const auto gold = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}};
    auto part       = element(gold, rayx::EllipseArea{PART, PART});
    part.curvature  = rayx::SphereRadius{RADIUS, rayx::Bend::Concave};

    // two rings of a honeycomb around the hole in the middle
    for (int ring = 1; ring <= 2; ++ring)
        for (int side = 0; side < 6; ++side)
            for (int step = 0; step < ring; ++step) {
                const auto corner = [&](const int i) { return ring * PITCH * dvec3(std::cos(i * PI / 3), std::sin(i * PI / 3), 0); };
                const auto flat   = glm::mix(corner(side), corner(side + 1), static_cast<double>(step) / ring);
                const auto center = dvec3(0, 0, -RADIUS);
                const auto normal = glm::normalize(center - dvec3(flat.x, flat.y, std::sqrt(RADIUS * RADIUS - glm::dot(flat, flat)) - RADIUS));
                beamline.objects.push_back({"part" + std::to_string(beamline.objects.size()), part, facing(center - RADIUS * normal, normal)});
            }

    auto secondary      = element(gold, rayx::EllipseArea{800, 800});
    secondary.curvature = rayx::SphereRadius{SECONDARY_R, rayx::Bend::Convex};
    beamline.objects.push_back({"secondary", secondary, facing({0, 0, SECONDARY_Z}, {0, 0, 1})});
    return beamline;
}

/// the rows of the trace: path_ids, in the order of their slots
struct Telescope {
    std::vector<std::vector<int>> rows;
    std::map<int, int> firstObject;
    rayx::Rays rays;
};

Telescope trace(const int numRays) {
    auto result = Telescope{};
    result.rays = rayx::Tracer().trace(telescope(numRays), {.seed            = 1,
                                                            .traceMode       = rayx::TraceModeNonSequential{},
                                                            .recordedObjects = std::nullopt,
                                                            .attrRecordMask  = rayx::RayAttrMask::All,
                                                            .maxBatchSize    = numRays});
    const auto& rays = result.rays;
    for (int i = 0; i < rays.size(); ++i) {
        const auto row = static_cast<size_t>(rays.pathEventId[i]);
        if (row == result.rows.size()) result.rows.emplace_back();
        result.rows[row].push_back(rays.pathId[i]);
        if (row == 1) result.firstObject[rays.pathId[i]] = rays.objectId[i];
    }
    return result;
}

int partOf(const Telescope& t, const int path) {
    const auto it = t.firstObject.find(path);
    return it == t.firstObject.end() || it->second > NUM_PARTS ? -1 : it->second;
}

}  // namespace

int main() {
    for (const auto& object : telescope(0).objects)
        if (object.name.starts_with("part")) std::printf("part,%.0f,%.0f,%.0f\n", object.pose.position.x, object.pose.position.y, PART);

    const auto few = trace(1200);
    for (size_t row = 0; row < few.rows.size(); ++row)
        for (size_t slot = 0; slot < few.rows[row].size(); ++slot) {
            const auto path = few.rows[row][slot];  // row 0 is in the order of the paths, and the light is parallel
            std::printf("row,%zu,%zu,%d,%d,%.0f,%.0f\n", row, slot, path, partOf(few, path), few.rays.positionX[path], few.rays.positionY[path]);
        }

    const auto batch = trace(1 << 17);
    for (size_t row = 0; row < batch.rows.size(); ++row) {
        const auto& paths = batch.rows[row];
        auto sum          = 0;
        auto numWarps     = 0;
        for (size_t begin = 0; begin + WARP <= paths.size(); begin += WARP, ++numWarps) {
            auto parts = std::set<int>{};
            for (size_t slot = begin; slot < begin + WARP; ++slot)
                if (const auto part = partOf(batch, paths[slot]); part != -1) parts.insert(part);
            sum += static_cast<int>(parts.size());
        }
        std::printf("warps,%zu,%.2f\n", row, static_cast<double>(sum) / numWarps);
    }
}
