#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/general.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime::universaldetail {

namespace {

bool gAwakeApplied = false;

bool gPrevCopyId = false;
bool gPrevCopyName = false;
bool gPrevCopyCreator = false;
bool gPrevCopySong = false;

bool gCursorClipped = false;
bool gCursorHidden = false;

bool gTitleApplied = false;
bool gTitleHasOriginal = false;
std::string gOriginalTitle;
double gTitleRefreshTimer = 0.0;
float gSmoothedFps = 60.0f;

bool gFocusInit = false;
bool gPrevFocused = true;
bool gMinimizedForFocus = false;

bool gBgLimitWasThrottling = false;
double gLastFrameSeconds = 0.0;

double nowSeconds() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

HWND gameWindow() {
    static HWND cached = nullptr;
    if (cached && IsWindow(cached)) return cached;
    HWND found = nullptr;
    const DWORD pid = GetCurrentProcessId();
    EnumWindows([](HWND hwnd, LPARAM lParam) -> BOOL {
        DWORD windowPid = 0;
        GetWindowThreadProcessId(hwnd, &windowPid);
        if (windowPid == GetCurrentProcessId() && IsWindowVisible(hwnd)) {
            *reinterpret_cast<HWND*>(lParam) = hwnd;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    (void)pid;
    cached = found;
    return cached;
}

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
    if (!enabled("universal.keep-screen-awake")) return false;
    const std::string mode = sSetting("universal.keep-screen-awake", "mode", "While Playing");
    if (mode == "Always") return true;
    if (!play) return false;
    if (mode == "In Practice") return play->m_isPracticeMode;
    return true;
}

void copyRisingEdges(PlayLayer* play) {
    const bool copyId = enabled("universal.copy-level-id");
    const bool copyName = enabled("universal.copy-level-name");
    const bool copyCreator = enabled("universal.copy-creator-name");
    const bool copySong = enabled("universal.copy-song-information");

    if (play && play->m_level) {
        GJGameLevel* level = play->m_level;
        if (copyId && !gPrevCopyId) {
            std::string text = std::to_string(level->m_levelID.value());
            if (bSetting("universal.copy-level-id", "include-label", false)) text = "Level ID: " + text;
            geode::utils::clipboard::write(text);
            status("Copied level ID " + text);
        }
        if (copyName && !gPrevCopyName) {
            std::string text = std::string(level->m_levelName);
            if (bSetting("universal.copy-level-name", "include-id", false) &&
                !text.empty() && text != "(Unnamed)") {
                text += " [" + std::to_string(level->m_levelID.value()) + "]";
            }
            geode::utils::clipboard::write(text);
            status("Copied level name");
        }
        if (copyCreator && !gPrevCopyCreator) {
            std::string text = std::string(level->m_creatorName);
            if (bSetting("universal.copy-creator-name", "include-id", false) && !text.empty()) {
                text += " [" + std::to_string(level->m_userID.value()) + "]";
            }
            geode::utils::clipboard::write(text);
            status("Copied creator name");
        }
        if (copySong && !gPrevCopySong) {
            // GJGameLevel exposes the song ID and audio track only; the track
            // name/artist live in SongInfoObject and require an async lookup.
            const std::string fields = sSetting("universal.copy-song-information", "fields", "Name + ID");
            std::string text = "Song ID " + std::to_string(level->m_songID);
            if (fields == "Name") text = "Audio Track " + std::to_string(level->m_audioTrack);
            else if (fields == "Name + ID") text += " / Audio Track " + std::to_string(level->m_audioTrack);
            else text += " / Audio Track " + std::to_string(level->m_audioTrack) + " / Custom Song: " +
                (level->m_songID > 0 ? "Yes" : "No");
            geode::utils::clipboard::write(text);
            status("Copied song information");
        }
    }

    gPrevCopyId = copyId;
    gPrevCopyName = copyName;
    gPrevCopyCreator = copyCreator;
    gPrevCopySong = copySong;
}

void releaseCursorClip() {
    if (!gCursorClipped) return;
    ClipCursor(nullptr);
    gCursorClipped = false;
}

void applyCursorLock(PlayLayer* play, bool focused) {
    HWND hwnd = gameWindow();
    const bool moduleOn = enabled("universal.cursor-lock");
    if (!moduleOn || !play || !hwnd || !focused || play->m_isPaused) {
        releaseCursorClip();
        return;
    }
    const std::string mode = sSetting("universal.cursor-lock", "mode", "Window");
    RECT rect{};
    if (mode == "Center") {
        POINT center{};
        GetClientRect(hwnd, &rect);
        center.x = (rect.left + rect.right) / 2;
        center.y = (rect.top + rect.bottom) / 2;
        ClientToScreen(hwnd, &center);
        rect.left = center.x - 1;
        rect.right = center.x + 1;
        rect.top = center.y - 1;
        rect.bottom = center.y + 1;
    } else {
        GetClientRect(hwnd, &rect);
        POINT tl{rect.left, rect.top};
        POINT br{rect.right, rect.bottom};
        ClientToScreen(hwnd, &tl);
        ClientToScreen(hwnd, &br);
        rect.left = tl.x;
        rect.top = tl.y;
        rect.right = br.x;
        rect.bottom = br.y;
    }
    if (ClipCursor(&rect)) gCursorClipped = true;
}

void applyCursorVisibility() {
    const bool moduleOn = enabled("universal.cursor-visibility");
    bool wantHidden = false;
    if (moduleOn) {
        const std::string mode = sSetting("universal.cursor-visibility", "mode", "Auto");
        wantHidden = mode == "Always Hidden";
    }
    if (wantHidden && !gCursorHidden) {
        ShowCursor(FALSE);
        gCursorHidden = true;
    } else if (!wantHidden && gCursorHidden) {
        ShowCursor(TRUE);
        gCursorHidden = false;
    }
}

void applyWindowTitle(PlayLayer* play, float dt) {
    const bool moduleOn = enabled("universal.window-title-customization");
    HWND hwnd = gameWindow();
    if (!hwnd) return;

    if (!moduleOn) {
        if (gTitleApplied && gTitleHasOriginal) {
            SetWindowTextA(hwnd, gOriginalTitle.c_str());
        }
        gTitleApplied = false;
        gTitleHasOriginal = false;
        gTitleRefreshTimer = 0.0;
        return;
    }

    if (!gTitleHasOriginal) {
        char buffer[512];
        int len = GetWindowTextA(hwnd, buffer, static_cast<int>(sizeof(buffer)));
        if (len > 0) {
            gOriginalTitle.assign(buffer, static_cast<std::size_t>(len));
            gTitleHasOriginal = true;
        }
    }

    if (dt > 0.0f) {
        const float instant = 1.0f / std::max(0.0001f, dt);
        gSmoothedFps = gSmoothedFps * 0.9f + instant * 0.1f;
    }
    gTitleRefreshTimer -= static_cast<double>(dt);
    if (gTitleApplied && gTitleRefreshTimer > 0.0) return;
    gTitleRefreshTimer = 0.25;

    const std::string source = sSetting("universal.window-title-customization", "source", "Client + Level");
    std::string title;
    if (source == "Level Name") {
        if (play && play->m_level) title = std::string(play->m_level->m_levelName);
        else title = "Geometry Dash";
    } else if (source == "Custom Text") {
        title = "PULSE";
    } else {
        title = "PULSE";
        if (play && play->m_level) {
            title += " | ";
            title += std::string(play->m_level->m_levelName);
        }
    }
    if (bSetting("universal.window-title-customization", "show-fps", false)) {
        char fpsBuffer[32];
        std::snprintf(fpsBuffer, sizeof(fpsBuffer), " | %.0f FPS", static_cast<double>(gSmoothedFps));
        title += fpsBuffer;
    }
    SetWindowTextA(hwnd, title.c_str());
    gTitleApplied = true;
}

void applyFocusBehavior(PlayLayer* play, bool focused) {
    const bool wasFocused = gPrevFocused;
    gPrevFocused = focused;

    if (!focused && wasFocused) {
        if (enabled("universal.minimize-on-focus-loss")) {
            if (!bSetting("universal.minimize-on-focus-loss", "only-in-gameplay", false) || play) {
                HWND hwnd = gameWindow();
                if (hwnd) {
                    ShowWindow(hwnd, SW_MINIMIZE);
                    gMinimizedForFocus = true;
                }
            }
        }
    } else if (focused && !wasFocused) {
        gMinimizedForFocus = false;
    }

    if (focused) return;
    if (!enabled("universal.pause-on-focus-loss") || !play) return;
    if (play->m_isPaused) return;
    const std::string mode = sSetting("universal.pause-on-focus-loss", "mode", "Pause");
    if (mode == "Do Nothing") return;
    if (mode == "Pause In Practice Only" && !play->m_isPracticeMode) return;
    play->pauseGame(false);
}

void applyBackgroundFpsLimit(bool focused) {
    if (focused || !enabled("universal.background-fps-limit")) {
        gBgLimitWasThrottling = false;
        return;
    }
    const int fps = std::clamp(iSetting("universal.background-fps-limit", "fps", 30), 1, 240);
    const double target = 1.0 / static_cast<double>(fps);
    const double now = nowSeconds();
    if (gBgLimitWasThrottling && gLastFrameSeconds > 0.0) {
        const double elapsed = now - gLastFrameSeconds;
        const double remaining = target - elapsed;
        if (remaining > 0.001) {
            const DWORD ms = static_cast<DWORD>(std::min(remaining * 1000.0, 100.0));
            if (ms > 0) Sleep(ms);
        }
    }
    gLastFrameSeconds = now;
    gBgLimitWasThrottling = true;
}

void restoreAll() {
    applyAwakeState(false);
    releaseCursorClip();
    if (gCursorHidden) {
        ShowCursor(TRUE);
        gCursorHidden = false;
    }
    HWND hwnd = gameWindow();
    if (hwnd && gTitleApplied && gTitleHasOriginal) {
        SetWindowTextA(hwnd, gOriginalTitle.c_str());
    }
    gTitleApplied = false;
    gTitleHasOriginal = false;
    gBgLimitWasThrottling = false;
}

} // namespace

} // namespace pulse::runtime::universaldetail

using namespace pulse::runtime;
using namespace pulse::runtime::universaldetail;

class $modify(PulseUniversalLayer, GJBaseGameLayer) {
    void update(float dt) {
        PlayLayer* play = PlayLayer::get();
        const bool isLive = play && static_cast<GJBaseGameLayer*>(play) == this;
        HWND hwnd = gameWindow();
        const bool focused = !hwnd || GetForegroundWindow() == hwnd;

        if (isLive) {
            applyAwakeState(wantsScreenAwake(play));
            copyRisingEdges(play);
            applyCursorLock(play, focused);
            applyFocusBehavior(play, focused);
            applyBackgroundFpsLimit(focused);
        } else {
            applyCursorLock(nullptr, false);
            copyRisingEdges(nullptr);
            gBgLimitWasThrottling = false;
        }
        applyCursorVisibility();
        applyWindowTitle(isLive ? play : nullptr, dt);

        GJBaseGameLayer::update(dt);
    }
};

class $modify(PulseUniversalPlayLayer, PlayLayer) {
    void onExit() {
        restoreAll();
        copyRisingEdges(nullptr);
        PlayLayer::onExit();
    }
};

class $modify(PulseUniversalPauseLayer, PauseLayer) {
    void keyDown(cocos2d::enumKeyCodes key, double timestamp) {
        // F2 jumps straight from the pause screen into the level editor when
        // quick editor access is enabled for hotkey or both.
        if (enabled("universal.quick-editor-access")) {
            const std::string mode = sSetting("universal.quick-editor-access", "mode", "Both");
            if ((mode == "Hotkey" || mode == "Both") && static_cast<int>(key) == 0x71) {
                this->goEdit();
                return;
            }
        }
        PauseLayer::keyDown(key, timestamp);
    }
};
