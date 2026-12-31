#include "rayx/detail/Tracer/TraceBeam.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Misc.h"
#include "rayx/detail/Model/model_api_to_ir.h"
#include "rayx/detail/Tracer/Kernel/Elements/AreaFns.h"
#include "rayx/detail/Tracer/Kernel/Elements/Collision.h"
#include "rayx/detail/Tracer/Kernel/Elements/Crystal.h"
#include "rayx/detail/Tracer/Kernel/Elements/LineDensity.h"
#include "rayx/detail/Tracer/Kernel/Elements/Refrac.h"
#include "rayx/detail/Tracer/Kernel/EventType.h"
#include "rayx/detail/Tracer/Kernel/Ray.h"
#include "rayx/detail/Tracer/Kernel/Sources/Bits.h"
#include "rayx/detail/Tracer/Kernel/Sources/DipoleSource.h"
#include "rayx/detail/Tracer/Kernel/Sources/SimpleUndulatorSource.h"
#include "rayx/detail/Tracer/Kernel/Utils.h"

namespace rayx {

namespace {

namespace kernel     = detail::kernel;
namespace model_ir   = detail::model_ir;
namespace model_core = detail::model_core;

constexpr double PI = 3.14159265358979323846;

using kernel::SAME_PLACE;

/// below this sine to the element's normal, the ray hits head on: where it would be deflected to is lost in round-off
constexpr double HEAD_ON = 1e-9;

//////////////////////////////////////////////////////////////
// geometry
//////////////////////////////////////////////////////////////

/// `ray` going on from `position` along `direction`: its axes make the smallest turn that takes `forward` there
BeamRay turned(const BeamRay& ray, const glm::dvec3& position, const glm::dvec3& direction) {
    const auto axis     = glm::cross(ray.forward, direction);
    const double cosine = glm::dot(ray.forward, direction);
    // straight back, every axis is as good as the other: `right` stays
    const auto right =
        cosine < -1 + 1e-12 ? ray.right : ray.right + glm::cross(axis, ray.right) + glm::cross(axis, glm::cross(axis, ray.right)) / (1 + cosine);
    return BeamRay{.position = position, .forward = direction, .right = glm::normalize(right - direction * glm::dot(direction, right))};
}

/// the angle of `v` across the beam, see BeamDirection
double directionOf(const BeamRay& ray, const glm::dvec3& v) { return std::atan2(-glm::dot(v, ray.right), glm::dot(v, ray.up())); }

/// the local axes of an element without spin
glm::dmat3 axesWithoutSpin(const BeamRay& ray, const double direction, const double grazing) {
    const auto towards = ray.across(direction);
    const auto y       = std::cos(grazing) * towards - std::sin(grazing) * ray.forward;
    const auto z       = std::cos(grazing) * ray.forward + std::sin(grazing) * towards;
    return glm::dmat3(glm::cross(y, z), y, z);
}

/// the coordinates of the element with the transform `m`, hit by `ray` at `local` after `distance`
BeamCoordinates coordinatesOf(const BeamRay& ray, const double distance, const glm::dmat4& m, const glm::dvec3& local) {
    const auto y         = glm::dvec3(m[1]);
    const double sine    = -glm::dot(ray.forward, y);
    const auto towards   = y + sine * ray.forward;
    const double cosine  = glm::length(towards);
    const double grazing = std::atan2(sine, cosine);

    const double direction = cosine > HEAD_ON ? directionOf(ray, towards) : BeamDirection::Up;
    const auto axes        = axesWithoutSpin(ray, direction, grazing);
    const double spin      = std::atan2(-glm::dot(glm::dvec3(m[2]), axes[0]), glm::dot(glm::dvec3(m[2]), axes[2]));
    return BeamCoordinates{.distance = distance, .direction = direction, .grazing = grazing, .hitX = local.x, .hitZ = local.z, .spin = spin};
}

/// the pose with these coordinates, if the surface is at the height `hitY` above the point that is hit
model_api::Pose poseOf(const BeamRay& ray, const BeamCoordinates& c, const double hitY) {
    const auto axes = axesWithoutSpin(ray, c.direction, c.grazing);
    const auto z    = std::cos(c.spin) * axes[2] - std::sin(c.spin) * axes[0];
    const auto r    = glm::dmat3(glm::cross(axes[1], z), axes[1], z);

    auto m = glm::dmat4(r);
    m[3]   = glm::dvec4(ray.position + c.distance * ray.forward - r * glm::dvec3(c.hitX, hitY, c.hitZ), 1);
    return model_api::toPose(m);
}

/// the height of a surface above the element's xz plane
double surfaceHeight(const model_api::Curvature& curvature, const double x, const double z) {
    if (x == 0 && z == 0) return 0;  // also where a surface by coefficients does not go through the origin: nobody could tell what is meant

    // straight down onto it, from above any mirror
    const auto hit = kernel::findCollisionInElementCoordsWithoutSlopeError(glm::dvec3(x, 1e9, z), glm::dvec3(0, -1, 0), detail::toIr(curvature),
                                                                           model_ir::UnlimitedArea{}, false);
    if (!hit) throw InvalidInputError() << "the element's surface does not reach to x = " << x << " mm, z = " << z << " mm";
    return hit->hitpoint.y;
}

void checkDistance(const double distance) {
    if (!(distance >= -SAME_PLACE && std::isfinite(distance)))
        throw InvalidInputError() << "cannot place an element " << distance << " mm down the beam: the distance must be >= 0"
                                  << (distance < 0 ? ". Is it the distance to a virtual focus?" : "");
}

void checkGrazing(const double grazing) {
    if (!(grazing >= 0 && grazing <= PI / 2 + 1e-12))
        throw InvalidInputError() << "a grazing angle must be from 0 to pi / 2 rad, but is " << grazing << ". Is it in degrees?";
}

//////////////////////////////////////////////////////////////
// sources
//////////////////////////////////////////////////////////////

/// what the middle ray and its neighbours need to know of a distribution
struct Middle {
    double value;
    bool isFixed                 = true;   ///< every ray has this value
    bool isListed                = false;  ///< one of several given values, the middle need not be one of them
    std::optional<double> spread = 0;      ///< the standard deviation; nullopt if not known
};

Middle middleOf(const std::vector<double>& values, const std::vector<double>& weights) {
    if (values.empty() || values.size() != weights.size()) throw InvalidInputError() << "a distribution needs values, and one weight for each";
    if (std::all_of(values.begin(), values.end(), [&](const double v) { return v == values.front(); })) return {.value = values.front()};
    const double total = std::accumulate(weights.begin(), weights.end(), 0.0);
    const double mean  = std::inner_product(values.begin(), values.end(), weights.begin(), 0.0) / total;
    double variance    = 0;
    for (std::size_t i = 0; i < values.size(); ++i) variance += weights[i] / total * (values[i] - mean) * (values[i] - mean);
    return {.value = mean, .isFixed = false, .isListed = true, .spread = std::sqrt(variance)};
}

Middle middleOf(const std::vector<double>& values) { return middleOf(values, std::vector<double>(values.size(), 1.0)); }

Middle middleOf(const double value) { return {.value = value}; }
Middle middleOf(const model_api::UniformDistribution& d) { return {.value = d.center, .isFixed = d.width == 0, .spread = d.width / std::sqrt(12)}; }
Middle middleOf(const model_api::GaussianDistribution& d) {
    return {.value = d.mean, .isFixed = d.standardDeviation == 0, .spread = d.standardDeviation};
}
Middle middleOf(const model_api::ValuesDistribution& d) { return middleOf(d.values); }

Middle middleOf(const model_api::LinSpaceDistribution& d) {
    if (d.numSamples == 1 || d.from == d.to) return {.value = d.from};
    const double n = d.numSamples;
    return {
        .value = (d.from + d.to) / 2, .isFixed = false, .isListed = true, .spread = std::abs(d.to - d.from) * std::sqrt((n + 1) / (12 * (n - 1)))};
}

Middle middleOf(const model_api::WeightedValuesDistribution& d) {
    if (!d.weights) return middleOf(d.values);
    const auto& [weights, smooth] = *d.weights;
    if (!smooth || d.values.size() < 2 || d.values.size() != weights.size()) return middleOf(d.values, weights);

    // the mean of a density that is linear between the values: each segment by its area, and its centre of mass
    std::vector<double> areas, centres;
    for (std::size_t i = 0; i + 1 < d.values.size(); ++i) {
        const double x0 = d.values[i], x1 = d.values[i + 1], w0 = weights[i], w1 = weights[i + 1];
        if (w0 + w1 == 0) continue;
        areas.push_back((x1 - x0) * (w0 + w1) / 2);
        centres.push_back((x0 * (2 * w0 + w1) + x1 * (w0 + 2 * w1)) / (3 * (w0 + w1)));
    }
    auto result     = middleOf(centres, areas);
    result.isFixed  = d.values.front() == d.values.back();
    result.isListed = !result.isFixed;
    if (!result.isFixed) result.spread.reset();
    return result;
}

template <typename... Ts>
Middle middleOf(const std::variant<Ts...>& distribution) {
    return std::visit([](const auto& d) { return middleOf(d); }, distribution);
}

/// where the rays of a source start, around its middle one
struct Start {
    static constexpr double TILT  = 1e-6;  ///< of a neighbour [rad]
    static constexpr double ASIDE = 1e-2;  ///< a neighbour's distance, where the light is parallel [mm]

