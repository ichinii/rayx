// The traced data of guide.py. Prints csv; the first column names the figure:
//   index, sequential, nonsequential: path_id, object_id, event_type, global x, y, z, global direction y, z
//   detector: local x, local z [mm]
//   monochromator: width of the slit [mm], energy [eV], transmission
//   focus: grazing angle [deg], distance behind the mirror [mm], rms x, rms z [mm]
//   kb: as index
#include <algorithm>
#include <vector>

#include "beamline.h"

namespace {

using ::element;  // next to the one below, for flat elements without bounds

constexpr double DEG = PI / 180;
const auto GOLD      = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}};
const auto DETECTOR  = rayx::DetectorBehavior{};

rayx::SurfaceElement element(const glm::dmat4& transform, const rayx::Behavior& behavior, const rayx::Area& area,
                             const rayx::Curvature& curvature = rayx::FlatCurvature{}) {
    auto result      = ::element(transform, behavior);
    result.area      = area;
    result.curvature = curvature;
    return result;
}

/// images a point at distance p to a point at distance q
rayx::ToroidArms toroid(const rayx::ArmLength& p, const rayx::ArmLength& q, const double grazing) {
    return {.entranceArmLength = p, .exitArmLength = q, .grazingAngle = grazing};
}

/// every event in global coordinates
void printPaths(const char* figure, const rayx::Beamline& beamline, const rayx::Rays& rays) {
    for (int i = 0; i < rays.size(); ++i) {
        const auto transform = std::visit([](const auto& object) { return object.globalTransform; }, beamline.objects[rays.objectId[i]]);
        const auto position  = transform * glm::dvec4(rays.positionX[i], rays.positionY[i], rays.positionZ[i], 1);
        const auto direction = transform * glm::dvec4(rays.directionX[i], rays.directionY[i], rays.directionZ[i], 0);
        std::printf("%s,%d,%d,%d,%.3f,%.3f,%.3f,%.4f,%.4f\n", figure, rays.pathId[i], rays.objectId[i], static_cast<int>(rays.eventType[i]),
                    position.x, position.y, position.z, direction.y, direction.z);
    }
}

/// a small beamline and one ray through it; docs/guide/index.md states its numbers
void index() {
    auto source         = pointSource(1, 100.0);
    source.rayAngle     = {0.04, 0.03};
    const auto mirror   = place({0, 0, 200}, FORWARD, UP, 20 * DEG);
    const auto beam     = outgoing(mirror, 20 * DEG);
    const auto detector = place(dvec3(0, 0, 200) + 190.0 * beam, beam, UP, 90 * DEG);
    const auto beamline = rayx::Beamline{{source, element(mirror, GOLD, rayx::RectArea{60, 120}), element(detector, DETECTOR, rayx::RectArea{80, 80})}};
    printPaths("index", beamline, trace(beamline));
}

/// four rays through two mirrors that face each other, in both modes
void modes() {
    const auto source = rayx::ProductSource{
        .globalTransform           = place({0, 0, -20}, FORWARD, UP, 0.0),
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle     = {0.0, rayx::ValuesDistribution{std::nullopt, {0.0, std::atan(0.15), std::atan(0.3), std::atan(0.45)}}},
        .rayEnergy    = 100.0,
        .polarization = {1.0, 0.0},
    };
    const auto area     = rayx::RectArea{.width = 20, .height = 100};
    const auto beamline = rayx::Beamline{{source, element(place({0, -10, 50}, FORWARD, UP, 0.0), GOLD, area),
                                          element(place({0, 10, 50}, FORWARD, -UP, 0.0), GOLD, area),
                                          element(place({0, 0, 150}, FORWARD, UP, 90 * DEG), DETECTOR, rayx::RectArea{20, 90})}};
    printPaths("sequential", beamline, trace(beamline));
    printPaths("nonsequential", beamline,
               rayx::Tracer().trace(beamline, {.seed             = 1,
                                               .traceMode        = rayx::TraceModeNonSequential{},
                                               .objectRecordMask = {},
                                               .attrRecordMask   = rayx::RayAttrMask::All,
                                               .maxBatchSize     = std::nullopt}));
}

/// the hits of a gaussian beam in the frame of a detector
void detector() {
    auto source     = pointSource(400, 1000.0);
    source.rayAngle = {rayx::GaussianDistribution{0.0, 4e-4}, rayx::GaussianDistribution{0.0, 2e-4}};
    const auto rays = trace({{source, element(place({0, 0, 1000}, FORWARD, UP, 90 * DEG), DETECTOR)}});
    for (int i = 0; i < rays.size(); ++i)
        if (rays.objectId[i] == 1) std::printf("detector,%.4f,%.4f\n", rays.positionX[i], rays.positionZ[i]);
}

