#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Hitboxes (expansion spec section 18).
// Every entry is an informational overlay and stays GREEN, matching the
// existing hitboxes.player and hitboxes.objects entries in CatalogCore.
// The section-18 player/object entries use distinct hitbox.* ids so all listed
// items are registered without colliding with the legacy hitboxes.* modules.
void registerCatalogHitboxes(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    const std::vector<std::string> colors = {
        "Green", "Red", "Cyan", "Amber", "Blue", "Magenta", "Yellow", "Orange", "White", "Pink", "Purple"
    };

    add(module("hitbox.master", "Show Hitboxes",
        "Master switch for the hitbox overlay. Draws collision geometry over gameplay using the category colors from the Hitbox Color Editor.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-all-categories", "Show All Categories", true),
         intSetting("max-hitboxes", "Max Drawn Hitboxes", 2048, 64, 10000, 64),
         boolSetting("world-layer", "Draw In World Layer", true)},
        {"hitbox", "overlay", "debug", "collision"}));

    add(module("hitbox.on-death", "Show Hitboxes on Death",
        "Keep the hitbox overlay visible for a short window after a death so the killing collision can be inspected.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("duration", "Death Display Time", 1.0, 0.1, 10.0, 0.1, "s"),
         boolSetting("freeze-frame", "Freeze On Death Frame", true),
         boolSetting("include-death-effect", "Include Death Effect Bounds", false)},
        {"hitbox", "death", "debug"}));

    add(module("hitbox.while-paused", "Show Hitboxes While Paused",
        "Keep hitboxes visible while the game is paused, including when normal gameplay drawing is suspended.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("dim-world", "Dim World Behind Hitboxes", true),
         boolSetting("force-visible", "Show Paused-Only Categories", true)},
        {"hitbox", "pause", "overlay"}));

    add(module("hitbox.during-practice", "Show Hitboxes During Practice",
        "Enable hitbox drawing only while practice mode is active, including checkpoint and StartPos markers.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-checkpoints", "Show Checkpoint Hitboxes", true),
         boolSetting("show-start-positions", "Show StartPos Hitboxes", true),
         boolSetting("show-respawn-path", "Show Respawn Path", false)},
        {"hitbox", "practice", "overlay"}));

    add(module("hitbox.player", "Show Player Hitboxes",
        "Draw the player collision hitbox in the hitbox overlay pass, sized for the current gamemode and mini state.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("fill", "Translucent Fill", true),
         boolSetting("show-mini-scale", "Apply Mini Scale", true),
         boolSetting("show-rotation", "Follow Player Rotation", true)},
        {"hitbox", "player", "overlay", "debug"}));

    add(module("hitbox.objects", "Show Object Hitboxes",
        "Draw collision hitboxes for visible level objects in the hitbox overlay pass: solids, hazards and interactives.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("solids", "Solids & Slopes", true),
         boolSetting("hazards", "Hazards", true),
         boolSetting("interactives", "Portals, Orbs & Pads", true)},
        {"hitbox", "objects", "overlay", "debug"}));

    add(module("hitbox.inner", "Show Inner Hitbox",
        "Draw the smaller inner player hitbox used for tight hazard contact inside the normal collision box.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("scale", "Inner Box Scale", 0.4, 0.1, 0.9, 0.05),
         choiceSetting("color", "Inner Color", colors, "White"),
         boolSetting("inner-fill", "Fill Inner Box", false)},
        {"hitbox", "player", "inner", "debug"}));

    add(module("hitbox.outer", "Show Outer Hitbox",
        "Draw the outer player bounds used for portal, speed and rotation interactions around the collision box.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("scale", "Outer Box Scale", 1.0, 1.0, 1.5, 0.05),
         choiceSetting("color", "Outer Color", colors, "Cyan"),
         boolSetting("outline-only", "Outline Only", true)},
        {"hitbox", "player", "outer", "debug"}));

    add(module("hitbox.rotated", "Show Rotated Hitboxes",
        "Draw object hitboxes in their rotated local frame instead of an axis-aligned world box.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-axes", "Show Local Axes", true),
         boolSetting("fill-rotated", "Fill Rotated Shapes", false),
         intSetting("segments", "Circle Segments", 24, 8, 64, 4)},
        {"hitbox", "rotated", "collision", "debug"}));

    add(module("hitbox.spikes", "Show Spike Hitboxes",
        "Draw the reduced collision hitboxes of spikes rather than their full sprite bounds.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-impact-box", "Show Impact Box", true),
         boolSetting("show-tip", "Show Tip Point", false)},
        {"hitbox", "spike", "hazard", "debug"}));

    add(module("hitbox.saws", "Show Saw Hitboxes",
        "Draw circular hitboxes for saws using their true hazard radius.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-radius", "Show Radius", true),
         boolSetting("show-center", "Show Saw Center", true),
         intSetting("segments", "Circle Segments", 32, 8, 96, 4)},
        {"hitbox", "saw", "hazard", "debug"}));

    add(module("hitbox.blocks", "Show Block Hitboxes",
        "Draw axis-aligned collision boxes for solid blocks and walls.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-edges", "Show Edges", true),
         boolSetting("show-solid-face", "Show Solid Faces", true)},
        {"hitbox", "block", "solid", "debug"}));

    add(module("hitbox.slopes", "Show Slope Hitboxes",
        "Draw the collision triangle and hypotenuse of slopes instead of only their bounding box.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-hypotenuse", "Show Hypotenuse", true),
         boolSetting("show-baseline", "Show Baseline", false),
         floatSetting("tolerance", "Edge Tolerance", 0.5, 0.0, 5.0, 0.25, "px")},
        {"hitbox", "slope", "solid", "debug"}));

    add(module("hitbox.hazards", "Show Hazard Hitboxes",
        "Draw combined hazard hitboxes for spikes, saws and other instant-death geometry in the hazard color.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("spikes", "Spikes", true),
         boolSetting("saws", "Saws", true),
         boolSetting("other-hazards", "Other Hazards", true)},
        {"hitbox", "hazard", "debug"}));

    add(module("hitbox.orb-activation", "Show Orb Activation",
        "Highlight orbs with their activation radius and click timing ring.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-radius", "Show Activation Radius", true),
         floatSetting("radius-scale", "Radius Scale", 1.0, 0.5, 2.0, 0.05, "x"),
         boolSetting("show-timing-ring", "Show Timing Ring", true)},
        {"hitbox", "orb", "interactive", "debug"}));

    add(module("hitbox.portal-activation", "Show Portal Activation",
        "Highlight portal activation boxes and indicate which side triggers entry.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-entry", "Show Entry Box", true),
         boolSetting("show-exit", "Show Exit Box", false),
         boolSetting("show-preview", "Show Target Mode Ghost", true)},
        {"hitbox", "portal", "interactive", "debug"}));

    add(module("hitbox.pad-activation", "Show Pad Activation",
        "Highlight pads, their activation bounds and the direction they launch the player.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-radius", "Show Activation Bounds", true),
         boolSetting("show-direction", "Show Launch Direction", true)},
        {"hitbox", "pad", "interactive", "debug"}));

    add(module("hitbox.trigger-activation", "Show Trigger Activation",
        "Show trigger volumes and activation bounds while the hitbox overlay is active.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-radius", "Show Trigger Radius", true),
         boolSetting("show-groups", "Show Trigger Groups", false),
         boolSetting("hide-invisible", "Skip Invisible Triggers", false)},
        {"hitbox", "trigger", "interactive", "debug"}));

    add(module("hitbox.invisible-collision", "Show Invisible Collision",
        "Reveal collision boxes for objects that are visually hidden or fully transparent to the player.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("outline-only", "Outline Only", true),
         choiceSetting("style", "Marker Style", {"Dashed", "Solid", "Pulsing"}, "Dashed")},
        {"hitbox", "invisible", "collision", "debug"}));

    add(module("hitbox.trail", "Show Hitbox Trail",
        "Draw a positional trail of recent player hitboxes across physics ticks.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-ticks", "Show Tick Markers", true),
         intSetting("interval", "Sample Interval", 1, 1, 16, 1, "ticks")},
        {"hitbox", "trail", "player", "debug"}));

    add(module("hitbox.trail-length", "Hitbox Trail Length",
        "Number of recent physics ticks retained for the hitbox trail.",
        Category::Hitboxes, Classification::Green, false,
        {intSetting("ticks", "Trail Length", 24, 2, 240, 1, "ticks"),
         boolSetting("include-rotation", "Include Rotation Ghosts", true)},
        {"hitbox", "trail", "debug"}));

    add(module("hitbox.trail-fade", "Hitbox Trail Fade",
        "Fade older hitbox trail samples from full opacity down to transparent.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("strength", "Fade Strength", 0.85, 0.0, 1.0, 0.05),
         choiceSetting("curve", "Fade Curve", {"Linear", "Quadratic", "Exponential"}, "Linear")},
        {"hitbox", "trail", "debug"}));

    add(module("hitbox.previous-frame", "Show Previous Frame",
        "Overlay the previous physics tick's player and object hitboxes for frame-to-frame comparison.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("player-only", "Player Only", false),
         choiceSetting("style", "Ghost Style", {"Outline", "Filled", "Dotted"}, "Outline")},
        {"hitbox", "previous", "frame", "debug"}));

    add(module("hitbox.collision-point", "Show Collision Point",
        "Mark the exact contact point of the latest collision or hazard touch.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("show-last-only", "Show Last Contact Only", true),
         floatSetting("size", "Marker Size", 4.0, 1.0, 16.0, 0.5, "px")},
        {"hitbox", "collision", "marker", "debug"}));

    add(module("hitbox.collision-normal", "Show Collision Normal",
        "Draw the surface normal vector at the latest collision contact point.",
        Category::Hitboxes, Classification::Green, false,
        {boolSetting("normalize", "Normalize Arrow", true),
         floatSetting("length", "Arrow Length", 18.0, 4.0, 64.0, 1.0, "px")},
        {"hitbox", "collision", "normal", "debug"}));

    add(module("hitbox.near-misses", "Show Near Misses",
        "Highlight near misses where the player passes within a configured distance of a hazard without dying.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("threshold", "Near-Miss Threshold", 6.0, 0.5, 32.0, 0.5, "px"),
         boolSetting("flash", "Flash On Near Miss", true),
         intSetting("max-markers", "Max Near-Miss Markers", 16, 1, 128, 1)},
        {"hitbox", "near-miss", "hazard", "debug"}));

    add(module("hitbox.collision-distance", "Show Collision Distance",
        "Show the remaining distance between the player hitbox and the closest solid or hazard.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("update-hz", "Update Rate", 60.0, 1.0, 240.0, 1.0, "Hz"),
         boolSetting("show-label", "Show Distance Label", true)},
        {"hitbox", "collision", "distance", "debug"}));

    add(module("hitbox.player-center", "Show Player Center",
        "Mark the player's collision centre with a crosshair.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("size", "Crosshair Size", 6.0, 2.0, 24.0, 1.0, "px"),
         choiceSetting("color", "Center Color", colors, "White")},
        {"hitbox", "player", "center", "debug"}));

    add(module("hitbox.object-centers", "Show Object Centers",
        "Mark the geometric centre of each drawn object hitbox.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("size", "Center Marker Size", 4.0, 1.0, 16.0, 0.5, "px"),
         boolSetting("solid-only", "Solids Only", false)},
        {"hitbox", "object", "center", "debug"}));

    add(module("hitbox.fill", "Hitbox Fill",
        "Draw translucent fill inside hitbox outlines so overlapping collision boxes stay readable.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("fill-opacity", "Fill Opacity", 0.25, 0.0, 1.0, 0.05),
         boolSetting("pattern", "Hatched Fill", false),
         boolSetting("hazards-only", "Hazards Only", false)},
        {"hitbox", "fill", "appearance"}));

    add(module("hitbox.thickness", "Hitbox Thickness",
        "Control the hitbox outline stroke width.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("width", "Outline Width", 1.5, 0.5, 8.0, 0.5, "px"),
         boolSetting("scale-with-zoom", "Scale With Camera Zoom", true),
         choiceSetting("join", "Line Join", {"Miter", "Round", "Bevel"}, "Round")},
        {"hitbox", "thickness", "appearance"}));

    add(module("hitbox.opacity", "Hitbox Opacity",
        "Control overall hitbox overlay opacity.",
        Category::Hitboxes, Classification::Green, false,
        {floatSetting("opacity", "Overlay Opacity", 0.85, 0.05, 1.0, 0.05),
         boolSetting("dim-inactive", "Dim Inactive Categories", false)},
        {"hitbox", "opacity", "appearance"}));

    add(module("hitbox.color-editor", "Hitbox Color Editor",
        "Choose independent hitbox colors for every object category and debug marker.",
        Category::Hitboxes, Classification::Green, false,
        {choiceSetting("color-player", "Player Color", colors, "Cyan"),
         choiceSetting("color-solid", "Solid Color", colors, "Green"),
         choiceSetting("color-hazard", "Hazard Color", colors, "Red"),
         choiceSetting("color-interactive", "Interactive Color", colors, "Amber"),
         choiceSetting("color-trigger", "Trigger Color", colors, "Blue"),
         choiceSetting("color-invisible", "Invisible Collision Color", colors, "Magenta"),
         choiceSetting("color-center", "Center Marker Color", colors, "White"),
         choiceSetting("color-collision", "Collision Marker Color", colors, "Yellow"),
         choiceSetting("color-previous-frame", "Previous Frame Color", colors, "Purple")},
        {"hitbox", "color", "appearance", "editor"}));

    add(module("hitbox.render-distance", "Hitbox Render Distance",
        "Limit hitbox drawing to objects within a world-space distance of the player.",
        Category::Hitboxes, Classification::Green, false,
        {intSetting("distance", "Render Distance", 2400, 100, 10000, 100, "px"),
         boolSetting("include-offscreen", "Include Off-screen Prediction", false),
         boolSetting("fade-edge", "Fade At Edge", true)},
        {"hitbox", "distance", "performance"}));

    add(module("hitbox.only-relevant", "Show Only Relevant Hitboxes",
        "Draw only hitboxes relevant to the player's current situation instead of every nearby object.",
        Category::Hitboxes, Classification::Green, false,
        {choiceSetting("scope", "Relevance Scope", {"Near Player", "On Screen", "Hazardous Only", "Interactive Only"}, "Near Player"),
         floatSetting("margin", "Relevance Margin", 120.0, 16.0, 1000.0, 16.0, "px"),
         boolSetting("always-player", "Always Include Player", true)},
        {"hitbox", "relevant", "filter", "debug"}));
}

} // namespace pulse::catalog
