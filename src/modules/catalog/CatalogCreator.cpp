#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Creator and editor (expansion spec section 28) plus showcase
// and recording (section 30). Everything here is authoring, inspection or
// capture tooling that never runs inside a rated gameplay attempt, so every
// definition is Green. Runtime UI wiring is tracked separately; registration
// only publishes the schema to ModuleManager.
void registerCatalogCreator(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    // ---- Section 28: editor tools (editor.*) --------------------------------

    add(module("editor.extension", "Editor Extension Where Supported",
        "Enable the extended editor surface where the running Geometry Dash build exposes the required hooks; otherwise the module stays dormant instead of patching unsupported builds.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("inspectors", "Inspector Overlays", true, "Enable inline object, group, color and trigger inspectors."),
         boolSetting("shortcuts", "Extended Shortcuts", true, "Enable the extra editor keybinds listed in the shortcut editor."),
         boolSetting("fail-quietly", "Disable Silently On Unsupported Builds", true)},
        {"editor", "extension", "hooks", "compatibility"}));

    add(module("editor.free-scroll", "Free Scroll",
        "Pan the editor canvas beyond the level's normal boundaries so out-of-bounds decorations and reserved spacing stay reachable.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("both-axes", "Horizontal & Vertical", true),
         intSetting("margin", "Scroll Margin", 2000, 500, 20000, 500, "units", "Extra canvas space allowed outside the level bounds on each side.")},
        {"editor", "scroll", "canvas"}));

    add(module("editor.extended-zoom", "Extended Zoom",
        "Widen the editor zoom range below the default minimum and above the default maximum for detail work and whole-level overviews.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("min-zoom", "Minimum Zoom", 0.10, 0.01, 1.0, 0.01, "x"),
         floatSetting("max-zoom", "Maximum Zoom", 8.0, 1.0, 64.0, 0.5, "x")},
        {"editor", "zoom", "camera"}));

    add(module("editor.zoom-increment", "Custom Zoom Increment",
        "Set the amount the editor camera zooms per step and optionally snap through round zoom presets.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("step", "Zoom Step", 0.10, 0.01, 1.0, 0.01, "x"),
         boolSetting("snap-presets", "Snap To Round Presets", true, "Snap to 25%, 50%, 100%, 200% and similar stops while stepping.")},
        {"editor", "zoom", "increment"}));

    add(module("editor.free-camera", "Free Camera",
        "Detach the editor camera from the player during playtest so the level can be inspected from any position without stopping the simulation.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("detach-in-playtest", "Detach During Playtest", true),
         floatSetting("pan-speed", "Pan Speed", 1.0, 0.1, 10.0, 0.1, "x"),
         boolSetting("show-indicator", "Show Free Camera Indicator", true)},
        {"editor", "camera", "playtest"}));

    add(module("editor.pause", "Editor Pause",
        "Pause editor playtest and camera motion with a dedicated key while keeping the editor canvas interactive.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("freeze-trail", "Freeze Editor Trail While Paused", true),
         boolSetting("show-banner", "Show Paused Banner", true),
         boolSetting("resume-on-edit", "Resume On First Edit", false)},
        {"editor", "pause", "playtest"}));

    add(module("editor.trail", "Editor Trail",
        "Draw a path behind recent editor cursor or playtest movement to make motion patterns visible while composing levels.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("style", "Trail Style", {"Line", "Ribbon", "Dots"}, "Line"),
         intSetting("length", "Trail Length", 64, 8, 512, 8, "points"),
         floatSetting("width", "Trail Width", 2.0, 0.5, 12.0, 0.5, "px")},
        {"editor", "trail", "visual"}));

    add(module("editor.smooth-trail", "Smooth Editor Trail",
        "Apply interpolation to the editor trail so stepped cursor or playtest motion renders as a continuous curve.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("smoothing", "Smoothing Window", 8, 2, 64, 2, "frames"),
         floatSetting("tension", "Curve Tension", 0.5, 0.0, 1.0, 0.05),
         boolSetting("interpolate", "Interpolate Between Samples", true)},
        {"editor", "trail", "smooth"}));

    add(module("editor.multiple-trails", "Multiple Editor Trails",
        "Keep several concurrent editor trails alive at once, coloured per layer, source or recent playtest run.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("max-trails", "Maximum Trails", 4, 1, 16, 1),
         boolSetting("per-layer-colors", "Colour Per Layer", true),
         choiceSetting("blend", "Blend Mode", {"Replace", "Additive"}, "Additive")},
        {"editor", "trail", "layers"}));

    add(module("editor.trail-history", "Trail History",
        "Record a bounded history of editor trails so earlier paths can be scrubbed, compared and cleared independently of the current trail.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("history", "History Length", 300, 30, 3600, 30, "frames"),
         boolSetting("scrub", "Scrub Preview", true),
         boolSetting("clear-on-save", "Clear On Save", false)},
        {"editor", "trail", "history"}));

    add(module("editor.save-info", "Accurate Save Information",
        "Show precise level statistics after a save: object and group totals plus the real save timestamp.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("object-count", "Show Object Count", true),
         boolSetting("group-count", "Show Group Count", true),
         boolSetting("timestamp", "Show Save Timestamp", true),
         choiceSetting("time-format", "Time Format", {"Local", "UTC", "ISO 8601"}, "Local")},
        {"editor", "save", "information"}));

    add(module("editor.custom-grid", "Custom Grid",
        "Replace the editor's fixed grid with a configurable overlay that can switch between lines, crosshair markers and dots.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("enabled", "Enable Custom Grid", true),
         choiceSetting("mode", "Grid Mode", {"Lines", "Crosshair", "Dots"}, "Lines"),
         boolSetting("subdivisions", "Show Subdivisions", true, "Draw lighter guide lines between full grid cells.")},
        {"editor", "grid", "overlay"}));

    add(module("editor.grid-size", "Grid Size",
        "Set the horizontal and vertical spacing of the custom editor grid and choose whether placement snaps to it.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("width", "Grid Width", 30, 4, 480, 1, "units"),
         intSetting("height", "Grid Height", 30, 4, 480, 1, "units"),
         boolSetting("snap", "Snap To Grid", true)},
        {"editor", "grid", "size"}));

    add(module("editor.grid-opacity", "Grid Opacity",
        "Control how strongly the custom grid draws over the level canvas, with optional fading when zoomed far out.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("opacity", "Grid Opacity", 0.35, 0.0, 1.0, 0.05),
         boolSetting("fade-zoomed-out", "Fade When Zoomed Out", true)},
        {"editor", "grid", "opacity"}));

    add(module("editor.grid-color", "Grid Color",
        "Choose an explicit RGB colour for the custom grid, or make it follow the level's active colour channel.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("red", "Red", 1.0, 0.0, 1.0, 0.05),
         floatSetting("green", "Green", 1.0, 0.0, 1.0, 0.05),
         floatSetting("blue", "Blue", 1.0, 0.0, 1.0, 0.05),
         boolSetting("follow-level", "Follow Level Color", false)},
        {"editor", "grid", "color"}));

    add(module("editor.grid-rotation", "Grid Rotation",
        "Rotate the custom editor grid by a fixed angle so angled structures can be aligned against guide lines.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("angle", "Grid Rotation", 0.0, -180.0, 180.0, 1.0, "deg"),
         boolSetting("snap-fifteen", "Snap To 15 Degrees", true)},
        {"editor", "grid", "rotation"}));

    add(module("editor.position", "Object Position Editor",
        "Expose exact numeric X/Y entry for selected objects, with optional relative offsets and configurable decimal precision.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("relative", "Relative Offsets", false, "Treat entered coordinates as deltas from the current selection origin."),
         intSetting("decimals", "Decimal Places", 2, 0, 6, 1),
         choiceSetting("unit", "Unit", {"Units", "Pixels", "Grid Cells"}, "Units")},
        {"editor", "transform", "position"}));

    add(module("editor.scale", "Object Scale Editor",
        "Numerically set object scale with a configurable step, optional aspect lock and explicit minimum/maximum bounds.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("step", "Scale Step", 0.05, 0.01, 1.0, 0.01, "x"),
         boolSetting("lock-aspect", "Lock Aspect Ratio", true),
         floatSetting("min-scale", "Minimum Scale", 0.05, 0.01, 1.0, 0.01, "x"),
         floatSetting("max-scale", "Maximum Scale", 64.0, 1.0, 256.0, 1.0, "x")},
        {"editor", "transform", "scale"}));

    add(module("editor.rotation", "Object Rotation Editor",
        "Set rotation numerically or step it with a chosen increment, with optional 45-degree snapping and free rotation.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("step", "Rotation Step", 15.0, 0.1, 90.0, 0.1, "deg"),
         boolSetting("snap-45", "Snap To 45 Degrees", false),
         boolSetting("free-rotate", "Free Rotate", true)},
        {"editor", "transform", "rotation"}));

    add(module("editor.fine-move", "Fine Movement",
        "Nudge selected objects by a reduced step for sub-unit placement beyond the editor's normal arrow-key movement.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("step", "Fine Step", 1.0, 0.1, 30.0, 0.1, "units"),
         boolSetting("pixel-precision", "Pixel Precision", false, "Scale the step to the current zoom so movement tracks screen pixels.")},
        {"editor", "movement", "fine"}));

    add(module("editor.precise-move", "Precise Movement",
        "Nudge selected objects by fractional steps with a configurable key-repeat delay for controlled micro-adjustments.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("step", "Precise Step", 0.10, 0.01, 5.0, 0.01, "units"),
         intSetting("repeat-delay", "Key Repeat Delay", 250, 50, 1000, 50, "ms")},
        {"editor", "movement", "precise"}));

    add(module("editor.alignment", "Object Alignment",
        "Align selected objects to each other or to the selection bounds along the chosen axis and anchor.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("axis", "Primary Axis", {"Horizontal", "Vertical", "Both"}, "Both"),
         choiceSetting("anchor", "Anchor", {"Left/Top", "Center", "Right/Bottom"}, "Left/Top"),
         boolSetting("to-selection", "Align To Selection Bounds", true)},
        {"editor", "arrange", "align"}));

    add(module("editor.distribution", "Object Distribution",
        "Distribute selected objects evenly along an axis, optionally spacing equal gaps between their edges rather than their origins.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("axis", "Axis", {"Horizontal", "Vertical"}, "Horizontal"),
         boolSetting("equal-spacing", "Equal Gap Spacing", true),
         boolSetting("use-outer-edges", "Use Outer Edges", true, "Measure spacing from the selection edges rather than object centres.")},
        {"editor", "arrange", "distribute"}));

    add(module("editor.snapping", "Advanced Snapping",
        "Combine grid, angle and proximity snapping with configurable tolerances so objects lock to guides and nearby neighbours.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("grid", "Grid Snap", 30.0, 1.0, 480.0, 1.0, "units"),
         intSetting("angle", "Angle Snap", 15, 1, 90, 1, "deg"),
         boolSetting("magnet", "Magnet To Nearby Objects", true),
         floatSetting("magnet-radius", "Magnet Radius", 10.0, 1.0, 100.0, 1.0, "units")},
        {"editor", "snap", "grid", "magnet"}));

    add(module("editor.selection-filters", "Selection Filters",
        "Control which object classes are eligible for box and click selection: locked, hidden, triggers and decorative objects.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("locked", "Include Locked Objects", false),
         boolSetting("hidden", "Include Hidden Objects", false),
         boolSetting("triggers", "Include Triggers", true),
         boolSetting("decorative", "Include Decorative Objects", true)},
        {"editor", "selection", "filter"}));

    add(module("editor.select-id", "Select by Object ID",
        "Select every placed object whose object ID matches a single value, falls inside a range or appears in an explicit list.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("mode", "Match Mode", {"Exact", "Range", "List"}, "Exact"),
         intSetting("object-id", "Object ID", 1, 1, 1000000, 1),
         intSetting("range-end", "Range End", 1, 1, 1000000, 1),
         boolSetting("additive", "Add To Selection", false)},
        {"editor", "selection", "object-id"}));

    add(module("editor.select-group", "Select by Group",
        "Select every object that belongs to a given group ID, optionally including objects linked through group children.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("group", "Group ID", 1, 1, 1000000, 1),
         boolSetting("include-children", "Include Group Children", true),
         boolSetting("additive", "Add To Selection", false)},
        {"editor", "selection", "group"}));

    add(module("editor.select-color", "Select by Color",
        "Select objects bound to a colour channel. Choose base, detail, background or all channels, optionally ignoring opacity.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("channel", "Color Channel", {"Base", "Detail", "Background", "All"}, "All"),
         boolSetting("ignore-opacity", "Ignore Opacity", true),
         boolSetting("additive", "Add To Selection", false)},
        {"editor", "selection", "color"}));

    add(module("editor.select-layer", "Select by Layer",
        "Select objects whose layer index falls within a configurable inclusive range.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("layer-min", "From Layer", 0, 0, 64, 1),
         intSetting("layer-max", "To Layer", 0, 0, 64, 1),
         boolSetting("additive", "Add To Selection", false)},
        {"editor", "selection", "layer"}));

    add(module("editor.select-z-order", "Select by Z Order",
        "Select objects by their draw order: exactly, within a Z range, in front of a threshold or behind it.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("mode", "Mode", {"Exact", "Range", "In Front Of", "Behind"}, "Range"),
         intSetting("z-min", "Minimum Z", 0, -100000, 100000, 1),
         intSetting("z-max", "Maximum Z", 100, -100000, 100000, 1)},
        {"editor", "selection", "z-order"}));

    add(module("editor.invert-selection", "Invert Selection",
        "Swap the current selection for its complement, optionally limited to visible objects and leaving locked objects excluded.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("visible-only", "Visible Objects Only", true),
         boolSetting("keep-locked-excluded", "Keep Locked Objects Excluded", true)},
        {"editor", "selection", "invert"}));

    add(module("editor.selection-history", "Selection History",
        "Keep a bounded back/forward history of previous selections so earlier work sets can be recalled and scrolled back into view.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("depth", "History Depth", 20, 5, 200, 5, "steps"),
         boolSetting("restore-scroll", "Restore Scroll Position", true)},
        {"editor", "selection", "history"}));

    add(module("editor.object-inspector", "Object Inspector",
        "Inspect the selected object's transform, groups, colour channels and collision bounds in a live-updating panel.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("show-transform", "Show Transform", true),
         boolSetting("show-groups", "Show Groups", true),
         boolSetting("show-color", "Show Color Channels", true),
         boolSetting("show-collision", "Show Collision Bounds", false),
         boolSetting("live-update", "Live Update", true)},
        {"editor", "inspector", "object"}));

    add(module("editor.group-inspector", "Group Inspector",
        "Inspect group membership counts, list every member object and highlight members when hovering a group entry.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("member-list", "Show Member List", true),
         boolSetting("usage-counts", "Show Usage Counts", true),
         boolSetting("highlight-on-hover", "Highlight On Hover", true)},
        {"editor", "inspector", "group"}));

    add(module("editor.color-inspector", "Color Inspector",
        "Report per-channel colour usage, draw swatches for active colours and optionally flag low-contrast pairs.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("channel-usage", "Show Channel Usage", true),
         boolSetting("swatch-list", "Show Swatch List", true),
         boolSetting("contrast-check", "Check Contrast", false)},
        {"editor", "inspector", "color"}));

    add(module("editor.trigger-inspector", "Trigger Inspector",
        "Inspect a trigger's target IDs and groups, activation conditions and raw property values.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("targets", "Show Targets", true),
         boolSetting("activation", "Show Activation Conditions", true),
         boolSetting("raw-properties", "Show Raw Properties", false)},
        {"editor", "inspector", "trigger"}));

    add(module("editor.trigger-graph", "Trigger Graph",
        "Render the level's trigger dependency graph with configurable layout, optional group edges and orphan nodes, and a bounded traversal depth.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"Horizontal", "Vertical", "Force Directed"}, "Horizontal"),
         boolSetting("group-edges", "Include Group Edges", true),
         boolSetting("show-orphans", "Show Orphan Nodes", true),
         intSetting("depth", "Maximum Depth", 8, 1, 64, 1, "edges")},
        {"editor", "trigger", "graph"}));

    add(module("editor.trigger-timeline", "Trigger Timeline",
        "Lay trigger activations out on a time axis with stacked lanes, configurable window and optional snapping for aligning events.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("window", "Timeline Window", 10, 1, 60, 1, "s"),
         boolSetting("stacked", "Stacked Lanes", true),
         boolSetting("snap-events", "Snap Events", true)},
        {"editor", "trigger", "timeline"}));

    add(module("editor.object-search", "Object Search",
        "Search placed objects by name, object ID or fuzzy text match with a capped result list.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("match-name", "Match Name", true),
         boolSetting("match-id", "Match Object ID", true),
         boolSetting("fuzzy", "Fuzzy Matching", true),
         intSetting("max-results", "Maximum Results", 50, 5, 500, 5)},
        {"editor", "search", "object"}));

    add(module("editor.group-search", "Group Search",
        "Search groups by ID or usage: show only used groups, sort by member count and cap the number of rows returned.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("max-results", "Maximum Results", 50, 5, 500, 5),
         boolSetting("only-used", "Only Used Groups", true),
         boolSetting("sort-by-count", "Sort By Usage", true)},
        {"editor", "search", "group"}));

    add(module("editor.unused-groups", "Unused Group Finder",
        "Scan a configurable group ID range and report group IDs that have no members or no referencing triggers.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("start-id", "Starting Group", 1, 1, 1000000, 1),
         intSetting("end-id", "Ending Group", 9999, 1, 1000000, 1),
         boolSetting("free-only", "Only Free Groups", true),
         boolSetting("auto-scan", "Scan On Open", true)},
        {"editor", "group", "unused", "finder"}));

    add(module("editor.duplicate-finder", "Duplicate Object Finder",
        "Find objects sharing the same position within a tolerance, optionally requiring matching rotation, scale and group memberships.",
        Category::LevelEditor, Classification::Green, false,
        {floatSetting("position-tolerance", "Position Tolerance", 0.5, 0.0, 10.0, 0.1, "units"),
         boolSetting("compare-rotation", "Compare Rotation", true),
         boolSetting("compare-scale", "Compare Scale", true),
         boolSetting("compare-groups", "Compare Groups", false)},
        {"editor", "object", "duplicate", "finder"}));

    add(module("editor.unused-colors", "Unused Color Finder",
        "Report colour channels that are not referenced by any placed object, trigger or other colour-binding element.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("channels", "Check Channels", true),
         boolSetting("objects", "Check Objects", true),
         boolSetting("triggers", "Check Triggers", true)},
        {"editor", "color", "unused", "finder"}));

    add(module("editor.object-optimize", "Object Optimization",
        "Identify duplicate and mergeable objects to reduce object count, with preview-only and automatic backup guards enabled by default.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("merge-duplicates", "Find Mergeable Duplicates", true),
         boolSetting("preview-only", "Preview Before Applying", true, "Never modifies the level until the proposed changes are confirmed."),
         boolSetting("create-backup", "Create Backup First", true)},
        {"editor", "optimize", "object"}));

    add(module("editor.group-optimize", "Group Optimization",
        "Compact sparse group IDs and strip unused group memberships. Preview and backup safeguards are on by default.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("compact-ids", "Compact Group IDs", true),
         boolSetting("remove-unused", "Remove Unused Memberships", true),
         boolSetting("preview-only", "Preview Before Applying", true),
         boolSetting("create-backup", "Create Backup First", true)},
        {"editor", "optimize", "group"}));

    add(module("editor.performance-analyzer", "Level Performance Analyzer",
        "Estimate level-side rendering cost from object density, particle usage and trigger counts over a configurable sample window.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("object-density", "Object Density Map", true),
         boolSetting("particle-cost", "Particle Cost Estimate", true),
         boolSetting("trigger-cost", "Trigger Cost Estimate", true),
         intSetting("sample-window", "Sample Window", 1000, 100, 20000, 100, "units")},
        {"editor", "performance", "analysis"}));

    add(module("editor.auto-backups", "Automatic Backups",
        "Capture versioned level snapshots on a timer and before saves, retaining a bounded number of newest entries.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("interval", "Backup Interval", 5, 1, 120, 1, "min"),
         intSetting("keep", "Keep Newest", 20, 1, 200, 1, "backups"),
         boolSetting("on-save", "Backup Before Save", true),
         boolSetting("compress", "Compress Backups", true)},
        {"editor", "backup", "automatic"}));

    add(module("editor.snapshot-manager", "Snapshot Manager",
        "Browse saved level snapshots with bounded storage, automatic labels and hash verification before a restore.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("max-snapshots", "Maximum Snapshots", 50, 5, 500, 5),
         boolSetting("auto-label", "Auto Label", true),
         boolSetting("verify-hash", "Verify Integrity On Load", true)},
        {"editor", "backup", "snapshot"}));

    add(module("editor.backup-compare", "Backup Comparison",
        "Compare two snapshots by line diff, content hash and object counts in unified or side-by-side view.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("line-diff", "Show Line Diff", true),
         boolSetting("hash-check", "Compare Hashes", true),
         boolSetting("object-diff", "Compare Object Counts", true),
         choiceSetting("view", "View Mode", {"Unified", "Side By Side"}, "Side By Side")},
        {"editor", "backup", "compare", "diff"}));

    add(module("editor.bookmarks", "Editor Bookmarks",
        "Store bounded camera bookmarks with zoom state and optional ruler markers for quick jumps.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("max-bookmarks", "Maximum Bookmarks", 32, 1, 256, 1),
         boolSetting("store-zoom", "Remember Zoom", true),
         boolSetting("show-on-ruler", "Show On Ruler", true),
         choiceSetting("jump-modifier", "Jump Modifier", {"None", "Shift", "Ctrl", "Alt"}, "Shift")},
        {"editor", "bookmark", "navigation"}));

    add(module("editor.shortcuts", "Custom Editor Shortcuts",
        "Edit editor hotkeys using a shortcut profile, with conflict warnings before an override is accepted.",
        Category::LevelEditor, Classification::Green, false,
        {boolSetting("override-defaults", "Override Default Hotkeys", false),
         boolSetting("show-conflicts", "Warn On Conflicts", true),
         choiceSetting("profile", "Shortcut Profile", {"Default", "Creator", "Minimal"}, "Default")},
        {"editor", "shortcuts", "keybind"}));

    add(module("editor.toolbox", "Toolbox Customization",
        "Customize the editor toolbox layout, visibility of unused tools, remembered position and interface scale.",
        Category::LevelEditor, Classification::Green, false,
        {choiceSetting("layout", "Toolbox Layout", {"Compact", "Standard", "Expanded"}, "Standard"),
         boolSetting("hide-unused", "Hide Unused Tools", false),
         boolSetting("remember-position", "Remember Position", true),
         floatSetting("scale", "Toolbox Scale", 1.0, 0.5, 2.0, 0.05, "x")},
        {"editor", "toolbox", "layout"}));

    add(module("editor.object-library", "Custom Object Library",
        "Keep a personal library of reusable objects with favourite-first ordering, recent history and configurable grid columns.",
        Category::LevelEditor, Classification::Green, false,
        {intSetting("columns", "Grid Columns", 6, 2, 16, 1),
         boolSetting("favorites-first", "Favorites First", true),
         boolSetting("show-recent", "Show Recent Objects", true),
         intSetting("recent-count", "Recent Count", 12, 4, 64, 4)},
        {"editor", "library", "objects"}));

    // ---- Section 28: creator tools (creator.*) ------------------------------

    add(module("creator.structure-generator", "Procedural Structure Generator",
        "Generate deterministic lines, rectangles, circles, bezier curves, spirals, waveforms, gradient strips and seeded random decoration with an object cap.",
        Category::CreatorTools, Classification::Green, false,
        {choiceSetting("shape", "Structure", {"Line", "Rectangle", "Circle", "Bezier", "Spiral", "Waveform", "Gradient Strip", "Random Decoration"}, "Rectangle"),
         intSetting("count", "Object Count", 64, 1, 4096, 1),
         floatSetting("spacing", "Spacing", 30.0, 1.0, 480.0, 1.0, "units"),
         intSetting("seed", "Random Seed", 1337, 0, 1000000, 1),
         boolSetting("symmetry", "Mirror Symmetry", false),
         intSetting("max-objects", "Maximum Objects", 1024, 1, 8192, 1)},
        {"creator", "generator", "structure", "procedural"}));

    add(module("creator.gradient-generator", "Gradient Generator",
        "Build stepped colour gradients along a direction using a chosen palette, with optional step dithering.",
        Category::CreatorTools, Classification::Green, false,
        {choiceSetting("direction", "Direction", {"Horizontal", "Vertical", "Radial", "Diagonal"}, "Horizontal"),
         intSetting("steps", "Steps", 16, 2, 512, 1),
         choiceSetting("palette", "Palette", {"Rainbow", "Sunset", "Ocean", "Monochrome", "Custom"}, "Rainbow"),
         boolSetting("dither", "Dither Steps", false)},
        {"creator", "generator", "gradient", "color"}));

    add(module("creator.bezier-generator", "Bezier Curve Generator",
        "Generate quadratic or cubic bezier curves with a configurable segment count, optional control handles and closed paths.",
        Category::CreatorTools, Classification::Green, false,
        {choiceSetting("degree", "Curve Degree", {"Quadratic", "Cubic"}, "Cubic"),
         intSetting("segments", "Segments", 32, 2, 2048, 1),
         boolSetting("handles", "Place Control Handles", true),
         boolSetting("closed", "Closed Curve", false)},
        {"creator", "generator", "bezier", "curve"}));

    add(module("creator.circle-generator", "Circle Generator",
        "Generate an outlined or filled circle from a configurable point count, radius and starting angle.",
        Category::CreatorTools, Classification::Green, false,
        {intSetting("points", "Points", 24, 3, 1024, 1),
         boolSetting("filled", "Fill Interior", false),
         floatSetting("radius", "Radius", 60.0, 1.0, 5000.0, 1.0, "units"),
         floatSetting("start-angle", "Start Angle", 0.0, -360.0, 360.0, 5.0, "deg")},
        {"creator", "generator", "circle"}));

    add(module("creator.spiral-generator", "Spiral Generator",
        "Generate an Archimedean spiral with configurable point count, turn count, turn spacing and winding direction.",
        Category::CreatorTools, Classification::Green, false,
        {intSetting("points", "Points", 96, 8, 4096, 8),
         floatSetting("turns", "Turns", 3.0, 0.5, 32.0, 0.5),
         floatSetting("spacing", "Turn Spacing", 20.0, 1.0, 480.0, 1.0, "units"),
         choiceSetting("direction", "Direction", {"Clockwise", "Counter Clockwise"}, "Clockwise")},
        {"creator", "generator", "spiral"}));

    add(module("creator.image-to-objects", "Image to Objects",
        "Convert a PPM or BMP image into coloured grid objects using median-cut quantisation, optional Floyd-Steinberg dithering and rectangle merging, bounded by object count.",
        Category::CreatorTools, Classification::Green, false,
        {intSetting("resolution", "Max Dimension", 128, 8, 1024, 8, "px", "Longest side of the downscaled sampling grid; images are never upscaled."),
         intSetting("max-colors", "Maximum Colors", 16, 2, 256, 1),
         intSetting("max-objects", "Maximum Objects", 2048, 1, 8192, 1),
         boolSetting("merge-rectangles", "Merge Rectangles", true),
         boolSetting("dithering", "Floyd-Steinberg Dithering", false),
         intSetting("transparency-threshold", "Transparency Threshold", 128, 0, 255, 1),
         choiceSetting("layer", "Target Layer", {"Sprite", "Background", "Foreground"}, "Sprite")},
        {"creator", "image", "convert", "quantize"}));

    add(module("creator.svg-to-objects", "SVG to Objects",
        "Import rect, circle, ellipse, line, polyline, polygon and path M/L/H/V/Z geometry from SVG with transforms, viewBox scaling and an object cap. External entities are never resolved.",
        Category::CreatorTools, Classification::Green, false,
        {floatSetting("scale", "Import Scale", 1.0, 0.01, 100.0, 0.05, "x"),
         boolSetting("apply-transforms", "Apply Transforms", true),
         boolSetting("flatten-groups", "Flatten Groups", true),
         intSetting("max-objects", "Maximum Objects", 2048, 1, 65536, 64),
         boolSetting("group-by-shape", "One Group Per Shape", true)},
        {"creator", "svg", "import", "vector"}));

    add(module("creator.pixel-art", "Pixel Art Import",
        "Import pixel art on a configurable cell size with palette reduction, rectangle merging and optional transparency handling.",
        Category::CreatorTools, Classification::Green, false,
        {intSetting("cell-size", "Cell Size", 30, 1, 240, 1, "units"),
         intSetting("max-colors", "Maximum Colors", 32, 2, 256, 1),
         boolSetting("merge-rectangles", "Merge Rectangles", true),
         boolSetting("transparency", "Respect Transparency", true),
         intSetting("max-objects", "Maximum Objects", 4096, 1, 8192, 1)},
        {"creator", "pixel", "import", "image"}));

    add(module("creator.palette-extraction", "Color Palette Extraction",
        "Extract a bounded colour palette from an image using median-cut, popularity or uniform quantisation and report usage shares.",
        Category::CreatorTools, Classification::Green, false,
        {intSetting("colors", "Palette Size", 12, 2, 64, 1),
         choiceSetting("method", "Quantization", {"Median Cut", "Popularity", "Uniform"}, "Median Cut"),
         boolSetting("include-usage", "Report Usage Percent", true),
         choiceSetting("output", "Output Format", {"JSON", "Hex List", "Object Channels"}, "JSON")},
        {"creator", "palette", "color", "extract"}));

    // ---- Section 30: showcase and recording --------------------------------

    add(module("showcase.screenshot", "Screenshot",
        "Capture the current frame to a file in PNG, JPEG or BMP with configurable JPEG quality and optional overlay inclusion.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("format", "Format", {"PNG", "JPEG", "BMP"}, "PNG"),
         intSetting("quality", "JPEG Quality", 95, 50, 100, 5, "%"),
         boolSetting("include-overlay", "Include PULSE Overlay", false)},
        {"showcase", "screenshot", "capture"}));

    add(module("showcase.screenshot-copy", "Screenshot and Copy",
        "Copy the current frame to the clipboard in PNG, BMP or DIB, optionally also writing a file.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("also-save", "Also Save File", false),
         choiceSetting("format", "Clipboard Format", {"PNG", "BMP", "DIB"}, "PNG")},
        {"showcase", "screenshot", "clipboard"}));

    add(module("showcase.screenshot-save", "Screenshot and Save",
        "Save screenshots directly to disk using timestamped filenames and configurable encoding settings.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("format", "Format", {"PNG", "JPEG", "BMP"}, "PNG"),
         intSetting("jpeg-quality", "JPEG Quality", 92, 50, 100, 2, "%"),
         boolSetting("timestamp-names", "Timestamp Filenames", true)},
        {"showcase", "screenshot", "save"}));

    add(module("showcase.screenshot-directory", "Screenshot Directory",
        "Choose the folder screenshots are written to and optionally open it once a capture completes.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("location", "Save Location", {"PULSE Folder", "Game Folder", "Pictures Folder"}, "PULSE Folder"),
         boolSetting("open-after-save", "Open Folder After Save", false)},
        {"showcase", "screenshot", "directory", "folder"}));

    add(module("showcase.screenshot-clean", "Screenshot Without Interface",
        "Hide the PULSE overlay, game HUD and cursor for the duration of a screenshot so only the scene is captured.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("hide-overlay", "Hide PULSE Overlay", true),
         boolSetting("hide-hud", "Hide Game HUD", true),
         boolSetting("hide-cursor", "Hide Cursor", true)},
        {"showcase", "screenshot", "clean", "interface"}));

    add(module("showcase.screenshot-high-res", "High Resolution Screenshot",
        "Render a high-resolution capture at 2x to 8x the window size using tiled capture and restore the window state afterwards.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("scale", "Resolution Scale", {"2x", "3x", "4x", "8x"}, "4x"),
         boolSetting("tiled-capture", "Tiled Capture", true),
         boolSetting("restore-after", "Restore Window After Capture", true)},
        {"showcase", "screenshot", "high-resolution", "supersampling"}));

    add(module("showcase.screenshot-transparent", "Transparent Screenshot Where Supported",
        "Write a screenshot with an alpha background where the graphics backend supports it, optionally excluding background and ground layers.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("require-support", "Only When Backend Supports Alpha", true),
         boolSetting("exclude-background", "Exclude Background Layer", true),
         boolSetting("exclude-ground", "Exclude Ground Layer", true),
         floatSetting("alpha-threshold", "Alpha Cutoff", 0.05, 0.0, 0.5, 0.01)},
        {"showcase", "screenshot", "transparent", "alpha"}));

    add(module("renderer.video", "Video Renderer",
        "Offline video renderer with selectable resolution/frame-rate presets, custom dimensions and frame rate, and a bounded format choice.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("preset", "Render Preset", {"1080p60", "1080p120", "1440p60", "1440p120", "4K60", "4K120", "4K240", "YouTube Shorts", "TikTok", "Lossless Editing"}, "1080p60"),
         boolSetting("use-preset", "Use Preset Dimensions", true),
         intSetting("width", "Width", 1920, 64, 7680, 2, "px"),
         intSetting("height", "Height", 1080, 64, 4320, 2, "px"),
         intSetting("fps", "Frame Rate", 60, 15, 480, 5, "fps")},
        {"renderer", "video", "showcase"}));

    add(module("renderer.offline", "Offline Rendering",
        "Step the game deterministically without realtime pacing, running the capture as fast as encoding allows with configurable capture speed, determinism and preallocation.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("speed", "Capture Speed", {"1x Realtime", "2x", "4x", "Unlimited"}, "Unlimited"),
         boolSetting("deterministic", "Deterministic Frame Stepping", true),
         boolSetting("preallocate", "Preallocate Output", true),
         intSetting("threads", "Encoder Threads", 0, 0, 64, 1, "threads", "0 lets the encoder choose.")},
        {"renderer", "offline", "showcase"}));

    add(module("renderer.replay", "Replay Rendering",
        "Render a saved replay or macro through the offline pipeline, optionally including enabled hitboxes, attempt counter and the configured render range.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("source", "Replay Source", {"Latest Replay", "Selected Replay", "Macro"}, "Latest Replay"),
         boolSetting("include-hitboxes", "Include Hitboxes If Enabled", false),
         boolSetting("include-attempts", "Include Attempt Counter", true),
         boolSetting("apply-timeline", "Apply Render Range", true)},
        {"renderer", "replay", "showcase"}));

    add(module("renderer.resolution", "Custom Resolution",
        "Set custom output width and height with a bounded resolution range, optional 16:9 lock and contain/cover/stretch fit.",
        Category::Renderer, Classification::Green, false,
        {intSetting("width", "Width", 1920, 64, 7680, 2, "px"),
         intSetting("height", "Height", 1080, 64, 4320, 2, "px"),
         boolSetting("lock-aspect", "Lock 16:9", true),
         choiceSetting("fit", "Scaling Fit", {"Contain", "Cover", "Stretch"}, "Contain")},
        {"renderer", "resolution", "showcase"}));

    add(module("renderer.fps", "Custom FPS",
        "Choose the output frame rate independently of the 240 TPS simulation tick rate, with optional frame interpolation and explicit timebase.",
        Category::Renderer, Classification::Green, false,
        {intSetting("fps", "Output FPS", 60, 15, 480, 5, "fps"),
         boolSetting("interpolate", "Interpolate Frames", false),
         choiceSetting("timebase", "Timebase", {"240 TPS", "60 Hz", "Output FPS"}, "240 TPS")},
        {"renderer", "fps", "showcase"}));

    add(module("renderer.bitrate", "Custom Bitrate",
        "Set the video target bitrate in kbps with CBR, VBR or CRF rate control and a separate VBR ceiling.",
        Category::Renderer, Classification::Green, false,
        {intSetting("bitrate", "Video Bitrate", 20000, 1000, 200000, 1000, "kbps"),
         choiceSetting("rate-control", "Rate Control", {"CBR", "VBR", "CRF"}, "VBR"),
         intSetting("max-bitrate", "Max Bitrate", 40000, 1000, 400000, 1000, "kbps")},
        {"renderer", "bitrate", "encoding"}));

    add(module("renderer.hardware-encoding", "Hardware Encoding",
        "Pick the hardware video encoder (or Auto), choose its preset and fall back to software encoding when no hardware encoder is available.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("encoder", "Encoder", {"Auto", "NVENC", "AMF", "QSV", "VAAPI", "Software"}, "Auto"),
         boolSetting("fallback-software", "Fall Back To Software", true),
         intSetting("preset", "Encoder Preset", 5, 1, 9, 1)},
        {"renderer", "hardware", "encoding", "nvenc"}));

    add(module("renderer.lossless", "Lossless Encoding",
        "Encode without quality loss using a lossless codec, full-range RGB where supported and optional retention of intermediate frames.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("codec", "Codec", {"H.264 Lossless", "FFV1", "ProRes 4444", "PNG Sequence"}, "H.264 Lossless"),
         boolSetting("full-range", "Full Range RGB", true),
         boolSetting("keep-frames", "Keep Intermediate Frames", false)},
        {"renderer", "lossless", "encoding", "showcase"}));

    add(module("renderer.motion-blur", "Motion Blur",
        "Blend multiple sub-frame samples into each output frame for smoother motion, with configurable sample count and strength.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("enabled", "Enable Motion Blur", false),
         intSetting("samples", "Samples", 8, 2, 64, 2),
         floatSetting("strength", "Strength", 1.0, 0.0, 2.0, 0.05, "x")},
        {"renderer", "motion-blur", "showcase"}));

    add(module("renderer.motion-blur-samples", "Motion Blur Samples",
        "Control how many sub-frame samples feed the motion blur and how they are distributed across the shutter interval.",
        Category::Renderer, Classification::Green, false,
        {intSetting("samples", "Blur Samples", 8, 2, 64, 2, "frames"),
         choiceSetting("pattern", "Sample Pattern", {"Uniform", "Centered", "Jittered"}, "Uniform")},
        {"renderer", "motion-blur", "samples"}));

    add(module("renderer.shutter-angle", "Shutter Angle",
        "Set the effective shutter angle in degrees for motion blur, or derive it automatically from the output frame rate.",
        Category::Renderer, Classification::Green, false,
        {floatSetting("angle", "Shutter Angle", 180.0, 1.0, 360.0, 5.0, "deg"),
         boolSetting("auto-from-fps", "Auto From FPS", false)},
        {"renderer", "shutter", "motion-blur"}));

    add(module("renderer.temporal-supersampling", "Temporal Supersampling",
        "Accumulate several jittered samples across time into each frame to reduce shimmer, with bounded sample count, blend weight and jitter pattern.",
        Category::Renderer, Classification::Green, false,
        {intSetting("samples", "Temporal Samples", 4, 1, 32, 1),
         floatSetting("blend", "Blend", 0.5, 0.0, 1.0, 0.05),
         choiceSetting("jitter", "Jitter", {"Halton", "Blue Noise", "None"}, "Halton")},
        {"renderer", "supersampling", "temporal", "showcase"}));

    add(module("renderer.antialiasing", "Anti-Aliasing",
        "Select the anti-aliasing mode used by the offline renderer, including FXAA, MSAA and 2x supersampling, with a bounded quality level.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("mode", "Mode", {"Off", "FXAA", "MSAA 2x", "MSAA 4x", "SSAA 2x"}, "SSAA 2x"),
         intSetting("quality", "Quality", 2, 1, 4, 1)},
        {"renderer", "antialiasing", "showcase"}));

    add(module("renderer.quality", "Render Quality",
        "Pick a render quality tier or override resolution scale and high-resolution textures directly.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("tier", "Quality Tier", {"Draft", "Balanced", "High", "Ultra"}, "High"),
         floatSetting("resolution-scale", "Resolution Scale", 1.0, 0.5, 2.0, 0.05, "x"),
         boolSetting("high-res-textures", "High Resolution Textures", true)},
        {"renderer", "quality", "showcase"}));

    add(module("renderer.start", "Render Start",
        "Mark where rendering begins relative to the replay timeline, with optional trimming of everything before the start point.",
        Category::Renderer, Classification::Green, false,
        {floatSetting("start", "Start Time", 0.0, 0.0, 3600.0, 0.1, "s"),
         choiceSetting("from", "Start From", {"Beginning", "Selected Tick", "Marker"}, "Beginning"),
         boolSetting("trim-before", "Trim Before Start", true)},
        {"renderer", "range", "start"}));

    add(module("renderer.end", "Render End",
        "Mark where rendering stops relative to the replay timeline, with optional trimming after the end point.",
        Category::Renderer, Classification::Green, false,
        {floatSetting("end", "End Time", 30.0, 0.0, 3600.0, 0.1, "s"),
         choiceSetting("to", "End At", {"End Of Replay", "Selected Time", "Marker"}, "End Of Replay"),
         boolSetting("trim-after", "Trim After End", true)},
        {"renderer", "range", "end"}));

    add(module("renderer.queue", "Render Queue",
        "Queue multiple renders with a bounded queue length, continuing past failed jobs and optionally starting the queue as soon as an item is added.",
        Category::Renderer, Classification::Green, false,
        {intSetting("max-jobs", "Maximum Queued Jobs", 8, 1, 64, 1),
         boolSetting("continue-on-error", "Continue On Error", true),
         boolSetting("auto-start", "Start Queue Automatically", true)},
        {"renderer", "queue", "showcase"}));

    add(module("renderer.batch", "Batch Rendering",
        "Render many replays or markers in one pass with a bounded batch size and optional skipping of outputs that already exist.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("all-replays", "Render All Replays In Library", false),
         boolSetting("all-markers", "Render All Markers", false),
         intSetting("batch-size", "Batch Size", 4, 1, 64, 1),
         boolSetting("skip-existing", "Skip Existing Outputs", true)},
        {"renderer", "batch", "showcase"}));

    add(module("renderer.music-mixing", "Music Mixing",
        "Mix the level music into the rendered audio track with configurable gain and optional normalisation.",
        Category::Renderer, Classification::Green, false,
        {floatSetting("music-volume", "Music Volume", 1.0, 0.0, 2.0, 0.05, "x"),
         boolSetting("include-music", "Include Music Track", true),
         boolSetting("normalize", "Normalize Audio", true)},
        {"renderer", "audio", "music", "mixing"}));

    add(module("renderer.click-mixing", "Click Sound Mixing",
        "Mix gameplay click sounds into the rendered audio track with selectable pack and independent gain.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("include-clicks", "Include Click Sounds", true),
         floatSetting("click-volume", "Click Volume", 0.8, 0.0, 2.0, 0.05, "x"),
         choiceSetting("pack", "Click Pack", {"Active Pack", "Studio Dry", "None"}, "Active Pack")},
        {"renderer", "audio", "clicks", "mixing"}));

    add(module("renderer.audio-offset", "Audio Offset",
        "Shift the rendered audio track by a bounded millisecond offset to compensate for capture or encoding latency.",
        Category::Renderer, Classification::Green, false,
        {intSetting("offset-ms", "Audio Offset", 0, -1000, 1000, 5, "ms"),
         boolSetting("delay-video", "Delay Video To Match", false)},
        {"renderer", "audio", "offset", "sync"}));

    add(module("renderer.watermark", "Custom Watermark",
        "Overlay an optional text watermark in a chosen corner with configurable opacity and scale.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("enabled", "Enable Watermark", false),
         choiceSetting("text", "Watermark Text", {"PULSE", "Level Creator", "Custom Label"}, "PULSE"),
         choiceSetting("corner", "Corner", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Bottom Right"),
         floatSetting("opacity", "Opacity", 0.6, 0.1, 1.0, 0.05),
         floatSetting("scale", "Scale", 1.0, 0.25, 4.0, 0.05, "x")},
        {"renderer", "watermark", "branding"}));

    add(module("renderer.metadata", "Recording Metadata",
        "Embed level, client, replay-flag and timestamp metadata alongside rendered output for provenance and later inspection.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("level-info", "Include Level Info", true),
         boolSetting("client-info", "Include Client Version", true),
         boolSetting("replay-info", "Include Replay Flags", true),
         boolSetting("timestamps", "Include Timestamps", true)},
        {"renderer", "metadata", "showcase"}));

    add(module("renderer.progress", "Render Progress",
        "Show live render progress in an overlay with per-frame refresh and an optional notification when the job finishes.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("show-overlay", "Show Progress Overlay", true),
         boolSetting("per-frame", "Per-Frame Updates", true),
         boolSetting("notify-on-finish", "Notify On Finish", true)},
        {"renderer", "progress", "showcase"}));

    add(module("renderer.eta", "Estimated Render Time",
        "Estimate remaining render time from a rolling average of recent frame times, with configurable sample window and display unit.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("enabled", "Show Estimate", true),
         intSetting("window", "Samples Window", 60, 10, 600, 10, "frames"),
         choiceSetting("units", "Display Unit", {"Auto", "Seconds", "Frames"}, "Auto")},
        {"renderer", "progress", "eta", "estimate"}));

    add(module("renderer.cancel", "Cancel Render",
        "Cancel an active render with optional confirmation, partial-output retention and temporary-file cleanup.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("confirm", "Confirm Cancellation", true),
         boolSetting("keep-partial", "Keep Partial Output", true),
         boolSetting("cleanup-temp", "Clean Temporary Files", true)},
        {"renderer", "cancel", "showcase"}));

    add(module("renderer.open-folder", "Open Output Folder",
        "Open the output folder when a render finishes, optionally selecting the produced file, with a configurable default location.",
        Category::Renderer, Classification::Green, false,
        {boolSetting("auto-open", "Open When Finished", false),
         boolSetting("select-file", "Select Output File", true),
         choiceSetting("location", "Output Location", {"PULSE Renders", "Game Folder", "Videos Folder"}, "PULSE Renders")},
        {"renderer", "folder", "showcase"}));

    add(module("renderer.preset", "Render Presets",
        "Apply one of the showcase presets: 1080p60, 1080p120, 1440p60, 1440p120, 4K60, 4K120, 4K240, YouTube Shorts, TikTok or Lossless Editing.",
        Category::Renderer, Classification::Green, false,
        {choiceSetting("preset", "Active Preset", {"1080p60", "1080p120", "1440p60", "1440p120", "4K60", "4K120", "4K240", "YouTube Shorts", "TikTok", "Lossless Editing"}, "1080p60"),
         boolSetting("apply-on-select", "Apply On Selection", true),
         boolSetting("remember-custom", "Remember Custom Preset", true)},
        {"renderer", "preset", "showcase"}));
}

} // namespace pulse::catalog
