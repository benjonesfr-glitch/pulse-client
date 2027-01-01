#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Performance (analysis, profiler, PULSE BENCHMARK spec 32.10).
// Informational graphs and benchmark instrumentation are Green. Frame
// interpolation, extrapolation and physics/render decoupling are Orange because
// they change what the player sees per simulated tick or how ticks are advanced.
void registerCatalogPerformance(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    add(module("performance.frame-pacing", "Frame Pacing Graph",
        "Plot presentation intervals over a rolling window and report 1% low and 0.1% low frame rates. Read-only measurement; never changes frame timing.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 10, 1, 30, 1, "s"),
         boolSetting("show-low-percentiles", "Show 1% / 0.1% Lows", true),
         floatSetting("target-ms", "Target Frame Time", 4.17, 1.0, 100.0, 0.01, "ms", "Reference line drawn on the graph; 4.17 ms matches 240 FPS.")},
        {"frame pacing", "graph", "fps", "low 1%", "information"}));

    add(module("performance.frametime-graph", "Frame Time Graph",
        "Scrolling per-frame render time graph in milliseconds. Diagnostic overlay only.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 5, 1, 30, 1, "s"),
         intSetting("height", "Graph Height", 120, 40, 400, 10, "px"),
         floatSetting("max-ms", "Vertical Scale", 33.3, 4.0, 200.0, 0.1, "ms", "Frame time at the top of the graph.")},
        {"frametime", "graph", "overlay", "diagnostics"}));

    add(module("performance.fps-graph", "FPS Graph",
        "Rolling frame-rate graph with optional average and minimum markers. Informational only.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 10, 1, 60, 1, "s"),
         boolSetting("show-average", "Show Average", true),
         boolSetting("show-minimum", "Show Minimum", true)},
        {"fps", "graph", "overlay", "information"}));

    add(module("performance.frame-time-histogram", "Frame Time Histogram",
        "Bucket recent frame times into a histogram to expose spikes that averages hide. Reporting only.",
        Category::Performance, Classification::Green, false,
        {intSetting("bins", "Buckets", 60, 10, 200, 5),
         floatSetting("max-ms", "Upper Bound", 50.0, 10.0, 500.0, 1.0, "ms", "Frames slower than this fall into the overflow bucket."),
         intSetting("window", "Sample Window", 10, 1, 60, 1, "s")},
        {"histogram", "frametime", "diagnostics"}));

    add(module("performance.profiler", "Section Profiler",
        "Measure time spent in selected game-loop sections and list the slowest samples. Read-only instrumentation; no behavior is modified.",
        Category::Performance, Classification::Green, false,
        {choiceSetting("scope", "Scope", {"Frame", "Physics", "Render", "Input"}, "Frame"),
         intSetting("sample-window", "Sample Window", 240, 60, 1200, 30, "frames"),
         intSetting("top-entries", "Top Entries", 8, 3, 32, 1)},
        {"profiler", "cpu", "sections", "diagnostics"}));

    add(module("performance.stutter-log", "Stutter Log",
        "Record frames slower than a threshold to a bounded in-memory log with timestamp and scene label for later review.",
        Category::Performance, Classification::Green, false,
        {floatSetting("threshold-ms", "Spike Threshold", 20.0, 4.0, 100.0, 1.0, "ms"),
         intSetting("max-entries", "Maximum Entries", 200, 10, 5000, 10),
         boolSetting("include-graph", "Capture Frame Context", true, "Store the preceding frame times with each entry.")},
        {"stutter", "spike", "log", "diagnostics"}));

    add(module("performance.tps-monitor", "Tick Rate Monitor",
        "Compare observed simulation ticks per second against the 240 Hz Geometry Dash reference and show drift and missed ticks. Informational.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Sample Window", 5, 1, 30, 1, "s"),
         boolSetting("show-missed-ticks", "Show Missed Ticks", true)},
        {"tps", "ticks", "simulation", "monitor"}));

    add(module("performance.input-latency-graph", "Input Latency Graph",
        "Estimate time from input event receipt to the next presented frame and graph it over a rolling window. Estimate only; does not timestamp inside the driver.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 10, 1, 30, 1, "s"),
         boolSetting("show-peak", "Show Peak", true)},
        {"input", "latency", "graph", "information"}));

    add(module("performance.memory-graph", "Memory Graph",
        "Graph process working set and tracked cache size over time so texture and replay memory growth is visible. Read-only.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 30, 1, 120, 1, "s"),
         boolSetting("show-peak", "Show Peak", true),
         intSetting("sample-ms", "Sample Interval", 500, 100, 5000, 100, "ms")},
        {"memory", "graph", "ram", "information"}));

    add(module("performance.cpu-graph", "CPU Usage Graph",
        "Graph process CPU time as a percentage of one core over a rolling window. Uses OS process counters; informational only.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 15, 1, 60, 1, "s"),
         boolSetting("show-per-thread", "Show Per-Thread Lines", false, "Draw one line per observed worker thread when the OS exposes it.")},
        {"cpu", "graph", "usage", "information"}));

    add(module("performance.gpu-graph", "GPU Usage Graph",
        "Graph GPU utilization and frame-buffer memory when the graphics backend exposes counters; shows an explicit unavailable notice otherwise.",
        Category::Performance, Classification::Green, false,
        {intSetting("window", "Rolling Window", 15, 1, 60, 1, "s"),
         boolSetting("show-vram", "Show VRAM", true)},
        {"gpu", "graph", "usage", "information"}));

    add(module("performance.frame-interpolation", "Frame Interpolation",
        "Synthesise in-between presented frames from the previous and current rendered frames to raise perceived smoothness. Interpolated frames can lag one frame behind input and alter visual timing during gameplay; classified Orange.",
        Category::Performance, Classification::Orange, false,
        {choiceSetting("mode", "Mode", {"Blend", "Optical Flow"}, "Blend"),
         floatSetting("strength", "Blend Strength", 50.0, 0.0, 100.0, 5.0, "%", "How far toward the synthesised frame the output leans."),
         intSetting("max-latency-ms", "Maximum Added Latency", 16, 1, 50, 1, "ms")},
        {"interpolation", "frame generation", "smoothing", "performance"}));

    add(module("performance.frame-extrapolation", "Frame Extrapolation",
        "Present a reprojected frame extrapolated ahead from recent motion between simulation updates. Extrapolated positions are predictions and can differ from the actual physics state; classified Orange.",
        Category::Performance, Classification::Orange, false,
        {floatSetting("horizon-ms", "Extrapolation Horizon", 8.0, 1.0, 50.0, 1.0, "ms", "How far ahead the reprojected frame is advanced."),
         boolSetting("clamp-to-tick", "Clamp To Next Tick", true, "Never extrapolate past the next 240 Hz simulation tick."),
         floatSetting("strength", "Strength", 100.0, 0.0, 100.0, 5.0, "%")},
        {"extrapolation", "reprojection", "smoothing", "performance"}));

    add(module("performance.physics-decoupling", "Physics/Render Decoupling",
        "Advance the simulation at a fixed 240 Hz schedule independent of the rendered frame rate. Changes how many simulation steps occur per presented frame compared with the game's own loop, so timing can diverge; classified Orange.",
        Category::Performance, Classification::Orange, false,
        {intSetting("physics-hz", "Physics Rate", 240, 60, 480, 30, "Hz", "Steps per second; 240 matches the Geometry Dash 2.2 reference."),
         intSetting("max-steps-per-frame", "Max Steps Per Frame", 8, 1, 32, 1, "steps", "Upper bound on catch-up steps to avoid a spiral of death."),
         boolSetting("interpolate-render", "Interpolate Rendered State", true, "Blend rendered positions between the last two physics states.")},
        {"physics", "decoupling", "fixed timestep", "performance"}));

    add(module("performance.benchmark-suite", "PULSE Benchmark Suite",
        "PULSE BENCHMARK (spec 32.10): run a warmup followed by repeated timed captures of average FPS, low percentiles, frame-time percentiles, stutter count and memory, then keep the results for comparison and export.",
        Category::Performance, Classification::Green, false,
        {intSetting("warmup", "Warmup", 5, 1, 60, 1, "s", "Samples during warmup are discarded."),
         intSetting("duration", "Capture Duration", 30, 5, 300, 5, "s", "Timed sampling window per run."),
         choiceSetting("scene", "Scene", {"Menu", "Practice", "Stress"}, "Stress"),
         intSetting("runs", "Runs", 3, 1, 10, 1),
         boolSetting("stabilise-clocks", "Stabilise Clocks", true, "Wait for the frame-rate estimate to settle before each run when the backend exposes it.")},
        {"benchmark", "pulse benchmark", "32.10", "suite", "performance"}));

    add(module("benchmark.fps-baseline", "Benchmark: FPS Baseline",
        "PULSE BENCHMARK (spec 32.10): measure average, median and peak presented FPS over a fixed scene window with warmup excluded.",
        Category::Performance, Classification::Green, false,
        {intSetting("duration", "Capture Duration", 30, 5, 120, 5, "s"),
         intSetting("warmup", "Warmup", 5, 1, 60, 1, "s")},
        {"benchmark", "fps", "baseline", "32.10"}));

    add(module("benchmark.stress-test", "Benchmark: Stress Test",
        "PULSE BENCHMARK (spec 32.10): measure FPS and frame time under a configurable synthetic draw workload that scales particle and object emission. Workload is visual only and does not add collision objects.",
        Category::Performance, Classification::Green, false,
        {intSetting("object-count", "Synthetic Objects", 1000, 100, 5000, 100, "objects"),
         intSetting("duration", "Capture Duration", 30, 5, 180, 5, "s"),
         intSetting("ramp-seconds", "Ramp Time", 5, 0, 30, 1, "s", "Time taken to scale from zero to full workload.")},
        {"benchmark", "stress", "load", "32.10"}));

    add(module("benchmark.frame-pacing", "Benchmark: Frame Pacing",
        "PULSE BENCHMARK (spec 32.10): report 1% low, 0.1% low, median and 99th percentile frame time plus the count of intervals exceeding the target. Measurement only.",
        Category::Performance, Classification::Green, false,
        {intSetting("duration", "Capture Duration", 30, 5, 180, 5, "s"),
         floatSetting("target-frame-ms", "Target Frame Time", 4.17, 1.0, 33.34, 0.01, "ms", "Intervals above this count as overruns."),
         boolSetting("capture-histogram", "Capture Histogram", true)},
        {"benchmark", "frame pacing", "1% low", "32.10"}));

    add(module("benchmark.stutter-test", "Benchmark: Stutter Test",
        "PULSE BENCHMARK (spec 32.10): count frames slower than a threshold and report the longest spike with its timestamp during the capture window.",
        Category::Performance, Classification::Green, false,
        {floatSetting("threshold-ms", "Stutter Threshold", 33.3, 16.7, 100.0, 0.1, "ms"),
         intSetting("duration", "Capture Duration", 30, 5, 180, 5, "s"),
         intSetting("max-records", "Stored Spikes", 100, 10, 1000, 10)},
        {"benchmark", "stutter", "spike", "32.10"}));

    add(module("benchmark.memory-profile", "Benchmark: Memory Profile",
        "PULSE BENCHMARK (spec 32.10): sample working set and tracked cache memory through a run and report start, peak, end and growth rate.",
        Category::Performance, Classification::Green, false,
        {intSetting("sample-interval", "Sample Interval", 250, 50, 2000, 50, "ms"),
         intSetting("duration", "Capture Duration", 60, 5, 300, 5, "s")},
        {"benchmark", "memory", "ram", "32.10"}));

    add(module("benchmark.hardware-report", "Benchmark: Hardware Report",
        "PULSE BENCHMARK (spec 32.10): snapshot CPU model and core count, GPU name when queryable, system RAM, OS build and client version alongside benchmark results. Fields the OS does not expose are marked unavailable.",
        Category::Performance, Classification::Green, false,
        {choiceSetting("format", "Summary Format", {"Text", "JSON"}, "Text"),
         boolSetting("include-client-version", "Include Client Version", true)},
        {"benchmark", "hardware", "report", "32.10"}));

    add(module("benchmark.compare", "Benchmark: Compare Runs",
        "PULSE BENCHMARK (spec 32.10): compare the two most recent stored benchmark runs and report deltas for the chosen metric with the sample counts shown.",
        Category::Performance, Classification::Green, false,
        {choiceSetting("metric", "Metric", {"Average FPS", "1% Low FPS", "99th Frame Time", "Stutter Count"}, "Average FPS"),
         boolSetting("flag-regression", "Flag Regression", true, "Mark a run as regressed when the metric worsens by more than the noise band.")},
        {"benchmark", "compare", "delta", "32.10"}));

    add(module("benchmark.export", "Benchmark: Export Report",
        "PULSE BENCHMARK (spec 32.10): export stored benchmark runs to the PULSE exports directory with hardware metadata and optional graph series.",
        Category::Performance, Classification::Green, false,
        {choiceSetting("format", "Format", {"JSON", "CSV", "HTML"}, "JSON"),
         boolSetting("include-graphs", "Include Graph Series", true),
         boolSetting("include-failures", "Include Failed Runs", false)},
        {"benchmark", "export", "report", "32.10"}));

    add(module("benchmark.auto-run", "Benchmark: Auto Run",
        "PULSE BENCHMARK (spec 32.10): run the configured benchmark suite automatically after the client finishes loading and the delay has elapsed. Results are stored only; nothing is uploaded.",
        Category::Performance, Classification::Green, false,
        {intSetting("delay", "Start Delay", 10, 0, 120, 1, "s"),
         boolSetting("only-once", "Only Once Per Install", true, "Skip automatic runs after the first completed suite."),
         choiceSetting("suite", "Suite", {"Quick", "Full"}, "Quick")},
        {"benchmark", "automatic", "32.10"}));

    add(module("performance.process-priority", "Process Priority",
        "Hint the OS scheduler with a CPU priority class for the game process. Changes OS scheduling only; does not alter game timing logic.",
        Category::Performance, Classification::Green, false,
        {choiceSetting("priority", "Priority Class", {"Below Normal", "Normal", "Above Normal", "High"}, "Normal"),
         boolSetting("restore-on-exit", "Restore On Exit", true)},
        {"priority", "scheduler", "process"}));

    add(module("performance.thread-affinity", "Thread Affinity",
        "Restrict PULSE worker threads to a subset of logical CPU cores to reduce migration between performance and efficiency cores. Changes OS scheduling only.",
        Category::Performance, Classification::Green, false,
        {choiceSetting("mask", "Core Selection", {"All Cores", "First Half", "Second Half"}, "All Cores"),
         intSetting("worker-threads", "Worker Threads", 2, 1, 16, 1, "threads")},
        {"affinity", "cpu", "threads", "scheduler"}));

    add(module("performance.shader-cache", "Shader Cache",
        "Keep compiled shaders cached on disk so later level loads skip recompilation. Disk cache only; stale entries are rebuilt when shader sources change.",
        Category::Performance, Classification::Green, true,
        {intSetting("max-size-mb", "Maximum Cache Size", 512, 64, 4096, 64, "MB"),
         boolSetting("clear-on-version-change", "Clear On Client Update", true)},
        {"shader", "cache", "loading"}));

    add(module("performance.asset-preload", "Level Asset Preload",
        "Warm upcoming level textures and audio while the current screen is idle. Can cause a one-time read hitch when preloading starts; presentation only.",
        Category::Performance, Classification::Green, false,
        {intSetting("ahead", "Preload Ahead", 1, 0, 8, 1, "levels"),
         intSetting("budget-mb", "Memory Budget", 128, 16, 2048, 16, "MB", "Stop preloading when the tracked cache would exceed this budget.")},
        {"preload", "assets", "loading"}));

    add(module("performance.async-loading", "Asynchronous Asset Loading",
        "Decode textures and audio on PULSE worker threads instead of the main thread. Assets may appear a frame or two later than synchronous loading; simulation is untouched.",
        Category::Performance, Classification::Green, false,
        {intSetting("worker-threads", "Worker Threads", 2, 1, 8, 1, "threads"),
         boolSetting("skip-on-low-memory", "Skip On Low Memory", true, "Fall back to synchronous loading when the OS reports low available memory.")},
        {"async", "loading", "assets", "threads"}));
}

} // namespace pulse::catalog
