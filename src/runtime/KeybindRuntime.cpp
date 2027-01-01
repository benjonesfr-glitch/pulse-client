#include "runtime/KeybindRuntime.hpp"

#include "runtime/RuntimeSupport.hpp"

#include <Geode/loader/Mod.hpp>
#include <Geode/utils/Keyboard.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime {

namespace {

geode::ListenerHandle g_keyListener;

std::string formatSpeed(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.2f", value);
    std::string text(buffer);
    while (text.size() > 1 && text.back() == '0' && text[text.size() - 2] != '.') text.pop_back();
    return text;
}

const std::set<std::string>& speedPresets() {
    static const std::set<std::string> presets = {
        "0.10x", "0.25x", "0.50x", "0.65x", "0.75x", "0.80x", "0.90x",
        "0.95x", "1.00x", "1.10x", "1.25x", "1.50x", "2.00x"};
    return presets;
}

bool speedhackAvailable() {
    return runtime::modules().has("speedhack.speedhack");
}

bool applySpeedValue(double value, bool enableOnChange) {
    if (!speedhackAvailable()) return false;
    if (!std::isfinite(value)) value = 1.0;
    value = std::clamp(value, 0.01, 10.0);
    value = std::round(value * 1000000.0) / 1000000.0;

    const double current = runtime::fSetting("speedhack.speedhack", "multiplier", 1.0);
    if (std::abs(value - current) > 1e-9) {
        runtime::setSetting("speedhack.speedhack", "multiplier", SettingValue(value));
        char preset[32];
        std::snprintf(preset, sizeof(preset), "%.2fx", value);
        if (speedPresets().contains(preset)) {
            runtime::setSetting("speedhack.speedhack", "preset", SettingValue(std::string(preset)));
        }
    }
    if (enableOnChange && !runtime::enabled("speedhack.speedhack")) {
        runtime::modules().setEnabled("speedhack.speedhack", true);
    }
    runtime::status(std::string("Speed: ") + formatSpeed(value) + "x");
    return true;
}

bool adjustSpeed(int direction) {
    if (!speedhackAvailable()) return false;
    double step = direction > 0
        ? runtime::fSetting("speedhack.speed-increment-keybind", "step", 0.05)
        : runtime::fSetting("speedhack.speed-decrement-keybind", "step", 0.05);
    if (!std::isfinite(step) || step <= 0.0) step = 0.05;
    step = std::clamp(step, 0.01, 1.0);
    const double current = runtime::fSetting("speedhack.speedhack", "multiplier", 1.0);
    return applySpeedValue(current + static_cast<double>(direction) * step, true);
}

bool resetSpeed() {
    if (!speedhackAvailable()) return false;
    const bool ok = applySpeedValue(1.0, false);
    if (ok) runtime::setSetting("speedhack.speedhack", "preset", SettingValue(std::string("1.00x")));
    return ok;
}

bool toggleReplayRecord() {
    if (!runtime::modules().has("replay.auto-record")) return false;
    runtime::modules().toggle("replay.auto-record");
    const bool enabled = runtime::enabled("replay.auto-record");
    if (enabled && !PulseClient::get().attemptActive()) {
        runtime::status("Replay recording armed");
    } else {
        runtime::status(enabled ? "Replay recording on" : "Replay recording off");
    }
    return true;
}

} // namespace

KeybindRuntime& KeybindRuntime::get() {
    static KeybindRuntime instance;
    return instance;
}

std::vector<KeyChord> KeybindRuntime::parseDefault(std::string_view text) {
    auto chord = KeyChord::parse(text);
    return chord ? std::vector<KeyChord>{*chord} : std::vector<KeyChord>{};
}

