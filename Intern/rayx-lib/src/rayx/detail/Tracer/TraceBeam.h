/**
 *  @file
 *  @brief Following one ideal ray through a beamline, to see where the beam runs and to place elements on it.
 *
 *  Placing one element after the other: trace, place the next one behind the last, trace again.
 *
 *      beamline.add("m1", mirror, traceBeam(beamline)["source"].after(10000, BeamDirection::Up, 0.03));
 *      beamline.add("screen", detector, traceBeam(beamline)["m1"].after(2000, BeamDirection::Up, pi / 2));
 *
 *  Naming the element before it makes sure that the beam really comes from there: it is an error if the beam misses it.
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
#include <string>
#include <string_view>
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

/**
 *  How an element stands in the beam: these six numbers are its pose, seen from the ray.
 *
 *  With all angles 0 its axes are those of the beam: x right, y up and z along it. So an element, whose surface is its xz plane, lies along the
 *  beam, its edge to it. To stand across, as a slit or a detector does, it needs a `grazing` of pi / 2.
 */
struct BeamCoordinates {
    double distance = 0;  ///< along the ray, from the last element it hit [mm]
    /// where a mirror deflects the beam to, see BeamDirection [rad]. Head on it deflects nowhere: then it is where local z points to
    double direction = BeamDirection::Up;
    /// between the ray and the element's local xz plane [rad]; from 0 to pi / 2, head on. On a curved surface hit off its origin, that is
    /// not the angle to the surface: changing hitX or hitZ shifts the element without turning it
    double grazing = 0;
    double hitX    = 0;  ///< the point of the element that is hit, its local x [mm]
    double hitZ    = 0;  ///< and its local z [mm]
    double spin    = 0;  ///< turns the element about its normal, clockwise as seen from the front's side: head on, the same as `direction` [rad]
};

/// Some of the BeamCoordinates; the others stay as they are
struct BeamChange {
    std::optional<double> distance{};
    std::optional<double> direction{};
    std::optional<double> grazing{};
    std::optional<double> hitX{};
    std::optional<double> hitZ{};
    std::optional<double> spin{};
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
    model_api::Pose after(const BeamCoordinates& coordinates, const model_api::Curvature& curvature = model_api::FlatCurvature{}) const;

    /// how a mirror stands at `distance` that sends the beam to `target`, for `after`. Throws InvalidInputError if the beam gets there without
    BeamCoordinates toward(const glm::dvec3& target, double distance) const;
};

/**
 *  A narrow bundle around the beam: neighbouring rays that leave the source 1 urad beside it, or, if the source's light is parallel, 10 um.
 *  It tells where a point of the source becomes a point again. All distances count from the hit it was asked for [mm]; negative is before
 *  it, a virtual focus.
 *
 *  That is the sharp image of an ideal, narrow beam. Where the real spot is smallest may be elsewhere: the source has a size, mirrors have
 *  aberrations and edges. Trace rays to see it.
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

    /**
     *  Between the two focal lines, where the spot is as wide as high, or closest to it. nullopt if it is not focused both ways: if a line is
     *  beyond 100 km, or if one is behind the last element that deflects and one before it.
     *
     *  Unlike the focal lines, this and `smallest` depend on how far the source spreads its light each way. They take the standard deviations
     *  of its angles, but not its size. They throw InvalidInputError if the angles have a smooth distribution of values
     */
    std::optional<double> round() const;
    /// where the mean square distance of the rays to the beam is smallest; nullopt if the bundle is parallel. See `round`
    std::optional<double> smallest() const;

    /// Two pairs of opposite rays, started right and left of the beam, and above and below. A distance d on, half a pair is
    /// `offset[pair] + d * slope[pair]` beside it, in components along right and up
    glm::dmat2 offset;
    glm::dmat2 slope;
    std::optional<glm::dvec2> spread;  ///< the source's standard deviation each way, in units of a pair's; nullopt if not known
    double sinceDeflection = 0;        ///< the distance from the last element that deflects, or the source [mm]
};

/// The beam at an element it hits, or at its source
struct RAYX_API BeamHit {
    std::string name;             ///< of the element or source; empty if the beam starts at the origin without a source
    BeamCoordinates coordinates;  ///< `grazing` is negative if the element's plane is hit from below. Of no meaning at the source
    BeamRay incoming;             ///< still at the last hit, or at the source: `distance` starts there
    BeamRay outgoing;
    /// no light goes on from here: a ray of a Tracer ends here, or did so before. It hit a slit's blade or beamstop, or the back of an element
    bool blocked;
    bool isEnd;                       ///< the beam does not go on: the order does not exist, see BeamEnding::NoSuchOrder
    std::optional<BeamFocus> bundle;  ///< behind this hit; nullopt if a neighbouring ray misses an element or has no such order

    glm::dvec3 localPosition;                       ///< the hit point in the element's frame [mm]
    std::optional<model_api::Curvature> curvature;  ///< the element's; nullopt at the source

