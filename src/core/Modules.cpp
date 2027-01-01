#include "core/Modules.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace pulse {

bool SettingValue::asBool(bool fallback) const {
    return isBool() ? std::get<bool>(m_data) : fallback;
}
int SettingValue::asInt(int fallback) const {
    if (isInt()) return std::get<int>(m_data);
    if (isDouble()) return static_cast<int>(std::get<double>(m_data));
    return fallback;
}
double SettingValue::asDouble(double fallback) const {
    if (isDouble()) return std::get<double>(m_data);
    if (isInt()) return static_cast<double>(std::get<int>(m_data));
    return fallback;
}
const std::string& SettingValue::asString() const {
    static const std::string empty;
    return isString() ? std::get<std::string>(m_data) : empty;
}

namespace {

std::string lowerCopy(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) out.push_back(static_cast<char>(std::tolower(c)));
    return out;
}

std::optional<SettingValue> validateExact(const SettingDef& def, const SettingValue& candidate, bool clamp) {
    switch (def.type) {
        case SettingType::Bool:
            if (!candidate.isBool()) return std::nullopt;
            return candidate;
        case SettingType::Int: {
            if (!candidate.isInt() && !candidate.isDouble()) return std::nullopt;
            int value = candidate.asInt();
            if (def.maxValue > def.minValue) {
                if (value < static_cast<int>(def.minValue) || value > static_cast<int>(def.maxValue)) {
                    if (!clamp) return std::nullopt;
                    value = std::clamp(value, static_cast<int>(def.minValue), static_cast<int>(def.maxValue));
                }
            }
            return SettingValue(value);
        }
        case SettingType::Float: {
            if (!candidate.isInt() && !candidate.isDouble()) return std::nullopt;
            double value = candidate.asDouble();
            if (!std::isfinite(value)) return std::nullopt;
            if (def.maxValue > def.minValue) {
                if (value < def.minValue || value > def.maxValue) {
                    if (!clamp) return std::nullopt;
                    value = std::clamp(value, def.minValue, def.maxValue);
                }
            }
            return SettingValue(value);
        }
        case SettingType::Choice: {
            if (!candidate.isString()) return std::nullopt;
            const auto& str = candidate.asString();
            if (!def.choices.empty() && std::find(def.choices.begin(), def.choices.end(), str) == def.choices.end()) {
                if (!clamp) return std::nullopt;
                if (!def.defaultValue.isString()) return std::nullopt;
                return def.defaultValue;
            }
            return candidate;
        }
        case SettingType::Keybind: {
            if (!candidate.isString()) return std::nullopt;
            return candidate;
        }
    }
    return std::nullopt;
}

std::optional<SettingValue> defaultFor(const SettingDef& def) {
    return validateExact(def, def.defaultValue, true);
}

int fuzzyScore(std::string_view needle, std::string_view haystack) {
    if (needle.empty()) return 0;
    int score = 0;
    std::size_t ni = 0;
    std::size_t lastMatch = std::string_view::npos;
    bool previousBoundary = true;
    for (std::size_t hi = 0; hi < haystack.size() && ni < needle.size(); ++hi) {
        char h = static_cast<char>(std::tolower(static_cast<unsigned char>(haystack[hi])));
        char n = needle[ni];
        if (h == n) {
            score += 10;
            if (lastMatch != std::string_view::npos && hi == lastMatch + 1) score += 8;
            if (previousBoundary) score += 12;
            lastMatch = hi;
            ++ni;
        }
        previousBoundary = haystack[hi] == ' ' || haystack[hi] == '.' || haystack[hi] == '-' || haystack[hi] == '_' || haystack[hi] == '/';
    }
    if (ni != needle.size()) return -1;
    if (haystack == needle) score += 100;
    else if (haystack.rfind(needle, 0) == 0) score += 60;
    return score;
}

} // namespace

bool ModuleManager::registerModule(ModuleDef def, std::string* error) {
    auto fail = [&](std::string message) {
        if (error) *error = std::move(message);
        return false;
    };
    if (def.id.empty()) return fail("module id is empty");
    for (char c : def.id) {
        bool allowed = std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_' || c == '-';
        if (!allowed) return fail("module id contains invalid characters: " + def.id);
    }
    if (def.name.empty()) def.name = def.id;
    if (m_states.find(def.id) != m_states.end()) return fail("duplicate module id: " + def.id);

    std::set<std::string> keys;
    for (auto& setting : def.settings) {
        if (setting.key.empty()) return fail("empty setting key in module " + def.id);
        if (!keys.insert(setting.key).second) {
            return fail("duplicate setting key '" + setting.key + "' in module " + def.id);
        }
        if (setting.label.empty()) setting.label = setting.key;
    }

    ModuleState state;
    state.def = std::move(def);
    state.enabled = state.def.defaultEnabled;
    for (const auto& setting : state.def.settings) {
        auto value = defaultFor(setting);
        if (!value) return fail("invalid default for setting '" + setting.key + "' in module " + state.def.id);
        state.values[setting.key] = *value;
    }
    m_order.push_back(state.def.id);
    m_states.emplace(state.def.id, std::move(state));
    return true;
}