std::string KeybindRuntime::keyNameFromCode(int keyCode) {
    if (keyCode >= 0x41 && keyCode <= 0x5A) return std::string(1, static_cast<char>(keyCode));
    if (keyCode >= 0x30 && keyCode <= 0x39) return std::string(1, static_cast<char>(keyCode));
    if (keyCode >= 0x70 && keyCode <= 0x87) return "F" + std::to_string(keyCode - 0x70 + 1);
    switch (keyCode) {
        case 0x09: return "TAB";
        case 0x1B: return "ESCAPE";
        case 0x20: return "SPACE";
        case 0x0D: return "ENTER";
        case 0x08: return "BACKSPACE";
        case 0x2E: return "DELETE";
        case 0x2D: return "INSERT";
        case 0x24: return "HOME";
        case 0x23: return "END";
        case 0x21: return "PAGEUP";
        case 0x22: return "PAGEDOWN";
        case 0x26: return "UP";
        case 0x28: return "DOWN";
        case 0x25: return "LEFT";
        case 0x27: return "RIGHT";
        case 0x10: return "SHIFT";
        case 0x11: return "CTRL";
        case 0x12: return "ALT";
        case 0x13: return "PAUSE";
        case 0x2C: return "PRINTSCREEN";
        default: return "KEY" + std::to_string(keyCode);
    }
}

void KeybindRuntime::initialize() {
    if (m_initialized) return;
    m_initialized = true;
    auto& client = PulseClient::get();
    auto& keybinds = client.keybinds();

    // Legacy actions are normally registered by PulseClient. Registering them
    // here if absent makes initialization order independent; duplicates are
    // ignored by PulseClient's own registration.
    struct LegacySpec {
        const char* id;
        const char* label;
        const char* description;
        const char* chord;
    };
    const LegacySpec legacy[] = {
        {"ui.toggle", "Toggle PULSE Menu", "Open or close the PULSE overlay.", "TAB"},
        {"general.instant-restart", "Instant Restart", "Restart the level from the start.", "R"},
        {"general.quick-exit", "Quick Exit", "Exit the current level.", "Q"},
        {"general.copy-info", "Copy Level Info", "Copy level and session status to the clipboard.", "F9"},
        {"practice.noclip", "Toggle No-Clip", "Toggle the No-Clip Practice module.", "N"},
        {"replay.playback", "Toggle Replay Playback", "Toggle Replay Playback for the next attempt.", "F6"},
    };
    for (const auto& spec : legacy) {
        const auto actions = keybinds.actions();
        const bool exists = std::any_of(actions.begin(), actions.end(), [&](const auto& a) { return a.id == spec.id; });
        if (exists) continue;
        KeybindAction action;
        action.id = spec.id;
        action.label = spec.label;
        action.description = spec.description;
        action.defaults = parseDefault(spec.chord);
        keybinds.registerAction(std::move(action));
    }

    registerDefaults();

    // When runtime actions were registered after PulseClient's initial state
    // load (listener order), pick up their persisted bindings from config.
    const auto& saved = client.config().root().at("keybinds");
    if (saved.isObject()) {
        std::string error;
        if (!keybinds.loadState(saved, &error)) {
            log::warn("PULSE runtime keybind state: {}", error);
        }
    }

    if (!g_keyListener) {
        g_keyListener = geode::KeyboardInputEvent().listen([this](geode::KeyboardInputData& data) {
            const bool release = data.action == geode::KeyboardInputData::Action::Release;
            const bool repeat = data.action == geode::KeyboardInputData::Action::Repeat;
            onKeyEvent(static_cast<int>(data.key), static_cast<std::uint8_t>(data.modifiers), release, repeat);
        });
    }
}

