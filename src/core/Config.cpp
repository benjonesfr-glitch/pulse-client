#include "core/Config.hpp"

#include <chrono>
#include <fstream>
#include <sstream>
#include <system_error>
#include <vector>

namespace pulse {

namespace {

std::vector<std::string_view> splitPath(std::string_view path) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= path.size()) {
        std::size_t dot = path.find('.', start);
        if (dot == std::string_view::npos) dot = path.size();
        if (dot > start) parts.push_back(path.substr(start, dot - start));
        start = dot + 1;
    }
    return parts;
}

std::string timestampSuffix() {
    auto now = std::chrono::system_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    return std::to_string(ms);
}

} // namespace

json::Value ConfigStore::defaultDocument() {
    json::Value doc = json::Value::object();
    doc["schemaVersion"] = kConfigSchemaVersion;
    doc["modules"] = json::Value::object();
    doc["ui"] = json::Value::object();
    doc["keybinds"] = json::Value::object();
    doc["profiles"] = json::Value::object();
    doc["labels"] = json::Value::array();
    doc["settings"] = json::Value::object();
    return doc;
}

ConfigStore::ConfigStore() : m_root(defaultDocument()) {}

bool ConfigStore::loadFromString(std::string_view text, std::string* error) {
    auto parsed = json::parse(text);
    if (!parsed) {
        if (error) *error = parsed.error;
        return false;
    }
    if (!parsed.value->isObject()) {
        if (error) *error = "configuration root must be a JSON object";
        return false;
    }
    json::Value candidate = std::move(*parsed.value);
    std::string migrationMessage;
    migrateDocument(candidate, &migrationMessage);
    m_root = std::move(candidate);
    m_dirty = false;
    return true;
}

ConfigLoadResult ConfigStore::loadFromFile(const std::filesystem::path& path) {
    ConfigLoadResult result;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        m_root = defaultDocument();
        result.loaded = true;
        result.message = "no configuration file; defaults created";
        return result;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        m_root = defaultDocument();
        result.loaded = true;
        result.recoveredFromCorruption = true;
        result.message = "configuration unreadable; using defaults";
        return result;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();

    auto parsed = json::parse(text);
    if (!parsed || !parsed.value->isObject()) {
        m_root = defaultDocument();
        result.loaded = true;
        result.recoveredFromCorruption = true;
        result.message = parsed ? "configuration root is not an object" : ("invalid configuration: " + parsed.error);
        auto backup = path;
        backup += ".corrupt-" + timestampSuffix();
        std::filesystem::rename(path, backup, ec);
        if (ec) {
            // Windows can refuse a rename when another handle is open; fall back to
            // copy-and-remove so the corrupt file is still preserved, never silently lost.
            ec.clear();
            std::filesystem::copy_file(path, backup, std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec) {
                std::error_code removeEc;
                std::filesystem::remove(path, removeEc);
            }
        }
        if (std::filesystem::exists(backup, ec)) result.corruptBackup = backup;
        return result;
    }

    json::Value candidate = std::move(*parsed.value);
    std::string migrationMessage;
    result.migrated = migrateDocument(candidate, &migrationMessage);
    m_root = std::move(candidate);
    m_dirty = false;
    result.loaded = true;
    result.message = result.migrated ? migrationMessage : "configuration loaded";
    if (result.migrated) m_dirty = true;
    return result;
}

bool ConfigStore::saveToFile(const std::filesystem::path& path) const {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }

    std::filesystem::path temp = path;
    temp += ".tmp";
    std::filesystem::path backup = path;
    backup += ".bak";

    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string text = m_root.dump(2) + "\n";
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(temp, ec);
            return false;
        }
    }

    if (std::filesystem::exists(path, ec)) {
        std::filesystem::remove(backup, ec);
        std::filesystem::rename(path, backup, ec);
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        // Some filesystems refuse replacing an existing target. Retry after removing it;
        // the previous file is still available at .bak.
        ec.clear();
        std::filesystem::remove(path, ec);
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    return true;
}

std::optional<json::Value> ConfigStore::getPath(std::string_view dottedPath) const {
    const json::Value* current = &m_root;
    for (auto part : splitPath(dottedPath)) {
        if (!current->isObject()) return std::nullopt;
        auto it = current->asObject().find(std::string(part));
        if (it == current->asObject().end()) return std::nullopt;
        current = &it->second;
    }
    return *current;
}

bool ConfigStore::setPath(std::string_view dottedPath, json::Value value) {
    auto parts = splitPath(dottedPath);
    if (parts.empty()) return false;
    json::Value* current = &m_root;
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        auto& obj = current->asObject();
        auto it = obj.find(std::string(parts[i]));
        if (it == obj.end() || !it->second.isObject()) {
            it = obj.insert_or_assign(std::string(parts[i]), json::Value::object()).first;
        }
        current = &it->second;
    }
    current->asObject()[std::string(parts.back())] = std::move(value);
    m_dirty = true;
    return true;
}

bool ConfigStore::erasePath(std::string_view dottedPath) {
    auto parts = splitPath(dottedPath);
    if (parts.empty()) return false;
    json::Value* current = &m_root;
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        if (!current->isObject()) return false;
        auto it = current->asObject().find(std::string(parts[i]));
        if (it == current->asObject().end()) return false;
        current = &it->second;
    }
    if (!current->isObject()) return false;
    if (current->asObject().erase(std::string(parts.back())) == 0) return false;
    m_dirty = true;
    return true;
}

int ConfigStore::schemaVersion() const {
    return m_root.at("schemaVersion").asInt(0);
}

void ConfigStore::resetToDefaults() {
    m_root = defaultDocument();
    m_dirty = true;
}

bool ConfigStore::migrateDocument(json::Value& document, std::string* message) {
    if (!document.isObject()) {
        if (message) *message = "configuration root must be an object";
        return false;
    }
    const int version = document.at("schemaVersion").asInt(0);
    if (version > kConfigSchemaVersion) {
        if (message) {
            *message = "configuration is from a newer PULSE version; unknown fields preserved";
        }
        // Preserve the document as-is; callers only write known fields they own.
        return false;
    }
    if (version == kConfigSchemaVersion) return false;

    json::Value upgraded = defaultDocument();
    // v0 was a flat settings map. Wrap it losslessly under "legacy" while adding
    // the v1 containers so no user data is discarded.
    json::Value legacy = json::Value::object();
    for (const auto& [key, value] : document.asObject()) {
        if (key == "schemaVersion") continue;
        legacy[key] = value;
    }
    if (!legacy.empty()) upgraded["legacy"] = std::move(legacy);
    upgraded["schemaVersion"] = kConfigSchemaVersion;
    document = std::move(upgraded);
    if (message) *message = "configuration migrated from schema v" + std::to_string(version) + " to v" + std::to_string(kConfigSchemaVersion);
    return true;
}

} // namespace pulse
