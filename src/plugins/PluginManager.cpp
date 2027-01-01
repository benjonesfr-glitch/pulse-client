#include "plugins/PluginManager.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <functional>
#include <iterator>
#include <queue>
#include <set>
#include <sstream>

namespace pulse {

namespace {

std::string trimCopy(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return std::string(text.substr(begin, end - begin));
}

std::string lowerCopy(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

bool isLowerAlnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

bool endsWith(std::string_view text, std::string_view suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool isConstraintOperatorValid(ConstraintOperator op) {
    return static_cast<unsigned>(op) <= static_cast<unsigned>(ConstraintOperator::Tilde);
}

std::string joinStrings(const std::vector<std::string>& items, std::string_view separator) {
    std::string out;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i != 0) out.append(separator);
        out.append(items[i]);
    }
    return out;
}

bool isValidModuleKeyToken(std::string_view key) {
    if (key.empty() || key.size() > 64) return false;
    if (!isLowerAlnum(key.front())) return false;
    for (char c : key) {
        if (!isLowerAlnum(c) && c != '.' && c != '_' && c != '-') return false;
    }
    return true;
}

// "plugin.<pluginId>.<localKey>" where a leading "<pluginId>." in the key is
// stripped so namespaced keys do not repeat the plugin id.
std::string moduleIdFor(std::string_view pluginId, std::string_view key) {
    std::string local(key);
    const std::string prefix = std::string(pluginId) + ".";
    if (local.size() > prefix.size() && local.rfind(prefix, 0) == 0) {
        local = local.substr(prefix.size());
    }
    return "plugin." + std::string(pluginId) + "." + local;
}

} // namespace

// ---------------------------------------------------------------------------
// SemVer
// ---------------------------------------------------------------------------

std::optional<SemVer> SemVer::parse(std::string_view text) {
    if (text.empty() || text.size() > 32) return std::nullopt;
    int parts[3] = {0, 0, 0};
    std::size_t part = 0;
    std::size_t i = 0;
    while (i < text.size()) {
        if (part >= 3) return std::nullopt;
        if (text[i] < '0' || text[i] > '9') return std::nullopt;
        const std::size_t start = i;
        long long value = 0;
        while (i < text.size() && text[i] != '.') {
            const char c = text[i];
            if (c < '0' || c > '9') return std::nullopt;
            value = value * 10 + (c - '0');
            if (value > INT_MAX) return std::nullopt;
            ++i;
        }
        if (i - start > 1 && text[start] == '0') return std::nullopt;
        parts[part++] = static_cast<int>(value);
        if (i < text.size() && text[i] == '.') {
            ++i;
            if (i == text.size()) return std::nullopt;
        }
    }
    if (part != 3) return std::nullopt;
    return SemVer{parts[0], parts[1], parts[2]};
}

std::string SemVer::toString() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

// ---------------------------------------------------------------------------
// VersionConstraint
// ---------------------------------------------------------------------------

std::optional<VersionConstraint> VersionConstraint::parse(std::string_view text) {
    const std::string trimmed = trimCopy(text);
    if (trimmed.empty()) return std::nullopt;
    if (trimmed == "*") return VersionConstraint{ConstraintOperator::Any, SemVer{}};

    ConstraintOperator op = ConstraintOperator::Exact;
    std::size_t prefix = 0;
    if (trimmed.rfind(">=", 0) == 0) { op = ConstraintOperator::GreaterEqual; prefix = 2; }
    else if (trimmed.rfind("<=", 0) == 0) { op = ConstraintOperator::LessEqual; prefix = 2; }
    else if (trimmed[0] == '>') { op = ConstraintOperator::Greater; prefix = 1; }
    else if (trimmed[0] == '<') { op = ConstraintOperator::Less; prefix = 1; }
    else if (trimmed[0] == '=') { op = ConstraintOperator::Exact; prefix = 1; }
    else if (trimmed[0] == '^') { op = ConstraintOperator::Caret; prefix = 1; }
    else if (trimmed[0] == '~') { op = ConstraintOperator::Tilde; prefix = 1; }

    const std::string versionText = trimCopy(std::string_view(trimmed).substr(prefix));
    auto parsed = SemVer::parse(versionText);
    if (!parsed) return std::nullopt;
    return VersionConstraint{op, *parsed};
}

bool VersionConstraint::matches(const SemVer& candidate) const {
    switch (op) {
        case ConstraintOperator::Any: return true;
        case ConstraintOperator::Exact: return candidate == version;
        case ConstraintOperator::GreaterEqual: return candidate >= version;
        case ConstraintOperator::Greater: return candidate > version;
        case ConstraintOperator::LessEqual: return candidate <= version;
        case ConstraintOperator::Less: return candidate < version;
        case ConstraintOperator::Caret:
            return candidate.major == version.major && candidate >= version;
        case ConstraintOperator::Tilde:
            return candidate.major == version.major && candidate.minor == version.minor && candidate >= version;
    }
    return false;
}

std::string VersionConstraint::toString() const {
    switch (op) {
        case ConstraintOperator::Any: return "*";
        case ConstraintOperator::Exact: return version.toString();
        case ConstraintOperator::GreaterEqual: return ">=" + version.toString();
        case ConstraintOperator::Greater: return ">" + version.toString();
        case ConstraintOperator::LessEqual: return "<=" + version.toString();
        case ConstraintOperator::Less: return "<" + version.toString();
        case ConstraintOperator::Caret: return "^" + version.toString();
        case ConstraintOperator::Tilde: return "~" + version.toString();
    }
    return "*";
}

// ---------------------------------------------------------------------------
// Identifiers and permissions
// ---------------------------------------------------------------------------

bool isValidPluginId(std::string_view id) {
    if (id.empty() || id.size() > 128) return false;
    bool hasDot = false;
    std::size_t segStart = 0;
    for (std::size_t i = 0; i <= id.size(); ++i) {
        if (i == id.size() || id[i] == '.') {
            const std::size_t len = i - segStart;
            if (len == 0 || len > 63) return false;
            if (!isLowerAlnum(id[segStart]) || !isLowerAlnum(id[i - 1])) return false;
            for (std::size_t j = segStart; j < i; ++j) {
                const char c = id[j];
                if (!isLowerAlnum(c) && c != '-' && c != '_') return false;
            }
            if (i < id.size()) hasDot = true;
            segStart = i + 1;
        }
    }
    return hasDot;
}

bool isValidExtensionKey(std::string_view key) {
    if (key.empty() || key.size() > 128) return false;
    if (!isLowerAlnum(key.front())) return false;
    for (char c : key) {
        if (!isLowerAlnum(c) && c != '.' && c != '_' && c != '-') return false;
    }
    return true;
}

bool isValidPermission(std::string_view permission) {
    if (permission.empty() || permission.size() > 64) return false;
    if (!isLowerAlnum(permission.front())) return false;
    for (char c : permission) {
        if (!isLowerAlnum(c) && c != '.' && c != '_' && c != '-') return false;
    }
    return true;
}

bool isKnownPermission(std::string_view permission) {
    return permission == permissions::kUiTheme || permission == permissions::kUiOverlay
        || permission == permissions::kStorageRead || permission == permissions::kStorageWrite
        || permission == permissions::kReplayRead || permission == permissions::kAnalyticsRead
        || permission == permissions::kEditorRead || permission == permissions::kModulesRegister;
}

// ---------------------------------------------------------------------------
// Extension descriptors
// ---------------------------------------------------------------------------

std::string_view extensionKindName(ExtensionKind kind) {
    switch (kind) {
        case ExtensionKind::Module: return "module";
        case ExtensionKind::Category: return "category";
        case ExtensionKind::Label: return "label";
        case ExtensionKind::Theme: return "theme";
        case ExtensionKind::EditorTool: return "editor-tool";
        case ExtensionKind::PracticeChallenge: return "practice-challenge";
        case ExtensionKind::ReplayAnalyzer: return "replay-analyzer";
        case ExtensionKind::StatisticsProvider: return "statistics-provider";
        case ExtensionKind::UiComponent: return "ui-component";
        case ExtensionKind::Count: break;
    }
    return "unknown";
}

std::optional<ExtensionKind> extensionKindFromString(std::string_view text) {
    std::string normalized;
    normalized.reserve(text.size());
    for (unsigned char c : text) {
        if (c == '-' || c == '_' || std::isspace(c)) continue;
        normalized.push_back(static_cast<char>(std::tolower(c)));
    }
    if (normalized == "module") return ExtensionKind::Module;
    if (normalized == "category") return ExtensionKind::Category;
    if (normalized == "label") return ExtensionKind::Label;
    if (normalized == "theme") return ExtensionKind::Theme;
    if (normalized == "editortool") return ExtensionKind::EditorTool;
    if (normalized == "practicechallenge") return ExtensionKind::PracticeChallenge;
    if (normalized == "replayanalyzer") return ExtensionKind::ReplayAnalyzer;
    if (normalized == "statisticsprovider") return ExtensionKind::StatisticsProvider;
    if (normalized == "uicomponent") return ExtensionKind::UiComponent;
    return std::nullopt;
}

OperationResult validateExtensionDescriptor(const ExtensionDescriptor& descriptor) {
    const auto rawKind = static_cast<std::uint8_t>(descriptor.kind);
    if (rawKind >= static_cast<std::uint8_t>(ExtensionKind::Count)) {
        return OperationResult::failure("extension.kind is not a valid extension kind");
    }
    if (descriptor.key.empty()) return OperationResult::failure("extension.key is required");
    if (!isValidExtensionKey(descriptor.key)) {
        return OperationResult::failure("extension.key '" + descriptor.key
            + "' is invalid (lowercase [a-z0-9._-], must start with a letter or digit, max 128 characters)");
    }
    const std::string prefix = "extension '" + descriptor.key + "': ";
    if (descriptor.displayName.empty()) return OperationResult::failure(prefix + "displayName is required");
    if (descriptor.displayName.size() > 128) return OperationResult::failure(prefix + "displayName exceeds 128 characters");
    if (descriptor.schemaVersion != kExtensionSchemaVersion) {
        return OperationResult::failure(prefix + "unsupported schemaVersion " + std::to_string(descriptor.schemaVersion)
            + " (supported: " + std::to_string(kExtensionSchemaVersion) + ")");
    }
    return OperationResult::success();
}

std::optional<ExtensionDescriptor> parseExtensionDescriptor(const json::Value& value, std::string* error) {
    auto fail = [&](std::string message) -> std::optional<ExtensionDescriptor> {
        if (error) *error = std::move(message);
        return std::nullopt;
    };
    if (!value.isObject()) return fail("extension descriptor must be a JSON object");

    ExtensionDescriptor descriptor;
    if (!value.contains("kind")) return fail("extension.kind is required");
    if (!value.at("kind").isString()) return fail("extension.kind must be a string");
    auto kind = extensionKindFromString(value.at("kind").asString());
    if (!kind) {
        return fail("extension.kind '" + value.at("kind").asString()
            + "' is not supported (expected module, category, label, theme, editor-tool, practice-challenge, "
              "replay-analyzer, statistics-provider or ui-component)");
    }
    descriptor.kind = *kind;

    if (!value.contains("key")) return fail("extension.key is required");
    if (!value.at("key").isString()) return fail("extension.key must be a string");
    descriptor.key = value.at("key").asString();

    if (!value.contains("displayName")) return fail("extension.displayName is required");
    if (!value.at("displayName").isString()) return fail("extension.displayName must be a string");
    descriptor.displayName = value.at("displayName").asString();

    if (value.contains("schemaVersion")) {
        const auto& schema = value.at("schemaVersion");
        if (!schema.isNumber()) return fail("extension.schemaVersion must be an integer");
        const double raw = schema.asNumber();
        if (!std::isfinite(raw) || raw != std::floor(raw) || raw < 0.0 || raw > 1000000.0) {
            return fail("extension.schemaVersion must be a non-negative integer");
        }
        descriptor.schemaVersion = static_cast<int>(raw);
    }

    if (value.contains("payload")) descriptor.payload = value.at("payload");

    auto validation = validateExtensionDescriptor(descriptor);
    if (!validation) return fail(validation.message);
    return descriptor;
}

json::Value extensionDescriptorToJson(const ExtensionDescriptor& descriptor) {
    json::Value out = json::Value::object();
    out["kind"] = std::string(extensionKindName(descriptor.kind));
    out["key"] = descriptor.key;
    out["displayName"] = descriptor.displayName;
    out["schemaVersion"] = descriptor.schemaVersion;
    out["payload"] = descriptor.payload;
    return out;
}

// ---------------------------------------------------------------------------
// PluginManifest
// ---------------------------------------------------------------------------

std::optional<PluginManifest> PluginManifest::fromJson(const json::Value& value, std::string* error) {
    auto fail = [&](std::string message) -> std::optional<PluginManifest> {
        if (error) *error = std::move(message);
        return std::nullopt;
    };
    if (!value.isObject()) return fail("manifest must be a JSON object");

    PluginManifest manifest;

    if (!value.contains("id")) return fail("manifest.id is required");
    if (!value.at("id").isString()) return fail("manifest.id must be a string");
    manifest.id = value.at("id").asString();

    if (!value.contains("name")) return fail("manifest.name is required");
    if (!value.at("name").isString()) return fail("manifest.name must be a string");
    manifest.name = value.at("name").asString();

    if (!value.contains("version")) return fail("manifest.version is required");
    if (!value.at("version").isString()) return fail("manifest.version must be a string (MAJOR.MINOR.PATCH)");
    auto version = SemVer::parse(value.at("version").asString());
    if (!version) {
        return fail("manifest.version '" + value.at("version").asString()
            + "' is not valid semver (expected MAJOR.MINOR.PATCH, e.g. 1.2.0)");
    }
    manifest.version = *version;

    if (!value.contains("apiVersion")) return fail("manifest.apiVersion is required");
    if (!value.at("apiVersion").isNumber()) return fail("manifest.apiVersion must be an integer");
    {
        const double raw = value.at("apiVersion").asNumber();
        if (!std::isfinite(raw) || raw != std::floor(raw) || raw < 0.0 || raw > 1000000.0) {
            return fail("manifest.apiVersion must be a non-negative integer");
        }
        manifest.apiVersion = static_cast<int>(raw);
    }

    if (value.contains("description")) {
        if (!value.at("description").isString()) return fail("manifest.description must be a string");
        manifest.description = value.at("description").asString();
    }

    if (!value.contains("author")) return fail("manifest.author is required");
    if (!value.at("author").isString()) return fail("manifest.author must be a string");
    manifest.author = value.at("author").asString();

    std::string constraintError;
    auto readConstraint = [&](std::string_view key, VersionConstraint& out) -> bool {
        if (!value.contains(key)) return true;
        const auto& field = value.at(key);
        if (!field.isString()) {
            constraintError = "manifest." + std::string(key) + " must be a version constraint string";
            return false;
        }
        auto parsed = VersionConstraint::parse(field.asString());
        if (!parsed) {
            constraintError = "manifest." + std::string(key) + " '" + field.asString()
                + "' is not a valid version constraint (use *, X.Y.Z, >=, >, <=, <, ^ or ~)";
            return false;
        }
        out = *parsed;
        return true;
    };
    if (!readConstraint("clientVersion", manifest.clientVersion)) return fail(constraintError);
    if (!readConstraint("geodeVersion", manifest.geodeVersion)) return fail(constraintError);
    if (!readConstraint("gameVersion", manifest.gameVersion)) return fail(constraintError);

    if (value.contains("dependencies")) {
        const auto& deps = value.at("dependencies");
        if (!deps.isArray()) return fail("manifest.dependencies must be an array");
        if (deps.size() > 64) return fail("manifest.dependencies exceeds the maximum of 64 entries");
        for (std::size_t i = 0; i < deps.size(); ++i) {
            const auto& item = deps[i];
            const std::string prefix = "manifest.dependencies[" + std::to_string(i) + "]";
            PluginDependency dependency;
            if (item.isString()) {
                dependency.id = item.asString();
            } else if (item.isObject()) {
                if (!item.contains("id")) return fail(prefix + ".id is required");
                if (!item.at("id").isString()) return fail(prefix + ".id must be a string");
                dependency.id = item.at("id").asString();
                const bool hasVersion = item.contains("version");
                const bool hasConstraint = item.contains("constraint");
                if (hasVersion && hasConstraint) {
                    return fail(prefix + ": specify only one of 'version' or 'constraint'");
                }
                if (hasVersion || hasConstraint) {
                    const std::string fieldName = hasVersion ? "version" : "constraint";
                    const auto& field = item.at(fieldName);
                    if (!field.isString()) return fail(prefix + "." + fieldName + " must be a version constraint string");
                    auto parsed = VersionConstraint::parse(field.asString());
                    if (!parsed) {
                        return fail(prefix + "." + fieldName + " '" + field.asString()
                            + "' is not a valid version constraint");
                    }
                    dependency.constraint = *parsed;
                }
            } else {
                return fail(prefix + " must be an object {\"id\": ..., \"version\": ...} or a plugin id string");
            }
            manifest.dependencies.push_back(std::move(dependency));
        }
    }

    if (value.contains("permissions")) {
        const auto& perms = value.at("permissions");
        if (!perms.isArray()) return fail("manifest.permissions must be an array of strings");
        for (std::size_t i = 0; i < perms.size(); ++i) {
            if (!perms[i].isString()) return fail("manifest.permissions[" + std::to_string(i) + "] must be a string");
            manifest.permissions.push_back(perms[i].asString());
        }
    }

    if (value.contains("entry")) {
        const auto& entry = value.at("entry");
        if (entry.isString()) {
            manifest.entry.type = "declarative";
            manifest.entry.path = entry.asString();
        } else if (entry.isObject()) {
            if (entry.contains("type")) {
                if (!entry.at("type").isString()) return fail("manifest.entry.type must be a string");
                manifest.entry.type = entry.at("type").asString();
            }
            if (entry.contains("path")) {
                if (!entry.at("path").isString()) return fail("manifest.entry.path must be a string");
                manifest.entry.path = entry.at("path").asString();
            }
        } else {
            return fail("manifest.entry must be an object {\"type\": \"declarative\", \"path\": ...} or a path string");
        }
    }

    if (value.contains("extensions")) {
        const auto& exts = value.at("extensions");
        if (!exts.isArray()) return fail("manifest.extensions must be an array");
        if (exts.size() > 256) return fail("manifest.extensions exceeds the maximum of 256 entries");
        for (std::size_t i = 0; i < exts.size(); ++i) {
            std::string extensionError;
            auto parsed = parseExtensionDescriptor(exts[i], &extensionError);
            if (!parsed) return fail("manifest.extensions[" + std::to_string(i) + "]: " + extensionError);
            manifest.extensions.push_back(std::move(*parsed));
        }
    }

    auto validation = manifest.validate();
    if (!validation) return fail(validation.message);
    return manifest;
}

json::Value PluginManifest::toJson() const {
    json::Value out = json::Value::object();
    out["id"] = id;
    out["name"] = name;
    out["version"] = version.toString();
    out["apiVersion"] = apiVersion;
    out["description"] = description;
    out["author"] = author;
    if (!clientVersion.isAny()) out["clientVersion"] = clientVersion.toString();
    if (!geodeVersion.isAny()) out["geodeVersion"] = geodeVersion.toString();
    if (!gameVersion.isAny()) out["gameVersion"] = gameVersion.toString();

    json::Value deps = json::Value::array();
    for (const auto& dependency : dependencies) {
        json::Value item = json::Value::object();
        item["id"] = dependency.id;
        item["version"] = dependency.constraint.toString();
        deps.push(std::move(item));
    }
    out["dependencies"] = std::move(deps);

    json::Value perms = json::Value::array();
    for (const auto& permission : permissions) perms.push(permission);
    out["permissions"] = std::move(perms);

    json::Value entryJson = json::Value::object();
    entryJson["type"] = entry.type;
    entryJson["path"] = entry.path;
    out["entry"] = std::move(entryJson);

    json::Value extensionsJson = json::Value::array();
    for (const auto& extension : extensions) extensionsJson.push(extensionDescriptorToJson(extension));
    out["extensions"] = std::move(extensionsJson);
    return out;
}

OperationResult PluginManifest::validate() const {
    auto fail = [](std::string message) { return OperationResult::failure(std::move(message)); };

    if (id.empty()) return fail("manifest.id is required");
    if (!isValidPluginId(id)) {
        return fail("manifest.id '" + id
            + "' is not a valid reverse-DNS id (expected lowercase dot-separated segments like 'org.example.plugin', max 128 characters)");
    }
    if (name.empty()) return fail("manifest.name is required");
    if (name.size() > 128) return fail("manifest.name exceeds 128 characters");
    if (version.major < 0 || version.minor < 0 || version.patch < 0) {
        return fail("manifest.version components must be non-negative");
    }
    if (version.major == 0 && version.minor == 0 && version.patch == 0) {
        return fail("manifest.version must be greater than 0.0.0");
    }
    if (apiVersion != kPluginApiVersion) {
        return fail("manifest.apiVersion " + std::to_string(apiVersion) + " is not supported (supported: "
            + std::to_string(kPluginApiVersion) + ")");
    }
    if (description.size() > 2048) return fail("manifest.description exceeds 2048 characters");
    if (author.empty()) return fail("manifest.author is required");
    if (author.size() > 128) return fail("manifest.author exceeds 128 characters");

    if (!isConstraintOperatorValid(clientVersion.op)) return fail("manifest.clientVersion has an invalid constraint operator");
    if (!isConstraintOperatorValid(geodeVersion.op)) return fail("manifest.geodeVersion has an invalid constraint operator");
    if (!isConstraintOperatorValid(gameVersion.op)) return fail("manifest.gameVersion has an invalid constraint operator");

    if (dependencies.size() > 64) return fail("manifest.dependencies exceeds the maximum of 64 entries");
    std::set<std::string> dependencyIds;
    for (const auto& dependency : dependencies) {
        if (dependency.id.empty()) return fail("manifest.dependencies contains an empty id");
        if (!isValidPluginId(dependency.id)) {
            return fail("manifest.dependencies: '" + dependency.id + "' is not a valid plugin id");
        }
        if (dependency.id == id) return fail("manifest.dependencies: plugin '" + id + "' cannot depend on itself");
        if (!dependencyIds.insert(dependency.id).second) {
            return fail("manifest.dependencies: duplicate dependency '" + dependency.id + "'");
        }
        if (!isConstraintOperatorValid(dependency.constraint.op)) {
            return fail("manifest.dependencies['" + dependency.id + "']: invalid version constraint operator");
        }
    }

    if (permissions.size() > 64) return fail("manifest.permissions exceeds the maximum of 64 entries");
    std::set<std::string> permissionNames;
    for (const auto& permission : permissions) {
        if (permission.empty()) return fail("manifest.permissions contains an empty name");
        if (!isValidPermission(permission)) {
            return fail("manifest.permissions: invalid permission '" + permission
                + "' (lowercase [a-z0-9._-], max 64 characters)");
        }
        if (!permissionNames.insert(permission).second) {
            return fail("manifest.permissions: duplicate permission '" + permission + "'");
        }
    }

    const std::string entryType = lowerCopy(entry.type.empty() ? std::string_view("declarative") : std::string_view(entry.type));
    if (entryType != "declarative") {
        return fail("manifest.entry.type '" + entry.type
            + "' is not supported: PluginManager hosts declarative plugins only (native/executable entries are rejected; "
              "native Geode mods are not sandboxed or loaded here)");
    }
    if (!entry.path.empty()) {
        if (entry.path.size() > 256) return fail("manifest.entry.path exceeds 256 characters");
        if (entry.path.front() == '/' || entry.path.front() == '\\') {
            return fail("manifest.entry.path must be a relative path");
        }
        for (char c : entry.path) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (c == '\\' || c == ':' || uc < 0x20 || uc == 0x7f) {
                return fail("manifest.entry.path '" + entry.path + "' contains an invalid character (use forward slashes, relative path)");
            }
        }
        std::size_t segStart = 0;
        for (std::size_t i = 0; i <= entry.path.size(); ++i) {
            if (i == entry.path.size() || entry.path[i] == '/') {
                if (entry.path.substr(segStart, i - segStart) == "..") {
                    return fail("manifest.entry.path must not contain '..' segments");
                }
                segStart = i + 1;
            }
        }
        const std::string lowerPath = lowerCopy(entry.path);
        for (std::string_view suffix : {".dll", ".so", ".dylib", ".exe", ".bin"}) {
            if (endsWith(lowerPath, suffix)) {
                return fail("manifest.entry.path refers to a native binary ('" + entry.path
                    + "'); PluginManager never loads native libraries");
            }
        }
    }

