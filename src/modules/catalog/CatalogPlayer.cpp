#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Player & Icon. Pure appearance modules; every entry stays GREEN.
void registerCatalogPlayer(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("player.icon-changer", "Icon Changer",
        "Override the equipped cube, ship, ball, UFO, wave, robot, spider and swing icons with chosen icon IDs.",
        Category::Player, Classification::Green, false,
        {boolSetting("cube", "Override Cube", false),
         intSetting("cube-id", "Cube Icon ID", 1, 1, 485, 1),
         boolSetting("ship", "Override Ship", false),
         intSetting("ship-id", "Ship Icon ID", 1, 1, 169, 1),
         boolSetting("ball", "Override Ball", false),
         intSetting("ball-id", "Ball Icon ID", 1, 1, 118, 1),
         boolSetting("ufo", "Override UFO", false),
         intSetting("ufo-id", "UFO Icon ID", 1, 1, 149, 1),
         boolSetting("wave", "Override Wave", false),
         intSetting("wave-id", "Wave Icon ID", 1, 1, 96, 1),
         boolSetting("robot", "Override Robot", false),
         intSetting("robot-id", "Robot Icon ID", 1, 1, 68, 1),
         boolSetting("spider", "Override Spider", false),
         intSetting("spider-id", "Spider Icon ID", 1, 1, 69, 1),
         boolSetting("swing", "Override Swing", false),
         intSetting("swing-id", "Swing Icon ID", 1, 1, 43, 1)},
        {"icon", "player", "skin"}));

    add(module("player.icon-randomizer", "Random Icon Set",
        "Roll a new icon kit on a chosen trigger, either across every gamemode or only the cube icon.",
        Category::Player, Classification::Green, false,
        {choiceSetting("trigger", "Trigger", {"On Attempt", "On Death", "On Level Start", "Timed"}, "On Attempt"),
         floatSetting("interval", "Timed Interval", 30.0, 1.0, 600.0, 1.0, "s"),
         boolSetting("all-gamemodes", "Include All Gamemodes", true),
         boolSetting("use-owned", "Only Owned Icons", false),
         intSetting("seed", "Seed (0 = Random)", 0, 0, 999999, 1)},
        {"icon", "random", "player"}));

    add(module("player.icon-presets", "Icon Presets",
        "Save and load up to eight named icon kits and apply them on game or level start.",
        Category::Player, Classification::Green, false,
        {intSetting("slot", "Active Slot", 1, 1, 8, 1),
         choiceSetting("mode", "Preset Mode", {"Manual", "Load on Game Start", "Load on Level Start"}, "Manual"),
         boolSetting("save-changes", "Auto-Save Changes", true),
         boolSetting("per-gamemode", "Separate Slots per Gamemode", false)},
        {"icon", "preset", "player"}));

    add(module("player.icon-favorites", "Favorite Icons",
        "Keep four favourite icons on hand and optionally cycle through them on every death.",
        Category::Player, Classification::Green, false,
        {intSetting("favorite-a", "Favorite A", 1, 1, 485, 1),
         intSetting("favorite-b", "Favorite B", 2, 1, 485, 1),
         intSetting("favorite-c", "Favorite C", 3, 1, 485, 1),
         intSetting("favorite-d", "Favorite D", 4, 1, 485, 1),
         boolSetting("cycle-on-death", "Cycle on Death", false)},
        {"icon", "favorites", "player"}));

    add(module("player.icon-mirror", "Mirror Player Icons",
        "Copy one player's icon kit onto the other player for consistent coop visuals.",
        Category::Player, Classification::Green, false,
        {choiceSetting("direction", "Direction", {"Player 1 to Player 2", "Player 2 to Player 1"}, "Player 1 to Player 2"),
         boolSetting("include-colors", "Include Colors", true),
         boolSetting("include-trail", "Include Trail", true),
         boolSetting("include-glow", "Include Glow", true),
         boolSetting("include-death-effect", "Include Death Effect", true)},
        {"icon", "player", "coop"}));

    add(module("player.dual-icons", "Dual Portal Icons",
        "Choose which icon kit renders while inside a dual portal.",
        Category::Player, Classification::Green, false,
        {choiceSetting("source", "Dual Icon Source", {"Player 1", "Player 2", "Custom"}, "Player 2"),
         intSetting("custom-id", "Custom Icon ID", 1, 1, 485, 1)},
        {"icon", "dual", "player"}));

    add(module("player.icon-export", "Icon Kit Export",
        "Serialize the current icon kit to the clipboard as text, or import a kit back from clipboard text.",
        Category::Player, Classification::Green, false,
        {choiceSetting("action", "Action", {"Export to Clipboard", "Import from Clipboard"}, "Export to Clipboard"),
         boolSetting("include-colors", "Include Colors", true),
         boolSetting("include-trail", "Include Trail", true)},
        {"icon", "clipboard", "player"}));

    add(module("player.color-override", "Player Color Preset",
        "Apply a primary, secondary and glow palette to the player from a set of presets or custom color indices.",
        Category::Player, Classification::Green, false,
        {choiceSetting("palette", "Palette", {"Default", "Classic Blue", "Crimson", "Sunset", "Mint", "Violet", "Monochrome", "Custom"}, "Default"),
         intSetting("custom-primary", "Custom Primary Color", 0, 0, 63, 1),
         intSetting("custom-secondary", "Custom Secondary Color", 0, 0, 63, 1),
         intSetting("custom-glow", "Custom Glow Color", 0, 0, 63, 1),
         boolSetting("apply-glow", "Apply Glow Color", true)},
        {"icon", "color", "player"}));

    add(module("player.icon-reset", "Reset Icon Kit",
        "Restore the default icon kit on a chosen trigger, with per-part toggles for what gets reset.",
        Category::Player, Classification::Green, false,
        {choiceSetting("trigger", "Reset Trigger", {"Never", "On Game Start", "On Level Start"}, "Never"),
         boolSetting("reset-icons", "Reset Icons", true),
         boolSetting("reset-colors", "Reset Colors", false),
         boolSetting("reset-trail", "Reset Trail", false),
         boolSetting("reset-glow", "Reset Glow", false)},
        {"icon", "reset", "player"}));
}

} // namespace pulse::catalog
