#include "runtime/RuntimeSupport.hpp"
#include "runtime/GameplayRuntime.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime::gameplaydetail {

namespace {

geode::ListenerHandle gKeyListener;
bool gListenerInstalled = false;

bool gDiedThisAttempt = false;
bool gWantPractice = false;
bool gWantRestart = false;
bool gWantPauseFromThreshold = false;
bool gPauseFired = false;
bool gLoopFired = false;
int gLoopCount = 0;
bool gLoopModulePrev = false;

bool gRetryPending = false;
double gRetryTimer = 0.0;
double gRetryDelay = 0.0;

double gSessionSeconds = 0.0;
double gLevelSeconds = 0.0;

bool gDeathFreeze = false;
bool gDeathFreezeUntilInput = false;
double gDeathFreezeRemaining = 0.0;

bool gFocusPaused = false;
bool gPrevFocused = true;
bool gFocusInit = false;

double percentOf(PlayLayer* layer) {
    if (!layer) return 0.0;
    PlayerObject* player = layer->m_player1;
    if (!player) return 0.0;
    const float endX = layer->m_endXPosition;
    if (endX <= 1.0f) return 0.0;
    const double pct = static_cast<double>(player->getPositionX()) / static_cast<double>(endX) * 100.0;
    return std::clamp(pct, 0.0, 100.0);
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

bool windowFocused() {
    HWND hwnd = gameWindow();
    if (!hwnd) return true;
    return GetForegroundWindow() == hwnd;
}

int keyCodeForChoice(std::string const& key) {
    if (key == "R") return 0x52;
    if (key == "Q") return 0x51;
    if (key == "P") return 0x50;
    if (key == "Escape") return 0x1B;
    if (key == "Space") return 0x20;
    return 0;
}

void ensureListener() {
    if (gListenerInstalled) return;
    gListenerInstalled = true;
    gKeyListener = geode::KeyboardInputEvent().listen([](geode::KeyboardInputData& data) {
        const bool release = data.action == geode::KeyboardInputData::Action::Release;
        const bool repeat = data.action == geode::KeyboardInputData::Action::Repeat;
        if (release || repeat) return;
        if (pulse::PulseClient::get().panelOpen()) return;

        PlayLayer* play = PlayLayer::get();
        if (!play) return;

        const int code = static_cast<int>(data.key);

        if (pulse::runtime::enabled("gameplay.quick-pause")) {
            const int want = keyCodeForChoice(pulse::runtime::sSetting("gameplay.quick-pause", "key", "P"));
            if (want != 0 && code == want) {
                if (play->m_isPaused) play->resume();
                else play->pauseGame(false);
                return;
            }
        }
        if (pulse::runtime::enabled("gameplay.quick-restart")) {
            const int want = keyCodeForChoice(pulse::runtime::sSetting("gameplay.quick-restart", "key", "R"));
            if (want != 0 && code == want) {
                play->resetLevelFromStart();
                return;
            }
        }
        if (pulse::runtime::enabled("gameplay.quick-exit")) {
            const int want = keyCodeForChoice(pulse::runtime::sSetting("gameplay.quick-exit", "key", "Q"));
            if (want != 0 && code == want) {
                play->onQuit();
            }
        }
    });
}

void resetAttemptFlags() {
    gDiedThisAttempt = false;
    gWantPractice = false;
    gWantRestart = false;
    gPauseFired = false;
    gLoopFired = false;
    gRetryPending = false;
    gRetryTimer = 0.0;
    gDeathFreeze = false;
    gDeathFreezeUntilInput = false;
    gDeathFreezeRemaining = 0.0;
}

void handleAutoPracticeOnReset(PlayLayer* layer, bool diedBeforeReset) {
    if (!layer || layer->m_isPracticeMode) return;
    if (!enabled("gameplay.auto-practice")) return;
    const std::string when = sSetting("gameplay.auto-practice", "when", "On Death");
    if (when == "On Death" && diedBeforeReset) gWantPractice = true;
    else if (when == "On Level Start") gWantPractice = true;
    else if (when == "On Restart" && !diedBeforeReset) gWantPractice = true;
}

void updateDisplayLabels(PlayLayer* layer, double pct) {
    if (enabled("gameplay.accurate-percentage-display") && layer->m_percentageLabel) {
        const std::string precision = sSetting("gameplay.accurate-percentage-display", "precision", "0.01%");
        char buffer[32];
        if (precision == "0.01%") std::snprintf(buffer, sizeof(buffer), "%.2f%%", pct);
        else if (precision == "0.1%") std::snprintf(buffer, sizeof(buffer), "%.1f%%", pct);
        else std::snprintf(buffer, sizeof(buffer), "%.0f%%", pct);
        layer->m_percentageLabel->setString(buffer);
    }
    if (enabled("gameplay.reset-attempt-counter-display") && layer->m_attemptLabel) {
        const int offset = iSetting("gameplay.reset-attempt-counter-display", "display-offset", 0);
        const int shown = layer->m_attempts + offset;
        if (shown <= 0 && bSetting("gameplay.reset-attempt-counter-display", "hide-when-zero", false)) {
            layer->m_attemptLabel->setVisible(false);
        } else {
            layer->m_attemptLabel->setVisible(true);
            layer->m_attemptLabel->setString(std::to_string(shown).c_str());
        }
    }
}

} // namespace

void fillSnapshot(gameplay::GameplaySnapshot& out) {
    PlayLayer* layer = PlayLayer::get();
    out.active = layer != nullptr && layer->m_player1 != nullptr;
    if (layer) {
        out.currentPercent = percentOf(layer);
        out.attemptTime = layer->m_attemptTime;
        out.bestAttemptTime = layer->m_bestAttemptTime;
        out.levelTime = gLevelSeconds;
        out.attempts = layer->m_attempts;
        out.practiceMode = layer->m_isPracticeMode;
    }
    out.sessionSeconds = gSessionSeconds;
    out.loopCount = gLoopCount;
    out.retryPending = gRetryPending;
}

void resetSessionTimerImpl() {
    gSessionSeconds = 0.0;
    gLevelSeconds = 0.0;
}

} // namespace pulse::runtime::gameplaydetail

