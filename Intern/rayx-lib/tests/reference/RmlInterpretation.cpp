/**
 *  @file
 *  @brief The importer's model of RAY-UI files against beamlines built by hand from an independent reading of them.
 *
 *  The reading, and its evidence:
 *
 *  - Placement. Every object carries worldPosition and world{X,Y,Z}direction, written by Ray-UI (enabled="F": derived,
 *    not editable). They are Ray-UI's frame of the object in global coordinates, misalignment included
 *    (PlaneMirrorMis: the mirror's worldPosition is (1, 2.49, 10002.6) for translation errors 1, 2, 3 mm, while the
 *    following image plane sits on the unmisaligned beam). Without misalignment they follow from distancePreceding,
 *    grazingIncAngle and azimuthalAngle: a mirror at distance d, grazing theta, azimuth a has the frame
 *    Rz(a) Rx(-theta) at d along the incoming beam (PlaneMirrorDef: worldXdirection = (cos 7.5, sin 7.5, 0)), and the
 *    next object's frame is the beam frame turned by the deflection, Rz(a) Rx(-2 theta) Rz(-a). The hand built
 *    transforms below are derived that way and agree with the world* values written in the files.
 *  - Frames. For mirrors, gratings, zone plates and crystals Ray-UI's frame is rayx's: worldYdirection is the surface
 *    normal (a 40 degree mirror has worldY = (0, cos 40, -sin 40)). Image planes, slits and foils have the beam along
 *    worldZdirection; rayx needs the surface in local xz with arriving rays travelling along local -y, so their
 *    globalTransform is Ray-UI's frame turned by -90 degrees about x: columns (X, -Z, Y). That is support/Beamline.h's
 *    screenAt.
 *  - Groups. world* values of objects inside a <group> are relative to the group's own world* frame:
 *    global = groupPosition + groupFrame * local (groupTransform.rml: an image plane at (0, 0, 1000) in a group at
 *    (42, 0, 0) whose z points along global y).
 *  - Units. Lengths mm as written; angles in the file are degrees (grazingIncAngle 40 matches worldY above), except
 *    divergences and misalignment rotations, which are mrad (horDiv 1 gives rays at +-0.5 mrad in MatrixSource.csv;
 *    rotationXerror 1 turns worldY by 1e-3 rad). Coating and foil thicknesses are nm, as rayx wants them (the RML
 *    writes thickness="10" for an Au layer, which only makes sense in nm). Energies eV.
 *  - Roughness. rayx models none: a nonzero roughness (roughnessSubstrate, the coatings' roughnesses, a <layer>'s
 *    roughness attribute) is skipped and reported, a zero one is simply not used.
 *  - Coatings. surfaceCoating 0 is none, 1 one layer (materialCoating1, densityCoating1, thicknessCoating1, or the
 *    same without the suffix in hand-written files), 2 several: either a <layer> list, first
 *    <layer> on top, repeated cyclically up to NumberOfLayer, or RAY-UI's optional top layer (materialTopLayer ...,
 *    absent with an empty material) over numberLayer layers alternating coating 1 and coating 2, coating 1 first.
 *  - Areas. totalWidth is the extent along local x, totalLength (mirrors) or totalHeight (foils, slits) the other one:
 *    RectArea{width = along x, height = along local z}.
 *  - Materials. A material written with a density (densitySubstrate 19.3) is ChemicalMaterial{formula, that density}. A coating
 *    layer gives no density; Ray-UI's automatic density for Au is 19.3 (densitySubstrate auto="T" 19.3 in the same
 *    files), so a layer of Au is ChemicalMaterial{"Au", 19.3}.
 *  - Gratings. Ray-UI's alpha and beta are angles from the normal with sin(alpha) + sin(beta) = m N lambda
 *    (SphereGrating.rml: alpha 5.3565, beta -4.6435, N = 1000/mm, 100 eV), so the grazing angle is 90 - alpha. In the
 *    grating's frame, order m = +1 lowers the ray's z component by N lambda (derived from the world* frames of the
 *    grating and the following image plane). rayx's sign of the order is read off a traced flat grating, below.
 *  - Ray-UI's reflectivityType "100%" is a mirror of materials::IdealConductor without a coating, its transmissionType "100%" a foil of
 *    materials::Vacuum.
 *
 *  Not representable, and so not compared field by field: a matrix source correlates position and angle (RayUi.h),
 *  which neither PointSource nor ProductSource can express; its emitted rays are compared instead.
 */

#include <gtest/gtest.h>

#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

#include "reference/RayUi.h"
#include "support/Backends.h"
#include "support/Beamline.h"

using namespace rayx;
using namespace rayx::test;
using namespace rayx::test::reference;

