#include "rayx/detail/Rays.h"

#include <algorithm>

#include "rayx/detail/Io/Error.h"

namespace rayx {

Rays Rays::operator[](const std::string_view name) const {
    const auto found = std::find(objectNames.begin(), objectNames.end(), name);
    if (found == objectNames.end()) {
        std::string names;
        for (const auto& n : objectNames) names += (names.empty() ? "" : ", ") + n;
        throw InvalidInputError() << "the rays have no object '" << name << "'. They have: " << (names.empty() ? "no names at all" : names);
    }
    if (objectId.empty() && size() > 0) throw InvalidInputError() << "cannot tell which events are at '" << name << "': OBJECT_ID was not recorded";

    std::vector<int> events;
    const auto id = static_cast<int>(found - objectNames.begin());
    for (int i = 0; i < static_cast<int>(objectId.size()); ++i)
        if (objectId[i] == id) events.push_back(i);

    Rays result;
    result.objectNames = objectNames;
#define X(snake, upper_snake, camel, pascal, type, doc)              \
    if (!camel.empty()) {                                            \
        result.camel.reserve(events.size());                         \
        for (const int i : events) result.camel.push_back(camel[i]); \
    }
    RAYX_RAY_ATTRS(X)
#undef X
    return result;
}

}  // namespace rayx
