#include "modules/ModuleCatalogSupport.hpp"

#include "systems/Theme.hpp"

#include <string>
#include <vector>

namespace pulse::catalog {

namespace {

std::vector<std::string> themeChoices() {
    std::vector<std::string> choices;
    choices.reserve(ThemeLibrary::presets().size());
    for (const auto& theme : ThemeLibrary::presets()) choices.push_back(theme.name);
    return choices;
}

} // namespace

// Domain catalog: PULSE client experience (Category::PulseClient).
// These definitions describe the PULSE-exclusive control-surface features.
// Runtime hooks and overlay panels read them through ModuleManager; catalog
// registration alone does not claim in-game wiring.
void registerCatalogPulse(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("pulse.overlay", "PULSE Overlay",
        "Master control surface: tabbed module browser, live search and settings popovers on the PULSE dock.",
        Category::PulseClient, Classification::Green, true,
        {boolSetting("compact-layout", "Compact Layout", false, "Use the tighter single-column dock layout."),
         boolSetting("remember-last-tab", "Remember Last Tab", true, "Reopen on the category that was active before closing."),
         floatSetting("panel-opacity", "Panel Opacity", 0.94, 0.40, 1.0, 0.02)},
        {"pulse", "overlay", "panel", "ui"}));

    add(module("pulse.command-palette", "Command Palette",
        "Fuzzy command bar for jumping straight to any module, setting, profile or theme.",
        Category::PulseClient, Classification::Green, false,
        {intSetting("max-results", "Maximum Results", 12, 5, 50, 1),
         boolSetting("include-settings", "Include Settings", true, "List individual module settings as jump targets."),
         boolSetting("include-themes", "Include Themes", true, "List theme presets as selectable commands.")},
        {"pulse", "palette", "search", "commands"}));

    add(module("pulse.quick-actions", "Quick Actions",
        "Pinned action strip for one-click toggles such as reset, record, replay and theme cycling.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("layout", "Layout", {"Row", "Grid", "List"}, "Row"),
         intSetting("slot-count", "Visible Slots", 6, 1, 12, 1),
         boolSetting("show-labels", "Show Labels", true)},
        {"pulse", "actions", "toolbar"}));

    add(module("pulse.profile-switcher", "Profile Quick Switch",
        "Switch between built-in and custom profiles directly from the PULSE dock footer.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("scope", "Profile Scope", {"All Profiles", "Built-in Only"}, "All Profiles"),
         boolSetting("show-toast", "Show Switch Toast", true),
         boolSetting("confirm-overwrite", "Confirm Dirty Switches", true, "Ask before switching away from a modified profile.")},
        {"pulse", "profiles", "switch", "dock"}));

    add(module("pulse.theme-engine", "Theme Engine",
        "Apply one of the 15 built-in colour presets to the PULSE overlay, HUD and dock accents.",
        Category::PulseClient, Classification::Green, true,
        {choiceSetting("theme", "Active Theme", themeChoices(), "Midnight"),
         boolSetting("cycle-shortcut", "Enable Cycle Shortcut", true, "Let the theme hotkey advance to the next preset."),
         boolSetting("save-selection", "Persist Selection", true, "Restore the selected preset on next launch.")},
        {"pulse", "theme", "appearance", "palette", "preset"}));

    add(module("pulse.welcome-card", "Welcome Card",
        "First-launch and version-update card with keyboard shortcuts and a quick tour entry point.",
        Category::PulseClient, Classification::Green, true,
        {boolSetting("show-on-first-launch", "Show On First Launch", true),
         boolSetting("show-whats-new", "Show What's New", true, "Summarize changes after a client update."),
         boolSetting("show-shortcut-cheatsheet", "Show Shortcut Cheatsheet", true)},
        {"pulse", "welcome", "onboarding", "card"}));

    add(module("pulse.onboarding-hints", "Onboarding Hints",
        "Inline hints for search syntax, keyboard navigation and page switching inside the PULSE overlay.",
        Category::PulseClient, Classification::Green, true,
        {boolSetting("keyboard-hints", "Keyboard Hints", true),
         boolSetting("search-syntax-hints", "Search Syntax Hints", true),
         boolSetting("dismiss-after-uses", "Dismiss After Use", true, "Hide a hint once its action has been used five times.")},
        {"pulse", "hints", "onboarding", "overlay"}));

    add(module("pulse.favorites-bar", "Favorites Bar",
        "Compact row of favourite modules for rapid toggling without opening the full browser.",
        Category::PulseClient, Classification::Green, false,
        {intSetting("max-favorites", "Visible Favorites", 8, 1, 20, 1),
         boolSetting("show-disabled", "Show Disabled Favorites", true, "Keep favourites visible even while switched off."),
         boolSetting("compact-labels", "Compact Labels", false)},
        {"pulse", "favorites", "dock"}));

    add(module("pulse.recent-modules", "Recent Modules",
        "Recently changed modules section generated from the ModuleManager recent history.",
        Category::PulseClient, Classification::Green, true,
        {intSetting("history-size", "History Size", 8, 1, 20, 1),
         boolSetting("include-settings-changes", "Include Setting Changes", true, "Count setting edits as recent activity.")},
        {"pulse", "recent", "overlay"}));

    add(module("pulse.watermark", "Corner Watermark",
        "Small PULSE build badge drawn in a chosen corner of the overlay.",
        Category::PulseClient, Classification::Green, false,
        {choiceSetting("corner", "Corner", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Bottom Right"),
         floatSetting("opacity", "Opacity", 0.45, 0.10, 1.0, 0.05),
         boolSetting("include-version", "Include Version", true, "Append the client version to the badge text.")},
        {"pulse", "watermark", "branding", "overlay"}));

    add(module("pulse.clean-capture", "Clean Capture Mode",
        "Temporarily hide the overlay, HUD and toasts so screenshots and clips contain only gameplay.",
        Category::PulseClient, Classification::Green, false,
        {boolSetting("hide-toasts", "Hide Toasts", true),
         boolSetting("hide-hud", "Hide HUD", true),
         boolSetting("restore-on-exit", "Restore On Exit", true, "Bring hidden surfaces back when leaving the level.")},
        {"pulse", "capture", "screenshot", "clean"}));
}

} // namespace pulse::catalog