namespace {

/// rotation entries: the files print 15-17 digits, hand derivations are exact up to rounding
constexpr double ROTATION_TOLERANCE = 1e-12;
/// positions up to 1e4 mm, the same relative precision
constexpr double POSITION_TOLERANCE = 1e-8;
/// parameters copied from the file: relative to their size
constexpr double PARAMETER_TOLERANCE = 1e-12;

//////////////////////////////////////////////////////////////
// comparing model values field by field
//////////////////////////////////////////////////////////////

template <typename T>
struct IsVariant : std::false_type {};
template <typename... T>
struct IsVariant<std::variant<T...>> : std::true_type {};

template <typename T>
struct IsVector : std::false_type {};
template <typename T>
struct IsVector<std::vector<T>> : std::true_type {};

template <typename T>
struct IsOptional : std::false_type {};
template <typename T>
struct IsOptional<std::optional<T>> : std::true_type {};

/// a distribution that always gives one value, as that value
std::optional<double> fixedValue(const Distribution& d) {
    if (const auto* v = std::get_if<double>(&d)) return *v;
    if (const auto* u = std::get_if<UniformDistribution>(&d); u && u->width == 0) return u->center;
    if (const auto* g = std::get_if<GaussianDistribution>(&d); g && g->standardDeviation == 0) return g->mean;
    return std::nullopt;
}

#define FIELD(name) expectSame(actual.name, expected.name, at + "." #name)

template <typename T>
void expectSame(const T& actual, const T& expected, const std::string& at) {
    if constexpr (std::is_same_v<T, double>) {
        EXPECT_NEAR(actual, expected, PARAMETER_TOLERANCE * std::max(1.0, std::abs(expected))) << at;
    } else if constexpr (std::is_same_v<T, int> || std::is_enum_v<T> || std::is_same_v<T, bool> || std::is_same_v<T, std::string>) {
        EXPECT_TRUE(actual == expected) << at;
    } else if constexpr (std::is_same_v<T, std::complex<double>>) {
        EXPECT_NEAR(actual.real(), expected.real(), PARAMETER_TOLERANCE) << at << ".real";
        EXPECT_NEAR(actual.imag(), expected.imag(), PARAMETER_TOLERANCE) << at << ".imag";
    } else if constexpr (std::is_same_v<T, Distribution>) {
        // a distribution with no spread is its value, however it is written
        const auto a = fixedValue(actual), e = fixedValue(expected);
        if (a && e) return expectSame(*a, *e, at);
        ASSERT_EQ(actual.index(), expected.index()) << at << ": another kind of distribution";
        std::visit([&]<typename A>(const A& x) { expectSame(x, std::get<A>(expected), at); }, actual);
    } else if constexpr (IsVariant<T>::value) {
        ASSERT_EQ(actual.index(), expected.index()) << at << " holds alternative " << actual.index() << ", expected " << expected.index();
        std::visit([&]<typename A>(const A& x) { expectSame(x, std::get<A>(expected), at); }, actual);
    } else if constexpr (IsOptional<T>::value) {
        ASSERT_EQ(actual.has_value(), expected.has_value()) << at;
        if (actual) expectSame(*actual, *expected, at);
    } else if constexpr (IsVector<T>::value || std::is_same_v<T, std::array<double, 6>> || std::is_same_v<T, LocalElectricField>) {
        ASSERT_EQ(actual.size(), expected.size()) << at;
        for (size_t i = 0; i < actual.size(); ++i) expectSame(actual[i], expected[i], at + "[" + std::to_string(i) + "]");
    } else if constexpr (std::is_same_v<T, ChemicalMaterial>) {
        FIELD(formula);
        FIELD(density);
    } else if constexpr (std::is_same_v<T, ConstantRefractiveIndex>) {
        EXPECT_EQ(actual.refractiveIndex, expected.refractiveIndex) << at << ".refractiveIndex";
    } else if constexpr (std::is_same_v<T, CoatingLayer>) {
        FIELD(material);
        FIELD(thickness);
    } else if constexpr (std::is_same_v<T, UnlimitedArea> || std::is_same_v<T, FlatCurvature> || std::is_same_v<T, DetectorBehavior>) {
    } else if constexpr (std::is_same_v<T, RectArea>) {
        FIELD(width);
        FIELD(height);
    } else if constexpr (std::is_same_v<T, EllipseArea>) {
        FIELD(horizontalDiameter);
        FIELD(verticalDiameter);
    } else if constexpr (std::is_same_v<T, TrapezoidArea>) {
        FIELD(topWidth);
        FIELD(bottomWidth);
        FIELD(height);
    } else if constexpr (std::is_same_v<T, SphereRadius>) {
        FIELD(radius);
        FIELD(bend);
    } else if constexpr (std::is_same_v<T, CylinderRadius>) {
        FIELD(direction);
        FIELD(radius);
        FIELD(bend);
    } else if constexpr (std::is_same_v<T, ToroidRadii>) {
        FIELD(meridionalRadius);
        FIELD(sagittalRadius);
        FIELD(meridionalBend);
        FIELD(sagittalBend);
    } else if constexpr (std::is_same_v<T, EllipsoidArms>) {
        FIELD(entranceArmLength);
        FIELD(exitArmLength);
        FIELD(grazingAngle);
    } else if constexpr (std::is_same_v<T, ParaboloidArm>) {
        FIELD(focusArmLength);
        FIELD(grazingAngle);
        FIELD(focus);
    } else if constexpr (std::is_same_v<T, ConeRadii>) {
        FIELD(upstreamRadius);
        FIELD(downstreamRadius);
        FIELD(length);
        FIELD(bend);
    } else if constexpr (std::is_same_v<T, SlopeError>) {
        FIELD(saggitalRms);
        FIELD(meridionalRms);
    } else if constexpr (std::is_same_v<T, SlitBehavior>) {
        FIELD(slitArea);
        FIELD(beamstopArea);
    } else if constexpr (std::is_same_v<T, FoilBehavior>) {
        FIELD(substrate);
        FIELD(substrateThickness);
        FIELD(coating);
    } else if constexpr (std::is_same_v<T, MirrorBehavior>) {
        FIELD(substrate);
        FIELD(coating);
    } else if constexpr (std::is_same_v<T, GratingBehavior>) {
        FIELD(diffractionOrder);
        FIELD(lineDensity);
        FIELD(vls);
    } else if constexpr (std::is_same_v<T, UniformDistribution>) {
        FIELD(center);
        FIELD(width);
    } else if constexpr (std::is_same_v<T, GaussianDistribution>) {
        FIELD(mean);
        FIELD(standardDeviation);
    } else if constexpr (std::is_same_v<T, ValuesDistribution>) {
        FIELD(couplingId);
        FIELD(values);
    } else if constexpr (std::is_same_v<T, LinSpaceDistribution>) {
        FIELD(couplingId);
        FIELD(from);
        FIELD(to);
        FIELD(numSamples);
    } else if constexpr (std::is_same_v<T, WeightedValuesDistribution>) {
        FIELD(values);
        FIELD(weights);
    } else if constexpr (std::is_same_v<T, WeightedValuesDistribution::Weighted>) {
        FIELD(weights);
        FIELD(smooth);
    } else {
        ADD_FAILURE() << at << ": these tests do not compare a " << typeid(T).name() << " field by field";
    }
}

std::string str(const glm::dmat4& m) {
    std::ostringstream os;
    os.precision(12);
    for (int row = 0; row < 3; ++row) {
        os << "\n  ";
        for (int col = 0; col < 4; ++col) os << m[col][row] << (col < 3 ? "  " : "");
    }
    return os.str();
}

void expectTransform(const glm::dmat4& actual, const glm::dmat4& expected, const std::string& at, const double rotationTolerance = ROTATION_TOLERANCE,
                     const double positionTolerance = POSITION_TOLERANCE) {
    double rotation = 0, position = 0;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) rotation = std::max(rotation, std::abs(actual[col][row] - expected[col][row]));
        position = std::max(position, std::abs(actual[3][row] - expected[3][row]));
    }
    EXPECT_LE(rotation, rotationTolerance) << at << ": orientation differs. columns are local x, y, z, position; actual:" << str(actual)
                                           << "\nexpected:" << str(expected);
    EXPECT_LE(position, positionTolerance) << at << ": position differs. actual:" << str(actual) << "\nexpected:" << str(expected);
}

enum class BehaviorCheck { Full, KindOnly };

void expectElement(const Child& child, const Child& expectedChild, const std::string& at, const BehaviorCheck behaviorCheck = BehaviorCheck::Full) {
    const auto* element  = std::get_if<SurfaceElement>(&child.object);
    const auto& expected = std::get<SurfaceElement>(expectedChild.object);
    ASSERT_NE(element, nullptr) << at << " is not a surface element";
    expectTransform(globalTransform(child), globalTransform(expectedChild), at + "'s transform");
    expectSame(element->area, expected.area, at + ".area");
    expectSame(element->curvature, expected.curvature, at + ".curvature");
    expectSame(element->slopeError, expected.slopeError, at + ".slopeError");
    if (behaviorCheck == BehaviorCheck::Full)
        expectSame(element->behavior, expected.behavior, at + ".behavior");
    else
        EXPECT_EQ(element->behavior.index(), expected.behavior.index()) << at << ".behavior is another kind of behavior";
}

//////////////////////////////////////////////////////////////
// building the expectations
//////////////////////////////////////////////////////////////

glm::dmat4 rotZ(const double a) {
    glm::dmat4 m(1.0);
    m[0] = glm::dvec4(std::cos(a), std::sin(a), 0, 0);
    m[1] = glm::dvec4(-std::sin(a), std::cos(a), 0, 0);
    return m;
}

glm::dmat4 rotX(const double a) { return placeRotatedAboutX({0, 0, 0}, a); }

glm::dmat4 translate(const glm::dvec3 p) {
    glm::dmat4 m(1.0);
    m[3] = glm::dvec4(p, 1);
    return m;
}

/// Ray-UI's world* frame as written in a file, for a mirror-like object: the frame is rayx's
glm::dmat4 rayUiFrame(const glm::dvec3 position, const glm::dvec3 x, const glm::dvec3 y, const glm::dvec3 z) {
    glm::dmat4 m(1.0);
    m[0] = glm::dvec4(x, 0);
    m[1] = glm::dvec4(y, 0);
    m[2] = glm::dvec4(z, 0);
    m[3] = glm::dvec4(position, 1);
    return m;
}

/// Ray-UI's world* frame of an image plane, slit or foil, turned to rayx's: columns (X, -Z, Y)
glm::dmat4 beamFrame(const glm::dvec3 position, const glm::dvec3 x, const glm::dvec3 y, const glm::dvec3 z) { return rayUiFrame(position, x, -z, y); }

Child element(const glm::dmat4& transform, Area area, Curvature curvature, Behavior behavior) {
    return surface(transform, std::move(behavior), std::move(curvature), std::move(area));
}

Child imagePlane(const glm::dmat4& transform) { return element(transform, UnlimitedArea{}, FlatCurvature{}, DetectorBehavior{}); }

