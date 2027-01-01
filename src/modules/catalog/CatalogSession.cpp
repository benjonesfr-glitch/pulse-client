#include "modules/ModuleCatalogSupport.hpp"

#include <string>

namespace pulse::catalog {

// Domain catalog: Session integrity and session UX (Category::SessionIntegrity).
// All entries are GREEN: they surface or explain the integrity latch, they do
// not alter physics, inputs or progress. The latch itself is enforced by
// SessionIntegrity regardless of which informational module is enabled.
void registerCatalogSession(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) {
        modules.registerModule(std::move(def), &error);
    };

    add(module("session.integrity-guard", "Session Integrity Guard",
        "Marks the current attempt assisted as soon as any non-green module is active at attempt start or used mid-attempt. The latch is permanent for the attempt's lifetime.",
        Category::SessionIntegrity, Classification::Green, true,
        {boolSetting("strict-start-check", "Strict Start Check", true, "Latch at attempt start when a non-green module is already enabled."),
         boolSetting("include-profile-modules", "Include Profile Modules", true, "Profiles that auto-enable non-green modules count as assistance.")},
        {"session", "integrity", "latch", "assisted"}));

    add(module("session.integrity-indicator", "Integrity Indicator",
        "HUD chip showing whether the current attempt is a clean run or an isolated assisted run.",
        Category::SessionIntegrity, Classification::Green, true,
        {choiceSetting("style", "Indicator Style", {"Badge", "Text", "Dot"}, "Badge"),
         boolSetting("show-classification", "Show Classification", true, "Append the highest assistance classification (YELLOW, ORANGE, PURPLE).")},
        {"session", "integrity", "hud", "status"}));

    add(module("session.latch-warning", "Latch Warning",
        "Toast naming the module and classification that just latched the attempt, shown the moment isolation begins.",
        Category::SessionIntegrity, Classification::Green, true,
        {choiceSetting("position", "Toast Position", {"Top Left", "Top Right", "Bottom Left", "Bottom Right"}, "Top Right"),
         floatSetting("duration", "Duration", 2.5, 1.0, 6.0, 0.25, "s"),
         boolSetting("name-module", "Name The Module", true)},
        {"session", "integrity", "toast", "warning"}));

    add(module("session.assisted-badge", "Assisted Attempt Badge",
        "Persistent on-screen banner marking the entire duration of an isolated attempt so an assisted run can never be mistaken for a legitimate one.",
        Category::SessionIntegrity, Classification::Green, true,
        {choiceSetting("corner", "Banner Position", {"Top Center", "Top Left", "Top Right"}, "Top Center"),
         boolSetting("show-module-name", "Show Triggering Module", true),
         boolSetting("show-progress-lock", "Show Progress Lock", true, "State that official progress is not awarded.")},
        {"session", "integrity", "badge", "assisted", "banner"}));

    add(module("session.summary-card", "Session Summary Card",
        "Post-attempt summary separating clean attempts from assisted practice and replay sessions, with best progress per bucket.",
        Category::SessionIntegrity, Classification::Green, true,
        {boolSetting("show-on-assisted", "Show For Assisted Attempts", true),
         boolSetting("show-attempt-history", "Show Attempt History", true),
         boolSetting("show-best-progress", "Show Best Progress", true)},
        {"session", "summary", "card", "statistics"}));

    add(module("session.isolation-report", "Isolation Report",
        "Explains why a run was isolated: every assistance use, its classification and the simulation tick where it happened.",
        Category::SessionIntegrity, Classification::Green, true,
        {boolSetting("include-use-timeline", "Include Use Timeline", true),
         boolSetting("include-progress-note", "Include Progress Note", true, "Remind the player that isolated runs do not affect official progress or stats.")},
        {"session", "integrity", "report", "isolation"}));

    add(module("session.legit-stats-filter", "Unassisted Stats Only",
        "Statistics views and graphs start filtered to the unassisted bucket. Assisted data stays available behind an explicit toggle.",
        Category::SessionIntegrity, Classification::Green, true,
        {boolSetting("allow-toggle", "Allow Bucket Toggle", true, "Let the statistics view switch to assisted data explicitly."),
         boolSetting("show-bucket-counts", "Show Bucket Counts", true)},
        {"session", "statistics", "filter", "unassisted"}));

    add(module("session.assistance-log", "Assistance Log",
        "Bounded in-session record of every assistance use with module id, classification, tick and timestamp.",
        Category::SessionIntegrity, Classification::Green, true,
        {intSetting("max-entries", "Maximum Entries", 200, 20, 2000, 20),
         boolSetting("include-timestamps", "Include Timestamps", true),
         boolSetting("clear-on-new-session", "Clear On New Session", true)},
        {"session", "integrity", "log", "history"}));

    add(module("session.clean-streak", "Clean Attempt Counter",
        "Counts consecutive unassisted attempts since the last assisted run and exposes the streak to the HUD.",
        Category::SessionIntegrity, Classification::Green, true,
        {boolSetting("show-in-hud", "Show In HUD", true),
         boolSetting("reset-on-assisted", "Reset On Assisted Attempt", true, "Any isolated attempt starts the streak over.")},
        {"session", "streak", "clean", "hud"}));

    add(module("session.pause-on-latch", "Pause On First Latch",
        "Pause gameplay the first time an attempt becomes assisted so the latch warning is read before continuing.",
        Category::SessionIntegrity, Classification::Green, false,
        {boolSetting("only-once-per-attempt", "Only Once Per Attempt", true),
         boolSetting("pause-only-in-practice", "Practice Attempts Only", false, "Leave normal runs unpaused after warning.")},
        {"session", "integrity", "pause", "latch"}));

    add(module("session.replay-isolation", "Replay Isolation Notice",
        "Shows an explicit isolated-mode notice whenever replay playback synthesizes inputs for an attempt.",
        Category::SessionIntegrity, Classification::Green, true,
        {boolSetting("show-hud-badge", "Show HUD Badge", true),
         boolSetting("show-toast-on-start", "Toast On Playback Start", true),
         boolSetting("block-clean-upload", "Block Clean Upload", true, "Never offer progress submission for replay-driven attempts.")},
        {"session", "replay", "isolation", "assisted"}));
}

} // namespace pulse::catalog