    BeamRay axis;                ///< the point the source's rays pass
    double shift       = 0;      ///< how far from there each ray starts, along its own direction [mm]
    Middle energy      = {0.0};  ///< [eV]
    bool hasEnergy     = false;
    bool parallelRight = false;  ///< the source's light does not spread along `right`
    bool parallelUp    = false;
    std::optional<glm::dvec2> spread{{1, 1}};  ///< how far the light spreads along `right` and up, in units of a neighbour's distance

    BeamRay middle() const { return along(axis.position, axis.forward); }

    /// half a pair of neighbours: `side` 0 is right and left, 1 above and below, `sign` +-1
    BeamRay neighbour(const int side, const double sign) const {
        const auto beside = side == 0 ? axis.right : axis.up();
        if (side == 0 ? parallelRight : parallelUp) return along(axis.position + sign * ASIDE * beside, axis.forward);
        return along(axis.position, glm::normalize(axis.forward + sign * TILT * beside));
    }

  private:
    BeamRay along(const glm::dvec3& through, const glm::dvec3& direction) const { return turned(axis, through + shift * direction, direction); }
};

template <typename Source>
Start startOf(const Source& source, const glm::dmat4& m) {
    Start start{.axis = {.position = glm::dvec3(m[3]), .forward = glm::dvec3(m[2]), .right = glm::dvec3(m[0])}};
    start.hasEnergy = true;

    if constexpr (requires { source.rayAngle; }) {
        const auto x = middleOf(source.rayOrigin[0]), y = middleOf(source.rayOrigin[1]), z = middleOf(source.rayOrigin[2]);
        const auto phi = middleOf(source.rayAngle[0]), psi = middleOf(source.rayAngle[1]);
        const auto direction = glm::dmat3(m) * glm::dvec3(kernel::frameFromAngles(phi.value, psi.value)[2]);
        start.axis           = turned(start.axis, glm::dvec3(m * glm::dvec4(x.value, y.value, z.value, 1)), glm::normalize(direction));
        start.shift          = source.originShiftAlongDirection;
        start.energy         = middleOf(source.rayEnergy);
        start.parallelRight  = phi.isFixed;
        start.parallelUp     = psi.isFixed;

        const auto right = phi.isFixed ? x.spread : phi.spread, up = psi.isFixed ? y.spread : psi.spread;
        start.spread.reset();
        if (right && up)
            start.spread = glm::dvec2(*right / (phi.isFixed ? Start::ASIDE : Start::TILT), *up / (psi.isFixed ? Start::ASIDE : Start::TILT));
        if (start.spread == glm::dvec2(0)) start.spread = {1, 1};  // a single ray
    } else {
        // the undulator and the dipole are symmetric about their local z
        start.energy = {.value = source.photonEnergy};
    }
    return start;
}

//////////////////////////////////////////////////////////////
// following a ray
//////////////////////////////////////////////////////////////

/// how the ray finds the next element
enum class Route {
    Nearest,
    Given,   ///< the next one of a list, beside its area if need be
    Listed,  ///< the next one of a list, within its area: as sequential tracing
};

struct Step {
    int objectId;
    double distance;
    glm::dvec3 local;
    BeamRay in, out;
    bool blocked;
};

struct Way {
    enum class Ending { NothingAhead, NoSuchOrder, MaxHits, NeedsEnergy };

