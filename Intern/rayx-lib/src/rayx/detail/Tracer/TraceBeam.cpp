#include "rayx/detail/Tracer/TraceBeam.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numeric>
#include <set>
#include <sstream>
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
#include "rayx/detail/Tracer/Kernel/Utils.h"

namespace rayx {

namespace {

namespace kernel   = detail::kernel;
namespace model_ir = detail::model_ir;

constexpr double PI = 3.14159265358979323846;

/// points of the beam this close are the same [mm]. Beyond the coordinates' round-off, below anything that matters
constexpr double SAME_POINT = 1e-6;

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
    if (!(distance >= -SAME_POINT && std::isfinite(distance)))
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
    bool isFixed  = true;   ///< every ray has this value
    bool isListed = false;  ///< one of several given values, the middle need not be one of them
};

Middle middleOf(const std::vector<double>& values, const std::vector<double>& weights) {
    if (values.empty() || values.size() != weights.size()) throw InvalidInputError() << "a distribution needs values, and one weight for each";
    if (std::all_of(values.begin(), values.end(), [&](const double v) { return v == values.front(); })) return {.value = values.front()};
    const double total = std::accumulate(weights.begin(), weights.end(), 0.0);
    return {.value = std::inner_product(values.begin(), values.end(), weights.begin(), 0.0) / total, .isFixed = false, .isListed = true};
}

Middle middleOf(const std::vector<double>& values) { return middleOf(values, std::vector<double>(values.size(), 1.0)); }

Middle middleOf(const double value) { return {.value = value}; }
Middle middleOf(const model_api::UniformDistribution& d) { return {.value = d.center, .isFixed = d.width == 0}; }
Middle middleOf(const model_api::GaussianDistribution& d) { return {.value = d.mean, .isFixed = d.standardDeviation == 0}; }
Middle middleOf(const model_api::ValuesDistribution& d) { return middleOf(d.values); }

Middle middleOf(const model_api::LinSpaceDistribution& d) {
    if (d.numSamples == 1 || d.from == d.to) return {.value = d.from};
    return {.value = (d.from + d.to) / 2, .isFixed = false, .isListed = true};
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
    return result;
}

template <typename... Ts>
Middle middleOf(const std::variant<Ts...>& distribution) {
    return std::visit([](const auto& d) { return middleOf(d); }, distribution);
}

/// where the rays of a source start, around its middle one
struct Start {
    BeamRay axis;                ///< the point the source's rays pass
    double shift       = 0;      ///< how far from there each ray starts, along its own direction [mm]
    Middle energy      = {0.0};  ///< [eV]
    bool hasEnergy     = false;
    bool parallelRight = false;  ///< the source's light does not spread along `right`
    bool parallelUp    = false;

    BeamRay middle() const { return along(axis.position, axis.forward); }

    /// half a pair of neighbours: `side` 0 is right and left, 1 above and below, `sign` +-1
    BeamRay neighbour(const int side, const double sign) const {
        const auto beside = side == 0 ? axis.right : axis.up();
        if (side == 0 ? parallelRight : parallelUp) return along(axis.position + sign * 1e-2 * beside, axis.forward);
        return along(axis.position, glm::normalize(axis.forward + sign * 1e-6 * beside));
    }