/// Ray-UI's "100%" reflectivity
MirrorBehavior idealMirror() { return MirrorBehavior{materials::IdealConductor, {}}; }

const ChemicalMaterial AU = {"Au", 19.3};  ///< Ray-UI's Au, see the file comment

/// the text of an input file
std::string readInput(const std::string& file) {
    std::ifstream in(input(file));
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

/// `text` with its only occurrence of `from` replaced by `to`; fails the test if `from` does not occur exactly once
std::string replaceOnce(std::string text, const std::string& from, const std::string& to) {
    const auto at = text.find(from);
    EXPECT_NE(at, std::string::npos) << "not in the file: " << from;
    if (at == std::string::npos) return text;
    EXPECT_EQ(text.find(from, at + 1), std::string::npos) << "more than once in the file: " << from;
    return text.replace(at, from.size(), to);
}

struct LoggedImport {
    Beamline beamline;
    std::string log;  ///< everything the importer wrote, verbose messages included
};

/**
 *  imports `text`, written to a temporary file of the given name, with the verbose log captured. Two imports under the
 *  same name write the same path into their messages, so their logs can be compared line for line.
 */
LoggedImport importText(const std::string& text, const std::string& name) {
    const auto path = std::filesystem::path(testing::TempDir()) / name;
    std::ofstream(path) << text;
    std::ostringstream log;
    const bool verbose = logVerboseEnabled();
    setLogStream(&log);
    setLogVerboseEnabled(true);
    LoggedImport result;
    try {
        result.beamline = importRml(path);
    } catch (const std::exception& e) { ADD_FAILURE() << "importRml(" << name << ") threw: " << e.what(); }
    setLogVerboseEnabled(verbose);
    setLogStream(&std::cout);
    result.log = log.str();
    return result;
}

/// the behavior of object `index`, if it is a surface element with a behavior of type T
template <typename T>
std::optional<T> behaviorAt(const Beamline& beamline, const size_t index) {
    if (index >= beamline.objects.size()) return std::nullopt;
    const auto* element = std::get_if<SurfaceElement>(&beamline.objects[index].object);
    if (element == nullptr) return std::nullopt;
    const auto* behavior = std::get_if<T>(&element->behavior);
    if (behavior == nullptr) return std::nullopt;
    return *behavior;
}

/// MultilayerCone.rml's coating, as written there: two 10 nm Au layers, both smooth
const std::string CONE_LAYERS = R"(      <layer material="Au" thickness="10" roughness="0">layer0</layer>
      <layer material="Au" thickness="10" roughness="0">layer1</layer>
)";

/// two Au layers told apart by their thickness, with the given roughness attributes
std::string distinctLayers(const std::string& roughness0, const std::string& roughness1) {
    return R"(      <layer material="Au" thickness="11" roughness=")" + roughness0 + R"(">layer0</layer>
      <layer material="Au" thickness="12" roughness=")" +
           roughness1 + R"(">layer1</layer>
)";
}

/**
 *  s in rayx's grating equation, in the grating's frame: out_z - in_z = s m N lambda. Read off one ray on a flat
 *  grating of order +1, since the api documents no sign convention.
 */
int rayxOrderSign() {
    constexpr double alpha = 0.2;
    const auto grating     = surface(mirrorAt({0, 0, 100}, alpha), GratingBehavior{.diffractionOrder = 1, .lineDensity = 1000, .vls = {}});
    const auto rays        = trace(beamlineOf({pointSource(1, 100.0), grating}), backends().front());
    const auto hits        = eventsAt(rays, 1);
    if (hits.size() != 1) throw std::runtime_error("the grating probe ray did not hit the grating");
    return rays.directionZ[hits[0]] > std::cos(alpha) ? 1 : -1;
}

/// rayx's order for Ray-UI's order m: Ray-UI's order +1 lowers z by N lambda (file comment), so -m s
int rayxOrder(const int rayUiOrder) { return -rayUiOrder * rayxOrderSign(); }

/// a coating parameter as RAY-UI writes it
std::string coatingParam(const std::string& id, const std::string& value) {
    return R"(    <param id=")" + id + R"(" enabled="T">)" + value + "</param>\n";
}

/// Ellipsoid.rml (a gold mirror, "Substrate only") with its block of coating parameters replaced by `block`
std::string ellipsoidWithCoating(const std::string& block) {
    const auto text  = readInput("Ellipsoid.rml");
    const auto begin = text.find(R"(    <param id="surfaceCoating")");
    const auto last  = text.find(R"(<param id="densityTopLayer")", begin);
    EXPECT_NE(begin, std::string::npos);
    EXPECT_NE(last, std::string::npos);
    const auto end = text.find('\n', last) + 1;
    return text.substr(0, begin) + block + text.substr(end);
}

/// one coating layer's parameters: material, density, thickness and roughness under the given id suffix
std::string layerParams(const std::string& suffix, const std::string& material, const std::string& density, const std::string& thickness,
                        const std::string& roughness) {
    return coatingParam("material" + suffix, material) + coatingParam("density" + suffix, density) + coatingParam("thickness" + suffix, thickness) +
           coatingParam("roughness" + suffix, roughness);
}

/// the coating of the mirror at object 1 of `import`, after checking that there is one
std::optional<Coating> mirrorCoating(const LoggedImport& import) {
    const auto mirror = behaviorAt<MirrorBehavior>(import.beamline, 1);
    if (!mirror) return std::nullopt;
    return mirror->coating;
}

const ChemicalMaterial NI = {"Ni", 8.9};

/// a single coating (surfaceCoating 1) of 7 nm Au, its parameters under `suffix`, with the given roughness
std::string singleCoating(const std::string& suffix, const std::string& roughness) {
    return R"(    <param id="surfaceCoating" comment="One Coating" enabled="T">1</param>)"
           "\n" +
           layerParams(suffix, "Au", "19.3", "7", roughness);
}

/**
 *  RAY-UI's multiple coatings (surfaceCoating 2): numberLayer 3 of coating 1 (Au 6 nm) and coating 2 (Ni 8.9, 7 nm),
 *  under a top layer of Au 5 nm if `top`, else under an empty one; the roughnesses as given
 */
std::string multipleCoatings(const bool top, const std::string& rTop, const std::string& r1, const std::string& r2) {
    return R"(    <param id="surfaceCoating" comment="Multilayer Coating" enabled="T">2</param>)"
           "\n" +
           coatingParam("numberLayer", "3") + layerParams("Coating1", "Au", "19.3", "6", r1) + layerParams("Coating2", "Ni", "8.9", "7", r2) +
           layerParams("TopLayer", top ? "Au" : "", top ? "19.3" : "0", top ? "5" : "0", rTop);
}

/// the reason the importer gives for a skipped roughness
const std::string NO_ROUGHNESS = "rayx models no roughness";

/// the lines of `log` that report a skipped roughness
std::vector<std::string> roughnessSkips(const std::string& log) {
    std::vector<std::string> lines;
    std::istringstream in(log);
    for (std::string line; std::getline(in, line);)
        if (line.find(NO_ROUGHNESS) != std::string::npos) lines.push_back(line);
    return lines;
}

/// `log` without the lines that report a skipped roughness
std::string withoutRoughnessSkips(const std::string& log) {
    std::string result;
    std::istringstream in(log);
    for (std::string line; std::getline(in, line);)
        if (line.find(NO_ROUGHNESS) == std::string::npos) result += line + "\n";
    return result;
}

}  // namespace

#define IMPORT_OR_RETURN(var, file, objectCount)                                                     \
    Beamline var;                                                                                    \
    try {                                                                                            \
        var = importRml(input(file));                                                                \
    } catch (const std::exception& e) { FAIL() << "importRml(" << file << ") threw: " << e.what(); } \
    ASSERT_EQ(var.objects.size(), static_cast<size_t>(objectCount)) << file << ": every object is supported";

