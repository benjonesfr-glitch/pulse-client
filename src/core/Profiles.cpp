#include "core/Profiles.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace pulse {

namespace {

struct BuiltinSpec {
    const char* id;
    const char* name;
    const char* description;
    std::vector<std::string_view> prefixes; // empty = default selection via explicit ids
    std::vector<std::string_view> ids;
};

const std::vector<BuiltinSpec>& builtinSpecs() {
    static const std::vector<BuiltinSpec> specs = {
        {"standard", "Standard", "Everyday utility set: retry tools, labels, notifications and replay recording.",
            {},
            {"general.autoretry", "general.instant-restart", "general.quick-exit", "general.session-timer",
             "general.attempt-counter", "general.notifications", "general.copy-info", "general.backups",
             "labels.hud", "stats.session", "replay.auto-record", "performance.stats-overlay", "accessibility.reduced-flash"}},
        {"practice", "Practice", "Isolated practice tools with assistance classification clearly displayed.",
            {},
            {"practice.noclip", "practice.accuracy", "practice.death-markers", "practice.checkpoints",
             "practice.speed-control", "practice.music-sync", "practice.section-loop", "practice.frame-step",
             "practice.start-positions", "hitboxes.player", "hitboxes.objects", "labels.hud", "stats.session",
             "accessibility.reduced-flash"}},
        {"creator", "Creator", "Editor precision, object tools, backups and creator supertools.",
            {},
            {"editor.precision", "editor.object-tools", "editor.group-manager", "editor.trigger-graph",
             "editor.backups", "creator.structure-gen", "creator.image-converter", "creator.svg-import",
             "creator.blueprints", "general.backups", "hitboxes.objects"}},
        {"replay", "Replay", "Replay recording, library, ghost playback and timing analysis.",
            {},
            {"replay.auto-record", "replay.playback", "replay.ghost", "replay.library", "replay.recovery",
             "input.history", "input.click-graph", "frame.analysis", "labels.hud"}},
        {"tas", "TAS", "Macro Studio, replay correction and frame-perfect analysis. All runs are Purple-class assisted.",
            {},
            {"macro.studio", "replay.auto-record", "replay.playback", "replay.ghost", "frame.analysis",
             "frame.replay-correction", "frame.manual-snap", "frame.practice-demo", "frame.analysis",
             "input.history", "labels.hud"}},
        {"recording", "Recording", "Showcase renderer, click sounds and clean overlays for capture.",
            {},
            {"renderer.queue", "renderer.ffmpeg", "renderer.overlay", "clicks.enabled", "labels.hud",
             "visual.cinematic", "visual.reduced-flash", "performance.fps-cap"}},
        {"performance", "Performance", "Maximum frame rate and low-overhead diagnostics.",
            {},
            {"performance.fps-cap", "performance.unlimited-fps", "performance.stats-overlay",
             "performance.profiler", "performance.particle-budget", "visual.reduced-flash"}},
        {"low-end-pc", "Low-End PC", "Reduced particles, capped FPS and minimal overlays.",
            {},
            {"performance.fps-cap", "performance.low-end", "performance.particle-budget",
             "visual.reduced-flash", "accessibility.reduced-motion"}},
        {"minimal", "Minimal", "Bare interface with no gameplay overlays.",
            {},
            {"general.quick-exit", "accessibility.reduced-flash"}}
    };
    return specs;
}

json::Value makeBuiltinSnapshot(const std::vector<std::string_view>& ids) {
    std::set<std::string_view> enabled(ids.begin(), ids.end());
    json::Value snapshot = json::Value::object();
    (void)enabled;
    return snapshot;
}

} // namespace

bool ProfileManager::validId(std::string_view id) {
    if (id.empty() || id.size() > 48) return false;
    for (char c : id) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_')) return false;
    }
    return true;
}

bool ProfileManager::validName(std::string_view name) {
    if (name.empty() || name.size() > 64) return false;
    return std::any_of(name.begin(), name.end(), [](unsigned char c) { return !std::isspace(c); });
}

void ProfileManager::initializeBuiltins() {
    m_profiles.clear();
    m_activeProfile.clear();
    for (const auto& spec : builtinSpecs()) {
        Profile p;
        p.id = spec.id;
        p.name = spec.name;
        p.description = spec.description;
        p.builtin = true;
        p.custom = false;
        m_profiles.push_back(std::move(p));
    }
}

const Profile* ProfileManager::find(std::string_view id) const {
    auto it = std::find_if(m_profiles.begin(), m_profiles.end(), [&](const auto& profile) { return profile.id == id; });
    return it == m_profiles.end() ? nullptr : &*it;
}

Profile* ProfileManager::find(std::string_view id) {
    auto it = std::find_if(m_profiles.begin(), m_profiles.end(), [&](const auto& profile) { return profile.id == id; });
    return it == m_profiles.end() ? nullptr : &*it;
}

