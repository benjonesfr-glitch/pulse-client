#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Replay (section 25), Macro Studio (section 26) and Frame
// Correction (section 17).
//
// Replay recording, library management, metadata and ghost overlays are Green.
// Anything that drives input playback, edits recorded inputs or simulates a
// corrected replay is Purple (replay/TAS) and stays off by default.
// `replay.auto-record` and `replay.playback` are registered in CatalogCore and
// are deliberately not repeated here (section 25 "Automatic Recording" and
// "Play").
//
// Corrections are confined to replay editing and isolated playback: no module
// here modifies a live attempt, a verified run or a submitted score.
void registerCatalogReplay(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    // -----------------------------------------------------------------------
    // Section 25 - Replay and bot modules
    // -----------------------------------------------------------------------

    add(module("replay.record", "Record",
        "Capture input presses and releases with tick timestamps for the current attempt or session. Passive recording; gameplay is untouched.",
        Category::Replay, Classification::Green, false,
        {choiceSetting("mode", "Record Mode", {"Attempt", "Session", "Manual"}, "Attempt", "Attempt keeps only the current try; Session spans until stopped; Manual starts and stops by hand."),
         boolSetting("include-inputs", "Record Input Events", true),
         boolSetting("include-metadata", "Capture Level Metadata", true)},
        {"replay", "record", "capture"}));

    add(module("replay.pause", "Pause",
        "Freeze replay playback at the current tick while keeping the loaded recording and playback state ready to resume.",
        Category::Replay, Classification::Purple, false,
        {boolSetting("freeze-simulation", "Freeze Simulation While Paused", true),
         boolSetting("show-overlay", "Show Paused Overlay", true)},
        {"replay", "playback", "pause"}));

    add(module("replay.resume", "Resume",
        "Continue replay playback from the exact tick or checkpoint where Pause stopped it, restoring inputs that are still held.",
        Category::Replay, Classification::Purple, false,
        {choiceSetting("resume-mode", "Resume From", {"Exact Tick", "Checkpoint", "Start"}, "Exact Tick"),
         boolSetting("restore-held-inputs", "Restore Held Inputs", true)},
        {"replay", "playback", "resume"}));

    add(module("replay.stop", "Stop",
        "End replay playback cleanly, releasing synthesized inputs and optionally saving the partial run.",
        Category::Replay, Classification::Purple, false,
        {boolSetting("return-to-start", "Return to Start On Stop", false),
         boolSetting("keep-final-position", "Keep Final Position", true),
         boolSetting("autosave-partial", "Save Partial Recording", false)},
        {"replay", "playback", "stop"}));

    add(module("replay.restart-playback", "Restart Playback",
        "Restart the loaded replay from tick zero in one action, resetting attempt state so the same inputs run again.",
        Category::Replay, Classification::Purple, false,
        {boolSetting("reset-attempt-state", "Reset Attempt State", true),
         boolSetting("count-restarts", "Count Restarts", true)},
        {"replay", "playback", "restart"}));

    add(module("replay.save", "Save Recording",
        "Save the current recording to the replay library using the existing non-overwriting save path.",
        Category::Replay, Classification::Green, false,
        {boolSetting("auto-save-on-completion", "Save On Completion", true),
         boolSetting("keep-origin-flags", "Keep Origin Flags", true),
         boolSetting("include-corrected-events", "Include Corrected Events", true)},
        {"replay", "save", "library"}));

    add(module("replay.save-as", "Save As",
        "Save a copy of the recording under a new name and generated identifier without overwriting the source entry.",
        Category::Replay, Classification::Green, false,
        {boolSetting("prompt-for-name", "Prompt For Name", true),
         boolSetting("copy-tags", "Copy Tags", true),
         boolSetting("preserve-timestamps", "Preserve Timestamps", false)},
        {"replay", "save", "copy"}));

    add(module("replay.load", "Load Recording",
        "Load a recorded replay from the library, verifying checksum, format version and event validity before use.",
        Category::Replay, Classification::Green, false,
        {boolSetting("verify-checksum", "Verify Checksum", true),
         boolSetting("reject-newer-version", "Reject Newer Versions", true),
         boolSetting("load-metadata", "Load Metadata", true)},
        {"replay", "load", "library"}));

    add(module("replay.delete", "Delete Recording",
        "Remove a recording from the library by id, optionally keeping a backup copy first.",
        Category::Replay, Classification::Green, false,
        {boolSetting("confirm", "Confirm Before Delete", true),
         boolSetting("move-to-backup", "Move To Backup", true)},
        {"replay", "delete", "library"}));

    add(module("replay.duplicate", "Duplicate Recording",
        "Create an independent copy of a recording with a fresh id, preserving events and metadata.",
        Category::Replay, Classification::Green, false,
        {boolSetting("copy-tags", "Copy Tags", true),
         boolSetting("copy-notes", "Copy Notes", true),
         boolSetting("reset-timestamps", "Reset Timestamps", false)},
        {"replay", "duplicate", "library"}));

    add(module("replay.library", "Recording Library",
        "Browse saved recordings with level, creator, duration and timestamp details and sortable listing views.",
        Category::Replay, Classification::Green, false,
        {intSetting("max-entries", "Maximum Entries", 1000, 100, 100000, 100, "entries"),
         choiceSetting("sort", "Sort By", {"Name", "Level", "Created", "Modified", "Duration"}, "Modified"),
         boolSetting("show-thumbnails", "Show Thumbnails", true)},
        {"replay", "library", "browser"}));

    add(module("replay.folders", "Recording Folders",
        "Group library recordings into folders for per-level or per-project organisation without moving files off the library format.",
        Category::Replay, Classification::Green, false,
        {boolSetting("folders-enabled", "Enable Folders", true),
         intSetting("max-depth", "Maximum Folder Depth", 4, 1, 8, 1, "levels"),
         boolSetting("auto-folder-by-level", "Auto-Folder By Level", false)},
        {"replay", "library", "folders"}));

    add(module("replay.search", "Recording Search",
        "Filter the recording library by name, level, tag or notes with fuzzy matching and a bounded result list.",
        Category::Replay, Classification::Green, false,
        {boolSetting("fuzzy", "Fuzzy Matching", true),
         boolSetting("search-tags", "Search Tags", true),
         boolSetting("search-notes", "Search Notes", false),
         intSetting("result-limit", "Result Limit", 64, 1, 512, 1, "entries")},
        {"replay", "library", "search"}));

    add(module("replay.tags", "Recording Tags",
        "Attach short tags to recordings for filtering and organisation, with bounded tag count and tag length.",
        Category::Replay, Classification::Green, false,
        {intSetting("max-tags", "Maximum Tags Per Recording", 64, 1, 64, 1, "tags"),
         intSetting("max-tag-length", "Maximum Tag Length", 32, 4, 64, 1, "chars"),
         boolSetting("suggest-existing", "Suggest Existing Tags", true)},
        {"replay", "library", "tags"}));

    add(module("replay.speed", "Replay Speed",
        "Play a replay at a chosen speed multiplier for fast review or slow-motion inspection. Isolated replay playback only.",
        Category::Replay, Classification::Purple, false,
        {floatSetting("speed", "Playback Speed", 1.0, 0.1, 4.0, 0.05, "x"),
         boolSetting("preserve-pitch", "Preserve Audio Pitch", true),
         boolSetting("smooth", "Smooth Speed Changes", false)},
        {"replay", "playback", "speed"}));

    add(module("replay.frame-step", "Replay Frame Step",
        "Advance replay playback one simulation tick at a time so precise press and release timing can be inspected.",
        Category::Replay, Classification::Purple, false,
        {intSetting("step-ticks", "Step Size", 1, 1, 240, 1, "ticks"),
         boolSetting("pause-on-step", "Pause On Step", true),
         boolSetting("show-tick-overlay", "Show Tick Overlay", true)},
        {"replay", "playback", "step"}));

    add(module("replay.timeline", "Replay Timeline",
        "Show a scrub-friendly playback timeline of the loaded recording with event markers and a moving playhead.",
        Category::Replay, Classification::Purple, false,
        {intSetting("height", "Timeline Height", 120, 48, 400, 4, "px"),
         boolSetting("show-events", "Show Event Markers", true),
         boolSetting("show-markers", "Show Bookmarks", true),
         boolSetting("follow-playback", "Follow Playback", true)},
        {"replay", "playback", "timeline"}));

    add(module("replay.start-position", "Replay Start Position",
        "Begin replay playback at a chosen tick instead of tick zero, snapping to the nearest event when requested.",
        Category::Replay, Classification::Purple, false,
        {intSetting("start-tick", "Start Tick", 0, 0, 5000000, 1, "ticks"),
         boolSetting("snap-to-event", "Snap To Nearest Event", true)},
        {"replay", "playback", "range"}));

    add(module("replay.end-position", "Replay End Position",
        "Stop replay playback at a chosen tick instead of the recording end so a single section can be reviewed.",
        Category::Replay, Classification::Purple, false,
        {intSetting("end-tick", "End Tick", 0, 0, 5000000, 1, "ticks"),
         boolSetting("stop-at-end", "Stop At End Tick", true)},
        {"replay", "playback", "range"}));

    add(module("replay.loop", "Replay Loop",
        "Repeat replay playback a fixed number of times or indefinitely for repetitive section practice.",
        Category::Replay, Classification::Purple, false,
        {intSetting("loop-count", "Loop Count", 0, 0, 999, 1, "loops", "0 loops forever."),
         choiceSetting("loop-mode", "Loop Range", {"Full Recording", "Selected Section"}, "Full Recording"),
         boolSetting("seamless", "Seamless Restart", false)},
        {"replay", "playback", "loop"}));

    add(module("replay.section", "Replay Section",
        "Play only a bounded section of a replay in isolated practice so one passage can be drilled without running the full attempt.",
        Category::Replay, Classification::Purple, false,
        {intSetting("start-tick", "Section Start", 0, 0, 5000000, 1, "ticks"),
         intSetting("end-tick", "Section End", 0, 0, 5000000, 1, "ticks"),
         boolSetting("loop-section", "Loop Section", false),
         boolSetting("isolated-practice", "Isolated Practice Mode", true)},
        {"replay", "playback", "section"}));

    add(module("replay.comparison", "Replay Comparison",
        "Play two recordings side by side, synchronized or independent, with input timing and hold differences highlighted.",
        Category::Replay, Classification::Purple, false,
        {choiceSetting("sync", "Playback Sync", {"Synchronized", "Independent"}, "Synchronized"),
         boolSetting("show-timing-diff", "Show Timing Differences", true),
         boolSetting("show-hold-diff", "Show Hold Differences", true)},
        {"replay", "comparison", "analysis"}));

    add(module("replay.ghost", "Replay Ghost",
        "Overlay a translucent ghost that follows a recorded replay during practice. Visual only; does not inject inputs.",
        Category::Replay, Classification::Green, false,
        {intSetting("opacity", "Ghost Opacity", 50, 0, 100, 1, "%"),
         choiceSetting("color", "Ghost Color", {"Blue", "Green", "Red", "White"}, "Blue"),
         boolSetting("show-trail", "Show Trail", true),
         intSetting("trail-length", "Trail Length", 30, 1, 240, 1, "ticks")},
        {"replay", "ghost", "overlay"}));

    add(module("replay.multiple-ghosts", "Multiple Ghosts",
        "Render several recorded ghosts at once, each labelled and offset so runs can be compared visually.",
        Category::Replay, Classification::Green, false,
        {intSetting("max-ghosts", "Maximum Ghosts", 4, 1, 16, 1, "ghosts"),
         boolSetting("stack-offsets", "Stack Overlapping Ghosts", true),
         boolSetting("label-ghosts", "Label Each Ghost", true),
         boolSetting("best-run-only", "Best Run Only", false)},
        {"replay", "ghost", "overlay"}));

    add(module("replay.dual-recording", "Dual Recording",
        "Record both players independently in dual mode, keeping per-player event tracks and hold state separated.",
        Category::Replay, Classification::Green, false,
        {boolSetting("capture-both-players", "Capture Both Players", true),
         boolSetting("separate-tracks", "Separate Player Tracks", true),
         boolSetting("require-dual-mode", "Only In Dual Mode", true)},
        {"replay", "record", "dual"}));

    add(module("replay.platformer-recording", "Platformer Recording",
        "Capture platformer inputs and holds accurately for platformer levels, including long holds and checkpoint crossings.",
        Category::Replay, Classification::Green, false,
        {boolSetting("record-platformer", "Record Platformer Inputs", true),
         boolSetting("record-checkpoints", "Record Checkpoint Markers", true),
         boolSetting("record-holds", "Record Hold Durations", true)},
        {"replay", "record", "platformer"}));

    add(module("replay.metadata", "Replay Metadata",
        "Store and display replay metadata: level identity, creator, fingerprint, duration, timestamps, notes and tags.",
        Category::Replay, Classification::Green, false,
        {boolSetting("capture-level-info", "Capture Level Info", true),
         boolSetting("capture-session-flags", "Capture Session Flags", true),
         boolSetting("capture-simulation-settings", "Capture Simulation Settings", true),
         boolSetting("allow-notes", "Allow Notes", true)},
        {"replay", "metadata"}));

    add(module("replay.duration", "Recording Duration",
        "Report the duration of a recording in ticks, seconds or a formatted clock string.",
        Category::Replay, Classification::Green, false,
        {choiceSetting("format", "Duration Format", {"mm:ss", "mm:ss.mmm", "ticks"}, "mm:ss.mmm"),
         boolSetting("show-ticks", "Show Ticks", true)},
        {"replay", "metadata", "duration"}));

    add(module("replay.event-count", "Input Event Count",
        "Count recorded input events with a per-player and press/release breakdown for the current recording.",
        Category::Replay, Classification::Green, false,
        {boolSetting("show-presses", "Show Presses", true),
         boolSetting("show-releases", "Show Releases", true),
         boolSetting("show-per-player", "Show Per-Player Breakdown", true)},
        {"replay", "metadata", "count"}));

    add(module("replay.desync-detection", "Replay Desync Detection",
        "Compare replay playback against recorded state hashes at a fixed interval and report the first divergent tick.",
        Category::Replay, Classification::Green, false,
        {boolSetting("compare-state-hash", "Compare State Hashes", true),
         intSetting("check-interval", "Check Interval", 60, 1, 2400, 1, "ticks"),
         floatSetting("max-drift", "Maximum Position Drift", 0.5, 0.0, 10.0, 0.01, "units")},
        {"replay", "playback", "desync"}));

    add(module("replay.state-verification", "Replay State Verification",
        "Verify playback position, velocity and gravity stay within tolerance of the recorded reference state.",
        Category::Replay, Classification::Green, false,
        {boolSetting("verify-position", "Verify Position", true),
         boolSetting("verify-velocity", "Verify Velocity", true),
         boolSetting("verify-gravity", "Verify Gravity", true),
         floatSetting("position-epsilon", "Position Epsilon", 0.01, 0.0, 10.0, 0.01, "units")},
        {"replay", "playback", "verification"}));

    add(module("replay.recovery", "Recording Recovery",
        "Write a crash journal while recording and recover unfinished recordings on the next start without losing the source.",
        Category::Replay, Classification::Green, false,
        {boolSetting("crash-journal", "Crash Journal", true),
         intSetting("autosave-interval", "Autosave Interval", 5, 1, 120, 1, "s"),
         boolSetting("recover-on-start", "Recover On Start", true),
         boolSetting("keep-corrupt-journals", "Keep Corrupt Journals", true)},
        {"replay", "recovery", "journal"}));

    add(module("replay.import", "Replay Import",
        "Import a replay file into the library under a fresh non-colliding id after full format validation.",
        Category::Replay, Classification::Green, false,
        {boolSetting("validate-on-import", "Validate On Import", true),
         boolSetting("generate-new-id", "Generate New Id", true),
         boolSetting("import-metadata", "Import Metadata", true)},
        {"replay", "import", "library"}));

    add(module("replay.export", "Replay Export",
        "Export a recording to a standalone replay file or JSON summary with correction origin flags preserved.",
        Category::Replay, Classification::Green, false,
        {choiceSetting("format", "Export Format", {"Pulse Binary (.pulse)", "JSON Summary"}, "Pulse Binary (.pulse)"),
         boolSetting("include-metadata", "Include Metadata", true),
         boolSetting("include-correction-origin", "Include Correction Origin", true)},
        {"replay", "export", "library"}));

    add(module("replay.compatibility", "Replay Compatibility Checker",
        "Check format version, level fingerprint and client version before loading or playing a recording.",
        Category::Replay, Classification::Green, false,
        {boolSetting("check-format-version", "Check Format Version", true),
         boolSetting("check-level-fingerprint", "Check Level Fingerprint", true),
         boolSetting("check-client-version", "Check Client Version", false),
         boolSetting("block-incompatible", "Block Incompatible Replays", true)},
        {"replay", "compatibility", "validation"}));

    add(module("replay.version-history", "Recording Version History",
        "Keep bounded version snapshots of each recording and show differences between saved revisions.",
        Category::Replay, Classification::Green, false,
        {intSetting("max-snapshots", "Maximum Snapshots", 32, 1, 256, 1, "snapshots"),
         boolSetting("auto-snapshot", "Auto-Snapshot On Save", true),
         boolSetting("show-diffs", "Show Version Differences", true)},
        {"replay", "history", "library"}));

    add(module("replay.open-folder", "Open Recording Folder",
        "Open the replay library directory in the system file browser, optionally selecting the active recording.",
        Category::Replay, Classification::Green, false,
        {boolSetting("select-file", "Select Active Recording", true),
         boolSetting("create-if-missing", "Create Directory If Missing", true)},
        {"replay", "library", "folder"}));

    add(module("replay.to-video", "Replay to Video",
        "Render a replay into a video file with configurable resolution, frame rate and bitrate, optionally mixing click sounds.",
        Category::Replay, Classification::Green, false,
        {choiceSetting("resolution", "Resolution", {"1080p", "1440p", "4K", "Custom"}, "1080p"),
         intSetting("fps", "Frame Rate", 60, 1, 240, 1, "FPS"),
         intSetting("bitrate", "Bitrate", 12000, 1000, 100000, 500, "kbps"),
         boolSetting("render-ghosts", "Render Ghosts", true),
         boolSetting("mix-clicks", "Mix Click Sounds", false)},
        {"replay", "video", "render"}));

    // -----------------------------------------------------------------------
    // Section 26 - Macro Studio
    // -----------------------------------------------------------------------

    add(module("macro.full-timeline", "Full Timeline",
        "Show the complete timeline view with all player tracks, input blocks and a playhead you can scrub.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("show-all-tracks", "Show All Tracks", true),
         intSetting("visible-ticks", "Visible Window", 480, 60, 2400, 60, "ticks"),
         boolSetting("snap-playhead", "Snap Playhead To Events", true)},
        {"macro", "timeline", "studio"}));

    add(module("macro.tick-ruler", "Tick Ruler",
        "Draw a tick-accurate ruler above the timeline with labelled major divisions for frame-perfect placement.",
        Category::MacroStudio, Classification::Green, false,
        {intSetting("major-step", "Major Step", 30, 1, 480, 1, "ticks"),
         boolSetting("show-labels", "Show Labels", true)},
        {"macro", "timeline", "ruler"}));

    add(module("macro.frame-ruler", "Frame Ruler",
        "Draw a frame-based ruler derived from the configured frame rate alongside simulation ticks.",
        Category::MacroStudio, Classification::Green, false,
        {intSetting("frame-rate", "Frame Rate", 60, 30, 240, 1, "FPS"),
         boolSetting("show-labels", "Show Labels", true)},
        {"macro", "timeline", "ruler"}));

    add(module("macro.percentage-ruler", "Percentage Ruler",
        "Draw a level-percentage ruler across the timeline for aligning edits with progress checkpoints.",
        Category::MacroStudio, Classification::Green, false,
        {intSetting("divisions", "Divisions", 10, 1, 100, 1, "marks"),
         boolSetting("show-labels", "Show Labels", true)},
        {"macro", "timeline", "ruler"}));

    add(module("macro.time-ruler", "Time Ruler",
        "Draw a wall-clock time ruler mapped from simulation ticks for aligning edits with music and video.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("show-milliseconds", "Show Milliseconds", true),
         intSetting("tick-rate", "Tick Rate", 240, 60, 1000, 1, "Hz")},
        {"macro", "timeline", "ruler"}));

    add(module("macro.player-one-track", "Player One Track",
        "Display the Player 1 input track with its own colour, height and visibility controls.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("visible", "Visible", true),
         intSetting("track-height", "Track Height", 48, 20, 200, 2, "px"),
         choiceSetting("color", "Track Color", {"Blue", "Cyan", "Green", "White"}, "Blue")},
        {"macro", "timeline", "player"}));

    add(module("macro.player-two-track", "Player Two Track",
        "Display the Player 2 input track with its own colour, height and visibility controls for dual recordings.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("visible", "Visible", true),
         intSetting("track-height", "Track Height", 48, 20, 200, 2, "px"),
         choiceSetting("color", "Track Color", {"Orange", "Pink", "Yellow", "White"}, "Orange")},
        {"macro", "timeline", "player", "dual"}));

    add(module("macro.input-blocks", "Input Blocks",
        "Render presses as editable blocks with optional button icons and configurable corner rounding.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("show-presses", "Show Presses", true),
         intSetting("corner-radius", "Corner Radius", 4, 0, 16, 1, "px"),
         boolSetting("show-button-icons", "Show Button Icons", true)},
        {"macro", "timeline", "blocks"}));

    add(module("macro.hold-duration-blocks", "Hold Duration Blocks",
        "Render the span between each press and its paired release as a hold-duration block with an optional duration label.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("show-holds", "Show Hold Blocks", true),
         boolSetting("show-duration-label", "Show Duration Label", true),
         intSetting("min-pixel-width", "Minimum Pixel Width", 2, 1, 20, 1, "px")},
        {"macro", "timeline", "hold"}));

    add(module("macro.press-markers", "Press Markers",
        "Draw distinct markers at every press event using a chosen shape and size.",
        Category::MacroStudio, Classification::Green, false,
        {choiceSetting("shape", "Marker Shape", {"Triangle", "Diamond", "Bar"}, "Triangle"),
         intSetting("size", "Marker Size", 8, 2, 32, 1, "px")},
        {"macro", "timeline", "marker"}));

    add(module("macro.release-markers", "Release Markers",
        "Draw distinct markers at every release event using a chosen shape and size.",
        Category::MacroStudio, Classification::Green, false,
        {choiceSetting("shape", "Marker Shape", {"Square", "Circle", "Bar"}, "Square"),
         intSetting("size", "Marker Size", 8, 2, 32, 1, "px")},
        {"macro", "timeline", "marker"}));

    add(module("macro.playback-cursor", "Playback Cursor",
        "Show a playhead cursor that follows timeline playback and labels the current tick.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("follow-playhead", "Follow Playhead", true),
         boolSetting("show-tick-label", "Show Tick Label", true),
         choiceSetting("style", "Cursor Style", {"Line", "Arrow", "Block"}, "Line")},
        {"macro", "timeline", "cursor"}));

    add(module("macro.timeline-zoom", "Timeline Zoom",
        "Zoom the timeline in and out around the cursor or playhead for precise event placement.",
        Category::MacroStudio, Classification::Green, false,
        {intSetting("default-zoom", "Default Zoom", 100, 10, 1000, 10, "%"),
         intSetting("zoom-step", "Zoom Step", 10, 1, 100, 1, "%"),
         boolSetting("zoom-at-cursor", "Zoom At Cursor", true)},
        {"macro", "timeline", "zoom"}));

    add(module("macro.timeline-scroll", "Timeline Scroll",
        "Scroll the timeline horizontally and vertically with configurable speed and optional smooth motion.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("smooth", "Smooth Scrolling", true),
         intSetting("scroll-speed", "Scroll Speed", 3, 1, 20, 1, "x"),
         boolSetting("invert", "Invert Scroll Direction", false)},
        {"macro", "timeline", "scroll"}));

    add(module("macro.minimap", "Minimap",
        "Show a compact overview of the whole recording with a viewport rectangle marking the visible range.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("visible", "Visible", true),
         intSetting("height", "Minimap Height", 32, 16, 128, 4, "px"),
         boolSetting("show-viewport", "Show Viewport", true)},
        {"macro", "timeline", "minimap"}));

    add(module("macro.selection-box", "Selection Box",
        "Drag a rectangle over the timeline to select events, with replace, add or subtract modes and optional snapping.",
        Category::MacroStudio, Classification::Green, false,
        {choiceSetting("mode", "Selection Mode", {"Replace", "Add", "Subtract"}, "Replace"),
         boolSetting("snap-to-events", "Snap To Events", true)},
        {"macro", "selection", "studio"}));

    add(module("macro.multi-selection", "Multi Selection",
        "Select multiple events across tracks and buttons for group edits, with optional similar-input selection.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("enabled", "Enable Multi Selection", true),
         boolSetting("select-by-track", "Select By Track", true),
         boolSetting("select-by-button", "Select By Button", true),
         boolSetting("select-similar", "Select Similar Inputs", false)},
        {"macro", "selection", "studio"}));

    add(module("macro.insert-click", "Insert Click",
        "Insert a new press event with a paired release at the selected tick, with configurable default player, button and hold.",
        Category::MacroStudio, Classification::Purple, false,
        {choiceSetting("default-button", "Default Button", {"Jump", "Left", "Right", "Down"}, "Jump"),
         choiceSetting("default-player", "Default Player", {"Player 1", "Player 2"}, "Player 1"),
         intSetting("default-hold", "Default Hold", 1, 1, 480, 1, "ticks"),
         boolSetting("snap-to-tick", "Snap To Tick", true)},
        {"macro", "edit", "insert"}));

    add(module("macro.delete-click", "Delete Click",
        "Delete the selected press and release events, optionally rippling later events to close the gap.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("ripple-delete", "Ripple Delete", false),
         boolSetting("confirm-bulk", "Confirm Bulk Deletes", true),
         intSetting("bulk-threshold", "Bulk Delete Threshold", 8, 2, 100, 1, "events")},
        {"macro", "edit", "delete"}));

    add(module("macro.move-click", "Move Click",
        "Move selected events by dragging while preserving relative spacing, optionally snapping to a tick grid and clamping at zero.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("preserve-spacing", "Preserve Relative Spacing", true),
         boolSetting("snap-to-grid", "Snap To Grid", true),
         intSetting("grid-step", "Grid Step", 1, 1, 240, 1, "ticks"),
         boolSetting("clamp-at-zero", "Clamp At Tick Zero", true)},
        {"macro", "edit", "move"}));

    add(module("macro.adjust-hold", "Adjust Hold",
        "Resize the hold between a press and its release by dragging, keeping release order valid and holds at least one tick long.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("min-hold", "Minimum Hold", 1, 1, 240, 1, "ticks"),
         intSetting("drag-step", "Drag Step", 1, 1, 30, 1, "ticks"),
         boolSetting("preserve-release-order", "Preserve Release Order", true)},
        {"macro", "edit", "hold"}));

    add(module("macro.adjust-release", "Adjust Release",
        "Move a release event independently while keeping it after its press and within the recording duration.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("min-hold", "Minimum Hold", 1, 1, 240, 1, "ticks"),
         boolSetting("clamp-to-duration", "Clamp To Duration", true)},
        {"macro", "edit", "release"}));

    add(module("macro.exact-timestamp", "Exact Timestamp Editing",
        "Set an exact tick value for selected events, optionally preserving paired hold lengths.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("tick", "Target Tick", 0, 0, 5000000, 1, "ticks"),
         boolSetting("apply-to-selection", "Apply To Selection", true),
         boolSetting("preserve-hold", "Preserve Hold", true)},
        {"macro", "edit", "timestamp"}));

    add(module("macro.insert-ticks", "Insert Ticks",
        "Insert empty timeline ticks at the playhead or a chosen tick, shifting later events to keep their timing relative to the insertion.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("count", "Insert Count", 1, 1, 2400, 1, "ticks"),
         boolSetting("insert-at-playhead", "Insert At Playhead", true),
         boolSetting("shift-selection-only", "Shift Selection Only", false)},
        {"macro", "timeline", "edit"}));

    add(module("macro.remove-ticks", "Remove Ticks",
        "Remove a span of timeline ticks and pull later events back to close the gap.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("count", "Remove Count", 1, 1, 2400, 1, "ticks"),
         boolSetting("close-gap", "Close Gap", true),
         boolSetting("keep-boundary-events", "Keep Boundary Events", true)},
        {"macro", "timeline", "edit"}));

    add(module("macro.shift-inputs", "Shift Inputs",
        "Shift the selected events or the whole recording by a signed tick offset while preserving relative spacing.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("offset", "Tick Offset", 0, -24000, 24000, 1, "ticks"),
         boolSetting("selected-only", "Shift Selection Only", true),
         boolSetting("preserve-spacing", "Preserve Relative Spacing", true),
         boolSetting("clamp-at-zero", "Clamp At Tick Zero", true)},
        {"macro", "edit", "shift"}));

    add(module("macro.copy", "Copy",
        "Copy selected events to the Macro Studio clipboard, preserving their timing, player, button and hold pairing.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("include-track", "Include Player Track", true),
         boolSetting("include-button", "Include Button", true),
         boolSetting("include-hold", "Include Hold Pairing", true)},
        {"macro", "edit", "clipboard"}));

    add(module("macro.cut", "Cut",
        "Copy selected events to the clipboard and remove them from the editable recording copy.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("copy-to-clipboard", "Copy To Clipboard", true),
         boolSetting("ripple", "Ripple Later Events", false)},
        {"macro", "edit", "clipboard"}));

    add(module("macro.paste", "Paste",
        "Paste clipboard events at the playhead or a chosen tick, preserving relative spacing and optionally snapping to the tick grid.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("preserve-spacing", "Preserve Relative Spacing", true),
         boolSetting("paste-at-playhead", "Paste At Playhead", true),
         boolSetting("snap-to-tick", "Snap To Tick", true)},
        {"macro", "edit", "clipboard"}));

    add(module("macro.duplicate", "Duplicate",
        "Duplicate selected events at a tick offset and select the new copies so they can be edited immediately.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("offset", "Duplicate Offset", 1, -24000, 24000, 1, "ticks"),
         boolSetting("select-new", "Select New Copies", true),
         boolSetting("preserve-spacing", "Preserve Relative Spacing", true)},
        {"macro", "edit", "duplicate"}));

    add(module("macro.undo", "Undo",
        "Step back through Macro Studio edit history up to a bounded snapshot depth, restoring events and selection.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("history-limit", "History Limit", 256, 16, 256, 16, "steps"),
         boolSetting("restore-selection", "Restore Selection", true)},
        {"macro", "edit", "undo"}));

    add(module("macro.redo", "Redo",
        "Reapply edits that were undone, clearing the redo stack when a new edit is committed.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("restore-selection", "Restore Selection", true),
         boolSetting("clear-on-edit", "Clear On New Edit", true)},
        {"macro", "edit", "redo"}));

    add(module("macro.merge", "Merge Recordings",
        "Merge another recording into the editable copy with a chosen overlap policy, optionally extending the duration.",
        Category::MacroStudio, Classification::Purple, false,
        {choiceSetting("overlap-policy", "Overlap Policy", {"Append", "Overlay", "Offset", "Error"}, "Offset"),
         intSetting("offset", "Merge Offset", 0, 0, 24000, 1, "ticks"),
         boolSetting("extend-duration", "Extend Duration", true)},
        {"macro", "edit", "merge"}));

    add(module("macro.split", "Split Recordings",
        "Split a recording at a chosen tick into left and right parts, rebasing the right side to zero and optionally saving both.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("split-tick", "Split Tick", 0, 0, 5000000, 1, "ticks"),
         boolSetting("split-at-playhead", "Split At Playhead", true),
         boolSetting("rebase-right", "Rebase Right Side", true),
         boolSetting("keep-both-in-library", "Save Both Parts", true)},
        {"macro", "edit", "split"}));

    add(module("macro.trim", "Trim Recording",
        "Trim the recording to a start and end tick, optionally rebasing the result to tick zero and extending or shrinking the duration.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("start-tick", "Trim Start", 0, 0, 5000000, 1, "ticks"),
         intSetting("end-tick", "Trim End", 0, 0, 5000000, 1, "ticks"),
         boolSetting("rebase-to-zero", "Rebase To Zero", true),
         boolSetting("confirm", "Confirm Trim", true)},
        {"macro", "edit", "trim"}));

    add(module("macro.swap-players", "Swap Players",
        "Swap Player 1 and Player 2 labels on the whole recording or only the selection, preserving buttons and timing.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("swap-selected-only", "Swap Selection Only", false),
         boolSetting("preserve-buttons", "Preserve Buttons", true)},
        {"macro", "edit", "players"}));

    add(module("macro.bookmarks", "Timeline Bookmarks",
        "Place named bookmarks on the timeline for quick navigation to important ticks or edits.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("enabled", "Enable Bookmarks", true),
         intSetting("max-bookmarks", "Maximum Bookmarks", 64, 1, 256, 1, "bookmarks"),
         boolSetting("snap-to-events", "Snap To Events", true)},
        {"macro", "timeline", "bookmarks"}));

    add(module("macro.event-colors", "Event Colors",
        "Colour event blocks by button, player or track from a selectable palette, including a colorblind-safe option.",
        Category::MacroStudio, Classification::Green, false,
        {choiceSetting("palette", "Palette", {"PULSE", "Classic", "High Contrast", "Colorblind Safe"}, "PULSE"),
         boolSetting("per-button-colors", "Per-Button Colors", true)},
        {"macro", "timeline", "colors"}));

    add(module("macro.timeline-comments", "Timeline Comments",
        "Attach short comments to timeline ticks and show them as markers, with bounded comment count and length.",
        Category::MacroStudio, Classification::Green, false,
        {intSetting("max-comments", "Maximum Comments", 128, 1, 512, 1, "comments"),
         intSetting("max-length", "Maximum Comment Length", 256, 1, 1024, 16, "chars"),
         boolSetting("show-markers", "Show Comment Markers", true)},
        {"macro", "timeline", "comments"}));

    add(module("macro.branches", "Recording Branches",
        "Edit recordings as non-destructive branches of the original so alternative input paths can be kept side by side.",
        Category::MacroStudio, Classification::Purple, false,
        {boolSetting("create-branch-on-edit", "Create Branch On Edit", true),
         intSetting("max-branches", "Maximum Branches", 16, 1, 64, 1, "branches"),
         boolSetting("name-branches", "Prompt For Branch Name", true)},
        {"macro", "edit", "branches"}));

    add(module("macro.version-snapshots", "Version Snapshots",
        "Capture bounded snapshots of the editable recording at milestones so earlier edit states can be restored.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("max-snapshots", "Maximum Snapshots", 32, 1, 256, 1, "snapshots"),
         boolSetting("auto-snapshot", "Auto-Snapshot On Major Edit", true),
         boolSetting("include-origin", "Include Correction Origin", true)},
        {"macro", "edit", "history"}));

    add(module("macro.original-comparison", "Original Recording Comparison",
        "Compare the editable recording against the untouched original with a ghost overlay and highlighted differences.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("show-original-ghost", "Show Original Ghost", true),
         boolSetting("highlight-differences", "Highlight Differences", true),
         boolSetting("lock-original", "Lock Original", true)},
        {"macro", "comparison", "studio"}));

    add(module("macro.input-snapping", "Replay Input Snapping",
        "Snap selected replay inputs to the nearest reference tick within tolerance, with ties resolved to the earlier tick.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("tolerance", "Tolerance", 5, 0, 30, 1, "ticks"),
         boolSetting("snap-presses", "Snap Presses", true),
         boolSetting("snap-releases", "Snap Releases", false),
         boolSetting("preserve-hold", "Preserve Hold Duration", true)},
        {"macro", "edit", "snap"}));

    add(module("macro.section-simulation", "Selected Section Simulation",
        "Simulate only the selected section from a saved start state in isolation, leaving the live attempt and verified runs untouched.",
        Category::MacroStudio, Classification::Purple, false,
        {intSetting("start-tick", "Section Start", 0, 0, 5000000, 1, "ticks"),
         intSetting("end-tick", "Section End", 0, 0, 5000000, 1, "ticks"),
         boolSetting("isolated", "Isolated Playback", true),
         boolSetting("stop-at-end", "Stop At Section End", true)},
        {"macro", "simulation", "practice"}));

    add(module("macro.waveform", "Timeline Waveform",
        "Draw the level song waveform behind the timeline so visual cues line up with inputs.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("visible", "Visible", true),
         intSetting("height", "Waveform Height", 64, 16, 256, 4, "px"),
         floatSetting("opacity", "Opacity", 0.6, 0.0, 1.0, 0.05, "", "1.0 is fully opaque.")},
        {"macro", "timeline", "waveform"}));

    add(module("macro.beat-markers", "Music Beat Markers",
        "Place beat grid markers from BPM, song offset and subdivision so edits can be aligned to the music.",
        Category::MacroStudio, Classification::Green, false,
        {floatSetting("bpm", "BPM", 120.0, 1.0, 1000.0, 0.01, "BPM"),
         floatSetting("song-offset", "Song Offset", 0.0, -10.0, 10.0, 0.001, "s"),
         choiceSetting("subdivision", "Subdivision", {"1/1", "1/2", "1/4", "1/8", "1/16"}, "1/4"),
         boolSetting("show-beats", "Show Beat Lines", true)},
        {"macro", "timeline", "music"}));

    add(module("macro.validation", "Replay Validation",
        "Validate tick order, hold bounds, players, buttons and duration before export or playback, blocking invalid replays.",
        Category::MacroStudio, Classification::Green, false,
        {boolSetting("check-tick-order", "Check Tick Order", true),
         boolSetting("check-hold-bounds", "Check Hold Bounds", true),
         boolSetting("check-duration", "Check Duration", true),
         boolSetting("block-invalid-export", "Block Invalid Export", true)},
        {"macro", "validation", "studio"}));

    // -----------------------------------------------------------------------
    // Section 17 - Frame correction and timing modules
    // -----------------------------------------------------------------------

    add(module("correction.frame-correction", "Frame Correction",
        "Align recorded inputs to reference replay timing using separate early and late tolerances. Corrections are confined to replay editing and isolated playback; live attempts and verified runs are never modified.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("early-tolerance", "Early Tolerance", 5, 0, 30, 1, "ticks"),
         intSetting("late-tolerance", "Late Tolerance", 5, 0, 30, 1, "ticks"),
         intSetting("correction-strength", "Correction Strength", 100, 0, 100, 1, "%"),
         boolSetting("press-correction", "Press Correction", true),
         boolSetting("release-correction", "Release Correction", true),
         boolSetting("preserve-hold-duration", "Preserve Hold Duration", true),
         choiceSetting("mode", "Correction Mode", {"Analysis", "Replay Correction", "Practice Demonstration", "Manual Snap"}, "Replay Correction"),
         boolSetting("preserve-spacing", "Preserve Event Spacing", true)},
        {"correction", "frame", "timing", "tas"}));

    add(module("correction.reference-matching", "Reference Replay Matching",
        "Match recorded presses against a reference replay's timing list, optionally requiring the same player and button.",
        Category::FrameCorrection, Classification::Purple, false,
        {choiceSetting("match-by", "Match By", {"Press Ticks", "Press & Release", "Nearest Event"}, "Press Ticks"),
         boolSetting("require-same-player", "Require Same Player", true),
         boolSetting("require-same-button", "Require Same Button", true),
         intSetting("max-reference-count", "Maximum Reference Ticks", 4096, 1, 100000, 1, "ticks")},
        {"correction", "reference", "matching"}));

    add(module("correction.automatic-replay-alignment", "Automatic Replay Alignment",
        "Automatically estimate the offset between a recording and its reference replay and align the whole recording or a scope.",
        Category::FrameCorrection, Classification::Purple, false,
        {choiceSetting("alignment-scope", "Alignment Scope", {"Global Offset", "Per Section", "Per Player"}, "Global Offset"),
         intSetting("search-window", "Search Window", 30, 1, 240, 1, "ticks"),
         boolSetting("lock-on-first-match", "Lock On First Match", true)},
        {"correction", "alignment", "automatic"}));

    add(module("correction.manual-alignment", "Manual Replay Alignment",
        "Apply a hand-chosen tick offset to the recording or selection so a replay lines up with its reference.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("offset", "Alignment Offset", 0, -24000, 24000, 1, "ticks"),
         boolSetting("apply-to-selection", "Apply To Selection", true),
         boolSetting("preserve-spacing", "Preserve Relative Spacing", true)},
        {"correction", "alignment", "manual"}));

    add(module("correction.early-input-correction", "Early Input Correction",
        "Move early presses forward to their nearest reference tick within the early tolerance, leaving out-of-tolerance inputs untouched.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("early-tolerance", "Early Tolerance", 5, 0, 30, 1, "ticks"),
         boolSetting("fix-to-reference", "Fix To Reference Tick", true)},
        {"correction", "timing", "early"}));

    add(module("correction.late-input-correction", "Late Input Correction",
        "Move late presses back to their nearest reference tick within the late tolerance, leaving out-of-tolerance inputs untouched.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("late-tolerance", "Late Tolerance", 5, 0, 30, 1, "ticks"),
         boolSetting("fix-to-reference", "Fix To Reference Tick", true)},
        {"correction", "timing", "late"}));

    add(module("correction.press-correction", "Press Correction",
        "Enable press-side timing correction and choose which reference tick a press is matched against.",
        Category::FrameCorrection, Classification::Purple, false,
        {boolSetting("enabled", "Enable Press Correction", true),
         choiceSetting("target", "Target Reference", {"Nearest Reference", "Previous Reference", "Next Reference"}, "Nearest Reference"),
         boolSetting("stamp-origin", "Stamp Corrected Origin", true)},
        {"correction", "press", "timing"}));

    add(module("correction.release-correction", "Release Correction",
        "Enable release-side timing correction, optionally pairing each release with its press or matching it independently.",
        Category::FrameCorrection, Classification::Purple, false,
        {boolSetting("enabled", "Enable Release Correction", true),
         boolSetting("pair-with-press", "Pair With Press", true),
         boolSetting("independent-tolerance", "Independent Release Tolerance", true)},
        {"correction", "release", "timing"}));

    add(module("correction.independent-hold-correction", "Independent Hold Correction",
        "Correct release timing independently of presses while keeping holds within a minimum and maximum extension.",
        Category::FrameCorrection, Classification::Purple, false,
        {boolSetting("preserve-hold", "Preserve Hold Duration", true),
         intSetting("min-hold", "Minimum Hold", 1, 1, 240, 1, "ticks"),
         intSetting("max-extension", "Maximum Hold Extension", 120, 0, 480, 1, "ticks")},
        {"correction", "hold", "timing"}));

    add(module("correction.correction-strength", "Correction Strength",
        "Choose what percentage of matched inputs are corrected using a deterministic gate, keeping the rest unchanged.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("strength", "Correction Strength", 100, 0, 100, 1, "%"),
         boolSetting("deterministic-gate", "Deterministic Selection", true),
         boolSetting("show-selected-count", "Show Corrected Count", true)},
        {"correction", "strength", "timing"}));

    add(module("correction.correction-tolerance", "Correction Tolerance",
        "Set the press and release tolerances in simulation ticks; inputs outside tolerance stay untouched and ties resolve to the earlier reference.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("press-tolerance", "Press Tolerance", 5, 0, 30, 1, "ticks"),
         intSetting("release-tolerance", "Release Tolerance", 5, 0, 30, 1, "ticks"),
         boolSetting("tie-pick-earlier", "Tie Picks Earlier Tick", true)},
        {"correction", "tolerance", "timing"}));

    add(module("correction.correction-history", "Correction History",
        "Record every applied correction with its tick delta and origin so changes stay auditable against the source recording.",
        Category::FrameCorrection, Classification::Green, false,
        {intSetting("max-entries", "Maximum History Entries", 100, 1, 1000, 1, "entries"),
         boolSetting("record-tick-deltas", "Record Tick Deltas", true),
         boolSetting("exportable", "Allow History Export", true)},
        {"correction", "history", "audit"}));

    add(module("correction.correction-preview", "Correction Preview",
        "Preview proposed corrections as an overlay before committing them to an edited replay copy.",
        Category::FrameCorrection, Classification::Green, false,
        {boolSetting("show-overlay", "Show Preview Overlay", true),
         choiceSetting("preview-mode", "Preview Mode", {"Analysis", "Replay Correction", "Practice Demonstration", "Manual Snap"}, "Replay Correction"),
         boolSetting("show-original-too", "Show Original Alongside", true)},
        {"correction", "preview", "overlay"}));

    add(module("correction.corrected-replay-comparison", "Corrected Replay Comparison",
        "Compare the original and corrected replay side by side with timing, hold and moved-event differences highlighted.",
        Category::FrameCorrection, Classification::Green, false,
        {boolSetting("side-by-side", "Side-By-Side View", true),
         boolSetting("show-timing-differences", "Show Timing Differences", true),
         boolSetting("show-hold-differences", "Show Hold Differences", true),
         boolSetting("highlight-moved-events", "Highlight Moved Events", true)},
        {"correction", "comparison", "analysis"}));

    add(module("correction.timing-error-display", "Timing Error Display",
        "Display signed timing error per press as ticks or milliseconds, marking late, early and out-of-tolerance inputs.",
        Category::FrameCorrection, Classification::Green, false,
        {choiceSetting("units", "Display Units", {"Ticks", "Milliseconds"}, "Ticks"),
         boolSetting("per-player", "Per-Player Readout", true),
         boolSetting("show-out-of-tolerance", "Show Out-Of-Tolerance", true)},
        {"correction", "timing", "display"}));

    add(module("correction.corrected-input-counter", "Corrected Input Counter",
        "Count corrected presses and releases with the percentage of matched inputs that were moved.",
        Category::FrameCorrection, Classification::Green, false,
        {boolSetting("show-corrected-presses", "Show Corrected Presses", true),
         boolSetting("show-corrected-releases", "Show Corrected Releases", true),
         boolSetting("show-percentage", "Show Percentage", true)},
        {"correction", "counter", "display"}));

    add(module("correction.original-input-ghost", "Original Input Ghost",
        "Draw the original recorded inputs as a ghost overlay during corrected replay inspection.",
        Category::FrameCorrection, Classification::Green, false,
        {boolSetting("show-original", "Show Original Ghost", true),
         intSetting("opacity", "Ghost Opacity", 40, 0, 100, 1, "%"),
         choiceSetting("color", "Ghost Color", {"White", "Blue", "Gray"}, "White")},
        {"correction", "ghost", "overlay"}));

    add(module("correction.corrected-input-ghost", "Corrected Input Ghost",
        "Draw the corrected inputs as a ghost overlay so they can be compared against the original recording.",
        Category::FrameCorrection, Classification::Green, false,
        {boolSetting("show-corrected", "Show Corrected Ghost", true),
         intSetting("opacity", "Ghost Opacity", 60, 0, 100, 1, "%"),
         choiceSetting("color", "Ghost Color", {"Green", "Cyan", "Yellow"}, "Green")},
        {"correction", "ghost", "overlay"}));

    add(module("correction.replay-input-snapping", "Replay Input Snapping",
        "Snap matched presses and releases to the nearest reference tick within tolerance, with optional hold and spacing preservation.",
        Category::FrameCorrection, Classification::Purple, false,
        {intSetting("tolerance", "Snap Tolerance", 5, 0, 30, 1, "ticks"),
         boolSetting("snap-presses", "Snap Presses", true),
         boolSetting("snap-releases", "Snap Releases", true),
         boolSetting("preserve-spacing", "Preserve Event Spacing", true),
         boolSetting("preserve-hold", "Preserve Hold Duration", true)},
        {"correction", "snap", "timing"}));

    add(module("correction.section-specific-correction", "Section-Specific Correction",
        "Limit frame correction to a tick range so only one section of the replay is edited.",
        Category::FrameCorrection, Classification::Purple, false,
        {boolSetting("enabled", "Limit To Section", false),
         intSetting("start-tick", "Section Start", 0, 0, 5000000, 1, "ticks"),
         intSetting("end-tick", "Section End", 0, 0, 5000000, 1, "ticks")},
        {"correction", "section", "filter"}));

    add(module("correction.gamemode-specific-correction", "Gamemode-Specific Correction",
        "Apply frame correction only to inputs belonging to a chosen gamemode segment of the replay.",
        Category::FrameCorrection, Classification::Purple, false,
        {boolSetting("enabled", "Limit To Gamemode", false),
         choiceSetting("gamemode", "Gamemode", {"Any", "Cube", "Ship", "Ball", "UFO", "Wave", "Robot", "Spider", "Swing"}, "Any")},
        {"correction", "gamemode", "filter"}));

    add(module("correction.player-specific-correction", "Player-Specific Correction",
        "Apply frame correction to both players or to a single player's events in dual recordings.",
        Category::FrameCorrection, Classification::Purple, false,
        {boolSetting("enabled", "Limit To Player", true),
         choiceSetting("player-scope", "Player Scope", {"Both", "Player 1", "Player 2"}, "Both")},
        {"correction", "player", "filter"}));

    add(module("correction.timing-distribution", "Timing Distribution",
        "Plot the distribution of timing deltas across a recording or section with an optional mean line.",
        Category::FrameCorrection, Classification::Green, false,
        {intSetting("bins", "Histogram Bins", 21, 3, 101, 2, "bins"),
         choiceSetting("window", "Sample Window", {"Session", "Recording", "Section"}, "Recording"),
         boolSetting("show-mean-line", "Show Mean Line", true)},
        {"correction", "timing", "distribution"}));

    add(module("correction.timing-accuracy-rating", "Timing Accuracy Rating",
        "Rate timing accuracy as a percentage or letter grade from average error and consistency against a reference.",
        Category::FrameCorrection, Classification::Green, false,
        {choiceSetting("scale", "Rating Scale", {"Percentage", "S/A/B/C/D"}, "S/A/B/C/D"),
         boolSetting("show-average-error", "Show Average Error", true),
         boolSetting("show-consistency", "Show Consistency", true)},
        {"correction", "timing", "rating"}));
}

} // namespace pulse::catalog