/// the monochromator of docs/guide/recipes.md, set to 400 eV: its transmission in bins of the energy
void monochromator() {
    constexpr double ARM = 4000.0, LINES = 1200.0, ANGLE = 2.0 * DEG, D = 8.0 * DEG, ENERGY = 400.0, WIDTH = 0.6;
    constexpr int BINS = 60;

    auto source      = pointSource(600000, ENERGY);
    source.rayOrigin = {rayx::GaussianDistribution{0.0, 0.02}, rayx::GaussianDistribution{0.0, 0.01}, 0.0};
    source.rayAngle  = {rayx::GaussianDistribution{0.0, 1e-4}, rayx::GaussianDistribution{0.0, 1e-4}};
    source.rayEnergy = rayx::UniformDistribution{.center = ENERGY, .width = WIDTH};

    const double half  = std::asin(1e-6 * HC_EV_NM / ENERGY * LINES / (2 * std::sin(D / 2)));
    const double alpha = D / 2 - half, beta = D / 2 + half;
    const auto side     = dvec3(1, 0, 0);
    const auto parallel = toroid(ARM, rayx::Parallel{}, ANGLE);
    const auto area     = rayx::RectArea{.width = 50.0, .height = 400.0};

    auto position = dvec3(0, 0, ARM), beam = FORWARD;
    const auto mirror1 = place(position, beam, side, ANGLE);
    beam               = outgoing(mirror1, ANGLE);
    position += 1000.0 * beam;
    const auto grating = place(position, beam, UP, alpha);
    beam               = outgoing(grating, beta);
    position += 1000.0 * beam;
    const auto mirror2 = place(position, beam, -side, ANGLE);
    beam               = outgoing(mirror2, ANGLE);
    const auto exit    = place(position + ARM * beam, beam, UP, 90 * DEG);

    for (const double slit : {0.02, 0.1}) {
        const auto rays = trace({{source, element(mirror1, GOLD, area, parallel), element(grating, rayx::GratingBehavior{1, LINES, {}}, area),
                                  element(mirror2, GOLD, area, parallel), element(exit, rayx::SlitBehavior{rayx::RectArea{2.0, slit}, std::nullopt})}});
        auto numbers = std::vector<double>(BINS), passed = std::vector<double>(BINS);
        for (int i = 0; i < rays.size(); ++i) {
            const int bin = std::clamp(static_cast<int>(((rays.energy[i] - ENERGY) / WIDTH + 0.5) * BINS), 0, BINS - 1);
            if (rays.eventType[i] == rayx::EventType::Emitted) numbers[bin] += 1;
            if (rays.eventType[i] == rayx::EventType::HitElement && rays.objectId[i] == 4)
                passed[bin] += std::norm(rays.electricFieldX[i]) + std::norm(rays.electricFieldY[i]) + std::norm(rays.electricFieldZ[i]);
        }
        for (int bin = 0; bin < BINS; ++bin)
            std::printf("monochromator,%g,%.3f,%.4f\n", slit, ENERGY + WIDTH * ((bin + 0.5) / BINS - 0.5), passed[bin] / numbers[bin]);
    }
}

/// spot size behind the toroid of docs/guide/recipes.md, at its design angle and turned by 0.1 degrees
void focus() {
    constexpr double P = 2000.0, Q = 1000.0, DESIGN = 2.0 * DEG;

    for (const double degrees : {2.0, 2.1}) {
        auto source       = pointSource(100000, 1000.0);
        source.rayAngle   = {rayx::UniformDistribution{0.0, 1e-3}, rayx::UniformDistribution{0.0, 1e-3}};
        const auto mirror = place({0, 0, P}, FORWARD, UP, degrees * DEG);
        const auto beam   = outgoing(mirror, degrees * DEG);
        const auto rays   = trace({{source, element(mirror, GOLD, rayx::RectArea{50, 200}, toroid(P, Q, DESIGN)),
                                    element(place(dvec3(0, 0, P) + Q * beam, beam, UP, 90 * DEG), DETECTOR)}});
        const auto rms = [&](double distance, const std::vector<double>& position, const std::vector<double>& direction) {
            double n = 0, sum = 0, sum2 = 0;
            for (int i = 0; i < rays.size(); ++i) {
                if (rays.objectId[i] != 2) continue;
                const double x = position[i] + distance / -rays.directionY[i] * direction[i];
                n += 1, sum += x, sum2 += x * x;
            }
            return std::sqrt(sum2 / n - sum * sum / n / n);
        };
        for (double distance = -300; distance <= 300; distance += 10)
            std::printf("focus,%.1f,%.0f,%.5f,%.5f\n", degrees, Q + distance, rms(distance, rays.positionX, rays.directionX),
                        rms(distance, rays.positionZ, rays.directionZ));
    }
}

/// a KB pair with angles and arms that can be seen: a cone of rays, focused by two elliptic cylinders
void kbPair() {
    constexpr double P = 170.0, GAP = 210.0, Q = 170.0, GRAZING = 15 * DEG;
    constexpr int NUM_RAYS = 8;

    const auto ellipse = [](const double p, const double q) {
        return rayx::EllipticCylinderArms{.entranceArmLength = p, .exitArmLength = q, .grazingAngle = GRAZING};
    };
    auto phi = std::vector<double>(), psi = std::vector<double>();
    for (int i = 0; i < NUM_RAYS; ++i) {
        phi.push_back(0.03 * std::cos(2 * PI * (i + 0.5) / NUM_RAYS));
        psi.push_back(0.06 * std::sin(2 * PI * (i + 0.5) / NUM_RAYS));
    }
    const auto source = rayx::ProductSource{
        .globalTransform           = glm::dmat4(1.0),
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {rayx::ValuesDistribution{.couplingId = 0, .values = phi}, rayx::ValuesDistribution{.couplingId = 0, .values = psi}},
        .rayEnergy                 = 100.0,
        .polarization              = {1.0, 0.0},
    };
    const auto area = rayx::UnlimitedArea{};

    auto position = dvec3(0, 0, P), beam = FORWARD;
    const auto first = place(position, beam, UP, GRAZING);
    beam             = outgoing(first, GRAZING);
    position += GAP * beam;
    const auto second   = place(position, beam, {-1, 0, 0}, GRAZING);
    beam                = outgoing(second, GRAZING);
    const auto detector = place(position + Q * beam, beam, UP, 90 * DEG);
    const auto beamline = rayx::Beamline{{source, element(first, GOLD, area, ellipse(P, GAP + Q)), element(second, GOLD, area, ellipse(P + GAP, Q)),
                                          element(detector, DETECTOR)}};
    printPaths("kb", beamline, trace(beamline));
}

}  // unnamed namespace

int main() {
    index();
    modes();
    detector();
    monochromator();
    focus();
    kbPair();
}
