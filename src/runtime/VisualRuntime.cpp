#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GJEffectManager.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/general.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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
// Icon kind table (matches player.icon-changer toggles)
// ---------------------------------------------------------------------------
struct IconKind {
    const char* toggleKey;
    const char* idKey;
    int maxId;
};

constexpr std::array<IconKind, 8> kIconKinds = {{
    {"cube", "cube-id", 485},
    {"ship", "ship-id", 169},
    {"ball", "ball-id", 118},
    {"ufo", "ufo-id", 149},
    {"wave", "wave-id", 96},
    {"robot", "robot-id", 68},
    {"spider", "spider-id", 69},
    {"swing", "swing-id", 43},
}};

int currentIconMode(PlayerObject* player) {
    if (!player) return 0;
    if (player->m_isShip) return 1;
    if (player->m_isBall) return 2;
    if (player->m_isBird) return 3;
    if (player->m_isDart) return 4;
    if (player->m_isRobot) return 5;
    if (player->m_isSpider) return 6;
    if (player->m_isSwing) return 7;
    return 0;
}

void refreshIconSprite(PlayerObject* player, int mode, int id) {
    if (!player) return;
    switch (mode) {
        case 1: player->updatePlayerShipFrame(id); break;
        case 2: player->updatePlayerRollFrame(id); break;
        case 3: player->updatePlayerBirdFrame(id); break;
        case 4: player->updatePlayerDartFrame(id); break;
        // Robot and spider frame updates are inline in the Windows binary; no
        // standalone address exists, so leave those modes on the kit frame.
        case 5: break;
        case 6: break;
        case 7: player->updatePlayerSwingFrame(id); break;
        default: player->updatePlayerFrame(id); break;
    }
}

int getKitIcon(GameManager* gm, int mode) {
    if (!gm) return 1;
    switch (mode) {
        case 1: return gm->getPlayerShip();
        case 2: return gm->getPlayerBall();
        case 3: return gm->getPlayerBird();
        case 4: return gm->getPlayerDart();
        case 5: return gm->getPlayerRobot();
        case 6: return gm->getPlayerSpider();
        case 7: return gm->getPlayerSwing();
        default: return gm->getPlayerFrame();
    }
}

void setKitIcon(GameManager* gm, int mode, int id) {
    if (!gm) return;
    const int bound = std::clamp(id, 1, kIconKinds[static_cast<std::size_t>(mode)].maxId);
    switch (mode) {
        case 1: gm->setPlayerShip(bound); break;
        case 2: gm->setPlayerBall(bound); break;
        case 3: gm->setPlayerBird(bound); break;
        case 4: gm->setPlayerDart(bound); break;
        case 5: gm->setPlayerRobot(bound); break;
        case 6: gm->setPlayerSpider(bound); break;
        case 7: gm->setPlayerSwing(bound); break;
        default: gm->setPlayerFrame(bound); break;
    }
}

// ---------------------------------------------------------------------------
// Player color preset palette
// ---------------------------------------------------------------------------
struct OverridePalette {
    bool active = false;
    cocos2d::ccColor3B primary{255, 255, 255};
    cocos2d::ccColor3B secondary{255, 255, 255};
    bool hasGlow = false;
    cocos2d::ccColor3B glow{255, 255, 255};
};

OverridePalette overridePaletteColor(std::string const& name) {
    OverridePalette result;
    if (name == "Default") return result;
    result.active = true;
    if (name == "Classic Blue") {
        result.primary = {0, 160, 255};
        result.secondary = {0, 90, 220};
        result.glow = {80, 200, 255};
        result.hasGlow = true;
    } else if (name == "Crimson") {
        result.primary = {220, 40, 60};
        result.secondary = {140, 20, 40};
        result.glow = {255, 90, 110};
        result.hasGlow = true;
    } else if (name == "Sunset") {
        result.primary = {255, 120, 60};
        result.secondary = {200, 50, 120};
        result.glow = {255, 170, 80};
        result.hasGlow = true;
    } else if (name == "Mint") {
        result.primary = {90, 230, 180};
        result.secondary = {40, 170, 140};
        result.glow = {150, 255, 220};
        result.hasGlow = true;
    } else if (name == "Violet") {
        result.primary = {160, 80, 255};
        result.secondary = {90, 40, 180};
        result.glow = {200, 140, 255};
        result.hasGlow = true;
    } else if (name == "Monochrome") {
        result.primary = {235, 235, 235};
        result.secondary = {130, 130, 130};
        result.glow = {255, 255, 255};
        result.hasGlow = true;
    } else if (name == "Custom") {
        GameManager* gm = GameManager::get();
        const int p = std::clamp(iSetting("player.color-override", "custom-primary", 0), 0, 63);
        const int s = std::clamp(iSetting("player.color-override", "custom-secondary", 0), 0, 63);
        const int g = std::clamp(iSetting("player.color-override", "custom-glow", 0), 0, 63);
        result.primary = gm ? gm->colorForIdx(p) : cocos2d::ccColor3B{255, 255, 255};
        result.secondary = gm ? gm->colorForIdx(s) : cocos2d::ccColor3B{255, 255, 255};
        result.glow = gm ? gm->colorForIdx(g) : cocos2d::ccColor3B{255, 255, 255};
        result.hasGlow = true;
    } else {
        result.active = false;
    }
    return result;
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

    bool waveSaved = false;
    float savedWaveSize = 12.0f;
    bool waveHidden = false;

    bool trailSaved = false;
    unsigned char savedTrailOpacity = 255;
    cocos2d::ccColor3B savedTrailColor{255, 255, 255};

    bool trailIdSaved = false;
    int savedStreak = 1;
    int appliedTrailId = -1;

    bool trailLengthSaved = false;
    cocos2d::CCMotionStreak* trailLengthNode = nullptr;
    float savedFadeDelta = 0.0f;

    bool glowSaved = false;
    bool savedHasGlow = false;
    bool savedHasCustomGlow = false;
    cocos2d::ccColor3B savedGlowColor{255, 255, 255};
    bool glowKeyValid = false;
    unsigned int glowKey = 0;

    int iconAppliedMode = -1;
    int iconAppliedId = -1;

    cocos2d::CCDrawNode* outlineNode = nullptr;
    unsigned int outlineKey = 0;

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

void applyPlayerScale(PlayerSlot& slot, float iconFactor, float glowFactor) {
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
        const bool isGlow = (i == 2 || i == 5);
        const float factor = isGlow ? iconFactor * glowFactor : iconFactor;
        const float desired = state.base * factor;
        if (current != desired) node->setScale(desired);
        state.applied = desired;
    }
}

