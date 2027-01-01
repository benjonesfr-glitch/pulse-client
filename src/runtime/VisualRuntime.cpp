#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime::visualdetail {

namespace {

struct PaletteEntry {
    const char* name;
    cocos2d::ccColor3B color;
};

constexpr std::array<PaletteEntry, 11> kPalette = {{
    {"White", {255, 255, 255}},
    {"Red", {255, 60, 60}},
    {"Orange", {255, 150, 40}},
    {"Yellow", {255, 230, 60}},
    {"Green", {80, 220, 100}},
    {"Mint", {90, 240, 190}},
    {"Cyan", {60, 220, 255}},
    {"Blue", {70, 130, 255}},
    {"Violet", {170, 90, 255}},
    {"Pink", {255, 110, 200}},
    {"Default", {255, 255, 255}},
}};

cocos2d::ccColor3B paletteColor(std::string const& name) {
    for (auto const& entry : kPalette) {
        if (name == entry.name) return entry.color;
    }
    return kPalette.back().color;
}

unsigned char toByte(double value01) {
    const double clamped = std::clamp(value01, 0.0, 1.0);
    return static_cast<unsigned char>(std::lround(clamped * 255.0));
}

cocos2d::ccColor3B hsvColor(double h, double s, double v) {
    h = std::fmod(h, 1.0);
    if (h < 0.0) h += 1.0;
    const double sector = h * 6.0;
    const int index = static_cast<int>(std::floor(sector)) % 6;
    const double f = sector - std::floor(sector);
    const double p = v * (1.0 - s);
    const double q = v * (1.0 - f * s);
    const double t = v * (1.0 - (1.0 - f) * s);
    double r = 0.0, g = 0.0, b = 0.0;
    switch (index) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return {toByte(r), toByte(g), toByte(b)};
}

// ---------------------------------------------------------------------------
// Color cycling clock
// ---------------------------------------------------------------------------
double gClock = 0.0;

double patternHue(double clock, double speed, int slot) {
    const std::string pattern = sSetting("cosmetic.color-cycling", "pattern", "Hue Sweep");
    if (pattern == "Random") {
        const double step = std::floor(clock * speed * 3.0);
        const double value = std::fmod(step * 0.61803398875 + static_cast<double>(slot) * 0.37, 1.0);
        return value < 0.0 ? value + 1.0 : value;
    }
    if (pattern == "Palette") {
        static constexpr std::array<double, 8> hues = {0.0, 0.08, 0.16, 0.33, 0.5, 0.58, 0.75, 0.9};
        const int step = static_cast<int>(std::floor(clock * speed * 2.0));
        return hues[static_cast<std::size_t>((step % 8 + 8) % 8)];
    }
    return clock * speed * 0.15 + static_cast<double>(slot) * 0.12;
}

// ---------------------------------------------------------------------------
// Player state backups
// ---------------------------------------------------------------------------
struct SpriteScaleState {
    cocos2d::CCNode* node = nullptr;
    float base = 1.0f;
    float applied = 0.0f;
    bool hasBase = false;
};

constexpr std::size_t kScaledSpriteCount = 7;

struct PlayerSlot {
    PlayerObject* player = nullptr;
    bool colorsSaved = false;
    cocos2d::ccColor3B savedPrimary{255, 255, 255};
    cocos2d::ccColor3B savedSecondary{255, 255, 255};
    bool opacitySaved = false;
    unsigned char savedOpacity = 255;
    bool waveHidden = false;
    bool trailSaved = false;
    unsigned char savedTrailOpacity = 255;
    cocos2d::ccColor3B savedTrailColor{255, 255, 255};
    std::array<SpriteScaleState, kScaledSpriteCount> scales{};
};

std::array<PlayerSlot, 2> gSlots{};

std::array<cocos2d::CCNode*, kScaledSpriteCount> playerSpriteNodes(PlayerObject* p) {
    return {p->m_iconSprite, p->m_iconSpriteSecondary, p->m_iconGlow,
            p->m_vehicleSprite, p->m_vehicleSpriteSecondary, p->m_vehicleGlow,
            p->m_birdVehicle};
}

PlayerSlot& syncSlot(int index, PlayerObject* player) {
    PlayerSlot& slot = gSlots[static_cast<std::size_t>(index)];
    if (slot.player != player) {
        slot = PlayerSlot{};
        slot.player = player;
    }
    return slot;
}

void restorePlayerColors(PlayerSlot& slot) {
    if (!slot.colorsSaved || !slot.player) return;
    slot.player->setColor(slot.savedPrimary);
    slot.player->setSecondColor(slot.savedSecondary);
    slot.colorsSaved = false;
}

void applyPlayerColors(PlayerSlot& slot, cocos2d::ccColor3B primary, cocos2d::ccColor3B secondary) {
    if (!slot.player) return;
    if (!slot.colorsSaved) {
        slot.savedPrimary = slot.player->m_playerColor1;
        slot.savedSecondary = slot.player->m_playerColor2;
        slot.colorsSaved = true;
    }
    slot.player->setColor(primary);
    slot.player->setSecondColor(secondary);
}

void restorePlayerOpacity(PlayerSlot& slot) {
    if (!slot.opacitySaved || !slot.player) return;
    slot.player->setOpacity(slot.savedOpacity);
    slot.opacitySaved = false;
}

void applyPlayerOpacity(PlayerSlot& slot, unsigned char opacity) {
    if (!slot.player) return;
    if (!slot.opacitySaved) {
        slot.savedOpacity = slot.player->getOpacity();
        slot.opacitySaved = true;
    }
    slot.player->setOpacity(opacity);
}

void restorePlayerScale(PlayerSlot& slot) {
    if (!slot.player) return;
    const auto nodes = playerSpriteNodes(slot.player);
    for (std::size_t i = 0; i < kScaledSpriteCount; ++i) {
        SpriteScaleState& state = slot.scales[i];
        cocos2d::CCNode* node = nodes[i];
        if (state.hasBase && node && state.node == node && node->getScale() == state.applied) {
            node->setScale(state.base);
        }
        state = SpriteScaleState{};
    }
}

void applyPlayerScale(PlayerSlot& slot, float factor) {
    if (!slot.player) return;
    const auto nodes = playerSpriteNodes(slot.player);
    for (std::size_t i = 0; i < kScaledSpriteCount; ++i) {
        cocos2d::CCNode* node = nodes[i];
        SpriteScaleState& state = slot.scales[i];
        if (!node) {
            state = SpriteScaleState{};
            continue;
        }
        if (state.node != node) {
            state = SpriteScaleState{};
            state.node = node;
        }
        const float current = node->getScale();
        if (!state.hasBase || current != state.applied) {
            state.base = current;
            state.hasBase = true;
        }
        const float desired = state.base * factor;
        if (current != desired) node->setScale(desired);
        state.applied = desired;
    }
}

void restoreWaveTrail(PlayerSlot& slot) {
    if (slot.waveHidden && slot.player && slot.player->m_waveTrail) {
        slot.player->m_waveTrail->setVisible(true);
    }
    slot.waveHidden = false;
}

// ---------------------------------------------------------------------------
// Background / ground color backups (per active game layer)
// ---------------------------------------------------------------------------
GJBaseGameLayer* gBgOwner = nullptr;
bool gBgSaved = false;
cocos2d::ccColor3B gBgSavedColor{0, 0, 0};
bool gGroundSaved = false;
cocos2d::ccColor3B gGroundSaved1{0, 0, 0};
cocos2d::ccColor3B gGroundSaved2{0, 0, 0};

void syncBgOwner(GJBaseGameLayer* layer) {
    if (gBgOwner == layer) return;
    // A new game layer means the previous one is gone; its colors went with it.
    gBgOwner = layer;
    gBgSaved = false;
    gGroundSaved = false;
}

void restoreBg(GJBaseGameLayer* layer) {
    if (!layer || gBgOwner != layer) return;
    if (gBgSaved && layer->m_background) {
        layer->m_background->setColor(gBgSavedColor);
    }
    gBgSaved = false;
}

void applyBg(GJBaseGameLayer* layer, cocos2d::ccColor3B color) {
    if (!layer || !layer->m_background) return;
    if (!gBgSaved) {
        gBgSavedColor = layer->m_background->getColor();
        gBgSaved = true;
    }
    layer->m_background->setColor(color);
}

void restoreGround(GJBaseGameLayer* layer) {
    if (!layer || gBgOwner != layer) return;
    if (gGroundSaved && layer->m_groundLayer) {
        layer->m_groundLayer->updateGround01Color(gGroundSaved1);
        layer->m_groundLayer->updateGround02Color(gGroundSaved2);
        if (layer->m_groundLayer2) {
            layer->m_groundLayer2->updateGround01Color(gGroundSaved1);
            layer->m_groundLayer2->updateGround02Color(gGroundSaved2);
        }
    }
    gGroundSaved = false;
}

void applyGround(GJBaseGameLayer* layer, cocos2d::ccColor3B color) {
    if (!layer || !layer->m_groundLayer) return;
    if (!gGroundSaved) {
        gGroundSaved1 = layer->m_groundLayer->m_ground1Sprite
            ? layer->m_groundLayer->m_ground1Sprite->getColor()
            : cocos2d::ccColor3B{255, 255, 255};
        gGroundSaved2 = layer->m_groundLayer->m_ground2Sprite
            ? layer->m_groundLayer->m_ground2Sprite->getColor()
            : cocos2d::ccColor3B{255, 255, 255};
        gGroundSaved = true;
    }
    layer->m_groundLayer->updateGround01Color(color);
    layer->m_groundLayer->updateGround02Color(color);
    if (layer->m_groundLayer2) {
        layer->m_groundLayer2->updateGround01Color(color);
        layer->m_groundLayer2->updateGround02Color(color);
    }
}

// ---------------------------------------------------------------------------
// Screen tint overlay (retained, re-parented onto the running scene)
// ---------------------------------------------------------------------------
cocos2d::CCLayerColor* gTint = nullptr;

void ensureTint() {
    if (gTint) return;
    gTint = cocos2d::CCLayerColor::create(cocos2d::ccColor4B{0, 0, 0, 0});
    if (gTint) gTint->retain();
}

void detachTint() {
    if (gTint && gTint->getParent()) {
        gTint->removeFromParentAndCleanup(false);
    }
}

void updateTint(cocos2d::CCScene* scene) {
    const bool active = enabled("cosmetic.screen-tint") && bSetting("cosmetic.screen-tint", "enabled", false);
    if (!active || !scene) {
        if (gTint && gTint->getParent()) gTint->removeFromParentAndCleanup(false);
        return;
    }
    ensureTint();
    if (!gTint) return;

    if (gTint->getParent() != scene) {
        if (gTint->getParent()) gTint->removeFromParentAndCleanup(false);
        scene->addChild(gTint, 99980);
    }
    const auto size = cocos2d::CCDirector::sharedDirector()->getWinSize();
    gTint->setContentSize(size);
    const cocos2d::ccColor3B base = paletteColor(sSetting("cosmetic.screen-tint", "color", "Blue"));
    gTint->setColor(base);
    const double opacity = std::clamp(fSetting("cosmetic.screen-tint", "opacity", 0.1), 0.02, 0.6);
    gTint->setOpacity(toByte(opacity));
}

// ---------------------------------------------------------------------------
// Trail override
// ---------------------------------------------------------------------------
void updateTrails(PlayerSlot& slot, int index, double clock, cocos2d::ccColor3B playerPrimary) {
    PlayerObject* player = slot.player;
    if (!player) return;
    const bool trailChanger = enabled("cosmetic.trail-changer");
    const bool cycleModule = enabled("cosmetic.color-cycling");
    const bool cycleTrail = cycleModule && bSetting("cosmetic.color-cycling", "cycle-trail", false);
    cocos2d::CCMotionStreak* trail = player->m_regularTrail;

    bool tint = false;
    cocos2d::ccColor3B color = playerPrimary;
    double opacity = -1.0;

    if (trailChanger && bSetting("cosmetic.trail-changer", "override", false)) {
        const std::string mode = sSetting("cosmetic.trail-changer", "color-mode", "Default");
        if (mode == "Player") {
            tint = true;
        } else if (mode == "Custom") {
            tint = true;
            color = paletteColor(sSetting("cosmetic.trail-changer", "color", "Player"));
        } else if (mode == "Gradient" || mode == "Rainbow") {
            tint = true;
            color = hsvColor(clock * 0.35 + static_cast<double>(index) * 0.15, 0.9, 1.0);
        }
        if (tint) {
            opacity = std::clamp(fSetting("cosmetic.trail-changer", "opacity", 1.0), 0.1, 1.0);
        }
    }
    if (!tint && cycleTrail) {
        tint = true;
        const double speed = std::clamp(fSetting("cosmetic.color-cycling", "speed", 0.5), 0.1, 5.0);
        color = hsvColor(patternHue(clock, speed, index + 2), 0.9, 1.0);
    }

    if (!trail) return;
    if (tint) {
        if (!slot.trailSaved) {
            slot.savedTrailColor = trail->getColor();
            slot.savedTrailOpacity = trail->getOpacity();
            slot.trailSaved = true;
        }
        trail->tintWithColor(color);
        if (opacity >= 0.0) trail->setOpacity(toByte(opacity));
    } else if (slot.trailSaved) {
        trail->tintWithColor(slot.savedTrailColor);
        trail->setOpacity(slot.savedTrailOpacity);
        slot.trailSaved = false;
    }
}

void updateWaveTrail(PlayerSlot& slot) {
    PlayerObject* player = slot.player;
    if (!player || !player->m_waveTrail) {
        slot.waveHidden = false;
        return;
    }
    const bool wantHide = enabled("cosmetic.wave-trail") && bSetting("cosmetic.wave-trail", "hide", false);
    if (wantHide && !slot.waveHidden) {
        player->m_waveTrail->setVisible(false);
        slot.waveHidden = true;
    } else if (!wantHide && slot.waveHidden) {
        player->m_waveTrail->setVisible(true);
        slot.waveHidden = false;
    }
}

void applyToPlayer(int index, GJBaseGameLayer* layer, float /*dt*/, double clock) {
    PlayerObject* player = index == 0 ? layer->m_player1 : layer->m_player2;
    PlayerSlot& slot = syncSlot(index, player);
    if (!player) return;

    const bool colorModule = enabled("cosmetic.color-cycling");
    const bool cyclePlayer = colorModule && bSetting("cosmetic.color-cycling", "cycle-player", true);
    const double speed = std::clamp(fSetting("cosmetic.color-cycling", "speed", 0.5), 0.1, 5.0);
    if (cyclePlayer) {
        const double hue = patternHue(clock, speed, index);
        const cocos2d::ccColor3B primary = hsvColor(hue, 0.85, 1.0);
        const cocos2d::ccColor3B secondary = hsvColor(hue + 0.33, 0.85, 1.0);
        applyPlayerColors(slot, primary, secondary);
    } else {
        restorePlayerColors(slot);
    }

    const bool opacityModule = enabled("cosmetic.player-opacity");
    if (opacityModule) {
        const double opacity = std::clamp(fSetting("cosmetic.player-opacity", "opacity", 1.0), 0.1, 1.0);
        applyPlayerOpacity(slot, toByte(opacity));
    } else {
        restorePlayerOpacity(slot);
    }

    const bool scaleModule = enabled("cosmetic.player-scale");
    if (scaleModule) {
        const float factor = static_cast<float>(std::clamp(fSetting("cosmetic.player-scale", "scale", 1.0), 0.5, 2.0));
        applyPlayerScale(slot, factor);
    } else {
        restorePlayerScale(slot);
    }

    updateWaveTrail(slot);

    updateTrails(slot, index, clock, player->m_playerColor1);
}

void revertLayer(GJBaseGameLayer* layer) {
    for (int i = 0; i < 2; ++i) {
        PlayerSlot& slot = gSlots[static_cast<std::size_t>(i)];
        if (!slot.player) continue;
        restorePlayerColors(slot);
        restorePlayerOpacity(slot);
        restorePlayerScale(slot);
        restoreWaveTrail(slot);
        if (slot.trailSaved && slot.player && slot.player->m_regularTrail) {
            slot.player->m_regularTrail->tintWithColor(slot.savedTrailColor);
            slot.player->m_regularTrail->setOpacity(slot.savedTrailOpacity);
        }
        slot.trailSaved = false;
    }
    restoreBg(layer);
    restoreGround(layer);
}

} // namespace