namespace pulse::runtime::gameplay {

GameplaySnapshot snapshot() {
    GameplaySnapshot s;
    gameplaydetail::fillSnapshot(s);
    return s;
}

void resetSessionTimer() {
    gameplaydetail::resetSessionTimerImpl();
}

} // namespace pulse::runtime::gameplay

using namespace pulse::runtime;
using namespace pulse::runtime::gameplaydetail;

class $modify(PulseGameplayLayer, GJBaseGameLayer) {
    void update(float dt) {
        ensureListener();
        PlayLayer* play = PlayLayer::get();
        if (!play || static_cast<GJBaseGameLayer*>(play) != this || dt <= 0.0f) {
            GJBaseGameLayer::update(dt);
            return;
        }

        const double pct = percentOf(play);
        gSessionSeconds += static_cast<double>(dt);
        gLevelSeconds += static_cast<double>(dt);

        // Freeze-on-death: hold the simulation for the configured window (or
        // until the next gameplay press) before the respawn/retry proceeds.
        if (gDeathFreeze) {
            if (gDeathFreezeUntilInput) {
                return;
            }
            gDeathFreezeRemaining -= static_cast<double>(dt);
            if (gDeathFreezeRemaining > 0.0) return;
            gDeathFreeze = false;
        }

        if (gRetryPending) {
            gRetryTimer += static_cast<double>(dt);
            if (gRetryTimer >= gRetryDelay) {
                gRetryPending = false;
                play->resetLevelFromStart();
                return;
            }
        }

        if (gWantPractice) {
            gWantPractice = false;
            if (!play->m_isPracticeMode) {
                play->togglePracticeMode(true);
                return;
            }
        }

        if (gWantRestart) {
            gWantRestart = false;
            play->resetLevelFromStart();
            return;
        }

        if (gWantPauseFromThreshold) {
            gWantPauseFromThreshold = false;
            play->pauseGame(false);
            return;
        }

        if (enabled("gameplay.auto-pause") && sSetting("gameplay.auto-pause", "trigger", "On Focus Loss") == "On Focus Loss") {
            const bool focused = windowFocused();
            if (gFocusInit && gPrevFocused && !focused && !play->m_isPaused) {
                gFocusPaused = true;
                play->pauseGame(false);
                gPrevFocused = focused;
                return;
            }
            gPrevFocused = focused;
            gFocusInit = true;
        } else {
            gPrevFocused = windowFocused();
            gFocusInit = true;
            gFocusPaused = false;
        }

        if (enabled("gameplay.auto-pause-at-percentage")) {
            const double threshold = std::clamp(fSetting("gameplay.auto-pause-at-percentage", "percent", 50.0), 0.0, 100.0);
            const bool once = bSetting("gameplay.auto-pause-at-percentage", "once-per-attempt", true);
            if (!once && pct < threshold) gPauseFired = false;
            if (!gPauseFired && pct >= threshold) {
                gPauseFired = true;
                play->pauseGame(false);
                return;
            }
        }

        if (enabled("gameplay.level-section-loop")) {
            const double startPercent = std::clamp(fSetting("gameplay.level-section-loop", "start-percent", 0.0), 0.0, 100.0);
            const double endPercent = std::clamp(fSetting("gameplay.level-section-loop", "end-percent", 100.0), 0.0, 100.0);
            const int repeats = std::clamp(iSetting("gameplay.level-section-loop", "repeats", 5), 1, 100);
            if (pct < std::min(startPercent, endPercent)) gLoopFired = false;
            if (!gLoopFired && endPercent > 0.0 && pct >= endPercent && pct >= startPercent) {
                gLoopFired = true;
                ++gLoopCount;
                if (gLoopCount < repeats) {
                    play->resetLevelFromStart();
                    return;
                }
                gLoopCount = 0;
                gLoopFired = false;
            }
        }
        const bool loopOn = enabled("gameplay.level-section-loop");
        if (loopOn && !gLoopModulePrev) gLoopCount = 0;
        if (!loopOn) {
            gLoopCount = 0;
            gLoopFired = false;
        }
        gLoopModulePrev = loopOn;

        updateDisplayLabels(play, pct);

        GJBaseGameLayer::update(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        if (down && gDeathFreeze && gDeathFreezeUntilInput) {
            gDeathFreeze = false;
            gDeathFreezeUntilInput = false;
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PulseGameplayPlayLayer, PlayLayer) {
    void resetLevel() {
        const bool diedBeforeReset = gDiedThisAttempt;
        resetAttemptFlags();
        PlayLayer::resetLevel();
        handleAutoPracticeOnReset(this, diedBeforeReset);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        const double pct = percentOf(this);

        if (enabled("gameplay.auto-restart-at-percentage")) {
            const double threshold = std::clamp(fSetting("gameplay.auto-restart-at-percentage", "percent", 25.0), 0.0, 100.0);
            if (pct < threshold) {
                if (sSetting("gameplay.auto-restart-at-percentage", "mode", "Restart") == "Pause") gWantPauseFromThreshold = true;
                else gWantRestart = true;
            }
        }

        if (enabled("gameplay.auto-retry") || enabled("gameplay.instant-retry")) {
            gRetryPending = true;
            gRetryTimer = 0.0;
            gRetryDelay = enabled("gameplay.instant-retry") ? 0.0 : std::clamp(fSetting("gameplay.auto-retry", "delay", 0.35), 0.0, 2.0);
        }

        if (enabled("gameplay.freeze-on-death")) {
            const std::string duration = sSetting("gameplay.freeze-on-death", "duration", "Until Input");
            gDeathFreeze = true;
            if (duration == "0.5s") { gDeathFreezeUntilInput = false; gDeathFreezeRemaining = 0.5; }
            else if (duration == "1.0s") { gDeathFreezeUntilInput = false; gDeathFreezeRemaining = 1.0; }
            else if (duration == "2.0s") { gDeathFreezeUntilInput = false; gDeathFreezeRemaining = 2.0; }
            else { gDeathFreezeUntilInput = true; gDeathFreezeRemaining = 0.0; }
        }

        if (enabled("gameplay.auto-pause") && sSetting("gameplay.auto-pause", "trigger", "On Focus Loss") == "On Death") {
            gWantPauseFromThreshold = true;
        }

        if (enabled("gameplay.disable-death-animation") && player) {
            player->setVisible(false);
        }

        gDiedThisAttempt = true;
        PlayLayer::destroyPlayer(player, object);
    }

    void onExit() {
        gDeathFreeze = false;
        gRetryPending = false;
        gDeathFreezeUntilInput = false;
        PlayLayer::onExit();
    }
};

$on_mod(Loaded) {
    pulse::runtime::gameplaydetail::ensureListener();
}