    if (extensions.size() > 256) return fail("manifest.extensions exceeds the maximum of 256 entries");
    std::set<std::string> extensionKeys;
    for (const auto& extension : extensions) {
        auto validation = validateExtensionDescriptor(extension);
        if (!validation) return fail("manifest.extensions: " + validation.message);
        if (!extensionKeys.insert(extension.key).second) {
            return fail("manifest.extensions: duplicate extension key '" + extension.key + "'");
        }
    }

    return OperationResult::success();
}

OperationResult PluginManifest::checkCompatibility(const RuntimeEnvironment& env) const {
    std::vector<std::string> issues;
    if (apiVersion != kPluginApiVersion) {
        issues.push_back("apiVersion " + std::to_string(apiVersion) + " is not supported (supported: "
            + std::to_string(kPluginApiVersion) + ")");
    }
    if (!clientVersion.matches(env.clientVersion)) {
        issues.push_back("requires client " + clientVersion.toString() + " but runtime client is "
            + env.clientVersion.toString());
    }
    auto checkOptional = [&](std::string_view label, const VersionConstraint& constraint, const std::optional<SemVer>& actual) {
        if (constraint.isAny()) return;
        if (!actual) {
            issues.push_back("requires " + std::string(label) + " " + constraint.toString() + " but the runtime "
                + std::string(label) + " version is unknown");
            return;
        }
        if (!constraint.matches(*actual)) {
            issues.push_back("requires " + std::string(label) + " " + constraint.toString() + " but runtime "
                + std::string(label) + " is " + actual->toString());
        }
    };
    checkOptional("Geode", geodeVersion, env.geodeVersion);
    checkOptional("game", gameVersion, env.gameVersion);

    if (!issues.empty()) return OperationResult::failure(joinStrings(issues, "; "));
    return OperationResult::success();
}