/// a 40 degree plane mirror 10 m behind a matrix source, rectangle 50 x 200 mm, 100% reflectivity
TEST(Reference_RmlImport, PlaneMirror) {
    IMPORT_OR_RETURN(beamline, "PlaneMirror.rml", 2);
    ASSERT_TRUE(isSource(beamline.objects[0].object));
    expectTransform(globalTransform(beamline.objects[0]), glm::dmat4(1.0), "the source's transform");
    expectElement(beamline.objects[1], element(mirrorAt({0, 0, 10000}, 40 * DEG), RectArea{50, 200}, FlatCurvature{}, idealMirror()), "mirror",
                  BehaviorCheck::KindOnly);
}

/// a 10 degree plane mirror turned by an azimuth of 7.5 degrees, and the image plane 1 m behind it on the deflected beam
TEST(Reference_RmlImport, AzimuthalAngle) {
    IMPORT_OR_RETURN(beamline, "PlaneMirrorDef.rml", 3);
    const double theta = 10 * DEG, az = 7.5 * DEG;
    const glm::dvec3 mirrorPosition(0, 0, 10000);
    expectElement(beamline.objects[1],
                  element(translate(mirrorPosition) * rotZ(az) * rotX(-theta), RectArea{50, 200}, FlatCurvature{}, idealMirror()), "mirror",
                  BehaviorCheck::KindOnly);

    const auto deflected = rotZ(az) * rotX(-2 * theta) * rotZ(-az);
    const auto position  = mirrorPosition + 1000.0 * glm::dvec3(deflected * glm::dvec4(0, 0, 1, 0));
    expectElement(beamline.objects[2], imagePlane(translate(position) * deflected * rotX(-PI / 2)), "image plane");

    // the same from the world* values Ray-UI wrote into the file
    expectTransform(
        globalTransform(beamline.objects[2]),
        beamFrame({-44.642586970855817, 339.09411358656831, 10939.692620785909}, {0.99897253794230401, 0.0078043491504134225, 0.044642586970855817},
                  {0.0078043491504134225, 0.94072008284360431, -0.33909411358656832},
                  {-0.044642586970855817, 0.33909411358656832, 0.93969262078590832}),
        "image plane from the file's world*");
}

/// misalignment is part of Ray-UI's world* frame of the misaligned element; the next element does not move
TEST(Reference_RmlImport, Misalignment) {
    IMPORT_OR_RETURN(beamline, "PlaneMirrorMis.rml", 3);
    expectTransform(
        globalTransform(beamline.objects[1]),
        rayUiFrame({1.0000064779767543, 2.4905666298342277, 10002.607118122825}, {0.99999350001304166, 0.0026071167947650411, -0.0024905569026448617},
                   {-0.0029979940106710521, 0.98497648268928562, -0.17266250484964957},
                   {0.0020029886616849358, 0.17266884922029721, 0.98497789647552969}),
        "misaligned mirror");
    expectElement(beamline.objects[2], imagePlane(screenAt({0, 1000 * std::sin(20 * DEG), 10000 + 1000 * std::cos(20 * DEG)}, 20 * DEG)),
                  "image plane");
}

/**
 *  The misalignment is kept apart, so the planned mirror is where grazingIncAngle and distancePreceding put it: at 7 degrees, 10 m from the
 *  source. The file has errors of 1, 2 and 3 mm, and of 4, 5 and 6 mrad. Ray-UI turns the mirror by them about x, y and z, each by the right
 *  hand rule, against which a pitch is, and then shifts it along its turned axes. The other order puts the planned mirror 7e-3 mm off
 */
TEST(Reference_RmlImport, MisalignmentIsNotPlanned) {
    IMPORT_OR_RETURN(beamline, "pm_ell_ip_200mirrormis.rml", 4);
    const auto& mirror = beamline.objects[1];
    expectTransform(globalTransform(mirror, false), mirrorAt({0, 0, 10000}, 7 * DEG), "planned mirror");
    EXPECT_NEAR(mirror.misalignment.pitch, -4e-3, 1e-12);
    EXPECT_NEAR(mirror.misalignment.yaw, 5e-3, 1e-12);
    EXPECT_NEAR(mirror.misalignment.roll, 6e-3, 1e-12);
    EXPECT_NEAR(glm::length(mirror.misalignment.position), std::sqrt(14.0), 1e-9);

    // the planned beam hits every element in its middle, the actual one does not
    const auto planned = traceBeam(beamline), actual = traceBeam(beamline, {.actual = true});
    ASSERT_EQ(planned.hits.size(), 3u);
    for (const auto& hit : planned.hits) EXPECT_NEAR(std::hypot(hit.coordinates.hitX, hit.coordinates.hitZ), 0, 1e-8) << hit.name;
    for (const auto& hit : actual.hits) EXPECT_GT(std::hypot(hit.coordinates.hitX, hit.coordinates.hitZ), 1) << hit.name;
}

/// names are made fit for rayx, and told apart
TEST(Reference_RmlImport, Names) {
    IMPORT_OR_RETURN(beamline, "PlaneMirrorMis.rml", 3);
    std::vector<std::string> names;
    for (const auto& child : beamline.objects) names.push_back(child.name);
    EXPECT_EQ(names, (std::vector<std::string>{"matrix_source", "planemirrormis", "imageplane"}));
}

/**
 *  An ellipsoid with a design angle of 10.1 degrees placed at 10 degrees. Its half axes a and b belong to the arms in the file at 10
 *  degrees, so with p + q = 2 a and p q sin^2(theta) = b^2, the mirror lies elsewhere on this ellipsoid
 */
TEST(Reference_RmlImport, Ellipsoid) {
    IMPORT_OR_RETURN(beamline, "Ellipsoid_DGIA.rml", 3);
    const double a = 5500, b = 549.12375296508355, half = std::sqrt(a * a - std::pow(b / std::sin(10.1 * DEG), 2));
    const auto curvature = EllipsoidArms{.entranceArmLength = a + half, .exitArmLength = a - half, .grazingAngle = 10.1 * DEG};
    expectElement(beamline.objects[1], element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, curvature, idealMirror()), "ellipsoid",
                  BehaviorCheck::KindOnly);
    expectElement(beamline.objects[2], imagePlane(screenAt({0, 1000 * std::sin(20 * DEG), 10000 + 1000 * std::cos(20 * DEG)}, 20 * DEG)),
                  "image plane");
}

/// with the design angle the arms and half axes belong to, the arms are as written
TEST(Reference_RmlImport, EllipsoidByItsArms) {
    IMPORT_OR_RETURN(beamline, "Ellipsoid.rml", 3);
    expectElement(beamline.objects[1],
                  element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, EllipsoidArms{10000, 1000, 10 * DEG}, idealMirror()), "ellipsoid",
                  BehaviorCheck::KindOnly);
}

namespace {

/// the curvature of the mirror in `file`, after the text of some parameters is replaced
Curvature curvatureWith(const std::string& file, const std::vector<std::pair<std::string, std::string>>& values) {
    std::ifstream in(input(file));
    std::stringstream content;
    content << in.rdbuf();
    auto text = content.str();
    for (const auto& [id, value] : values) {
        const auto begin = text.find(">", text.find("<param id=\"" + id + "\"")) + 1;
        text.replace(begin, text.find("<", begin) - begin, value);
    }
    const auto path = std::filesystem::path(testing::TempDir()) / "rayx-reference-curvature.rml";
    std::ofstream(path) << text;
    return std::get<SurfaceElement>(importRml(path).objects.at(1).object).curvature;
}

}  // namespace

