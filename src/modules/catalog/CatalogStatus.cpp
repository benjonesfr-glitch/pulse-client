#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Status and statistics readouts (expansion spec section 27).
// Every module here only observes, formats and displays values that already
// exist in the client; none of them mutate gameplay state, so all stay GREEN
// and are off by default so they never duplicate the existing HUD overlay.
void registerCatalogStatus(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    const std::vector<std::string> corners = {"Top Left", "Top Right", "Bottom Left", "Bottom Right"};

    // Live status readouts -------------------------------------------------

    add(module("status.fps-counter", "FPS Counter",
        "Show the current presented frames per second as an on-screen label, sampled over a short rolling window. Read-only.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 0, 0, 2, 1, {}, "Digits shown after the decimal point."),
         intSetting("window-ms", "Sample Window", 500, 100, 5000, 100, "ms"),
         boolSetting("show-average", "Show Window Average", false)},
        {"status", "fps", "label", "readout"}));

    add(module("status.frame-time", "Frame Time",
        "Show the current frame duration in milliseconds alongside the rolling average and peak for the sample window. Read-only.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 2, 0, 3, 1),
         intSetting("window-ms", "Sample Window", 1000, 100, 5000, 100, "ms"),
         boolSetting("show-peak", "Show Window Peak", true)},
        {"status", "frame time", "frametime", "label", "readout"}));

    add(module("status.tps-display", "TPS Display",
        "Show observed simulation ticks per second against the 240 Hz reference and flag drift when samples fall short. Read-only.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("window-ms", "Sample Window", 1000, 100, 5000, 100, "ms"),
         boolSetting("show-drift", "Show Drift From 240 Hz", true)},
        {"status", "tps", "ticks", "label", "readout"}));

    add(module("status.frame-counter", "Frame Counter",
        "Count rendered frames for the current level session and show the running total as a label. Read-only.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("reset-on-restart", "Reset Each Attempt", false),
         boolSetting("show-total", "Show Session Total", false)},
        {"status", "frames", "label", "counter"}));

    add(module("status.tick-counter", "Tick Counter",
        "Count simulation ticks for the current attempt on the 240 Hz tick clock. Read-only.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("reset-on-restart", "Reset Each Attempt", true),
         boolSetting("show-session-total", "Show Session Total", false)},
        {"status", "ticks", "label", "counter"}));

    add(module("status.memory-usage", "Memory Usage",
        "Show the client's process working set and tracked allocation total as a live readout. Uses OS process counters.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("sample-ms", "Sample Interval", 500, 100, 5000, 100, "ms"),
         boolSetting("show-peak", "Show Session Peak", true)},
        {"status", "memory", "ram", "label", "readout"}));

    add(module("status.cpu-usage", "CPU Usage",
        "Show process CPU usage as a percentage of one core, sampled from OS process counters. Read-only.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("sample-ms", "Sample Interval", 500, 100, 5000, 100, "ms"),
         boolSetting("show-peak", "Show Session Peak", false)},
        {"status", "cpu", "label", "readout"}));

    add(module("status.gpu-usage", "GPU Usage",
        "Show GPU utilization when the graphics backend exposes counters; displays an explicit unavailable notice otherwise.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-vram", "Show VRAM Usage", true)},
        {"status", "gpu", "vram", "label", "readout"}));

    add(module("status.object-count", "Object Count",
        "Show the number of objects in the loaded level and how many are currently active on screen.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-active", "Show Active Count", true)},
        {"status", "objects", "level", "label", "readout"}));

    add(module("status.input-state", "Input State",
        "Show which gameplay inputs (hold, left, right, jump) are currently pressed.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("style", "Style", {"Text", "Indicators"}, "Text")},
        {"status", "input", "keys", "label", "readout"}));

    add(module("status.recording-state", "Recording State",
        "Show whether attempt recording is active, paused or idle, with the number of saved replays for the level.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-replay-count", "Show Saved Replay Count", true)},
        {"status", "recording", "replay", "label", "readout"}));

    add(module("status.playback-state", "Playback State",
        "Show whether replay playback is active, with elapsed playback time and progress.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-progress", "Show Playback Progress", true)},
        {"status", "playback", "replay", "label", "readout"}));

    add(module("status.assisted-session-state", "Assisted Session State",
        "Show the current session integrity classification (Unassisted or Assisted) and which modules are latched into the attempt.",
        Category::Status, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-latched-modules", "Show Latched Modules", true)},
        {"status", "integrity", "assisted", "label", "readout"}));

    // Statistics readouts --------------------------------------------------

    add(module("stats.cps-counter", "CPS Counter",
        "Show live clicks per second for the current attempt, updated on every click window.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("window-ms", "Sample Window", 1000, 250, 5000, 250, "ms"),
         intSetting("precision", "Decimals", 0, 0, 2, 1)},
        {"stats", "cps", "clicks", "label"}));

    add(module("stats.average-cps", "Average CPS",
        "Show the mean clicks per second across the selected observation scope.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("scope", "Scope", {"Session", "Level", "Attempt"}, "Session"),
         intSetting("precision", "Decimals", 1, 0, 2, 1)},
        {"stats", "cps", "clicks", "average", "label"}));

    add(module("stats.maximum-cps", "Maximum CPS",
        "Show the highest CPS burst recorded in the selected observation scope.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("scope", "Scope", {"Session", "Level", "Attempt"}, "Session"),
         boolSetting("show-timestamp", "Show When Recorded", false)},
        {"stats", "cps", "clicks", "peak", "label"}));

    add(module("stats.current-percentage", "Current Percentage",
        "Show the live level progress percentage for the current attempt.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 2, 0, 3, 1),
         boolSetting("show-bar", "Show Mini Progress Bar", false)},
        {"stats", "progress", "percentage", "label"}));

    add(module("stats.best-percentage", "Best Percentage",
        "Show the best progress reached in the current level, counting unassisted runs only.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 2, 0, 3, 1),
         boolSetting("show-delta", "Show Delta From Current", true)},
        {"stats", "progress", "best", "label"}));

    add(module("stats.best-run", "Best Run",
        "Show the longest run without a death in the current level, measured by duration, clicks or both.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("metric", "Metric", {"Duration", "Clicks", "Both"}, "Both")},
        {"stats", "run", "best", "label"}));

    add(module("stats.current-run", "Current Run",
        "Show elapsed time and clicks since the last death in the current attempt.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-clicks", "Show Run Clicks", true)},
        {"stats", "run", "current", "label"}));

    add(module("stats.attempts", "Attempts",
        "Show the attempt count for the current level and the total across the session.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-session-total", "Show Session Total", true)},
        {"stats", "attempts", "label"}));

    add(module("stats.session-attempts", "Session Attempts",
        "Show the total attempts started since the client session began, separated by assistance class.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-assisted-separately", "Separate Assisted Attempts", true)},
        {"stats", "attempts", "session", "label"}));

    add(module("stats.jumps", "Jumps",
        "Show the number of jumps performed in the current attempt and the session total.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-session-total", "Show Session Total", true)},
        {"stats", "jumps", "label"}));

    add(module("stats.deaths", "Deaths",
        "Show the number of deaths in the current level and the session total.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-session-total", "Show Session Total", true)},
        {"stats", "deaths", "label"}));

    add(module("stats.practice-accuracy", "Practice Accuracy",
        "Show the share of practice attempts that ended in a successful checkpoint pass or completion; hides the value and shows an unavailable notice below the sample floor.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 1, 0, 2, 1),
         intSetting("min-samples", "Minimum Samples", 5, 1, 100, 1, "attempts", "Below this sample count the label reads unavailable instead of estimating.")},
        {"stats", "practice", "accuracy", "label"}));

    add(module("stats.practice-deaths", "Practice Deaths",
        "Show deaths recorded while in practice mode, tracked separately from normal attempts.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-share", "Show Share Of Deaths", true)},
        {"stats", "practice", "deaths", "label"}));

    add(module("stats.noclip-accuracy", "Noclip Accuracy",
        "Show the percentage of no-clip frames survived without contacting a hazard while no-clip is active.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 2, 0, 2, 1),
         intSetting("window-frames", "Sample Window", 600, 60, 3600, 60, "frames")},
        {"stats", "noclip", "accuracy", "label"}));

    add(module("stats.noclip-deaths", "Noclip Deaths",
        "Show hazard contacts counted while no-clip practice is active.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-share", "Show Share Of Contacts", true)},
        {"stats", "noclip", "deaths", "label"}));

    add(module("stats.level-time", "Level Time",
        "Show time spent in the current level during this session.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-milliseconds", "Show Milliseconds", false)},
        {"stats", "time", "level", "label"}));

    add(module("stats.session-time", "Session Time",
        "Show total time spent in gameplay since the session began, excluding menus and pause by default.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("include-pause", "Include Pause Time", false)},
        {"stats", "time", "session", "label"}));

    add(module("stats.total-playtime", "Total Playtime",
        "Show lifetime play time stored in the local profile across all sessions.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-sessions", "Show Session Count", true)},
        {"stats", "time", "playtime", "profile", "label"}));

    add(module("stats.clock", "Clock",
        "Show the local system clock as a label.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("format", "Clock Format", {"24 Hour", "12 Hour"}, "24 Hour"),
         boolSetting("show-seconds", "Show Seconds", true)},
        {"stats", "clock", "time", "label"}));

    add(module("stats.date", "Date",
        "Show the current local date in a chosen layout.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("format", "Date Format", {"ISO (YYYY-MM-DD)", "US (MM/DD/YYYY)", "EU (DD/MM/YYYY)", "Long"}, "ISO (YYYY-MM-DD)")},
        {"stats", "date", "calendar", "label"}));

    add(module("stats.level-name", "Level Name",
        "Show the name of the current level as a label.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("truncate-long", "Truncate Long Names", true),
         intSetting("max-length", "Maximum Length", 32, 8, 80, 1, "chars")},
        {"stats", "level", "name", "label"}));

    add(module("stats.level-id", "Level ID",
        "Show the level ID, or a Local label for levels without a server ID.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("label-local", "Label Local Levels", true)},
        {"stats", "level", "id", "label"}));

    add(module("stats.creator-name", "Creator Name",
        "Show the name of the level's creator as a label.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-verified", "Show Verified Badge", true)},
        {"stats", "level", "creator", "label"}));

    add(module("stats.song-name", "Song Name",
        "Show the song title and artist for the current level.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("format", "Format", {"Title", "Title - Artist", "Artist - Title"}, "Title - Artist")},
        {"stats", "song", "audio", "label"}));

    add(module("stats.song-time", "Song Time",
        "Show elapsed and total song time for the current level.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-total", "Show Total Duration", true),
         boolSetting("show-milliseconds", "Show Milliseconds", false)},
        {"stats", "song", "time", "label"}));

    add(module("stats.song-progress", "Song Progress",
        "Show how far the level's song has played as a percentage.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 1, 0, 3, 1)},
        {"stats", "song", "progress", "label"}));

    add(module("stats.current-position", "Current Position",
        "Show the player's world position (X, Y) in level units.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("axes", "Axes", {"Both", "X Only", "Y Only"}, "Both"),
         intSetting("precision", "Decimals", 0, 0, 2, 1)},
        {"stats", "position", "player", "physics", "label"}));

    add(module("stats.current-velocity", "Current Velocity",
        "Show the player's instantaneous velocity components in units per second.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("axes", "Axes", {"Both", "X Only", "Y Only"}, "Both"),
         intSetting("precision", "Decimals", 1, 0, 3, 1)},
        {"stats", "velocity", "player", "physics", "label"}));

    add(module("stats.current-rotation", "Current Rotation",
        "Show the player's visual rotation in degrees, normalized to the 0-360 range.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         intSetting("precision", "Decimals", 1, 0, 3, 1)},
        {"stats", "rotation", "player", "physics", "label"}));

    add(module("stats.current-gravity", "Current Gravity",
        "Show whether gravity is currently normal or inverted.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("style", "Style", {"Text", "Indicator"}, "Text")},
        {"stats", "gravity", "player", "physics", "label"}));

    add(module("stats.current-gamemode", "Current Gamemode",
        "Show the active gamemode: cube, ship, ball, UFO, wave, robot, spider or swing.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("casing", "Label Case", {"Title Case", "Uppercase", "Lowercase"}, "Title Case")},
        {"stats", "gamemode", "player", "label"}));

    add(module("stats.current-speed", "Current Speed",
        "Show the active speed multiplier (0.5x to 4x) while playing.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         choiceSetting("style", "Style", {"Multiplier", "Name", "Both"}, "Both")},
        {"stats", "speed", "player", "label"}));

    add(module("stats.current-startpos", "Current StartPos",
        "Show the StartPos object the attempt started from, or Level Start when none was used.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-coordinates", "Show Coordinates", false)},
        {"stats", "startpos", "player", "label"}));

    add(module("stats.current-checkpoint", "Current Checkpoint",
        "Show the index and percentage of the last checkpoint reached in practice mode.",
        Category::Statistics, Classification::Green, false,
        {choiceSetting("position", "Position", corners, "Top Left"),
         boolSetting("show-percentage", "Show Checkpoint Percentage", true),
         intSetting("precision", "Decimals", 0, 0, 2, 1)},
        {"stats", "checkpoint", "practice", "label"}));
}

} // namespace pulse::catalog