const ModuleState* ModuleManager::find(std::string_view id) const {
    auto it = m_states.find(std::string(id));
    return it == m_states.end() ? nullptr : &it->second;
}

ModuleState* ModuleManager::find(std::string_view id) {
    auto it = m_states.find(std::string(id));
    return it == m_states.end() ? nullptr : &it->second;
}

std::vector<const ModuleState*> ModuleManager::all() const {
    std::vector<const ModuleState*> result;
    result.reserve(m_order.size());
    for (const auto& id : m_order) result.push_back(&m_states.at(id));
    return result;
}

std::vector<const ModuleState*> ModuleManager::byCategory(Category category) const {
    std::vector<const ModuleState*> result;
    for (const auto& id : m_order) {
        const auto& state = m_states.at(id);
        if (state.def.category == category) result.push_back(&state);
    }
    return result;
}

std::vector<const ModuleState*> ModuleManager::enabledModules() const {
    std::vector<const ModuleState*> result;
    for (const auto& id : m_order) {
        const auto& state = m_states.at(id);
        if (state.enabled) result.push_back(&state);
    }
    return result;
}

std::vector<const ModuleState*> ModuleManager::favorites() const {
    std::vector<const ModuleState*> result;
    for (const auto& id : m_order) {
        const auto& state = m_states.at(id);
        if (state.favorite) result.push_back(&state);
    }
    return result;
}

std::vector<const ModuleState*> ModuleManager::recent() const {
    std::vector<const ModuleState*> result;
    for (const auto& id : m_recent) {
        if (auto* state = find(id)) result.push_back(state);
    }
    return result;
}

bool ModuleManager::setEnabled(std::string_view id, bool enabled) {
    auto* state = find(id);
    if (!state || state->enabled == enabled) return false;
    state->enabled = enabled;
    touchRecent(id);
    notify(id);
    return true;
}

bool ModuleManager::toggle(std::string_view id) {
    auto* state = find(id);
    if (!state) return false;
    return setEnabled(id, !state->enabled);
}

bool ModuleManager::isEnabled(std::string_view id) const {
    const auto* state = find(id);
    return state && state->enabled;
}

bool ModuleManager::setSetting(std::string_view id, std::string_view key, SettingValue value, std::string* error) {
    auto* state = find(id);
    if (!state) {
        if (error) *error = "unknown module: " + std::string(id);
        return false;
    }
    for (const auto& def : state->def.settings) {
        if (def.key != key) continue;
        auto validated = validateExact(def, value, false);
        if (!validated) {
            if (error) *error = "invalid value for " + state->def.id + "." + def.key;
            return false;
        }
        if (state->values[def.key] == *validated) return false;
        state->values[def.key] = *validated;
        notify(state->def.id);
        return true;
    }
    if (error) *error = "unknown setting '" + std::string(key) + "' on module " + std::string(id);
    return false;
}

SettingValue ModuleManager::getSetting(std::string_view id, std::string_view key) const {
    const auto* state = find(id);
    if (!state) return SettingValue(false);
    auto it = state->values.find(std::string(key));
    return it == state->values.end() ? SettingValue(false) : it->second;
}

bool ModuleManager::resetSettings(std::string_view id) {
    auto* state = find(id);
    if (!state) return false;
    bool changed = false;
    for (const auto& setting : state->def.settings) {
        auto value = defaultFor(setting);
        if (!value) continue;
        if (state->values[setting.key] != *value) {
            state->values[setting.key] = *value;
            changed = true;
        }
    }
    if (changed) notify(state->def.id);
    return changed;
}

bool ModuleManager::setFavorite(std::string_view id, bool favorite) {
    auto* state = find(id);
    if (!state || state->favorite == favorite) return false;
    state->favorite = favorite;
    notify(state->def.id);
    return true;
}

bool ModuleManager::toggleFavorite(std::string_view id) {
    auto* state = find(id);
    return state ? setFavorite(id, !state->favorite) : false;
}

