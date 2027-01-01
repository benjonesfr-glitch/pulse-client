#pragma once

#include "core/Json.hpp"
#include "core/Modules.hpp"
#include "core/Types.hpp"

#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

struct Profile {
    std::string id;
    std::string name;
    std::string description;
    bool builtin = false;
    bool custom = false;
    json::Value snapshot = json::Value::object();
};

// Manages built-in and user profiles. Built-ins enable a curated module set;
// custom profiles capture and restore the complete module snapshot.
class ProfileManager {
public:
    void initializeBuiltins();

    const std::vector<Profile>& profiles() const { return m_profiles; }
    const Profile* find(std::string_view id) const;
    Profile* find(std::string_view id);

    // Returns false for unknown ids or attempts to delete a built-in profile.
    // Custom profiles restore every module flag and setting and notify through
    // ModuleManager so runtime hooks react immediately.
    bool apply(std::string_view id, ModuleManager& modules) const;

    // Active profile selection (persisted with the profile state). activate()
    // applies the profile first and only records it on success.
    const std::string& activeProfile() const { return m_activeProfile; }
    void setActiveProfile(std::string_view id);
    bool activate(std::string_view id, ModuleManager& modules);

    OperationResult create(std::string_view id, std::string_view name, std::string_view description, const ModuleManager& modules);
    bool remove(std::string_view id);
    bool rename(std::string_view id, std::string_view name);
    OperationResult duplicate(std::string_view sourceId, std::string_view newId, std::string_view newName);

    json::Value exportProfile(std::string_view id) const;
    OperationResult importProfile(const json::Value& data, bool overwrite = false);

    bool setLevelProfile(std::string_view levelKey, std::string_view profileId);
    std::optional<std::string> levelProfile(std::string_view levelKey) const;
    bool clearLevelProfile(std::string_view levelKey);

    json::Value saveState() const;
    bool loadState(const json::Value& state, std::string* error = nullptr);

    void resetAll();

private:
    std::vector<Profile> m_profiles;
    std::map<std::string, std::string> m_levelProfiles;
    std::string m_activeProfile;

    static bool validId(std::string_view id);
    static bool validName(std::string_view name);
};

} // namespace pulse