bool ProfileManager::apply(std::string_view id, ModuleManager& modules) const {
    const Profile* profile = find(id);
    if (!profile) return false;

    if (profile->builtin) {
        const auto& specs = builtinSpecs();
        auto spec = std::find_if(specs.begin(), specs.end(), [&](const auto& s) { return id == s.id; });
        if (spec == specs.end()) return false;
        std::set<std::string_view> enabled(spec->ids.begin(), spec->ids.end());
        for (const auto& moduleId : modules.order()) {
            modules.setEnabled(moduleId, enabled.count(moduleId) > 0);
        }
        return true;
    }

    if (!profile->snapshot.isObject()) return false;
    // Apply field by field instead of ModuleManager::loadState so every changed
    // flag and setting fires the manager's change callback. Runtime hooks rely
    // on that callback to start/stop recording, refresh caches and persist.
    for (const auto& moduleId : modules.order()) {
        const auto& entry = profile->snapshot.at(moduleId);
        if (!entry.isObject()) continue;
        const ModuleState* state = modules.find(moduleId);
        if (!state) continue;
        const auto& settings = entry.at("settings");
        if (settings.isObject()) {
            for (const auto& def : state->def.settings) {
                if (!settings.contains(def.key)) continue;
                const auto& raw = settings.at(def.key);
                std::optional<SettingValue> value;
                switch (def.type) {
                    case SettingType::Bool:
                        if (raw.isBool()) value = SettingValue(raw.asBool());
                        break;
                    case SettingType::Int:
                        if (raw.isNumber()) value = SettingValue(static_cast<int>(raw.asNumber()));
                        break;
                    case SettingType::Float:
                        if (raw.isNumber()) value = SettingValue(raw.asNumber());
                        break;
                    case SettingType::Choice:
                    case SettingType::Keybind:
                        if (raw.isString()) value = SettingValue(raw.asString());
                        break;
                }
                if (value) modules.setSetting(moduleId, def.key, std::move(*value));
            }
        }
        if (entry.at("favorite").isBool()) modules.setFavorite(moduleId, entry.at("favorite").asBool());
        if (entry.at("enabled").isBool()) modules.setEnabled(moduleId, entry.at("enabled").asBool());
    }
    return true;
}

void ProfileManager::setActiveProfile(std::string_view id) {
    if (id.empty()) {
        m_activeProfile.clear();
        return;
    }
    if (find(id)) m_activeProfile = std::string(id);
}

bool ProfileManager::activate(std::string_view id, ModuleManager& modules) {
    if (!apply(id, modules)) return false;
    m_activeProfile = std::string(id);
    return true;
}

OperationResult ProfileManager::create(std::string_view id, std::string_view name, std::string_view description, const ModuleManager& modules) {
    if (!validId(id)) return OperationResult::failure("Profile id must be 1-48 letters, digits, '-' or '_'.");
    if (!validName(name)) return OperationResult::failure("Profile name is empty or too long.");
    if (find(id)) return OperationResult::failure("A profile with that id already exists.");

    Profile profile;
    profile.id = std::string(id);
    profile.name = std::string(name);
    profile.description = std::string(description);
    profile.builtin = false;
    profile.custom = true;
    profile.snapshot = modules.saveState();
    m_profiles.push_back(std::move(profile));
    return OperationResult::success("Profile created.");
}

bool ProfileManager::remove(std::string_view id) {
    Profile* profile = find(id);
    if (!profile || profile->builtin) return false;
    m_profiles.erase(m_profiles.begin() + (profile - m_profiles.data()));
    if (m_activeProfile == id) m_activeProfile.clear();
    for (auto it = m_levelProfiles.begin(); it != m_levelProfiles.end();) {
        if (it->second == id) it = m_levelProfiles.erase(it);
        else ++it;
    }
    return true;
}

bool ProfileManager::rename(std::string_view id, std::string_view name) {
    Profile* profile = find(id);
    if (!profile || profile->builtin || !validName(name)) return false;
    profile->name = std::string(name);
    return true;
}

OperationResult ProfileManager::duplicate(std::string_view sourceId, std::string_view newId, std::string_view newName) {
    const Profile* source = find(sourceId);
    if (!source) return OperationResult::failure("Source profile not found.");
    if (!validId(newId)) return OperationResult::failure("Profile id must be 1-48 letters, digits, '-' or '_'.");
    if (find(newId)) return OperationResult::failure("A profile with that id already exists.");
    if (!validName(newName)) return OperationResult::failure("Profile name is empty or too long.");
    Profile copy = *source;
    copy.id = std::string(newId);
    copy.name = std::string(newName);
    copy.builtin = false;
    copy.custom = true;
    m_profiles.push_back(std::move(copy));
    return OperationResult::success("Profile duplicated.");
}

