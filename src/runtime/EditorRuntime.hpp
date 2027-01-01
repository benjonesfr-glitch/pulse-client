#pragma once

// Shared helpers for the editor runtime hooks (EditorRuntime.cpp) and the
// creator-tool generator triggers (CreatorRuntime.cpp). Both files read all
// module state through PulseClient; nothing here caches a module flag.

#include <Geode/Geode.hpp>
#include <Geode/utils/Keyboard.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace pulse::runtime::editorrt {

inline std::uint8_t modifierBits(const geode::KeyboardInputData& data) {
    return static_cast<std::uint8_t>(data.modifiers);
}

inline bool keyMatches(const geode::KeyboardInputData& data, std::uint64_t vk) {
    return static_cast<std::uint64_t>(static_cast<int>(data.key)) == vk || data.native.code == vk;
}

// Active editor window, or nullptr when no LevelEditorLayer / EditorUI is live.
LevelEditorLayer* activeLayer();
EditorUI* activeUI();

// True when an editor is open and PULSE's own menu is not taking keyboard input.
bool editorActive();

// World-space point at the centre of the current editor viewport. Used as the
// insertion origin for generated objects.
cocos2d::CCPoint viewCenterWorld(LevelEditorLayer* layer);

std::string levelNameFor(LevelEditorLayer* layer);

// Human-readable status line shared by editor readouts.
void showStatus(std::string text);

} // namespace pulse::runtime::editorrt