// ---------------------------------------------------------------------------
// Diagnostics helpers
// ---------------------------------------------------------------------------

std::string_view diagnosticSeverityName(DiagnosticSeverity severity) {
    switch (severity) {
        case DiagnosticSeverity::Info: return "INFO";
        case DiagnosticSeverity::Warning: return "WARN";
        case DiagnosticSeverity::Error: return "ERROR";
    }
    return "UNKNOWN";
}

std::string formatDiagnostic(const PluginDiagnostic& diagnostic) {
    return "[" + std::string(diagnosticSeverityName(diagnostic.severity)) + "] (" + diagnostic.code + ") "
        + diagnostic.message;
}

// ---------------------------------------------------------------------------
// PluginManager: diagnostics
// ---------------------------------------------------------------------------

void PluginManager::log(std::string_view pluginId, DiagnosticSeverity severity, std::string code, std::string message) {
    PluginDiagnostic diagnostic{severity, std::move(code), std::move(message), ++m_sequence};
    if (pluginId.empty()) {
        m_systemDiagnostics.push_back(std::move(diagnostic));
        return;
    }
    auto& entries = m_logs[std::string(pluginId)];
    if (entries.size() >= kMaxDiagnosticsPerPlugin) entries.erase(entries.begin());
    entries.push_back(std::move(diagnostic));
}

