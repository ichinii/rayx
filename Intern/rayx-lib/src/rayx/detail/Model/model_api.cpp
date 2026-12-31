#include "rayx/detail/Model/model_api.h"

#include <algorithm>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Misc.h"
#include "rayx/detail/Model/model_api_to_ir.h"

namespace rayx::detail {

namespace {

/// the value all `values` share, nullopt if they differ
std::optional<double> commonValue(const std::vector<double>& values) {
    const bool same = !values.empty() && std::all_of(values.begin(), values.end(), [&](const double v) { return v == values.front(); });
    return same ? std::optional(values.front()) : std::nullopt;
}

/// the one value `dist` takes, nullopt if it takes several
std::optional<double> fixedValue(const model_api::Distribution& dist) {
    using Value = std::optional<double>;
    return std::visit(overload{
                          [](const double d) -> Value { return d; },
                          [](const model_api::UniformDistribution& d) { return d.width == 0 ? Value(d.center) : std::nullopt; },
                          [](const model_api::GaussianDistribution& d) { return d.standardDeviation == 0 ? Value(d.mean) : std::nullopt; },
                          [](const model_api::WeightedValuesDistribution& d) { return commonValue(d.values); },
                      },
                      dist);
}

std::optional<double> fixedValue(const model_api::ProductDistribution& dist) {
    using Value = std::optional<double>;
    return std::visit(overload{
                          [](const double d) -> Value { return d; },
                          [](const model_api::ValuesDistribution& d) { return commonValue(d.values); },
                          [](const model_api::LinSpaceDistribution& d) { return d.numSamples == 1 || d.from == d.to ? Value(d.from) : std::nullopt; },
                      },
                      dist);
}

/**
 *  coherent: all rays belong to one point or plane wave, of one energy. They start with the same phase, at the same depth.
 *  - a point wave: from one point, in any directions
 *  - a plane wave: in one direction, from points of one wavefront, which is perpendicular to it. The points spread along x, y
 *    or both, so the direction (cos psi sin phi, -sin psi, cos psi cos phi) must not have a component along either of those
 */
template <typename D>
bool isCoherent(const std::array<D, 3>& origin, const std::array<D, 2>& angle, const D& energy) {
    if (!fixedValue(origin[2]) || !fixedValue(energy)) return false;

    const bool xFixed = fixedValue(origin[0]).has_value();
    const bool yFixed = fixedValue(origin[1]).has_value();
    if (xFixed && yFixed) return true;

    const auto phi = fixedValue(angle[0]);
    const auto psi = fixedValue(angle[1]);
    return phi && psi && (xFixed || *phi == 0) && (yFixed || *psi == 0);
}

int distributionSize(const model_api::ProductDistribution& dist) {
    return std::visit(overload{
                          [](double) { return 1; },
                          [](const model_api::ValuesDistribution& d) { return static_cast<int>(d.values.size()); },
                          [](const model_api::LinSpaceDistribution& d) { return d.numSamples; },
                      },
                      dist);
}

std::optional<int> couplingId(const model_api::ProductDistribution& dist) {
    return std::visit(overload{
                          [](double) -> std::optional<int> { return std::nullopt; },
                          [](const model_api::ValuesDistribution& d) -> std::optional<int> { return d.couplingId; },
                          [](const model_api::LinSpaceDistribution& d) -> std::optional<int> { return d.couplingId; },
                      },
                      dist);
}

/**
 *  the number of combinations of the distributions' values: the product of their sizes, where distributions sharing a
 *  couplingId count once, as they step together. A fixed value has size 1.
 */
int numRays(const std::array<const model_api::ProductDistribution*, 6>& dists) {
    int result = 1;
    std::set<int> visitedCouplingIds;

    // an uncoupled distribution is a dimension of its own; of a coupled group only the first member counts
    auto shouldMultiplyByDistributionSize = [&](const std::optional<int>& id) -> bool {
        if (!id) return true;
        return visitedCouplingIds.insert(*id).second;
    };

    for (const auto* dist : dists)
        if (shouldMultiplyByDistributionSize(couplingId(*dist))) result *= distributionSize(*dist);

    return result;
}

/// the distributions of `source`, in the order origin x, y, z, angle phi, psi, energy
std::array<const model_api::ProductDistribution*, 6> distributions(const model_api::ProductSource& source) {
    return {&source.rayOrigin[0], &source.rayOrigin[1], &source.rayOrigin[2], &source.rayAngle[0], &source.rayAngle[1], &source.rayEnergy};
}

}  // namespace

ProductDimensions productDimensions(const model_api::ProductSource& source) {
    const auto dists = distributions(source);
    ProductDimensions result;

    // a fixed value is a dimension of size 1, which changes neither the order nor the number of rays
    for (size_t i = 0; i < dists.size(); ++i) {
        result.dimensionOf[i] = -1;

        // coupled to an earlier distribution: its dimension; otherwise a new one
        const auto id = couplingId(*dists[i]);
        for (size_t j = 0; j < i && id && result.dimensionOf[i] < 0; ++j)
            if (couplingId(*dists[j]) == id) result.dimensionOf[i] = result.dimensionOf[j];
        if (result.dimensionOf[i] >= 0) continue;

        result.dimensionOf[i] = static_cast<int>(result.sizes.size());
        result.sizes.push_back(distributionSize(*dists[i]));
    }
    return result;
}

}  // namespace rayx::detail