json::Value ProfileManager::exportProfile(std::string_view id) const {
    const Profile* profile = find(id);
    if (!profile) return nullptr;
    json::Value out = json::Value::object();
    out["id"] = profile->id;
    out["name"] = profile->name;
    out["description"] = profile->description;
    out["builtin"] = profile->builtin;
    out["snapshot"] = profile->snapshot;
    return out;
}

OperationResult ProfileManager::importProfile(const json::Value& data, bool overwrite) {
    if (!data.isObject()) return OperationResult::failure("Imported profile must be a JSON object.");
    std::string id = data.at("id").asString();
    std::string name = data.at("name").asString();
    std::string description = data.at("description").asString();
    if (!validId(id)) return OperationResult::failure("Imported profile has an invalid id.");
    if (!validName(name)) return OperationResult::failure("Imported profile has an invalid name.");
    const auto& snapshot = data.at("snapshot");
    if (!snapshot.isObject()) return OperationResult::failure("Imported profile has no valid module snapshot.");
    Profile* existing = find(id);
    if (existing) {
        if (existing->builtin) return OperationResult::failure("Built-in profiles cannot be overwritten.");
        if (!overwrite) return OperationResult::failure("A profile with that id already exists.");
        existing->name = name;
        existing->description = description;
        existing->snapshot = snapshot;
        existing->custom = true;
        return OperationResult::success("Profile imported and replaced existing profile.");
    }
    Profile profile;
    profile.id = id;
    profile.name = name;
    profile.description = description;
    profile.builtin = false;
    profile.custom = true;
    profile.snapshot = snapshot;
    m_profiles.push_back(std::move(profile));
    return OperationResult::success("Profile imported.");
}

bool ProfileManager::setLevelProfile(std::string_view levelKey, std::string_view profileId) {
    if (levelKey.empty() || !find(profileId)) return false;
    m_levelProfiles[std::string(levelKey)] = std::string(profileId);
    return true;
}

std::optional<std::string> ProfileManager::levelProfile(std::string_view levelKey) const {
    auto it = m_levelProfiles.find(std::string(levelKey));
    if (it == m_levelProfiles.end()) return std::nullopt;
    return it->second;
}

bool ProfileManager::clearLevelProfile(std::string_view levelKey) {
    return m_levelProfiles.erase(std::string(levelKey)) > 0;
}

json::Value ProfileManager::saveState() const {
    json::Value out = json::Value::object();
    json::Value custom = json::Value::array();
    for (const auto& profile : m_profiles) {
        if (profile.builtin) continue;
        json::Value entry = json::Value::object();
        entry["id"] = profile.id;
        entry["name"] = profile.name;
        entry["description"] = profile.description;
        entry["snapshot"] = profile.snapshot;
        custom.push(std::move(entry));
    }
    out["custom"] = std::move(custom);
    out["activeProfile"] = m_activeProfile;
    json::Value perLevel = json::Value::object();
    for (const auto& [level, profile] : m_levelProfiles) perLevel[level] = profile;
    out["perLevel"] = std::move(perLevel);
    return out;
}

bool ProfileManager::loadState(const json::Value& state, std::string* error) {
    if (!state.isObject()) {
        if (error) *error = "profile state must be an object";
        return false;
    }
    // Keep built-ins, drop previous custom entries.
    m_profiles.erase(std::remove_if(m_profiles.begin(), m_profiles.end(), [](const auto& p) { return !p.builtin; }), m_profiles.end());
    m_levelProfiles.clear();
    m_activeProfile.clear();

    const auto& custom = state.at("custom");
    if (custom.isArray()) {
        for (const auto& entry : custom.asArray()) {
            if (!entry.isObject()) continue;
            std::string id = entry.at("id").asString();
            std::string name = entry.at("name").asString();
            if (!validId(id) || !validName(name) || find(id)) continue;
            if (!entry.at("snapshot").isObject()) continue;
            Profile profile;
            profile.id = id;
            profile.name = name;
            profile.description = entry.at("description").asString();
            profile.snapshot = entry.at("snapshot");
            profile.custom = true;
            m_profiles.push_back(std::move(profile));
        }
    }
    const auto& perLevel = state.at("perLevel");
    if (perLevel.isObject()) {
        for (const auto& [level, value] : perLevel.asObject()) {
            if (!value.isString() || !find(value.asString())) continue;
            m_levelProfiles[level] = value.asString();
        }
    }
    const auto& active = state.at("activeProfile");
    if (active.isString() && find(active.asString())) {
        m_activeProfile = active.asString();
    }
    (void)makeBuiltinSnapshot;
    return true;
}

void ProfileManager::resetAll() {
    initializeBuiltins();
    m_levelProfiles.clear();
}

} // namespace pulse