    std::vector<Step> steps;
    Ending ending = Ending::NothingAhead;
    int endingAt  = -1;  ///< the object id, of NoSuchOrder and NeedsEnergy
};

struct Rules {
    std::map<int, int> choose{};
    std::optional<double> energy{};
    Route route = Route::Nearest;
    std::vector<int> path{};  ///< of Route::Given and Listed
    int maxHits = 1000;
};

class Scene {
  public:
    Scene(const model_api::Beamline& beamline, const bool actual) : m_objects(detail::toIrObjects(beamline, actual)) {
        for (int objectId = 0; objectId < size(); ++objectId) {
            const auto* e = element(objectId);
            const auto m  = std::visit([](const auto& object) { return object.globalTransform; }, m_objects[objectId]);
            m_transforms.push_back({.in = glm::inverse(m), .out = m});
            m_elementIndices.push_back(e ? static_cast<int>(m_objectIds.size()) : -1);
            if (!e) continue;
            m_objectIds.push_back(objectId);
            m_geometries.push_back({.area = e->area, .curvature = e->curvature, .slopeError = {0, 0}});
        }
    }

    int size() const { return static_cast<int>(m_objects.size()); }

    const model_ir::Object& object(const int objectId) const { return m_objects.at(objectId); }
    const glm::dmat4& transform(const int objectId) const { return m_transforms.at(objectId).out; }

    /// nullptr for a source
    const model_ir::SurfaceElement* element(const int objectId) const { return std::get_if<model_ir::SurfaceElement>(&m_objects.at(objectId)); }

    Way follow(BeamRay ray, const Rules& rules) const {
        Way way;
        bool blocked = false;
        kernel::LastHit last;
        while (true) {
            const auto found = next(ray, last, static_cast<int>(way.steps.size()), rules);
            if (!found) return way;
            if (static_cast<int>(way.steps.size()) == rules.maxHits) {
                way.ending = Way::Ending::MaxHits;
                return way;
            }

            const int objectId = m_objectIds[found->elementIndex];
            const auto& e      = *element(objectId);
            const auto& at     = found->point.hitpoint;
            const auto& m      = m_transforms[objectId];
            const auto leaving = behind(objectId, glm::dmat3(m.in) * ray.forward, found->point, rules);
            blocked            = blocked || leaving.blocked || !kernel::inArea(e.area, at.x, at.z);

            // straight on keeps the exact direction and axes
            const auto position = glm::dvec3(m.out * glm::dvec4(at, 1));
            const auto out      = leaving.direction ? turned(ray, position, glm::normalize(glm::dmat3(m.out) * *leaving.direction))
                                                    : BeamRay{.position = position, .forward = ray.forward, .right = ray.right};
            way.steps.push_back({.objectId = objectId, .distance = found->distance, .local = at, .in = ray, .out = out, .blocked = blocked});
            last = {.arriving = ray.forward, .elementIndex = found->elementIndex, .elementDeflects = leaving.direction.has_value()};
            ray  = out;

            if (leaving.ending != Way::Ending::NothingAhead) {
                way.ending   = leaving.ending;
                way.endingAt = objectId;
                return way;
            }
        }
    }

  private:
    struct Leaving {
        std::optional<glm::dvec3> direction{};  ///< local; nullopt: straight on
        bool blocked       = false;
        Way::Ending ending = Way::Ending::NothingAhead;
    };

    /// the next hit, found as the tracer does
    kernel::OptCollisionWithElement next(const BeamRay& ray, const kernel::LastHit& last, const int numHits, const Rules& rules) const {
        if (rules.route == Route::Nearest)
            return kernel::findNearestCollision(last, ray.position, ray.forward, m_geometries.data(), m_transforms.data(), m_objectIds.data(),
                                                static_cast<int>(m_objectIds.size()));

        if (numHits >= static_cast<int>(rules.path.size())) return std::nullopt;
        const int objectId    = rules.path[numHits];
        const int index       = m_elementIndices[objectId];
        const auto& transform = m_transforms[objectId];
        auto position         = ray.position;
        auto direction        = ray.forward;
        kernel::rayMatrixMult(transform.in, position, direction);

        const auto& geometry = m_geometries[index];
        const auto within    = kernel::findCollisionAhead(last, position, direction, geometry.curvature, geometry.area, transform, index);
        if (within || rules.route == Route::Listed) return within;
        return kernel::findCollisionAhead(last, position, direction, geometry.curvature, model_ir::UnlimitedArea{}, transform, index);
    }

