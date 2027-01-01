#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: PULSE exclusives (expansion spec section 32, 32.1-32.20).
// Read-only analysis, inspection and capture features are Green because they
// never change simulation state. Practice-altering features (rewind, ghost
// race, branch restore, automatic speed adjustment) are Yellow: they are
// isolated to practice sessions and latch an attempt as practice-assisted.
void registerCatalogUtilities(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    // 32.1 PULSE REWIND
    add(module("pulse.rewind", "PULSE REWIND",
        "Hold a key to rewind an isolated practice session across a 5-30 second timeline, then release to resume from a compatible restored state. Practice-only state restoration; latching classification is Yellow.",
        Category::PulseClient, Classification::Yellow, false,
        {intSetting("window", "Rewind Window", 15, 5, 30, 1, "s", "How far back the rewind timeline reaches."),
         floatSetting("speed", "Rewind Speed", 1.0, 0.25, 4.0, 0.25, "x"),
         intSetting("snapshot-memory", "Snapshot Memory Limit", 512, 64, 4096, 64, "MB"),
         boolSetting("bookmarks", "Snapshot Bookmarks", true, "Let important snapshots be pinned inside the timeline."),
         boolSetting("death-rewind", "Death Rewind", true, "Allow rewinding immediately after a death."),
         boolSetting("auto-rewind-on-death", "Automatic Rewind On Death", false),
         boolSetting("visual-trail", "Visual Rewind Trail", true),
         boolSetting("restore-original", "Restore Original Attempt", true, "Return the attempt to its pre-rewind state when the session ends.")},
        {"pulse", "rewind", "practice", "timeline", "exclusive"}));

    // 32.2 PULSE LENS
    add(module("pulse.lens", "PULSE LENS",
        "Small movable magnification window with adjustable zoom, player or cursor following, frame freeze, previous-tick comparison, collision highlighting and adjustable opacity. Purely visual.",
        Category::PulseClient, Classification::Green, false,
        {floatSetting("zoom", "Zoom", 2.0, 1.0, 16.0, 0.25, "x"),
         boolSetting("follow-player", "Follow Player", true),
         boolSetting("follow-cursor", "Follow Cursor", false),
         boolSetting("freeze", "Freeze Image", false),
         boolSetting("compare-tick", "Compare Previous Tick", false),
         boolSetting("collision-highlight", "Collision Highlighting", false),
         floatSetting("opacity", "Opacity", 0.85, 0.10, 1.0, 0.05),
         choiceSetting("anchor", "Default Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Top Right")},
        {"pulse", "lens", "magnifier", "zoom", "exclusive"}));

    // 32.3 PULSE COACH
    add(module("pulse.coach", "PULSE COACH",
        "Analyze actual attempts to identify difficult sections and recommend practice ranges, starting speeds and timing fixes. Recommendations use measured attempt statistics only; read-only.",
        Category::PulseClient, Classification::Green, false,
        {intSetting("min-attempts", "Minimum Attempts", 10, 1, 1000, 1, "attempts", "Attempts required before recommendations appear."),
         intSetting("section-size", "Section Size", 5, 1, 50, 1, "%"),
         boolSetting("percent-frequency", "Percent Frequency Analysis", true),
         boolSetting("death-causes", "Death Cause Report", true),
         boolSetting("release-timing", "Release Timing Report", true),
         boolSetting("recommend-range", "Recommend Practice Range", true),
         choiceSetting("start-speed", "Recommended Start Speed", {"50%", "60%", "70%", "80%"}, "70%")},
        {"pulse", "coach", "analysis", "practice", "exclusive"}));

    // 32.4 PULSE GHOST RACE
    add(module("pulse.ghost-race", "PULSE GHOST RACE",
        "Race recorded ghosts in practice: personal best, most recent attempt, best section ghost or several simultaneous ghosts, with timing difference, input comparison, trails and section sync. Ghosts are practice overlays; classification is Yellow.",
        Category::PulseClient, Classification::Yellow, false,
        {choiceSetting("ghost", "Primary Ghost", {"Personal Best", "Most Recent Attempt", "Best Section"}, "Personal Best"),
         boolSetting("multiple-ghosts", "Multiple Simultaneous Ghosts", false),
         intSetting("max-ghosts", "Maximum Ghosts", 3, 1, 8, 1),
         boolSetting("timing-difference", "Show Timing Difference", true),
         boolSetting("input-comparison", "Input Comparison", true),
         boolSetting("ghost-trail", "Ghost Trail", true),
         boolSetting("section-sync", "Section Synchronization", true),
         floatSetting("opacity", "Ghost Opacity", 0.50, 0.05, 1.0, 0.05),
         choiceSetting("color", "Ghost Color", {"Cyan", "Magenta", "Lime", "Amber"}, "Cyan")},
        {"pulse", "ghost", "race", "practice", "exclusive"}));

    // 32.5 PULSE X-RAY
    add(module("pulse.xray", "PULSE X-RAY",
        "Interactive level inspection: hover an object to see its ID, coordinates, rotation, scale, groups, colour channels, collision geometry, trigger relationships and activation conditions, and highlight selected groups. Read-only.",
        Category::PulseClient, Classification::Green, false,
        {boolSetting("show-id", "Show Object ID", true),
         boolSetting("show-position", "Show Coordinates", true),
         boolSetting("show-transform", "Show Rotation & Scale", true),
         boolSetting("show-groups", "Show Groups", true),
         boolSetting("show-colors", "Show Color Channels", true),
         boolSetting("show-collision", "Show Collision Geometry", true),
         boolSetting("show-triggers", "Show Trigger Relationships", true),
         boolSetting("show-activation", "Show Activation Conditions", true),
         boolSetting("highlight-groups", "Highlight Selected Groups", true)},
        {"pulse", "xray", "inspect", "objects", "exclusive"}));

    // 32.6 PULSE MEMORY
    add(module("pulse.memory", "PULSE MEMORY",
        "Per-level preferences remembered across sessions: preferred practice sections, start positions, notes, profile, label layout, practice speed, weaknesses, checkpoints and best runs, with optional session resume. Informational storage only.",
        Category::PulseClient, Classification::Green, false,
        {boolSetting("remember-sections", "Remember Preferred Practice Sections", true),
         boolSetting("remember-start-positions", "Remember Start Positions", true),
         boolSetting("remember-speed", "Remember Practice Speed", true),
         boolSetting("remember-labels", "Remember Label Layout", true),
         boolSetting("remember-checkpoints", "Remember Favorite Checkpoints", true),
         boolSetting("remember-notes", "Per-Level Notes", true),
         boolSetting("remember-best-runs", "Remember Best Runs", true),
         boolSetting("resume-session", "Resume Previous Practice Session", true),
         choiceSetting("profile", "Per-Level Profile", {"Auto", "Default", "Custom"}, "Auto"),
         intSetting("max-levels", "Maximum Remembered Levels", 200, 10, 5000, 10)},
        {"pulse", "memory", "per-level", "practice", "exclusive"}));

    // 32.7 PULSE CONSISTENCY
    add(module("pulse.consistency", "PULSE CONSISTENCY",
        "Consistency challenges built from actual attempts: section 5x consecutive, target percent 10x, transitions at increasing speeds, section without practice collisions and weakest 10 inputs, tracking streaks, success rate and timing error. Read-only measurement.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("challenge", "Active Challenge", {"Section 5x Consecutive", "Target % 10x", "Transitions At Speed", "Section Without Practice Collisions", "Weakest 10 Inputs"}, "Section 5x Consecutive"),
         intSetting("target-streak", "Target Streak", 5, 1, 100, 1),
         boolSetting("track-best-streak", "Track Best Streak", true),
         boolSetting("track-success-rate", "Track Success Rate", true),
         boolSetting("track-improvement", "Track Improvement", true),
         boolSetting("track-timing-error", "Track Average Timing Error", true),
         boolSetting("section-mastery", "Section Mastery", true)},
        {"pulse", "consistency", "challenge", "practice", "exclusive"}));

    // 32.8 PULSE HEATMAP
    add(module("pulse.heatmap", "PULSE HEATMAP",
        "Graphical level heatmap computed from actual attempts: death frequency, completion probability, timing inconsistency, input precision, time spent, retries and improvement rate. Click a region to open its practice section.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("metric", "Heatmap Metric", {"Death Frequency", "Completion Probability", "Timing Inconsistency", "Input Precision", "Time Spent", "Retries", "Improvement Rate"}, "Death Frequency"),
         intSetting("buckets", "Buckets", 100, 10, 500, 5),
         floatSetting("opacity", "Overlay Opacity", 0.60, 0.10, 1.0, 0.05),
         boolSetting("click-to-practice", "Click Region To Open Practice", true),
         boolSetting("show-legend", "Show Legend", true)},
        {"pulse", "heatmap", "visualization", "practice", "exclusive"}));

    // 32.9 PULSE MUSIC GRID
    add(module("pulse.music-grid", "PULSE MUSIC GRID",
        "Align play to the level's music: BPM, song offset, beat lines, subdivisions, measures, musical sections, input timing versus beats, beat bookmarks, supplied audio waveform and tempo map. Informational overlay.",
        Category::PulseClient, Classification::Green, false,
        {floatSetting("bpm", "BPM", 128.0, 20.0, 400.0, 0.1, "BPM"),
         intSetting("offset-ms", "Song Offset", 0, -2000, 2000, 5, "ms"),
         choiceSetting("subdivisions", "Subdivisions", {"1/4", "1/8", "1/16", "1/32"}, "1/4"),
         boolSetting("beat-lines", "Beat Lines", true),
         boolSetting("measures", "Measure Markers", true),
         boolSetting("musical-sections", "Musical Sections", true),
         boolSetting("timing-vs-beats", "Input Timing vs Beats", true),
         boolSetting("waveform", "Show Audio Waveform", true),
         boolSetting("tempo-map", "Tempo Map", false),
         boolSetting("beat-bookmarks", "Beat Bookmarks", true)},
        {"pulse", "music", "bpm", "rhythm", "exclusive"}));

    // 32.10 PULSE BENCHMARK
    add(module("pulse.benchmark", "PULSE BENCHMARK",
        "Repeatable benchmarking on local test scenes or recorded practice: average FPS, 1% and 0.1% lows, frame-time variance, memory, slowest sections, object density and bottlenecks with before/after comparison. Read-only measurement.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("scene", "Test Scene", {"Local Test Scene", "Recorded Practice", "Current Level"}, "Local Test Scene"),
         intSetting("passes", "Benchmark Passes", 3, 1, 20, 1),
         boolSetting("one-percent-lows", "Report 1% Lows", true),
         boolSetting("point-one-percent-lows", "Report 0.1% Lows", true),
         boolSetting("memory", "Report Memory", true),
         boolSetting("object-density", "Report Object Density", true),
         boolSetting("slowest-sections", "Report Slowest Sections", true),
         boolSetting("bottlenecks", "Identify Bottlenecks", true),
         boolSetting("compare-before-after", "Before/After Comparison", true)},
        {"pulse", "benchmark", "performance", "exclusive"}));

    // 32.11 PULSE LOADOUTS
    add(module("pulse.loadouts", "PULSE LOADOUTS",
        "Workspace presets that remember panel positions, modules, labels, appearance and keybinds. Bundled presets: Extreme Demon Practice, Wave Practice, Ship Practice, Level Creation, Showcase Recording, Macro Editing, Low-End PC, Minimal Gameplay and Default Gameplay. The active modules' own classifications still govern session latches.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("loadout", "Active Loadout", {"Extreme Demon Practice", "Wave Practice", "Ship Practice", "Level Creation", "Showcase Recording", "Macro Editing", "Low-End PC", "Minimal Gameplay", "Default Gameplay"}, "Default Gameplay"),
         boolSetting("remember-panel-positions", "Remember Panel Positions", true),
         boolSetting("remember-modules", "Remember Modules", true),
         boolSetting("remember-labels", "Remember Labels", true),
         boolSetting("remember-appearance", "Remember Appearance", true),
         boolSetting("remember-keybinds", "Remember Keybinds", true),
         boolSetting("remember-input", "Remember Input Settings", false)},
        {"pulse", "loadouts", "workspace", "preset", "exclusive"}));

    // 32.12 PULSE DUAL VIEW
    add(module("pulse.dual-view", "PULSE DUAL VIEW",
        "Independent side-by-side player camera previews with separate input tracks, hitbox colours, velocity graphs, synchronization analysis and player-specific death analysis. Read-only inspection.",
        Category::PulseClient, Classification::Green, false,
        {boolSetting("side-by-side", "Side-By-Side Previews", true),
         boolSetting("independent-cameras", "Independent Player Cameras", true),
         boolSetting("independent-inputs", "Independent Input Tracks", true),
         boolSetting("hitbox-colors", "Individual Hitbox Colors", true),
         boolSetting("velocity-graphs", "Separate Velocity Graphs", true),
         boolSetting("sync-analysis", "Synchronization Analysis", true),
         boolSetting("death-analysis", "Player-Specific Death Analysis", true),
         choiceSetting("layout", "Layout", {"Horizontal", "Vertical"}, "Horizontal")},
        {"pulse", "dual", "view", "players", "exclusive"}));

    // 32.13 PULSE LEVEL DOCTOR
    add(module("pulse.level-doctor", "PULSE LEVEL DOCTOR",
        "Analyze creator-owned levels for object density, unused groups, duplicate objects, trigger conflicts, particle usage, expensive effects, inconsistent start positions, overly precise inputs, broken transitions and object count spikes, with actionable recommendations. Never modifies a level without preview and a recovery backup.",
        Category::PulseClient, Classification::Green, false,
        {boolSetting("object-density", "Check Object Density", true),
         boolSetting("unused-groups", "Check Unused Groups", true),
         boolSetting("duplicate-objects", "Check Duplicate Objects", true),
         boolSetting("trigger-conflicts", "Check Trigger Conflicts", true),
         boolSetting("particle-usage", "Check Particle Usage", true),
         boolSetting("expensive-effects", "Check Expensive Effects", true),
         boolSetting("start-positions", "Check Start Position Consistency", true),
         boolSetting("precise-inputs", "Check Overly Precise Inputs", true),
         boolSetting("broken-transitions", "Check Broken Transitions", true),
         boolSetting("object-spikes", "Check Object Count Spikes", true),
         boolSetting("preview-before-fix", "Preview Before Applying Fixes", true),
         boolSetting("recovery-backup", "Create Recovery Backup Before Fixes", true)},
        {"pulse", "level-doctor", "analysis", "creator", "exclusive"}));

    // 32.14 PULSE INSTANT REPLAY
    add(module("pulse.instant-replay", "PULSE INSTANT REPLAY",
        "Rolling replay buffer recorded independently of video encoding; a keybind saves the previous 5, 10, 15, 30 or 60 seconds, or the entire attempt. Recording is read-only.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("window", "Save Window", {"5 Seconds", "10 Seconds", "15 Seconds", "30 Seconds", "60 Seconds", "Entire Attempt"}, "30 Seconds"),
         intSetting("buffer", "Rolling Buffer", 30, 5, 120, 5, "s"),
         boolSetting("event-recording", "Event Recording Independent Of Video", true),
         boolSetting("include-practice", "Include Practice Attempts", true),
         boolSetting("notify-on-save", "Notify On Save", true)},
        {"pulse", "instant-replay", "buffer", "recording", "exclusive"}));

    // 32.15 PULSE SPLIT COMPARISON
    add(module("pulse.split-comparison", "PULSE SPLIT COMPARISON",
        "Side-by-side comparison of two recordings across input events, hold duration, positions, velocity, gravity, gamemode changes, death locations and section completion times, with synchronized or independent playback. Read-only.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"Side By Side", "Stacked", "Overlay"}, "Side By Side"),
         choiceSetting("playback", "Playback Sync", {"Synchronized", "Independent"}, "Synchronized"),
         boolSetting("input-events", "Compare Input Events", true),
         boolSetting("hold-duration", "Compare Hold Duration", true),
         boolSetting("positions", "Compare Positions", true),
         boolSetting("velocity", "Compare Velocity", true),
         boolSetting("gravity", "Compare Gravity & Gamemode", true),
         boolSetting("death-locations", "Compare Death Locations", true),
         boolSetting("section-times", "Compare Section Completion Times", true)},
        {"pulse", "split", "comparison", "recordings", "exclusive"}));

    // 32.16 PULSE SMART PRACTICE
    add(module("pulse.smart-practice", "PULSE SMART PRACTICE",
        "Auto-adjust practice difficulty: start at 70% speed, add 5% after 3 successes and remove 5% after 5 consecutive failures, stopping at 100%. Every threshold and step is configurable; changes only practice speed and latches the attempt as Yellow.",
        Category::PulseClient, Classification::Yellow, false,
        {floatSetting("start-speed", "Starting Speed", 0.70, 0.10, 1.0, 0.05, "x"),
         floatSetting("speed-step", "Speed Step", 0.05, 0.01, 0.25, 0.01, "x"),
         intSetting("successes-to-increase", "Successes To Increase", 3, 1, 20, 1),
         intSetting("failures-to-decrease", "Consecutive Failures To Decrease", 5, 1, 20, 1),
         floatSetting("max-speed", "Maximum Speed", 1.0, 0.10, 1.0, 0.05, "x"),
         boolSetting("reset-on-death", "Reset Streak On Death", true),
         boolSetting("notify", "Show Adjustment Toast", true)},
        {"pulse", "smart-practice", "speed", "practice", "exclusive"}));

    // 32.17 PULSE SESSION SUMMARY
    add(module("pulse.session-summary", "PULSE SESSION SUMMARY",
        "End-of-session report with time played, attempts, best percent, best run, most improved and hardest sections, total clicks, average CPS, successful practice runs, personal records and a recommended next section, exportable as a shareable image.",
        Category::PulseClient, Classification::Green, false,
        {boolSetting("show-on-exit", "Show On Session End", true),
         boolSetting("include-best-run", "Include Best Run", true),
         boolSetting("include-sections", "Include Hardest & Most Improved Section", true),
         boolSetting("include-cps", "Include Clicks & Average CPS", true),
         boolSetting("include-practice-runs", "Include Practice Runs", true),
         boolSetting("include-records", "Include Personal Records", true),
         boolSetting("recommend-next", "Recommend Next Section", true),
         boolSetting("export-image", "Export Shareable Image", false),
         boolSetting("auto-export", "Auto Export On Exit", false)},
        {"pulse", "session", "summary", "report", "exclusive"}));

    // 32.18 PULSE QUICK WHEEL
    add(module("pulse.quick-wheel", "PULSE QUICK WHEEL",
        "Radial menu on a hold key with at least 8 assignable actions such as Restart, Prev/Next StartPos, Practice Mode, Show Hitboxes, Adjust Practice Speed, Save Replay and Open Macro Studio. Fully customizable; each triggered action keeps its own classification.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("mode", "Activation Mode", {"Hold", "Toggle"}, "Hold"),
         intSetting("slots", "Wheel Slots", 8, 8, 16, 1),
         boolSetting("labels", "Show Labels", true),
         boolSetting("icons", "Show Icons", true),
         boolSetting("customizable", "Allow Slot Reassignment", true),
         floatSetting("radius", "Wheel Radius", 140.0, 80.0, 400.0, 10.0, "px"),
         floatSetting("opacity", "Opacity", 0.90, 0.20, 1.0, 0.05)},
        {"pulse", "quick-wheel", "radial", "actions", "exclusive"}));

    // 32.19 PULSE ATTEMPT TREE
    add(module("pulse.attempt-tree", "PULSE ATTEMPT TREE",
        "Branching history of practice attempts built from saved practice states: compare branches, rename, bookmark, restore, inspect input differences and export branches as recordings. Restoring a branch is practice state manipulation; classification is Yellow.",
        Category::PulseClient, Classification::Yellow, false,
        {intSetting("max-nodes", "Maximum Tree Nodes", 500, 50, 10000, 50),
         boolSetting("auto-bookmark", "Auto Bookmark New Branches", false),
         boolSetting("compare-branches", "Compare Branches", true),
         boolSetting("inspect-inputs", "Inspect Input Differences", true),
         boolSetting("export-recordings", "Export Branches As Recordings", true),
         choiceSetting("layout", "Tree Layout", {"Vertical", "Horizontal", "Radial"}, "Vertical")},
        {"pulse", "attempt-tree", "practice", "branches", "exclusive"}));

    // 32.20 PULSE FOCUS MODE
    add(module("pulse.focus-mode", "PULSE FOCUS MODE",
        "Distraction-reduction practice with intensity presets from Subtle to Maximum: reduced decorative brightness and particle density, simplified background, custom hazard and portal colours, reduced camera motion and visual noise, consistent object outlines and a simplified interface. Purely visual.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("intensity", "Intensity Preset", {"Subtle", "Moderate", "Strong", "Maximum"}, "Moderate"),
         floatSetting("brightness", "Decorative Brightness", 0.60, 0.0, 1.0, 0.05),
         intSetting("particle-density", "Particle Density", 30, 0, 100, 5, "%"),
         boolSetting("simplify-background", "Simplify Background", true),
         boolSetting("custom-hazard-colors", "Custom Hazard Colors", true),
         boolSetting("custom-portal-colors", "Custom Portal Colors", false),
         boolSetting("reduce-camera-motion", "Reduce Camera Motion", true),
         boolSetting("reduce-visual-noise", "Reduce Visual Noise", true),
         boolSetting("object-outlines", "Consistent Object Outlines", true),
         boolSetting("simplify-interface", "Simplify Interface", true)},
        {"pulse", "focus", "visual", "practice", "exclusive"}));
}

} // namespace pulse::catalog
