#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Gameplay and Level (expansion spec section 13). Retry, pause,
// timing and display helpers are Green; position/checkpoint/section practice
// tools are Yellow because they assist an attempt and latch isolation.
void registerCatalogGameplay(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("gameplay.auto-retry", "Auto Retry", "Restart the level automatically after a configurable delay when an attempt ends.", Category::Gameplay, Classification::Green, false,
        {floatSetting("delay", "Retry Delay", 0.35, 0.0, 2.0, 0.05, "s")},
        {"gameplay", "retry", "death", "auto"}));

    add(module("gameplay.instant-retry", "Instant Retry", "Restart immediately on death without waiting for the death animation.", Category::Gameplay, Classification::Green, false,
        {boolSetting("on-key", "Also Bind A Dedicated Key", false)},
        {"gameplay", "retry", "death", "instant"}));

    add(module("gameplay.auto-practice", "Auto Practice", "Enter practice mode automatically at the selected trigger.", Category::Gameplay, Classification::Yellow, false,
        {choiceSetting("when", "Enter Practice", {"On Death", "On Restart", "On Level Start"}, "On Death")},
        {"gameplay", "practice", "auto", "assisted"}));

    add(module("gameplay.quick-restart", "Quick Restart", "Restart the current attempt from a single key press without confirmation.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("key", "Restart Key", {"R", "Space", "Custom"}, "R")},
        {"gameplay", "restart", "quick", "hotkey"}));

    add(module("gameplay.quick-exit", "Quick Exit", "Leave the current level immediately from gameplay or pause.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("key", "Exit Key", {"Q", "Escape", "Custom"}, "Q")},
        {"gameplay", "exit", "quick", "hotkey"}));

    add(module("gameplay.quick-pause", "Quick Pause", "Toggle pause with a dedicated key while playing.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("key", "Pause Key", {"P", "Escape", "Custom"}, "P")},
        {"gameplay", "pause", "quick", "hotkey"}));

    add(module("gameplay.restart-confirmation", "Restart Confirmation", "Ask before restarting a run that has made progress.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("when", "Prompt When", {"Always", "In Progress Only", "After Progress"}, "After Progress"),
         floatSetting("threshold", "Progress Threshold", 5.0, 0.0, 100.0, 1.0, "%")},
        {"gameplay", "restart", "confirmation", "safety"}));

    add(module("gameplay.exit-confirmation", "Exit Confirmation", "Ask before leaving a level in progress.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("when", "Prompt When", {"Always", "After Progress", "In Practice Only"}, "After Progress")},
        {"gameplay", "exit", "confirmation", "safety"}));

    add(module("gameplay.practice-confirmation", "Practice Confirmation", "Ask before switching between normal and practice mode.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("when", "Prompt When", {"Entering Practice", "Leaving Practice", "Both"}, "Both")},
        {"gameplay", "practice", "confirmation"}));

    add(module("gameplay.normal-mode-confirmation", "Normal Mode Confirmation", "Ask before entering or leaving normal mode.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("when", "Prompt When", {"Entering Normal", "Leaving Normal", "Both"}, "Both")},
        {"gameplay", "normal", "confirmation"}));

    add(module("gameplay.configurable-respawn-time", "Configurable Respawn Time", "Set how long the respawn delay lasts after a death.", Category::Gameplay, Classification::Green, false,
        {floatSetting("respawn-time", "Respawn Time", 0.35, 0.0, 2.0, 0.05, "s")},
        {"gameplay", "respawn", "delay", "timer"}));

    add(module("gameplay.reset-attempt-counter-display", "Reset Attempt Counter Display", "Show the attempt counter as reset or hidden while keeping the true count tracked.", Category::Gameplay, Classification::Green, false,
        {intSetting("display-offset", "Display Offset", 0, -999, 999, 1), boolSetting("hide-when-zero", "Hide When Zero", false)},
        {"gameplay", "attempts", "display", "counter"}));

    add(module("gameplay.accurate-percentage-display", "Accurate Percentage Display", "Show level progress with more decimal places than the default readout.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("precision", "Precision", {"0.01%", "0.1%", "1%"}, "0.01%")},
        {"gameplay", "percentage", "display", "hud"}));

    add(module("gameplay.practice-percentage", "Practice Percentage", "Display practice-mode progress alongside the normal progress readout.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("mode", "Mode", {"Best", "Current", "Both"}, "Current"), boolSetting("show-bar", "Show Practice Bar", true)},
        {"gameplay", "practice", "percentage", "hud"}));

    add(module("gameplay.best-run-display", "Best Run Display", "Show best-run percentage and time for the current level.", Category::Gameplay, Classification::Green, false,
        {boolSetting("show-percentage", "Show Percentage", true), boolSetting("show-time", "Show Time", false)},
        {"gameplay", "best", "display", "hud", "run"}));

    add(module("gameplay.practice-music-sync", "Practice Music Sync", "Synchronise the level audio to the checkpoint being played from.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("mode", "Sync Mode", {"From Checkpoint", "From Start", "Smart Sync"}, "Smart Sync"),
         floatSetting("offset", "Audio Offset", 0.0, -500.0, 500.0, 5.0, "ms")},
        {"gameplay", "practice", "music", "sync", "audio"}));

    add(module("gameplay.practice-coin-visualization", "Practice Coin Visualization", "Show which secret coins are reachable from the current practice checkpoint.", Category::Gameplay, Classification::Green, false,
        {boolSetting("show-collected", "Show Collected", true), boolSetting("show-remaining", "Show Remaining", true)},
        {"gameplay", "practice", "coins", "visual"}));

    add(module("gameplay.practice-checkpoint-history", "Practice Checkpoint History", "Keep a browsable history of placed practice checkpoints for the current attempt.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("max-checkpoints", "History Size", 10, 1, 100, 1)},
        {"gameplay", "practice", "checkpoint", "history", "assisted"}));

    add(module("gameplay.replay-last-checkpoint", "Replay Last Checkpoint", "Restore the most recent practice checkpoint on demand.", Category::Gameplay, Classification::Yellow, false,
        {choiceSetting("binding", "Trigger", {"Hotkey", "Auto on Death", "Both"}, "Hotkey")},
        {"gameplay", "practice", "checkpoint", "restore", "assisted"}));

    add(module("gameplay.checkpoint-bookmarks", "Checkpoint Bookmarks", "Bookmark practice checkpoints and jump back to them later in the attempt.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("slots", "Bookmark Slots", 5, 1, 20, 1), choiceSetting("restore", "Restore Mode", {"Position + State", "Position Only"}, "Position + State")},
        {"gameplay", "practice", "checkpoint", "bookmark", "assisted"}));

    add(module("gameplay.custom-checkpoint-interval", "Custom Checkpoint Interval", "Place automatic practice checkpoints at a custom tick interval.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("interval-ticks", "Interval", 60, 1, 240, 1, "ticks")},
        {"gameplay", "practice", "checkpoint", "interval", "assisted"}));

    add(module("gameplay.level-timer", "Level Timer", "Track elapsed time for the current level attempt.", Category::Gameplay, Classification::Green, false,
        {boolSetting("show-milliseconds", "Show Milliseconds", false), boolSetting("reset-on-practice", "Reset On Practice Restart", true)},
        {"gameplay", "timer", "level", "hud"}));

    add(module("gameplay.attempt-timer", "Attempt Timer", "Show how long the current attempt has been running.", Category::Gameplay, Classification::Green, false,
        {boolSetting("show-best", "Show Best Attempt Time", true)},
        {"gameplay", "timer", "attempt", "hud"}));

    add(module("gameplay.session-timer", "Session Timer", "Track total gameplay time across the current session.", Category::Gameplay, Classification::Green, false,
        {boolSetting("pause-in-menus", "Pause In Menus", true)},
        {"gameplay", "timer", "session", "hud"}));

    add(module("gameplay.auto-pause", "Auto Pause", "Pause gameplay automatically when the selected trigger fires.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("trigger", "Trigger", {"On Focus Loss", "On Death", "After Attempts"}, "On Focus Loss")},
        {"gameplay", "pause", "auto"}));

    add(module("gameplay.auto-pause-at-percentage", "Auto Pause at Percentage", "Pause the attempt automatically once a chosen progress percentage is reached.", Category::Gameplay, Classification::Green, false,
        {floatSetting("percent", "Percentage", 50.0, 0.0, 100.0, 0.5, "%"), boolSetting("once-per-attempt", "Once Per Attempt", true)},
        {"gameplay", "pause", "percentage", "auto"}));

    add(module("gameplay.auto-restart-at-percentage", "Auto Restart at Percentage", "Automatically restart an attempt when it fails before a chosen percentage.", Category::Gameplay, Classification::Green, false,
        {floatSetting("percent", "Percentage", 25.0, 0.0, 100.0, 0.5, "%"), choiceSetting("mode", "Action", {"Restart", "Pause"}, "Restart")},
        {"gameplay", "restart", "percentage", "auto"}));

    add(module("gameplay.level-section-loop", "Level Section Loop", "Loop a chosen percentage section of the level for focused practice.", Category::Gameplay, Classification::Yellow, false,
        {floatSetting("start-percent", "Start", 0.0, 0.0, 100.0, 0.5, "%"), floatSetting("end-percent", "End", 100.0, 0.0, 100.0, 0.5, "%"),
         intSetting("repeats", "Repeats", 5, 1, 100, 1)},
        {"gameplay", "practice", "section", "loop", "assisted"}));

    add(module("gameplay.percentage-range-practice", "Percentage Range Practice", "Start practice runs from a chosen percentage range.", Category::Gameplay, Classification::Yellow, false,
        {floatSetting("start-percent", "Start", 0.0, 0.0, 100.0, 0.5, "%"), floatSetting("end-percent", "End", 100.0, 0.0, 100.0, 0.5, "%")},
        {"gameplay", "practice", "range", "assisted"}));

    add(module("gameplay.random-section-practice", "Random Section Practice", "Pick a random level section of a configurable length for practice.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("section-length", "Section Length", 10, 1, 50, 1, "%"), intSetting("seed", "Seed", 0, 0, 99999, 1)},
        {"gameplay", "practice", "random", "section", "assisted"}));

    add(module("gameplay.run-from-percentage", "Run From Percentage", "Begin a run from a chosen percentage using a start position or practice checkpoint.", Category::Gameplay, Classification::Yellow, false,
        {floatSetting("percent", "Percentage", 0.0, 0.0, 100.0, 0.5, "%"), choiceSetting("mode", "Method", {"StartPos", "Practice", "Both"}, "Practice")},
        {"gameplay", "practice", "percentage", "start", "assisted"}));

    add(module("gameplay.personal-best-markers", "Personal Best Markers", "Mark the furthest percentage reached in personal best runs.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("opacity", "Opacity", 70, 0, 100, 1, "%"), boolSetting("show-percent", "Show Percentage Label", true)},
        {"gameplay", "personal-best", "markers", "assisted"}));

    add(module("gameplay.personal-best-ghost", "Personal Best Ghost", "Draw a translucent ghost of the personal best run alongside the current attempt.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("opacity", "Opacity", 60, 0, 100, 1, "%"), choiceSetting("interpolation", "Interpolation", {"Linear", "Smooth"}, "Smooth")},
        {"gameplay", "personal-best", "ghost", "assisted"}));

    add(module("gameplay.previous-attempt-ghost", "Previous Attempt Ghost", "Draw a ghost of the previous attempt for comparison.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("opacity", "Opacity", 50, 0, 100, 1, "%"), boolSetting("show-inputs", "Show Input Markers", false)},
        {"gameplay", "previous", "ghost", "assisted"}));

    add(module("gameplay.death-markers", "Death Markers", "Mark the positions of recent deaths in the current level.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("max-markers", "Maximum Markers", 50, 1, 200, 1), boolSetting("show-percent", "Show Percentage", true)},
        {"gameplay", "deaths", "markers", "assisted"}));

    add(module("gameplay.death-heatmap", "Death Heatmap", "Overlay a heatmap of death frequency across the level.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("buckets", "Buckets", 50, 10, 200, 5), intSetting("opacity", "Opacity", 60, 0, 100, 1, "%")},
        {"gameplay", "deaths", "heatmap", "assisted"}));

    add(module("gameplay.disable-death-animation", "Disable Death Animation", "Skip the death particle burst and explosion effect.", Category::Gameplay, Classification::Green, false,
        {boolSetting("keep-sound", "Keep Death Sound", true)},
        {"gameplay", "death", "animation", "visual"}));

    add(module("gameplay.freeze-on-death", "Freeze on Death", "Hold the frame at the moment of death for inspection before respawning.", Category::Gameplay, Classification::Yellow, false,
        {choiceSetting("duration", "Freeze Duration", {"Until Input", "0.5s", "1.0s", "2.0s"}, "Until Input")},
        {"gameplay", "death", "freeze", "inspect", "assisted"}));

    add(module("gameplay.death-screenshot", "Death Screenshot", "Capture a screenshot automatically at the death position.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("format", "Format", {"PNG", "JPEG"}, "PNG"), boolSetting("copy-path", "Copy Path To Clipboard", false)},
        {"gameplay", "death", "screenshot", "capture"}));

    add(module("gameplay.death-replay", "Death Replay", "Replay the final moments before a death for quick review.", Category::Gameplay, Classification::Yellow, false,
        {floatSetting("window", "Review Window", 3.0, 1.0, 15.0, 0.5, "s"), floatSetting("speed", "Playback Speed", 0.5, 0.1, 2.0, 0.05, "x")},
        {"gameplay", "death", "replay", "review", "assisted"}));

    add(module("gameplay.practice-completion-review", "Practice Completion Review", "Summarise a practice run's percentage and time when it ends.", Category::Gameplay, Classification::Yellow, false,
        {choiceSetting("detail", "Detail", {"Percent", "Time", "Both"}, "Both"), boolSetting("show-graph", "Show Progress Graph", false)},
        {"gameplay", "practice", "review", "summary", "assisted"}));

    add(module("gameplay.custom-practice-goals", "Custom Practice Goals", "Set target percentage and attempt goals for a practice session.", Category::Gameplay, Classification::Yellow, false,
        {floatSetting("target-percent", "Target Percentage", 100.0, 0.0, 100.0, 1.0, "%"), intSetting("target-attempts", "Target Attempts", 10, 1, 1000, 1)},
        {"gameplay", "practice", "goals", "assisted"}));

    add(module("gameplay.platformer-timer", "Platformer Timer", "Track timers for platformer-mode levels and checkpoints.", Category::Gameplay, Classification::Green, false,
        {choiceSetting("precision", "Precision", {"ms", "ticks", "both"}, "ms")},
        {"gameplay", "platformer", "timer", "hud"}));

    add(module("gameplay.platformer-checkpoint-manager", "Platformer Checkpoint Manager", "Place, list and restore checkpoints in platformer levels.", Category::Gameplay, Classification::Yellow, false,
        {intSetting("max-checkpoints", "Maximum Checkpoints", 20, 1, 100, 1), choiceSetting("placement", "Placement", {"Auto", "Manual", "Both"}, "Both")},
        {"gameplay", "platformer", "checkpoint", "manager", "assisted"}));
}

} // namespace pulse::catalog