    /**
     *  the pose of the next object, `distance` behind this hit. Not turned, it has the axes of the beam: x right, y up and z along it. The angles
     *  turn it, one after the other [rad]:
     *  1. `direction` about z, the beam: which side is up for the object. See BeamDirection
     *  2. `grazing` about its x: lifts its z axis out of the beam towards that side. From 0 to pi / 2
     *  3. `spin` about its y, the normal of an element
     *
     *  What that means depends on the object. A source emits along its z, so it needs no angles. The surface of an element is its xz plane:
     *  - `after(500)`: a source that goes on along the beam. An element would have its edge to the beam
     *  - `after(500, BeamDirection::Up, pi / 2)`: a slit, foil or detector across the beam, its x right and its z up
     *  - `after(500, BeamDirection::Left, grazing)`: a mirror that deflects to the left, by twice the grazing angle
     *
     *  All of these throw InvalidInputError as BeamRay::after, if the beam ends here, and if there is no distance, as that of a focus that does
     *  not exist
     */
    model_api::Pose after(std::optional<double> distance, double direction = 0, double grazing = 0, double spin = 0) const;
    /// turned by `rotation` instead, against the axes of the beam. See model_api::toPose for quaternions
    model_api::Pose after(std::optional<double> distance, const glm::dquat& rotation) const;
    /// with all coordinates, for an element hit off its origin. `curvature` is that element's, and matters only then
    model_api::Pose after(const BeamCoordinates& coordinates, const model_api::Curvature& curvature = model_api::FlatCurvature{}) const;

    /// the pose of this element itself, with some of its coordinates changed. Throws as BeamRay::after, and at the source, which has none
    model_api::Pose poseWith(const BeamChange& change) const;

    /// the focus behind this hit. Throws InvalidInputError if a neighbouring ray got lost
    const BeamFocus& focus() const;
};

/// why a path ends
enum class BeamEnding {
    NothingAhead,  ///< the ray hits no further element
    NoSuchOrder,   ///< the last element diffracts nothing into this order at this angle and energy
    MaxHits,       ///< BeamParams::maxHits: it runs in circles
};

/// One way through the beamline, as it was when it was traced
struct RAYX_API BeamPath {
    BeamHit start;                      ///< the source. Its name is empty if there is none: then the beam starts at the origin, along z
    std::vector<BeamHit> hits;          ///< every hit, in order
    std::map<std::string, int> choose;  ///< the orders chosen, as in BeamParams
    BeamEnding ending;
    std::vector<std::string> missed;  ///< the elements that neither this ray hits nor any of traceBeamAll
    /// the element where sequential tracing ends, as the ray does not hit it when it is its turn. nullopt if there is none, and if the
    /// beamline cannot be traced sequentially
    std::optional<std::string> sequentialEnd;
    std::vector<std::string> objectNames;  ///< of the whole beamline

    /**
     *  the hit on the element `name`, or the start if it is the source.
     *
     *  throws InvalidInputError if the beam does not hit it, and if it does several times: then say which one is meant, by `hitsOn`
     */
    const BeamHit& operator[](std::string_view name) const;

    /// all hits on the element `name`, in order; none if the beam misses it. Throws InvalidInputError if there is no such element
    std::vector<BeamHit> hitsOn(std::string_view name) const;
};

/// a table of the hits, in degrees
RAYX_API std::ostream& operator<<(std::ostream& os, const BeamPath& path);

struct BeamParams {
    /// the name of the source to start from. nullopt: the only one. A beamline without any is entered at the origin, along +z
    std::optional<std::string> source{};
    /// which way to go where the beam divides: the order, by the name of a grating or zone plate. The others take their `diffractionOrder`.
    /// Any other object here is an error.
    ///
    /// It holds for every time the beam gets there. To go another way each time, as in an interferometer with beam splitters, an element
    /// would need a list of choices, one per hit
    std::map<std::string, int> choose{};
    /// [eV]. nullopt: the source's, the middle of its distribution. It is needed at gratings, zone plates and asymmetrically cut crystals
    /// only, if there is no source, or one with a list of energies
    std::optional<double> energy{};
    bool actual = false;  ///< through the objects where they are, with their offsets and misalignments, not where they are planned to be
    int maxHits = 1000;
};

/**
 *  follows one ray. It starts in the middle of what the source emits: of the origins, the angles and the energies.
 *
 *  The ray hits the nearest element, in whichever order they are listed. So whatever deflects it needs an area: without end, a mirror would
 *  cross the beam somewhere else. Only a whole body, see UnlimitedArea, needs none. Slits, foils and detectors without an area let the beam
 *  pass, but they count as hits wherever it crosses their plane.
 *
 *  It does not tell whether a crystal reflects at this angle.
 *
 *  throws InvalidInputError if there are several sources and none is given, if an element that deflects has no area, and if the ray
 *  needs an energy and has none
 */
RAYX_API BeamPath traceBeam(const model_api::Beamline& beamline, const BeamParams& params = {});

/// every way of the light, to draw them: one per source, and both at a zone plate with an additional order 0. Gratings take their
/// `diffractionOrder`. `energy` and `actual` as in BeamParams, for all sources
RAYX_API std::vector<BeamPath> traceBeamAll(const model_api::Beamline& beamline, std::optional<double> energy = std::nullopt, bool actual = false);

}  // namespace rayx