namespace rayx::model_api {

bool PointSource::isCoherent() const { return detail::isCoherent(rayOrigin, rayAngle, rayEnergy); }

int ProductSource::numRays() const { return numRaysPerCombination * detail::numRays(detail::distributions(*this)); }

bool ProductSource::isCoherent() const { return detail::isCoherent(rayOrigin, rayAngle, rayEnergy); }

}  // namespace rayx::model_api

namespace rayx::detail {

bool isValidName(const std::string_view name) {
    return !name.empty() &&
           std::all_of(name.begin(), name.end(), [](const char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

namespace {

void checkName(const std::string_view name) {
    if (!isValidName(name)) throw InvalidInputError() << "invalid name '" << name << "': a name is made of a to z, 0 to 9 and _, and is not empty";
}

/// the end if there is none
template <typename Children>
auto find(Children& children, const std::string_view name) {
    return std::find_if(children.begin(), children.end(), [&](const model_api::Child& child) { return child.name == name; });
}

template <typename Children>
auto& get(Children& children, const std::string_view name) {
    const auto child = find(children, name);
    if (child != children.end()) return *child;

    std::string names;
    for (const auto& c : children) names += (names.empty() ? "" : ", ") + c.name;
    throw InvalidInputError() << "there is no object '" << name << "' in the beamline. It has: " << (names.empty() ? "none" : names);
}

}  // namespace

void checkNames(const model_api::Beamline& beamline) {
    std::set<std::string_view> names;
    for (const auto& child : beamline.objects) {
        checkName(child.name);
        if (!names.insert(child.name).second) throw InvalidInputError() << "two objects of the beamline have the name '" << child.name << "'";
    }
}

}  // namespace rayx::detail

namespace rayx::model_api {

glm::dmat4 globalTransform(const Child& child, const bool actual) {
    const auto planned = toTransform(child.pose);
    return actual ? planned * toTransform(child.offset) * toTransform(child.misalignment) : planned;
}

Child& Beamline::add(std::string name, Object object, const Pose& pose, const AddParams& params) {
    detail::checkName(name);
    if (detail::find(objects, name) != objects.end()) throw InvalidInputError() << "there is already an object '" << name << "' in the beamline";
    if (params.after && params.index) throw InvalidInputError() << "cannot add '" << name << "': give `after` or `index`, not both";

    auto at = objects.end();
    if (params.after) {
        detail::get(objects, *params.after);
        at = detail::find(objects, *params.after) + 1;
    }
    if (params.index) {
        if (*params.index < 0 || *params.index > static_cast<int>(objects.size()))
            throw InvalidInputError() << "cannot add '" << name << "' at index " << *params.index << ": the beamline has " << objects.size()
                                      << " object(s)";
        at = objects.begin() + *params.index;
    }
    return *objects.insert(at, Child{.name = std::move(name), .object = std::move(object), .pose = pose});
}

Child& Beamline::operator[](const std::string_view name) { return detail::get(objects, name); }
const Child& Beamline::operator[](const std::string_view name) const { return detail::get(objects, name); }

}  // namespace rayx::model_api