void restoreGlow(PlayerSlot& slot) {
    if (!slot.glowSaved || !slot.player) return;
    slot.player->m_hasGlow = slot.savedHasGlow;
    slot.player->m_hasCustomGlowColor = slot.savedHasCustomGlow;
    slot.player->m_glowColor = slot.savedGlowColor;
    slot.player->updatePlayerGlow();
    slot.player->updateGlowColor();
    slot.glowSaved = false;
    slot.glowKeyValid = false;
    slot.glowKey = 0;
}

void applyGlowState(PlayerSlot& slot, bool overrideGlowActive, cocos2d::ccColor3B overrideGlowColor) {
    PlayerObject* player = slot.player;
    if (!player) return;
    const bool glowModule = enabled("cosmetic.player-glow");
    const bool colorOverrideGlow =
        enabled("player.color-override") &&
        bSetting("player.color-override", "apply-glow", true) &&
        overrideGlowActive;
    if (!glowModule && !colorOverrideGlow) {
        restoreGlow(slot);
        return;
    }
    if (!slot.glowSaved) {
        slot.savedHasGlow = player->m_hasGlow;
        slot.savedHasCustomGlow = player->m_hasCustomGlowColor;
        slot.savedGlowColor = player->m_glowColor;
        slot.glowSaved = true;
    }

    bool wantHasGlow = slot.savedHasGlow;
    if (glowModule) {
        const std::string mode = sSetting("cosmetic.player-glow", "mode", "Default");
        if (mode == "Force On") wantHasGlow = true;
        else if (mode == "Force Off") wantHasGlow = false;
    }

    bool wantCustom = slot.savedHasCustomGlow;
    cocos2d::ccColor3B wantColor = slot.savedGlowColor;
    if (glowModule && bSetting("cosmetic.player-glow", "custom-color", false)) {
        GameManager* gm = GameManager::get();
        const int id = std::clamp(iSetting("cosmetic.player-glow", "color-id", 0), 0, 63);
        wantCustom = true;
        wantColor = gm ? gm->colorForIdx(id) : cocos2d::ccColor3B{255, 255, 255};
    }
    if (colorOverrideGlow) {
        wantCustom = true;
        wantColor = overrideGlowColor;
    }

    const unsigned int key =
        (wantHasGlow ? 1u : 0u) |
        (wantCustom ? 2u : 0u) |
        (static_cast<unsigned int>(wantColor.r) << 8) |
        (static_cast<unsigned int>(wantColor.g) << 16) |
        (static_cast<unsigned int>(wantColor.b) << 24);
    if (slot.glowKeyValid && key == slot.glowKey) return;

    player->m_hasGlow = wantHasGlow;
    player->m_hasCustomGlowColor = wantCustom;
    player->m_glowColor = wantColor;
    player->updatePlayerGlow();
    player->updateGlowColor();
    slot.glowKey = key;
    slot.glowKeyValid = true;
}

void restoreOutline(PlayerSlot& slot) {
    if (slot.outlineNode) {
        if (slot.outlineNode->getParent()) {
            slot.outlineNode->removeFromParentAndCleanup(true);
        }
        slot.outlineNode = nullptr;
    }
    slot.outlineKey = 0;
}

void applyOutline(PlayerSlot& slot) {
    PlayerObject* player = slot.player;
    if (!player) return;
    const bool active = enabled("cosmetic.player-outline") &&
                        bSetting("cosmetic.player-outline", "enabled", false);
    if (!active) {
        restoreOutline(slot);
        return;
    }
    const std::string colorName = sSetting("cosmetic.player-outline", "color", "White");
    const cocos2d::ccColor3B color = colorName == "Player"
        ? player->m_playerColor1
        : paletteColor(colorName);
    const float width = static_cast<float>(
        std::clamp(fSetting("cosmetic.player-outline", "width", 2.0), 1.0, 4.0));
    const unsigned int key =
        (static_cast<unsigned int>(color.r) << 24) |
        (static_cast<unsigned int>(color.g) << 16) |
        (static_cast<unsigned int>(color.b) << 8) |
        static_cast<unsigned int>(std::lround(width * 10.0));
    if (!slot.outlineNode) {
        cocos2d::CCDrawNode* node = cocos2d::CCDrawNode::create();
        if (!node) return;
        slot.outlineNode = node;
        player->addChild(node, 5);
        slot.outlineKey = 0;
    }
    if (key != slot.outlineKey) {
        cocos2d::CCDrawNode* node = slot.outlineNode;
        node->clear();
        const cocos2d::ccColor4F fill{0.0f, 0.0f, 0.0f, 0.0f};
        const cocos2d::ccColor4F border{
            static_cast<float>(color.r) / 255.0f,
            static_cast<float>(color.g) / 255.0f,
            static_cast<float>(color.b) / 255.0f,
            1.0f};
        node->drawCircle(cocos2d::CCPoint(0.0f, 0.0f), 22.0f + width, fill, width, border, 48);
        slot.outlineKey = key;
    }
}