  private:
    BeamRay along(const glm::dvec3& through, const glm::dvec3& direction) const { return turned(axis, through + shift * direction, direction); }
};

template <typename Source>
Start startOf(const Source& source) {
    const auto& m = source.globalTransform;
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
    explicit Scene(const model_api::Beamline& beamline) : m_objects(detail::toIrObjects(beamline)) {
        for (const auto& object : m_objects) {
            const auto* element = std::get_if<model_ir::SurfaceElement>(&object);
            m_elements.push_back(element);
            m_toLocal.push_back(element ? glm::inverse(element->globalTransform) : glm::dmat4(1.0));
        }
    }
    Scene(const Scene&) = delete;  // m_elements points into m_objects

    int size() const { return static_cast<int>(m_elements.size()); }

    /// nullptr for a source
    const model_ir::SurfaceElement* element(const int objectId) const { return m_elements.at(objectId); }

    Way follow(BeamRay ray, const Rules& rules) const {
        Way way;
        bool blocked = false;
        while (true) {
            const auto found = next(ray, way.steps, rules);
            if (!found) return way;
            if (static_cast<int>(way.steps.size()) == rules.maxHits) {
                way.ending = Way::Ending::MaxHits;
                return way;
            }

            const auto& element = *m_elements[found->objectId];
            const auto& at      = found->point.hitpoint;
            const auto leaving  = behind(*found, rules);
            blocked             = blocked || leaving.blocked || !kernel::inArea(element.area, at.x, at.z);

            const auto& m = element.globalTransform;
            // straight on keeps the exact direction and axes
            const auto position = glm::dvec3(m * glm::dvec4(at, 1));
            const auto out      = leaving.direction ? turned(ray, position, glm::normalize(glm::dmat3(m) * *leaving.direction))
                                                    : BeamRay{.position = position, .forward = ray.forward, .right = ray.right};
            way.steps.push_back({.objectId = found->objectId, .distance = found->distance, .local = at, .in = ray, .out = out, .blocked = blocked});
            ray = out;

            if (leaving.ending != Way::Ending::NothingAhead) {
                way.ending   = leaving.ending;
                way.endingAt = found->objectId;
                return way;
            }
        }
    }

  private:
    struct Found {
        int objectId;
        double distance;
        glm::dvec3 direction;  ///< of the ray, local
        kernel::CollisionPoint point;
    };

    struct Leaving {
        std::optional<glm::dvec3> direction{};  ///< local; nullopt: straight on
        bool blocked       = false;
        Way::Ending ending = Way::Ending::NothingAhead;
    };

    /// whether the ray has just hit the object: its last hit is at the point where the ray is
    static bool standsOn(const std::vector<Step>& steps, const int objectId) {
        for (auto step = steps.rbegin(); step != steps.rend(); ++step) {
            if (step->objectId == objectId) return true;
            if (step->distance > SAME_POINT) return false;
        }
        return false;
    }

    std::optional<Found> collide(const BeamRay& ray, const std::vector<Step>& steps, const int objectId, const model_ir::Area& area) const {
        const auto& toLocal  = m_toLocal[objectId];
        const auto position  = glm::dvec3(toLocal * glm::dvec4(ray.position, 1));
        const auto direction = glm::dvec3(toLocal * glm::dvec4(ray.forward, 0));

        // Start a little ahead, as the tracer does, not to hit the same point again. But an element may stand right where the last hit is:
        // for all others start a little behind
        const auto start = position + (standsOn(steps, objectId) ? SAME_POINT : -SAME_POINT) * direction;
        const auto hit   = kernel::findCollisionInElementCoordsWithoutSlopeError(start, direction, m_elements[objectId]->curvature, area, false);
        if (!hit || !(glm::dot(hit->hitpoint - start, direction) >= 0)) return std::nullopt;
        return Found{.objectId = objectId, .distance = glm::dot(hit->hitpoint - position, direction), .direction = direction, .point = *hit};
    }

    std::optional<Found> next(const BeamRay& ray, const std::vector<Step>& steps, const Rules& rules) const {
        std::optional<Found> found;
        if (rules.route == Route::Nearest) {
            for (int i = 0; i < size(); ++i) {
                if (!m_elements[i]) continue;
                const auto hit = collide(ray, steps, i, m_elements[i]->area);
                if (hit && (!found || hit->distance < found->distance)) found = hit;
            }
        } else if (steps.size() < rules.path.size()) {
            const int i = rules.path[steps.size()];
            found       = collide(ray, steps, i, m_elements[i]->area);
            if (!found && rules.route == Route::Given) found = collide(ray, steps, i, model_ir::UnlimitedArea{});
        }
        return found;
    }

    /// how the ray goes on from a hit
    Leaving behind(const Found& found, const Rules& rules) const {
        const int objectId = found.objectId;
        const auto& in     = found.direction;
        const auto& at     = found.point.hitpoint;
        const auto& normal = found.point.normal;
        if (found.point.fromBehind) return {.blocked = true};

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
            m_elements[objectId]->behavior);
    }