    /// how the ray goes on from a hit
    Leaving behind(const int objectId, const glm::dvec3& in, const kernel::CollisionPoint& point, const Rules& rules) const {
        const auto& at     = point.hitpoint;
        const auto& normal = point.normal;
        if (point.fromBehind) return {.blocked = true};

        const auto needsEnergy = Leaving{.blocked = true, .ending = Way::Ending::NeedsEnergy};
        const auto noSuchOrder = Leaving{.blocked = true, .ending = Way::Ending::NoSuchOrder};

        const auto diffract = [&](int order, const double densityX, const double densityZ) -> Leaving {
            if (const auto chosen = rules.choose.find(objectId); chosen != rules.choose.end()) order = chosen->second;
            if (order != 0 && !rules.energy) return needsEnergy;
            const double shift = order == 0 ? 0 : kernel::energyToWaveLength(*rules.energy) * order * 1e-6;
            detail::Ray ray{};
            ray.direction  = in;
            ray.event_type = EventType::HitElement;
            kernel::refrac2D(ray, normal, shift * densityZ, shift * densityX);
            return ray.event_type == EventType::HitElement ? Leaving{.direction = ray.direction} : noSuchOrder;
        };

        return std::visit(
            detail::overload{
                [&](const model_ir::MirrorBehavior&) { return Leaving{.direction = glm::reflect(in, normal)}; },
                [&](const model_ir::GratingBehavior& grating) {
                    return diffract(grating.diffractionOrder, 0, kernel::vlsGrating(grating.lineDensity, normal, at.z, grating.vls.data()));
                },
                [&](const model_ir::RzpBehavior& rzp) {
                    double densityX = 0, densityZ = 0;
                    kernel::RZPLineDensity(at, normal, rzp, densityX, densityZ);
                    return diffract(rzp.diffractionOrder, densityX, densityZ);
                },
                [&](const model_ir::CrystalBehavior& crystal) {
                    // cut along its lattice planes, a crystal reflects as a mirror
                    if (crystal.offsetAngle == 0) return Leaving{.direction = glm::reflect(in, normal)};
                    if (!rules.energy) return needsEnergy;
                    glm::dvec3 out;
                    const auto lattice = kernel::getLatticeNormal(normal, crystal.offsetAngle);
                    if (!kernel::getDiffractedDirection(in, normal, lattice, kernel::energyToWaveLength(*rules.energy), crystal.dSpacing2, out))
                        return noSuchOrder;
                    return Leaving{.direction = out};
                },
                [&](const model_ir::SlitBehavior& slit) {
                    const auto within = [&](const model_ir::DiffractiveArea& area) {
                        return std::visit([&](const auto& a) { return kernel::inArea(a, at.x, at.z); }, area);
                    };
                    return Leaving{.blocked = !within(slit.slitArea) || (slit.beamstopArea && within(*slit.beamstopArea))};
                },
                [](const model_ir::FoilBehavior&) { return Leaving{}; },
                [](const model_ir::DetectorBehavior&) { return Leaving{}; },
            },
            element(objectId)->behavior);
    }

    std::vector<model_ir::Object> m_objects;

    // as the kernel wants them
    std::vector<model_core::Transform> m_transforms;               ///< per object
    std::vector<int> m_elementIndices;                             ///< per object, -1 for a source
    std::vector<int> m_objectIds;                                  ///< per element
    std::vector<model_core::SurfaceElementGeometry> m_geometries;  ///< per element
};

/// whether an element sends the beam elsewhere
bool deflects(const model_ir::SurfaceElement& element) {
    return std::visit(
        []<typename T>(const T&) {
            return !detail::contains_type_v<T, std::tuple<model_ir::SlitBehavior, model_ir::FoilBehavior, model_ir::DetectorBehavior>>;
        },
        element.behavior);
}

bool isWholeBody(const model_ir::SurfaceElement& element) {
    const auto* quadric = std::get_if<model_ir::QuadricCurvature>(&element.curvature);
    return quadric && quadric->isWholeShape;
}

/// The bundle at the start of the path, and behind each of its hits, from the neighbours of the ray that took `way`
std::vector<std::optional<BeamFocus>> bundles(const Scene& scene, const Start& start, const Way& way, Rules rules) {
    rules.route = Route::Given;
    rules.path.clear();
    for (const auto& step : way.steps) rules.path.push_back(step.objectId);

    const auto middle = start.middle();
    std::vector<std::optional<BeamFocus>> result(way.steps.size() + 1,
                                                 BeamFocus{.offset = glm::dmat2(0.0), .slope = glm::dmat2(0.0), .spread = start.spread});
    for (int side = 0; side < 2; ++side)
        for (const double sign : {1.0, -1.0}) {
            const auto first     = start.neighbour(side, sign);
            const auto neighbour = scene.follow(first, rules);
            // where an order ends, there is nothing behind it
            const auto reached = neighbour.steps.size() - (neighbour.ending == Way::Ending::NothingAhead ? 0 : 1);

            for (std::size_t i = 0; i < result.size(); ++i) {
                if (i > reached) {
                    result[i].reset();
                    continue;
                }
                if (!result[i]) continue;
                const auto& beam = i == 0 ? middle : way.steps[i - 1].out;
                const auto& ray  = i == 0 ? first : neighbour.steps[i - 1].out;

                // where it crosses the plane across the beam, and how it leaves it there. The middle of a pair cancels, and with it aberrations
                const auto slope = ray.forward / glm::dot(ray.forward, beam.forward) - beam.forward;
                const auto delta = ray.position - beam.position;
                const auto point = delta - glm::dot(delta, beam.forward) * (slope + beam.forward);
                result[i]->offset[side] += sign / 2 * glm::dvec2(glm::dot(point, beam.right), glm::dot(point, beam.up()));
                result[i]->slope[side] += sign / 2 * glm::dvec2(glm::dot(slope, beam.right), glm::dot(slope, beam.up()));
            }
        }

    double since = 0;
    for (std::size_t i = 1; i < result.size(); ++i) {
        const auto& step = way.steps[i - 1];
        since            = deflects(*scene.element(step.objectId)) ? 0 : since + step.distance;
        if (result[i]) result[i]->sinceDeflection = since;
    }
    return result;
}

//////////////////////////////////////////////////////////////
// a beamline and its ways
//////////////////////////////////////////////////////////////

class BeamTracer {
  public:
    BeamTracer(const model_api::Beamline& beamline, const bool actual) : m_beamline(beamline), m_scene(beamline, actual) {
        for (int i = 0; i < m_scene.size(); ++i)
            if (isSource(beamline.objects[i].object)) m_sources.push_back(i);
    }