void PluginManager::logSystem(DiagnosticSeverity severity, std::string code, std::string message) {
    m_systemDiagnostics.push_back(PluginDiagnostic{severity, std::move(code), std::move(message), ++m_sequence});
}

const std::vector<PluginDiagnostic>& PluginManager::diagnostics(std::string_view id) const {
    static const std::vector<PluginDiagnostic> empty;
    auto it = m_logs.find(std::string(id));
    return it == m_logs.end() ? empty : it->second;
}

void PluginManager::clearDiagnostics(std::string_view id) {
    m_logs.erase(std::string(id));
}

std::string PluginManager::report(std::string_view id) const {
    const std::string sid(id);
    std::ostringstream out;
    const auto* record = find(id);
    if (!record) {
        out << "Plugin '" << sid << "': not registered\n";
    } else {
        const auto& manifest = record->manifest;
        out << "Plugin: " << manifest.id << " (" << manifest.name << ") v" << manifest.version.toString() << "\n";
        out << "Status: " << (record->enabled ? "enabled" : "disabled") << "\n";
        out << "Author: " << manifest.author << "\n";
        out << "API version: " << manifest.apiVersion << "\n";
        out << "Extensions (" << record->extensions.size() << "):";
        if (record->extensions.empty()) {
            out << " (none)";
        } else {
            for (std::size_t i = 0; i < record->extensions.size(); ++i) {
                out << (i == 0 ? " " : ", ") << extensionKindName(record->extensions[i].kind) << ":"
                    << record->extensions[i].key;
            }
        }
        out << "\n";
        out << "Permissions: " << (manifest.permissions.empty() ? "(none)" : joinStrings(manifest.permissions, ", ")) << "\n";
        out << "Dependencies:";
        if (manifest.dependencies.empty()) {
            out << " (none)";
        } else {
            for (std::size_t i = 0; i < manifest.dependencies.size(); ++i) {
                out << (i == 0 ? " " : ", ") << manifest.dependencies[i].id << " " << manifest.dependencies[i].constraint.toString();
            }
        }
        out << "\n";
    }
    const auto& entries = diagnostics(id);
    out << "Diagnostics (" << entries.size() << "):\n";
    for (const auto& entry : entries) out << "  " << formatDiagnostic(entry) << "\n";
    return out.str();
}

// ---------------------------------------------------------------------------
// PluginManager: registration
// ---------------------------------------------------------------------------

OperationResult PluginManager::registerPlugin(PluginManifest manifest, std::vector<ExtensionDescriptor> extensions) {
    const std::string id = manifest.id;
    auto fail = [&](std::string code, std::string message) {
        if (!id.empty()) log(id, DiagnosticSeverity::Error, std::move(code), message);
        else logSystem(DiagnosticSeverity::Error, std::move(code), message);
        return OperationResult::failure(std::move(message));
    };

    auto validation = manifest.validate();
    if (!validation) return fail("manifest.invalid", validation.message);

    if (m_records.find(id) != m_records.end()) {
        return fail("plugin.duplicateId", "duplicate plugin id: '" + id + "' is already registered");
    }

    std::vector<ExtensionDescriptor> all = manifest.extensions;
    all.insert(all.end(), std::make_move_iterator(extensions.begin()), std::make_move_iterator(extensions.end()));
    if (all.size() > 256) {
        return fail("extension.tooMany", "plugin '" + id + "' declares " + std::to_string(all.size())
            + " extensions (maximum 256)");
    }

    std::set<std::string> seenKeys;
    for (const auto& extension : all) {
        auto extensionValidation = validateExtensionDescriptor(extension);
        if (!extensionValidation) {
            return fail("extension.invalid", "plugin '" + id + "': " + extensionValidation.message);
        }
        if (!seenKeys.insert(extension.key).second) {
            return fail("extension.duplicateKey", "plugin '" + id + "' declares duplicate extension key '" + extension.key + "'");
        }
        auto owner = m_extensionIndex.find(extension.key);
        if (owner != m_extensionIndex.end()) {
            return fail("extension.keyCollision", "extension key '" + extension.key + "' is already owned by plugin '"
                + owner->second.first + "'");
        }
    }

    if (auto cycle = findCycleWith(manifest)) {
        return fail("dependency.cycle", "dependency cycle detected: " + *cycle);
    }

    const std::string versionText = manifest.version.toString();
    const std::size_t extensionCount = all.size();
    manifest.extensions = all;

    PluginRecord record;
    record.manifest = std::move(manifest);
    record.extensions = std::move(all);
    record.enabled = false;

    for (std::size_t i = 0; i < record.extensions.size(); ++i) {
        m_extensionIndex.emplace(record.extensions[i].key, std::make_pair(id, i));
    }
    m_records.emplace(id, std::move(record));
    m_order.push_back(id);
    log(id, DiagnosticSeverity::Info, "plugin.registered",
        "registered plugin '" + id + "' v" + versionText + " with " + std::to_string(extensionCount) + " extension(s)");
    return OperationResult::success("registered plugin '" + id + "' v" + versionText);
}