bool ModuleManager::isFavorite(std::string_view id) const {
    const auto* state = find(id);
    return state && state->favorite;
}

void ModuleManager::touchRecent(std::string_view id) {
    if (!has(id)) return;
    auto it = std::find(m_recent.begin(), m_recent.end(), id);
    if (it != m_recent.end()) m_recent.erase(it);
    m_recent.insert(m_recent.begin(), std::string(id));
    if (m_recent.size() > kMaxRecent) m_recent.resize(kMaxRecent);
}

std::vector<std::string> ModuleManager::search(std::string_view query, std::size_t limit) const {
    std::vector<std::pair<int, std::string>> scored;
    std::string needle = lowerCopy(query);
    for (const auto& id : m_order) {
        const auto& state = m_states.at(id);
        if (needle.empty()) {
            scored.emplace_back(0, id);
            continue;
        }
        int score = 0;
        score = std::max(score, fuzzyScore(needle, lowerCopy(state.def.name)) + 40);
        score = std::max(score, fuzzyScore(needle, lowerCopy(state.def.id)) + 20);
        for (const auto& tag : state.def.tags) {
            score = std::max(score, fuzzyScore(needle, lowerCopy(tag)) + 15);
        }
        if (score == 0) {
            int desc = fuzzyScore(needle, lowerCopy(state.def.description));
            if (desc >= 0) score = desc / 2;
        }
        if (score > 0) scored.emplace_back(score, id);
    }
    std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return a.second < b.second;
    });
    std::vector<std::string> result;
    for (std::size_t i = 0; i < scored.size() && i < limit; ++i) result.push_back(scored[i].second);
    return result;
}

json::Value ModuleManager::valueToJson(const SettingValue& value) {
    switch (value.kind()) {
        case SettingValue::Kind::Bool: return json::Value(value.asBool());
        case SettingValue::Kind::Int: return json::Value(value.asInt());
        case SettingValue::Kind::Double: return json::Value(value.asDouble());
        case SettingValue::Kind::String: return json::Value(value.asString());
    }
    return nullptr;
}

SettingValue ModuleManager::valueFromJson(const SettingDef& def, const json::Value& value) {
    auto fallback = defaultFor(def);
    SettingValue result = fallback.value_or(SettingValue(false));
    switch (def.type) {
        case SettingType::Bool:
            if (value.isBool()) return validateExact(def, SettingValue(value.asBool()), true).value_or(result);
            break;
        case SettingType::Int:
            if (value.isNumber()) return validateExact(def, SettingValue(static_cast<int>(value.asNumber())), true).value_or(result);
            break;
        case SettingType::Float:
            if (value.isNumber()) return validateExact(def, SettingValue(value.asNumber()), true).value_or(result);
            break;
        case SettingType::Choice:
        case SettingType::Keybind:
            if (value.isString()) return validateExact(def, SettingValue(value.asString()), true).value_or(result);
            break;
    }
    return result;
}

SettingValue ModuleManager::coerceValue(const SettingDef& def, const SettingValue& candidate) {
    return validateExact(def, candidate, true).value_or(SettingValue(false));
}

json::Value ModuleManager::saveState() const {
    json::Value modules = json::Value::object();
    for (const auto& id : m_order) {
        const auto& state = m_states.at(id);
        json::Value entry = json::Value::object();
        entry["enabled"] = state.enabled;
        entry["favorite"] = state.favorite;
        json::Value settings = json::Value::object();
        for (const auto& setting : state.def.settings) {
            auto it = state.values.find(setting.key);
            if (it != state.values.end()) settings[setting.key] = valueToJson(it->second);
        }
        entry["settings"] = std::move(settings);
        modules[id] = std::move(entry);
    }
    return modules;
}

bool ModuleManager::loadState(const json::Value& state, std::string* error) {
    if (!state.isObject()) {
        if (error) *error = "module state must be an object";
        return false;
    }
    for (const auto& id : m_order) {
        auto& module = m_states.at(id);
        const auto& entry = state.at(id);
        if (!entry.isObject()) continue;
        if (entry.at("enabled").isBool()) module.enabled = entry.at("enabled").asBool();
        if (entry.at("favorite").isBool()) module.favorite = entry.at("favorite").asBool();
        const auto& settings = entry.at("settings");
        if (settings.isObject()) {
            for (const auto& setting : module.def.settings) {
                if (settings.contains(setting.key)) {
                    module.values[setting.key] = valueFromJson(setting, settings.at(setting.key));
                }
            }
        }
    }
    return true;
}

} // namespace pulse
