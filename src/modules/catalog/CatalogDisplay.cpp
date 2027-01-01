#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Display (expansion spec section 24 — Display & Performance,
// display-side presentation controls). Frame-rate controls are Orange because
// Geometry Dash ties simulation timing to frame updates; pure presentation and
// informational readouts are Green.
void registerCatalogDisplay(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    add(module("display.fps-unlock", "FPS Unlock",
        "Lift the renderer frame-rate ceiling so frames present as fast as the GPU and display allow. Changes the game's update cadence, which can alter physics timing in Geometry Dash; latching classification is Orange.",
        Category::Display, Classification::Orange, false,
        {intSetting("target-fps", "Target FPS", 480, 60, 1000, 10, "fps", "Upper frame-rate ceiling applied while unlocked."),
         boolSetting("require-foreground", "Only While Focused", true, "Release the ceiling only while the game window has focus.")},
        {"fps", "framerate", "unlock", "performance"}));

    add(module("display.fps-cap", "FPS Cap",
        "Apply a fixed render frame-rate ceiling. Lower caps change how often the game updates per second and can alter frame-timed physics; latching classification is Orange.",
        Category::Display, Classification::Orange, false,
        {intSetting("cap", "Frame Cap", 120, 30, 480, 1, "fps", "Maximum rendered frames per second.")},
        {"fps", "framerate", "limit", "performance"}));

    add(module("display.vsync", "Vertical Sync",
        "Synchronise buffer presentation with the display refresh rate when the renderer exposes a swap interval. Presentation preference; may lower effective FPS on 60 Hz panels.",
        Category::Display, Classification::Green, true,
        {choiceSetting("mode", "Swap Mode", {"Off", "On", "Adaptive"}, "On", "Adaptive falls back to immediate presentation when frames miss the refresh deadline.")},
        {"vsync", "tearing", "display"}));

    add(module("display.window-mode", "Window Mode",
        "Choose how the game window is presented: windowed, exclusive fullscreen or borderless fullscreen.",
        Category::Display, Classification::Green, true,
        {choiceSetting("mode", "Mode", {"Windowed", "Fullscreen", "Borderless"}, "Fullscreen")},
        {"window", "fullscreen", "borderless"}));

    add(module("display.resolution", "Render Resolution",
        "Request a specific back-buffer width and height when running windowed or borderless. Values outside the monitor's supported modes are ignored by the window system.",
        Category::Display, Classification::Green, false,
        {intSetting("width", "Width", 1920, 640, 7680, 1, "px"),
         intSetting("height", "Height", 1080, 360, 4320, 1, "px"),
         boolSetting("keep-aspect", "Keep Aspect Ratio", true, "Letterbox rather than stretch when the requested size differs from the display aspect.")},
        {"resolution", "window", "size"}));

    add(module("display.window-scale", "Window Scale",
        "Scale the game window relative to its requested resolution without changing internal render resolution.",
        Category::Display, Classification::Green, false,
        {floatSetting("scale", "Window Scale", 1.0, 0.5, 2.0, 0.05, "x")},
        {"window", "scale", "size"}));

    add(module("display.render-scale", "Render Scale",
        "Render the scene at a percentage of the window resolution and upscale to the window. Lower values reduce GPU load at the cost of sharpness; presentation only.",
        Category::Display, Classification::Green, false,
        {intSetting("percent", "Render Scale", 100, 50, 200, 5, "%", "100% matches the window back-buffer."),
         choiceSetting("filter", "Upscale Filter", {"Nearest", "Linear"}, "Linear")},
        {"render", "resolution", "upscale", "quality"}));

    add(module("display.shader-quality", "Shader Quality",
        "Select the renderer's shader fidelity tier. Cosmetic quality preset only; does not change simulation rate.",
        Category::Display, Classification::Green, true,
        {choiceSetting("tier", "Tier", {"Low", "Medium", "High"}, "High")},
        {"shader", "quality", "renderer"}));

    add(module("display.low-detail", "Low Detail Mode",
        "Suppress decorative particles, glow layers and non-gameplay background effects to reduce draw calls. Draws nothing extra and leaves level geometry unchanged.",
        Category::Display, Classification::Green, false,
        {boolSetting("particles", "Skip Particles", true),
         boolSetting("glow", "Skip Glow", true),
         boolSetting("background", "Simplify Background", true),
         boolSetting("ground", "Simplify Ground", false)},
        {"lowdetail", "ldm", "performance", "particles"}));

    add(module("display.particle-limit", "Particle Limit",
        "Cap the fraction of decorative particles submitted for rendering. Purely visual; does not alter object collision or timing.",
        Category::Display, Classification::Green, false,
        {intSetting("percent", "Particle Budget", 100, 0, 100, 5, "%", "Percentage of decorative particles allowed to draw.")},
        {"particles", "budget", "performance"}));

    add(module("display.texture-filter", "Texture Filtering",
        "Choose the magnification filter for game textures. Changes texel sharpness only.",
        Category::Display, Classification::Green, true,
        {choiceSetting("filter", "Filter", {"Nearest", "Linear"}, "Linear")},
        {"texture", "filter", "quality"}));

    add(module("display.antialiasing", "Anti-Aliasing",
        "Select a presentation anti-aliasing mode when supported by the graphics backend. Purely visual; unsupported modes are left at Off.",
        Category::Display, Classification::Green, false,
        {choiceSetting("mode", "Mode", {"Off", "FXAA", "MSAA 2x", "MSAA 4x"}, "Off")},
        {"antialiasing", "msaa", "fxaa", "quality"}));

    add(module("display.fps-counter", "Display FPS Counter",
        "Show a small frame-rate counter on the game window, separate from the PULSE HUD readouts. Informational only.",
        Category::Display, Classification::Green, false,
        {choiceSetting("corner", "Corner", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Top Right"),
         floatSetting("scale", "Scale", 0.8, 0.5, 2.0, 0.05, "x"),
         boolSetting("background", "Background Panel", true),
         intSetting("update-ms", "Update Interval", 250, 50, 2000, 50, "ms")},
        {"fps", "counter", "overlay", "informational"}));

    add(module("display.refresh-rate", "Display Refresh Reference",
        "Report the refresh rate PULSE assumes when presenting frame-cap guidance and pacing thresholds. Informational; does not change the monitor mode.",
        Category::Display, Classification::Green, false,
        {intSetting("hz", "Refresh Rate", 60, 30, 360, 1, "Hz")},
        {"refresh", "display", "information"}));

    add(module("display.ultrawide", "Ultrawide Framing",
        "Adjust menu and overlay framing for wide aspect ratios so HUD elements stay inside the safe area. Cosmetic layout only.",
        Category::Display, Classification::Green, false,
        {floatSetting("safe-margin", "Safe Margin", 4.0, 0.0, 15.0, 0.5, "%", "Horizontal margin reserved at each edge.")},
        {"ultrawide", "aspect", "layout"}));

    add(module("display.memory-readout", "Memory Readout",
        "Display the process working set and peak allocation as an informational overlay. Values are sampled from the OS, not estimated.",
        Category::Display, Classification::Green, false,
        {choiceSetting("position", "Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Bottom Right"),
         intSetting("refresh-ms", "Refresh Interval", 1000, 100, 5000, 100, "ms"),
         boolSetting("show-peak", "Show Peak", true)},
        {"memory", "ram", "overlay", "information"}));

    add(module("display.memory-trim", "Memory Trim",
        "Release unused texture and audio caches after a level exits to lower resident memory. Trimming may cause a brief hitch on the next load while assets are read back.",
        Category::Display, Classification::Green, false,
        {intSetting("threshold-mb", "Trim Above", 1024, 64, 8192, 64, "MB", "Only trim when the tracked cache exceeds this size."),
         boolSetting("on-level-exit", "On Level Exit", true),
         boolSetting("on-menu", "On Return To Menu", false)},
        {"memory", "cache", "cleanup"}));

    add(module("display.profiler-overlay", "Display Profiler Overlay",
        "Compact on-screen frame profiler showing frame time, draw-call estimate and update cost for the current scene. Read-only diagnostic.",
        Category::Display, Classification::Green, false,
        {choiceSetting("mode", "Mode", {"Frame Time", "CPU Sections", "Memory"}, "Frame Time"),
         intSetting("sample-window", "Sample Window", 240, 60, 600, 30, "frames"),
         floatSetting("scale", "Scale", 0.75, 0.5, 1.5, 0.05, "x")},
        {"profiler", "overlay", "diagnostics"}));

    add(module("display.tps-readout", "Simulation Tick Readout",
        "Show the observed simulation tick rate against the 240 Hz Geometry Dash reference so frame and tick drift are distinguishable. Informational only.",
        Category::Display, Classification::Green, false,
        {intSetting("window", "Sample Window", 5, 1, 30, 1, "s"),
         boolSetting("show-deviation", "Show Deviation", true, "Show difference from the 240 Hz reference in ticks per second.")},
        {"tps", "ticks", "simulation", "information"}));

    add(module("display.background-fps", "Unfocused FPS Cap",
        "Throttle rendering while the game window is not focused to save power. Because this changes the frame cadence, gameplay that continues while unfocused can be affected; classified Orange.",
        Category::Display, Classification::Orange, false,
        {intSetting("fps", "Unfocused Cap", 30, 5, 240, 5, "fps")},
        {"fps", "background", "unfocused", "power"}));

    add(module("display.overlay-fps", "Overlay Refresh Rate",
        "Limit how often the PULSE overlay redraws itself. Affects only overlay responsiveness, never the game or simulation.",
        Category::Display, Classification::Green, true,
        {intSetting("fps", "Overlay Refresh", 60, 15, 120, 5, "fps")},
        {"overlay", "fps", "ui"}));

    add(module("display.gpu-preference", "GPU Preference",
        "Hint to the OS which graphics processor the game should use on hybrid-GPU laptops. The hint may be ignored by the driver.",
        Category::Display, Classification::Green, false,
        {choiceSetting("preference", "Preference", {"Auto", "High Performance", "Integrated"}, "Auto")},
        {"gpu", "hybrid", "performance"}));

    add(module("display.ui-scale", "Interface Scale",
        "Scale PULSE menus and overlays relative to their default size. Accessibility-oriented layout control; does not affect game rendering scale.",
        Category::Display, Classification::Green, false,
        {floatSetting("scale", "UI Scale", 100.0, 50.0, 200.0, 5.0, "%")},
        {"ui", "scale", "accessibility"}));

    add(module("display.cursor-auto-hide", "Auto-Hide Cursor",
        "Hide the mouse cursor after a period without movement while in gameplay. Cosmetic only; cursor reappears on any mouse motion.",
        Category::Display, Classification::Green, false,
        {intSetting("delay", "Idle Delay", 3, 1, 30, 1, "s"),
         boolSetting("gameplay-only", "Gameplay Only", true)},
        {"cursor", "mouse", "hide"}));
}

} // namespace pulse::catalog