    /// the ways to start on: from every source, or from the origin
    std::vector<std::optional<int>> starts() const {
        if (m_sources.empty()) return {std::nullopt};
        return {m_sources.begin(), m_sources.end()};
    }

    const std::string& name(const int objectId) const { return m_beamline.objects[objectId].name; }

    BeamPath trace(const BeamParams& params) const {
        const auto source = checkSource(params.source);
        if (params.maxHits < 1) throw InvalidInputError() << "maxHits must be >= 1, but is " << params.maxHits;
        checkAreas();

        const auto start = startAt(source);
        const auto rules = Rules{.choose = checkChoose(params.choose), .energy = energyOf(start, params.energy), .maxHits = params.maxHits};
        const auto way   = m_scene.follow(start.middle(), rules);
        if (way.ending == Way::Ending::NeedsEnergy)
            throw InvalidInputError() << (source ? "the source has several energies" : "there is no source to take the energy from")
                                      << ", and the way of the beam at '" << name(way.endingAt) << "' depends on it: choose one with `energy`";

        const auto focus = bundles(m_scene, start, way, rules);
        BeamPath path{
            .start         = {.name          = source ? name(*source) : "",
                              .coordinates   = {},
                              .incoming      = start.middle(),
                              .outgoing      = start.middle(),
                              .blocked       = false,
                              .isEnd         = false,
                              .bundle        = focus.front(),
                              .localPosition = {0, 0, 0},
                              .curvature     = std::nullopt},
            .hits          = {},
            .choose        = params.choose,
            .ending        = way.ending == Way::Ending::NoSuchOrder ? BeamEnding::NoSuchOrder
                             : way.ending == Way::Ending::MaxHits   ? BeamEnding::MaxHits
                                                                    : BeamEnding::NothingAhead,
            .missed        = {},
            .sequentialEnd = {},
            .objectNames   = {},
        };
        for (const auto& child : m_beamline.objects) path.objectNames.push_back(child.name);
        for (std::size_t i = 0; i < way.steps.size(); ++i) {
            const auto& step = way.steps[i];
            path.hits.push_back(BeamHit{
                .name          = name(step.objectId),
                .coordinates   = coordinatesOf(step.in, step.distance, m_scene.transform(step.objectId), step.local),
                .incoming      = step.in,
                .outgoing      = step.out,
                .blocked       = step.blocked,
                .isEnd         = way.ending == Way::Ending::NoSuchOrder && i + 1 == way.steps.size(),
                .bundle        = focus[i + 1],
                .localPosition = step.local,
                .curvature     = std::get<model_api::SurfaceElement>(m_beamline.objects[step.objectId].object).curvature,
            });
        }
        return path;
    }

    /// what the ways of the light do not hit. A way that cannot go on without an energy just ends here
    std::vector<std::string> missedBy(const BeamPath& path) const {
        std::set<std::string> hit;
        for (const auto& h : path.hits) hit.insert(h.name);
        for (const auto& source : starts()) {
            const auto start = startAt(source);
            for (const auto& [choose, way] : divide(start, energyOf(start, std::nullopt)))
                for (const auto& step : way.steps) hit.insert(name(step.objectId));
        }
        return elementsWithout(hit);
    }

    /// the names of the elements that are not in `excluded`
    std::vector<std::string> elementsWithout(const std::set<std::string>& excluded) const {
        std::vector<std::string> result;
        for (const int id : elements())
            if (!excluded.contains(name(id))) result.push_back(name(id));
        return result;
    }

    /// where sequential tracing ends for want of a hit
    std::optional<std::string> sequentialEnd(const std::optional<double>& energy) const {
        if (m_sources != std::vector<int>{0}) return std::nullopt;
        const auto start = startAt(0);
        const auto rules = Rules{.energy = energyOf(start, energy), .route = Route::Listed, .path = elements(), .maxHits = m_scene.size()};
        const auto way   = m_scene.follow(start.middle(), rules);
        if (way.ending != Way::Ending::NothingAhead || way.steps.size() == rules.path.size()) return std::nullopt;
        return name(rules.path[way.steps.size()]);
    }

    /// every choice of orders that a Tracer's rays take, the elements' own ones first
    std::vector<std::pair<std::map<int, int>, Way>> divide(const Start& start, const std::optional<double>& energy) const {
        std::vector<std::pair<std::map<int, int>, Way>> ways;
        std::vector<std::map<int, int>> open{{}};
        while (!open.empty()) {
            auto choose = std::move(open.back());
            open.pop_back();
            auto way = m_scene.follow(start.middle(), Rules{.choose = choose, .energy = energy});
            for (const auto& step : way.steps) {
                const auto* rzp = std::get_if<model_ir::RzpBehavior>(&m_scene.element(step.objectId)->behavior);
                if (!rzp || rzp->additionalOrder != 1 || choose.contains(step.objectId)) continue;
                auto other           = choose;
                other[step.objectId] = 0;
                open.push_back(std::move(other));
                choose[step.objectId] = rzp->diffractionOrder;
            }
            ways.emplace_back(std::move(choose), std::move(way));
        }
        return ways;
    }

