#pragma once

#include "core/Keybinds.hpp"
#include "core/Types.hpp"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pulse::runtime {

// Registers the bindable runtime actions (speedhack inc/dec/reset, replay
// record, plus the legacy action ids if PulseClient has not registered them
// yet), listens for key chords and dispatches runtime-owned handlers. Bindings
// live in KeybindManager and persist through PulseClient::save().
class KeybindRuntime {
public:
    using Handler = std::function<bool()>;

    static KeybindRuntime& get();

    // Idempotent. Safe before or after PulseClient::initialize().
    void initialize();

    // Registers a custom bindable action with its handler. If the action id
    // already exists only the handler is replaced.
    OperationResult registerAction(KeybindAction action, Handler handler);

    // Persisting wrappers around KeybindManager binding mutations.
    bool bind(std::string_view action, const KeyChord& chord, bool replace = false);
    bool bind(std::string_view action, std::string_view chord, bool replace = false);
    bool unbind(std::string_view action, const KeyChord& chord);
    bool clear(std::string_view action);
    bool resetAction(std::string_view action);
    void resetAll();

    bool isRuntimeAction(std::string_view action) const;
    bool dispatch(std::string_view action);
    bool handleChord(const KeyChord& chord);

    // KeyboardInputEvent entry point.
    void onKeyEvent(int keyCode, std::uint8_t modifiers, bool release, bool repeat);

    static std::string keyNameFromCode(int keyCode);
    static std::vector<KeyChord> parseDefault(std::string_view text);

private:
    KeybindRuntime() = default;

    void registerDefaults();
    void persist();

    std::map<std::string, Handler> m_handlers;
    bool m_initialized = false;
};

} // namespace pulse::runtime
