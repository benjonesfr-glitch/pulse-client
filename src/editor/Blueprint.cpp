#include "editor/Blueprint.hpp"

#include <cmath>
#include <fstream>
#include <limits>
#include <set>
#include <system_error>

namespace pulse::editor {

namespace {

bool asInteger(const json::Value& value, long long& out) {
    if (!value.isNumber()) return false;
    const double number = value.asNumber();
    if (!std::isfinite(number) || std::floor(number) != number) return false;
    if (number < -9.0e15 || number > 9.0e15) return false;
    out = static_cast<long long>(number);
    return true;
}

bool asFiniteNumber(const json::Value& value, double& out) {
    if (!value.isNumber()) return false;
    const double number = value.asNumber();
    if (!std::isfinite(number)) return false;
    out = number;
    return true;
}

} // namespace

json::Value objectToJson(const EditorObject& object) {
    json::Value result = json::Value::object();
    result["id"] = json::Value(object.id);
    result["x"] = json::Value(object.x);
    result["y"] = json::Value(object.y);
    result["rotation"] = json::Value(object.rotation);
    result["scaleX"] = json::Value(object.scaleX);
    result["scaleY"] = json::Value(object.scaleY);
    result["layer"] = json::Value(object.layer);
    json::Value groups = json::Value::array();
    for (int group : object.groups) groups.push(json::Value(group));
    result["groups"] = std::move(groups);
    json::Value props = json::Value::object();
    for (const auto& [key, value] : object.props) props[key] = json::Value(value);
    result["props"] = std::move(props);
    return result;
}

OperationResult objectFromJson(const json::Value& value, EditorObject& out) {
    if (!value.isObject()) return OperationResult::failure("object must be a JSON object");
    EditorObject object;
    long long integer = 0;
    double number = 0.0;

    if (!value.contains("id")) return OperationResult::failure("object is missing 'id'");
    if (!asInteger(value.at("id"), integer) || integer < std::numeric_limits<int>::min()
        || integer > std::numeric_limits<int>::max()) {
        return OperationResult::failure("object 'id' must be a 32-bit integer");
    }
    object.id = static_cast<int>(integer);

    if (!value.contains("x") || !asFiniteNumber(value.at("x"), number)) {
        return OperationResult::failure("object 'x' must be a finite number");
    }
    object.x = number;
    if (!value.contains("y") || !asFiniteNumber(value.at("y"), number)) {
        return OperationResult::failure("object 'y' must be a finite number");
    }
    object.y = number;

    if (value.contains("rotation")) {
        if (!asFiniteNumber(value.at("rotation"), number)) return OperationResult::failure("object 'rotation' must be a finite number");
        object.rotation = number;
    }
    if (value.contains("scaleX")) {
        if (!asFiniteNumber(value.at("scaleX"), number)) return OperationResult::failure("object 'scaleX' must be a finite number");
        object.scaleX = number;
    }
    if (value.contains("scaleY")) {
        if (!asFiniteNumber(value.at("scaleY"), number)) return OperationResult::failure("object 'scaleY' must be a finite number");
        object.scaleY = number;
    }
    if (value.contains("layer")) {
        if (!asInteger(value.at("layer"), integer) || integer < std::numeric_limits<int>::min()
            || integer > std::numeric_limits<int>::max()) {
            return OperationResult::failure("object 'layer' must be a 32-bit integer");
        }
        object.layer = static_cast<int>(integer);
    }
    if (value.contains("groups")) {
        const json::Value& groups = value.at("groups");
        if (!groups.isArray()) return OperationResult::failure("object 'groups' must be an array");
        if (groups.size() > kMaxBlueprintGroups) return OperationResult::failure("object has too many groups");
        for (const json::Value& entry : groups.asArray()) {
            if (!asInteger(entry, integer) || integer < std::numeric_limits<int>::min()
                || integer > std::numeric_limits<int>::max()) {
                return OperationResult::failure("object group id must be a 32-bit integer");
            }
            object.groups.push_back(static_cast<int>(integer));
        }
    }
    if (value.contains("props")) {
        const json::Value& props = value.at("props");
        if (!props.isObject()) return OperationResult::failure("object 'props' must be an object");
        if (props.size() > kMaxBlueprintProps) return OperationResult::failure("object has too many props");
        for (const auto& [key, entry] : props.asObject()) {
            if (!asFiniteNumber(entry, number)) {
                return OperationResult::failure("object prop '" + key + "' must be a finite number");
            }
            object.props[key] = number;
        }
    }
    out = std::move(object);
    return OperationResult::success();
}

json::Value Blueprint::toJson() const {
    json::Value result = json::Value::object();
    result["formatVersion"] = json::Value(formatVersion);
    result["name"] = json::Value(name);
    result["author"] = json::Value(author);
    json::Value array = json::Value::array();
    for (const auto& object : objects) array.push(objectToJson(object));
    result["objects"] = std::move(array);
    result["metadata"] = metadata.isObject() ? metadata : json::Value::object();
    return result;
}

OperationResult Blueprint::fromJson(const json::Value& value, Blueprint& out) {
    if (!value.isObject()) return OperationResult::failure("blueprint: root must be a JSON object");
    Blueprint blueprint;
    if (!value.contains("formatVersion")) return OperationResult::failure("blueprint: missing 'formatVersion'");
    long long version = 0;
    if (!asInteger(value.at("formatVersion"), version)) {
        return OperationResult::failure("blueprint: 'formatVersion' must be an integer");
    }
    if (version != kBlueprintFormatVersion) {
        return OperationResult::failure("blueprint: unsupported format version " + std::to_string(version));
    }
    blueprint.formatVersion = static_cast<int>(version);

    if (value.contains("name")) {
        if (!value.at("name").isString()) return OperationResult::failure("blueprint: 'name' must be a string");
        blueprint.name = value.at("name").asString();
    }
    if (value.contains("author")) {
        if (!value.at("author").isString()) return OperationResult::failure("blueprint: 'author' must be a string");
        blueprint.author = value.at("author").asString();
    }
    if (value.contains("metadata")) {
        if (!value.at("metadata").isObject()) return OperationResult::failure("blueprint: 'metadata' must be an object");
        blueprint.metadata = value.at("metadata");
    }
    if (!value.contains("objects")) return OperationResult::failure("blueprint: missing 'objects'");
    const json::Value& objects = value.at("objects");
    if (!objects.isArray()) return OperationResult::failure("blueprint: 'objects' must be an array");
    if (objects.size() > kMaxBlueprintObjects) return OperationResult::failure("blueprint: too many objects");
    blueprint.objects.reserve(objects.size());
    for (std::size_t i = 0; i < objects.size(); ++i) {
        EditorObject object;
        const OperationResult status = objectFromJson(objects[i], object);
        if (!status) return OperationResult::failure("blueprint: objects[" + std::to_string(i) + "]: " + status.message);
        blueprint.objects.push_back(std::move(object));
    }
    const OperationResult valid = blueprint.validate();
    if (!valid) return valid;
    out = std::move(blueprint);
    return OperationResult::success();
}

OperationResult Blueprint::validate() const {
    if (formatVersion != kBlueprintFormatVersion) {
        return OperationResult::failure("blueprint: unsupported format version " + std::to_string(formatVersion));
    }
    if (name.size() > kMaxBlueprintNameLength) return OperationResult::failure("blueprint: name exceeds 128 bytes");
    if (author.size() > kMaxBlueprintAuthorLength) return OperationResult::failure("blueprint: author exceeds 128 bytes");
    if (!metadata.isObject()) return OperationResult::failure("blueprint: 'metadata' must be an object");
    const std::size_t metadataBytes = metadata.dump().size();
    if (metadataBytes > kMaxBlueprintMetadataBytes) return OperationResult::failure("blueprint: metadata exceeds 256 KiB");
    if (objects.size() > kMaxBlueprintObjects) return OperationResult::failure("blueprint: too many objects");
    std::set<int> ids;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const EditorObject& object = objects[i];
        const std::string prefix = "blueprint: objects[" + std::to_string(i) + "]: ";
        if (object.id < 0) return OperationResult::failure(prefix + "id must be non-negative");
        if (!ids.insert(object.id).second) return OperationResult::failure(prefix + "duplicate id " + std::to_string(object.id));
        auto checkFinite = [&](double value, const char* field) -> OperationResult {
            if (!std::isfinite(value)) return OperationResult::failure(prefix + field + " must be finite");
            if (std::fabs(value) > kMaxBlueprintCoordinate) return OperationResult::failure(prefix + field + " out of range");
            return OperationResult::success();
        };
        for (const auto& [value, field] : {std::pair{object.x, "x"}, std::pair{object.y, "y"}, std::pair{object.rotation, "rotation"},
                                           std::pair{object.scaleX, "scaleX"}, std::pair{object.scaleY, "scaleY"}}) {
            const OperationResult status = checkFinite(value, field);
            if (!status) return status;
        }
        if (object.layer < -1000000 || object.layer > 1000000) return OperationResult::failure(prefix + "layer out of range");
        if (object.groups.size() > kMaxBlueprintGroups) return OperationResult::failure(prefix + "too many groups");
        for (int group : object.groups) {
            if (group <= 0 || group > kMaxBlueprintGroupId) return OperationResult::failure(prefix + "invalid group id");
        }
        if (object.props.size() > kMaxBlueprintProps) return OperationResult::failure(prefix + "too many props");
        for (const auto& [key, value] : object.props) {
            if (key.empty() || key.size() > kMaxBlueprintPropKeyLength) return OperationResult::failure(prefix + "invalid prop key");
            if (!std::isfinite(value) || std::fabs(value) > kMaxBlueprintPropValue) return OperationResult::failure(prefix + "prop '" + key + "' out of range");
        }
    }
    return OperationResult::success();
}

