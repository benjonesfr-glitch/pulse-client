#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/EditorUI.hpp>

#include "app/PulseClient.hpp"
#include "ui/PulseOverlay.hpp"

using namespace geode::prelude;

namespace {

void queueOverlayRefresh() {
    geode::Loader::get()->queueInMainThread([] {
        pulse::PulseClient::get().ensureOverlay();
    });
}

} // namespace

// PlayLayer lifecycle: attempt start, deaths, completion, exit.
class $modify(PulsePlayLayer, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        pulse::PulseClient::get().onAttemptStart(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto& client = pulse::PulseClient::get();
        if (client.shouldBlockDeath()) {
            // No-Clip Practice: swallow the lethal collision entirely.
            return;
        }
        client.onPlayerDeath(this, player);
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        auto& client = pulse::PulseClient::get();
        const bool assisted = client.session().attemptActive() && client.session().attemptAssisted();
        client.onLevelComplete(this);
        if (assisted) {
            // Isolation: an assisted attempt must never reach GD's official
            // completion path (stats, progress saving, level unlock).
            return;
        }
        PlayLayer::levelComplete();
    }

    void onExit() {
        pulse::PulseClient::get().onLevelExit(this);
        PlayLayer::onExit();
    }
};

// Per-frame simulation clock + playback injection (before the game steps physics),
// and gameplay button capture (handleButton is non-virtual; Geode hooks it by address).
class $modify(PulseGameLayer, GJBaseGameLayer) {
    void update(float dt) {
        auto* play = PlayLayer::get();
        if (play && static_cast<GJBaseGameLayer*>(play) == this) {
            pulse::PulseClient::get().onAttemptTick(play, dt);
        }
        GJBaseGameLayer::update(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        auto& client = pulse::PulseClient::get();
        if (client.filterGameplayInput(down, button, isPlayer1)) {
            return;
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PulseMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        queueOverlayRefresh();
        return true;
    }
};

class $modify(PulsePauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto winSize = cocos2d::CCDirector::sharedDirector()->getWinSize();
        auto* label = cocos2d::CCLabelBMFont::create("PULSE", "goldFont.fnt");
        label->setScale(0.55f);
        auto* item = cocos2d::CCMenuItemSpriteExtra::create(label, this, menu_selector(PulsePauseLayer::onPulseButton));
        auto* menu = cocos2d::CCMenu::create();
        menu->addChild(item);
        menu->setPosition({winSize.width - 52.f, 24.f});
        menu->setID("pulse-pause-menu");
        this->addChild(menu, 100);
    }

    void onPulseButton(cocos2d::CCObject*) {
        auto& client = pulse::PulseClient::get();
        client.ensureOverlay();
        client.togglePanel();
    }
};

class $modify(PulseLevelEditorLayer, LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) return false;
        queueOverlayRefresh();
        return true;
    }
};

class $modify(PulseEditorUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        queueOverlayRefresh();
        return true;
    }
};