OperationResult PluginManager::registerFromJson(const json::Value& manifestJson, std::vector<ExtensionDescriptor> extensions) {
    std::string idForLog;
    if (manifestJson.isObject() && manifestJson.at("id").isString()) idForLog = manifestJson.at("id").asString();
    std::string parseError;
    auto manifest = PluginManifest::fromJson(manifestJson, &parseError);
    if (!manifest) {
        const std::string message = "invalid plugin manifest: " + parseError;
        if (!idForLog.empty()) log(idForLog, DiagnosticSeverity::Error, "manifest.invalid", message);
        else logSystem(DiagnosticSeverity::Error, "manifest.invalid", message);
        return OperationResult::failure(message);
    }
    return registerPlugin(std::move(*manifest), std::move(extensions));
}

std::optional<std::string> PluginManager::findCycleWith(const PluginManifest& candidate) const {
    const std::string& start = candidate.id;
    std::map<std::string, int> state; // 0/absent = unvisited, 1 = on stack, 2 = done
    std::vector<std::string> stack;
    std::string cycle;

    std::function<bool(const std::string&)> visit = [&](const std::string& node) -> bool {
        state[node] = 1;
        stack.push_back(node);
        std::vector<std::string> deps;
        if (node == start) {
            for (const auto& dependency : candidate.dependencies) deps.push_back(dependency.id);
        } else {
            auto it = m_records.find(node);
            if (it != m_records.end()) {
                for (const auto& dependency : it->second.manifest.dependencies) deps.push_back(dependency.id);
            }
        }
        for (const auto& dep : deps) {
            if (dep == start) {
                for (const auto& name : stack) cycle += name + " -> ";
                cycle += start;
                return true;
            }
            if (m_records.find(dep) == m_records.end()) continue; // not installed yet: cannot close a cycle
            auto s = state.find(dep);
            if (s != state.end() && s->second == 1) {
                bool emit = false;
                for (const auto& name : stack) {
                    if (name == dep) emit = true;
                    if (emit) cycle += name + " -> ";
                }
                cycle += dep;
                return true;
            }
            if (s != state.end() && s->second == 2) continue;
            if (visit(dep)) return true;
        }
        stack.pop_back();
        state[node] = 2;
        return false;
    };

    if (visit(start)) return cycle;
    return std::nullopt;
}

// ---------------------------------------------------------------------------
// PluginManager: lifecycle
// ---------------------------------------------------------------------------

std::vector<std::string> PluginManager::dependencyIssues(const PluginManifest& manifest) const {
    std::vector<std::string> issues;
    for (const auto& dependency : manifest.dependencies) {
        auto it = m_records.find(dependency.id);
        if (it == m_records.end()) {
            issues.push_back("missing dependency '" + dependency.id + "' (requires " + dependency.constraint.toString() + ")");
            continue;
        }
        const auto& dependencyRecord = it->second;
        if (!dependency.constraint.matches(dependencyRecord.manifest.version)) {
            issues.push_back("dependency '" + dependency.id + "' version " + dependencyRecord.manifest.version.toString()
                + " does not satisfy '" + dependency.constraint.toString() + "'");
            continue;
        }
        if (!dependencyRecord.enabled) {
            issues.push_back("dependency '" + dependency.id + "' is disabled");
            // Keep checking runtime compatibility so the report lists every
            // problem the caller has to fix, not just the first one.
        }
        auto compatibility = dependencyRecord.manifest.checkCompatibility(m_runtime);
        if (!compatibility) {
            issues.push_back("dependency '" + dependency.id + "' is incompatible with the runtime: " + compatibility.message);
        }
    }
    return issues;
}

OperationResult PluginManager::enablePlugin(std::string_view id) {
    const std::string sid(id);
    auto* record = find(id);
    if (!record) {
        const std::string message = "plugin is not registered: '" + sid + "'";
        logSystem(DiagnosticSeverity::Error, "plugin.notFound", message);
        return OperationResult::failure(message);
    }
    if (record->enabled) return OperationResult::success("plugin '" + sid + "' is already enabled");

    auto compatibility = record->manifest.checkCompatibility(m_runtime);
    if (!compatibility) {
        const std::string message = "cannot enable plugin '" + sid + "': " + compatibility.message;
        log(sid, DiagnosticSeverity::Error, "enable.incompatibleRuntime", message);
        return OperationResult::failure(message);
    }
    auto issues = dependencyIssues(record->manifest);
    if (!issues.empty()) {
        const std::string message = "cannot enable plugin '" + sid + "': " + joinStrings(issues, "; ");
        log(sid, DiagnosticSeverity::Error, "enable.dependencies", message);
        return OperationResult::failure(message);
    }

    record->enabled = true;
    log(sid, DiagnosticSeverity::Info, "plugin.enabled", "enabled plugin '" + sid + "' v" + record->manifest.version.toString());
    return OperationResult::success("enabled plugin '" + sid + "'");
}

OperationResult PluginManager::disablePlugin(std::string_view id, bool cascade) {
    const std::string sid(id);
    auto* record = find(id);
    if (!record) {
        const std::string message = "plugin is not registered: '" + sid + "'";
        logSystem(DiagnosticSeverity::Error, "plugin.notFound", message);
        return OperationResult::failure(message);
    }
    if (!record->enabled) return OperationResult::success("plugin '" + sid + "' is already disabled");

    const auto allDependents = dependentsOf(sid, true);
    std::vector<std::string> enabledDependents;
    for (const auto& dependentId : allDependents) {
        const auto* dependent = find(dependentId);
        if (dependent && dependent->enabled) enabledDependents.push_back(dependentId);
    }
    if (!enabledDependents.empty() && !cascade) {
        const std::string message = "cannot disable plugin '" + sid + "': enabled dependents: "
            + joinStrings(enabledDependents, ", ") + " (disable them first or allow cascade)";
        log(sid, DiagnosticSeverity::Error, "disable.dependents", message);
        return OperationResult::failure(message);
    }

    std::vector<std::string> disabledDependents;
    if (!enabledDependents.empty()) {
        const auto order = loadOrder();
        const std::set<std::string> enabledSet(enabledDependents.begin(), enabledDependents.end());
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            if (!enabledSet.count(*it)) continue;
            auto* dependent = find(*it);
            if (dependent && dependent->enabled) {
                dependent->enabled = false;
                log(*it, DiagnosticSeverity::Info, "plugin.disabled.cascade",
                    "disabled plugin '" + *it + "' because dependency '" + sid + "' was disabled");
                disabledDependents.push_back(*it);
            }
        }
    }

    record->enabled = false;
    log(sid, DiagnosticSeverity::Info, "plugin.disabled", "disabled plugin '" + sid + "'");
    std::string message = "disabled plugin '" + sid + "'";
    if (!disabledDependents.empty()) message += "; disabled dependents: " + joinStrings(disabledDependents, ", ");
    return OperationResult::success(message);
}