OperationResult Blueprint::saveToFile(const std::filesystem::path& path) const {
    if (path.empty()) return OperationResult::failure("blueprint: empty path");
    const OperationResult valid = validate();
    if (!valid) return valid;
    const std::string text = toJson().dump(2) + "\n";
    if (text.size() > kMaxBlueprintFileBytes) return OperationResult::failure("blueprint: serialized blueprint exceeds 64 MiB");
    std::error_code ec;
    if (std::filesystem::exists(path, ec) && std::filesystem::is_directory(path, ec)) {
        return OperationResult::failure("blueprint: target path is a directory");
    }
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) return OperationResult::failure("blueprint: cannot create parent directory: " + ec.message());
    }
    std::filesystem::path tmp = path;
    tmp += ".tmp";
    std::filesystem::path bak = path;
    bak += ".bak";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return OperationResult::failure("blueprint: cannot open temporary file for writing");
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(tmp, ec);
            return OperationResult::failure("blueprint: failed writing temporary file");
        }
    }
    bool hadExisting = std::filesystem::exists(path, ec);
    if (hadExisting) {
        std::filesystem::remove(bak, ec);
        ec.clear();
        std::filesystem::rename(path, bak, ec);
        if (ec) {
            std::error_code cleanup;
            std::filesystem::remove(tmp, cleanup);
            return OperationResult::failure("blueprint: cannot move previous file to backup: " + ec.message());
        }
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        const std::string message = ec.message();
        if (hadExisting) {
            std::error_code rollback;
            std::filesystem::rename(bak, path, rollback);
        }
        std::error_code cleanup;
        std::filesystem::remove(tmp, cleanup);
        return OperationResult::failure("blueprint: cannot finalize save: " + message);
    }
    return OperationResult::success();
}

OperationResult Blueprint::loadFromFile(const std::filesystem::path& path, Blueprint& out) {
    if (path.empty()) return OperationResult::failure("blueprint: empty path");
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        return OperationResult::failure("blueprint: file does not exist");
    }
    const std::uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec) return OperationResult::failure("blueprint: cannot read file size: " + ec.message());
    if (size == 0) return OperationResult::failure("blueprint: file is empty");
    if (size > kMaxBlueprintFileBytes) return OperationResult::failure("blueprint: file exceeds 64 MiB limit");
    std::ifstream in(path, std::ios::binary);
    if (!in) return OperationResult::failure("blueprint: cannot open file for reading");
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!in.good() || static_cast<std::size_t>(in.gcount()) != text.size()) {
        return OperationResult::failure("blueprint: failed reading file");
    }
    const json::ParseResult parsed = json::parse(text);
    if (!parsed) return OperationResult::failure("blueprint: JSON parse error: " + parsed.error);
    return fromJson(*parsed.value, out);
}

} // namespace pulse::editor