void applyIconOverride(PlayerSlot& slot) {
    PlayerObject* player = slot.player;
    if (!player) return;
    const int mode = currentIconMode(player);
    int desired = getKitIcon(GameManager::get(), mode);
    if (enabled("player.icon-changer")) {
        const IconKind& kind = kIconKinds[static_cast<std::size_t>(mode)];
        if (bSetting("player.icon-changer", kind.toggleKey, false)) {
            desired = std::clamp(iSetting("player.icon-changer", kind.idKey, 1), 1, kind.maxId);
        }
    }
    if (mode != slot.iconAppliedMode || desired != slot.iconAppliedId) {
        refreshIconSprite(player, mode, desired);
        slot.iconAppliedMode = mode;
        slot.iconAppliedId = desired;
    }
}

// ---------------------------------------------------------------------------
// Kit snapshot (shared by every module that mutates GameManager's icon kit)
// ---------------------------------------------------------------------------
struct KitSnapshot {
    std::array<int, 8> icons{};
    int color = 0;
    int color2 = 0;
    int glowColor = 0;
    int streak = 1;
    int deathEffect = 1;
    bool glow = false;
};

KitSnapshot gKitOriginal{};
bool gKitSaved = false;

void ensureKitSnapshot() {
    if (gKitSaved) return;
    GameManager* gm = GameManager::get();
    if (!gm) return;
    for (int mode = 0; mode < 8; ++mode) {
        gKitOriginal.icons[static_cast<std::size_t>(mode)] = getKitIcon(gm, mode);
    }
    gKitOriginal.color = gm->getPlayerColor();
    gKitOriginal.color2 = gm->getPlayerColor2();
    gKitOriginal.glowColor = gm->getPlayerGlowColor();
    gKitOriginal.glow = gm->getPlayerGlow();
    gKitOriginal.streak = gm->getPlayerStreak();
    gKitOriginal.deathEffect = gm->getPlayerDeathEffect();
    gKitSaved = true;
}

void restoreKitSnapshot() {
    if (!gKitSaved) return;
    GameManager* gm = GameManager::get();
    if (gm) {
        for (int mode = 0; mode < 8; ++mode) {
            setKitIcon(gm, mode, gKitOriginal.icons[static_cast<std::size_t>(mode)]);
        }
        gm->setPlayerColor(gKitOriginal.color);
        gm->setPlayerColor2(gKitOriginal.color2);
        gm->m_playerGlowColor = gKitOriginal.glowColor;
        gm->setPlayerGlow(gKitOriginal.glow);
        gm->setPlayerStreak(gKitOriginal.streak);
        gm->setPlayerDeathEffect(gKitOriginal.deathEffect);
    }
    gKitSaved = false;
}

bool anyKitMutator() {
    if (enabled("player.icon-randomizer")) return true;
    if (enabled("player.icon-favorites") &&
        bSetting("player.icon-favorites", "cycle-on-death", false)) {
        return true;
    }
    if (enabled("player.icon-reset") &&
        sSetting("player.icon-reset", "trigger", "Never") != "Never") {
        return true;
    }
    if (enabled("player.icon-export") &&
        sSetting("player.icon-export", "action", "Export to Clipboard") == "Import from Clipboard") {
        return true;
    }
    return false;
}

void syncKitOwnership() {
    if (anyKitMutator()) {
        ensureKitSnapshot();
    } else if (gKitSaved) {
        restoreKitSnapshot();
    }
}

std::uint32_t gRollCounter = 0;

int rollIconId(int maxId) {
    ++gRollCounter;
    const std::uint32_t seed = static_cast<std::uint32_t>(
        std::clamp(iSetting("player.icon-randomizer", "seed", 0), 0, 999999));
    std::uint32_t state = seed * 2654435761u + gRollCounter * 2246822519u + 0x9E3779B9u;
    state ^= state >> 16;
    state *= 0x7FEB352Du;
    state ^= state >> 15;
    state *= 0x846CA68Bu;
    state ^= state >> 16;
    const int bound = std::max(1, maxId);
    return 1 + static_cast<int>(state % static_cast<std::uint32_t>(bound));
}

void rollIconKit() {
    GameManager* gm = GameManager::get();
    if (!gm) return;
    ensureKitSnapshot();
    const bool allModes = bSetting("player.icon-randomizer", "all-gamemodes", true);
    for (int mode = 0; mode < 8; ++mode) {
        if (!allModes && mode != 0) continue;
        const int id = rollIconId(kIconKinds[static_cast<std::size_t>(mode)].maxId);
        setKitIcon(gm, mode, id);
    }
}

int gFavoriteIndex = 0;

void cycleFavoriteOnDeath() {
    GameManager* gm = GameManager::get();
    if (!gm) return;
    static constexpr std::array<const char*, 4> keys = {
        "favorite-a", "favorite-b", "favorite-c", "favorite-d"};
    ensureKitSnapshot();
    const int slotIndex = gFavoriteIndex % 4;
    ++gFavoriteIndex;
    const int id = std::clamp(
        iSetting("player.icon-favorites", keys[static_cast<std::size_t>(slotIndex)], 1), 1, 485);
    gm->setPlayerFrame(id);
}

void applyIconResetOnLevelStart() {
    if (!enabled("player.icon-reset")) return;
    const std::string trigger = sSetting("player.icon-reset", "trigger", "Never");
    if (trigger == "Never") return;
    GameManager* gm = GameManager::get();
    if (!gm) return;
    ensureKitSnapshot();
    if (bSetting("player.icon-reset", "reset-icons", true)) {
        for (int mode = 0; mode < 8; ++mode) setKitIcon(gm, mode, 1);
    }
    if (bSetting("player.icon-reset", "reset-colors", false)) {
        gm->setPlayerColor(0);
        gm->setPlayerColor2(0);
        gm->m_playerGlowColor = 0;
    }
    if (bSetting("player.icon-reset", "reset-trail", false)) {
        gm->setPlayerStreak(1);
    }
    if (bSetting("player.icon-reset", "reset-glow", false)) {
        gm->setPlayerGlow(false);
    }
}