void afterUpdate(GJBaseGameLayer* layer, float dt) {
    if (!layer) return;
    PlayLayer* play = PlayLayer::get();
    if (!play || static_cast<GJBaseGameLayer*>(play) != layer) {
        return;
    }

    const double step = std::isfinite(dt) ? std::clamp(static_cast<double>(dt), 0.0, 0.1) : 0.0;
    gClock += step;
    syncBgOwner(layer);

    applyToPlayer(0, layer, step, gClock);
    applyToPlayer(1, layer, step, gClock);

    // Background / ground colors: explicit override wins over cycling.
    const bool bgColorModule = enabled("cosmetic.background-color");
    const bool cycleModule = enabled("cosmetic.color-cycling");
    const bool cycleBg = cycleModule && bSetting("cosmetic.color-cycling", "cycle-bg", false);
    const double speed = std::clamp(fSetting("cosmetic.color-cycling", "speed", 0.5), 0.1, 5.0);
    const bool syncAll = bSetting("cosmetic.color-cycling", "sync-all", true);

    cocos2d::ccColor3B desiredBg{0, 0, 0};
    cocos2d::ccColor3B desiredGround{0, 0, 0};
    bool wantBg = false;
    bool wantGround = false;

    if (bgColorModule && bSetting("cosmetic.background-color", "override-bg", false)) {
        const std::string name = sSetting("cosmetic.background-color", "bg-color", "Default");
        if (name != "Default") {
            desiredBg = paletteColor(name);
            wantBg = true;
        }
    }
    if (bgColorModule && bSetting("cosmetic.background-color", "override-ground", false)) {
        const std::string name = sSetting("cosmetic.background-color", "ground-color", "Default");
        if (name != "Default") {
            desiredGround = paletteColor(name);
            wantGround = true;
        }
    }
    if (cycleBg) {
        const double hue = patternHue(gClock, speed, syncAll ? 0 : 4);
        if (!wantBg) {
            desiredBg = hsvColor(hue, 0.55, 0.85);
            wantBg = true;
        }
        if (!wantGround) {
            desiredGround = hsvColor(hue + (syncAll ? 0.0 : 0.08), 0.5, 0.8);
            wantGround = true;
        }
    }

    if (wantBg) applyBg(layer, desiredBg);
    else restoreBg(layer);
    if (wantGround) applyGround(layer, desiredGround);
    else restoreGround(layer);

    updateTint(cocos2d::CCDirector::sharedDirector()->getRunningScene());
}

