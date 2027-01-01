#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Start Positions (expansion spec section 20).
// StartPos navigation, reconstruction and automatic section tools assist
// practice, so every entry is YELLOW.
void registerCatalogStartPositions(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("startpos.switcher", "StartPos Switcher",
        "Optional in-game StartPos navigation bar for stepping between placed practice start positions during a level.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("position", "Bar Position", {"Top Left", "Top Center", "Top Right", "Bottom Left", "Bottom Center", "Bottom Right"}, "Top Center"),
         floatSetting("scale", "Bar Scale", 1.0, 0.5, 2.0, 0.05, "x"),
         floatSetting("opacity", "Bar Opacity", 0.9, 0.2, 1.0, 0.05),
         boolSetting("show-progress", "Show Progress", true),
         boolSetting("show-count", "Show Count", true)},
        {"startpos", "practice", "navbar"}));

    add(module("startpos.smart", "Smart StartPos",
        "Automatically choose the most useful start position for the current attempt or failure point.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("strategy", "Selection Strategy", {"Nearest Progress", "Nearest X", "Least Attempts", "Farthest Reached"}, "Nearest Progress"),
         boolSetting("include-temporary", "Include Temporary Positions", true),
         boolSetting("avoid-failed", "Avoid Recently Failed Positions", true),
         intSetting("lookback", "History Lookback", 10, 1, 100, 1, "attempts")},
        {"startpos", "practice", "smart"}));

    add(module("startpos.previous", "Previous StartPos",
        "Jump to the previous StartPos in the active list.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("wrap", "Wrap Around", true),
         intSetting("step", "Step Size", 1, 1, 10, 1, "entries"),
         intSetting("debounce-ms", "Repeat Guard", 150, 0, 1000, 10, "ms")},
        {"startpos", "practice", "navigation"}));

    add(module("startpos.next", "Next StartPos",
        "Jump to the next StartPos in the active list.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("wrap", "Wrap Around", true),
         intSetting("step", "Step Size", 1, 1, 10, 1, "entries"),
         intSetting("debounce-ms", "Repeat Guard", 150, 0, 1000, 10, "ms")},
        {"startpos", "practice", "navigation"}));

    add(module("startpos.selector", "StartPos Selector",
        "Open a selector listing every available StartPos with its index and progress.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("layout", "Layout", {"List", "Grid", "Dropdown"}, "List"),
         choiceSetting("sort", "Sort By", {"Index", "Percentage", "X Position", "Name"}, "Index"),
         boolSetting("show-progress", "Show Progress", true)},
        {"startpos", "practice", "selector"}));

    add(module("startpos.search", "StartPos Search",
        "Search StartPos entries by label, percentage or index inside the selector.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("scope", "Search Scope", {"Labels", "Percentages", "Indices", "All"}, "All"),
         boolSetting("fuzzy", "Fuzzy Matching", true),
         boolSetting("case-sensitive", "Case Sensitive", false)},
        {"startpos", "practice", "search"}));

    add(module("startpos.labels", "StartPos Labels",
        "Show labels next to placed StartPos markers and in the navigation bar.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("format", "Label Format", {"Percentage", "Name", "Index", "Name + Percentage"}, "Percentage"),
         floatSetting("font-scale", "Font Scale", 1.0, 0.5, 2.0, 0.05, "x"),
         boolSetting("show-outline", "Label Outline", true)},
        {"startpos", "practice", "labels"}));

    add(module("startpos.percentage", "StartPos Percentage",
        "Show each StartPos as a level percentage.",
        Category::StartPositions, Classification::Yellow, false,
        {intSetting("decimals", "Decimal Places", 1, 0, 4, 1),
         boolSetting("show-percent-sign", "Show % Sign", true)},
        {"startpos", "practice", "percentage"}));

    add(module("startpos.number", "StartPos Number",
        "Show the numeric index of each StartPos on markers and in the selector.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("base", "Numbering", {"1-based", "0-based"}, "1-based"),
         boolSetting("show-prefix", "Show Number Prefix", true)},
        {"startpos", "practice", "number"}));

    add(module("startpos.preview", "StartPos Preview",
        "Render a preview of the player state at the selected StartPos before jumping.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("mode", "Preview Mode", {"Ghost", "Player Icon", "Camera Pan"}, "Ghost"),
         floatSetting("size", "Preview Scale", 1.0, 0.5, 2.0, 0.05, "x"),
         boolSetting("snap-gamemode", "Preview Reconstructed Gamemode", true)},
        {"startpos", "practice", "preview"}));

    add(module("startpos.thumbnail", "StartPos Thumbnail",
        "Generate a small thumbnail snapshot for each StartPos in the selector.",
        Category::StartPositions, Classification::Yellow, false,
        {intSetting("width", "Thumbnail Width", 160, 64, 512, 16, "px"),
         intSetting("height", "Thumbnail Height", 90, 36, 288, 16, "px"),
         choiceSetting("quality", "Thumbnail Quality", {"Fast", "Balanced", "High"}, "Balanced")},
        {"startpos", "practice", "thumbnail"}));

    add(module("startpos.folders", "StartPos Folders",
        "Organise StartPos entries into folders for large levels with many practice sections.",
        Category::StartPositions, Classification::Yellow, false,
        {intSetting("max-folders", "Maximum Folders", 16, 1, 128, 1),
         boolSetting("show-all", "Show All Folder", true),
         choiceSetting("default-view", "Default View", {"All", "Favorites", "Last Used Folder"}, "All")},
        {"startpos", "practice", "folders"}));

    add(module("startpos.favorites", "StartPos Favorites",
        "Pin favourite StartPos entries so they stay at the top of the selector.",
        Category::StartPositions, Classification::Yellow, false,
        {intSetting("max-favorites", "Maximum Favorites", 16, 1, 128, 1),
         boolSetting("pin-top", "Pin Favorites To Top", true),
         boolSetting("skip-unstarred", "Only Show Favorites", false)},
        {"startpos", "practice", "favorites"}));

    add(module("startpos.history", "StartPos History",
        "Track recently visited StartPos entries for quick return during practice.",
        Category::StartPositions, Classification::Yellow, false,
        {intSetting("limit", "History Limit", 20, 1, 200, 1, "entries"),
         boolSetting("show-timestamps", "Show Visit Timestamps", false),
         boolSetting("clear-on-exit", "Clear On Level Exit", true)},
        {"startpos", "practice", "history"}));

    add(module("startpos.random", "Random StartPos",
        "Jump to a random StartPos from a chosen pool.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("pool", "Random Pool", {"All", "Favorites", "Current Folder"}, "All"),
         boolSetting("avoid-repeat", "Avoid Immediate Repeat", true),
         intSetting("seed", "Seed (0 = Random)", 0, 0, 999999, 1)},
        {"startpos", "practice", "random"}));

    add(module("startpos.temporary", "Temporary StartPos",
        "Place a temporary StartPos at the current player position without saving it permanently to the level.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("placement", "Placement", {"At Player", "At Click"}, "At Player"),
         intSetting("ttl-seconds", "Expire After (0 = Level Exit)", 120, 0, 3600, 5, "s"),
         boolSetting("replace-existing", "Replace Existing Temporary", true)},
        {"startpos", "practice", "temporary"}));

    add(module("startpos.coordinates", "StartPos Coordinates",
        "Show world coordinates for the selected StartPos.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("format", "Coordinate Format", {"Pixels", "Block Units", "Both"}, "Pixels"),
         intSetting("decimals", "Decimal Places", 1, 0, 4, 1),
         boolSetting("show-velocity", "Show Velocity", false)},
        {"startpos", "practice", "coordinates"}));

    add(module("startpos.reset-camera", "StartPos Reset Camera",
        "Reset the camera to the player when loading a StartPos so the view is never left behind.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("trigger", "Trigger", {"On StartPos Load", "On Teleport", "Both"}, "On StartPos Load"),
         boolSetting("smooth", "Smooth Transition", false),
         intSetting("settle-ms", "Settle Delay", 100, 0, 1000, 25, "ms")},
        {"startpos", "practice", "camera"}));

    add(module("startpos.music-sync", "StartPos Music Sync",
        "Align StartPos activation with the level song position using a configurable offset.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("mode", "Sync Mode", {"Nearest Beat", "Song Offset", "StartPos Offset"}, "Nearest Beat"),
         intSetting("offset-ms", "Timing Offset", 0, -2000, 2000, 10, "ms"),
         intSetting("tolerance-ms", "Snap Tolerance", 50, 5, 500, 5, "ms")},
        {"startpos", "practice", "music", "sync"}));

    add(module("startpos.state-inspector", "StartPos State Inspector",
        "Inspect the reconstructed state captured or rebuilt for a StartPos.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("show-position", "Show Position", true),
         boolSetting("show-velocity", "Show Velocity", true),
         boolSetting("show-gravity", "Show Gravity", true),
         boolSetting("show-gamemode", "Show Gamemode", true),
         boolSetting("show-speed", "Show Speed", true),
         boolSetting("show-dual", "Show Dual State", true),
         choiceSetting("position", "Inspector Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Top Right")},
        {"startpos", "practice", "inspector", "debug"}));

    add(module("startpos.gamemode-reconstruction", "StartPos Gamemode Reconstruction",
        "Rebuild the player's gamemode when loading a StartPos so the icon and physics mode match the saved point.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("enabled", "Enable Reconstruction", true),
         choiceSetting("source", "Reconstruction Source", {"Saved State", "Level Objects", "Auto"}, "Auto"),
         choiceSetting("fallback", "Fallback Gamemode", {"Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"}, "Cube")},
        {"startpos", "practice", "gamemode", "reconstruction"}));

    add(module("startpos.gravity-reconstruction", "StartPos Gravity Reconstruction",
        "Rebuild the player's gravity direction when loading a StartPos so upside-down sections resume correctly.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("enabled", "Enable Reconstruction", true),
         choiceSetting("fallback", "Fallback Gravity", {"Down", "Up"}, "Down"),
         floatSetting("scan-radius", "Gravity Portal Scan Radius", 180.0, 16.0, 1200.0, 16.0, "px")},
        {"startpos", "practice", "gravity", "reconstruction"}));

    add(module("startpos.speed-reconstruction", "StartPos Speed Reconstruction",
        "Rebuild the player's speed multiplier when loading a StartPos so speed portals and triggers are respected.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("enabled", "Enable Reconstruction", true),
         floatSetting("fallback-speed", "Fallback Speed Multiplier", 1.0, 0.5, 5.0, 0.05, "x"),
         floatSetting("scan-radius", "Speed Portal Scan Radius", 180.0, 16.0, 1200.0, 16.0, "px"),
         boolSetting("include-trigger-speeds", "Include Trigger Speeds", true)},
        {"startpos", "practice", "speed", "reconstruction"}));

    add(module("startpos.dual-reconstruction", "StartPos Dual Reconstruction",
        "Rebuild the second player's placement and dual state when loading a StartPos from a dual section.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("enabled", "Enable Reconstruction", true),
         choiceSetting("placement", "Second Player Placement", {"Saved State", "Mirror X", "Offset"}, "Saved State"),
         intSetting("offset-x", "Player 2 X Offset", 0, -2000, 2000, 10, "px"),
         intSetting("offset-y", "Player 2 Y Offset", 0, -2000, 2000, 10, "px")},
        {"startpos", "practice", "dual", "reconstruction"}));

    add(module("startpos.trigger-reconstruction", "StartPos Trigger Reconstruction",
        "Replay colour, mode and speed triggers up to the selected StartPos so the level state matches the saved point.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("enabled", "Enable Reconstruction", true),
         intSetting("lookback-ticks", "Trigger Lookback", 240, 1, 100000, 10, "ticks"),
         boolSetting("include-color-triggers", "Include Colour Triggers", true),
         boolSetting("include-move-triggers", "Include Move Triggers", false)},
        {"startpos", "practice", "trigger", "reconstruction"}));

    add(module("startpos.automatic-sections", "Automatic Practice Sections",
        "Create evenly spaced practice sections and StartPos entries automatically for long levels.",
        Category::StartPositions, Classification::Yellow, false,
        {boolSetting("enabled", "Enable Automatic Sections", true),
         intSetting("section-length", "Section Length", 1000, 100, 10000, 50, "px"),
         intSetting("max-sections", "Maximum Sections", 64, 1, 512, 1),
         intSetting("overlap", "Section Overlap", 32, 0, 500, 8, "px")},
        {"startpos", "practice", "sections", "automatic"}));

    add(module("startpos.keybinds", "Custom StartPos Keybinds",
        "Dedicated keybinds for previous, next, selector, random and temporary StartPos actions.",
        Category::StartPositions, Classification::Yellow, false,
        {choiceSetting("scheme", "Keybind Scheme", {"Default", "Compact", "Numpad", "Custom"}, "Default"),
         choiceSetting("previous-key", "Previous StartPos Key", {"Z", "Q", ",", "Left Arrow"}, "Z"),
         choiceSetting("next-key", "Next StartPos Key", {"X", "E", ".", "Right Arrow"}, "X"),
         choiceSetting("select-key", "Open Selector Key", {"Tab", "S", "Enter", "Backslash"}, "Tab"),
         choiceSetting("random-key", "Random StartPos Key", {"G", "F8", "B", "None"}, "F8")},
        {"startpos", "practice", "keybinds"}));
}

} // namespace pulse::catalog
