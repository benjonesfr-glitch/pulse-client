#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Effect Removal & Accessibility.
// Removal of effects that can hide gameplay information (particles, decor, portal
// effects, pulses) latches YELLOW; pure accessibility and cosmetic toggles stay GREEN.
void registerCatalogEffects(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("effects.remove-particles", "Remove Particles",
        "Disable player, object, ground and weather particle emitters that can obscure hazards and collectibles. Yellow-assisted.",
        Category::Effects, Classification::Yellow, false,
        {boolSetting("player-particles", "Player Particles", true),
         boolSetting("object-particles", "Object Particles", true),
         boolSetting("ground-particles", "Ground Particles", true),
         boolSetting("weather", "Rain, Snow & Weather", true)},
        {"particles", "effects", "removal"}));

    add(module("effects.remove-obstacles", "Decor Visibility",
        "Ghost, hollow or hide decorative objects that block the view of gameplay elements. Yellow-assisted.",
        Category::Effects, Classification::Yellow, false,
        {choiceSetting("mode", "Mode", {"Off", "Ghost", "Hollow", "Hidden"}, "Off"),
         floatSetting("opacity", "Opacity", 0.25, 0.0, 0.5, 0.05),
         boolSetting("background-decor", "Background Decor", true),
         boolSetting("foreground-decor", "Foreground Decor", true)},
        {"decor", "obstacles", "effects", "removal"}));

    add(module("effects.remove-portal-effects", "Remove Portal Effects",
        "Hide portal entry flashes, portal rings and portal particles that mask the area around portals. Yellow-assisted.",
        Category::Effects, Classification::Yellow, false,
        {boolSetting("entry-effect", "Portal Entry Effect", true),
         boolSetting("portal-particles", "Portal Particles", true),
         boolSetting("portal-ring", "Portal Ring", true)},
        {"portal", "effects", "removal"}));

    add(module("effects.remove-pulses", "Freeze Object Pulses",
        "Stop pulse triggers and pulsing object glow from animating over gameplay elements. Yellow-assisted.",
        Category::Effects, Classification::Yellow, false,
        {boolSetting("pulse-triggers", "Pulse Triggers", true),
         boolSetting("pulsing-objects", "Pulsing Objects", true),
         boolSetting("pulse-orbs", "Pulse Orbs & Pads", true)},
        {"pulse", "effects", "removal"}));

    add(module("effects.remove-camera-effects", "Remove Camera Effects",
        "Suppress screen shake, camera zoom and camera rotation for a steadier view.",
        Category::Effects, Classification::Green, false,
        {boolSetting("shake", "Screen Shake", true),
         boolSetting("zoom", "Camera Zoom", true),
         boolSetting("rotation", "Camera Rotation", false)},
        {"camera", "shake", "effects"}));

    add(module("effects.remove-flash", "Remove Flash Effects",
        "Cap or suppress full-screen flashes from level events and flash triggers.",
        Category::Effects, Classification::Green, false,
        {boolSetting("level-flash", "Level Flash", true),
         boolSetting("flash-trigger", "Flash Trigger", true),
         boolSetting("background-flash", "Background Flash", true),
         floatSetting("flash-limit", "Max Flash Brightness", 0.2, 0.0, 1.0, 0.05)},
        {"flash", "accessibility", "effects"}));

    add(module("effects.remove-glow", "Remove Object Glow",
        "Disable the glow layer on objects, orbs and portals to cut visual noise.",
        Category::Effects, Classification::Green, false,
        {boolSetting("glow-objects", "Glow Objects", true),
         boolSetting("glow-orbs", "Glow Orbs & Pads", true),
         boolSetting("glow-portals", "Glow Portals", true)},
        {"glow", "effects", "removal"}));

    add(module("effects.remove-shaders", "Disable Shaders & Bloom",
        "Turn off shaders, bloom and chromatic distortion applied by the renderer.",
        Category::Effects, Classification::Green, false,
        {boolSetting("shaders", "Shaders", true),
         boolSetting("bloom", "Bloom", true),
         boolSetting("chromatic", "Chromatic Distortion", true)},
        {"shader", "bloom", "effects", "removal"}));

    add(module("effects.remove-death-effect", "Remove Death & Spawn Effects",
        "Hide the death explosion, spawn ring and death fade transition.",
        Category::Effects, Classification::Green, false,
        {boolSetting("death-explosion", "Hide Death Explosion", true),
         boolSetting("spawn-ring", "Hide Spawn Ring", true),
         boolSetting("death-fade", "Skip Death Fade", false)},
        {"death", "spawn", "effects", "removal"}));

    add(module("effects.reduced-motion", "Reduced Motion",
        "Reduce scrolling backgrounds, ground movement and decorative animation for motion sensitivity.",
        Category::Effects, Classification::Green, false,
        {choiceSetting("strength", "Strength", {"Moderate", "Full"}, "Moderate"),
         boolSetting("bg-scroll", "Disable Background Scroll", true),
         boolSetting("ground-scroll", "Disable Ground Scroll", true),
         boolSetting("object-animations", "Disable Object Animations", false)},
        {"motion", "accessibility"}));

    add(module("effects.reduced-flash", "Reduced Flash",
        "Lower the intensity of bright frames and strobe-like flashes across the level and UI.",
        Category::Effects, Classification::Green, false,
        {floatSetting("intensity-limit", "Flash Intensity Limit", 0.3, 0.0, 1.0, 0.05),
         boolSetting("suppress-flash", "Suppress Full-Screen Flash", true),
         boolSetting("suppress-strobe", "Suppress Strobe", true)},
        {"flash", "strobe", "accessibility"}));

    add(module("effects.colorblind", "Colorblind Mode",
        "Apply a colorblind correction filter to the frame buffer with adjustable strength.",
        Category::Effects, Classification::Green, false,
        {choiceSetting("type", "Type", {"Protanopia", "Deuteranopia", "Tritanopia"}, "Deuteranopia"),
         floatSetting("strength", "Strength", 0.8, 0.1, 1.0, 0.05)},
        {"colorblind", "accessibility", "filter"}));

    add(module("effects.high-contrast", "High Contrast",
        "Boost contrast between gameplay elements and the level background.",
        Category::Effects, Classification::Green, false,
        {floatSetting("contrast", "Contrast", 1.25, 1.0, 2.0, 0.05),
         boolSetting("darken-background", "Darken Background", true),
         boolSetting("brighten-hazards", "Brighten Hazards", false)},
        {"contrast", "accessibility"}));
}

} // namespace pulse::catalog
