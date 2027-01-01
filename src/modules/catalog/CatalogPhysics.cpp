#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Trajectory, Physics and Frame-Perfect analysis
// (expansion spec section 19). All entries are offline previews, readouts or
// analyzers backed by the hand-tuned PULSE physics model; none modifies live
// gameplay, so every entry stays GREEN. Predictions are approximations and are
// not verified against the Geometry Dash 2.2091 engine.
void registerCatalogPhysics(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    const std::vector<std::string> colors = {
        "Cyan", "Green", "Yellow", "Red", "Orange", "Magenta", "Blue", "White", "Purple"
    };

    add(module("physics.trajectory", "Show Trajectory",
        "Draw the predicted player path over upcoming physics ticks. Offline preview from the hand-tuned simulator; approximate and unverified against GD 2.2091.",
        Category::Physics, Classification::Green, false,
        {intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         intSetting("max-points", "Max Polyline Points", 240, 8, 2000, 8),
         choiceSetting("style", "Trajectory Style", {"Line", "Dotted", "Dashed"}, "Line"),
         boolSetting("show-start", "Show Start Marker", true),
         choiceSetting("color", "Trajectory Color", colors, "Cyan")},
        {"physics", "trajectory", "simulation", "preview"}));

    add(module("physics.hold-trajectory", "Hold Trajectory",
        "Draw the predicted path if the input remains held from the current tick. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         choiceSetting("style", "Curve Style", {"Solid", "Dashed"}, "Solid"),
         choiceSetting("color", "Hold Color", colors, "Cyan"),
         boolSetting("show-release-tick", "Show Release Tick", false)},
        {"physics", "trajectory", "hold", "simulation"}));

    add(module("physics.release-trajectory", "Release Trajectory",
        "Draw the predicted path if the input is released from the current tick. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         intSetting("release-delay", "Release Delay", 0, 0, 60, 1, "ticks"),
         choiceSetting("style", "Curve Style", {"Solid", "Dashed"}, "Dashed"),
         choiceSetting("color", "Release Color", colors, "Orange")},
        {"physics", "trajectory", "release", "simulation"}));

    add(module("physics.jump-trajectory", "Jump Trajectory",
        "Draw the predicted jump arc for the current gamemode and speed. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("hold-ticks", "Hold Duration", 36, 1, 240, 1, "ticks"),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         boolSetting("show-apex", "Show Jump Apex", true),
         choiceSetting("color", "Jump Color", colors, "Green")},
        {"physics", "trajectory", "jump", "simulation"}));

    add(module("physics.dual-trajectory", "Dual Trajectory",
        "Draw predicted paths for both players while inside a dual portal. Offline approximation; dual simulation is limited to the fields carried by the model.",
        Category::Physics, Classification::Green, false,
        {boolSetting("both-players", "Show Both Players", true),
         boolSetting("independent-inputs", "Independent Inputs", true),
         choiceSetting("player2-color", "Player 2 Color", colors, "Yellow"),
         intSetting("horizon-ticks", "Prediction Horizon", 90, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "dual", "simulation"}));

    add(module("physics.orb-trajectory", "Orb Trajectory",
        "Draw the predicted path after activating the nearest or next orb. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("detection-radius", "Orb Detection Radius", 120, 16, 600, 4, "px"),
         choiceSetting("orb-type", "Orb Filter", {"All", "Yellow", "Pink", "Red", "Blue", "Green", "Black"}, "All"),
         intSetting("hold-ticks", "Activation Hold", 12, 1, 120, 1, "ticks"),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "orb", "simulation"}));

    add(module("physics.dash-orb-trajectory", "Dash Orb Trajectory",
        "Draw the predicted dash-orb path including how long the dash input is held. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("hold-ticks", "Dash Hold Duration", 18, 1, 240, 1, "ticks"),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         boolSetting("show-endpoint", "Show Dash Endpoint", true),
         choiceSetting("color", "Dash Color", colors, "Magenta")},
        {"physics", "trajectory", "dash-orb", "simulation"}));

    add(module("physics.gravity-trajectory", "Gravity Trajectory",
        "Compare the current gravity path with the predicted path after a gravity flip. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("flip-tick", "Flip At Tick", 12, 1, 240, 1, "ticks"),
         boolSetting("compare-current", "Show Current Gravity Path", true),
         choiceSetting("alternate-color", "Flipped Gravity Color", colors, "Purple"),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "gravity", "simulation"}));

    add(module("physics.wave-trajectory", "Wave Trajectory",
        "Draw the wave's diagonal path for hold and release segments. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("segment-ticks", "Segment Length", 12, 1, 120, 1, "ticks"),
         boolSetting("show-release", "Show Release Segment", true),
         choiceSetting("hold-color", "Hold Color", colors, "Cyan"),
         choiceSetting("release-color", "Release Color", colors, "Pink")},
        {"physics", "trajectory", "wave", "simulation"}));

    add(module("physics.ship-trajectory", "Ship Trajectory",
        "Predict the ship thrust and coast path, including carried momentum. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("thrust-ticks", "Thrust Ticks", 24, 1, 240, 1, "ticks"),
         intSetting("coast-ticks", "Coast Ticks", 24, 0, 240, 1, "ticks"),
         boolSetting("show-momentum", "Show Momentum Vector", true),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "ship", "simulation"}));

    add(module("physics.robot-trajectory", "Robot Trajectory",
        "Predict the variable-height robot jump for a chosen hold duration. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("hold-ticks", "Hold Duration", 24, 1, 240, 1, "ticks"),
         boolSetting("show-apex", "Show Jump Apex", true),
         choiceSetting("color", "Robot Color", colors, "Green"),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "robot", "simulation"}));

    add(module("physics.ball-trajectory", "Ball Trajectory",
        "Predict the ball's gravity-flip arc after the next click. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("flip-tick", "Flip At Tick", 6, 1, 240, 1, "ticks"),
         boolSetting("show-both-gravities", "Show Both Gravity Paths", false),
         choiceSetting("color", "Ball Color", colors, "Orange"),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "ball", "simulation"}));

    add(module("physics.spider-destination", "Spider Destination",
        "Mark where the spider will snap when the next teleport or gravity flip occurs. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("teleport-range", "Snap Range", 480, 32, 2400, 16, "px"),
         boolSetting("show-line", "Show Teleport Line", true),
         boolSetting("show-surface", "Show Destination Surface", true),
         choiceSetting("color", "Destination Color", colors, "Purple")},
        {"physics", "trajectory", "spider", "simulation"}));

    add(module("physics.swing-trajectory", "Swing Trajectory",
        "Predict the swing trajectory for the current hold or toggled gravity state. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {boolSetting("assume-held", "Assume Held At Start", true),
         intSetting("toggle-tick", "Toggle At Tick", 24, 1, 240, 1, "ticks"),
         boolSetting("show-toggle", "Show Toggle Marker", true),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks")},
        {"physics", "trajectory", "swing", "simulation"}));

    add(module("physics.platformer-trajectory", "Platformer Trajectory",
        "Predict platformer movement including press-edge jumps and run distance. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("press-ticks", "Jump Press Duration", 8, 1, 120, 1, "ticks"),
         boolSetting("include-run", "Include Run-Up", true),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         choiceSetting("color", "Platformer Color", colors, "Green")},
        {"physics", "trajectory", "platformer", "simulation"}));

    add(module("physics.alternative-outcome", "Alternative Outcome Preview",
        "Compare alternative input branches from the current snapshot side-by-side. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("branches", "Alternative Branches", 4, 2, 8, 1),
         intSetting("horizon-ticks", "Prediction Horizon", 120, 1, 2400, 1, "ticks"),
         choiceSetting("strategy", "Branch Strategy", {"Hold Longer", "Release Earlier", "Delay Press", "Mixed"}, "Mixed"),
         boolSetting("highlight-best", "Highlight Furthest Branch", true)},
        {"physics", "simulation", "prediction", "alternatives"}));

    add(module("physics.collision-prediction", "Collision Prediction",
        "Mark the first predicted solid or hazard contact along the simulated trajectory. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("lookahead-ticks", "Lookahead", 180, 1, 2400, 1, "ticks"),
         boolSetting("include-hazards", "Include Hazards", true),
         boolSetting("include-solids", "Include Solids", true),
         floatSetting("marker-size", "Marker Size", 5.0, 1.0, 24.0, 1.0, "px")},
        {"physics", "simulation", "collision", "prediction"}));

    add(module("physics.landing-position", "Landing Position",
        "Mark the predicted landing point and report the horizontal distance to it. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("lookahead-ticks", "Lookahead", 180, 1, 2400, 1, "ticks"),
         boolSetting("show-label", "Show Landing Distance", true),
         boolSetting("show-height", "Show Height Delta", false)},
        {"physics", "simulation", "landing", "prediction"}));

    add(module("physics.jump-distance", "Jump Distance",
        "Display predicted horizontal jump distance in blocks, pixels or both. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("units", "Distance Units", {"Blocks", "Pixels", "Both"}, "Blocks"),
         floatSetting("block-size", "Block Size", 30.0, 10.0, 100.0, 1.0, "px"),
         boolSetting("show-arc", "Show Distance Arc", true)},
        {"physics", "jump", "distance", "readout"}));

    add(module("physics.max-jump-height", "Maximum Jump Height",
        "Display the peak jump height for the current gamemode and speed. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("units", "Height Units", {"Blocks", "Pixels", "Both"}, "Blocks"),
         boolSetting("show-apex-marker", "Show Apex Marker", true),
         floatSetting("block-size", "Block Size", 30.0, 10.0, 100.0, 1.0, "px")},
        {"physics", "jump", "height", "readout"}));

    add(module("physics.velocity-vector", "Velocity Vector",
        "Draw the current player velocity vector and its X and Y components. Readout only; does not alter movement.",
        Category::Physics, Classification::Green, false,
        {floatSetting("scale", "Velocity Scale", 0.25, 0.01, 2.0, 0.01, "px/unit/s"),
         boolSetting("show-components", "Show X/Y Components", true),
         boolSetting("show-magnitude", "Show Speed Magnitude", true)},
        {"physics", "velocity", "vector", "readout"}));

    add(module("physics.momentum", "Current Momentum",
        "Show current velocity, speed and momentum direction as a compact readout.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("units", "Momentum Units", {"Pixels/Tick", "Pixels/Second", "Blocks/Second"}, "Pixels/Tick"),
         boolSetting("show-direction", "Show Direction", true),
         intSetting("update-hz", "Update Rate", 60, 1, 240, 1, "Hz")},
        {"physics", "momentum", "readout", "velocity"}));

    add(module("physics.tick-inspector", "Physics Tick Inspector",
        "Inspect per-tick simulator state: position, velocity, gravity, grounded, holding and collision flags. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("tick-window", "History Window", 8, 1, 64, 1, "ticks"),
         boolSetting("show-position", "Show Position", true),
         boolSetting("show-velocity", "Show Velocity", true),
         boolSetting("show-flags", "Show State Flags", true),
         boolSetting("pause-on-inspect", "Pause While Inspecting", false)},
        {"physics", "inspector", "ticks", "debug"}));

    add(module("physics.snapshot", "Simulation Snapshot",
        "Capture and restore bounded snapshots of the offline physics state for branch testing. Snapshot ring respects both capacity and memory limit.",
        Category::Physics, Classification::Green, false,
        {boolSetting("auto-capture", "Auto-Capture Each Tick", false),
         intSetting("interval", "Capture Interval", 1, 1, 240, 1, "ticks"),
         intSetting("capacity", "Snapshot Capacity", 720, 30, 3600, 30, "states"),
         intSetting("memory-mb", "Memory Limit", 16, 1, 128, 1, "MB")},
        {"physics", "snapshot", "simulation", "debug"}));

    add(module("physics.comparison", "Physics Comparison",
        "Compare two simulated input branches tick-by-tick for divergence, landing delta and survival. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("metric", "Comparison Metric", {"Path Divergence", "Landing Delta", "Survival Time", "All"}, "All"),
         intSetting("lookahead-ticks", "Lookahead", 240, 1, 2400, 1, "ticks"),
         boolSetting("show-overlay", "Show Both Paths Overlaid", true)},
        {"physics", "simulation", "comparison", "prediction"}));

    add(module("physics.timeline", "Simulation Timeline",
        "Scrub a tick-indexed timeline of simulated states with collision, input and outcome markers. Offline approximation, not engine-verified.",
        Category::Physics, Classification::Green, false,
        {intSetting("window-ticks", "Timeline Window", 240, 30, 2400, 30, "ticks"),
         boolSetting("show-events", "Show Event Markers", true),
         choiceSetting("markers", "Marker Set", {"Collisions & Hazards", "Inputs Only", "All"}, "All")},
        {"physics", "timeline", "simulation", "debug"}));

    add(module("physics.frame-analyzer", "Frame Perfect Analyzer",
        "Scan a timing window around the current tick with the offline FrameAnalyzer. Confidence is a sampled-coverage heuristic and results are never exhaustive.",
        Category::Physics, Classification::Green, false,
        {intSetting("max-radius-ticks", "Max Scan Radius", 240, 1, 100000, 1, "ticks"),
         intSetting("sample-cap", "Sample Cap (0 = No Cap)", 0, 0, 100000, 10, "samples"),
         boolSetting("show-confidence", "Show Confidence", true),
         choiceSetting("conditions", "Evaluation Basis", {"Current Inputs", "Hold Window", "Custom Evaluator"}, "Current Inputs")},
        {"physics", "analyzer", "timing", "frame-perfect"}));

    add(module("physics.earliest-input", "Earliest Successful Input",
        "Highlight the earliest tick that still passes the active timing evaluation. Sampled result; exhaustive proof is never claimed.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("style", "Marker Style", {"Marker", "Label", "Timeline Band"}, "Label"),
         boolSetting("include-ms", "Show Milliseconds", true),
         intSetting("precision", "Decimal Places", 1, 0, 4, 1)},
        {"physics", "analyzer", "timing", "marker"}));

    add(module("physics.latest-input", "Latest Successful Input",
        "Highlight the latest tick that still passes the active timing evaluation. Sampled result; exhaustive proof is never claimed.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("style", "Marker Style", {"Marker", "Label", "Timeline Band"}, "Label"),
         boolSetting("include-ms", "Show Milliseconds", true),
         intSetting("precision", "Decimal Places", 1, 0, 4, 1)},
        {"physics", "analyzer", "timing", "marker"}));

    add(module("physics.valid-input-window", "Valid Input Window",
        "Shade the contiguous range of passing input ticks on the simulation timeline. Sampled coverage only; never a mathematical proof.",
        Category::Physics, Classification::Green, false,
        {boolSetting("show-ms", "Show Milliseconds", true),
         boolSetting("show-ticks", "Show Tick Bounds", true),
         floatSetting("min-confidence", "Minimum Confidence", 0.5, 0.0, 1.0, 0.05)},
        {"physics", "analyzer", "timing", "window"}));

    add(module("physics.valid-release-window", "Valid Release Window",
        "Shade the contiguous range of release timings that still satisfy the active evaluation. Sampled coverage only; never a mathematical proof.",
        Category::Physics, Classification::Green, false,
        {boolSetting("show-ms", "Show Milliseconds", true),
         boolSetting("show-ticks", "Show Tick Bounds", true),
         choiceSetting("display", "Display Style", {"Band", "Bracket", "Both"}, "Band")},
        {"physics", "analyzer", "timing", "release"}));

    add(module("physics.hold-duration-window", "Hold Duration Window",
        "Visualize the range of hold durations that pass the current evaluator. Sampled heuristic; exhaustive is always false.",
        Category::Physics, Classification::Green, false,
        {intSetting("min-hold", "Minimum Hold", 6, 1, 240, 1, "ticks"),
         intSetting("max-hold", "Maximum Hold", 120, 1, 240, 1, "ticks"),
         boolSetting("show-end-ticks", "Show Hold End Ticks", true)},
        {"physics", "analyzer", "timing", "hold"}));

    add(module("physics.difficulty-heatmap", "Difficulty Heatmap",
        "Colour-code the level timeline by how narrow the valid input window is at each section. Offline sampled analysis; heuristic, not exhaustive.",
        Category::Physics, Classification::Green, false,
        {choiceSetting("source", "Window Source", {"Frame Analyzer", "Simulation Sweep"}, "Frame Analyzer"),
         intSetting("bucket-ms", "Bucket Width", 25, 5, 250, 5, "ms"),
         boolSetting("show-legend", "Show Legend", true),
         choiceSetting("palette", "Heatmap Palette", {"Heat", "Viridis", "Monochrome"}, "Heat")},
        {"physics", "analyzer", "difficulty", "heatmap"}));

    add(module("physics.precision-counter", "Precision Counter",
        "Count how many inputs land within a configured timing precision threshold. Derived from sampled timing analysis, not an exhaustive proof.",
        Category::Physics, Classification::Green, false,
        {intSetting("threshold-ms", "Precision Threshold", 8, 1, 250, 1, "ms"),
         choiceSetting("display", "Display", {"Count", "Percentage", "Both"}, "Both"),
         boolSetting("reset-per-attempt", "Reset Per Attempt", true)},
        {"physics", "analyzer", "precision", "counter"}));
}

} // namespace pulse::catalog