/// figureRotation 1 is a cylinder, and 2 scales the curvature across the beam by parameter_a11
TEST(Reference_RmlImport, FigureRotation) {
    const auto plane = curvatureWith("Ellipsoid.rml", {{"figureRotation", "1"}});
    EXPECT_TRUE(std::holds_alternative<EllipticCylinderArms>(plane));

    const auto a11       = curvatureWith("Ellipsoid.rml", {{"figureRotation", "2"}, {"parameter_a11", "0.5"}});
    const auto& triaxial = std::get<TriaxialEllipsoidArms>(a11);
    EXPECT_NEAR(triaxial.sagittalRadius, 2 * 315.7239593944188, 1e-9) << "twice that of the ellipsoid of revolution";

    EXPECT_TRUE(std::holds_alternative<ParabolicCylinderArm>(curvatureWith("paraboloid_matrix_IP.rml", {{"figureRotation", "1"}})));
    const auto paraboloid = curvatureWith("paraboloid_matrix_IP.rml", {{"figureRotation", "2"}, {"parameter_a11", "0.5"}});
    EXPECT_EQ(std::get<QuadricCurvature>(paraboloid).a11, 0.5);
}

/// a cylinder without a radius takes the one of its arms. RAY-UI's radius for this file is 10470.4917875
TEST(Reference_RmlImport, CylinderWithoutRadius) {
    const auto cylinder = std::get<CylinderArms>(curvatureWith("CylinderDefault.rml", {{"radius", "0"}}));
    EXPECT_NEAR(convert<CylinderRadius>(cylinder).radius, 10470.4917875, 1e-6);
}

/// parameters that contradict each other are an error, not a guess
TEST(Reference_RmlImport, ContradictingCurvatureParameters) {
    EXPECT_THROW(curvatureWith("paraboloid_matrix_IP.rml", {{"parameter_P", "-600"}}), InvalidInputError);
    EXPECT_THROW(curvatureWith("Ellipsoid.rml", {{"designGrazingIncAngle", "5"}}), InvalidInputError);
}

/// the cone of Cone.rml and MultilayerCone.rml
constexpr ConeRadii CONE = {.upstreamRadius = 346.85522293840654, .downstreamRadius = 284.67930120577341, .length = 200, .bend = Bend::Concave};

/// curvature parameters of the other mirrors, as written (lengths mm, angles degrees to rad)
TEST(Reference_RmlImport, MirrorCurvatures) {
    {
        IMPORT_OR_RETURN(beamline, "SphereMirrorDefault.rml", 3);
        expectElement(beamline.objects[1], element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, sphere(10470.4917875), idealMirror()),
                      "sphere", BehaviorCheck::KindOnly);
    }
    {
        // no toroid type in the file; Ray-UI's toroid focusses, so concave
        IMPORT_OR_RETURN(beamline, "toroid.rml", 3);
        expectElement(beamline.objects[1],
                      element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, toroid(10470.4917875, 315.723959394), idealMirror()), "toroid",
                      BehaviorCheck::KindOnly);
    }
    {
        // bendingRadius 0, comment "Long Radius R"
        IMPORT_OR_RETURN(beamline, "CylinderDefault.rml", 3);
        expectElement(
            beamline.objects[1],
            element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, cylinder(CylinderDirection::Meridional, 10470.4917875), idealMirror()),
            "cylinder", BehaviorCheck::KindOnly);
    }
    {
        // totalLength is the cone's length
        IMPORT_OR_RETURN(beamline, "Cone.rml", 3);
        expectElement(beamline.objects[1], element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, CONE, idealMirror()), "cone",
                      BehaviorCheck::KindOnly);
    }
    {
        // only the curvature: Ray-UI's paraboloid frame is not tilted by the grazing angle (worldZ = (0, 0, 1) at 10 degrees)
        IMPORT_OR_RETURN(beamline, "paraboloid_matrix_IP.rml", 3);
        const auto* paraboloid = std::get_if<SurfaceElement>(&beamline.objects[1].object);
        ASSERT_NE(paraboloid, nullptr);
        // parameter_P_type 1, "focusing"
        expectSame(paraboloid->curvature, Curvature{ParaboloidArm{.focusArmLength = 11010, .grazingAngle = 10 * DEG, .focus = ParabolaFocus::Image}},
                   "paraboloid.curvature");
    }
}

/// a cone coated with two 10 nm Au layers on Au
TEST(Reference_RmlImport, MultilayerCoating) {
    IMPORT_OR_RETURN(beamline, "MultilayerCone.rml", 3);
    const auto behavior = MirrorBehavior{
        .substrate = AU,
        .coating   = {CoatingLayer{AU, 10}, CoatingLayer{AU, 10}},
    };
    expectElement(beamline.objects[1], element(mirrorAt({0, 0, 10000}, 10 * DEG), RectArea{50, 200}, CONE, behavior), "cone");
}

/// a spherical grating in constant deviation mount: grazing 90 - alpha, the beam deflected back by 170 degrees
TEST(Reference_RmlImport, SphericalGrating) {
    IMPORT_OR_RETURN(beamline, "SphereGrating.rml", 3);
    const double alpha = 5.356547628646595 * DEG;
    expectElement(beamline.objects[1],
                  element(mirrorAt({0, 0, 10000}, PI / 2 - alpha), RectArea{50, 200}, sphere(1825.126977351541),
                          GratingBehavior{.diffractionOrder = rayxOrder(1), .lineDensity = 1000, .vls = {}}),
                  "grating");
    expectElement(beamline.objects[2], imagePlane(screenAt({0, 1000 * std::sin(170 * DEG), 10000 + 1000 * std::cos(170 * DEG)}, 170 * DEG)),
                  "image plane");
}

/// a toroidal grating: radii as written, Au substrate (which GratingBehavior has no place for)
TEST(Reference_RmlImport, ToroidalGrating) {
    IMPORT_OR_RETURN(beamline, "ToroidGrating.rml", 3);
    const double alpha = 5.356547628646594 * DEG;
    expectElement(beamline.objects[1],
                  element(mirrorAt({0, 0, 10000}, PI / 2 - alpha), RectArea{50, 200}, toroid(1823.537175159428, 1811.228017099299),
                          GratingBehavior{.diffractionOrder = rayxOrder(1), .lineDensity = 1000, .vls = {}}),
                  "grating");
}

/// a misaligned plane grating with azimuth and line spacing variation: VLS parameters as written, frames from world*
TEST(Reference_RmlImport, VlsGrating) {
    IMPORT_OR_RETURN(beamline, "PlaneGratingDevAzMisVLS.rml", 3);
    expectElement(
        beamline.objects[1],
        element(
            rayUiFrame({0.5772134967352602, 3.2769754135006730, 9998.2887850168663135}, {0.9916617741925442, 0.1288287774507256, -0.0031735950980916},
                       {-0.0152872870418442, 0.0931499491750595, -0.9955347235649715}, {-0.1279579011245318, 0.9872822458999427, 0.0943426863650240}),
            RectArea{50, 200}, FlatCurvature{},
            GratingBehavior{.diffractionOrder = rayxOrder(1), .lineDensity = 1000, .vls = {0.45, 0.3, 0.5, 0.2, 0.4, 0.35}}),
        "grating");
    expectElement(
        beamline.objects[2],
        imagePlane(beamFrame(
            {-22.6656354168154408, 172.1625934348047053, 9015.1922469877918047}, {0.9661846579205290, 0.2568530236733497, 0.0226656354168154},
            {0.2568530236733498, -0.9509924109327369, -0.1721625934348047}, {-0.0226656354168154, 0.1721625934348047, -0.9848077530122080})),
        "image plane");
}

/// a 50 nm Au foil at normal incidence, 40 x 60 mm
TEST(Reference_RmlImport, Foil) {
    IMPORT_OR_RETURN(beamline, "Foil.rml", 2);
    expectElement(
        beamline.objects[1],
        element(screenAt({0, 0, 10000}), RectArea{40, 60}, FlatCurvature{}, FoilBehavior{.substrate = AU, .substrateThickness = 50, .coating = {}}),
        "foil");
}

