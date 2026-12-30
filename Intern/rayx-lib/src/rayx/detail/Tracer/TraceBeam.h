/**
 *  @file
 *  @brief Following one ideal ray through a beamline, to see where the beam runs and to place elements on it.
 *
 *  Placing one element after the other: trace, place the next one at the end of the beam, trace again.
 *
 *      mirror.globalTransform = toTransform(traceBeam(beamline).end().pose({.distance = 10000, .direction = BeamDirection::Up, .grazing = 0.03}));
 *      beamline.objects.push_back(mirror);
 *      screen.globalTransform = toTransform(traceBeam(beamline).end().pose({.distance = 2000}));
 *      beamline.objects.push_back(screen);
 *
 *  The ray meets the elements where a Tracer's rays do, by the same functions, but nothing about it is random: no slope error, no
 *  diffraction at slits. It has no intensity, and it goes on behind an absorber, marked as blocked. It runs on the cpu, on one thread, and
 *  needs no device and no material data.
 */

#pragma once

#include <array>
#include <glm/glm.hpp>
#include <map>
#include <optional>
#include <ostream>
#include <vector>

#include "rayx/detail/BuildConfig.h"
#include "rayx/detail/Model/Pose.h"
#include "rayx/detail/Model/model_api.h"

namespace rayx {

/**
 *  Directions across the beam are angles [rad] from its `up`, turning towards its left. Its right is the one of whoever the beam travels
 *  towards: for a beam along +z with y up, up is +y and right is +x.
 */
struct BeamDirection {
    static constexpr double Up    = 0;
    static constexpr double Left  = 1.57079632679489661923;
    static constexpr double Down  = 3.14159265358979323846;
    static constexpr double Right = -1.57079632679489661923;
};

/// How an element stands in the beam: these six numbers are its pose, seen from the ray
struct BeamCoordinates {
    double distance = 0;  ///< along the ray, from the last element it hit [mm]
    /// where a mirror deflects the beam to, see BeamDirection [rad]. Head on it deflects nowhere: then it is where local z points to
    double direction = BeamDirection::Up;
    /// between the ray and the element's local xz plane [rad]; from 0 to pi / 2, head on. On a curved surface hit off its origin, that is
    /// not the angle to the surface: changing hitX or hitZ shifts the element without turning it
    double grazing = 1.57079632679489661923;
    double hitX    = 0;  ///< the point of the element that is hit, its local x [mm]
    double hitZ    = 0;  ///< and its local z [mm]
    double spin    = 0;  ///< turns the element about its normal, clockwise as seen from the front's side: head on, the same as `direction` [rad]
};

/// A point of the beam, and its axes there: unit vectors, perpendicular to each other
struct RAYX_API BeamRay {
    glm::dvec3 position;  ///< global [mm]
    glm::dvec3 forward;   ///< where it travels
    glm::dvec3 right;     ///< at every deflection the axes make the smallest turn that takes `forward` along

    glm::dvec3 up() const { return glm::cross(forward, right); }

    /// the direction across the beam at the angle `direction`, see BeamDirection
    glm::dvec3 across(double direction) const;

    /**
     *  the pose of an element that this ray hits as `coordinates` say. `curvature` matters only if it is hit off its origin.
     *
     *  throws InvalidInputError if the distance is negative, as to a virtual focus, if the grazing angle is not from 0 to pi / 2, or if the
     *  surface does not reach to hitX and hitZ
     */
    model_api::Pose pose(const BeamCoordinates& coordinates, const model_api::Curvature& curvature = model_api::FlatCurvature{}) const;

    /// how a mirror stands at `distance` that sends the beam to `target`, for `pose`. Throws InvalidInputError if the beam gets there without
    BeamCoordinates toward(const glm::dvec3& target, double distance) const;
};

/**
 *  A narrow bundle around the beam: neighbouring rays that leave the source 1 urad beside it, or, if the source's light is parallel, 10 um.
 *  It tells where a point of the source becomes a point again. That is the sharp image, and not always where the beam of an extended source
 *  is narrowest. All distances count from the end of the beam it was asked for [mm]; negative is before it, a virtual focus.
 */
struct RAYX_API BeamFocus {
    /// where the bundle is narrowest along `direction`, see BeamDirection; nullopt if it is parallel: beyond 100 km
    std::optional<double> along(double direction) const;
    std::optional<double> vertical() const { return along(BeamDirection::Up); }
    std::optional<double> horizontal() const { return along(BeamDirection::Right); }

    /// a focal line. The bundle is narrow along `direction`, from 0 to pi [rad]: a slit placed with this direction has its height along it
    struct Line {
        std::optional<double> distance;
        double direction;
    };
    /// Every narrow bundle has two focal lines, perpendicular to each other, maybe at the same distance. The one that converges more is first
    std::array<Line, 2> lines() const;

