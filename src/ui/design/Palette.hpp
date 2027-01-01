#pragma once

#include "systems/Theme.hpp"

#include <algorithm>
#include <cstdint>

namespace pulse::design {

struct Color {
    float r = 1.f;
    float g = 1.f;
    float b = 1.f;
    float a = 1.f;
};

inline Color rgb(int r, int g, int b, float a = 1.f) {
    return Color{static_cast<float>(r) / 255.f, static_cast<float>(g) / 255.f, static_cast<float>(b) / 255.f, a};
}

inline Color mix(const Color& from, const Color& to, float t) {
    t = std::clamp(t, 0.f, 1.f);
    return Color{from.r + (to.r - from.r) * t, from.g + (to.g - from.g) * t,
                 from.b + (to.b - from.b) * t, from.a + (to.a - from.a) * t};
}

inline Color withAlpha(const Color& c, float a) {
    return Color{c.r, c.g, c.b, a};
}

// Palette for the compact floating-panel interface. The default (Midnight /
// neutral) look is the specification palette, independent of the old
// dashboard skin. Other themes tint the header/accent roles from the selected
// theme accent while keeping the charcoal panel canvas readable.
struct Palette {
    Color panel = rgb(0x20, 0x20, 0x22, 0.97f);
    Color header = rgb(0x86, 0x54, 0xE8);
    Color headerHover = rgb(0x95, 0x68, 0xF0);
    Color border = rgb(0x30, 0x30, 0x33);
    Color rowHover = rgb(0x32, 0x32, 0x35);
    Color accent = rgb(0xAA, 0x83, 0xFF);
    Color accentBright = rgb(0xAA, 0x83, 0xFF);
    Color text = rgb(0xF0, 0xF0, 0xF0);
    Color textDim = rgb(0xAC, 0xAC, 0xB0);
    Color checkboxOff = rgb(0x38, 0x38, 0x3C);
    Color checkboxOn = rgb(0x95, 0x68, 0xF0);
    Color track = rgb(0x3B, 0x3B, 0x40);
    Color fill = rgb(0x95, 0x68, 0xF0);
    Color dim = rgb(0, 0, 0);
    Color star = rgb(0xFF, 0xD1, 0x66);
    Color success = rgb(0x67, 0xD9, 0x9B);
    Color warning = rgb(0xF4, 0xB8, 0x60);
    Color white = rgb(0xFF, 0xFF, 0xFF);
    Color shadow = rgb(0, 0, 0, 0.35f);
    int panelOpacity = 247; // ~97%
    int dimPercent = 8;     // default background dim, max 70
};

inline Palette paletteFor(const Theme* theme) {
    Palette p;
    if (!theme) return p;
    const bool neutral = theme->id == "midnight" || theme->name == "Midnight" || theme->id.empty();
    if (neutral) return p;

    const Color themeAccent = rgb(theme->accent.r, theme->accent.g, theme->accent.b);
    const Color themeBg = rgb(theme->background.r, theme->background.g, theme->background.b);
    p.header = themeAccent;
    p.headerHover = mix(themeAccent, p.white, 0.14f);
    p.accent = mix(themeAccent, p.white, 0.35f);
    p.accentBright = p.accent;
    p.checkboxOn = themeAccent;
    p.fill = themeAccent;
    // Keep the charcoal identity but let the theme background tint it slightly.
    p.panel = withAlpha(mix(rgb(0x20, 0x20, 0x22), themeBg, 0.35f), 0.97f);
    p.border = mix(rgb(0x30, 0x30, 0x33), themeAccent, 0.08f);
    p.rowHover = mix(rgb(0x32, 0x32, 0x35), themeAccent, 0.08f);
    p.text = rgb(0xF0, 0xF0, 0xF0);
    p.textDim = rgb(0xAC, 0xAC, 0xB0);
    return p;
}

} // namespace pulse::design