OperationResult PluginManager::uninstallPlugin(std::string_view id, bool cascade) {
    const std::string sid(id);
    if (!find(id)) {
        const std::string message = "plugin is not registered: '" + sid + "'";
        logSystem(DiagnosticSeverity::Error, "plugin.notFound", message);
        return OperationResult::failure(message);
    }
    const auto allDependents = dependentsOf(sid, true);
    if (!allDependents.empty() && !cascade) {
        const std::string message = "cannot uninstall plugin '" + sid + "': required by "
            + joinStrings(allDependents, ", ") + " (uninstall dependents first or allow cascade)";
        log(sid, DiagnosticSeverity::Error, "uninstall.dependents", message);
        return OperationResult::failure(message);
    }

    const auto order = loadOrder();
    const std::set<std::string> dependentSet(allDependents.begin(), allDependents.end());
    std::vector<std::string> removed;

    auto eraseRecord = [&](const std::string& pluginId) {
        auto it = m_records.find(pluginId);
        if (it == m_records.end()) return;
        for (const auto& extension : it->second.extensions) m_extensionIndex.erase(extension.key);
        m_records.erase(it);
        m_order.erase(std::remove(m_order.begin(), m_order.end(), pluginId), m_order.end());
        m_logs.erase(pluginId);
        removed.push_back(pluginId);
    };

    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        if (dependentSet.count(*it)) eraseRecord(*it);
    }
    eraseRecord(sid);

    std::string message = "uninstalled plugin '" + sid + "'";
    std::vector<std::string> cascaded;
    for (const auto& removedId : removed) if (removedId != sid) cascaded.push_back(removedId);
    if (!cascaded.empty()) message += " and dependents: " + joinStrings(cascaded, ", ");
    return OperationResult::success(message);
}

// ---------------------------------------------------------------------------
// PluginManager: queries
// ---------------------------------------------------------------------------

const PluginRecord* PluginManager::find(std::string_view id) const {
    auto it = m_records.find(std::string(id));
    return it == m_records.end() ? nullptr : &it->second;
}

PluginRecord* PluginManager::find(std::string_view id) {
    auto it = m_records.find(std::string(id));
    return it == m_records.end() ? nullptr : &it->second;
}

bool PluginManager::isEnabled(std::string_view id) const {
    const auto* record = find(id);
    return record && record->enabled;
}

std::vector<const PluginRecord*> PluginManager::list() const {
    std::vector<const PluginRecord*> result;
    result.reserve(m_order.size());
    for (const auto& id : m_order) result.push_back(&m_records.at(id));
    return result;
}

std::vector<const PluginRecord*> PluginManager::enabledPlugins() const {
    std::vector<const PluginRecord*> result;
    for (const auto& id : m_order) {
        const auto& record = m_records.at(id);
        if (record.enabled) result.push_back(&record);
    }
    return result;
}

std::vector<std::string> PluginManager::loadOrder() const {
    std::map<std::string, std::size_t> registrationIndex;
    for (std::size_t i = 0; i < m_order.size(); ++i) registrationIndex[m_order[i]] = i;

    std::map<std::string, int> indegree;
    std::map<std::string, std::vector<std::string>> edges; // dependency -> dependents
    for (const auto& id : m_order) {
        indegree[id] = 0;
        std::set<std::string> seen;
        for (const auto& dependency : m_records.at(id).manifest.dependencies) {
            if (!seen.insert(dependency.id).second) continue;
            if (m_records.find(dependency.id) == m_records.end()) continue;
            edges[dependency.id].push_back(id);
            ++indegree[id];
        }
    }

    using ReadyItem = std::pair<std::size_t, std::string>;
    std::priority_queue<ReadyItem, std::vector<ReadyItem>, std::greater<ReadyItem>> ready;
    for (const auto& id : m_order) {
        if (indegree[id] == 0) ready.push({registrationIndex[id], id});
    }

    std::vector<std::string> order;
    order.reserve(m_order.size());
    while (!ready.empty()) {
        auto [index, id] = ready.top();
        ready.pop();
        (void)index;
        order.push_back(id);
        for (const auto& dependent : edges[id]) {
            if (--indegree[dependent] == 0) ready.push({registrationIndex[dependent], dependent});
        }
    }
    // Cycles are rejected at registration, so this only guards against a
    // corrupted internal state.
    if (order.size() != m_order.size()) {
        const std::set<std::string> emitted(order.begin(), order.end());
        for (const auto& id : m_order) {
            if (!emitted.count(id)) order.push_back(id);
        }
    }
    return order;
}

std::vector<std::string> PluginManager::dependentsOf(std::string_view id, bool transitive) const {
    if (!find(id)) return {};
    const std::string target(id);
    std::set<std::string> found;
    if (!transitive) {
        for (const auto& pluginId : m_order) {
            for (const auto& dependency : m_records.at(pluginId).manifest.dependencies) {
                if (dependency.id == target) {
                    found.insert(pluginId);
                    break;
                }
            }
        }
    } else {
        std::vector<std::string> frontier{target};
        while (!frontier.empty()) {
            const std::string current = frontier.back();
            frontier.pop_back();
            for (const auto& pluginId : m_order) {
                if (found.count(pluginId) || pluginId == target) continue;
                for (const auto& dependency : m_records.at(pluginId).manifest.dependencies) {
                    if (dependency.id == current) {
                        found.insert(pluginId);
                        frontier.push_back(pluginId);
                        break;
                    }
                }
            }
        }
    }
    std::vector<std::string> result;
    for (const auto& pluginId : m_order) {
        if (found.count(pluginId)) result.push_back(pluginId);
    }
    return result;
}

std::vector<std::string> PluginManager::dependents(std::string_view id, bool transitive) const {
    return dependentsOf(id, transitive);
}

// ---------------------------------------------------------------------------
// PluginManager: permissions
// ---------------------------------------------------------------------------

bool PluginManager::declaresPermission(std::string_view id, std::string_view permission) const {
    const auto* record = find(id);
    if (!record) return false;
    for (const auto& declared : record->manifest.permissions) {
        if (declared == permission) return true;
    }
    return false;
}

bool PluginManager::hasPermission(std::string_view id, std::string_view permission) const {
    const auto* record = find(id);
    if (!record || !record->enabled) return false;
    for (const auto& declared : record->manifest.permissions) {
        if (declared == permission) return true;
    }
    return false;
}

std::vector<std::string> PluginManager::permissionsOf(std::string_view id) const {
    const auto* record = find(id);
    return record ? record->manifest.permissions : std::vector<std::string>{};
}

// ---------------------------------------------------------------------------
// PluginManager: extensions
// ---------------------------------------------------------------------------

const ExtensionDescriptor* PluginManager::findExtension(std::string_view key) const {
    auto it = m_extensionIndex.find(std::string(key));
    if (it == m_extensionIndex.end()) return nullptr;
    auto record = m_records.find(it->second.first);
    if (record == m_records.end() || it->second.second >= record->second.extensions.size()) return nullptr;
    return &record->second.extensions[it->second.second];
}

std::string PluginManager::extensionOwner(std::string_view key) const {
    auto it = m_extensionIndex.find(std::string(key));
    return it == m_extensionIndex.end() ? std::string{} : it->second.first;
}