// ---------------------------------------------------------------------------
// Icon kit export / import (clipboard)
// ---------------------------------------------------------------------------
int parseNumber(std::string const& text, std::size_t& pos) {
    bool negative = false;
    if (pos < text.size() && text[pos] == '-') {
        negative = true;
        ++pos;
    }
    int value = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        if (value > 1000000) value = 1000000;
        ++pos;
    }
    return negative ? -value : value;
}

std::string serializeKit(GameManager* gm) {
    if (!gm) return {};
    std::string out = "PULSEKIT";
    auto append = [&out](int value) {
        out += ';';
        out += std::to_string(value);
    };
    for (int mode = 0; mode < 8; ++mode) append(getKitIcon(gm, mode));
    append(gm->getPlayerColor());
    append(gm->getPlayerColor2());
    append(gm->getPlayerGlowColor());
    append(gm->getPlayerGlow() ? 1 : 0);
    append(gm->getPlayerStreak());
    append(gm->getPlayerDeathEffect());
    return out;
}

bool parseKit(std::string const& text, std::array<int, 14>& out) {
    if (text.rfind("PULSEKIT;", 0) != 0) return false;
    std::size_t pos = 9; // after "PULSEKIT;"
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (pos > text.size()) return false;
        out[i] = parseNumber(text, pos);
        if (i + 1 < out.size()) {
            if (pos >= text.size() || text[pos] != ';') return false;
            ++pos;
        }
    }
    return true;
}

bool gClipboardArmed = false;
std::string gClipboardLastAction;

void runClipboardAction() {
    if (!enabled("player.icon-export")) {
        gClipboardLastAction.clear();
        gClipboardArmed = false;
        return;
    }
    const std::string action = sSetting("player.icon-export", "action", "Export to Clipboard");
    if (gClipboardArmed && gClipboardLastAction == action) return;
    GameManager* gm = GameManager::get();
    if (!gm) return;
    gClipboardArmed = true;
    gClipboardLastAction = action;
    if (action == "Import from Clipboard") {
        const std::string text = geode::utils::clipboard::read();
        std::array<int, 14> fields{};
        if (!parseKit(text, fields)) {
            status("Icon kit import failed: clipboard has no PULSEKIT line");
            return;
        }
        ensureKitSnapshot();
        for (int mode = 0; mode < 8; ++mode) setKitIcon(gm, mode, fields[static_cast<std::size_t>(mode)]);
        if (bSetting("player.icon-export", "include-colors", true)) {
            gm->setPlayerColor(std::clamp(fields[8], 0, 63));
            gm->setPlayerColor2(std::clamp(fields[9], 0, 63));
            gm->m_playerGlowColor = std::clamp(fields[10], 0, 63);
            gm->setPlayerGlow(fields[11] != 0);
        }
        if (bSetting("player.icon-export", "include-trail", true)) {
            gm->setPlayerStreak(std::clamp(fields[12], 1, 99));
        }
        gm->setPlayerDeathEffect(std::clamp(fields[13], 1, 49));
        status("Icon kit imported from clipboard");
    } else {
        const std::string text = serializeKit(gm);
        if (text.empty() || !geode::utils::clipboard::write(text)) {
            status("Icon kit export failed: clipboard write rejected");
            return;
        }
        status("Icon kit copied to clipboard");
    }
}

// ---------------------------------------------------------------------------
// Background / ground backups and background texture override
// ---------------------------------------------------------------------------
GJBaseGameLayer* gBgOwner = nullptr;
bool gBgSaved = false;
cocos2d::ccColor3B gBgSavedColor{0, 0, 0};
bool gGroundSaved = false;
cocos2d::ccColor3B gGroundSaved1{0, 0, 0};
cocos2d::ccColor3B gGroundSaved2{0, 0, 0};

bool gBgIdApplied = false;
int gBgIdAppliedValue = -1;
int gBgIdOriginal = 1;

