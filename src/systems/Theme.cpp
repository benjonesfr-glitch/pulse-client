#include "systems/Theme.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <utility>

namespace pulse {

namespace {

std::string_view trimView(std::string_view text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    return text;
}

std::string trimCopy(std::string_view text) {
    return std::string(trimView(text));
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::optional<std::uint8_t> parseByte(const json::Value& value) {
    if (!value.isNumber()) return std::nullopt;
    const double number = value.asNumber();
    if (!std::isfinite(number) || std::floor(number) != number) return std::nullopt;
    if (number < 0.0 || number > 255.0) return std::nullopt;
    return static_cast<std::uint8_t>(number);
}

int integerField(const json::Value& value) {
    if (!value.isNumber()) return -1;
    const double number = value.asNumber();
    if (!std::isfinite(number) || std::floor(number) != number) return -1;
    if (number < -2147483648.0 || number > 2147483647.0) return -1;
    return static_cast<int>(number);
}

} // namespace

// ---------------------------------------------------------------------------
// Colours
// ---------------------------------------------------------------------------

std::optional<ThemeColor> parseThemeColor(std::string_view text) {
    text = trimView(text);
    if (!text.empty() && text.front() == '#') text.remove_prefix(1);
    if (text.size() != 3 && text.size() != 6 && text.size() != 8) return std::nullopt;

    if (text.size() == 3) {
        ThemeColor color;
        const int r = hexDigit(text[0]);
        const int g = hexDigit(text[1]);
        const int b = hexDigit(text[2]);
        if (r < 0 || g < 0 || b < 0) return std::nullopt;
        color.r = static_cast<std::uint8_t>(r * 17);
        color.g = static_cast<std::uint8_t>(g * 17);
        color.b = static_cast<std::uint8_t>(b * 17);
        color.a = 255;
        return color;
    }

    ThemeColor color;
    std::uint8_t* channels[4] = {&color.r, &color.g, &color.b, &color.a};
    const std::size_t count = text.size() / 2;
    for (std::size_t i = 0; i < count; ++i) {
        const int hi = hexDigit(text[i * 2]);
        const int lo = hexDigit(text[i * 2 + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        *channels[i] = static_cast<std::uint8_t>(hi * 16 + lo);
    }
    if (count == 3) color.a = 255;
    return color;
}

std::optional<ThemeColor> colorFromHex(std::string_view text) { return parseThemeColor(text); }

std::string themeColorToHex(const ThemeColor& color, bool includeAlpha) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(includeAlpha ? 8 : 6);
    auto append = [&](std::uint8_t value) {
        out.push_back(kHex[value >> 4]);
        out.push_back(kHex[value & 0x0F]);
    };
    append(color.r);
    append(color.g);
    append(color.b);
    if (includeAlpha) append(color.a);
    return out;
}

std::string colorToHex(const ThemeColor& color, bool includeAlpha) { return themeColorToHex(color, includeAlpha); }

std::optional<ThemeColor> themeColorFromJson(const json::Value& value) {
    if (value.isString()) return parseThemeColor(value.asString());
    if (!value.isArray()) return std::nullopt;
    const auto& array = value.asArray();
    if (array.size() != 3 && array.size() != 4) return std::nullopt;
    ThemeColor color;
    const auto r = parseByte(array[0]);
    const auto g = parseByte(array[1]);
    const auto b = parseByte(array[2]);
    if (!r || !g || !b) return std::nullopt;
    color.r = *r;
    color.g = *g;
    color.b = *b;
    if (array.size() == 4) {
        const auto a = parseByte(array[3]);
        if (!a) return std::nullopt;
        color.a = *a;
    } else {
        color.a = 255;
    }
    return color;
}

json::Value themeColorToJson(const ThemeColor& color) {
    json::Value array = json::Value::array();
    array.push(json::Value(static_cast<int>(color.r)));
    array.push(json::Value(static_cast<int>(color.g)));
    array.push(json::Value(static_cast<int>(color.b)));
    if (color.a != 255) array.push(json::Value(static_cast<int>(color.a)));
    return array;
}

double relativeLuminance(const ThemeColor& color) {
    auto linear = [](std::uint8_t channel) {
        const double value = static_cast<double>(channel) / 255.0;
        return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b);
}

double contrastRatio(const ThemeColor& foreground, const ThemeColor& background) {
    const double a = relativeLuminance(foreground);
    const double b = relativeLuminance(background);
    const double lighter = std::max(a, b);
    const double darker = std::min(a, b);
    return (lighter + 0.05) / (darker + 0.05);
}

bool isValidThemeId(std::string_view id) {
    if (id.empty() || id.size() > 48) return false;
    auto isLowerAlnum = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    };
    auto isSeparator = [](char c) {
        return c == '-' || c == '_' || c == '.';
    };
    if (!isLowerAlnum(id.front()) || !isLowerAlnum(id.back())) return false;
    bool previousSeparator = false;
    for (char c : id) {
        if (isLowerAlnum(c)) {
            previousSeparator = false;
        } else if (isSeparator(c)) {
            if (previousSeparator) return false;
            previousSeparator = true;
        } else {
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------------------
// Theme document
// ---------------------------------------------------------------------------

OperationResult Theme::validate() const {
    if (id.empty()) return OperationResult::failure("theme.id is required");
    if (!isValidThemeId(id)) {
        return OperationResult::failure("theme.id '" + id
            + "' is not a valid slug (1..48 lowercase letters/digits with single '.', '-' or '_' separators between them)");
    }
    const std::string_view trimmedName = trimView(name);
    if (trimmedName.empty()) return OperationResult::failure("theme.name is required");
    if (name.size() > 64) return OperationResult::failure("theme.name must be at most 64 characters");
    if (trimmedName.size() != name.size()) {
        return OperationResult::failure("theme.name must not have leading or trailing whitespace");
    }
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7F) {
            return OperationResult::failure("theme.name must not contain control characters");
        }
    }
    if (version < 1 || version > 1000000) return OperationResult::failure("theme.version must be in 1..1000000");
    return OperationResult::success();
}

std::optional<Theme> Theme::fromJson(const json::Value& value, std::string* error) {
    if (error) error->clear();
    auto fail = [&](std::string message) -> std::optional<Theme> {
        if (error) *error = std::move(message);
        return std::nullopt;
    };

    if (!value.isObject()) return fail("theme must be a JSON object");

    Theme theme;

    if (!value.contains("id")) return fail("theme.id is required");
    if (!value.at("id").isString()) return fail("theme.id must be a string");
    theme.id = value.at("id").asString();

    if (!value.contains("name")) return fail("theme.name is required");
    if (!value.at("name").isString()) return fail("theme.name must be a string");
    theme.name = value.at("name").asString();

    if (value.contains("version")) {
        const int version = integerField(value.at("version"));
        if (version < 0) return fail("theme.version must be a positive integer");
        theme.version = version;
    } else {
        theme.version = kThemeFileVersion;
    }

    auto readColor = [&](const char* key, ThemeColor& target) -> std::optional<std::string> {
        if (!value.contains(key)) return std::string("theme.") + key + " is required";
        const auto parsed = themeColorFromJson(value.at(key));
        if (!parsed) {
            return std::string("theme.") + key
                + " must be 3 or 4 integers in 0..255 or a hex colour string";
        }
        target = *parsed;
        return std::nullopt;
    };
    if (auto message = readColor("accent", theme.accent)) return fail(*message);
    if (auto message = readColor("background", theme.background)) return fail(*message);
    if (auto message = readColor("text", theme.text)) return fail(*message);

    const auto validation = theme.validate();
    if (!validation.ok) return fail(validation.message);
    return theme;
}

std::optional<Theme> Theme::parse(std::string_view text, std::string* error) {
    if (error) error->clear();
    auto parsed = json::parse(text);
    if (!parsed) {
        if (error) *error = "theme JSON parse error: " + parsed.error;
        return std::nullopt;
    }
    return fromJson(*parsed.value, error);
}

json::Value Theme::toJson() const {
    json::Value root = json::Value::object();
    root["id"] = id;
    root["name"] = name;
    root["version"] = version;
    root["accent"] = themeColorToJson(accent);
    root["background"] = themeColorToJson(background);
    root["text"] = themeColorToJson(text);
    return root;
}

// ---------------------------------------------------------------------------
// Theme library
// ---------------------------------------------------------------------------

namespace {

Theme makeTheme(const char* id, const char* name, ThemeColor accent, ThemeColor background, ThemeColor text) {
    Theme theme;
    theme.id = id;
    theme.name = name;
    theme.version = kThemeFileVersion;
    theme.accent = accent;
    theme.background = background;
    theme.text = text;
    return theme;
}

} // namespace

const std::vector<Theme>& ThemeLibrary::presets() {
    static const std::vector<Theme> kPresets = {
        makeTheme("midnight", "Midnight", {98, 138, 255, 255}, {18, 22, 38, 246}, {224, 230, 244, 255}),
        makeTheme("ember", "Ember", {236, 112, 64, 255}, {30, 20, 18, 246}, {244, 228, 222, 255}),
        makeTheme("mint", "Mint", {64, 214, 164, 255}, {14, 28, 26, 246}, {222, 244, 236, 255}),
        makeTheme("ocean", "Ocean", {41, 182, 246, 255}, {10, 26, 42, 246}, {220, 235, 247, 255}),
        makeTheme("sunset", "Sunset", {255, 126, 95, 255}, {36, 18, 31, 246}, {252, 228, 220, 255}),
        makeTheme("lavender", "Lavender", {179, 136, 255, 255}, {25, 20, 38, 246}, {237, 228, 255, 255}),
        makeTheme("rose", "Rose", {255, 92, 138, 255}, {37, 16, 24, 246}, {255, 225, 234, 255}),
        makeTheme("forest", "Forest", {123, 201, 111, 255}, {18, 33, 22, 246}, {228, 245, 226, 255}),
        makeTheme("cyberpunk", "Cyberpunk", {255, 43, 214, 255}, {16, 10, 31, 246}, {232, 240, 255, 255}),
        makeTheme("mono", "Mono", {242, 242, 242, 255}, {17, 17, 17, 246}, {245, 245, 245, 255}),
        makeTheme("amber", "Amber", {255, 179, 0, 255}, {29, 22, 8, 246}, {255, 242, 208, 255}),
        makeTheme("ice", "Ice", {155, 231, 255, 255}, {13, 27, 36, 246}, {230, 248, 255, 255}),
        makeTheme("crimson", "Crimson", {255, 77, 90, 255}, {30, 13, 16, 246}, {255, 227, 227, 255}),
        makeTheme("solarized", "Solarized", {38, 139, 210, 255}, {0, 43, 54, 246}, {238, 232, 213, 255}),
        makeTheme("vaporwave", "Vaporwave", {255, 113, 206, 255}, {26, 16, 51, 246}, {248, 232, 255, 255}),
    };
    return kPresets;
}

std::string ThemeLibrary::defaultThemeId() { return "midnight"; }

std::string ThemeLibrary::normalizeKey(std::string_view text) {
    text = trimView(text);
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

ThemeLibrary::ThemeLibrary() { reset(); }

const Theme* ThemeLibrary::findPreset(std::string_view idOrName) {
    const std::string key = normalizeKey(idOrName);
    if (key.empty()) return nullptr;
    for (const auto& theme : presets()) {
        if (normalizeKey(theme.id) == key || normalizeKey(theme.name) == key) return &theme;
    }
    return nullptr;
}

void ThemeLibrary::rebuildThemes() {
    m_themes = presets();
    m_themes.insert(m_themes.end(), m_custom.begin(), m_custom.end());
    if (indexOf(m_activeId) == std::string::npos) m_activeId = defaultThemeId();
}

std::size_t ThemeLibrary::indexOf(std::string_view idOrName) const {
    const std::string key = normalizeKey(idOrName);
    if (key.empty()) return std::string::npos;
    for (std::size_t i = 0; i < m_themes.size(); ++i) {
        if (normalizeKey(m_themes[i].id) == key || normalizeKey(m_themes[i].name) == key) return i;
    }
    return std::string::npos;
}

const Theme* ThemeLibrary::find(std::string_view idOrName) const {
    const std::size_t index = indexOf(idOrName);
    return index == std::string::npos ? nullptr : &m_themes[index];
}

bool ThemeLibrary::isBuiltIn(std::string_view id) const {
    const std::string key = normalizeKey(id);
    for (const auto& theme : presets()) {
        if (theme.id == key) return true;
    }
    return false;
}

const Theme& ThemeLibrary::active() const {
    const std::size_t index = indexOf(m_activeId);
    if (index == std::string::npos) {
        static const Theme fallback = presets().front();
        return fallback;
    }
    return m_themes[index];
}

bool ThemeLibrary::select(std::string_view idOrName, std::string* error) {
    if (error) error->clear();
    const std::size_t index = indexOf(idOrName);
    if (index == std::string::npos) {
        if (error) *error = "unknown theme '" + std::string(trimView(idOrName)) + "'";
        return false;
    }
    m_activeId = m_themes[index].id;
    return true;
}

bool ThemeLibrary::cycle(int step) {
    if (m_themes.empty()) return false;
    const std::size_t current = indexOf(m_activeId);
    const long long count = static_cast<long long>(m_themes.size());
    long long next = static_cast<long long>(current == std::string::npos ? 0 : current);
    next += static_cast<long long>(step) % count;
    next %= count;
    if (next < 0) next += count;
    m_activeId = m_themes[static_cast<std::size_t>(next)].id;
    return true;
}

OperationResult ThemeLibrary::add(const Theme& theme, bool replaceExisting) {
    const auto validation = theme.validate();
    if (!validation.ok) return OperationResult::failure("invalid theme: " + validation.message);

    const auto& builtins = presets();
    const std::string idKey = normalizeKey(theme.id);
    const std::string nameKey = normalizeKey(theme.name);

    // Built-in ids are always reserved; a replacement touches custom entries only.
    for (const auto& preset : builtins) {
        if (preset.id == idKey) {
            return OperationResult::failure("theme id '" + theme.id + "' is reserved by a built-in preset");
        }
    }

    std::size_t customIndex = std::string::npos;
    for (std::size_t i = 0; i < m_custom.size(); ++i) {
        if (normalizeKey(m_custom[i].id) == idKey) {
            customIndex = i;
            break;
        }
    }
    if (customIndex != std::string::npos && !replaceExisting) {
        return OperationResult::failure("duplicate theme id '" + theme.id + "'");
    }

    for (const auto& preset : builtins) {
        if (normalizeKey(preset.name) == nameKey) {
            return OperationResult::failure("theme name '" + theme.name + "' is already used by theme '" + preset.id + "'");
        }
    }
    for (std::size_t i = 0; i < m_custom.size(); ++i) {
        if (i == customIndex) continue;
        if (normalizeKey(m_custom[i].name) == nameKey) {
            return OperationResult::failure("theme name '" + theme.name + "' is already used by theme '" + m_custom[i].id + "'");
        }
    }

    if (customIndex == std::string::npos) {
        m_custom.push_back(theme);
    } else {
        m_custom[customIndex] = theme;
    }
    rebuildThemes();
    return OperationResult::success();
}

bool ThemeLibrary::remove(std::string_view id) {
    const std::size_t absolute = indexOf(id);
    if (absolute == std::string::npos) return false;
    if (absolute < presets().size()) return false;
    const std::size_t customIndex = absolute - presets().size();
    const std::string removedId = m_custom[customIndex].id;
    m_custom.erase(m_custom.begin() + static_cast<std::ptrdiff_t>(customIndex));
    if (normalizeKey(m_activeId) == normalizeKey(removedId)) m_activeId = defaultThemeId();
    rebuildThemes();
    return true;
}

void ThemeLibrary::clearCustom() {
    const std::size_t activeIndex = indexOf(m_activeId);
    const bool activeWasCustom = activeIndex != std::string::npos && activeIndex >= presets().size();
    m_custom.clear();
    if (activeWasCustom) m_activeId = defaultThemeId();
    rebuildThemes();
}

OperationResult ThemeLibrary::importThemes(const json::Value& root, bool replaceExisting) {
    auto fail = [](std::string message) { return OperationResult::failure(std::move(message)); };

    const json::Value* list = nullptr;
    bool single = false;
    if (root.isArray()) {
        list = &root;
    } else if (root.isObject()) {
        if (root.contains("themes")) {
            if (!root.at("themes").isArray()) return fail("theme import 'themes' must be an array");
            list = &root.at("themes");
        } else {
            list = &root;
            single = true;
        }
    } else {
        return fail("theme import must be an array, an object with 'themes', or a theme object");
    }

    ThemeLibrary working = *this;
    auto importOne = [&](const json::Value& value, const std::string& prefix) -> OperationResult {
        std::string parseError;
        auto parsed = Theme::fromJson(value, &parseError);
        if (!parsed) return OperationResult::failure(prefix + parseError);
        auto added = working.add(*parsed, replaceExisting);
        if (!added.ok) return OperationResult::failure(prefix + added.message);
        return OperationResult::success();
    };

    if (single) {
        auto result = importOne(*list, "theme: ");
        if (!result.ok) return result;
    } else {
        const auto& array = list->asArray();
        for (std::size_t i = 0; i < array.size(); ++i) {
            auto result = importOne(array[i], "themes[" + std::to_string(i) + "]: ");
            if (!result.ok) return result;
        }
    }

    *this = std::move(working);
    return OperationResult::success();
}

OperationResult ThemeLibrary::importThemesJson(std::string_view text, bool replaceExisting) {
    auto parsed = json::parse(text);
    if (!parsed) return OperationResult::failure("theme JSON parse error: " + parsed.error);
    return importThemes(*parsed.value, replaceExisting);
}

json::Value ThemeLibrary::saveState() const {
    json::Value state = json::Value::object();
    state["schemaVersion"] = kThemeStateSchemaVersion;
    state["active"] = m_activeId;
    json::Value custom = json::Value::array();
    for (const auto& theme : m_custom) custom.push(theme.toJson());
    state["custom"] = std::move(custom);
    return state;
}

bool ThemeLibrary::loadState(const json::Value& state, std::string* error) {
    if (error) error->clear();
    auto fail = [&](std::string message) {
        if (error) *error = std::move(message);
        return false;
    };

    if (!state.isObject()) return fail("theme state must be a JSON object");
    if (!state.contains("schemaVersion")) return fail("theme state.schemaVersion is required");
    const int schema = integerField(state.at("schemaVersion"));
    if (schema < 0) return fail("theme state.schemaVersion must be an integer");
    if (schema != kThemeStateSchemaVersion) {
        return fail("unsupported theme state schemaVersion " + std::to_string(schema));
    }
    if (!state.contains("active")) return fail("theme state.active is required");
    if (!state.at("active").isString()) return fail("theme state.active must be a string");
    const std::string activeText = trimCopy(state.at("active").asString());
    if (activeText.empty()) return fail("theme state.active is required");

    std::vector<Theme> custom;
    if (state.contains("custom")) {
        if (!state.at("custom").isArray()) return fail("theme state.custom must be an array");
        const auto& array = state.at("custom").asArray();
        for (std::size_t i = 0; i < array.size(); ++i) {
            const std::string prefix = "theme state.custom[" + std::to_string(i) + "]: ";
            std::string parseError;
            auto parsed = Theme::fromJson(array[i], &parseError);
            if (!parsed) return fail(prefix + parseError);

            const std::string idKey = normalizeKey(parsed->id);
            const std::string nameKey = normalizeKey(parsed->name);
            for (const auto& preset : presets()) {
                if (preset.id == idKey) {
                    return fail(prefix + "theme id '" + parsed->id + "' is reserved by a built-in preset");
                }
                if (normalizeKey(preset.name) == nameKey) {
                    return fail(prefix + "theme name '" + parsed->name + "' is already used by theme '" + preset.id + "'");
                }
            }
            for (const auto& existing : custom) {
                if (normalizeKey(existing.id) == idKey) {
                    return fail(prefix + "duplicate theme id '" + parsed->id + "'");
                }
                if (normalizeKey(existing.name) == nameKey) {
                    return fail(prefix + "theme name '" + parsed->name + "' is already used by theme '" + existing.id + "'");
                }
            }
            custom.push_back(*parsed);
        }
    }

    ThemeLibrary working = *this;
    working.m_custom = std::move(custom);
    working.rebuildThemes();
    const std::size_t activeIndex = working.indexOf(activeText);
    if (activeIndex == std::string::npos) {
        return fail("theme state.active '" + activeText + "' does not reference a known theme");
    }
    working.m_activeId = working.m_themes[activeIndex].id;
    *this = std::move(working);
    return true;
}

bool ThemeLibrary::loadStateJson(std::string_view text, std::string* error) {
    if (error) error->clear();
    auto parsed = json::parse(text);
    if (!parsed) {
        if (error) *error = "theme state JSON parse error: " + parsed.error;
        return false;
    }
    return loadState(*parsed.value, error);
}

void ThemeLibrary::reset() {
    m_custom.clear();
    m_activeId = defaultThemeId();
    rebuildThemes();
}

} // namespace pulse