void onPlayExit(GJBaseGameLayer* layer) {
    if (!layer) return;
    if (gBgOwner == layer) {
        revertLayer(layer);
        gBgOwner = nullptr;
        gBgSaved = false;
        gGroundSaved = false;
    }
    for (auto& slot : gSlots) slot = PlayerSlot{};
    if (gTint && gTint->getParent()) gTint->removeFromParentAndCleanup(false);
}

void beforeSceneSwitch() {
    detachTint();
    if (gTint) {
        gTint->release(); // drop our retain; recreated lazily on the next scene
        gTint = nullptr;
    }
}

} // namespace pulse::runtime::visualdetail

class $modify(PulseVisualLayer, GJBaseGameLayer) {
    void update(float dt) {
        GJBaseGameLayer::update(dt);
        pulse::runtime::visualdetail::afterUpdate(this, dt);
    }
};

class $modify(PulseVisualPlayLayer, PlayLayer) {
    void onExit() {
        pulse::runtime::visualdetail::onPlayExit(this);
        PlayLayer::onExit();
    }
};

class $modify(PulseVisualDirector, cocos2d::CCDirector) {
    void willSwitchToScene(cocos2d::CCScene* scene) {
        pulse::runtime::visualdetail::beforeSceneSwitch();
        cocos2d::CCDirector::willSwitchToScene(scene);
    }
};