void syncBgOwner(GJBaseGameLayer* layer) {
    if (gBgOwner == layer) return;
    // A new game layer means the previous one is gone; its colors went with it.
    gBgOwner = layer;
    gBgSaved = false;
    gGroundSaved = false;
    gBgIdApplied = false;
    gBgIdAppliedValue = -1;
    gBgIdOriginal = 1;
    if (layer && layer->m_levelSettings) {
        gBgIdOriginal = std::clamp(layer->m_levelSettings->m_backgroundIndex, 0, 59);
    }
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

void updateBackgroundId(GJBaseGameLayer* layer) {
    if (!layer || !layer->m_levelSettings) return;
    const bool want = enabled("cosmetic.background") &&
                      bSetting("cosmetic.background", "override", false);
    if (want) {
        const int id = std::clamp(iSetting("cosmetic.background", "bg-id", 1), 1, 59);
        if (!gBgIdApplied || gBgIdAppliedValue != id) {
            gBgIdApplied = true;
            gBgIdAppliedValue = id;
            layer->createBackground(id);
            // The new background sprite starts from vanilla color; drop the
            // old backup so the color module recaptures the fresh sprite.
            gBgSaved = false;
        }
    } else if (gBgIdApplied) {
        gBgIdApplied = false;
        gBgIdAppliedValue = -1;
        layer->createBackground(std::max(0, gBgIdOriginal));
        gBgSaved = false;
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
    const bool overrideOn = trailChanger && bSetting("cosmetic.trail-changer", "override", false);
    const bool cycleModule = enabled("cosmetic.color-cycling");
    const bool cycleTrail = cycleModule && bSetting("cosmetic.color-cycling", "cycle-trail", false);

    // Trail ID: swap the streak texture through the engine's own setup path.
    if (overrideOn) {
        if (!slot.trailIdSaved) {
            slot.savedStreak = player->m_playerStreak > 0 ? player->m_playerStreak : 1;
            slot.trailIdSaved = true;
        }
        const int desiredId = std::clamp(iSetting("cosmetic.trail-changer", "trail-id", 1), 1, 99);
        if (desiredId != slot.appliedTrailId) {
            player->m_playerStreak = desiredId;
            player->setupStreak();
            slot.appliedTrailId = desiredId;
            slot.trailSaved = false;
            slot.trailLengthSaved = false;
            slot.trailLengthNode = nullptr;
        }
    } else if (slot.trailIdSaved) {
        player->m_playerStreak = slot.savedStreak;
        player->setupStreak();
        slot.trailIdSaved = false;
        slot.appliedTrailId = -1;
        slot.trailSaved = false;
        slot.trailLengthSaved = false;
        slot.trailLengthNode = nullptr;
    }

    cocos2d::CCMotionStreak* trail = player->m_regularTrail;

    if (overrideOn && trail) {
        const double length = std::clamp(fSetting("cosmetic.trail-changer", "length", 1.0), 0.25, 2.0);
        if (!slot.trailLengthSaved || slot.trailLengthNode != trail) {
            slot.savedFadeDelta = trail->m_fFadeDelta;
            slot.trailLengthNode = trail;
            slot.trailLengthSaved = true;
        }
        const float desiredDelta = slot.savedFadeDelta / static_cast<float>(length);
        if (std::fabs(trail->m_fFadeDelta - desiredDelta) > 0.0001f) {
            trail->m_fFadeDelta = desiredDelta;
        }
    } else if (slot.trailLengthSaved && slot.trailLengthNode) {
        slot.trailLengthNode->m_fFadeDelta = slot.savedFadeDelta;
        slot.trailLengthSaved = false;
        slot.trailLengthNode = nullptr;
    }

    bool tint = false;
    cocos2d::ccColor3B color = playerPrimary;
    double opacity = -1.0;

    if (overrideOn) {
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
        slot.waveSaved = false;
        return;
    }
    HardStreak* streak = player->m_waveTrail;
    const bool module = enabled("cosmetic.wave-trail");
    if (!module) {
        if (slot.waveSaved) {
            streak->m_waveSize = slot.savedWaveSize;
            slot.waveSaved = false;
        }
        if (slot.waveHidden) {
            streak->setVisible(true);
            slot.waveHidden = false;
        }
        return;
    }
    if (!slot.waveSaved) {
        slot.savedWaveSize = streak->m_waveSize;
        slot.waveSaved = true;
    }
    const float thickness = static_cast<float>(
        std::clamp(fSetting("cosmetic.wave-trail", "thickness", 1.0), 0.5, 2.0));
    const float desired = slot.savedWaveSize * thickness;
    if (std::fabs(streak->m_waveSize - desired) > 0.001f) {
        streak->m_waveSize = desired;
    }
    const bool wantHide = bSetting("cosmetic.wave-trail", "hide", false);
    if (wantHide && !slot.waveHidden) {
        streak->setVisible(false);
        slot.waveHidden = true;
    } else if (!wantHide && slot.waveHidden) {
        streak->setVisible(true);
        slot.waveHidden = false;
    }
}

void applyToPlayer(int index, GJBaseGameLayer* layer, float /*dt*/, double clock) {
    PlayerObject* player = index == 0 ? layer->m_player1 : layer->m_player2;
    PlayerSlot& slot = syncSlot(index, player);
    if (!player) return;

    applyIconOverride(slot);

    const OverridePalette preset = overridePaletteColor(
        enabled("player.color-override")
            ? sSetting("player.color-override", "palette", "Default")
            : std::string("Default"));
    const bool colorModule = enabled("cosmetic.color-cycling");
    const bool cyclePlayer = colorModule && bSetting("cosmetic.color-cycling", "cycle-player", true);
    const double speed = std::clamp(fSetting("cosmetic.color-cycling", "speed", 0.5), 0.1, 5.0);
    if (preset.active) {
        applyPlayerColors(slot, preset.primary, preset.secondary);
    } else if (cyclePlayer) {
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

    applyGlowState(slot, preset.active && preset.hasGlow, preset.glow);

    const bool scaleModule = enabled("cosmetic.player-scale");
    const bool glowModule = enabled("cosmetic.player-glow");
    const float iconFactor = scaleModule
        ? static_cast<float>(std::clamp(fSetting("cosmetic.player-scale", "scale", 1.0), 0.5, 2.0))
        : 1.0f;
    const float glowFactor = glowModule
        ? static_cast<float>(std::clamp(fSetting("cosmetic.player-glow", "intensity", 1.0), 0.5, 2.0))
        : 1.0f;
    if (iconFactor != 1.0f || glowFactor != 1.0f) {
        applyPlayerScale(slot, iconFactor, glowFactor);
    } else {
        restorePlayerScale(slot);
    }

    updateWaveTrail(slot);
    updateTrails(slot, index, clock, player->m_playerColor1);
    applyOutline(slot);
}

// ---------------------------------------------------------------------------
// Progress bar styling
// ---------------------------------------------------------------------------
struct ProgressState {
    PlayLayer* layer = nullptr;
    bool saved = false;
    bool barVisible = true;
    bool fillVisible = true;
    bool labelVisible = true;
    bool decimal = false;
};

ProgressState gProgressState{};

void restoreProgressBar() {
    if (!gProgressState.saved) return;
    PlayLayer* play = gProgressState.layer;
    if (play) {
        if (play->m_progressBar) play->m_progressBar->setVisible(gProgressState.barVisible);
        if (play->m_progressFill) play->m_progressFill->setVisible(gProgressState.fillVisible);
        if (play->m_percentageLabel) play->m_percentageLabel->setVisible(gProgressState.labelVisible);
        play->m_decimalPercentage = gProgressState.decimal;
    }
    gProgressState.saved = false;
}

void applyProgressBar(PlayLayer* play) {
    if (!play) return;
    if (gProgressState.layer != play) {
        gProgressState = ProgressState{};
        gProgressState.layer = play;
    }
    if (!enabled("cosmetic.progress-bar")) {
        restoreProgressBar();
        return;
    }
    if (!gProgressState.saved) {
        gProgressState.barVisible = play->m_progressBar ? play->m_progressBar->isVisible() : true;
        gProgressState.fillVisible = play->m_progressFill ? play->m_progressFill->isVisible() : true;
        gProgressState.labelVisible = play->m_percentageLabel ? play->m_percentageLabel->isVisible() : true;
        gProgressState.decimal = play->m_decimalPercentage;
        gProgressState.saved = true;
    }
    const std::string style = sSetting("cosmetic.progress-bar", "style", "Default");
    const bool showPercent = bSetting("cosmetic.progress-bar", "show-percent", true);
    const int decimals = std::clamp(iSetting("cosmetic.progress-bar", "percent-decimals", 0), 0, 2);
    const bool wantBar = style != "Hidden";
    const bool wantLabel = style == "Hidden"
        ? false
        : (style == "Minimal" ? false : showPercent);
    if (play->m_progressBar) play->m_progressBar->setVisible(wantBar);
    if (play->m_progressFill) play->m_progressFill->setVisible(wantBar);
    if (play->m_percentageLabel) play->m_percentageLabel->setVisible(wantLabel);
    play->m_decimalPercentage = decimals > 0;
}

// ---------------------------------------------------------------------------
// Decor visibility (effects.remove-obstacles)
// ---------------------------------------------------------------------------
GJBaseGameLayer* gDecorOwner = nullptr;
bool gDecorApplied = false;
double gDecorNextScan = 0.0;
std::string gDecorMode = "Off";
bool gDecorBg = true;
bool gDecorFg = true;
double gDecorOpacity = 0.25;

void scanDecor(GJBaseGameLayer* layer, bool restore) {
    if (!layer || !layer->m_objects) return;
    const unsigned int count = std::min<unsigned int>(layer->m_objects->count(), 6000u);
    for (unsigned int i = 0; i < count; ++i) {
        CCObject* object = layer->m_objects->objectAtIndex(i);
        if (!object) continue;
        GameObject* go = static_cast<GameObject*>(object);
        const bool deco = go->m_isDecoration || go->m_isDecoration2;
        if (!deco) continue;
        if (restore) {
            go->setOpacity(255);
            go->setVisible(true);
            continue;
        }
        const bool applies = (gDecorBg && go->m_isDecoration) || (gDecorFg && go->m_isDecoration2);
        if (!applies) continue;
        if (gDecorMode == "Hidden") {
            go->setVisible(false);
        } else if (gDecorMode == "Hollow") {
            go->setOpacity(0);
            go->setVisible(true);
        } else if (gDecorMode == "Ghost") {
            go->setOpacity(toByte(std::clamp(gDecorOpacity, 0.0, 0.5)));
            go->setVisible(true);
        }
    }
}

void updateDecor(GJBaseGameLayer* layer, double clock) {
    if (gDecorOwner != layer) {
        gDecorOwner = layer;
        gDecorApplied = false;
        gDecorNextScan = 0.0;
    }
    const bool module = enabled("effects.remove-obstacles");
    const std::string mode = module ? sSetting("effects.remove-obstacles", "mode", "Off") : std::string("Off");
    if (!module || mode == "Off") {
        if (gDecorApplied) {
            scanDecor(layer, true);
            gDecorApplied = false;
        }
        return;
    }
    const bool bg = bSetting("effects.remove-obstacles", "background-decor", true);
    const bool fg = bSetting("effects.remove-obstacles", "foreground-decor", true);
    const double opacity = std::clamp(fSetting("effects.remove-obstacles", "opacity", 0.25), 0.0, 0.5);
    const bool changed = !gDecorApplied || mode != gDecorMode || bg != gDecorBg ||
                         fg != gDecorFg || std::fabs(opacity - gDecorOpacity) > 0.0001;
    if (changed || clock >= gDecorNextScan) {
        gDecorMode = mode;
        gDecorBg = bg;
        gDecorFg = fg;
        gDecorOpacity = opacity;
        scanDecor(layer, false);
        gDecorApplied = true;
        gDecorNextScan = clock + 0.5;
    }
}

// ---------------------------------------------------------------------------
// Object glow layer hiding (effects.remove-glow)
// ---------------------------------------------------------------------------
struct GlowState {
    GJBaseGameLayer* owner = nullptr;
    std::array<cocos2d::CCSpriteBatchNode*, 9> nodes{};
    std::array<unsigned char, 9> saved{}; // 0 = unset, 1 = hidden, 2 = visible
    bool applied = false;
};

GlowState gGlowState{};

std::array<cocos2d::CCSpriteBatchNode*, 9> glowLayerNodes(GJBaseGameLayer* layer) {
    return {layer->m_glowLayerT4, layer->m_glowLayerT3, layer->m_glowLayerT2, layer->m_glowLayerT1,
            layer->m_glowLayerB1, layer->m_glowLayerB2, layer->m_glowLayerB3, layer->m_glowLayerB4,
            layer->m_glowLayerB5};
}

void updateGlowLayers(GJBaseGameLayer* layer) {
    if (!layer) return;
    if (gGlowState.owner != layer) {
        gGlowState = GlowState{};
        gGlowState.owner = layer;
    }
    const bool active = enabled("effects.remove-glow") && (
        bSetting("effects.remove-glow", "glow-objects", true) ||
        bSetting("effects.remove-glow", "glow-orbs", true) ||
        bSetting("effects.remove-glow", "glow-portals", true));
    if (active) {
        const auto nodes = glowLayerNodes(layer);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            cocos2d::CCSpriteBatchNode* node = nodes[i];
            if (!node) continue;
            if (gGlowState.saved[i] == 0) {
                gGlowState.saved[i] = node->isVisible() ? 2 : 1;
            }
            if (node->isVisible()) node->setVisible(false);
        }
        gGlowState.applied = true;
    } else if (gGlowState.applied) {
        const auto nodes = glowLayerNodes(layer);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (nodes[i] && gGlowState.saved[i] != 0) {
                nodes[i]->setVisible(gGlowState.saved[i] == 2);
            }
            gGlowState.saved[i] = 0;
        }
        gGlowState.applied = false;
    }
}

// ---------------------------------------------------------------------------
// Level-start and trigger bookkeeping
// ---------------------------------------------------------------------------
GJBaseGameLayer* gLevelOwner = nullptr;
bool gTimedArmed = false;
double gNextTimedRoll = 0.0;

void onLevelStart() {
    GameManager* gm = GameManager::get();
    if (gm) {
        if (enabled("player.icon-randomizer") &&
            sSetting("player.icon-randomizer", "trigger", "On Attempt") == "On Level Start") {
            rollIconKit();
        }
        applyIconResetOnLevelStart();
    }
    gTimedArmed = false;
    gNextTimedRoll = 0.0;
}

} // namespace

