#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/general.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

using namespace geode::prelude;

namespace pulse::runtime::universaldetail {

namespace {

bool gAwakeApplied = false;

bool gPrevCopyId = false;
bool gPrevCopyName = false;
bool gPrevCopyCreator = false;
bool gPrevCopySong = false;

void applyAwakeState(bool wanted) {
    if (wanted == gAwakeApplied) return;
    gAwakeApplied = wanted;
    if (wanted) {
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);
    } else {
        SetThreadExecutionState(ES_CONTINUOUS);
    }
}

bool wantsScreenAwake(PlayLayer* play) {
    if (!enabled("universal.keep-screen-awake") || !play) return false;
    const std::string mode = sSetting("universal.keep-screen-awake", "mode", "While Playing");
    if (mode == "Always") return true;
    if (mode == "While Playing") return true;
    if (mode == "In Practice") return play->m_isPracticeMode;
    return false;
}

void copyRisingEdges(PlayLayer* play) {
    const bool copyId = enabled("universal.copy-level-id");
    const bool copyName = enabled("universal.copy-level-name");
    const bool copyCreator = enabled("universal.copy-creator-name");
    const bool copySong = enabled("universal.copy-song-information");

    if (play && play->m_level) {
        GJGameLevel* level = play->m_level;
        if (copyId && !gPrevCopyId) {
            const std::string text = std::to_string(level->m_levelID.value());
            geode::utils::clipboard::write(text);
            status("Copied level ID " + text);
        }
        if (copyName && !gPrevCopyName) {
            geode::utils::clipboard::write(std::string(level->m_levelName));
            status("Copied level name");
        }
        if (copyCreator && !gPrevCopyCreator) {
            geode::utils::clipboard::write(std::string(level->m_creatorName));
            status("Copied creator name");
        }
        if (copySong && !gPrevCopySong) {
            const std::string text = "Song ID " + std::to_string(level->m_songID) +
                " / Audio Track " + std::to_string(level->m_audioTrack);
            geode::utils::clipboard::write(text);
            status("Copied song information");
        }
    }

    gPrevCopyId = copyId;
    gPrevCopyName = copyName;
    gPrevCopyCreator = copyCreator;
    gPrevCopySong = copySong;
}

} // namespace

} // namespace pulse::runtime::universaldetail

using namespace pulse::runtime;
using namespace pulse::runtime::universaldetail;

class $modify(PulseUniversalLayer, GJBaseGameLayer) {
    void update(float dt) {
        PlayLayer* play = PlayLayer::get();
        if (play && static_cast<GJBaseGameLayer*>(play) == this) {
            applyAwakeState(wantsScreenAwake(play));
            copyRisingEdges(play);
        } else {
            applyAwakeState(false);
            copyRisingEdges(nullptr);
        }
        GJBaseGameLayer::update(dt);
    }
};

class $modify(PulseUniversalPlayLayer, PlayLayer) {
    void onExit() {
        applyAwakeState(false);
        copyRisingEdges(nullptr);
        PlayLayer::onExit();
    }
};
