#include "core/ModuleHierarchy.hpp"

#include <string_view>
#include <utility>
#include <vector>

namespace pulse {

namespace {

struct ChildEntry {
    std::string_view id;
    std::string_view parent;
    std::string_view label;
};

// Setting-like modules: each is rendered as a compact toggle row inside the
// named parent's settings popover. Ids stay registered and persist as before.
constexpr ChildEntry kChildren[] = {
    // ---- Speedhack ----
    {"speedhack.classic-speed-mode", "speedhack.speedhack", "Classic Mode"},
    {"speedhack.exact-speed-input", "speedhack.speedhack", "Exact Input"},
    {"speedhack.speed-slider", "speedhack.speedhack", "Speed Slider"},
    {"speedhack.speed-presets", "speedhack.speedhack", "Presets"},
    {"speedhack.speed-increment-keybind", "speedhack.speedhack", "Increase Key"},
    {"speedhack.speed-decrement-keybind", "speedhack.speedhack", "Decrease Key"},
    {"speedhack.restore-normal-speed", "speedhack.speedhack", "Reset Speed"},
    {"speedhack.hold-to-slow-down", "speedhack.speedhack", "Hold Slow"},
    {"speedhack.hold-to-speed-up", "speedhack.speedhack", "Hold Fast"},
    {"speedhack.temporary-slow-motion", "speedhack.speedhack", "Slow Motion"},
    {"speedhack.smooth-speed-transitions", "speedhack.speedhack", "Smooth Speed"},
    {"speedhack.speed-by-percentage", "speedhack.speedhack", "By Percentage"},
    {"speedhack.speed-by-section", "speedhack.speedhack", "By Section"},
    {"speedhack.speed-by-gamemode", "speedhack.speedhack", "By Gamemode"},
    {"speedhack.speed-ramp", "speedhack.speedhack", "Speed Ramp"},
    {"speedhack.automatic-practice-speed-progression", "speedhack.speedhack", "Practice Ramp"},
    {"speedhack.slow-motion-on-death", "speedhack.speedhack", "Slow on Death"},
    {"speedhack.slow-motion-before-sections", "speedhack.speedhack", "Slow Before Sections"},
    {"speedhack.practice-audio-speed", "speedhack.speedhack", "Audio Speed"},
    {"speedhack.independent-music-speed", "speedhack.speedhack", "Music Speed"},
    {"speedhack.preserve-audio-pitch", "speedhack.speedhack", "Preserve Pitch"},
    {"speedhack.simulation-freeze", "speedhack.speedhack", "Sim Freeze"},
    {"speedhack.frame-step", "speedhack.speedhack", "Frame Step"},
    {"speedhack.tick-step", "speedhack.speedhack", "Tick Step"},
    {"speedhack.custom-step-amount", "speedhack.speedhack", "Step Amount"},

    // ---- No-Clip Practice ----
    {"practice.noclip-accuracy", "practice.noclip", "Accuracy"},
    {"practice.noclip-collision-counter", "practice.noclip", "Collisions"},
    {"practice.noclip-death-limit", "practice.noclip", "Death Limit"},
    {"practice.noclip-accuracy-limit", "practice.noclip", "Accuracy Limit"},
    {"practice.hold-to-noclip", "practice.noclip", "Hold to Noclip"},
    {"practice.toggle-noclip", "practice.noclip", "Toggle Noclip"},
    {"practice.noclip-selected-sections", "practice.noclip", "Selected Sections"},
    {"practice.noclip-selected-players", "practice.noclip", "Selected Players"},
    {"practice.noclip-collision-highlight", "practice.noclip", "Collision Highlight"},
    {"practice.noclip-ground-collision-options", "practice.noclip", "Ground Options"},
    {"practice.noclip-visual-feedback", "practice.noclip", "Visual Feedback"},
    {"practice.noclip-audio-feedback", "practice.noclip", "Audio Feedback"},
    {"practice.noclip-practice-score", "practice.noclip", "Practice Score"},

    // ---- Show Hitboxes ----
    {"hitbox.on-death", "hitbox.master", "On Death"},
    {"hitbox.while-paused", "hitbox.master", "While Paused"},
    {"hitbox.during-practice", "hitbox.master", "During Practice"},
    {"hitbox.player", "hitbox.master", "Player Hitboxes"},
    {"hitbox.objects", "hitbox.master", "Object Hitboxes"},
    {"hitbox.inner", "hitbox.master", "Inner Hitbox"},
    {"hitbox.outer", "hitbox.master", "Outer Hitbox"},
    {"hitbox.rotated", "hitbox.master", "Rotated Hitboxes"},
    {"hitbox.spikes", "hitbox.master", "Spike Hitboxes"},
    {"hitbox.saws", "hitbox.master", "Saw Hitboxes"},
    {"hitbox.blocks", "hitbox.master", "Block Hitboxes"},
    {"hitbox.slopes", "hitbox.master", "Slope Hitboxes"},
    {"hitbox.hazards", "hitbox.master", "Hazard Hitboxes"},
    {"hitbox.orb-activation", "hitbox.master", "Orb Activation"},
    {"hitbox.portal-activation", "hitbox.master", "Portal Activation"},
    {"hitbox.pad-activation", "hitbox.master", "Pad Activation"},
    {"hitbox.trigger-activation", "hitbox.master", "Trigger Activation"},
    {"hitbox.invisible-collision", "hitbox.master", "Invisible Collision"},
    {"hitbox.trail", "hitbox.master", "Hitbox Trail"},
    {"hitbox.trail-length", "hitbox.master", "Trail Length"},
    {"hitbox.trail-fade", "hitbox.master", "Trail Fade"},
    {"hitbox.previous-frame", "hitbox.master", "Previous Frame"},
    {"hitbox.collision-point", "hitbox.master", "Collision Point"},
    {"hitbox.collision-normal", "hitbox.master", "Collision Normal"},
    {"hitbox.near-misses", "hitbox.master", "Near Misses"},
    {"hitbox.collision-distance", "hitbox.master", "Collision Distance"},
    {"hitbox.player-center", "hitbox.master", "Player Center"},
    {"hitbox.object-centers", "hitbox.master", "Object Centers"},
    {"hitbox.fill", "hitbox.master", "Hitbox Fill"},
    {"hitbox.thickness", "hitbox.master", "Thickness"},
    {"hitbox.opacity", "hitbox.master", "Opacity"},
    {"hitbox.color-editor", "hitbox.master", "Color Editor"},
    {"hitbox.render-distance", "hitbox.master", "Render Distance"},
    {"hitbox.only-relevant", "hitbox.master", "Only Relevant"},

    // ---- Labels ----
    {"label.custom-text", "labels.hud", "Custom Text"},
    {"label.custom-formatting", "labels.hud", "Custom Formatting"},
    {"label.graphical-editor", "labels.hud", "Label Editor"},

    // ---- Frame Correction ----
    {"correction.reference-matching", "correction.frame-correction", "Reference Matching"},
    {"correction.automatic-replay-alignment", "correction.frame-correction", "Auto Alignment"},
    {"correction.manual-alignment", "correction.frame-correction", "Manual Alignment"},
    {"correction.early-input-correction", "correction.frame-correction", "Early Input"},
    {"correction.late-input-correction", "correction.frame-correction", "Late Input"},
    {"correction.press-correction", "correction.frame-correction", "Press Correction"},
    {"correction.release-correction", "correction.frame-correction", "Release Correction"},
    {"correction.independent-hold-correction", "correction.frame-correction", "Hold Correction"},
    {"correction.correction-strength", "correction.frame-correction", "Strength"},
    {"correction.correction-tolerance", "correction.frame-correction", "Tolerance"},
    {"correction.correction-history", "correction.frame-correction", "History"},
    {"correction.correction-preview", "correction.frame-correction", "Preview"},
    {"correction.corrected-replay-comparison", "correction.frame-correction", "Compare Corrected"},
    {"correction.timing-error-display", "correction.frame-correction", "Timing Error"},
    {"correction.corrected-input-counter", "correction.frame-correction", "Corrected Count"},
    {"correction.original-input-ghost", "correction.frame-correction", "Original Ghost"},
    {"correction.corrected-input-ghost", "correction.frame-correction", "Corrected Ghost"},
    {"correction.replay-input-snapping", "correction.frame-correction", "Input Snapping"},
    {"correction.section-specific-correction", "correction.frame-correction", "Per Section"},
    {"correction.gamemode-specific-correction", "correction.frame-correction", "Per Gamemode"},
    {"correction.player-specific-correction", "correction.frame-correction", "Per Player"},
    {"correction.timing-distribution", "correction.frame-correction", "Timing Distribution"},
    {"correction.timing-accuracy-rating", "correction.frame-correction", "Accuracy Rating"},
};

struct RenameEntry {
    std::string_view id;
    std::string_view label;
};

// Concise, human module names (spec section 9). Applied to every module.
constexpr RenameEntry kRenames[] = {
    {"universal.adjustable-transition-speed", "Transition Speed"},
    {"universal.custom-background", "Menu Background"},
    {"universal.custom-menu-colors", "Menu Colors"},
    {"universal.compact-level-lists", "Compact Lists"},
    {"universal.transparent-lists", "Transparent Lists"},
    {"universal.cursor-lock", "Cursor Lock"},
    {"universal.cursor-visibility", "Show Cursor"},
    {"universal.window-title-customization", "Window Title"},
    {"universal.keep-screen-awake", "Keep Awake"},
    {"universal.background-audio", "Menu Audio"},
    {"universal.background-fps-limit", "Background FPS"},
    {"universal.minimize-on-focus-loss", "Minimize Unfocused"},
    {"universal.pause-on-focus-loss", "Pause Unfocused"},
    {"universal.resume-confirmation", "Resume Prompt"},
    {"universal.quick-editor-access", "Quick Editor"},
    {"universal.window-title-customization", "Window Title"},
    {"universal.texture-pack-manager", "Texture Packs"},
    {"universal.custom-loading-screen", "Loading Screen"},
    {"universal.screenshot-manager", "Screenshots"},
    {"universal.resource-preloading", "Resource Preload"},
    {"universal.local-save-backup", "Save Backup"},
    {"universal.borderless-window", "Borderless Window"},
    {"universal.no-music-fade", "No Music Fade"},
    {"universal.no-menu-transition", "No Menu Fade"},
    {"universal.instant-transitions", "Instant Transitions"},
    {"universal.custom-menu-music", "Menu Music"},
    {"universal.custom-cursor", "Custom Cursor"},
    {"universal.quick-saved-levels", "Quick Saved"},
    {"universal.favorite-levels", "Favorite Levels"},
    {"universal.recent-levels", "Recent Levels"},
    {"universal.local-level-history", "Level History"},
    {"universal.level-bookmarks", "Bookmarks"},
    {"universal.level-notes", "Level Notes"},
    {"universal.copy-level-id", "Copy Level ID"},
    {"universal.copy-level-name", "Copy Level Name"},
    {"universal.copy-creator-name", "Copy Creator"},
    {"universal.copy-song-information", "Copy Song Info"},
    {"universal.quick-settings", "Quick Settings"},

    {"exact-speed-input", "Exact Input"},
    {"display.background-fps", "Background FPS"},
    {"display.overlay-fps", "Overlay FPS"},
    {"display.fps-unlock", "Unlock FPS"},
    {"display.vsync", "VSync"},
    {"display.fps-counter", "FPS Counter"},
    {"display.memory-readout", "Memory Readout"},
    {"display.memory-trim", "Trim Memory"},
    {"display.profiler-overlay", "Profiler"},
    {"display.tps-readout", "TPS Readout"},
    {"display.shader-quality", "Shader Quality"},
    {"display.texture-filter", "Texture Filter"},
    {"display.antialiasing", "Anti-Aliasing"},
    {"display.cursor-auto-hide", "Auto-Hide Cursor"},
    {"display.refresh-rate", "Refresh Rate"},
    {"display.window-scale", "Window Scale"},
    {"display.render-scale", "Render Scale"},
    {"display.window-mode", "Window Mode"},
    {"display.resolution", "Resolution"},
    {"display.low-detail", "Low Detail"},
    {"display.particle-limit", "Particle Limit"},
    {"display.ultrawide", "Ultrawide"},
    {"display.gpu-preference", "GPU Preference"},

    {"cosmetic.background", "Background"},
    {"cosmetic.background-color", "Ground Colors"},
    {"cosmetic.player-scale", "Player Scale"},
    {"cosmetic.player-opacity", "Player Opacity"},
    {"cosmetic.player-outline", "Player Outline"},
    {"cosmetic.player-glow", "Player Glow"},
    {"cosmetic.trail-changer", "Trail Changer"},
    {"cosmetic.wave-trail", "Wave Trail"},
    {"cosmetic.vehicle-trails", "Vehicle Trails"},
    {"cosmetic.death-effect", "Death Effect"},
    {"cosmetic.color-cycling", "Rainbow Icons"},
    {"cosmetic.screen-tint", "Screen Tint"},
    {"cosmetic.progress-bar", "Progress Bar"},
    {"cosmetic.texture-pack", "Texture Pack"},

    {"practice.noclip", "No-Clip"},
    {"practice.death-markers", "Death Markers"},
    {"practice.ignore-selected-hazards", "Ignore Hazards"},
    {"practice.collision-category-testing", "Collision Testing"},
    {"practice.invincible-practice-player", "Invincible Player"},
    {"practice.infinite-jump-sandbox", "Infinite Jump"},
    {"practice.jump-height-experiment", "Jump Height"},
    {"practice.gravity-adjustment", "Gravity"},
    {"practice.gravity-inversion", "Gravity Inversion"},
    {"practice.player-size-adjustment", "Player Size"},
    {"practice.player-speed-adjustment", "Player Speed"},
    {"practice.gamemode-selector", "Gamemode"},
    {"practice.force-mini", "Force Mini"},
    {"practice.force-dual", "Force Dual"},
    {"practice.force-gravity", "Force Gravity"},
    {"practice.force-platformer-sandbox", "Platformer Sandbox"},
    {"practice.ice-physics-sandbox", "Ice Physics"},
    {"practice.physics-reset", "Reset Physics"},
    {"practice.velocity-inspector", "Velocity Inspector"},
    {"practice.velocity-adjustment", "Velocity Adjust"},
    {"practice.position-inspector", "Position Inspector"},
    {"practice.position-adjustment", "Position Adjust"},
    {"practice.practice-teleport", "Practice Teleport"},
    {"practice.temporary-practice-spawn", "Temp Spawn"},
    {"practice.collision-size-experiment", "Collision Size"},
    {"practice.hitbox-multiplier", "Hitbox Multiplier"},
    {"practice.individual-player-control", "Player Control"},
    {"practice.dual-player-synchronization-test", "Dual Sync Test"},
    {"practice.automatic-click-pattern-demo", "Click Demo"},
    {"practice.hold-duration-demonstration", "Hold Demo"},
    {"practice.automated-orb-demonstration", "Orb Demo"},
    {"practice.practice-input-playback", "Input Playback"},
    {"practice.random-seed-inspector", "Seed Inspector"},
    {"practice.trigger-state-inspector", "Trigger Inspector"},
    {"practice.freeze-simulation", "Freeze Simulation"},
    {"practice.advance-one-tick", "Advance 1 Tick"},
    {"practice.advance-multiple-ticks", "Advance N Ticks"},
    {"practice.rewind-simulation", "Rewind"},
    {"practice.save-simulation-state", "Save State"},
    {"practice.load-simulation-state", "Load State"},

    {"hitboxes.player", "Player Hitbox"},
    {"hitboxes.objects", "Object Hitboxes"},
    {"hitbox.master", "Show Hitboxes"},

    {"labels.hud", "HUD Overlay"},

    {"correction.frame-correction", "Frame Correction"},

    {"replay.auto-record", "Auto Record"},
    {"replay.playback", "Replay Playback"},
    {"replay.record", "Record"},
    {"replay.restart-playback", "Restart Playback"},
    {"replay.save", "Save Recording"},
    {"replay.duplicate", "Duplicate"},
    {"replay.library", "Library"},
    {"replay.frame-step", "Frame Step"},
    {"replay.start-position", "Start Position"},
    {"replay.end-position", "End Position"},
    {"replay.comparison", "Compare"},
    {"replay.multiple-ghosts", "Multi Ghost"},
    {"replay.dual-recording", "Dual Record"},
    {"replay.platformer-recording", "Platformer Record"},
    {"replay.desync-detection", "Desync Detect"},
    {"replay.state-verification", "State Verify"},
    {"replay.compatibility", "Compatibility"},
    {"replay.version-history", "Version History"},
    {"replay.open-folder", "Open Folder"},
    {"replay.to-video", "To Video"},
    {"replay.event-count", "Event Count"},

    {"macro.full-timeline", "Full Timeline"},
    {"macro.tick-ruler", "Tick Ruler"},
    {"macro.frame-ruler", "Frame Ruler"},
    {"macro.percentage-ruler", "Percent Ruler"},
    {"macro.time-ruler", "Time Ruler"},
    {"macro.player-one-track", "P1 Track"},
    {"macro.player-two-track", "P2 Track"},
    {"macro.input-blocks", "Input Blocks"},
    {"macro.hold-duration-blocks", "Hold Blocks"},
    {"macro.press-markers", "Press Markers"},
    {"macro.release-markers", "Release Markers"},
    {"macro.playback-cursor", "Playback Cursor"},
    {"macro.exact-timestamp", "Exact Timestamp"},
    {"macro.insert-ticks", "Insert Ticks"},
    {"macro.remove-ticks", "Remove Ticks"},
    {"macro.adjust-hold", "Adjust Hold"},
    {"macro.adjust-release", "Adjust Release"},
    {"macro.swap-players", "Swap Players"},
    {"macro.event-colors", "Event Colors"},
    {"macro.original-comparison", "Compare Original"},
    {"macro.section-simulation", "Section Sim"},
    {"macro.input-snapping", "Input Snapping"},
};

struct ValueKeyEntry {
    std::string_view id;
    std::string_view key;
};

constexpr ValueKeyEntry kValueKeys[] = {
    {"speedhack.speedhack", "multiplier"},
    {"display.fps-unlock", "target-fps"},
    {"display.ui-scale", "scale"},
};

} // namespace

void applyModuleHierarchy(ModuleManager& modules) {
    for (const RenameEntry& entry : kRenames) {
        if (ModuleState* state = modules.find(entry.id)) state->def.name = std::string(entry.label);
    }
    for (const ChildEntry& entry : kChildren) {
        if (ModuleState* state = modules.find(entry.id)) {
            state->def.parentId = std::string(entry.parent);
            if (!entry.label.empty()) state->def.name = std::string(entry.label);
        }
    }
    for (const ValueKeyEntry& entry : kValueKeys) {
        if (ModuleState* state = modules.find(entry.id)) state->def.valueKey = std::string(entry.key);
    }
    // A parent id pointing at a missing module would hide the row entirely;
    // fail safe by promoting the orphan back to top level.
    for (const std::string& id : modules.order()) {
        ModuleState* state = modules.find(id);
        if (state && !state->def.parentId.empty() && !modules.has(state->def.parentId)) {
            state->def.parentId.clear();
        }
    }
}

} // namespace pulse
