#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Speedhack (expansion spec section 15). Time scaling changes
// simulation pace and is always Orange (latches assisted isolation).
void registerCatalogSpeedhack(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    const std::vector<std::string> kSpeedPresets = {
        "0.10x", "0.25x", "0.50x", "0.65x", "0.75x", "0.80x", "0.90x",
        "0.95x", "1.00x", "1.10x", "1.25x", "1.50x", "2.00x"};

    add(module("speedhack.speedhack", "Speedhack", "Scale overall simulation speed with a preset or exact multiplier. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("multiplier", "Multiplier", 1.0, 0.01, 10.0, 0.01, "x"),
         choiceSetting("preset", "Preset", kSpeedPresets, "1.00x")},
        {"speedhack", "time", "speed", "assisted"}));

    add(module("speedhack.classic-speed-mode", "Classic Speed Mode", "Use the classic time-scaling path for compatibility with mechanics that depend on it. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {choiceSetting("mode", "Mode", {"Classic", "Modern", "Exact"}, "Classic"), boolSetting("sync-audio", "Sync Audio", true)},
        {"speedhack", "classic", "mode", "assisted"}));

    add(module("speedhack.exact-speed-input", "Exact Speed Input", "Enter an exact speed multiplier between 0.01x and 10x. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("value", "Exact Speed", 1.0, 0.01, 10.0, 0.01, "x"),
         choiceSetting("precision", "Precision", {"0.01x", "0.001x", "0.0001x"}, "0.01x")},
        {"speedhack", "exact", "input", "assisted"}));

    add(module("speedhack.speed-slider", "Speed Slider", "Adjust speed with a bounded slider over the supported range. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("min", "Slider Minimum", 0.01, 0.01, 1.0, 0.01, "x"),
         floatSetting("max", "Slider Maximum", 2.0, 1.0, 10.0, 0.01, "x"),
         floatSetting("value", "Slider Value", 1.0, 0.01, 10.0, 0.01, "x")},
        {"speedhack", "slider", "range", "assisted"}));

    add(module("speedhack.speed-presets", "Speed Presets", "Pick from the default speed preset list. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {choiceSetting("preset", "Preset", kSpeedPresets, "1.00x"), boolSetting("remember-last", "Remember Last Preset", true)},
        {"speedhack", "preset", "list", "assisted"}));

    add(module("speedhack.speed-increment-keybind", "Speed Increment Keybind", "Increase speed by a fixed step from a bound key. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("step", "Increment", 0.05, 0.01, 1.0, 0.01, "x"), choiceSetting("modifier", "Modifier", {"None", "Shift", "Ctrl", "Alt"}, "None")},
        {"speedhack", "keybind", "increment", "assisted"}));

    add(module("speedhack.speed-decrement-keybind", "Speed Decrement Keybind", "Decrease speed by a fixed step from a bound key. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("step", "Decrement", 0.05, 0.01, 1.0, 0.01, "x"), choiceSetting("modifier", "Modifier", {"None", "Shift", "Ctrl", "Alt"}, "None")},
        {"speedhack", "keybind", "decrement", "assisted"}));

    add(module("speedhack.restore-normal-speed", "Restore Normal Speed", "Return the multiplier to 1.00x on the selected triggers. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {choiceSetting("trigger", "Trigger", {"Hotkey", "On Death", "On Exit", "All"}, "All"), boolSetting("restore-on-pause", "Restore On Pause", true)},
        {"speedhack", "restore", "reset", "assisted"}));

    add(module("speedhack.hold-to-slow-down", "Hold to Slow Down", "Temporarily slow to a target multiplier while a key is held. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("target", "Target Speed", 0.25, 0.01, 1.0, 0.01, "x"), choiceSetting("key", "Hold Key", {"Shift", "Ctrl", "Alt", "Mouse4", "Mouse5"}, "Shift")},
        {"speedhack", "hold", "slow", "assisted"}));

    add(module("speedhack.hold-to-speed-up", "Hold to Speed Up", "Temporarily speed up to a target multiplier while a key is held. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("target", "Target Speed", 2.0, 1.0, 10.0, 0.05, "x"), choiceSetting("key", "Hold Key", {"Shift", "Ctrl", "Alt", "Mouse4", "Mouse5"}, "Shift")},
        {"speedhack", "hold", "speedup", "assisted"}));

    add(module("speedhack.temporary-slow-motion", "Temporary Slow Motion", "Slow the simulation for a short fixed window. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("target", "Target Speed", 0.5, 0.01, 1.0, 0.01, "x"), floatSetting("duration", "Duration", 1.0, 0.1, 10.0, 0.1, "s")},
        {"speedhack", "slow-motion", "temporary", "assisted"}));

    add(module("speedhack.smooth-speed-transitions", "Smooth Speed Transitions", "Interpolate between speed changes instead of jumping instantly. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("duration", "Transition Duration", 0.2, 0.01, 2.0, 0.01, "s"),
         choiceSetting("easing", "Easing", {"Linear", "Ease In", "Ease Out", "Ease In Out"}, "Ease In Out")},
        {"speedhack", "smooth", "transition", "assisted"}));

    add(module("speedhack.speed-by-percentage", "Speed by Percentage", "Apply a separate multiplier inside a percentage band of the level. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("start-percent", "Start", 0.0, 0.0, 100.0, 0.5, "%"), floatSetting("end-percent", "End", 50.0, 0.0, 100.0, 0.5, "%"),
         floatSetting("multiplier", "Band Speed", 0.5, 0.01, 10.0, 0.01, "x")},
        {"speedhack", "percentage", "band", "assisted"}));

    add(module("speedhack.speed-by-section", "Speed by Section", "Apply a separate multiplier for every level section of a fixed percentage length. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {intSetting("section-length", "Section Length", 10, 1, 100, 1, "%"), floatSetting("multiplier", "Section Speed", 0.75, 0.01, 10.0, 0.01, "x")},
        {"speedhack", "section", "speed", "assisted"}));

    add(module("speedhack.speed-by-gamemode", "Speed by Gamemode", "Apply a separate multiplier while in a chosen gamemode. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {choiceSetting("gamemode", "Gamemode", {"Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"}, "Wave"),
         floatSetting("multiplier", "Gamemode Speed", 0.75, 0.01, 10.0, 0.01, "x")},
        {"speedhack", "gamemode", "speed", "assisted"}));

    add(module("speedhack.speed-ramp", "Speed Ramp", "Ramp speed linearly from a start multiplier to an end multiplier over time. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("start-speed", "Start Speed", 0.25, 0.01, 10.0, 0.01, "x"), floatSetting("end-speed", "End Speed", 2.0, 0.01, 10.0, 0.01, "x"),
         floatSetting("duration", "Ramp Duration", 30.0, 0.5, 600.0, 0.5, "s")},
        {"speedhack", "ramp", "progression", "assisted"}));

    add(module("speedhack.automatic-practice-speed-progression", "Automatic Practice Speed Progression", "Raise practice speed after consecutive successes and lower it after consecutive failures. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("start-speed", "Start Speed", 0.70, 0.10, 1.0, 0.01, "x"), floatSetting("increment", "Step", 0.05, 0.01, 0.25, 0.01, "x"),
         intSetting("successes", "Successes To Speed Up", 3, 1, 20, 1), intSetting("failures", "Failures To Slow Down", 5, 1, 20, 1),
         floatSetting("max-speed", "Maximum Speed", 1.0, 0.10, 2.0, 0.01, "x")},
        {"speedhack", "practice", "auto", "progression", "assisted"}));

    add(module("speedhack.slow-motion-on-death", "Slow Motion on Death", "Briefly slow the simulation when the player dies. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("target", "Target Speed", 0.25, 0.01, 1.0, 0.01, "x"), floatSetting("duration", "Duration", 1.5, 0.1, 10.0, 0.1, "s")},
        {"speedhack", "death", "slow-motion", "assisted"}));

    add(module("speedhack.slow-motion-before-sections", "Slow Motion Before Selected Sections", "Slow the simulation for a short lead-in before section boundaries. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("target", "Target Speed", 0.5, 0.01, 1.0, 0.01, "x"), intSetting("lead-ticks", "Lead-In", 24, 1, 480, 1, "ticks"),
         intSetting("section-length", "Section Length", 10, 1, 100, 1, "%")},
        {"speedhack", "section", "slow-motion", "assisted"}));

    add(module("speedhack.practice-audio-speed", "Practice Audio Speed", "Control how practice audio follows the speedhack multiplier. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {choiceSetting("mode", "Mode", {"Follow Speed", "Fixed", "Mute On Slow"}, "Follow Speed")},
        {"speedhack", "practice", "audio", "assisted"}));

    add(module("speedhack.independent-music-speed", "Independent Music Speed", "Set the music rate separately from the simulation rate. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {floatSetting("music-speed", "Music Speed", 1.0, 0.01, 10.0, 0.01, "x"), boolSetting("follow-simulation", "Follow Simulation Speed", false)},
        {"speedhack", "audio", "music", "independent", "assisted"}));

    add(module("speedhack.preserve-audio-pitch", "Preserve Audio Pitch", "Time-stretch audio so pitch stays constant when speed changes. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {boolSetting("preserve", "Preserve Pitch", true), choiceSetting("quality", "Stretch Quality", {"Fast", "Balanced", "High"}, "Balanced")},
        {"speedhack", "audio", "pitch", "assisted"}));

    add(module("speedhack.simulation-freeze", "Simulation Freeze", "Freeze the gameplay simulation while rendering continues. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {choiceSetting("scope", "Scope", {"Whole Simulation", "Players Only", "Audio Continues"}, "Whole Simulation")},
        {"speedhack", "simulation", "freeze", "assisted"}));

    add(module("speedhack.frame-step", "Frame Step", "Advance a frozen simulation by a chosen number of rendered frames. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {intSetting("frames", "Frames", 1, 1, 120, 1, "frames"), choiceSetting("timing", "Timing", {"Render Frame", "Simulation Frame"}, "Render Frame")},
        {"speedhack", "simulation", "step", "frame", "assisted"}));

    add(module("speedhack.tick-step", "Tick Step", "Advance a frozen simulation by a chosen number of 240 Hz ticks. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {intSetting("ticks", "Ticks", 1, 1, 240, 1, "ticks")},
        {"speedhack", "simulation", "step", "tick", "assisted"}));

    add(module("speedhack.custom-step-amount", "Custom Step Amount", "Set the step amount used by frame/tick stepping. Latches Orange assistance.", Category::Speedhack, Classification::Orange, false,
        {intSetting("amount", "Step Amount", 10, 1, 1000, 1), choiceSetting("unit", "Unit", {"Ticks", "Frames", "Milliseconds"}, "Ticks")},
        {"speedhack", "simulation", "step", "custom", "assisted"}));
}

} // namespace pulse::catalog
