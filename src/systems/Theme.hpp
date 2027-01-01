#pragma once

#include "core/Json.hpp"
#include "core/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

// Version stamped into ThemeLibrary::saveState() documents. Theme files
// themselves carry their own integer version (1 today).
inline constexpr int kThemeStateSchemaVersion = 1;
inline constexpr int kThemeFileVersion = 1;
inline constexpr std::size_t kThemePresetCount = 15;

// 8-bit RGBA colour. Alpha is meaningful for background colours; theme text
// and accent colours are normally opaque.
struct ThemeColor {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    bool operator==(const ThemeColor& other) const = default;
};

// Forwarded by the runtime overlay; mirrors the three roles every theme has.
struct ThemePalette {
    ThemeColor accent;
    ThemeColor background;
    ThemeColor text;

    bool operator==(const ThemePalette& other) const = default;
};

// Parse "#RRGGBB", "#RRGGBBAA", "RRGGBB", "RRGGBBAA" or "#RGB" (alpha 255).
// Returns std::nullopt on any malformed input.
std::optional<ThemeColor> parseThemeColor(std::string_view text);
std::optional<ThemeColor> colorFromHex(std::string_view text);

// Lowercase hex. includeAlpha emits 8 digits without a leading '#'.
std::string themeColorToHex(const ThemeColor& color, bool includeAlpha = false);
std::string colorToHex(const ThemeColor& color, bool includeAlpha = false);

// JSON form matches resources/themes/*.json: [r, g, b] or [r, g, b, a].
std::optional<ThemeColor> themeColorFromJson(const json::Value& value);
json::Value themeColorToJson(const ThemeColor& color);

// WCAG 2.x relative luminance and contrast ratio over the RGB channels.
// Alpha is ignored; composite translucent backgrounds before measuring.
double relativeLuminance(const ThemeColor& color);
double contrastRatio(const ThemeColor& foreground, const ThemeColor& background);

// Theme file/state slug: 1..48 characters; lowercase letters and digits with
// optional '.', '-' and '_' separators between alphanumerics; must start and
// end alphanumeric; no consecutive separators. Dots support reverse-DNS style
// custom ids such as "org.community.ocean".
bool isValidThemeId(std::string_view id);

struct Theme {
    std::string id;
    std::string name;
    int version = kThemeFileVersion;
    ThemeColor accent;
    ThemeColor background;
    ThemeColor text;

    ThemePalette palette() const { return ThemePalette{accent, background, text}; }

    // Validates id, name and version. Colour bytes are always in range.
    OperationResult validate() const;

    // Parses a theme document. Accepts the shipped resources format
    // (three/four element numeric colour arrays) and hex colour strings.
    // Unknown fields are ignored for forward compatibility.
    static std::optional<Theme> fromJson(const json::Value& value, std::string* error = nullptr);
    static std::optional<Theme> parse(std::string_view text, std::string* error = nullptr);

    json::Value toJson() const;

    bool operator==(const Theme& other) const = default;
};

// Holds the 15 built-in presets plus user-imported custom themes. The active
// selection survives saveState()/loadState(); mutations never leave the
// library without a valid active theme.
class ThemeLibrary {
public:
    ThemeLibrary();

    // The 15 built-in presets, in display order. Midnight is index 0.
    static const std::vector<Theme>& presets();
    static const Theme* findPreset(std::string_view idOrName);
    static std::string defaultThemeId();

    // Built-ins followed by custom themes.
    const std::vector<Theme>& themes() const { return m_themes; }
    const std::vector<Theme>& customThemes() const { return m_custom; }
    std::size_t size() const { return m_themes.size(); }
    bool empty() const { return m_themes.empty(); }

    // Lookup by id (case-insensitive) or display name (case-insensitive).
    const Theme* find(std::string_view idOrName) const;
    bool has(std::string_view idOrName) const { return find(idOrName) != nullptr; }
    bool isBuiltIn(std::string_view id) const;
    std::size_t indexOf(std::string_view idOrName) const;

    const Theme& active() const;
    const Theme* activeTheme() const { return &active(); }
    const std::string& activeId() const { return m_activeId; }

    bool select(std::string_view idOrName, std::string* error = nullptr);
    bool setActive(std::string_view idOrName, std::string* error = nullptr) { return select(idOrName, error); }
    // Cycles through every theme (built-ins then custom). Positive steps move
    // forward, negative backward; wraps at both ends.
    bool cycle(int step = 1);

    // Adds a custom theme. Duplicate custom ids require replaceExisting=true;
    // built-in ids can never be replaced. Names stay unique case-insensitively.
    OperationResult add(const Theme& theme, bool replaceExisting = false);
    // Removes a custom theme. Built-in ids return false. Removing the active
    // custom theme falls back to Midnight.
    bool remove(std::string_view id);
    void clearCustom();

    // Imports an array of themes, a {"themes":[...]} wrapper, or one theme
    // object. All-or-nothing: a failure leaves the library untouched.
    OperationResult importThemes(const json::Value& root, bool replaceExisting = false);
    OperationResult importThemesJson(std::string_view text, bool replaceExisting = false);

    // State document: {"schemaVersion":1,"active":"midnight","custom":[...]}.
    json::Value saveState() const;
    bool loadState(const json::Value& state, std::string* error = nullptr);
    bool loadStateJson(std::string_view text, std::string* error = nullptr);

    // Drops custom themes and selects Midnight.
    void reset();

    bool operator==(const ThemeLibrary& other) const = default;

private:
    std::vector<Theme> m_themes;
    std::vector<Theme> m_custom;
    std::string m_activeId;

    void rebuildThemes();
    static std::string normalizeKey(std::string_view text);
};

// The systems layer namespace mirrors the same types for callers that qualify
// engine modules by directory (pulse::systems::ThemeLibrary).
namespace systems {
using ::pulse::Theme;
using ::pulse::ThemeColor;
using ::pulse::ThemeLibrary;
using ::pulse::ThemePalette;
} // namespace systems

} // namespace pulse