/**
 *  A coated foil. Foil.rml with, in place of "Substrate only", the coating block of MultilayerCone.rml
 *  (surfaceCoating 2, two <layer>s of Au, 11 and 12 nm). The foil's coating is read as a mirror's: it must equal the
 *  coating the importer reads from the same block on the cone; substrate and thickness as before.
 */
TEST(Reference_RmlImport, CoatedFoil) {
    const auto coneText = readInput("MultilayerCone.rml");
    const auto block    = [&] {
        const auto begin = coneText.find(R"(<param id="surfaceCoating")");
        const auto end   = coneText.find("</param>", coneText.find(R"(<param id="Coating")")) + std::string("</param>").size();
        return replaceOnce(coneText.substr(begin, end - begin), CONE_LAYERS, distinctLayers("0", "0"));
    }();
    const auto cone        = importText(replaceOnce(coneText, CONE_LAYERS, distinctLayers("0", "0")), "rayx-reference-cone.rml");
    const auto coneCoating = behaviorAt<MirrorBehavior>(cone.beamline, 1);
    ASSERT_TRUE(coneCoating) << "the cone is a mirror";
    ASSERT_EQ(coneCoating->coating.size(), 2u);

    const auto text = replaceOnce(readInput("Foil.rml"), R"(<param id="surfaceCoating" comment="Substrate only" enabled="T">0</param>)", block);
    const auto foil = importText(text, "rayx-reference-foil.rml");
    ASSERT_EQ(foil.beamline.objects.size(), 2u);
    expectElement(foil.beamline.objects[1],
                  element(screenAt({0, 0, 10000}), RectArea{40, 60}, FlatCurvature{},
                          FoilBehavior{.substrate = AU, .substrateThickness = 50, .coating = coneCoating->coating}),
                  "foil");
}

/**
 *  Ray-UI's "100%" loses nothing, whatever substrate and coating the file still has: Foil.rml with transmissionType 0, and
 *  MultilayerCone.rml, which has two layers of Au, with reflectivityType 0.
 */
TEST(Reference_RmlImport, IdealIgnoresTheMaterial) {
    const auto foil = importText(replaceOnce(readInput("Foil.rml"), R"(<param id="transmissionType" comment="Derived by Material" enabled="T">1<)",
                                             R"(<param id="transmissionType" comment="100%" enabled="T">0<)"),
                                 "rayx-reference-ideal-foil.rml");
    ASSERT_EQ(foil.beamline.objects.size(), 2u);
    expectElement(foil.beamline.objects[1],
                  element(screenAt({0, 0, 10000}), RectArea{40, 60}, FlatCurvature{},
                          FoilBehavior{.substrate = materials::Vacuum, .substrateThickness = 0, .coating = {}}),
                  "foil");

    const auto cone     = importText(replaceOnce(readInput("MultilayerCone.rml"), R"(<param id="reflectivityType" comment="Material" enabled="T">1<)",
                                                 R"(<param id="reflectivityType" comment="100%" enabled="T">0<)"),
                                     "rayx-reference-ideal-cone.rml");
    const auto behavior = behaviorAt<MirrorBehavior>(cone.beamline, 1);
    ASSERT_TRUE(behavior) << "the cone is a mirror";
    expectSame(*behavior, idealMirror(), "cone");
}

/**
 *  A single coating (surfaceCoating 1) on Ellipsoid.rml's gold mirror: 7 nm of Au (density 19.3), written in RAY-UI's
 *  spelling (materialCoating1, densityCoating1, thicknessCoating1, roughnessCoating1) and in the hand-written one
 *  without the suffix. Both must give the one CoatingLayer {Au 19.3, 7 nm}. The roughness is 0, so nothing is skipped.
 */
TEST(Reference_RmlImport, SingleCoating) {
    for (const std::string suffix : {"Coating1", "Coating"}) {
        SCOPED_TRACE(suffix);
        const auto import  = importText(ellipsoidWithCoating(singleCoating(suffix, "0")), "rayx-reference-single.rml");
        const auto coating = mirrorCoating(import);
        ASSERT_TRUE(coating) << "the ellipsoid is a mirror";
        expectSame(*coating, Coating{CoatingLayer{AU, 7}}, "coating");
        EXPECT_TRUE(roughnessSkips(import.log).empty()) << "a zero roughness is not skipped:\n" << import.log;
    }
}

/**
 *  RAY-UI's multiple coatings (surfaceCoating 2, no <layer> list): a top layer (Au 5 nm), then numberLayer = 3 layers
 *  alternating coating 1 (Au 6 nm) and coating 2 (Ni 8.9, 7 nm), coating 1 directly under the top layer. The coating
 *  from vacuum down is top, c1, c2, c1. Without a top layer (empty materialTopLayer) it is c1, c2, c1. All roughnesses
 *  0, so nothing is skipped.
 */
TEST(Reference_RmlImport, RayUiMultipleCoatings) {
    {
        SCOPED_TRACE("with a top layer");
        const auto import  = importText(ellipsoidWithCoating(multipleCoatings(true, "0", "0", "0")), "rayx-reference-multiple.rml");
        const auto coating = mirrorCoating(import);
        ASSERT_TRUE(coating) << "the ellipsoid is a mirror";
        expectSame(*coating, Coating{CoatingLayer{AU, 5}, CoatingLayer{AU, 6}, CoatingLayer{NI, 7}, CoatingLayer{AU, 6}}, "coating");
        EXPECT_TRUE(roughnessSkips(import.log).empty()) << "a zero roughness is not skipped:\n" << import.log;
    }
    {
        SCOPED_TRACE("without a top layer");
        const auto import  = importText(ellipsoidWithCoating(multipleCoatings(false, "0", "0", "0")), "rayx-reference-multiple.rml");
        const auto coating = mirrorCoating(import);
        ASSERT_TRUE(coating) << "the ellipsoid is a mirror";
        expectSame(*coating, Coating{CoatingLayer{AU, 6}, CoatingLayer{NI, 7}, CoatingLayer{AU, 6}}, "coating");
        EXPECT_TRUE(roughnessSkips(import.log).empty()) << "a zero roughness is not skipped:\n" << import.log;
    }
}

/**
 *  The <layer> list's order: the first <layer> is on top (coating index 0), and the list repeats cyclically up to
 *  NumberOfLayer. MultilayerCone.rml with the layers 11 nm and 12 nm: with NumberOfLayer 2 the coating is [11, 12],
 *  with 3 it is [11, 12, 11]. The same layers without a roughness attribute import the same, and neither form reports
 *  a skipped roughness (0 there, absent here).
 */
TEST(Reference_RmlImport, CoatingLayerListOrder) {
    const auto text                    = readInput("MultilayerCone.rml");
    const std::string withoutRoughness = R"(      <layer material="Au" thickness="11">layer0</layer>
      <layer material="Au" thickness="12">layer1</layer>
)";
    for (const int count : {2, 3}) {
        SCOPED_TRACE("NumberOfLayer " + std::to_string(count));
        const auto withLayers = [&](const std::string& layers) {
            return replaceOnce(replaceOnce(text, CONE_LAYERS, layers), R"(<param id="NumberOfLayer" enabled="T">2<)",
                               R"(<param id="NumberOfLayer" enabled="T">)" + std::to_string(count) + "<");
        };
        Coating want = {CoatingLayer{AU, 11}, CoatingLayer{AU, 12}};
        if (count == 3) want.push_back(CoatingLayer{AU, 11});
        for (const auto& [form, layers] :
             {std::pair{"roughness 0", distinctLayers("0", "0")}, std::pair{"no roughness attribute", withoutRoughness}}) {
            SCOPED_TRACE(form);
            const auto import = importText(withLayers(layers), "rayx-reference-order.rml");
            const auto cone   = behaviorAt<MirrorBehavior>(import.beamline, 1);
            ASSERT_TRUE(cone) << "the cone is a mirror";
            expectSame(cone->coating, want, "coating");
            EXPECT_TRUE(roughnessSkips(import.log).empty()) << "no roughness is skipped:\n" << import.log;
        }
    }
}

