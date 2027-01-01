#pragma once

// Shared helpers for the per-domain runtime files in src/runtime/.
//
// Every runtime file owns its own `$modify` hooks and reads module state from
// PulseClient's ModuleManager. Never cache a module flag across frames unless a
// change callback clears it: toggling a module in the menu must take effect
// immediately and disabling it must restore vanilla behaviour completely.

#include "app/PulseClient.hpp"

#include <Geode/Geode.hpp>

#include <string>
#include <string_view>

namespace pulse::runtime {

inline ModuleManager& modules() { return PulseClient::get().modules(); }

inline bool enabled(std::string_view id) { return modules().isEnabled(id); }

inline const SettingValue* value(std::string_view id, std::string_view key) {
    ModuleState* state = modules().find(id);
    if (!state) return nullptr;
    auto it = state->values.find(std::string(key));
    if (it == state->values.end()) return nullptr;
    return &it->second;
}

inline bool bSetting(std::string_view id, std::string_view key, bool fallback = false) {
    const SettingValue* v = value(id, key);
    return v ? v->asBool(fallback) : fallback;
}

inline int iSetting(std::string_view id, std::string_view key, int fallback = 0) {
    const SettingValue* v = value(id, key);
    return v ? v->asInt(fallback) : fallback;
}

inline double fSetting(std::string_view id, std::string_view key, double fallback = 0.0) {
    const SettingValue* v = value(id, key);
    return v ? v->asDouble(fallback) : fallback;
}

inline std::string sSetting(std::string_view id, std::string_view key, std::string fallback = {}) {
    const SettingValue* v = value(id, key);
    return v ? v->asString() : fallback;
}

inline void setSetting(std::string_view id, std::string_view key, SettingValue v) {
    modules().setSetting(id, key, std::move(v));
}

inline void status(std::string text) { PulseClient::get().setStatus(std::move(text)); }

} // namespace pulse::runtime