// ---------------------------------------------------------------------------
// Hook helpers (called from $modify classes outside the anonymous namespace)
// ---------------------------------------------------------------------------
void afterUpdate(GJBaseGameLayer* layer, float dt) {
    if (!layer) return;
    PlayLayer* play = PlayLayer::get();
    if (!play || static_cast<GJBaseGameLayer*>(play) != layer) {
        return;
    }

    const double step = std::isfinite(dt) ? std::clamp(static_cast<double>(dt), 0.0, 0.1) : 0.0;
    gClock += step;
    syncBgOwner(layer);

    if (gLevelOwner != layer) {
        gLevelOwner = layer;
        onLevelStart();
    }

    syncKitOwnership();

    if (enabled("player.icon-randomizer")) {
        const std::string trigger = sSetting("player.icon-randomizer", "trigger", "On Attempt");
        if (trigger == "Timed") {
            const double interval = std::clamp(
                fSetting("player.icon-randomizer", "interval", 30.0), 1.0, 600.0);
            if (!gTimedArmed) {
                gTimedArmed = true;
                gNextTimedRoll = gClock + interval;
            } else if (gClock >= gNextTimedRoll) {
                rollIconKit();
                gNextTimedRoll = gClock + interval;
            }
        } else {
            gTimedArmed = false;
        }
    } else {
        gTimedArmed = false;
    }

    runClipboardAction();

    applyToPlayer(0, layer, step, gClock);
    applyToPlayer(1, layer, step, gClock);

    updateBackgroundId(layer);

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

    applyProgressBar(play);
    updateDecor(layer, gClock);
    updateGlowLayers(layer);
}

