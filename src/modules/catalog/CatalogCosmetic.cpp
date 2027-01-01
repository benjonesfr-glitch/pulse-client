#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Cosmetic. Trails, death effects, player look, world colors and
// packaging. Every entry is pure appearance and stays GREEN.
void registerCatalogCosmetic(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    const std::vector<std::string> palette = {
        "Default", "Player", "White", "Red", "Orange", "Yellow", "Green", "Mint", "Cyan", "Blue", "Violet", "Pink"
    };

    add(module("cosmetic.trail-changer", "Trail Changer",
        "Override the player trail with a chosen trail ID, color mode, opacity and glow.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("override", "Override Trail", false),
         intSetting("trail-id", "Trail ID", 1, 1, 99, 1),
         choiceSetting("color-mode", "Color Mode", {"Default", "Player", "Custom", "Gradient", "Rainbow"}, "Default"),
         choiceSetting("color", "Custom Color", palette, "Player"),
         floatSetting("opacity", "Opacity", 1.0, 0.1, 1.0, 0.05),
         floatSetting("length", "Length Scale", 1.0, 0.25, 2.0, 0.05),
         boolSetting("glow", "Glow", true)},
        {"trail", "cosmetic", "player"}));

    add(module("cosmetic.wave-trail", "Wave Trail",
        "Customize or hide the wave trail: solid, gradient or rainbow color, thickness and visibility.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("override-color", "Override Color", false),
         choiceSetting("color-mode", "Color Mode", {"Default", "Solid", "Gradient", "Rainbow"}, "Solid"),
         choiceSetting("color", "Solid Color", palette, "Cyan"),
         floatSetting("thickness", "Thickness Scale", 1.0, 0.5, 2.0, 0.05),
         boolSetting("hide", "Hide Wave Trail", false)},
        {"trail", "wave", "cosmetic"}));

    add(module("cosmetic.vehicle-trails", "Vehicle Trails",
        "Override ship and UFO thruster trails with a chosen style, size and opacity.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("override", "Override Vehicle Trails", false),
         choiceSetting("style", "Style", {"Default", "Solid", "Fade", "Rainbow"}, "Default"),
         floatSetting("size", "Size Scale", 1.0, 0.5, 2.0, 0.05),
         floatSetting("opacity", "Opacity", 1.0, 0.1, 1.0, 0.05)},
        {"trail", "ship", "ufo", "cosmetic"}));

    add(module("cosmetic.death-effect", "Death Effect Changer",
        "Override the death effect with a chosen effect ID, size multiplier, or hide it entirely.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("override", "Override Death Effect", false),
         intSetting("effect-id", "Effect ID", 1, 1, 49, 1),
         floatSetting("size", "Size Scale", 1.0, 0.5, 2.0, 0.05),
         boolSetting("hide", "Hide Death Effect", false)},
        {"death-effect", "cosmetic"}));

    add(module("cosmetic.player-glow", "Player Glow",
        "Force the player glow on or off and optionally recolor it with a custom glow color.",
        Category::Cosmetic, Classification::Green, false,
        {choiceSetting("mode", "Glow Mode", {"Default", "Force On", "Force Off"}, "Default"),
         boolSetting("custom-color", "Custom Glow Color", false),
         intSetting("color-id", "Glow Color ID", 0, 0, 63, 1),
         floatSetting("intensity", "Intensity", 1.0, 0.5, 2.0, 0.05)},
        {"glow", "cosmetic", "player"}));

    add(module("cosmetic.player-scale", "Player Scale",
        "Visually scale the player icon for recordings and thumbnails. Purely a render-side scale.",
        Category::Cosmetic, Classification::Green, false,
        {floatSetting("scale", "Scale", 1.0, 0.5, 2.0, 0.05)},
        {"scale", "cosmetic", "player"}));

    add(module("cosmetic.player-opacity", "Player Opacity",
        "Control the player's render opacity for ghosted and cinematic looks.",
        Category::Cosmetic, Classification::Green, false,
        {floatSetting("opacity", "Opacity", 1.0, 0.1, 1.0, 0.05)},
        {"opacity", "cosmetic", "player"}));

    add(module("cosmetic.player-outline", "Player Outline",
        "Draw a colored outline ring around the player icon for stream and thumbnail readability.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("enabled", "Enable Outline", false),
         choiceSetting("color", "Outline Color", palette, "White"),
         floatSetting("width", "Outline Width", 2.0, 1.0, 4.0, 0.5, "px")},
        {"outline", "cosmetic", "player"}));

    add(module("cosmetic.background", "Background Override",
        "Swap the level background and ground textures with chosen background and ground IDs.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("override", "Override Background", false),
         intSetting("bg-id", "Background ID", 1, 1, 59, 1),
         intSetting("ground-id", "Ground ID", 1, 1, 38, 1)},
        {"background", "cosmetic"}));

    add(module("cosmetic.background-color", "Background & Ground Color",
        "Recolor the level background and ground independently of the level's own color channels.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("override-bg", "Override Background Color", false),
         choiceSetting("bg-color", "Background Color", palette, "Default"),
         boolSetting("override-ground", "Override Ground Color", false),
         choiceSetting("ground-color", "Ground Color", palette, "Default")},
        {"background", "color", "cosmetic"}));

    add(module("cosmetic.color-cycling", "Color Cycling",
        "Animate player, background and trail colors over time with a hue sweep, random or palette pattern.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("cycle-player", "Cycle Player Colors", true),
         boolSetting("cycle-bg", "Cycle Background & Ground", false),
         boolSetting("cycle-trail", "Cycle Trail Color", false),
         choiceSetting("pattern", "Pattern", {"Hue Sweep", "Random", "Palette"}, "Hue Sweep"),
         floatSetting("speed", "Speed", 0.5, 0.1, 5.0, 0.1, "x"),
         boolSetting("sync-all", "Sync All Cycled Colors", true)},
        {"color", "cycle", "cosmetic"}));

    add(module("cosmetic.screen-tint", "Screen Tint",
        "Lay a subtle colored tint over the game view for mood or recording aesthetics.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("enabled", "Enable Tint", false),
         choiceSetting("color", "Tint Color", palette, "Blue"),
         floatSetting("opacity", "Opacity", 0.1, 0.02, 0.6, 0.01)},
        {"tint", "cosmetic"}));

    add(module("cosmetic.progress-bar", "Progress Bar Styling",
        "Restyle the in-level progress bar: visibility, placement, percentage readout and decimals.",
        Category::Cosmetic, Classification::Green, false,
        {choiceSetting("style", "Style", {"Default", "Minimal", "Classic", "Hidden"}, "Default"),
         boolSetting("show-percent", "Show Percentage", true),
         intSetting("percent-decimals", "Percent Decimals", 0, 0, 2, 1),
         choiceSetting("position", "Position", {"Top", "Bottom"}, "Top")},
        {"progress", "cosmetic", "hud"}));

    add(module("cosmetic.texture-pack", "Texture Pack",
        "Load a custom texture pack from a chosen slot and apply it to sprites and UI independently.",
        Category::Cosmetic, Classification::Green, false,
        {boolSetting("enabled", "Enable Texture Pack", false),
         intSetting("slot", "Pack Slot", 1, 1, 8, 1),
         choiceSetting("resolution", "Resolution", {"Default", "1x", "2x", "4x"}, "Default"),
         boolSetting("sprites", "Apply to Sprites", true),
         boolSetting("ui", "Apply to UI", false)},
        {"texture", "pack", "cosmetic"}));
}

} // namespace pulse::catalog
