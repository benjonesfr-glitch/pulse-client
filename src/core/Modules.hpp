#pragma once

#include "core/Json.hpp"
#include "core/Types.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace pulse {

enum class SettingType : std::uint8_t { Bool, Int, Float, Choice, Keybind };

class SettingValue {
public:
    using Storage = std::variant<bool, int, double, std::string>;

    SettingValue() : m_data(false) {}
    SettingValue(bool value) : m_data(value) {}
    SettingValue(int value) : m_data(value) {}
    SettingValue(double value) : m_data(value) {}
    SettingValue(std::string value) : m_data(std::move(value)) {}

    enum class Kind : std::uint8_t { Bool, Int, Double, String };
    Kind kind() const { return static_cast<Kind>(m_data.index()); }
    bool isBool() const { return kind() == Kind::Bool; }
    bool isInt() const { return kind() == Kind::Int; }
    bool isDouble() const { return kind() == Kind::Double; }
    bool isString() const { return kind() == Kind::String; }

    bool asBool(bool fallback = false) const;
    int asInt(int fallback = 0) const;
    double asDouble(double fallback = 0.0) const;
    const std::string& asString() const;

    bool operator==(const SettingValue& other) const { return m_data == other.m_data; }
    bool operator!=(const SettingValue& other) const { return !(*this == other); }

private:
    Storage m_data;
};

struct SettingDef {
    std::string key;
    std::string label;
    std::string description;
    SettingType type = SettingType::Bool;
    SettingValue defaultValue = false;
    double minValue = 0.0;
    double maxValue = 0.0;
    double step = 0.0;
    std::vector<std::string> choices;
    std::string unit;
};

struct ModuleDef {
    std::string id;
    std::string name;
    std::string description;
    Category category = Category::General;
    Classification classification = Classification::Green;
    bool defaultEnabled = false;
    std::vector<SettingDef> settings;
    std::string defaultKeybind;
    std::string compatibilityWarning;
    std::vector<std::string> tags;
    // Presentation hierarchy (filled by applyModuleHierarchy): when parentId is
    // non-empty the module is a sub-toggle inside its parent's settings popover
    // instead of a standalone row. valueKey names the setting summarised on the
    // row; empty means automatic (single numeric setting).
    std::string parentId;
    std::string valueKey;
};

struct ModuleState {
    ModuleDef def;
    bool enabled = false;
    bool favorite = false;
    std::map<std::string, SettingValue> values;
};

// Registry, persistence and query layer for every PULSE module. Runtime modules
// register a definition here; hooks consult isEnabled() and never own duplicate state.
class ModuleManager {
public:
    using ChangeCallback = std::function<void(std::string_view)>;

    bool registerModule(ModuleDef def, std::string* error = nullptr);

    const ModuleState* find(std::string_view id) const;
    ModuleState* find(std::string_view id);
    bool has(std::string_view id) const { return find(id) != nullptr; }

    const std::vector<std::string>& order() const { return m_order; }
    std::vector<const ModuleState*> all() const;
    std::vector<const ModuleState*> byCategory(Category category) const;
    std::vector<const ModuleState*> enabledModules() const;
    std::vector<const ModuleState*> favorites() const;
    std::vector<const ModuleState*> recent() const;

    bool setEnabled(std::string_view id, bool enabled);
    bool toggle(std::string_view id);
    bool isEnabled(std::string_view id) const;

    bool setSetting(std::string_view id, std::string_view key, SettingValue value, std::string* error = nullptr);
    SettingValue getSetting(std::string_view id, std::string_view key) const;
    bool resetSettings(std::string_view id);

    bool setFavorite(std::string_view id, bool favorite);
    bool toggleFavorite(std::string_view id);
    bool isFavorite(std::string_view id) const;
    void touchRecent(std::string_view id);

    // Fuzzy search over id, name, description, category and tags. Returns ids, best first.
    std::vector<std::string> search(std::string_view query, std::size_t limit = 64) const;

    json::Value saveState() const;
    bool loadState(const json::Value& state, std::string* error = nullptr);

    void setChangeCallback(ChangeCallback callback) { m_onChange = std::move(callback); }

private:
    std::vector<std::string> m_order;
    std::map<std::string, ModuleState> m_states;
    std::vector<std::string> m_recent;
    ChangeCallback m_onChange;
    static constexpr std::size_t kMaxRecent = 10;

    void notify(std::string_view id) {
        if (m_onChange) m_onChange(id);
    }
    static SettingValue coerceValue(const SettingDef& def, const SettingValue& candidate);
    static SettingValue valueFromJson(const SettingDef& def, const json::Value& value);
    static json::Value valueToJson(const SettingValue& value);
};

} // namespace pulse