void onAttemptStart(PlayLayer* /*play*/) {
    if (enabled("player.icon-randomizer") &&
        sSetting("player.icon-randomizer", "trigger", "On Attempt") == "On Attempt") {
        rollIconKit();
    }
}

void onPlayerDestroyed(PlayLayer* /*play*/) {
    if (enabled("player.icon-randomizer") &&
        sSetting("player.icon-randomizer", "trigger", "On Attempt") == "On Death") {
        rollIconKit();
    }
    if (enabled("player.icon-favorites") &&
        bSetting("player.icon-favorites", "cycle-on-death", false)) {
        cycleFavoriteOnDeath();
    }
}

void onPlayExit(GJBaseGameLayer* layer) {
    if (!layer) return;
    if (gBgOwner == layer) {
        for (int i = 0; i < 2; ++i) {
            PlayerSlot& slot = gSlots[static_cast<std::size_t>(i)];
            if (!slot.player) continue;
            restorePlayerColors(slot);
            restorePlayerOpacity(slot);
            restoreGlow(slot);
            restorePlayerScale(slot);
            if (slot.waveSaved && slot.player->m_waveTrail) {
                slot.player->m_waveTrail->m_waveSize = slot.savedWaveSize;
                slot.waveSaved = false;
            }
            if (slot.waveHidden && slot.player->m_waveTrail) {
                slot.player->m_waveTrail->setVisible(true);
                slot.waveHidden = false;
            }
            if (slot.trailLengthSaved && slot.trailLengthNode) {
                slot.trailLengthNode->m_fFadeDelta = slot.savedFadeDelta;
                slot.trailLengthSaved = false;
                slot.trailLengthNode = nullptr;
            }
            if (slot.trailSaved && slot.player->m_regularTrail) {
                slot.player->m_regularTrail->tintWithColor(slot.savedTrailColor);
                slot.player->m_regularTrail->setOpacity(slot.savedTrailOpacity);
            }
            slot.trailSaved = false;
            restoreOutline(slot);
        }
        restoreBg(layer);
        restoreGround(layer);
        gBgOwner = nullptr;
        gBgSaved = false;
        gGroundSaved = false;
        gBgIdApplied = false;
        gBgIdAppliedValue = -1;
    }
    if (gDecorOwner == layer) {
        if (gDecorApplied) {
            scanDecor(layer, true);
            gDecorApplied = false;
        }
        gDecorOwner = nullptr;
    }
    if (gGlowState.owner == layer) {
        if (gGlowState.applied) {
            const auto nodes = glowLayerNodes(layer);
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                if (nodes[i] && gGlowState.saved[i] != 0) {
                    nodes[i]->setVisible(gGlowState.saved[i] == 2);
                }
            }
        }
        gGlowState = GlowState{};
    }
    restoreProgressBar();
    gProgressState = ProgressState{};
    if (gLevelOwner == layer) gLevelOwner = nullptr;
    for (auto& slot : gSlots) slot = PlayerSlot{};
    restoreKitSnapshot();
    if (gTint && gTint->getParent()) gTint->removeFromParentAndCleanup(false);
}