void KeybindRuntime::registerDefaults() {
    // Replay recording toggle (arms auto-record outside an attempt, toggles
    // live recording during one through PulseClient's module callback).
    registerAction(KeybindAction{"replay.record", "Toggle Replay Recording",
                                 "Arm or disarm replay input recording.", parseDefault("F5")},
                   [] { return toggleReplayRecord(); });

    // Speedhack controls. The module must exist; if it is absent the handler
    // reports failure without mutating anything.
    registerAction(KeybindAction{"speedhack.increase", "Speedhack: Increase Speed",
                                 "Raise speedhack.speedhack multiplier by its increment step.",
                                 parseDefault("F7")},
                   [] { return adjustSpeed(1); });
    registerAction(KeybindAction{"speedhack.decrease", "Speedhack: Decrease Speed",
                                 "Lower speedhack.speedhack multiplier by its decrement step.",
                                 parseDefault("F8")},
                   [] { return adjustSpeed(-1); });
    registerAction(KeybindAction{"speedhack.reset", "Speedhack: Reset To 1.00x",
                                 "Restore speedhack.speedhack to 1.00x.",
                                 parseDefault("F10")},
                   [] { return resetSpeed(); });
}

OperationResult KeybindRuntime::registerAction(KeybindAction action, Handler handler) {
    if (!handler) return OperationResult::failure("Keybind action handler is empty.");
    if (action.id.empty()) return OperationResult::failure("Keybind action id is empty.");
    const std::string id = action.id;
    auto& keybinds = PulseClient::get().keybinds();
    const auto existing = keybinds.actions();
    const bool found = std::any_of(existing.begin(), existing.end(), [&](const auto& a) { return a.id == id; });
    if (!found) {
        std::string error;
        if (!keybinds.registerAction(std::move(action), &error)) {
            return OperationResult::failure(error.empty() ? "Could not register keybind action." : error);
        }
    }
    m_handlers[id] = std::move(handler);
    return OperationResult::success();
}

void KeybindRuntime::persist() {
    auto& client = PulseClient::get();
    if (!client.dataDir().empty()) client.save();
}

bool KeybindRuntime::bind(std::string_view action, const KeyChord& chord, bool replace) {
    initialize();
    if (!PulseClient::get().keybinds().bind(action, chord, replace)) return false;
    persist();
    return true;
}

bool KeybindRuntime::bind(std::string_view action, std::string_view chord, bool replace) {
    auto parsed = KeyChord::parse(chord);
    if (!parsed) return false;
    return bind(action, *parsed, replace);
}

bool KeybindRuntime::unbind(std::string_view action, const KeyChord& chord) {
    initialize();
    if (!PulseClient::get().keybinds().unbind(action, chord)) return false;
    persist();
    return true;
}

bool KeybindRuntime::clear(std::string_view action) {
    initialize();
    if (!PulseClient::get().keybinds().clear(action)) return false;
    persist();
    return true;
}

bool KeybindRuntime::resetAction(std::string_view action) {
    initialize();
    if (!PulseClient::get().keybinds().resetAction(action)) return false;
    persist();
    return true;
}

void KeybindRuntime::resetAll() {
    initialize();
    PulseClient::get().keybinds().resetAll();
    persist();
}

bool KeybindRuntime::isRuntimeAction(std::string_view action) const {
    return m_handlers.find(std::string(action)) != m_handlers.end();
}

bool KeybindRuntime::dispatch(std::string_view action) {
    initialize();
    auto it = m_handlers.find(std::string(action));
    if (it == m_handlers.end() || !it->second) return false;
    return it->second();
}

bool KeybindRuntime::handleChord(const KeyChord& chord) {
    initialize();
    auto action = PulseClient::get().keybinds().findAction(chord);
    if (!action) return false;
    return dispatch(*action);
}

void KeybindRuntime::onKeyEvent(int keyCode, std::uint8_t modifiers, bool release, bool repeat) {
    if (release || repeat) return;
    auto& client = PulseClient::get();
    if (client.panelOpen()) return;
    KeyChord chord;
    chord.key = keyNameFromCode(keyCode);
    chord.modifiers = modifiers;
    handleChord(chord);
}

} // namespace pulse::runtime

$on_mod(Loaded) {
    pulse::runtime::KeybindRuntime::get().initialize();
}
