#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

#include <algorithm>
#include <cstdint>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime::gameplaydetail {

namespace {

geode::ListenerHandle gKeyListener;
bool gListenerInstalled = false;

bool gDiedThisAttempt = false;
bool gWantPractice = false;
bool gWantRestart = false;
bool gPauseFired = false;
bool gLoopFired = false;

double levelPercent(PlayLayer* layer) {
    if (!layer) return 0.0;
    PlayerObject* player = layer->m_player1;
    if (!player) return 0.0;
    const float endX = layer->m_endXPosition;
    if (endX <= 1.0f) return 0.0;
    const double pct = static_cast<double>(player->getPositionX()) / static_cast<double>(endX) * 100.0;
    return std::clamp(pct, 0.0, 100.0);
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
}

void handleAutoPracticeOnReset(PlayLayer* layer, bool diedBeforeReset) {
    if (!layer || layer->m_isPracticeMode) return;
    if (!enabled("gameplay.auto-practice")) return;
    const std::string when = sSetting("gameplay.auto-practice", "when", "On Death");
    if (when == "On Death" && diedBeforeReset) gWantPractice = true;
    else if (when == "On Level Start") gWantPractice = true;
    else if (when == "On Restart" && !diedBeforeReset) gWantPractice = true;
}

} // namespace

} // namespace pulse::runtime::gameplaydetail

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

        if (enabled("gameplay.auto-pause-at-percentage") && !gPauseFired) {
            const double threshold = std::clamp(fSetting("gameplay.auto-pause-at-percentage", "percent", 50.0), 0.0, 100.0);
            if (levelPercent(play) >= threshold) {
                gPauseFired = true;
                play->pauseGame(false);
                return;
            }
        }

        if (enabled("gameplay.level-section-loop") && !gLoopFired) {
            const double endPercent = std::clamp(fSetting("gameplay.level-section-loop", "end-percent", 100.0), 0.0, 100.0);
            if (endPercent > 0.0 && levelPercent(play) >= endPercent) {
                gLoopFired = true;
                play->resetLevelFromStart();
                return;
            }
        }

        GJBaseGameLayer::update(dt);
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
        const double pct = levelPercent(this);
        if (enabled("gameplay.auto-restart-at-percentage")) {
            const double threshold = std::clamp(fSetting("gameplay.auto-restart-at-percentage", "percent", 25.0), 0.0, 100.0);
            if (pct < threshold) gWantRestart = true;
        }
        gDiedThisAttempt = true;
        PlayLayer::destroyPlayer(player, object);
    }
};

$on_mod(Loaded) {
    pulse::runtime::gameplaydetail::ensureListener();
}
