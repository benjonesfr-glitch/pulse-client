#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime::practicedetail {

namespace {

geode::ListenerHandle gToggleKeyListener;
bool gListenerInstalled = false;
bool gModShift = false;
bool gModCtrl = false;
bool gModAlt = false;

bool gToggleOn = false;
bool gToggleInit = false;
int gIgnoredDeaths = 0;
int gInvincibleHitsLeft = -1;
bool gNoclipLockedOut = false;

void ensureListener() {
    if (gListenerInstalled) return;
    gListenerInstalled = true;
    gToggleKeyListener = geode::KeyboardInputEvent().listen([](geode::KeyboardInputData& data) {
        const auto mods = static_cast<std::uint8_t>(data.modifiers);
        gModShift = (mods & 1u) != 0;
        gModCtrl = (mods & 2u) != 0;
        gModAlt = (mods & 4u) != 0;

        const bool release = data.action == geode::KeyboardInputData::Action::Release;
        const bool repeat = data.action == geode::KeyboardInputData::Action::Repeat;
        if (release || repeat) return;
        if (!pulse::runtime::enabled("practice.toggle-noclip")) return;

        if (!gToggleInit) {
            gToggleOn = pulse::runtime::sSetting("practice.toggle-noclip", "initial-state", "Off") == "On";
            gToggleInit = true;
        }
        const std::string key = pulse::runtime::sSetting("practice.toggle-noclip", "key", "N");
        const int code = static_cast<int>(data.key);
        const bool isN = key == "N" && (code == 0x4E || code == 0x6E);
        const bool isF1 = key == "F1" && code == 0x70;
        if (isN || isF1) gToggleOn = !gToggleOn;
    });
}

bool holdKeyActive(std::string const& key) {
    if (key == "Shift") return gModShift;
    if (key == "Ctrl") return gModCtrl;
    if (key == "Alt") return gModAlt;
    return false;
}

double levelPercent(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return 0.0;
    const float endX = layer->m_endXPosition;
    if (endX <= 1.0f) return 0.0;
    const double pct = static_cast<double>(player->getPositionX()) / static_cast<double>(endX) * 100.0;
    return std::clamp(pct, 0.0, 100.0);
}

bool playerSelected(PlayLayer* layer, PlayerObject* player) {
    if (!enabled("practice.noclip-selected-players")) return true;
    const std::string choice = sSetting("practice.noclip-selected-players", "players", "Both");
    if (choice == "Both") return true;
    if (choice == "Player 1") return player == layer->m_player1;
    if (choice == "Player 2") return player == layer->m_player2;
    return true;
}

bool sectionSelected(PlayLayer* layer, PlayerObject* player) {
    if (!enabled("practice.noclip-selected-sections")) return true;
    const double pct = levelPercent(layer, player);
    const double from = std::clamp(fSetting("practice.noclip-selected-sections", "from-percent", 0.0), 0.0, 100.0);
    const double to = std::clamp(fSetting("practice.noclip-selected-sections", "to-percent", 100.0), 0.0, 100.0);
    return pct >= std::min(from, to) && pct <= std::max(from, to);
}

bool noclipSourcesActive(PlayLayer* layer, PlayerObject* player) {
    if (enabled("practice.noclip")) return true;
    if (enabled("practice.hold-to-noclip") && holdKeyActive(sSetting("practice.hold-to-noclip", "key", "Shift"))) return true;
    if (enabled("practice.toggle-noclip")) {
        if (!gToggleInit) {
            gToggleOn = sSetting("practice.toggle-noclip", "initial-state", "Off") == "On";
            gToggleInit = true;
        }
        if (gToggleOn) return true;
    } else {
        gToggleInit = false;
    }
    (void)layer;
    (void)player;
    return false;
}

bool shouldBlockDeath(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return false;
    if (!layer->m_player1) return false; // not a live gameplay layer (editor preview, etc.)

    // noclip-managed paths (base practice.noclip plus its section/player/limit qualifiers).
    if (noclipSourcesActive(layer, player)) {
        if (gNoclipLockedOut) return false;
        if (!playerSelected(layer, player)) return false;
        if (!sectionSelected(layer, player)) return false;

        if (enabled("practice.noclip-death-limit")) {
            const int limit = std::clamp(iSetting("practice.noclip-death-limit", "limit", 3), 1, 100);
            if (gIgnoredDeaths >= limit) {
                gNoclipLockedOut = true;
                gIgnoredDeaths = 0;
                return false;
            }
        }
        ++gIgnoredDeaths;
        return true;
    }

    // Invincible practice player is independent of noclip.
    if (enabled("practice.invincible-practice-player")) {
        const std::string lives = sSetting("practice.invincible-practice-player", "lives", "Unlimited");
        if (lives == "Unlimited") return true;
        if (gInvincibleHitsLeft < 0) gInvincibleHitsLeft = std::max(1, std::atoi(lives.c_str()));
        if (gInvincibleHitsLeft > 0) {
            --gInvincibleHitsLeft;
            return true;
        }
    }
    return false;
}

void resetAttemptState() {
    gIgnoredDeaths = 0;
    gInvincibleHitsLeft = -1;
    gNoclipLockedOut = false;
}

} // namespace

} // namespace pulse::runtime::practicedetail

using namespace pulse::runtime;
using namespace pulse::runtime::practicedetail;

class $modify(PulsePracticeDeathLayer, PlayLayer) {
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (shouldBlockDeath(this, player)) {
            // Swallow the lethal collision; the attempt stays latched assisted by
            // the module classification (Yellow/Orange).
            return;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void resetLevel() {
        resetAttemptState();
        PlayLayer::resetLevel();
    }
};

$on_mod(Loaded) {
    pulse::runtime::practicedetail::ensureListener();
}
