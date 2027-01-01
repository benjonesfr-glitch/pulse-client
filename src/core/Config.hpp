#pragma once

#include "core/Json.hpp"
#include "core/Types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace pulse {

struct ConfigLoadResult {
    bool loaded = false;
    bool recoveredFromCorruption = false;
    bool migrated = false;
    std::string message;
    std::filesystem::path corruptBackup;
    explicit operator bool() const { return loaded; }
};

// Versioned JSON document with dotted-path access, migration and crash-safe saves.
// A corrupt file is never partially loaded: it is moved aside and defaults are used.
class ConfigStore {
public:
    ConfigStore();

    static json::Value defaultDocument();

    bool loadFromString(std::string_view text, std::string* error = nullptr);
    ConfigLoadResult loadFromFile(const std::filesystem::path& path);
    bool saveToFile(const std::filesystem::path& path) const;

    json::Value& root() { return m_root; }
    const json::Value& root() const { return m_root; }

    std::optional<json::Value> getPath(std::string_view dottedPath) const;
    bool setPath(std::string_view dottedPath, json::Value value);
    bool erasePath(std::string_view dottedPath);

    int schemaVersion() const;
    void resetToDefaults();

    bool isDirty() const { return m_dirty; }
    void markClean() { m_dirty = false; }

    // Migration is pure and deterministic; returns true when the document was upgraded.
    static bool migrateDocument(json::Value& document, std::string* message = nullptr);

private:
    json::Value m_root;
    bool m_dirty = false;
};

} // namespace pulse