std::vector<std::pair<std::string, const ExtensionDescriptor*>> PluginManager::extensionsOfKind(ExtensionKind kind) const {
    std::vector<std::pair<std::string, const ExtensionDescriptor*>> result;
    for (const auto& pluginId : m_order) {
        const auto& record = m_records.at(pluginId);
        for (const auto& extension : record.extensions) {
            if (extension.kind == kind) result.emplace_back(pluginId, &extension);
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// PluginManager: module bridge
// ---------------------------------------------------------------------------

namespace {

OperationResult buildModuleDef(std::string_view pluginId, const ExtensionDescriptor& extension, ModuleDef& out) {
    auto fail = [](std::string message) { return OperationResult::failure(std::move(message)); };
    if (!extension.payload.isObject()) return fail("payload must be an object");
    const auto& payload = extension.payload;

    ModuleDef def;
    def.id = moduleIdFor(pluginId, extension.key);
    def.name = extension.displayName;

    if (payload.contains("name")) {
        if (!payload.at("name").isString() || payload.at("name").asString().empty()) {
            return fail("'name' must be a non-empty string");
        }
        def.name = payload.at("name").asString();
    }
    if (payload.contains("description")) {
        if (!payload.at("description").isString()) return fail("'description' must be a string");
        def.description = payload.at("description").asString();
    }
    if (payload.contains("category")) {
        if (!payload.at("category").isString()) return fail("'category' must be a category slug string");
        auto category = categoryFromSlug(payload.at("category").asString());
        if (!category) return fail("unknown category slug '" + payload.at("category").asString() + "'");
        def.category = *category;
    } else {
        def.category = Category::Plugins;
    }
    if (payload.contains("classification")) {
        if (!payload.at("classification").isString()) {
            return fail("'classification' must be a string (green, yellow, orange or purple)");
        }
        const std::string wanted = lowerCopy(payload.at("classification").asString());
        bool found = false;
        for (std::size_t i = 0; i < static_cast<std::size_t>(Classification::Count); ++i) {
            const auto candidate = static_cast<Classification>(i);
            if (lowerCopy(classificationName(candidate)) == wanted) {
                def.classification = candidate;
                found = true;
                break;
            }
        }
        if (!found) {
            return fail("unknown classification '" + payload.at("classification").asString()
                + "' (expected green, yellow, orange or purple)");
        }
    }
    if (payload.contains("defaultEnabled")) {
        if (!payload.at("defaultEnabled").isBool()) return fail("'defaultEnabled' must be a boolean");
        def.defaultEnabled = payload.at("defaultEnabled").asBool();
    }
    if (payload.contains("defaultKeybind")) {
        if (!payload.at("defaultKeybind").isString()) return fail("'defaultKeybind' must be a string");
        def.defaultKeybind = payload.at("defaultKeybind").asString();
    }
    if (payload.contains("compatibilityWarning")) {
        if (!payload.at("compatibilityWarning").isString()) return fail("'compatibilityWarning' must be a string");
        def.compatibilityWarning = payload.at("compatibilityWarning").asString();
    }
    if (payload.contains("tags")) {
        const auto& tags = payload.at("tags");
        if (!tags.isArray()) return fail("'tags' must be an array of strings");
        for (std::size_t i = 0; i < tags.size(); ++i) {
            if (!tags[i].isString() || tags[i].asString().empty()) {
                return fail("'tags[" + std::to_string(i) + "]' must be a non-empty string");
            }
            def.tags.push_back(tags[i].asString());
        }
    }

    if (!payload.contains("settings")) {
        out = std::move(def);
        return OperationResult::success();
    }
    const auto& settings = payload.at("settings");
    if (!settings.isArray()) return fail("'settings' must be an array");
    if (settings.size() > 64) return fail("'settings' exceeds the maximum of 64 entries");
    std::set<std::string> settingKeys;

    for (std::size_t i = 0; i < settings.size(); ++i) {
        const auto& item = settings[i];
        const std::string prefix = "settings[" + std::to_string(i) + "]";
        if (!item.isObject()) return fail(prefix + " must be an object");

        SettingDef setting;
        if (!item.contains("key") || !item.at("key").isString()) return fail(prefix + ".key is required and must be a string");
        setting.key = item.at("key").asString();
        if (!isValidModuleKeyToken(setting.key)) {
            return fail(prefix + ".key '" + setting.key
                + "' is invalid (lowercase [a-z0-9._-], must start with a letter or digit, max 64 characters)");
        }
        if (!settingKeys.insert(setting.key).second) return fail(prefix + ": duplicate setting key '" + setting.key + "'");
        setting.label = setting.key;
        if (item.contains("label")) {
            if (!item.at("label").isString()) return fail(prefix + ".label must be a string");
            if (!item.at("label").asString().empty()) setting.label = item.at("label").asString();
        }
        if (item.contains("description")) {
            if (!item.at("description").isString()) return fail(prefix + ".description must be a string");
            setting.description = item.at("description").asString();
        }
        if (item.contains("unit")) {
            if (!item.at("unit").isString()) return fail(prefix + ".unit must be a string");
            setting.unit = item.at("unit").asString();
        }
        if (!item.contains("type") || !item.at("type").isString()) {
            return fail(prefix + ".type is required (bool, int, float, choice or keybind)");
        }
        const std::string typeText = lowerCopy(item.at("type").asString());
        if (typeText == "bool") setting.type = SettingType::Bool;
        else if (typeText == "int") setting.type = SettingType::Int;
        else if (typeText == "float") setting.type = SettingType::Float;
        else if (typeText == "choice") setting.type = SettingType::Choice;
        else if (typeText == "keybind") setting.type = SettingType::Keybind;
        else {
            return fail(prefix + ".type '" + item.at("type").asString()
                + "' is unknown (expected bool, int, float, choice or keybind)");
        }
        const bool numeric = setting.type == SettingType::Int || setting.type == SettingType::Float;

        bool hasBounds = false;
        double minValue = 0.0;
        double maxValue = 0.0;
        if (item.contains("min") || item.contains("max")) {
            if (!numeric) return fail(prefix + ": 'min' and 'max' only apply to int and float settings");
            if (!item.contains("min") || !item.contains("max")) {
                return fail(prefix + ": both 'min' and 'max' must be provided together");
            }
            if (!item.at("min").isNumber() || !item.at("max").isNumber()) {
                return fail(prefix + ": 'min' and 'max' must be numbers");
            }
            minValue = item.at("min").asNumber();
            maxValue = item.at("max").asNumber();
            if (!std::isfinite(minValue) || !std::isfinite(maxValue)) {
                return fail(prefix + ": 'min' and 'max' must be finite");
            }
            if (maxValue < minValue) return fail(prefix + ": 'max' must be greater than or equal to 'min'");
            hasBounds = true;
        }

        switch (setting.type) {
            case SettingType::Bool: {
                if (item.contains("default")) {
                    if (!item.at("default").isBool()) return fail(prefix + ".default must be a boolean");
                    setting.defaultValue = item.at("default").asBool();
                } else {
                    setting.defaultValue = false;
                }
                break;
            }
            case SettingType::Int: {
                if (hasBounds) {
                    if (minValue != std::floor(minValue) || maxValue != std::floor(maxValue)) {
                        return fail(prefix + ": int 'min' and 'max' must be integers");
                    }
                    if (minValue < static_cast<double>(INT_MIN) || maxValue > static_cast<double>(INT_MAX)) {
                        return fail(prefix + ": int 'min'/'max' out of range");
                    }
                }
                double raw = 0.0;
                if (item.contains("default")) {
                    if (!item.at("default").isNumber()) return fail(prefix + ".default must be an integer");
                    raw = item.at("default").asNumber();
                    if (!std::isfinite(raw) || raw != std::floor(raw)) return fail(prefix + ".default must be an integer");
                }
                if (raw < static_cast<double>(INT_MIN) || raw > static_cast<double>(INT_MAX)) {
                    return fail(prefix + ".default is out of int range");
                }
                const int defaultValue = static_cast<int>(raw);
                if (hasBounds) {
                    setting.minValue = minValue;
                    setting.maxValue = maxValue;
                    if (defaultValue < static_cast<int>(minValue) || defaultValue > static_cast<int>(maxValue)) {
                        return fail(prefix + ".default " + std::to_string(defaultValue) + " is outside ["
                            + std::to_string(static_cast<int>(minValue)) + ", "
                            + std::to_string(static_cast<int>(maxValue)) + "]");
                    }
                }
                setting.defaultValue = defaultValue;
                break;
            }
            case SettingType::Float: {
                double defaultValue = 0.0;
                if (item.contains("default")) {
                    if (!item.at("default").isNumber() || !std::isfinite(item.at("default").asNumber())) {
                        return fail(prefix + ".default must be a finite number");
                    }
                    defaultValue = item.at("default").asNumber();
                }
                if (hasBounds) {
                    setting.minValue = minValue;
                    setting.maxValue = maxValue;
                    if (defaultValue < minValue || defaultValue > maxValue) {
                        return fail(prefix + ".default is outside [min, max]");
                    }
                }
                setting.defaultValue = defaultValue;
                break;
            }
            case SettingType::Choice: {
                if (!item.contains("choices") || !item.at("choices").isArray() || item.at("choices").empty()) {
                    return fail(prefix + ".choices must be a non-empty array of strings");
                }
                std::set<std::string> seenChoices;
                for (const auto& choice : item.at("choices").asArray()) {
                    if (!choice.isString() || choice.asString().empty()) {
                        return fail(prefix + ".choices entries must be non-empty strings");
                    }
                    if (!seenChoices.insert(choice.asString()).second) {
                        return fail(prefix + ".choices contains duplicate '" + choice.asString() + "'");
                    }
                    setting.choices.push_back(choice.asString());
                }
                if (!item.contains("default") || !item.at("default").isString()) {
                    return fail(prefix + ".default is required for choice settings and must be a string");
                }
                if (!seenChoices.count(item.at("default").asString())) {
                    return fail(prefix + ".default '" + item.at("default").asString() + "' is not one of its choices");
                }
                setting.defaultValue = item.at("default").asString();
                break;
            }
            case SettingType::Keybind: {
                if (item.contains("default")) {
                    if (!item.at("default").isString()) return fail(prefix + ".default must be a string");
                    setting.defaultValue = item.at("default").asString();
                } else {
                    setting.defaultValue = std::string();
                }
                break;
            }
        }

        if (item.contains("step")) {
            if (!numeric) return fail(prefix + ": 'step' only applies to int and float settings");
            if (!item.at("step").isNumber() || !std::isfinite(item.at("step").asNumber()) || item.at("step").asNumber() < 0.0) {
                return fail(prefix + ".step must be a non-negative finite number");
            }
            setting.step = item.at("step").asNumber();
        }
        def.settings.push_back(std::move(setting));
    }

    out = std::move(def);
    return OperationResult::success();
}

} // namespace

OperationResult PluginManager::moduleCandidates(std::string_view id, std::vector<ModuleDef>& out, std::string* error) {
    if (error) error->clear();
    out.clear();
    const std::string sid(id);
    const auto* record = find(id);
    if (!record) {
        const std::string message = "plugin is not registered: '" + sid + "'";
        if (error) *error = message;
        logSystem(DiagnosticSeverity::Error, "module.unknownPlugin", message);
        return OperationResult::failure(message);
    }

    std::vector<ModuleDef> candidates;
    for (const auto& extension : record->extensions) {
        if (extension.kind != ExtensionKind::Module) continue;
        ModuleDef def;
        auto built = buildModuleDef(record->manifest.id, extension, def);
        if (!built) {
            const std::string message = "extension '" + extension.key + "': " + built.message;
            if (error) *error = message;
            log(sid, DiagnosticSeverity::Error, "module.invalid", message);
            return OperationResult::failure(message);
        }
        candidates.push_back(std::move(def));
    }
    out = std::move(candidates);
    return OperationResult::success();
}

OperationResult PluginManager::submitModuleDefinitions(std::string_view id, ModuleManager& modules,
                                                        std::size_t* registeredCount, std::string* error) {
    if (registeredCount) *registeredCount = 0;
    if (error) error->clear();
    const std::string sid(id);
    std::vector<ModuleDef> candidates;
    std::string candidateError;
    auto built = moduleCandidates(id, candidates, &candidateError);
    if (!built) {
        if (error) *error = built.message;
        return built;
    }

    auto fail = [&](std::string message) {
        if (error) *error = message;
        log(sid, DiagnosticSeverity::Error, "module.registerFailed", message);
        return OperationResult::failure(message);
    };

    for (const auto& def : candidates) {
        if (modules.has(def.id)) {
            return fail("module '" + def.id + "' is already registered; remove or rename it before submitting plugin '"
                + sid + "'");
        }
    }

    std::vector<std::string> registered;
    for (const auto& def : candidates) {
        std::string registerError;
        if (!modules.registerModule(def, &registerError)) {
            std::string message = "failed to register module '" + def.id + "': " + registerError;
            if (!registered.empty()) message += " (already registered: " + joinStrings(registered, ", ") + ")";
            if (registeredCount) *registeredCount = registered.size();
            return fail(message);
        }
        registered.push_back(def.id);
    }

    if (registeredCount) *registeredCount = registered.size();
    if (registered.empty()) return OperationResult::success("plugin '" + sid + "' declares no module extensions");
    return OperationResult::success("registered " + std::to_string(registered.size()) + " module(s) from plugin '"
        + sid + "': " + joinStrings(registered, ", "));
}

// ---------------------------------------------------------------------------
// PluginManager: persistence
// ---------------------------------------------------------------------------

json::Value PluginManager::saveState() const {
    json::Value root = json::Value::object();
    root["schemaVersion"] = kPluginStateSchemaVersion;
    json::Value plugins = json::Value::object();
    for (const auto& [id, record] : m_records) {
        json::Value entry = json::Value::object();
        entry["enabled"] = record.enabled;
        plugins[id] = std::move(entry);
    }
    root["plugins"] = std::move(plugins);
    return root;
}

bool PluginManager::loadState(const json::Value& state, std::string* error) {
    if (error) error->clear();
    auto fail = [&](std::string message) {
        if (error) *error = message;
        logSystem(DiagnosticSeverity::Error, "state.invalid", message);
        return false;
    };
    if (!state.isObject()) return fail("plugin state must be a JSON object");
    if (!state.contains("schemaVersion")) return fail("plugin state schemaVersion is required");
    const auto& schema = state.at("schemaVersion");
    if (!schema.isNumber()) return fail("plugin state schemaVersion must be an integer");
    const double schemaRaw = schema.asNumber();
    if (!std::isfinite(schemaRaw) || schemaRaw != std::floor(schemaRaw)) {
        return fail("plugin state schemaVersion must be an integer");
    }
    if (schemaRaw != static_cast<double>(kPluginStateSchemaVersion)) {
        return fail("unsupported plugin state schemaVersion " + schema.dump() + " (supported: "
            + std::to_string(kPluginStateSchemaVersion) + ")");
    }
    if (!state.contains("plugins")) return fail("plugin state requires a 'plugins' object");
    const auto& plugins = state.at("plugins");
    if (!plugins.isObject()) return fail("plugin state 'plugins' must be an object");

    std::map<std::string, bool> requested;
    for (const auto& [pluginId, entry] : plugins.asObject()) {
        if (!entry.isObject()) return fail("plugin state entry '" + pluginId + "' must be an object {\"enabled\": true|false}");
        if (!entry.contains("enabled")) return fail("plugin state entry '" + pluginId + "' is missing 'enabled'");
        if (!entry.at("enabled").isBool()) return fail("plugin state entry '" + pluginId + "' field 'enabled' must be a boolean");
        requested[pluginId] = entry.at("enabled").asBool();
    }

    for (auto& [pluginId, record] : m_records) {
        (void)pluginId;
        record.enabled = false;
    }
    const auto order = loadOrder();
    const std::set<std::string> known(order.begin(), order.end());
    for (const auto& pluginId : order) {
        auto wanted = requested.find(pluginId);
        if (wanted == requested.end() || !wanted->second) continue;
        // enablePlugin logs its own error diagnostic and leaves the plugin disabled.
        (void)enablePlugin(pluginId);
    }
    for (const auto& [pluginId, wantedEnabled] : requested) {
        if (known.count(pluginId)) continue;
        logSystem(DiagnosticSeverity::Warning, "state.unknownPlugin", "plugin state references unknown plugin '"
            + pluginId + "'" + (wantedEnabled ? " (enabled=true ignored)" : ""));
    }
    return true;
}

bool PluginManager::loadStateJson(std::string_view text, std::string* error) {
    if (error) error->clear();
    auto parsed = json::parse(text);
    if (!parsed) {
        const std::string message = "plugin state JSON parse error: " + parsed.error;
        if (error) *error = message;
        logSystem(DiagnosticSeverity::Error, "state.invalid", message);
        return false;
    }
    return loadState(*parsed.value, error);
}

} // namespace pulse