    Start startAt(const std::optional<int>& source) const {
        if (!source) return Start{.axis = {.position = {0, 0, 0}, .forward = {0, 0, 1}, .right = {1, 0, 0}}};
        auto start = std::visit(
            [&]<typename T>(const T& object) -> Start {
                if constexpr (model_api::isSource<T>())
                    return startOf(object, m_scene.transform(*source));
                else
                    throw InternalError() << "an element is no source";
            },
            m_beamline.objects[*source].object);

        if (const auto* undulator = std::get_if<model_ir::SimpleUndulatorSource>(&m_scene.object(*source))) {
            const auto core = kernel::toCoreSimpleUndulatorSource(*undulator);
            start.spread    = glm::dvec2(core.horizontalDivergence, core.verticalDivergence) / Start::TILT;
        } else if (const auto* dipole = std::get_if<model_ir::DipoleSource>(&m_scene.object(*source))) {
            start.spread = glm::dvec2(dipole->horizontalDivergence / std::sqrt(12), kernel::verticalSpread(*dipole)) / Start::TILT;
        }
        return start;
    }

    static std::optional<double> energyOf(const Start& start, const std::optional<double>& chosen) {
        if (chosen) {
            if (!(*chosen > 0 && std::isfinite(*chosen))) throw InvalidInputError() << "an energy must be > 0 eV, but is " << *chosen;
            return chosen;
        }
        return start.hasEnergy && !start.energy.isListed ? std::optional(start.energy.value) : std::nullopt;
    }

    void checkAreas() const {
        if (m_unboundedDeflector)
            throw InvalidInputError() << "'" << name(*m_unboundedDeflector)
                                      << "' deflects the beam and needs an area: without end, it can cross the beam somewhere else";
    }

  private:
    std::optional<int> checkSource(const std::optional<std::string>& source) const {
        if (source) {
            for (const int id : m_sources)
                if (name(id) == *source) return id;
            throw InvalidInputError() << "'" << *source << "' is no source of the beamline. It has: " << sourceNames();
        }
        if (m_sources.size() > 1) throw InvalidInputError() << "the beamline has several sources, choose one with `source`: " << sourceNames();
        return m_sources.empty() ? std::nullopt : std::optional(m_sources.front());
    }

    std::string sourceNames() const {
        std::string names;
        for (const int id : m_sources) names += (names.empty() ? "" : ", ") + name(id);
        return names.empty() ? "none" : names;
    }

    /// by object id
    std::map<int, int> checkChoose(const std::map<std::string, int>& choose) const {
        std::map<int, int> result;
        for (const auto& [element, order] : choose) {
            const int id  = static_cast<int>(&m_beamline[element] - m_beamline.objects.data());
            const auto* e = m_scene.element(id);
            if (!e ||
                (!std::holds_alternative<model_ir::GratingBehavior>(e->behavior) && !std::holds_alternative<model_ir::RzpBehavior>(e->behavior)))
                throw InvalidInputError() << "nothing to choose at '" << element << "': the beam divides at gratings and zone plates only";
            result[id] = order;
        }
        return result;
    }

    std::vector<int> elements() const {
        std::vector<int> result;
        for (int i = 0; i < m_scene.size(); ++i)
            if (m_scene.element(i)) result.push_back(i);
        return result;
    }

    std::optional<int> findUnboundedDeflector() const {
        for (int i = 0; i < m_scene.size(); ++i) {
            const auto* e = m_scene.element(i);
            if (e && std::holds_alternative<model_ir::UnlimitedArea>(e->area) && deflects(*e) && !isWholeBody(*e)) return i;
        }
        return std::nullopt;
    }