/**
 *  rayx models no roughness, so the importer skips every nonzero one: it reports each as skipped (RAYX_VERB, one line
 *  naming the parameter and the reason "rayx models no roughness"), and the model is the one of the same file with
 *  that roughness 0. Checked per parameter, each case against the same file with the roughness 0 written to the same
 *  path:
 *  - the substrate: roughnessSubstrate of a mirror (Ellipsoid.rml, 0.7) and of a foil (Foil.rml, 0.6);
 *  - a single coating: roughnessCoating1, and roughnessCoating in the hand-written spelling (0.3);
 *  - RAY-UI's multiple coatings: roughnessTopLayer 0.2, roughnessCoating1 0.3, roughnessCoating2 0.4, each named
 *    once, although coating 1 occurs twice in the stack;
 *  - the <layer> list: both <layer>s rough (0.3, 0.4), one line each, naming "<layer>".
 *  Besides those lines the log must be the zero roughness import's, and that import must report no roughness.
 */
TEST(Reference_RmlImport, NonzeroRoughnessIsSkipped) {
    struct Case {
        const char* name;
        std::string plain, rough;
        size_t object;
        std::vector<std::string> named;  ///< one skip line expected per entry, naming it
    };
    const auto ellipsoid          = readInput("Ellipsoid.rml");
    const auto foil               = readInput("Foil.rml");
    const auto cone               = readInput("MultilayerCone.rml");
    const auto substrate          = std::string(R"(<param id="roughnessSubstrate" enabled="T">)");
    const std::vector<Case> cases = {
        {"mirror substrate", ellipsoid, replaceOnce(ellipsoid, substrate + "0<", substrate + "0.7<"), 1, {"roughnessSubstrate"}},
        {"foil substrate", foil, replaceOnce(foil, substrate + "0<", substrate + "0.6<"), 1, {"roughnessSubstrate"}},
        {"single coating",
         ellipsoidWithCoating(singleCoating("Coating1", "0")),
         ellipsoidWithCoating(singleCoating("Coating1", "0.3")),
         1,
         {"roughnessCoating1"}},
        {"single coating, hand-written",
         ellipsoidWithCoating(singleCoating("Coating", "0")),
         ellipsoidWithCoating(singleCoating("Coating", "0.3")),
         1,
         {"roughnessCoating"}},
        {"multiple coatings",
         ellipsoidWithCoating(multipleCoatings(true, "0", "0", "0")),
         ellipsoidWithCoating(multipleCoatings(true, "0.2", "0.3", "0.4")),
         1,
         {"roughnessTopLayer", "roughnessCoating1", "roughnessCoating2"}},
        {"<layer> list",
         replaceOnce(cone, CONE_LAYERS, distinctLayers("0", "0")),
         replaceOnce(cone, CONE_LAYERS, distinctLayers("0.3", "0.4")),
         1,
         {"<layer>", "<layer>"}},
    };
    for (const auto& c : cases) {
        SCOPED_TRACE(c.name);
        const auto plain = importText(c.plain, "rayx-reference-skip.rml");
        const auto rough = importText(c.rough, "rayx-reference-skip.rml");
        EXPECT_TRUE(roughnessSkips(plain.log).empty()) << "a zero roughness is not skipped:\n" << plain.log;

        const auto skips = roughnessSkips(rough.log);
        EXPECT_EQ(skips.size(), c.named.size()) << rough.log;
        // every expected name in its own line; "roughnessCoating" is a prefix of "roughnessCoating1", so match whole
        // words: the name followed by something that cannot continue a parameter name
        const auto names = [](const std::string& line, const std::string& name) {
            for (auto at = line.find(name); at != std::string::npos; at = line.find(name, at + 1)) {
                const auto next = at + name.size();
                if (next == line.size() || !std::isalnum(static_cast<unsigned char>(line[next]))) return true;
            }
            return false;
        };
        std::vector<bool> used(skips.size(), false);
        for (const auto& name : c.named) {
            bool found = false;
            for (size_t i = 0; i < skips.size() && !found; ++i)
                if (!used[i] && names(skips[i], name)) used[i] = found = true;
            EXPECT_TRUE(found) << "no line reports " << name << " as skipped:\n" << rough.log;
        }
        EXPECT_EQ(withoutRoughnessSkips(rough.log), plain.log) << "apart from the skipped roughnesses the import must report the same";

        ASSERT_EQ(rough.beamline.objects.size(), plain.beamline.objects.size());
        ASSERT_TRUE(isSurfaceElement(rough.beamline.objects[c.object].object) && isSurfaceElement(plain.beamline.objects[c.object].object));
        expectSame(std::get<SurfaceElement>(rough.beamline.objects[c.object].object).behavior,
                   std::get<SurfaceElement>(plain.beamline.objects[c.object].object).behavior,
                   "behavior: a skipped roughness does not reach the model");
    }
}

/// a slit with a 3 x 3 mm opening in an 8 x 8 mm plate, no beamstop
TEST(Reference_RmlImport, Slit) {
    IMPORT_OR_RETURN(beamline, "slit1_seeded.rml", static_cast<int>(rmlObjects(input("slit1_seeded.rml")).size()));
    const auto objects = rmlObjects(input("slit1_seeded.rml"));
    const int slit     = importedIndex(objects, "Slit");
    ASSERT_GE(slit, 0);
    expectElement(
        beamline.objects[slit],
        element(screenAt({0, 0, 10000}), RectArea{8, 8}, FlatCurvature{}, SlitBehavior{.slitArea = RectArea{3, 3}, .beamstopArea = std::nullopt}),
        "slit");
}

/// an image plane in a group: group frame times the object's own frame
TEST(Reference_RmlImport, GroupTransform) {
    IMPORT_OR_RETURN(beamline, "groupTransform.rml", 2);
    // the group at (42, 0, 0) with x = (1,0,0), y = (0,0,-1), z = (0,1,0); the plane at (0, 0, 1000) in it
    expectElement(beamline.objects[1], imagePlane(beamFrame({42, 1000, 0}, {1, 0, 0}, {0, 0, -1}, {0, 1, 0})), "image plane");
}

/**
 *  A group whose frame is written with 3 digits: y = (0, 0.985, -0.174), z = (0, 0.174, 0.985), a 10 degree rotation
 *  rounded, whose axes are 2.5e-4 too long. Read: the importer must make a rotation of it (orthonormal to 1e-12), equal
 *  to the written one within the rounding (1e-3), and the plane 1000 mm along its z from (42, 2, 4) within 1000 times
 *  that.
 */
TEST(Reference_RmlImport, GroupTransformRounded) {
    IMPORT_OR_RETURN(beamline, "groupTransform2.rml", 2);
    const auto* plane = std::get_if<SurfaceElement>(&beamline.objects[1].object);
    ASSERT_NE(plane, nullptr);
    const glm::dvec3 y(0, 0.985, -0.174), z(0, 0.174, 0.985);
    expectTransform(globalTransform(beamline.objects[1]), beamFrame(glm::dvec3(42, 2, 4) + 1000.0 * z, {1, 0, 0}, y, z), "image plane", 1e-3, 1.0);
    const glm::dmat3 r(globalTransform(beamline.objects[1]));
    const glm::dmat3 shouldBeIdentity = glm::transpose(r) * r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) EXPECT_NEAR(shouldBeIdentity[i][j], i == j ? 1.0 : 0.0, 1e-12) << "the orientation is not a rotation";
}

/// nested groups, all at the origin unrotated: one source and four image planes 1 m along z
TEST(Reference_RmlImport, NestedGroups) {
    IMPORT_OR_RETURN(beamline, "loadGroups.rml", 5);
    ASSERT_TRUE(isSource(beamline.objects[0].object));
    for (int i = 1; i < 5; ++i) expectElement(beamline.objects[i], imagePlane(screenAt({0, 0, 1000})), "image plane " + std::to_string(i));
}

