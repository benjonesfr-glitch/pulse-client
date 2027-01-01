#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Practice Cheats and Simulation (expansion spec section 14).
// Every entry latches the attempt as assisted (requiresIsolation is true).
// Death-blocking noclip aids and inspectors are YELLOW; modules that directly
// alter physics, collision, position or synthesized input are ORANGE.
//
// Merge note: the spec's "Noclip" item is the existing Core registration
// "practice.noclip" (CatalogCore.cpp) and is not duplicated here.
void registerCatalogPractice(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("practice.noclip-accuracy", "Noclip Accuracy", "Show the percentage of frames survived without a noclip collision; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {boolSetting("show-percent", "Show Percentage", true), boolSetting("hide-while-noclipping", "Hide While Colliding", false)},
        {"practice", "noclip", "accuracy", "assisted"}));

    add(module("practice.noclip-collision-counter", "Noclip Collision Counter", "Count collisions ignored while noclip is active; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {boolSetting("show-hud", "Show On HUD", true), intSetting("reset-threshold", "Auto Reset At", 0, 0, 100, 1, "hits")},
        {"practice", "noclip", "collisions", "counter", "assisted"}));

    add(module("practice.noclip-death-limit", "Noclip Death Limit", "End or disable noclip after a chosen number of ignored deaths; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {intSetting("limit", "Death Limit", 3, 1, 100, 1), choiceSetting("on-limit", "On Limit", {"Disable Noclip", "Restart", "Pause"}, "Disable Noclip")},
        {"practice", "noclip", "limit", "assisted"}));

    add(module("practice.noclip-accuracy-limit", "Noclip Accuracy Limit", "Stop noclip when accuracy drops below a floor; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {floatSetting("min-accuracy", "Minimum Accuracy", 50.0, 1.0, 100.0, 1.0, "%"), choiceSetting("on-limit", "On Limit", {"Disable Noclip", "Restart", "Pause"}, "Disable Noclip")},
        {"practice", "noclip", "accuracy", "limit", "assisted"}));

    add(module("practice.hold-to-noclip", "Hold to Noclip", "Enable noclip only while a chosen key is held; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("key", "Hold Key", {"Shift", "Ctrl", "Alt", "Mouse"}, "Shift")},
        {"practice", "noclip", "hold", "assisted"}));

    add(module("practice.toggle-noclip", "Toggle Noclip", "Toggle noclip on and off with a dedicated key; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("initial-state", "Initial State", {"Off", "On"}, "Off"), choiceSetting("key", "Toggle Key", {"N", "F1", "Mouse"}, "N")},
        {"practice", "noclip", "toggle", "assisted"}));

    add(module("practice.noclip-selected-sections", "Noclip Only for Selected Sections", "Restrict noclip to chosen percentage sections; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {floatSetting("from-percent", "From", 0.0, 0.0, 100.0, 0.5, "%"), floatSetting("to-percent", "To", 100.0, 0.0, 100.0, 0.5, "%")},
        {"practice", "noclip", "sections", "range", "assisted"}));

    add(module("practice.noclip-selected-players", "Noclip Only for Selected Players", "Apply noclip only to the chosen player(s); latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("players", "Players", {"Player 1", "Player 2", "Both"}, "Both")},
        {"practice", "noclip", "players", "dual", "assisted"}));

    add(module("practice.noclip-collision-highlight", "Noclip Collision Highlight", "Highlight hazards and solids that would have killed the player; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {intSetting("opacity", "Opacity", 70, 0, 100, 1, "%"), boolSetting("highlight-only-hazards", "Hazards Only", false)},
        {"practice", "noclip", "highlight", "assisted"}));

    add(module("practice.noclip-ground-collision-options", "Noclip Ground Collision Options", "Choose how ground and ceiling collisions behave while noclip is active; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("ground", "Ground Collision", {"Normal", "Ignore Ground", "Land on Ground", "Ghost Ground"}, "Normal"),
         boolSetting("keep-ceiling", "Keep Ceiling Collisions", true)},
        {"practice", "noclip", "ground", "collision", "assisted"}));

    add(module("practice.noclip-visual-feedback", "Noclip Visual Feedback", "Show a visual tint or outline on the player while noclip is active; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("style", "Style", {"Tint", "Outline", "Both"}, "Tint"), intSetting("opacity", "Opacity", 60, 0, 100, 1, "%")},
        {"practice", "noclip", "visual", "assisted"}));

    add(module("practice.noclip-audio-feedback", "Noclip Audio Feedback", "Play a short sound when a noclip collision is ignored; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("sound", "Sound", {"Click", "Beep", "None"}, "Beep"), floatSetting("volume", "Volume", 60.0, 0.0, 100.0, 1.0, "%")},
        {"practice", "noclip", "audio", "assisted"}));

    add(module("practice.noclip-practice-score", "Noclip Practice Score", "Score practice runs using attempts, time or both while noclip is available; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("scoring", "Scoring", {"Attempts", "Time", "Both"}, "Both")},
        {"practice", "noclip", "score", "assisted"}));

    add(module("practice.ignore-selected-hazards", "Ignore Selected Practice Hazards", "Ignore chosen hazard categories during practice runs; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("hazards", "Hazards", {"Spikes", "Saws", "Pits", "All"}, "All"), boolSetting("keep-solids", "Keep Solid Collisions", true)},
        {"practice", "hazards", "collision", "assisted"}));

    add(module("practice.collision-category-testing", "Collision Category Testing", "Exercise specific collision categories against player and objects; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("mode", "Category Scope", {"Player", "Objects", "Both"}, "Both"), boolSetting("show-categories", "Show Active Categories", true)},
        {"practice", "collision", "category", "test", "assisted"}));

    add(module("practice.invincible-practice-player", "Invincible Practice Player", "Keep the practice player alive through hazards for a fixed number of hits; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("lives", "Lives", {"Unlimited", "1", "3", "5"}, "Unlimited")},
        {"practice", "invincible", "player", "assisted"}));

    add(module("practice.infinite-jump-sandbox", "Infinite Jump Sandbox", "Allow repeated jumps in a sandboxed practice session; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("max-jumps", "Max Jumps", 10, 1, 99, 1), boolSetting("reset-on-ground", "Reset On Ground", true)},
        {"practice", "sandbox", "jump", "physics", "assisted"}));

    add(module("practice.jump-height-experiment", "Jump Height Experiment", "Scale jump impulse for practice experiments; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("multiplier", "Jump Height", 1.0, 0.5, 3.0, 0.05, "x")},
        {"practice", "sandbox", "jump", "physics", "assisted"}));

    add(module("practice.gravity-adjustment", "Gravity Adjustment", "Scale gravitational acceleration for practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("scale", "Gravity Scale", 1.0, 0.25, 4.0, 0.05, "x"), choiceSetting("direction", "Direction", {"Normal", "Inverted"}, "Normal")},
        {"practice", "physics", "gravity", "sandbox", "assisted"}));

    add(module("practice.gravity-inversion", "Gravity Inversion", "Invert player gravity and optionally allow manual flipping; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {boolSetting("flip-player", "Flip Player Immediately", true), boolSetting("allow-turning", "Allow Gravity Turning", false)},
        {"practice", "physics", "gravity", "invert", "assisted"}));

    add(module("practice.player-size-adjustment", "Player Size Adjustment", "Scale the player hitbox and visual size in practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("scale", "Player Scale", 1.0, 0.25, 2.0, 0.05, "x"), boolSetting("scale-hitbox", "Scale Hitbox", true)},
        {"practice", "physics", "player", "size", "assisted"}));

    add(module("practice.player-speed-adjustment", "Player Speed Adjustment", "Multiply player horizontal speed in practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("multiplier", "Speed Multiplier", 1.0, 0.25, 4.0, 0.05, "x")},
        {"practice", "physics", "player", "speed", "assisted"}));

    add(module("practice.gamemode-selector", "Gamemode Selector", "Force the player into a chosen gamemode for practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("mode", "Gamemode", {"Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"}, "Cube")},
        {"practice", "gamemode", "physics", "sandbox", "assisted"}));

    add(module("practice.force-mini", "Force Mini", "Force the mini state for the selected player(s); latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("state", "State", {"Force Mini", "Force Normal", "Leave"}, "Force Mini"), choiceSetting("players", "Players", {"Player 1", "Player 2", "Both"}, "Both")},
        {"practice", "player", "mini", "physics", "assisted"}));

    add(module("practice.force-dual", "Force Dual", "Force dual-player mode or collapse to single player in practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("state", "State", {"Force Dual", "Force Single", "Leave"}, "Force Dual")},
        {"practice", "dual", "player", "physics", "assisted"}));

    add(module("practice.force-gravity", "Force Gravity", "Force a fixed gravity direction for the player; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("direction", "Direction", {"Down", "Up", "Auto"}, "Down")},
        {"practice", "gravity", "physics", "assisted"}));

    add(module("practice.force-platformer-sandbox", "Force Platformer Sandbox", "Run the player in a platformer-style sandbox mode; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("mode", "Form", {"Cube", "Ship", "UFO", "Robot", "Spider", "Swing"}, "Cube")},
        {"practice", "platformer", "sandbox", "physics", "assisted"}));

    add(module("practice.ice-physics-sandbox", "Ice Physics Sandbox", "Apply low-friction ice-like physics in practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("friction", "Friction", 0.1, 0.0, 1.0, 0.05), floatSetting("slide-speed", "Slide Speed", 1.0, 0.0, 4.0, 0.05, "x")},
        {"practice", "ice", "physics", "sandbox", "assisted"}));

    add(module("practice.physics-reset", "Physics Reset", "Reset player physics state to the level defaults; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {boolSetting("clear-velocity", "Also Clear Velocity", true)},
        {"practice", "physics", "reset", "assisted"}));

    add(module("practice.velocity-inspector", "Velocity Inspector", "Inspect live player velocity components; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {boolSetting("show-total", "Show Total Speed", true), boolSetting("show-units-per-tick", "Show Units Per Tick", false)},
        {"practice", "inspector", "velocity", "assisted"}));

    add(module("practice.velocity-adjustment", "Velocity Adjustment", "Set or offset player velocity components for practice experiments; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("x-offset", "X Offset", 0, -100, 100, 1, "%"), intSetting("y-offset", "Y Offset", 0, -100, 100, 1, "%")},
        {"practice", "physics", "velocity", "sandbox", "assisted"}));

    add(module("practice.position-inspector", "Position Inspector", "Inspect live player coordinates and grid units; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {choiceSetting("units", "Units", {"Level Units", "Grid", "Both"}, "Level Units")},
        {"practice", "inspector", "position", "assisted"}));

    add(module("practice.position-adjustment", "Position Adjustment", "Nudge or set the player's position by exact offsets; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("x", "X Offset", 0, -10000, 10000, 1, "units"), intSetting("y", "Y Offset", 0, -10000, 10000, 1, "units")},
        {"practice", "physics", "position", "sandbox", "assisted"}));

    add(module("practice.practice-teleport", "Practice Teleport", "Teleport the practice player to a cursor, saved point or coordinate; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("target", "Target", {"Cursor", "Saved Point", "Coordinates"}, "Cursor")},
        {"practice", "teleport", "position", "assisted"}));

    add(module("practice.temporary-practice-spawn", "Temporary Practice Spawn", "Create a temporary spawn point for practice without altering the level; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("placement", "Placement", {"Cursor", "Player Position", "Last Death"}, "Player Position"), boolSetting("clear-on-flag", "Clear On Flag", true)},
        {"practice", "spawn", "practice", "assisted"}));

    add(module("practice.collision-size-experiment", "Collision Size Experiment", "Scale collision bounds for players or objects; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("multiplier", "Collision Multiplier", 1.0, 0.25, 4.0, 0.05, "x"), choiceSetting("target", "Target", {"Player", "Objects", "Both"}, "Player")},
        {"practice", "collision", "size", "physics", "assisted"}));

    add(module("practice.hitbox-multiplier", "Hitbox Multiplier", "Scale the debug hitbox display independently of real collision; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("multiplier", "Hitbox Multiplier", 1.0, 0.25, 4.0, 0.05, "x"), choiceSetting("target", "Target", {"Player", "Objects", "Both"}, "Player")},
        {"practice", "hitbox", "size", "debug", "assisted"}));

    add(module("practice.individual-player-control", "Individual Player Control", "Drive each dual player independently during practice; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("focus", "Controlled Player", {"Player 1", "Player 2", "Both"}, "Both"), choiceSetting("scheme", "Control Scheme", {"Default", "Swapped", "Split"}, "Default")},
        {"practice", "input", "dual", "player", "assisted"}));

    add(module("practice.dual-player-synchronization-test", "Dual Player Synchronization Test", "Compare two dual players' timing and optionally mirror inputs; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {boolSetting("mirror-inputs", "Mirror Inputs", false), intSetting("sync-tolerance", "Sync Tolerance", 12, 0, 240, 1, "ticks")},
        {"practice", "dual", "sync", "input", "assisted"}));

    add(module("practice.automatic-click-pattern-demo", "Automatic Click Pattern Demonstration", "Synthesize a repeatable click pattern for demonstration; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("pattern", "Pattern", {"Single", "Double", "Triple", "Alternating"}, "Single"), floatSetting("cps", "Clicks Per Second", 8.0, 1.0, 30.0, 0.5, "cps")},
        {"practice", "demo", "input", "pattern", "assisted"}));

    add(module("practice.hold-duration-demonstration", "Hold Duration Demonstration", "Synthesize a hold of an exact duration for demonstration; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("duration-ticks", "Hold Duration", 120, 1, 1200, 1, "ticks"), choiceSetting("target", "Target", {"Player 1", "Player 2", "Both"}, "Player 1")},
        {"practice", "demo", "input", "hold", "assisted"}));

    add(module("practice.automated-orb-demonstration", "Automated Orb Demonstration", "Demonstrate orb activation timing with a synthesized click; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("orb", "Orb", {"Yellow", "Pink", "Blue", "Green"}, "Yellow"), intSetting("delay-ticks", "Delay After Contact", 12, 0, 240, 1, "ticks")},
        {"practice", "demo", "input", "orb", "assisted"}));

    add(module("practice.practice-input-playback", "Practice Input Playback", "Play back recorded practice inputs at a chosen speed; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {floatSetting("speed", "Playback Speed", 1.0, 0.1, 2.0, 0.05, "x"), boolSetting("block-manual-input", "Block Manual Input", true)},
        {"practice", "input", "playback", "assisted"}));

    add(module("practice.random-seed-inspector", "Random Seed Inspector", "Show the RNG seed state used by the practice simulation; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {boolSetting("show-seed", "Show Current Seed", true), intSetting("history", "Seed History", 10, 1, 100, 1)},
        {"practice", "inspector", "seed", "rng", "assisted"}));

    add(module("practice.trigger-state-inspector", "Trigger State Inspector", "Inspect live level trigger states and activation conditions; latches Yellow assistance.", Category::Practice, Classification::Yellow, false,
        {intSetting("max-triggers", "Tracked Triggers", 50, 1, 500, 10), boolSetting("show-conditions", "Show Activation Conditions", true)},
        {"practice", "inspector", "trigger", "assisted"}));

    add(module("practice.freeze-simulation", "Freeze Simulation", "Halt the gameplay simulation on demand while keeping the renderer live; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("trigger", "Trigger", {"Hotkey", "On Death", "On Pause"}, "Hotkey")},
        {"practice", "simulation", "freeze", "assisted"}));

    add(module("practice.advance-one-tick", "Advance One Tick", "Advance the frozen simulation by exactly one step; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {choiceSetting("unit", "Unit", {"Tick", "Frame"}, "Tick"), boolSetting("apply-input", "Apply Buffered Input", true)},
        {"practice", "simulation", "step", "assisted"}));

    add(module("practice.advance-multiple-ticks", "Advance Multiple Ticks", "Advance the frozen simulation by a chosen number of ticks; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("ticks", "Ticks", 10, 1, 240, 1, "ticks")},
        {"practice", "simulation", "step", "assisted"}));

    add(module("practice.rewind-simulation", "Rewind Simulation", "Rewind simulation state by a chosen number of seconds; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("seconds", "Rewind Window", 5, 1, 30, 1, "s"), floatSetting("speed", "Rewind Speed", 1.0, 0.1, 4.0, 0.1, "x")},
        {"practice", "simulation", "rewind", "assisted"}));

    add(module("practice.save-simulation-state", "Save Simulation State", "Store a simulation snapshot in a numbered slot; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("slot", "Slot", 1, 1, 16, 1), choiceSetting("detail", "Snapshot Detail", {"Full", "Physics Only"}, "Full")},
        {"practice", "simulation", "snapshot", "save", "assisted"}));

    add(module("practice.load-simulation-state", "Load Simulation State", "Restore a simulation snapshot from a numbered slot; latches Orange assistance.", Category::Practice, Classification::Orange, false,
        {intSetting("slot", "Slot", 1, 1, 16, 1), choiceSetting("detail", "Restore Detail", {"Full", "Physics Only"}, "Full")},
        {"practice", "simulation", "snapshot", "load", "assisted"}));
}

} // namespace pulse::catalog