    std::vector<model_ir::Object> m_objects;
    std::vector<const model_ir::SurfaceElement*> m_elements;  ///< per object
    std::vector<glm::dmat4> m_toLocal;                        ///< per object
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
    std::vector<std::optional<BeamFocus>> result(way.steps.size() + 1, BeamFocus{.offset = glm::dmat2(0.0), .slope = glm::dmat2(0.0)});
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
    return result;
}

//////////////////////////////////////////////////////////////
// a beamline and its ways
//////////////////////////////////////////////////////////////

class BeamTracer {
  public:
    explicit BeamTracer(const model_api::Beamline& beamline) : m_beamline(beamline), m_scene(beamline) {
        for (int i = 0; i < m_scene.size(); ++i)
            if (isSource(beamline.objects[i])) m_sources.push_back(i);
    }

    /// the ways to start on: from every source, or from the origin
    std::vector<std::optional<int>> starts() const {
        if (m_sources.empty()) return {std::nullopt};
        return {m_sources.begin(), m_sources.end()};
    }

    BeamPath trace(const BeamParams& params) const {
        const auto source = checkSource(params.source);
        checkChoose(params.choose);
        if (params.maxHits < 1) throw InvalidInputError() << "maxHits must be >= 1, but is " << params.maxHits;
        if (params.path)
            checkPath(*params.path);
        else
            checkAreas();

        const auto start = startAt(source);
        auto rules       = Rules{.choose = params.choose, .energy = energyOf(start, params.energy), .maxHits = params.maxHits};
        if (params.path) {
            rules.route = Route::Given;
            rules.path  = *params.path;
        }

        const auto way = m_scene.follow(start.middle(), rules);
        if (way.ending == Way::Ending::NeedsEnergy)
            throw InvalidInputError() << (source ? "the source has several energies" : "there is no source to take the energy from")
                                      << ", and the way of the ray at object " << way.endingAt << " depends on it: choose one with `energy`";

        auto focus = bundles(m_scene, start, way, rules);
        BeamPath path{
            .source        = source,
            .choose        = params.choose,
            .start         = start.middle(),
            .startFocus    = focus.front(),
            .hits          = {},
            .ending        = way.ending == Way::Ending::NoSuchOrder ? BeamEnding::NoSuchOrder
                             : way.ending == Way::Ending::MaxHits   ? BeamEnding::MaxHits
                                                                    : BeamEnding::NothingAhead,
            .missed        = {},
            .sequentialEnd = {},
        };
        for (std::size_t i = 0; i < way.steps.size(); ++i) {
            const auto& step    = way.steps[i];
            const auto& element = std::get<model_api::SurfaceElement>(m_beamline.objects[step.objectId]);
            path.hits.push_back(BeamHit{
                .objectId      = step.objectId,
                .coordinates   = coordinatesOf(step.in, step.distance, element.globalTransform, step.local),
                .incoming      = step.in,
                .outgoing      = step.out,
                .blocked       = step.blocked,
                .focus         = focus[i + 1],
                .localPosition = step.local,
                .curvature     = element.curvature,
            });
        }
        return path;
    }

    /// what the ways of the light do not hit. A way that cannot go on without an energy just ends here
    std::vector<int> missedBy(const BeamPath& path) const {
        std::set<int> hit;
        for (const auto& h : path.hits) hit.insert(h.objectId);
        if (m_unboundedDeflector) return without(hit);  // only `path` was allowed to get here

        for (const auto& source : starts()) {
            const auto start = startAt(source);
            for (const auto& [choose, way] : divide(start, energyOf(start, std::nullopt)))
                for (const auto& step : way.steps) hit.insert(step.objectId);
        }
        return without(hit);
    }

