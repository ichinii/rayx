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

using ::element;  // next to the one below, for flat elements
using rayx::BeamDirection, rayx::traceBeam;

constexpr double DEG = PI / 180;
const auto GOLD      = rayx::MirrorBehavior{.substrate = rayx::materials::bulk::Au, .coating = {}};
const auto DETECTOR  = rayx::DetectorBehavior{};

rayx::SurfaceElement element(const rayx::Behavior& behavior, const rayx::Area& area, const rayx::Curvature& curvature) {
    auto result      = ::element(behavior, area);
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
        const auto transform = rayx::globalTransform(beamline.objects[rays.objectId[i]]);
        const auto position  = transform * glm::dvec4(rays.positionX[i], rays.positionY[i], rays.positionZ[i], 1);
        const auto direction = transform * glm::dvec4(rays.directionX[i], rays.directionY[i], rays.directionZ[i], 0);
        std::printf("%s,%d,%d,%d,%.3f,%.3f,%.3f,%.4f,%.4f\n", figure, rays.pathId[i], rays.objectId[i], static_cast<int>(rays.eventType[i]),
                    position.x, position.y, position.z, direction.y, direction.z);
    }
}

/// a small beamline and one ray through it; docs/guide/index.md states its numbers
void index() {
    auto source   = pointSource(1, 100.0);
    auto beamline = rayx::Beamline{};
    beamline.add("source", source);
    beamline.add("mirror", element(GOLD, rayx::RectArea{60, 120}), traceBeam(beamline)["source"].after(200, BeamDirection::Up, 20 * DEG));
    beamline.add("detector", element(DETECTOR, rayx::RectArea{80, 80}), traceBeam(beamline)["mirror"].after(190, BeamDirection::Up, 90 * DEG));
    // the ray of the figure leaves beside the axis
    source.rayAngle           = {0.04, 0.03};
    beamline["source"].object = source;
    printPaths("index", beamline, trace(beamline));
}

/// four rays through two mirrors that face each other, in both modes
void modes() {
    const auto source = rayx::ProductSource{
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle     = {0.0, rayx::ValuesDistribution{std::nullopt, {0.0, std::atan(0.15), std::atan(0.3), std::atan(0.45)}}},
        .rayEnergy    = 100.0,
        .polarization = {1.0, 0.0},
    };
    const auto area     = rayx::RectArea{.width = 20, .height = 100};
    const auto beamline = rayx::Beamline{{{"source", source, {.position = {0, 0, -20}}},
                                          {"m1", element(GOLD, area), {.position = {0, -10, 50}}},
                                          {"m2", element(GOLD, area), {.position = {0, 10, 50}, .roll = 180 * DEG}},
                                          {"detector", element(DETECTOR, rayx::RectArea{20, 90}), {.position = {0, 0, 150}, .pitch = 90 * DEG}}}};
    printPaths("sequential", beamline, trace(beamline));
    printPaths("nonsequential", beamline,
               rayx::Tracer().trace(beamline, {.seed             = 1,
                                               .traceMode        = rayx::TraceModeNonSequential{},
                                               .recordedObjects  = std::nullopt,
                                               .attrRecordMask   = rayx::RayAttrMask::All,
                                               .maxBatchSize     = std::nullopt}));
}

/// the hits of a gaussian beam in the frame of a detector
void detector() {
    auto source     = pointSource(400, 1000.0);
    source.rayAngle = {rayx::GaussianDistribution{0.0, 4e-4}, rayx::GaussianDistribution{0.0, 2e-4}};
    const auto rays = trace({{{"source", source}, {"detector", element(DETECTOR), {.position = {0, 0, 1000}, .pitch = 90 * DEG}}}});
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
    const double alpha  = D / 2 - half;
    const auto parallel = toroid(ARM, rayx::Parallel{}, ANGLE);
    const auto area     = rayx::RectArea{.width = 50.0, .height = 400.0};

    for (const double slit : {0.02, 0.1}) {
        auto beamline = rayx::Beamline{};
        beamline.add("source", source);
        beamline.add("m1", element(GOLD, area, parallel), traceBeam(beamline)["source"].after(ARM, BeamDirection::Right, ANGLE));
        beamline.add("grating", element(rayx::GratingBehavior{1, LINES, {}}, area), traceBeam(beamline)["m1"].after(1000, BeamDirection::Up, alpha));
        beamline.add("m2", element(GOLD, area, parallel), traceBeam(beamline)["grating"].after(1000, BeamDirection::Left, ANGLE));
        beamline.add("exit_slit", element(rayx::SlitBehavior{rayx::RectArea{2.0, slit}, std::nullopt}),
                     traceBeam(beamline)["m2"].after(ARM, BeamDirection::Up, 90 * DEG));
        const auto rays = trace(beamline);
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
        auto source     = pointSource(100000, 1000.0);
        source.rayAngle = {rayx::UniformDistribution{0.0, 1e-3}, rayx::UniformDistribution{0.0, 1e-3}};
        auto beamline   = rayx::Beamline{};
        beamline.add("source", source);
        beamline.add("mirror", element(GOLD, rayx::RectArea{50, 200}, toroid(P, Q, DESIGN)),
                     traceBeam(beamline)["source"].after(P, BeamDirection::Up, degrees * DEG));
        beamline.add("detector", element(DETECTOR), traceBeam(beamline)["mirror"].after(Q, BeamDirection::Up, 90 * DEG));
        const auto rays = trace(beamline);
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
        .numRaysPerCombination     = 1,
        .originShiftAlongDirection = 0.0,
        .rayOrigin                 = {0.0, 0.0, 0.0},
        .rayAngle                  = {rayx::ValuesDistribution{.couplingId = 0, .values = phi}, rayx::ValuesDistribution{.couplingId = 0, .values = psi}},
        .rayEnergy                 = 100.0,
        .polarization              = {1.0, 0.0},
    };
    const auto area = rayx::RectArea{.width = 200, .height = 200};

    auto beamline = rayx::Beamline{};
    beamline.add("source", source);
    beamline.add("first", element(GOLD, area, ellipse(P, GAP + Q)), traceBeam(beamline)["source"].after(P, BeamDirection::Up, GRAZING));
    beamline.add("second", element(GOLD, area, ellipse(P + GAP, Q)), traceBeam(beamline)["first"].after(GAP, BeamDirection::Left, GRAZING));
    beamline.add("detector", element(DETECTOR), traceBeam(beamline)["second"].after(Q, BeamDirection::Up, 90 * DEG));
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
