#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

// Domain catalog: Universal (expansion spec section 12). Every entry is
// Green: menu QoL, presentation and information surfaces with no effect on
// gameplay simulation or run classification.
void registerCatalogUniversal(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("universal.instant-transitions", "Instant Transitions", "Skip menu transition animations so screens switch immediately.", Category::Universal, Classification::Green, false,
        {choiceSetting("scope", "Scope", {"Menus", "Pause", "All"}, "All")},
        {"universal", "menu", "transition", "speed"}));

    add(module("universal.adjustable-transition-speed", "Adjustable Transition Speed", "Scale the duration of menu and pause transitions.", Category::Universal, Classification::Green, false,
        {floatSetting("speed", "Transition Speed", 0.35, 0.05, 2.0, 0.05, "s")},
        {"universal", "menu", "transition", "duration"}));

    add(module("universal.no-menu-transition", "No Menu Transition", "Disable the slide/fade animation between the main menu and other layers.", Category::Universal, Classification::Green, false,
        {choiceSetting("direction", "Applies To", {"Menu To Level", "Level To Menu", "Both"}, "Both")},
        {"universal", "menu", "transition", "animation"}));

    add(module("universal.no-music-fade", "No Music Fade", "Remove the music fade-out and fade-in on transitions.", Category::Universal, Classification::Green, false,
        {choiceSetting("scope", "Scope", {"Menus", "Levels", "All"}, "All"), boolSetting("keep-gain", "Keep Level Gain", true)},
        {"universal", "music", "fade", "audio"}));

    add(module("universal.custom-menu-music", "Custom Menu Music", "Replace the main menu soundtrack with a selected track.", Category::Universal, Classification::Green, false,
        {choiceSetting("track", "Track Source", {"Menu Theme", "Level Song", "Custom File"}, "Menu Theme"),
         floatSetting("volume", "Volume", 70.0, 0.0, 100.0, 1.0, "%")},
        {"universal", "music", "menu", "audio", "custom"}));

    add(module("universal.custom-background", "Custom Background", "Override the main menu background with a color or image.", Category::Universal, Classification::Green, false,
        {choiceSetting("source", "Source", {"Color", "Image File", "None"}, "Color"),
         intSetting("opacity", "Opacity", 100, 0, 100, 1, "%")},
        {"universal", "background", "menu", "visual"}));

    add(module("universal.custom-menu-colors", "Custom Menu Colors", "Override the menu color palette independently of themes.", Category::Universal, Classification::Green, false,
        {choiceSetting("palette", "Palette", {"Default", "Ember", "Midnight", "Mint", "Custom"}, "Default"),
         boolSetting("apply-buttons", "Apply To Buttons", true)},
        {"universal", "colors", "menu", "visual"}));

    add(module("universal.compact-level-lists", "Compact Level Lists", "Reduce spacing in level lists to show more rows at once.", Category::Universal, Classification::Green, false,
        {intSetting("row-height", "Row Height", 28, 16, 64, 1, "px"), boolSetting("hide-thumbnails", "Hide Thumbnails", false)},
        {"universal", "levels", "list", "layout"}));

    add(module("universal.transparent-lists", "Transparent Lists", "Adjust the background opacity of level list panels.", Category::Universal, Classification::Green, false,
        {intSetting("opacity", "Background Opacity", 80, 0, 100, 1, "%")},
        {"universal", "levels", "list", "visual", "opacity"}));

    add(module("universal.custom-cursor", "Custom Cursor", "Replace the system cursor with a custom style.", Category::Universal, Classification::Green, false,
        {choiceSetting("style", "Cursor Style", {"Default", "Crosshair", "Dot", "Hand", "Custom Image"}, "Default")},
        {"universal", "cursor", "visual"}));

    add(module("universal.cursor-lock", "Cursor Lock", "Keep the cursor captured within the game window during play.", Category::Universal, Classification::Green, false,
        {choiceSetting("mode", "Lock Mode", {"Window", "Center", "Release On Pause"}, "Window")},
        {"universal", "cursor", "window", "input"}));

    add(module("universal.cursor-visibility", "Cursor Visibility", "Control whether the cursor is shown during menus and gameplay.", Category::Universal, Classification::Green, false,
        {choiceSetting("mode", "Visibility", {"Auto", "Always Visible", "Always Hidden"}, "Auto")},
        {"universal", "cursor", "visibility", "window"}));

    add(module("universal.window-title-customization", "Window Title Customization", "Set the text shown in the game window title bar.", Category::Universal, Classification::Green, false,
        {choiceSetting("source", "Title Source", {"Level Name", "Custom Text", "Client + Level"}, "Client + Level"),
         boolSetting("show-fps", "Append FPS", false)},
        {"universal", "window", "title", "custom"}));

    add(module("universal.keep-screen-awake", "Keep Screen Awake", "Prevent the display from sleeping or the screensaver from starting.", Category::Universal, Classification::Green, false,
        {choiceSetting("mode", "Active When", {"While Playing", "Always", "In Practice"}, "While Playing")},
        {"universal", "power", "display", "screen"}));

    add(module("universal.background-audio", "Background Audio", "Continue playing audio while the game window is unfocused or in the background.", Category::Universal, Classification::Green, false,
        {choiceSetting("source", "Keep Playing", {"Pause Screen", "Menus", "Always"}, "Menus"),
         floatSetting("volume", "Background Volume", 50.0, 0.0, 100.0, 1.0, "%")},
        {"universal", "audio", "background", "focus"}));

    add(module("universal.background-fps-limit", "Background FPS Limit", "Cap the frame rate while the game window is not focused.", Category::Universal, Classification::Green, false,
        {intSetting("fps", "Background FPS", 30, 1, 240, 1, "fps")},
        {"universal", "fps", "background", "performance"}));

    add(module("universal.minimize-on-focus-loss", "Minimize on Focus Loss", "Minimize the game window when it loses focus.", Category::Universal, Classification::Green, false,
        {boolSetting("only-in-gameplay", "Only In Gameplay", false)},
        {"universal", "window", "focus", "minimize"}));

    add(module("universal.pause-on-focus-loss", "Pause on Focus Loss", "Pause the current level when the game window loses focus.", Category::Universal, Classification::Green, false,
        {choiceSetting("mode", "Behavior", {"Pause", "Pause In Practice Only", "Do Nothing"}, "Pause")},
        {"universal", "pause", "focus", "window"}));

    add(module("universal.resume-confirmation", "Resume Confirmation", "Ask for confirmation before resuming after a pause or focus loss.", Category::Universal, Classification::Green, false,
        {choiceSetting("when", "Prompt When", {"Always", "Unfocused Return", "Manual Pause"}, "Unfocused Return")},
        {"universal", "resume", "confirmation", "pause"}));

    add(module("universal.quick-settings", "Quick Settings", "Expose frequently changed client settings from a quick panel.", Category::Universal, Classification::Green, false,
        {choiceSetting("open", "Open Via", {"Button", "Hotkey Only", "Both"}, "Both"),
         boolSetting("show-search", "Show Search Field", true)},
        {"universal", "settings", "quick", "ui"}));

    add(module("universal.quick-editor-access", "Quick Editor Access", "Jump straight into the level editor from the menu or pause layer.", Category::Universal, Classification::Green, false,
        {choiceSetting("mode", "Access Mode", {"Edit Button", "Hotkey", "Both"}, "Both")},
        {"universal", "editor", "shortcut", "quick"}));

    add(module("universal.quick-saved-levels", "Quick Saved Levels", "Surface saved online and local levels in a fast-access list.", Category::Universal, Classification::Green, false,
        {choiceSetting("scope", "Scope", {"Saved", "Created", "Both"}, "Saved"), boolSetting("show-count", "Show Count", true)},
        {"universal", "levels", "saved", "quick"}));

    add(module("universal.recent-levels", "Recent Levels", "Keep a recently played levels list for quick replay.", Category::Universal, Classification::Green, false,
        {intSetting("max-entries", "Maximum Entries", 25, 5, 100, 1)},
        {"universal", "levels", "recent", "history"}));

    add(module("universal.favorite-levels", "Favorite Levels", "Pin favorite levels to the top of level lists.", Category::Universal, Classification::Green, false,
        {boolSetting("show-first", "Show Favorites First", true), intSetting("max-entries", "Maximum Entries", 50, 5, 500, 5)},
        {"universal", "levels", "favorites", "list"}));

    add(module("universal.level-notes", "Level Notes", "Attach personal notes to any level.", Category::Universal, Classification::Green, false,
        {intSetting("max-length", "Maximum Length", 500, 100, 4000, 50, "chars"), boolSetting("autosave", "Autosave", true)},
        {"universal", "levels", "notes", "custom"}));

    add(module("universal.level-bookmarks", "Level Bookmarks", "Bookmark levels and jump to bookmarked progress points.", Category::Universal, Classification::Green, false,
        {intSetting("max-bookmarks", "Maximum Bookmarks", 100, 10, 500, 10)},
        {"universal", "levels", "bookmarks", "navigation"}));

    add(module("universal.copy-level-id", "Copy Level ID", "Copy the current level's ID to the clipboard.", Category::Universal, Classification::Green, false,
        {boolSetting("include-label", "Include Label", false)},
        {"universal", "levels", "clipboard", "copy", "id"}));

    add(module("universal.copy-level-name", "Copy Level Name", "Copy the current level's name to the clipboard.", Category::Universal, Classification::Green, false,
        {boolSetting("include-id", "Include Level ID", false)},
        {"universal", "levels", "clipboard", "copy", "name"}));

    add(module("universal.copy-creator-name", "Copy Creator Name", "Copy the current level creator's name to the clipboard.", Category::Universal, Classification::Green, false,
        {boolSetting("include-id", "Include Creator ID", false)},
        {"universal", "levels", "clipboard", "copy", "creator"}));

    add(module("universal.copy-song-information", "Copy Song Information", "Copy the current level's song metadata to the clipboard.", Category::Universal, Classification::Green, false,
        {choiceSetting("fields", "Fields", {"Name", "Name + ID", "Name + Artist + ID"}, "Name + ID")},
        {"universal", "audio", "clipboard", "copy", "song"}));

    add(module("universal.local-level-history", "Local Level History", "Record local plays and completion attempts per level for history views.", Category::Universal, Classification::Green, false,
        {intSetting("retention-days", "Retention", 30, 1, 365, 1, "days")},
        {"universal", "levels", "history", "local"}));

    add(module("universal.local-save-backup", "Local Save Backup", "Periodically back up local save data to a separate folder.", Category::Universal, Classification::Green, false,
        {intSetting("interval-minutes", "Backup Interval", 30, 1, 240, 1, "min"), intSetting("max-backups", "Keep Backups", 10, 1, 50, 1)},
        {"universal", "backup", "save", "local"}));

    add(module("universal.resource-preloading", "Resource Preloading", "Preload level assets, textures and audio before entering a level.", Category::Universal, Classification::Green, false,
        {boolSetting("level-assets", "Level Assets", true), boolSetting("textures", "Textures", true), boolSetting("audio", "Audio", false),
         intSetting("threads", "Worker Threads", 2, 1, 8, 1)},
        {"universal", "loading", "preload", "resources", "performance"}));

    add(module("universal.texture-pack-manager", "Texture Pack Manager", "Select and hot-reload texture packs from the menus.", Category::Universal, Classification::Green, false,
        {choiceSetting("active", "Active Pack", {"Default", "Custom", "Pack Folder"}, "Default"), boolSetting("auto-reload", "Auto Reload On Change", true)},
        {"universal", "textures", "pack", "manager", "visual"}));

    add(module("universal.custom-loading-screen", "Custom Loading Screen", "Replace the default loading screen with a minimal or custom layout.", Category::Universal, Classification::Green, false,
        {choiceSetting("style", "Style", {"Default", "Minimal", "Custom Image", "Random Tip"}, "Random Tip"),
         floatSetting("tip-duration", "Tip Duration", 3.0, 0.5, 10.0, 0.5, "s")},
        {"universal", "loading", "screen", "custom", "visual"}));

    add(module("universal.screenshot-manager", "Screenshot Manager", "Configure capture format, quality and naming for screenshots.", Category::Universal, Classification::Green, false,
        {choiceSetting("format", "Format", {"PNG", "JPEG", "BMP"}, "PNG"), intSetting("quality", "JPEG Quality", 95, 1, 100, 1, "%"),
         boolSetting("include-date", "Timestamp In Filename", true)},
        {"universal", "screenshot", "capture", "manager"}));
}

} // namespace pulse::catalog
