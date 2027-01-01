#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Input (expansion spec section 16). Displays, counters,
// diagnostics and overlays only observe input; all are Green.
void registerCatalogInput(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("input.display", "Input Display", "Show live held and pressed inputs on screen during gameplay.", Category::Input, Classification::Green, false,
        {choiceSetting("position", "Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Bottom Left"),
         floatSetting("scale", "Scale", 0.8, 0.5, 1.5, 0.05, "x"), boolSetting("show-release", "Show Release Flash", true)},
        {"input", "display", "hud", "overlay"}));

    add(module("input.keyboard-display", "Keyboard Display", "Render an on-screen keyboard highlighting live key presses.", Category::Input, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"ANSI", "ISO", "Compact"}, "ANSI"), intSetting("opacity", "Opacity", 80, 0, 100, 1, "%"),
         boolSetting("highlight", "Highlight Pressed Keys", true)},
        {"input", "keyboard", "display", "overlay"}));

    add(module("input.mouse-display", "Mouse Display", "Render an on-screen mouse showing buttons and wheel activity.", Category::Input, Classification::Green, false,
        {boolSetting("show-buttons", "Show Buttons", true), boolSetting("show-wheel", "Show Wheel", true), floatSetting("scale", "Scale", 1.0, 0.5, 2.0, 0.05, "x")},
        {"input", "mouse", "display", "overlay"}));

    add(module("input.controller-display", "Controller Display", "Render connected controller inputs with the selected button mapping.", Category::Input, Classification::Green, false,
        {choiceSetting("mapping", "Mapping", {"Xbox", "PlayStation", "Switch"}, "Xbox"), boolSetting("show-sticks", "Show Analog Sticks", true)},
        {"input", "controller", "gamepad", "display", "overlay"}));

    add(module("input.player-one-input", "Player One Input", "Show Player 1's input state in a dedicated widget.", Category::Input, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"Inline", "Bar", "Timeline"}, "Inline"), boolSetting("highlight", "Highlight Active", true)},
        {"input", "player-one", "display", "dual", "hud"}));

    add(module("input.player-two-input", "Player Two Input", "Show Player 2's input state in a dedicated widget.", Category::Input, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"Inline", "Bar", "Timeline"}, "Inline"), boolSetting("highlight", "Highlight Active", true)},
        {"input", "player-two", "display", "dual", "hud"}));

    add(module("input.input-history", "Input History", "List recent input transitions in chronological order.", Category::Input, Classification::Green, false,
        {intSetting("length", "History Length", 20, 1, 100, 1, "events"), boolSetting("show-timestamps", "Show Timestamps", false)},
        {"input", "history", "log", "display"}));

    add(module("input.click-counter", "Click Counter", "Count total click presses for the current session.", Category::Input, Classification::Green, false,
        {boolSetting("show-session", "Show Session Total", true), choiceSetting("reset", "Reset On", {"Never", "On Restart", "On Level Exit"}, "Never")},
        {"input", "clicks", "counter", "hud"}));

    add(module("input.release-counter", "Release Counter", "Count total click releases for the current session.", Category::Input, Classification::Green, false,
        {boolSetting("show-session", "Show Session Total", true)},
        {"input", "releases", "counter", "hud"}));

    add(module("input.cps-counter", "CPS Counter", "Show clicks per second over a rolling time window.", Category::Input, Classification::Green, false,
        {floatSetting("window", "Window", 1.0, 0.1, 5.0, 0.1, "s"), choiceSetting("position", "Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Top Right")},
        {"input", "cps", "counter", "hud"}));

    add(module("input.average-cps", "Average CPS", "Show average clicks per second over a configurable sample window.", Category::Input, Classification::Green, false,
        {intSetting("window", "Average Window", 10, 1, 300, 1, "s")},
        {"input", "cps", "average", "statistics"}));

    add(module("input.maximum-cps", "Maximum CPS", "Track and display the highest CPS observed during the session.", Category::Input, Classification::Green, false,
        {floatSetting("window", "Sample Window", 1.0, 0.1, 5.0, 0.1, "s")},
        {"input", "cps", "maximum", "statistics"}));

    add(module("input.hold-duration", "Hold Duration", "Measure how long each press is held from press to release.", Category::Input, Classification::Green, false,
        {choiceSetting("precision", "Precision", {"ms", "Ticks", "Both"}, "ms"), boolSetting("show-histogram", "Show Histogram", false)},
        {"input", "hold", "duration", "timing", "diagnostics"}));

    add(module("input.release-duration", "Release Duration", "Measure how long each input stays released between presses.", Category::Input, Classification::Green, false,
        {choiceSetting("precision", "Precision", {"ms", "Ticks", "Both"}, "ms")},
        {"input", "release", "duration", "timing", "diagnostics"}));

    add(module("input.time-between-clicks", "Time Between Clicks", "Measure the interval between consecutive presses.", Category::Input, Classification::Green, false,
        {boolSetting("show-average", "Show Average Interval", true), intSetting("max-samples", "Sample Buffer", 100, 1, 500, 1, "samples")},
        {"input", "clicks", "interval", "timing", "diagnostics"}));

    add(module("input.input-graph", "Input Graph", "Plot live input rate and timing over a scrolling graph.", Category::Input, Classification::Green, false,
        {intSetting("window", "Window", 10, 1, 60, 1, "s"), choiceSetting("type", "Graph Type", {"CPS", "Timing", "Both"}, "Both")},
        {"input", "graph", "visual", "timing"}));

    add(module("input.input-timeline", "Input Timeline", "Render a timeline of input events against simulation time.", Category::Input, Classification::Green, false,
        {intSetting("window", "Window", 30, 1, 120, 1, "s"), boolSetting("show-events", "Show Event Labels", true)},
        {"input", "timeline", "visual", "events"}));

    add(module("input.input-timestamp-diagnostics", "Input Timestamp Diagnostics", "Compare captured input timestamps against simulation time.", Category::Input, Classification::Green, false,
        {choiceSetting("source", "Source", {"Physical", "Simulation", "Both"}, "Both"), boolSetting("show-offset", "Show Offset", true)},
        {"input", "timestamp", "diagnostics", "timing"}));

    add(module("input.input-latency-diagnostics", "Input Latency Diagnostics", "Estimate input-to-simulation latency and flag samples above a threshold.", Category::Input, Classification::Green, false,
        {intSetting("samples", "Sample Window", 100, 10, 1000, 10, "samples"), floatSetting("warn-threshold", "Warn Threshold", 5.0, 0.1, 50.0, 0.1, "ms")},
        {"input", "latency", "diagnostics", "timing"}));

    add(module("input.press-timing-analyzer", "Press Timing Analyzer", "Analyze whether presses land early or late against the reference window.", Category::Input, Classification::Green, false,
        {intSetting("tolerance-ticks", "Tolerance", 3, 0, 60, 1, "ticks"), boolSetting("show-early-late", "Show Early/Late Breakdown", true)},
        {"input", "press", "timing", "analyzer", "diagnostics"}));

    add(module("input.release-timing-analyzer", "Release Timing Analyzer", "Analyze whether releases land early or late against the reference window.", Category::Input, Classification::Green, false,
        {intSetting("tolerance-ticks", "Tolerance", 3, 0, 60, 1, "ticks")},
        {"input", "release", "timing", "analyzer", "diagnostics"}));

    add(module("input.early-click-counter", "Early Click Counter", "Count presses that arrived earlier than the timing tolerance.", Category::Input, Classification::Green, false,
        {intSetting("threshold-ticks", "Early Threshold", 3, 1, 60, 1, "ticks")},
        {"input", "early", "counter", "timing", "diagnostics"}));

    add(module("input.late-click-counter", "Late Click Counter", "Count presses that arrived later than the timing tolerance.", Category::Input, Classification::Green, false,
        {intSetting("threshold-ticks", "Late Threshold", 3, 1, 60, 1, "ticks")},
        {"input", "late", "counter", "timing", "diagnostics"}));

    add(module("input.input-consistency", "Input Consistency", "Score how consistent press cadence and hold lengths are over a window.", Category::Input, Classification::Green, false,
        {floatSetting("window", "Window", 30.0, 1.0, 120.0, 1.0, "s"), choiceSetting("metric", "Metric", {"Std Dev", "Variance", "Score"}, "Std Dev")},
        {"input", "consistency", "timing", "statistics"}));

    add(module("input.missed-input-detection", "Missed Input Detection", "Flag expected sustained holds or repeated taps that never arrived.", Category::Input, Classification::Green, false,
        {choiceSetting("mode", "Detection Mode", {"Sustained Hold", "Repeated Tap", "Both"}, "Both"), intSetting("max-hold-ticks", "Max Hold", 240, 1, 1200, 1, "ticks")},
        {"input", "missed", "detection", "diagnostics"}));

    add(module("input.double-input-detection", "Double Input Detection", "Flag two press events inside the same detection window.", Category::Input, Classification::Green, false,
        {intSetting("window-ticks", "Window", 2, 1, 24, 1, "ticks")},
        {"input", "double", "detection", "diagnostics"}));

    add(module("input.duplicate-event-diagnostics", "Duplicate Event Diagnostics", "Report duplicate press or release events received within a time window.", Category::Input, Classification::Green, false,
        {intSetting("window-ms", "Window", 10, 0, 100, 1, "ms")},
        {"input", "duplicate", "events", "diagnostics"}));

    add(module("input.click-between-steps-visualization", "Click Between Steps Visualization", "Mark clicks that fall between simulation steps.", Category::Input, Classification::Green, false,
        {boolSetting("show-markers", "Show Markers", true), intSetting("height", "Marker Height", 8, 1, 50, 1, "px")},
        {"input", "steps", "visual", "ticks"}));

    add(module("input.click-on-steps-visualization", "Click on Steps Visualization", "Mark clicks that align exactly with simulation steps.", Category::Input, Classification::Green, false,
        {boolSetting("show-labels", "Show Labels", true), choiceSetting("style", "Marker Style", {"Dot", "Ring", "Cross"}, "Dot")},
        {"input", "steps", "visual", "ticks"}));

    add(module("input.simulation-tick-viewer", "Simulation Tick Viewer", "Inspect recent simulation ticks and their input state.", Category::Input, Classification::Green, false,
        {intSetting("ticks", "Visible Ticks", 12, 1, 240, 1, "ticks"), boolSetting("show-frame-number", "Show Frame Number", true)},
        {"input", "ticks", "viewer", "simulation", "diagnostics"}));

    add(module("input.raw-input-event-inspector", "Raw Input Event Inspector", "Inspect raw captured press and release events with their fields.", Category::Input, Classification::Green, false,
        {intSetting("max-events", "Maximum Events", 100, 10, 1000, 10), choiceSetting("filter", "Filter", {"All", "Press", "Release"}, "All")},
        {"input", "raw", "events", "inspector", "diagnostics"}));

    add(module("input.custom-input-overlay", "Custom Input Overlay", "Build a custom input overlay layout with selectable widgets.", Category::Input, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"Grid", "Row", "Minimal"}, "Row"), intSetting("opacity", "Opacity", 85, 0, 100, 1, "%"),
         boolSetting("show-latency", "Show Latency", false)},
        {"input", "overlay", "custom", "hud"}));

    add(module("input.input-overlay-editor", "Input Overlay Editor", "Drag and snap overlay widgets on an editing grid.", Category::Input, Classification::Green, false,
        {intSetting("grid-size", "Grid Size", 8, 1, 64, 1, "px"), boolSetting("snap-to-grid", "Snap To Grid", true),
         floatSetting("scale", "Editor Scale", 1.0, 0.5, 2.0, 0.05, "x")},
        {"input", "overlay", "editor", "custom", "ui"}));

    add(module("input.keybind-visualization", "Keybind Visualization", "Show the currently bound keys and flag conflicts.", Category::Input, Classification::Green, false,
        {choiceSetting("mode", "Mode", {"Current", "Conflicts", "Both"}, "Current"), boolSetting("show-modifiers", "Show Modifiers", true)},
        {"input", "keybind", "visualization", "display", "ui"}));

    add(module("input.input-heatmap", "Input Heatmap", "Render a heatmap of input density or timing error across the level timeline.", Category::Input, Classification::Green, false,
        {choiceSetting("metric", "Metric", {"CPS", "Timing Error", "Consistency"}, "CPS"), intSetting("bucket-count", "Buckets", 20, 5, 100, 5)},
        {"input", "heatmap", "visual", "timing", "statistics"}));
}

} // namespace pulse::catalog
