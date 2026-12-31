#include "rayx/detail/Io/Rml.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <rapidxml.hpp>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "rayx/detail/Io/Error.h"
#include "rayx/detail/Io/Logging.h"
#include "rayx/detail/Io/Rml/RmlReader.h"
#include "rayx/detail/Io/Rml/RmlTranslate.h"
#include "rayx/detail/Model/Pose.h"
#include "rayx/detail/Model/model_api_to_ir.h"

namespace rayx {

namespace {

using detail::rml::ObjectReader;

struct ImportState {
    std::filesystem::path file;
    std::vector<model_api::Child> sources;
    std::vector<model_api::Child> elements;
    std::set<std::string> names;
    int skippedObjects = 0;
};

/// a name for the object that rayx accepts, as close as it gets: "Plane Mirror" becomes plane_mirror, and the second one plane_mirror_2
std::string uniqueName(ImportState& state, const ObjectReader& reader) {
    std::string name;
    for (const char c : reader.name().empty() ? reader.type() : reader.name()) {
        const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        if (detail::isValidName({&lower, 1}) && lower != '_')
            name += lower;
        else if (!name.empty() && name.back() != '_')
            name += '_';
    }
    while (!name.empty() && name.back() == '_') name.pop_back();
    if (name.empty()) name = "object";

    auto result = name;
    for (int i = 2; !state.names.insert(result).second; ++i) result = name + "_" + std::to_string(i);
    if (result != reader.name()) RAYX_VERB << "RAY-UI import: " << reader.describe() << " is now named '" << result << "'";
    return result;
}

/// `object` where the file has it, its misalignment apart
model_api::Child place(ImportState& state, ObjectReader& reader, const glm::dmat4& parentTransform, model_api::Object object) {
    const auto world        = parentTransform * detail::rml::readPlacement(reader);
    const auto misalignment = detail::rml::readMisalignment(reader);
    const auto frame        = detail::rml::frameInRayUi(reader);

    auto child = model_api::Child{.name = uniqueName(state, reader), .object = std::move(object)};
    if (misalignment == glm::dmat4(1.0)) {
        child.pose = model_api::toPose(world * frame);
    } else {
        child.pose         = model_api::toPose(world * glm::inverse(misalignment) * frame);
        child.misalignment = model_api::toPose(glm::inverse(frame) * misalignment * frame);
    }
    return child;
}

std::string attributeOr(const rapidxml::xml_node<>* node, const char* name, const char* fallback) {
    const auto* attr = node->first_attribute(name);
    return attr ? std::string(attr->value(), attr->value_size()) : std::string(fallback);
}

void importObject(ImportState& state, const rapidxml::xml_node<>* node, const glm::dmat4& parentTransform) {
    const auto* typeAttr = node->first_attribute("type");
    const auto name      = attributeOr(node, "name", "");
    if (!typeAttr) throw InvalidInputError() << "RAY-UI beamline '" << state.file.string() << "': the object '" << name << "' has no type";

    auto reader = ObjectReader(node, name, std::string(typeAttr->value(), typeAttr->value_size()), state.file);

    bool skipped = false;
    if (auto source = detail::rml::translateSource(reader, skipped)) {
        state.sources.push_back(place(state, reader, parentTransform, std::move(*source)));
        reader.reportUnused();
        return;
    }
    if (skipped) {
        ++state.skippedObjects;
        return;
    }

    if (auto element = detail::rml::translateElement(reader, skipped)) {
        state.elements.push_back(place(state, reader, parentTransform, std::move(*element)));
        reader.reportUnused();
        return;
    }
    ++state.skippedObjects;
    if (!skipped) RAYX_VERB << "RAY-UI import: skipped " << reader.describe() << ": rayx has no object of this type";
}

/**
 *  the objects of a <beamline> or a <group>, in file order. A group's own worldPosition and world*direction place
 *  its children: they map the group's frame to its parent's, and its children are given in the group's frame.
 */
void importCollection(ImportState& state, const rapidxml::xml_node<>* collection, const glm::dmat4& transform) {
    for (const auto* node = collection->first_node(); node; node = node->next_sibling()) {
        if (node->type() != rapidxml::node_element) continue;
        const auto tag = std::string_view(node->name(), node->name_size());

        if (tag == "object") {
            importObject(state, node, transform);
        } else if (tag == "group") {
            auto reader = ObjectReader(node, attributeOr(node, "name", ""), "group", state.file);
            // a group without a placement of its own does not move its children
            const bool placed =
                reader.has("worldPosition") || reader.has("worldXdirection") || reader.has("worldYdirection") || reader.has("worldZdirection");
            const auto groupTransform = placed ? transform * detail::rml::readPlacement(reader) : transform;
            reader.reportUnused();
            importCollection(state, node, groupTransform);
        } else if (tag == "param") {
            // a group's own parameters, read above
        } else {
            RAYX_VERB << "RAY-UI import: skipped <" << tag << "> in <" << std::string_view(collection->name(), collection->name_size())
                      << ">: not an object or group";
        }
    }
}

}  // namespace

model_api::Beamline importRml(const std::filesystem::path& file) {
    RAYX_VERB << "RAY-UI import: reading '" << file.string() << "'";

    // a directory opens as a stream on some platforms and only fails when read, with an exception of the standard library
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error))
        throw InvalidInputError() << "cannot read the RAY-UI beamline '" << file.string() << "': it is not a file";

    std::ifstream in(file, std::ios::binary);
    if (!in) throw InvalidInputError() << "cannot read the RAY-UI beamline '" << file.string() << "'";
    std::vector<char> text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) throw InvalidInputError() << "cannot read the RAY-UI beamline '" << file.string() << "'";
    text.push_back('\0');

    rapidxml::xml_document<> doc;
    try {
        doc.parse<0>(text.data());
    } catch (const rapidxml::parse_error& e) {
        const auto offset = e.where<char>() ? e.where<char>() - text.data() : 0;
        throw InvalidInputError() << "the RAY-UI beamline '" << file.string() << "' is not valid xml: " << e.what() << " at byte " << offset;
    }

    const auto* lab = doc.first_node("lab");
    if (!lab) throw InvalidInputError() << "'" << file.string() << "' is not a RAY-UI beamline: it has no <lab> root element";
    const auto* beamline = lab->first_node("beamline");
    if (!beamline) throw InvalidInputError() << "'" << file.string() << "' is not a RAY-UI beamline: its <lab> has no <beamline>";

    // <version> and <ExtraData> (the drawing settings of Ray-UI's gui) carry nothing for tracing
    if (const auto* version = lab->first_node("version")) RAYX_VERB << "RAY-UI import: file version " << detail::rml::trimmedValue(version);

    ImportState state{.file = file, .sources = {}, .elements = {}, .names = {}, .skippedObjects = 0};
    importCollection(state, beamline, glm::dmat4(1.0));

    model_api::Beamline result;
    result.objects = std::move(state.sources);
    result.objects.insert(result.objects.end(), std::make_move_iterator(state.elements.begin()), std::make_move_iterator(state.elements.end()));

    RAYX_VERB << "RAY-UI import: imported " << result.objects.size() - state.elements.size() << " source(s) and " << state.elements.size()
              << " element(s), skipped " << state.skippedObjects << " object(s)";
    return result;
}

}  // namespace rayx
