#include "core/Keybinds.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <sstream>

namespace pulse {

namespace {

std::string trim(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return std::string(text.substr(begin, end - begin));
}

std::string canonicalKey(std::string text) {
    std::string upper;
    upper.reserve(text.size());
    for (unsigned char c : text) {
        if (!std::isspace(c)) upper.push_back(static_cast<char>(std::toupper(c)));
    }
    if (upper == "ESC") return "ESCAPE";
    if (upper == "RETURN") return "ENTER";
    if (upper == "DEL") return "DELETE";
    if (upper == "INS") return "INSERT";
    if (upper == "PGUP" || upper == "PAGEUP") return "PAGEUP";
    if (upper == "PGDN" || upper == "PAGEDOWN") return "PAGEDOWN";
    if (upper == "SPACEBAR" || upper == "SPACE") return "SPACE";
    if (upper == "CONTROL") return "CTRL";
    if (upper == "OPTION" || upper == "META" || upper == "WIN" || upper == "WINDOWS") return "SUPER";
    return upper;
}

} // namespace

std::string KeyChord::toString() const {
    if (empty()) return "Unbound";
    std::string out;
    if (modifiers & 2) out += "Ctrl+";
    if (modifiers & 1) out += "Shift+";
    if (modifiers & 4) out += "Alt+";
    if (modifiers & 8) out += "Super+";
    out += key;
    return out;
}

std::optional<KeyChord> KeyChord::parse(std::string_view text) {
    std::string cleaned = trim(text);
    if (cleaned.empty() || cleaned == "Unbound") return std::nullopt;
    KeyChord chord;
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (start <= cleaned.size()) {
        std::size_t plus = cleaned.find('+', start);
        if (plus == std::string::npos) plus = cleaned.size();
        std::string part = trim(std::string_view(cleaned).substr(start, plus - start));
        if (!part.empty()) parts.push_back(part);
        start = plus + 1;
    }
    if (parts.empty()) return std::nullopt;
    for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
        std::string mod = canonicalKey(parts[i]);
        if (mod == "SHIFT") chord.modifiers |= 1;
        else if (mod == "CTRL") chord.modifiers |= 2;
        else if (mod == "ALT") chord.modifiers |= 4;
        else if (mod == "SUPER") chord.modifiers |= 8;
        else return std::nullopt;
    }
    chord.key = canonicalKey(parts.back());
    if (chord.key.empty() || chord.key == "CTRL" || chord.key == "SHIFT" || chord.key == "ALT" || chord.key == "SUPER") {
        return std::nullopt;
    }
    return chord;
}

bool KeybindManager::registerAction(KeybindAction action, std::string* error) {
    if (action.id.empty()) {
        if (error) *error = "keybind action id is empty";
        return false;
    }
    if (std::any_of(m_actions.begin(), m_actions.end(), [&](const auto& existing) { return existing.id == action.id; })) {
        if (error) *error = "duplicate keybind action: " + action.id;
        return false;
    }
    if (action.label.empty()) action.label = action.id;
    std::vector<KeyChord> defaults;
    for (const auto& chord : action.defaults) {
        if (!chord.empty() && std::find(defaults.begin(), defaults.end(), chord) == defaults.end()) defaults.push_back(chord);
    }
    action.defaults = defaults;
    m_bindings[action.id] = defaults;
    m_actions.push_back(std::move(action));
    return true;
}

bool KeybindManager::bind(std::string_view action, const KeyChord& chord, bool replace) {
    if (chord.empty()) return false;
    auto it = m_bindings.find(std::string(action));
    if (it == m_bindings.end()) return false;
    auto& chords = it->second;
    if (replace) {
        if (chords.size() == 1 && chords.front() == chord) return false;
        chords = {chord};
        return true;
    }
    if (std::find(chords.begin(), chords.end(), chord) != chords.end()) return false;
    chords.push_back(chord);
    return true;
}

bool KeybindManager::unbind(std::string_view action, const KeyChord& chord) {
    auto it = m_bindings.find(std::string(action));
    if (it == m_bindings.end()) return false;
    auto& chords = it->second;
    auto pos = std::find(chords.begin(), chords.end(), chord);
    if (pos == chords.end()) return false;
    chords.erase(pos);
    return true;
}

bool KeybindManager::clear(std::string_view action) {
    auto it = m_bindings.find(std::string(action));
    if (it == m_bindings.end() || it->second.empty()) return false;
    it->second.clear();
    return true;
}

bool KeybindManager::resetAction(std::string_view action) {
    for (const auto& def : m_actions) {
        if (def.id != action) continue;
        auto& chords = m_bindings[def.id];
        if (chords == def.defaults) return false;
        chords = def.defaults;
        return true;
    }
    return false;
}

void KeybindManager::resetAll() {
    for (const auto& def : m_actions) m_bindings[def.id] = def.defaults;
}

std::vector<KeyChord> KeybindManager::bindingsFor(std::string_view action) const {
    auto it = m_bindings.find(std::string(action));
    return it == m_bindings.end() ? std::vector<KeyChord>{} : it->second;
}

std::vector<KeybindAction> KeybindManager::actions() const {
    return m_actions;
}

std::optional<std::string> KeybindManager::findAction(const KeyChord& chord) const {
    for (const auto& action : m_actions) {
        auto it = m_bindings.find(action.id);
        if (it == m_bindings.end()) continue;
        if (std::find(it->second.begin(), it->second.end(), chord) != it->second.end()) return action.id;
    }
    return std::nullopt;
}

std::vector<KeybindConflict> KeybindManager::conflicts() const {
    std::map<KeyChord, std::vector<std::string>> owners;
    for (const auto& action : m_actions) {
        auto it = m_bindings.find(action.id);
        if (it == m_bindings.end()) continue;
        for (const auto& chord : it->second) owners[chord].push_back(action.id);
    }
    std::vector<KeybindConflict> result;
    for (const auto& [chord, actions] : owners) {
        if (actions.size() < 2) continue;
        std::string explanation = chord.toString() + " is bound to ";
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (i > 0) explanation += (i + 1 == actions.size() ? " and " : ", ");
            explanation += actions[i];
        }
        result.push_back(KeybindConflict{chord, actions, explanation});
    }
    return result;
}

json::Value KeybindManager::saveState() const {
    json::Value root = json::Value::object();
    for (const auto& def : m_actions) {
        json::Value list = json::Value::array();
        auto it = m_bindings.find(def.id);
        if (it != m_bindings.end()) {
            for (const auto& chord : it->second) list.push(chord.toString());
        }
        root[def.id] = std::move(list);
    }
    return root;
}

bool KeybindManager::loadState(const json::Value& state, std::string* error) {
    if (!state.isObject()) {
        if (error) *error = "keybind state must be an object";
        return false;
    }
    for (const auto& def : m_actions) {
        if (!state.contains(def.id)) continue;
        const auto& list = state.at(def.id);
        if (!list.isArray()) continue;
        std::vector<KeyChord> chords;
        for (const auto& item : list.asArray()) {
            if (!item.isString()) continue;
            auto chord = KeyChord::parse(item.asString());
            if (!chord) continue;
            if (std::find(chords.begin(), chords.end(), *chord) == chords.end()) chords.push_back(*chord);
        }
        m_bindings[def.id] = std::move(chords);
    }
    return true;
}

} // namespace pulse