/**
 *  Sources first, whatever the order in the file; elements in file order. PlaneMirrorDef.rml with its source moved to
 *  the end of the beamline. (ObjectsOutOfOrder.rml has this order too, but is a hand-trimmed file whose mirror has no
 *  reflectivity or material parameters at all, so it tests something else as well.)
 */
TEST(Reference_RmlImport, SourcesComeFirst) {
    std::ifstream in(input("PlaneMirrorDef.rml"));
    std::stringstream ss;
    ss << in.rdbuf();
    auto text         = ss.str();
    const auto begin  = text.find("<object name=\"Matrix Source\"");
    const auto finish = text.find("</object>", begin) + std::string("</object>").size();
    ASSERT_NE(begin, std::string::npos);
    const auto source = text.substr(begin, finish - begin);
    text.erase(begin, finish - begin);
    text.insert(text.find("</beamline>"), source + "\n");
    const auto path = std::filesystem::path(testing::TempDir()) / "rayx-reference-source-last.rml";
    std::ofstream(path) << text;

    Beamline beamline;
    try {
        beamline = importRml(path);
    } catch (const std::exception& e) { FAIL() << "importRml threw: " << e.what(); }
    ASSERT_EQ(beamline.objects.size(), 3u);
    EXPECT_TRUE(std::holds_alternative<PointSource>(beamline.objects[0].object) || std::holds_alternative<ProductSource>(beamline.objects[0].object));
    ASSERT_TRUE(isSurfaceElement(beamline.objects[1].object));
    EXPECT_TRUE(std::holds_alternative<MirrorBehavior>(std::get<SurfaceElement>(beamline.objects[1].object).behavior));
    ASSERT_TRUE(isSurfaceElement(beamline.objects[2].object));
    EXPECT_TRUE(std::holds_alternative<DetectorBehavior>(std::get<SurfaceElement>(beamline.objects[2].object).behavior));
}

/// two sources, both first, in file order: a dipole, a point source, then the image plane
TEST(Reference_RmlImport, TwoSources) {
    IMPORT_OR_RETURN(beamline, "twoSourcesTest.rml", 3);
    EXPECT_TRUE(std::holds_alternative<DipoleSource>(beamline.objects[0].object));
    EXPECT_TRUE(std::holds_alternative<PointSource>(beamline.objects[1].object));
    EXPECT_TRUE(isSurfaceElement(beamline.objects[2].object));
}

/**
 *  A point source: hard edge width 0.065 mm (uniform, full width), gaussian height sigma 0.04 mm, depth 1 mm, gaussian
 *  divergences sigma 1 mrad, a white band of 12.1 eV around 120.97 eV, horizontally polarized.
 *  Assumed, without evidence in the files: the depth is uniform with full width sourceDepth (there is no distribution
 *  parameter for it), and the white band's energySpread is its full width.
 */
TEST(Reference_RmlImport, PointSource) {
    IMPORT_OR_RETURN(beamline, "PointSourceHardEdge.rml", static_cast<int>(rmlObjects(input("PointSourceHardEdge.rml")).size()));
    const auto* source = std::get_if<PointSource>(&beamline.objects[0].object);
    ASSERT_NE(source, nullptr) << "a Ray-UI point source is a PointSource";
    expectTransform(globalTransform(beamline.objects[0]), glm::dmat4(1.0), "the source's transform");
    EXPECT_EQ(source->numRays, 200);
    expectSame(source->originShiftAlongDirection, 0.0, "originShiftAlongDirection");
    expectSame(source->rayOrigin[0], Distribution{UniformDistribution{0, 0.065}}, "rayOrigin x");
    expectSame(source->rayOrigin[1], Distribution{GaussianDistribution{0, 0.04}}, "rayOrigin y");
    expectSame(source->rayOrigin[2], Distribution{UniformDistribution{0, 1}}, "rayOrigin z (depth)");
    expectSame(source->rayAngle[0], Distribution{GaussianDistribution{0, 1 * MRAD}}, "rayAngle phi");
    expectSame(source->rayAngle[1], Distribution{GaussianDistribution{0, 1 * MRAD}}, "rayAngle psi");
    expectSame(source->rayEnergy, Distribution{UniformDistribution{120.97, 12.1}}, "rayEnergy");
    expectSame(source->polarization, horizontalPolarization(), "polarization");
}

/// a point source without width or divergence is fixed in everything
TEST(Reference_RmlImport, PointSourceWithoutSpread) {
    IMPORT_OR_RETURN(beamline, "Ellipsoid_MB.rml", 3);
    const auto* source = std::get_if<PointSource>(&beamline.objects[0].object);
    ASSERT_NE(source, nullptr);
    EXPECT_EQ(source->numRays, 200);
    for (int i = 0; i < 3; ++i) expectSame(source->rayOrigin[i], Distribution{0.0}, "rayOrigin " + std::to_string(i));
    for (int i = 0; i < 2; ++i) expectSame(source->rayAngle[i], Distribution{0.0}, "rayAngle " + std::to_string(i));
    expectSame(source->rayEnergy, Distribution{100.0}, "rayEnergy");
}

/**
 *  A matrix source, by the rays it emits: n^2 rays for numberRays N, n = floor(sqrt(N)), each one of the closed form
 *  rays (RayUi.h), horizontally polarized with intensity 1. RAY-UI repeats its first rays up to N; the importer emits
 *  the square only. Ray matching to
 *  1e-12: the closed form evaluated two ways differs by 1e-16, neighbouring grid points by 1e-4.
 */
TEST(Reference_RmlImport, MatrixSourceEmits) {
    for (const auto& [file, params] : {std::pair{"PlaneMirror.rml", MatrixSourceParams{100, 0.065, 0.04, 1, 1, 100}},
                                       std::pair{"BoringImagePlane.rml", MatrixSourceParams{20, 0.065, 0.04, 1, 1, 100}},
                                       std::pair{"crystal.rml", MatrixSourceParams{9, 0.065, 0.04, 1, 1, 10000}}}) {
        SCOPED_TRACE(file);
        Beamline beamline;
        try {
            beamline = importRml(input(file));
        } catch (const std::exception& e) {
            ADD_FAILURE() << "importRml threw: " << e.what();
            continue;
        }
        ASSERT_FALSE(beamline.objects.empty());
        const auto rays = trace(beamlineOf({beamline.objects[0]}), backends().front());
        const int n     = static_cast<int>(std::floor(std::sqrt(static_cast<double>(params.numberRays)) + 1e-9));
        EXPECT_EQ(rays.size(), n * n) << "one emission event per ray";

        std::vector<bool> used(rays.size(), false);
        for (int rn = 0; rn < n * n; ++rn) {
            const auto e = matrixSourceRay(params, rn);
            int found    = -1;
            for (int i = 0; i < rays.size() && found < 0; ++i)
                if (!used[i] && maxAbsDiff(position(rays, i), e.origin) <= 1e-12 && maxAbsDiff(direction(rays, i), e.direction) <= 1e-12) found = i;
            if (found < 0) {
                ADD_FAILURE() << "no emitted ray like Ray-UI's ray " << rn << ": origin " << e.origin.x << ", " << e.origin.y << ", direction "
                              << e.direction.x << ", " << e.direction.y << ", " << e.direction.z;
                continue;
            }
            used[found] = true;
            EXPECT_NEAR(rays.energy[found], params.energy, 1e-9) << "ray " << rn;
            // horizontal polarization: the field along local x up to the ray's 0.5 mrad tilt
            const auto f = field(rays, found);
            EXPECT_NEAR(intensity(f), 1.0, 1e-12) << "ray " << rn;
            EXPECT_NEAR(std::abs(f[0]), 1.0, 1e-6) << "ray " << rn << " is not horizontally polarized";
        }
    }
}