    /// Two pairs of opposite rays, started right and left of the beam, and above and below. A distance d on, half a pair is
    /// `offset[pair] + d * slope[pair]` beside it, in components along right and up
    glm::dmat2 offset;
    glm::dmat2 slope;
};

/// The ray hitting an element
struct RAYX_API BeamHit {
    int objectId;                 ///< the index in Beamline::objects
    BeamCoordinates coordinates;  ///< `grazing` is negative if the element's plane is hit from below
    BeamRay incoming;             ///< still at the last hit, or at the source: `distance` starts there
    BeamRay outgoing;
    /// no light goes on from here: a ray of a Tracer ends here, or did so before. It hit a slit's blade or beamstop, the back of an element,
    /// or, on a given path, beside the element
    bool blocked;
    std::optional<BeamFocus> focus;  ///< behind this hit; nullopt if a neighbouring ray misses an element or has no such order

    glm::dvec3 localPosition;        ///< the hit point in the element's frame [mm]
    model_api::Curvature curvature;  ///< the element's

    /// the pose of the element with other coordinates: change a copy of `coordinates`, and give it here. Throws as BeamRay::pose
    model_api::Pose pose(const BeamCoordinates& changed) const;
};

/// why a path ends
enum class BeamEnding {
    NothingAhead,  ///< the ray hits no further element
    NoSuchOrder,   ///< the last element diffracts nothing into this order at this angle and energy
    MaxHits,       ///< BeamParams::maxHits: it runs in circles
};

/// One way through the beamline, as it was when it was traced
struct RAYX_API BeamPath {
    std::optional<int> source;  ///< its object id; nullopt if the ray started at the origin, along z
    std::map<int, int> choose;  ///< the orders chosen, as in BeamParams
    BeamRay start;
    std::optional<BeamFocus> startFocus;
    std::vector<BeamHit> hits;
    BeamEnding ending;
    std::vector<int> missed;  ///< object ids of the elements that neither this ray hits nor any of traceBeamAll
    /// the element where sequential tracing ends, as the ray does not hit it when it is its turn. nullopt if there is none, and if the
    /// beamline cannot be traced sequentially
    std::optional<int> sequentialEnd;

    /// the beam behind the last hit. Throws InvalidInputError if there is none: if the ending is NoSuchOrder or MaxHits
    const BeamRay& end() const;

    /// the first hit on the object. Throws InvalidInputError if there is none
    const BeamHit& at(int objectId) const;

    /// the focus behind the last hit, or behind the first one on the object `after`. Throws InvalidInputError as `end` and `at`, and if a
    /// neighbouring ray got lost
    const BeamFocus& focus(std::optional<int> after = std::nullopt) const;
};

/// a table of the hits, in degrees
RAYX_API std::ostream& operator<<(std::ostream& os, const BeamPath& path);

struct BeamParams {
    /// the object id of the source to start from. nullopt: the only one. A beamline without any is entered at the origin, along +z
    std::optional<int> source{};
    /// which way to go where the beam divides: the order, by the object id of a grating or zone plate. The others take their
    /// `diffractionOrder`. Any other object here is an error
    std::map<int, int> choose{};
    /// [eV]. nullopt: the source's, the middle of its distribution. It is needed at gratings, zone plates and asymmetrically cut crystals
    /// only, if there is no source, or one with a list of energies
    std::optional<double> energy{};
    /// object ids: the ray hits exactly these elements, in this order, if need be beside their area. It ends early if it cannot. nullopt: it
    /// hits the nearest one each time
    std::optional<std::vector<int>> path{};
    int maxHits = 1000;
};

/**
 *  follows one ray. It starts in the middle of what the source emits: of the origins, the angles and the energies.
 *
 *  The ray hits the nearest element, in whichever order they are listed. So whatever deflects it needs an area, unless `path` is given: without
 *  end, a mirror would cross the beam somewhere else. Only a whole body, see UnlimitedArea, needs none. Slits, foils and detectors
 *  without an area let the beam pass, but they count as hits wherever it crosses their plane.
 *
 *  It does not tell whether a crystal reflects at this angle.
 *
 *  throws InvalidInputError if there are several sources and none is given, if an element that deflects has no area, and if the ray
 *  needs an energy and has none
 */
RAYX_API BeamPath traceBeam(const model_api::Beamline& beamline, const BeamParams& params = {});

/// every way of the light, to draw them: one per source, and both at a zone plate with an additional order 0. Gratings take their
/// `diffractionOrder`. `energy` is used for all sources, as in BeamParams
RAYX_API std::vector<BeamPath> traceBeamAll(const model_api::Beamline& beamline, std::optional<double> energy = std::nullopt);

/// the elements in the order they are listed, the way of sequential tracing, for BeamParams::path
RAYX_API std::vector<int> listedPath(const model_api::Beamline& beamline);

}  // namespace rayx