    /// where sequential tracing ends for want of a hit
    std::optional<int> sequentialEnd(const std::optional<double>& energy) const {
        if (m_sources != std::vector<int>{0}) return std::nullopt;
        const auto start = startAt(0);
        const auto rules = Rules{.energy = energyOf(start, energy), .route = Route::Listed, .path = elements(), .maxHits = m_scene.size()};
        const auto way   = m_scene.follow(start.middle(), rules);
        if (way.ending != Way::Ending::NothingAhead || way.steps.size() == rules.path.size()) return std::nullopt;
        return rules.path[way.steps.size()];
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
        return std::visit(
            []<typename T>(const T& object) -> Start {
                if constexpr (model_api::isSource<T>())
                    return startOf(object);
                else
                    throw InternalError() << "an element is no source";
            },
            m_beamline.objects[*source]);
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
            throw InvalidInputError() << "object " << *m_unboundedDeflector
                                      << " deflects the beam and needs an area: without end, it can cross the beam somewhere else";
    }

  private:
    std::optional<int> checkSource(const std::optional<int>& source) const {
        if (source) {
            if (std::find(m_sources.begin(), m_sources.end(), *source) == m_sources.end())
                throw InvalidInputError() << "object " << *source << " is no source of the beamline";
            return source;
        }
        if (m_sources.size() > 1) {
            std::ostringstream ids;
            for (const int id : m_sources) ids << (id == m_sources.front() ? "" : ", ") << id;
            throw InvalidInputError() << "the beamline has several sources, choose one with `source`: objects " << ids.str();
        }
        return m_sources.empty() ? std::nullopt : std::optional(m_sources.front());
    }

    const model_ir::SurfaceElement& checkElement(const int objectId) const {
        if (objectId < 0 || objectId >= m_scene.size() || !m_scene.element(objectId))
            throw InvalidInputError() << "object " << objectId << " is no element of the beamline";
        return *m_scene.element(objectId);
    }

    void checkChoose(const std::map<int, int>& choose) const {
        for (const auto& [objectId, order] : choose) {
            const auto& behavior = checkElement(objectId).behavior;
            if (!std::holds_alternative<model_ir::GratingBehavior>(behavior) && !std::holds_alternative<model_ir::RzpBehavior>(behavior))
                throw InvalidInputError() << "nothing to choose at object " << objectId << ": the beam divides at gratings and zone plates only";
        }
    }

    void checkPath(const std::vector<int>& path) const {
        for (const int objectId : path) checkElement(objectId);
    }

    std::vector<int> elements() const { return without({}); }