void beforeSceneSwitch() {
    detachTint();
    if (gTint) {
        gTint->release(); // drop our retain; recreated lazily on the next scene
        gTint = nullptr;
    }
    runClipboardAction();
    if (!anyKitMutator() && gKitSaved) restoreKitSnapshot();
}

bool hideParticleDraw() {
    if (!enabled("effects.remove-particles")) return false;
    if (!(bSetting("effects.remove-particles", "player-particles", true) ||
          bSetting("effects.remove-particles", "object-particles", true) ||
          bSetting("effects.remove-particles", "ground-particles", true) ||
          bSetting("effects.remove-particles", "weather", true))) {
        return false;
    }
    return PlayLayer::get() != nullptr;
}

bool skipPulseUpdate() {
    if (!enabled("effects.remove-pulses")) return false;
    return bSetting("effects.remove-pulses", "pulse-triggers", true) ||
           bSetting("effects.remove-pulses", "pulsing-objects", true) ||
           bSetting("effects.remove-pulses", "pulse-orbs", true);
}

bool blockShake() {
    return enabled("effects.remove-camera-effects") &&
           bSetting("effects.remove-camera-effects", "shake", true);
}

bool blockZoom() {
    return enabled("effects.remove-camera-effects") &&
           bSetting("effects.remove-camera-effects", "zoom", true);
}

bool blockColorFlash() {
    if (enabled("effects.remove-flash") &&
        (bSetting("effects.remove-flash", "level-flash", true) ||
         bSetting("effects.remove-flash", "flash-trigger", true))) {
        return true;
    }
    if (enabled("effects.reduced-flash") &&
        bSetting("effects.reduced-flash", "suppress-flash", true)) {
        return true;
    }
    return false;
}

bool blockDeathEffect() {
    if (enabled("cosmetic.death-effect") &&
        bSetting("cosmetic.death-effect", "hide", false)) {
        return true;
    }
    if (enabled("effects.remove-death-effect") &&
        bSetting("effects.remove-death-effect", "death-explosion", true)) {
        return true;
    }
    return false;
}

bool blockSpawnEffect() {
    return enabled("effects.remove-death-effect") &&
           bSetting("effects.remove-death-effect", "spawn-ring", true);
}

int deathEffectOverrideId() {
    if (!enabled("cosmetic.death-effect")) return 0;
    if (!bSetting("cosmetic.death-effect", "override", false)) return 0;
    return std::clamp(iSetting("cosmetic.death-effect", "effect-id", 1), 1, 49);
}

} // namespace pulse::runtime::visualdetail

class $modify(PulseVisualLayer, GJBaseGameLayer) {
    void update(float dt) {
        GJBaseGameLayer::update(dt);
        pulse::runtime::visualdetail::afterUpdate(this, dt);
    }

    void shakeCamera(float duration, float strength, float interval) {
        if (pulse::runtime::visualdetail::blockShake()) return;
        GJBaseGameLayer::shakeCamera(duration, strength, interval);
    }

    void updateZoom(float zoom, float duration, int easing, float rate, int uniqueID, int controlID) {
        if (pulse::runtime::visualdetail::blockZoom()) return;
        GJBaseGameLayer::updateZoom(zoom, duration, easing, rate, uniqueID, controlID);
    }

    void visitWithColorFlash() {
        if (pulse::runtime::visualdetail::blockColorFlash()) return;
        GJBaseGameLayer::visitWithColorFlash();
    }
};

class $modify(PulseVisualPlayLayer, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        pulse::runtime::visualdetail::onAttemptStart(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        pulse::runtime::visualdetail::onPlayerDestroyed(this);
    }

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

class $modify(PulseVisualPlayer, PlayerObject) {
    void playDeathEffect() {
        if (pulse::runtime::visualdetail::blockDeathEffect()) return;
        const int overrideId = pulse::runtime::visualdetail::deathEffectOverrideId();
        if (overrideId > 0) {
            GameManager* gm = GameManager::get();
            if (gm) {
                const int previous = gm->getPlayerDeathEffect();
                gm->setPlayerDeathEffect(overrideId);
                PlayerObject::playDeathEffect();
                gm->setPlayerDeathEffect(previous);
                return;
            }
        }
        PlayerObject::playDeathEffect();
    }

    void playSpawnEffect() {
        if (pulse::runtime::visualdetail::blockSpawnEffect()) return;
        PlayerObject::playSpawnEffect();
    }
};

class $modify(PulseVisualEffectManager, GJEffectManager) {
    void updatePulseEffects(float dt) {
        if (pulse::runtime::visualdetail::skipPulseUpdate()) return;
        GJEffectManager::updatePulseEffects(dt);
    }
};

class $modify(PulseVisualParticle, cocos2d::CCParticleSystemQuad) {
    void draw() {
        if (pulse::runtime::visualdetail::hideParticleDraw()) return;
        cocos2d::CCParticleSystemQuad::draw();
    }
};
