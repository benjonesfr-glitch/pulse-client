#include "modules/ModuleCatalogSupport.hpp"

namespace pulse::catalog {

namespace {

void addModule(ModuleManager& modules, std::string& error, ModuleDef def) {
    modules.registerModule(std::move(def), &error);
}

} // namespace

// Domain catalog: Label authoring and placement (expansion spec section 27).
// Labels only display text the user configures; nothing here changes gameplay
// state, so every entry stays GREEN and is off by default.
void registerCatalogLabels(ModuleManager& modules) {
    std::string error;
    auto add = [&](ModuleDef def) { addModule(modules, error, std::move(def)); };

    const std::vector<std::string> anchors = {
        "Top Left", "Top Center", "Top Right",
        "Middle Left", "Center", "Middle Right",
        "Bottom Left", "Bottom Center", "Bottom Right"
    };

    add(module("label.custom-text", "Custom Text",
        "Display an arbitrary text label on screen during gameplay and in the overlay with independent anchor, offset, scale, colour and shadow controls. Text is edited in the label editor.",
        Category::Labels, Classification::Green, false,
        {choiceSetting("anchor", "Anchor", anchors, "Top Left"),
         intSetting("x-offset", "X Offset", 0, -2000, 2000, 1, "px"),
         intSetting("y-offset", "Y Offset", 0, -2000, 2000, 1, "px"),
         floatSetting("scale", "Scale", 1.0, 0.25, 3.0, 0.05),
         choiceSetting("source", "Text Source", {"Editor Text", "Clipboard", "Session Summary", "Custom Format"}, "Editor Text"),
         boolSetting("shadow", "Text Shadow", true),
         boolSetting("outline", "Text Outline", false),
         intSetting("max-length", "Maximum Length", 120, 1, 256, 1, "chars")},
        {"label", "text", "custom", "hud"}));

    add(module("label.custom-formatting", "Custom Formatting",
        "Compose label text from placeholders such as {cps}, {best}, {attempts} and {fps}, with a chosen token separator, case and decimal trimming.",
        Category::Labels, Classification::Green, false,
        {choiceSetting("anchor", "Anchor", anchors, "Top Left"),
         choiceSetting("case", "Text Case", {"As Typed", "Uppercase", "Lowercase"}, "As Typed"),
         choiceSetting("separator", "Token Separator", {"Space", "Dot", "Pipe", "Dash"}, "Pipe"),
         intSetting("max-tokens", "Maximum Tokens", 8, 1, 32, 1),
         boolSetting("trim-decimals", "Trim Trailing Zeros", true),
         boolSetting("show-unavailable", "Show Unavailable Placeholders", false, "Render the placeholder name when its source has no value instead of hiding it."),
         boolSetting("validate", "Validate Format On Edit", true)},
        {"label", "format", "placeholders", "text", "hud"}));

    add(module("label.graphical-editor", "Graphical Label Editor",
        "Drag-and-drop label placement with anchoring, numerical positioning, shadows, outlines and live preview. Editing workspace UI only; never alters gameplay.",
        Category::Labels, Classification::Green, false,
        {boolSetting("drag-drop", "Drag-and-Drop Placement", true),
         boolSetting("snap-to-edges", "Snap To Edges", true),
         intSetting("grid-step", "Snap Grid", 8, 1, 64, 1, "px"),
         boolSetting("live-preview", "Live Preview", true),
         boolSetting("shadow", "Default Shadow", true),
         boolSetting("outline", "Default Outline", false),
         floatSetting("outline-width", "Outline Width", 1.5, 0.5, 4.0, 0.25, "px"),
         intSetting("shadow-opacity", "Shadow Opacity", 60, 0, 100, 5, "%")},
        {"label", "editor", "anchor", "placement", "preview", "hud"}));
}

} // namespace pulse::catalog