    std::vector<int> without(const std::set<int>& excluded) const {
        std::vector<int> result;
        for (int i = 0; i < m_scene.size(); ++i)
            if (m_scene.element(i) && !excluded.contains(i)) result.push_back(i);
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

model_api::Pose BeamRay::pose(const BeamCoordinates& coordinates, const model_api::Curvature& curvature) const {
    checkDistance(coordinates.distance);
    checkGrazing(coordinates.grazing);
    return poseOf(*this, coordinates, surfaceHeight(curvature, coordinates.hitX, coordinates.hitZ));
}

BeamCoordinates BeamRay::toward(const glm::dvec3& target, const double distance) const {
    checkDistance(distance);
    const auto way  = target - (position + distance * forward);
    const auto side = way - glm::dot(way, forward) * forward;
    if (!(glm::length(way) > SAME_POINT)) throw InvalidInputError() << "the mirror would stand on its target";

    // half the angle the beam turns by
    const double grazing = std::atan2(glm::length(side), glm::dot(way, forward)) / 2;
    if (grazing < HEAD_ON) throw InvalidInputError() << "the beam hits the target without a mirror";
    return BeamCoordinates{.distance  = distance,
                           .direction = glm::length(side) > HEAD_ON * glm::length(way) ? directionOf(*this, side) : BeamDirection::Up,
                           .grazing   = grazing};
}

model_api::Pose BeamHit::pose(const BeamCoordinates& changed) const {
    // what the hit itself has is possible, also below the element's plane
    if (changed.distance != coordinates.distance) checkDistance(changed.distance);
    if (changed.grazing != coordinates.grazing) checkGrazing(changed.grazing);
    const bool samePoint = changed.hitX == coordinates.hitX && changed.hitZ == coordinates.hitZ;
    return poseOf(incoming, changed, samePoint ? localPosition.y : surfaceHeight(curvature, changed.hitX, changed.hitZ));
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

const BeamRay& BeamPath::end() const {
    if (ending == BeamEnding::MaxHits)
        throw InvalidInputError() << "the beam has no end: it is still hitting elements after " << hits.size() << " hits";
    if (ending == BeamEnding::NoSuchOrder)
        throw InvalidInputError() << "the beam ends at object " << hits.back().objectId << ": this order does not exist at this angle and energy";
    return hits.empty() ? start : hits.back().outgoing;
}

const BeamHit& BeamPath::at(const int objectId) const {
    const auto hit = std::find_if(hits.begin(), hits.end(), [&](const BeamHit& h) { return h.objectId == objectId; });
    if (hit == hits.end()) throw InvalidInputError() << "the ray does not hit object " << objectId;
    return *hit;
}

const BeamFocus& BeamPath::focus(const std::optional<int> after) const {
    if (!after) end();  // throws if there is none
    const auto& found = after ? at(*after).focus : hits.empty() ? startFocus : hits.back().focus;
    if (!found) throw InvalidInputError() << "no focus: the rays next to the beam do not get as far as the beam";
    return *found;
}

std::ostream& operator<<(std::ostream& os, const BeamPath& path) {
    const auto degrees = [](const double rad) { return rad * 180 / PI; };
    const auto isAt    = [](const double a, const double b) { return std::abs(a - b) < 1e-6; };

    std::ostringstream s;  // keeps the flags of `os`
    s << std::fixed;
    for (const auto& hit : path.hits) {
        const auto& c = hit.coordinates;
        s << "object " << std::left << std::setw(5) << hit.objectId << std::right << std::setprecision(1) << std::setw(10) << c.distance << " mm  ";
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
    for (const int objectId : path.missed) s << "object " << std::left << std::setw(5) << objectId << "    missed\n";
    if (path.sequentialEnd) s << "(a sequential trace ends at object " << *path.sequentialEnd << ")\n";
    return os << s.str();
}

BeamPath traceBeam(const model_api::Beamline& beamline, const BeamParams& params) {
    const BeamTracer tracer(beamline);
    auto path          = tracer.trace(params);
    path.missed        = tracer.missedBy(path);
    path.sequentialEnd = tracer.sequentialEnd(params.energy);
    return path;
}

std::vector<BeamPath> traceBeamAll(const model_api::Beamline& beamline, const std::optional<double> energy) {
    const BeamTracer tracer(beamline);
    tracer.checkAreas();
    std::vector<BeamPath> paths;
    for (const auto& source : tracer.starts()) {
        const auto start = tracer.startAt(source);
        for (const auto& [choose, way] : tracer.divide(start, BeamTracer::energyOf(start, energy)))
            paths.push_back(tracer.trace({.source = source, .choose = choose, .energy = energy}));
    }

    // together, these paths are all there are
    std::set<int> hit;
    for (const auto& path : paths)
        for (const auto& h : path.hits) hit.insert(h.objectId);
    const auto end = tracer.sequentialEnd(energy);
    for (auto& path : paths) {
        for (const int id : listedPath(beamline))
            if (!hit.contains(id)) path.missed.push_back(id);
        path.sequentialEnd = end;
    }
    return paths;
}

std::vector<int> listedPath(const model_api::Beamline& beamline) {
    std::vector<int> result;
    for (int i = 0; i < static_cast<int>(beamline.objects.size()); ++i)
        if (isElement(beamline.objects[i])) result.push_back(i);
    return result;
}

}  // namespace rayx
