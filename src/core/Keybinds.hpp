#pragma once

#include "core/Json.hpp"
#include "core/Types.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

struct KeyChord {
    std::string key;
    std::uint8_t modifiers = 0; // Shift=1, Ctrl=2, Alt=4, Super=8

    bool empty() const { return key.empty(); }
    std::string toString() const;
    static std::optional<KeyChord> parse(std::string_view text);

    bool operator==(const KeyChord& other) const {
        return key == other.key && modifiers == other.modifiers;
    }
    bool operator<(const KeyChord& other) const {
        if (key != other.key) return key < other.key;
        return modifiers < other.modifiers;
    }
};

struct KeybindAction {
    std::string id;
    std::string label;
    std::string description;
    std::vector<KeyChord> defaults;
};

struct KeybindConflict {
    KeyChord chord;
    std::vector<std::string> actions;
    std::string explanation;
};

class KeybindManager {
public:
    bool registerAction(KeybindAction action, std::string* error = nullptr);

    bool bind(std::string_view action, const KeyChord& chord, bool replace = false);
    bool unbind(std::string_view action, const KeyChord& chord);
    bool clear(std::string_view action);
    bool resetAction(std::string_view action);
    void resetAll();

    std::vector<KeyChord> bindingsFor(std::string_view action) const;
    std::vector<KeybindAction> actions() const;
    std::optional<std::string> findAction(const KeyChord& chord) const;
    std::vector<KeybindConflict> conflicts() const;

    json::Value saveState() const;
    bool loadState(const json::Value& state, std::string* error = nullptr);
    json::Value exportState() const { return saveState(); }
    bool importState(const json::Value& state, std::string* error = nullptr) { return loadState(state, error); }

private:
    std::vector<KeybindAction> m_actions;
    std::map<std::string, std::vector<KeyChord>> m_bindings;
};

} // namespace pulse
