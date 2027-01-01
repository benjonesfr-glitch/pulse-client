#include "modules/ModuleCatalog.hpp"

namespace pulse {

namespace {

SettingDef boolSetting(std::string key, std::string label, bool defaultValue, std::string description = {}) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.description = std::move(description);
    def.type = SettingType::Bool;
    def.defaultValue = SettingValue(defaultValue);
    return def;
}

SettingDef intSetting(std::string key, std::string label, int defaultValue, int minValue, int maxValue, int step, std::string unit = {}) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.type = SettingType::Int;
    def.defaultValue = SettingValue(defaultValue);
    def.minValue = minValue;
    def.maxValue = maxValue;
    def.step = step;
    def.unit = std::move(unit);
    return def;
}

SettingDef floatSetting(std::string key, std::string label, double defaultValue, double minValue, double maxValue, double step) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.type = SettingType::Float;
    def.defaultValue = SettingValue(defaultValue);
    def.minValue = minValue;
    def.maxValue = maxValue;
    def.step = step;
    return def;
}

SettingDef choiceSetting(std::string key, std::string label, std::vector<std::string> choices, std::string defaultValue) {
    SettingDef def;
    def.key = std::move(key);
    def.label = std::move(label);
    def.type = SettingType::Choice;
    def.choices = std::move(choices);
    def.defaultValue = SettingValue(std::move(defaultValue));
    return def;
}

ModuleDef module(std::string id, std::string name, std::string description, Category category, Classification classification,
                 bool defaultEnabled, std::vector<SettingDef> settings = {}, std::vector<std::string> tags = {}) {
    ModuleDef def;
    def.id = std::move(id);
    def.name = std::move(name);
    def.description = std::move(description);
    def.category = category;
    def.classification = classification;
    def.defaultEnabled = defaultEnabled;
    def.settings = std::move(settings);
    def.tags = std::move(tags);
    return def;
}

} // namespace

void registerModuleCatalog(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("general.autoretry", "Auto Retry", "Restart the level automatically after a short delay when an attempt ends.", Category::General, Classification::Green, false,
        {floatSetting("delay", "Retry Delay", 0.35, 0.0, 2.0, 0.05)}, {"retry", "restart"}));

    add(module("general.instant-restart", "Instant Restart", "Immediately restart the current attempt from the start (default key: R).", Category::General, Classification::Green, false,
        {}, {"restart", "hotkey"}));

    add(module("general.quick-exit", "Quick Exit", "Leave the current level immediately, from gameplay or pause (default key: Q).", Category::General, Classification::Green, false,
        {}, {"exit", "hotkey"}));

    add(module("general.notifications", "Notifications", "Show PULSE toasts for retries, saved replays and assistance latches.", Category::General, Classification::Green, true,
        {}, {"toast"}));

    add(module("general.session-timer", "Session Timer", "Track time spent in gameplay for this game session.", Category::General, Classification::Green, true,
        {}, {"timer"}));

    add(module("general.attempt-counter", "Attempt Counter", "Count attempts and deaths in this session for the current level.", Category::General, Classification::Green, true,
        {}, {"attempts"}));

    add(module("general.copy-info", "Copy Level Info", "Copy the current level name, attempt count and PULSE status to the clipboard (default key: F9).", Category::General, Classification::Green, false,
        {}, {"clipboard"}));

    add(module("labels.hud", "HUD Overlay", "On-screen readouts for CPS, attempts, timer, FPS and session integrity status.", Category::Labels, Classification::Green, true,
        {choiceSetting("position", "Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Top Left"),
         floatSetting("scale", "Scale", 0.7, 0.5, 1.3, 0.05),
         boolSetting("show-fps", "Show FPS", true),
         boolSetting("show-cps", "Show CPS", true),
         boolSetting("show-attempts", "Show Attempts", true),
         boolSetting("show-timer", "Show Level Timer", true),
         boolSetting("show-status", "Show Integrity Status", true),
         boolSetting("background", "Background Panel", true)}, {"hud", "overlay", "labels", "fps", "cps"}));

    add(module("stats.session", "Session Statistics", "Collect per-session attempt counts, best progress and play time for the statistics view.", Category::Statistics, Classification::Green, true,
        {}, {"stats", "session"}));

    add(module("performance.stats-overlay", "Performance Readout", "Frame rate and frame-time readout sampled from the live game loop.", Category::Performance, Classification::Green, false,
        {boolSetting("frame-time", "Show Frame Time", true)}, {"fps", "performance"}));

    add(module("practice.noclip", "No-Clip Practice", "Ignore player death while practice testing. Latches the attempt as Yellow-assisted.", Category::Practice, Classification::Yellow, false,
        {}, {"practice", "godmode"}));

    add(module("practice.death-markers", "Death Markers", "Mark the positions of recent deaths in the current level. Practice information; Yellow-assisted.", Category::Practice, Classification::Yellow, false,
        {intSetting("max-markers", "Maximum Markers", 50, 1, 200, 1)}, {"practice", "deaths"}));

    add(module("hitboxes.player", "Player Hitbox", "Draw the real player hitbox at the player's collision position, sized for the current gamemode and mini state.", Category::Hitboxes, Classification::Green, false,
        {boolSetting("fill", "Translucent Fill", true)}, {"hitbox", "debug"}));

    add(module("hitboxes.objects", "Object Hitboxes", "Draw collision hitboxes for visible level objects: solids (green), hazards (red) and interactives (amber).", Category::Hitboxes, Classification::Green, false,
        {boolSetting("fill", "Translucent Fill", true),
         boolSetting("solids", "Solids & Slopes", true),
         boolSetting("hazards", "Hazards", true),
         boolSetting("interactives", "Portals, Orbs & Pads", true)}, {"hitbox", "objects", "collision", "debug"}));

    add(module("replay.auto-record", "Auto Record", "Record gameplay inputs for the current attempt and save a replay when it ends.", Category::Replay, Classification::Green, false,
        {intSetting("max-events", "Max Events", 50000, 1000, 500000, 1000)}, {"replay", "recording"}));

    add(module("replay.playback", "Replay Playback", "Inject the most recent replay for the current level. Inputs are synthesized; the attempt latches as Purple-assisted.", Category::Replay, Classification::Purple, false,
        {boolSetting("block-input", "Block Manual Input", true)}, {"replay", "tas", "playback"}));
}

} // namespace pulse