    const model_api::Beamline& m_beamline;
    Scene m_scene;
    std::vector<int> m_sources;
    std::optional<int> m_unboundedDeflector = findUnboundedDeflector();
};

}  // namespace

//////////////////////////////////////////////////////////////
// api
//////////////////////////////////////////////////////////////

glm::dvec3 BeamRay::across(const double direction) const { return std::cos(direction) * up() - std::sin(direction) * right; }

model_api::Pose BeamRay::after(const BeamCoordinates& coordinates, const model_api::Curvature& curvature) const {
    checkDistance(coordinates.distance);
    checkGrazing(coordinates.grazing);
    return poseOf(*this, coordinates, surfaceHeight(curvature, coordinates.hitX, coordinates.hitZ));
}

BeamCoordinates BeamRay::toward(const glm::dvec3& target, const double distance) const {
    checkDistance(distance);
    const auto way  = target - (position + distance * forward);
    const auto side = way - glm::dot(way, forward) * forward;
    if (!(glm::length(way) > SAME_PLACE)) throw InvalidInputError() << "the mirror would stand on its target";

    // half the angle the beam turns by
    const double grazing = std::atan2(glm::length(side), glm::dot(way, forward)) / 2;
    if (grazing < HEAD_ON) throw InvalidInputError() << "the beam hits the target without a mirror";
    return BeamCoordinates{.distance  = distance,
                           .direction = glm::length(side) > HEAD_ON * glm::length(way) ? directionOf(*this, side) : BeamDirection::Up,
                           .grazing   = grazing};
}

namespace {

/// the distance behind `hit`, if something can be placed there
double distanceBehind(const BeamHit& hit, const std::optional<double> distance) {
    if (hit.isEnd) throw InvalidInputError() << "the beam ends at '" << hit.name << "': this order does not exist at this angle and energy";
    if (!distance)
        throw InvalidInputError() << "cannot place an object behind '" << hit.name << "' without a distance. Is it that of a focus? There is none";
    checkDistance(*distance);
    return *distance;
}

}  // namespace

model_api::Pose BeamHit::after(const std::optional<double> distance, const double direction, const double grazing, const double spin) const {
    return after(BeamCoordinates{.distance = distanceBehind(*this, distance), .direction = direction, .grazing = grazing, .spin = spin});
}

model_api::Pose BeamHit::after(const std::optional<double> distance, const glm::dquat& rotation) const {
    return model_api::toPose(toTransform(after(distance)) * toTransform(model_api::toPose({0, 0, 0}, rotation)));
}

model_api::Pose BeamHit::after(const BeamCoordinates& next, const model_api::Curvature& nextCurvature) const {
    distanceBehind(*this, next.distance);
    return outgoing.after(next, nextCurvature);
}

model_api::Pose BeamHit::poseWith(const BeamChange& change) const {
    if (!curvature) throw InvalidInputError() << "the beam starts at '" << name << "': only the elements it hits have a pose relative to it";

    // what the hit itself has is possible, also below the element's plane
    if (change.distance) checkDistance(*change.distance);
    if (change.grazing) checkGrazing(*change.grazing);
    const auto changed = BeamCoordinates{
        .distance  = change.distance.value_or(coordinates.distance),
        .direction = change.direction.value_or(coordinates.direction),
        .grazing   = change.grazing.value_or(coordinates.grazing),
        .hitX      = change.hitX.value_or(coordinates.hitX),
        .hitZ      = change.hitZ.value_or(coordinates.hitZ),
        .spin      = change.spin.value_or(coordinates.spin),
    };
    const bool samePoint = !change.hitX && !change.hitZ;
    return poseOf(incoming, changed, samePoint ? localPosition.y : surfaceHeight(*curvature, changed.hitX, changed.hitZ));
}

const BeamFocus& BeamHit::focus() const {
    if (!bundle) throw InvalidInputError() << "no focus behind '" << name << "': the rays next to the beam do not get as far as the beam";
    return *bundle;
}

namespace {

constexpr double PARALLEL = 1e8;  ///< a focus further away is none [mm]

}  // namespace

std::optional<double> BeamFocus::along(const double direction) const {
    const auto u = glm::dvec2(-std::sin(direction), std::cos(direction));
    const auto a = glm::transpose(offset) * u, b = glm::transpose(slope) * u;
    if (glm::length(b) * PARALLEL <= glm::length(a)) return std::nullopt;
    return -glm::dot(a, b) / glm::dot(b, b) + 0.0;  // + 0.0: no -0
}

std::array<BeamFocus::Line, 2> BeamFocus::lines() const {
    // The wave front's curvature, slope over offset, is a symmetric matrix. Its axes are the lines. Take it where the bundle is wide both
    // ways, as at a focus it is infinite
    const auto roundness = [&](const double d) {
        const auto m       = offset + d * slope;
        const double scale = glm::dot(m[0], m[0]) + glm::dot(m[1], m[1]);
        return scale > 0 ? std::abs(glm::determinant(m)) / scale : 0.0;
    };
    const double spread = glm::length(slope[0]) + glm::length(slope[1]);
    const double scale  = spread > 0 ? std::clamp((glm::length(offset[0]) + glm::length(offset[1])) / spread, 1.0, PARALLEL) : 1.0;
    double at           = 0;
    for (const double d : {scale, -scale, 3 * scale, -3 * scale})
        if (roundness(d) > roundness(at)) at = d;

    const auto k     = slope * glm::inverse(offset + at * slope);
    const double off = (k[0][1] + k[1][0]) / 2, mean = (k[0][0] + k[1][1]) / 2;
    const double half = std::hypot((k[0][0] - k[1][1]) / 2, off);
    // a round bundle has no axes, and round-off must not make up any
    const bool isStraight = std::abs(off) <= 1e-6 * half || half <= 1e-9 * std::abs(mean);
    const double tilt     = isStraight ? (k[0][0] < k[1][1] ? PI / 2 : 0.0) : std::atan2(2 * off, k[0][0] - k[1][1]) / 2;  // from right to up

    const auto line = [&](const double curvature, const double fromRight) {
        const double distance = at - 1 / curvature;
        double direction      = std::fmod(fromRight - PI / 2 + 2 * PI, PI);
        if (PI - direction < 1e-9) direction = 0;
        return Line{.distance = std::abs(distance) < PARALLEL ? std::optional(distance) : std::nullopt, .direction = direction};
    };
    std::array<Line, 2> result{line(mean + half, tilt), line(mean - half, tilt + PI / 2)};

    // the more it converges the closer the focus ahead; a virtual one diverges
    const auto convergence = [](const Line& l) { return l.distance ? (*l.distance == 0 ? HUGE_VAL : 1 / *l.distance) : 0.0; };
    if (convergence(result[1]) > convergence(result[0])) std::swap(result[0], result[1]);
    return result;
}

namespace {

/// the bundle as wide as the source spreads its light
glm::dmat2 spreadOut(const glm::dmat2& pairs, const std::optional<glm::dvec2>& spread) {
    if (!spread) throw InvalidInputError() << "how far the source spreads its light is not known: its angles have a smooth distribution of values";
    return glm::dmat2(pairs[0] * spread->x, pairs[1] * spread->y);
}

double dot(const glm::dmat2& a, const glm::dmat2& b) { return glm::dot(a[0], b[0]) + glm::dot(a[1], b[1]); }

}  // namespace

std::optional<double> BeamFocus::smallest() const {
    const auto a = spreadOut(offset, spread), b = spreadOut(slope, spread);
    if (std::sqrt(dot(b, b)) * PARALLEL <= std::sqrt(dot(a, a))) return std::nullopt;
    return -dot(a, b) / dot(b, b) + 0.0;  // + 0.0: no -0
}

std::optional<double> BeamFocus::round() const {
    const auto a = spreadOut(offset, spread), b = spreadOut(slope, spread);
    if (spread->x == 0 || spread->y == 0) return smallest();  // flat everywhere

    const auto [one, other] = lines();
    if (!one.distance || !other.distance) return std::nullopt;
    if ((*one.distance + sinceDeflection > 0) != (*other.distance + sinceDeflection > 0)) return std::nullopt;

    // The spot is 2 |det| / |m|^2 round: 1 for a circle, 0 at the lines. Between them this has a single maximum
    const auto roundness = [&](const double d) {
        const auto m = a + d * b;
        return dot(m, m) > 0 ? std::abs(glm::determinant(m)) / dot(m, m) : 0.0;
    };
    double from = std::min(*one.distance, *other.distance), to = std::max(*one.distance, *other.distance);
    for (int i = 0; i < 200 && to - from > 1e-9 * std::abs(to); ++i) {
        const double left = from + (to - from) / 3, right = to - (to - from) / 3;
        if (roundness(left) < roundness(right))
            from = left;
        else
            to = right;
    }
    return (from + to) / 2;
}

namespace {

void checkIsObject(const std::vector<std::string>& names, const std::string_view name) {
    if (std::find(names.begin(), names.end(), name) == names.end())
        throw InvalidInputError() << "there is no object '" << name << "' in the beamline";
}

}  // namespace

const BeamHit& BeamPath::operator[](const std::string_view name) const {
    checkIsObject(objectNames, name);
    if (name == start.name) return start;

    const BeamHit* found = nullptr;
    int count            = 0;
    for (const auto& hit : hits)
        if (hit.name == name && ++count == 1) found = &hit;
    if (!found) throw InvalidInputError() << "the beam does not hit '" << name << "'";
    if (count > 1) throw InvalidInputError() << "the beam hits '" << name << "' " << count << " times: say which hit is meant, by `hitsOn`";
    return *found;
}

std::vector<BeamHit> BeamPath::hitsOn(const std::string_view name) const {
    checkIsObject(objectNames, name);
    std::vector<BeamHit> result;
    std::copy_if(hits.begin(), hits.end(), std::back_inserter(result), [&](const BeamHit& hit) { return hit.name == name; });
    return result;
}

std::ostream& operator<<(std::ostream& os, const BeamPath& path) {
    const auto degrees = [](const double rad) { return rad * 180 / PI; };
    const auto isAt    = [](const double a, const double b) { return std::abs(a - b) < 1e-6; };

    std::size_t width = 0;
    for (const auto& name : path.objectNames) width = std::max(width, name.size());
    const auto cell = [&](const std::string& name) { return name + std::string(width - std::min(width, name.size()) + 2, ' '); };

    std::ostringstream s;  // keeps the flags of `os`
    s << std::fixed;
    for (const auto& hit : path.hits) {
        const auto& c = hit.coordinates;
        s << cell(hit.name) << std::setprecision(1) << std::setw(10) << c.distance << " mm  ";
        if (isAt(c.grazing, PI / 2)) {
            s << "head on";
        } else {
            if (isAt(c.direction, BeamDirection::Up))
                s << "up     ";
            else if (isAt(c.direction, BeamDirection::Left))
                s << "left   ";
            else if (isAt(c.direction, BeamDirection::Right))
                s << "right  ";
            else if (isAt(std::abs(c.direction), BeamDirection::Down))
                s << "down   ";
            else
                s << std::setprecision(2) << std::setw(7) << degrees(c.direction);
            s << std::setprecision(4) << std::setw(9) << degrees(c.grazing);
        }
        if (!isAt(c.spin, 0)) s << "  spin " << std::setprecision(2) << degrees(c.spin);
        if (std::abs(c.hitX) >= 5e-4 || std::abs(c.hitZ) >= 5e-4) s << "  hit " << std::setprecision(3) << c.hitX << ", " << c.hitZ << " mm";
        if (hit.blocked) s << "  blocked";
        s << '\n';
    }
    if (path.ending == BeamEnding::NoSuchOrder) s << "(ends there: no such order)\n";
    if (path.ending == BeamEnding::MaxHits) s << "(and so on)\n";
    for (const auto& name : path.missed) s << cell(name) << "    missed\n";
    if (path.sequentialEnd) s << "(a sequential trace ends at " << *path.sequentialEnd << ")\n";
    return os << s.str();
}

BeamPath traceBeam(const model_api::Beamline& beamline, const BeamParams& params) {
    const BeamTracer tracer(beamline, params.actual);
    auto path          = tracer.trace(params);
    path.missed        = tracer.missedBy(path);
    path.sequentialEnd = tracer.sequentialEnd(params.energy);
    return path;
}

std::vector<BeamPath> traceBeamAll(const model_api::Beamline& beamline, const std::optional<double> energy, const bool actual) {
    const BeamTracer tracer(beamline, actual);
    tracer.checkAreas();
    std::vector<BeamPath> paths;
    for (const auto& source : tracer.starts()) {
        const auto start = tracer.startAt(source);
        for (const auto& [choose, way] : tracer.divide(start, BeamTracer::energyOf(start, energy))) {
            auto params = BeamParams{.energy = energy};
            if (source) params.source = tracer.name(*source);
            for (const auto& [objectId, order] : choose) params.choose[tracer.name(objectId)] = order;
            paths.push_back(tracer.trace(params));
        }
    }

    // together, these paths are all there are
    std::set<std::string> hit;
    for (const auto& path : paths)
        for (const auto& h : path.hits) hit.insert(h.name);
    const auto end = tracer.sequentialEnd(energy);
    for (auto& path : paths) {
        path.missed        = tracer.elementsWithout(hit);
        path.sequentialEnd = end;
    }
    return paths;
}

}  // namespace rayx
