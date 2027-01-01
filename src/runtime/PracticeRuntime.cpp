#include "runtime/RuntimeSupport.hpp"
#include "runtime/PracticeRuntime.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime::practicedetail {

namespace {

constexpr int kModeCube = 0;
constexpr int kModeShip = 1;
constexpr int kModeBall = 2;
constexpr int kModeUfo = 3;
constexpr int kModeWave = 4;
constexpr int kModeRobot = 5;
constexpr int kModeSpider = 6;
constexpr int kModeSwing = 7;
constexpr double kReferenceSpeed = 311.58;

geode::ListenerHandle gToggleKeyListener;
bool gListenerInstalled = false;
bool gModShift = false;
bool gModCtrl = false;
bool gModAlt = false;

bool gToggleOn = false;
bool gToggleInit = false;
bool gMouseTogglePrev = false;

int gIgnoredDeaths = 0;
int gInvincibleHitsLeft = -1;
bool gNoclipLockedOut = false;

// Noclip accuracy / collision statistics for the current attempt.
std::uint64_t gNoclipFrames = 0;
std::uint64_t gCollisions = 0;
bool gNoclipActiveCached = false;

bool gWantDisableNoclip = false;
bool gWantRestart = false;
bool gWantPause = false;

// Visual feedback tint state.
PlayerObject* gTintPlayer = nullptr;
bool gTintApplied = false;
cocos2d::ccColor3B gTintOriginal{255, 255, 255};

// Per-player mode/mini save state (index 0 = player1, 1 = player2).
struct ModeState {
    int savedMode = -1;
    bool savedMini = false;
    bool miniApplied = false;
};
ModeState gModeState[2];

bool gSizeMiniApplied[2] = {false, false};

// Gravity / speed per-player base value tracking.
struct FieldState {
    double baseGravity = 0.0;
    float baseSpeed = 1.0f;
    bool gravitySaved = false;
    bool speedSaved = false;
};
FieldState gFieldState[2];

// Position/velocity adjustment edge tracking.
bool gPrevPosAdj = false;
int gAppliedPosX = 0;
int gAppliedPosY = 0;
bool gPrevVelAdj = false;
bool gPrevPhysicsReset = false;
bool gPrevTeleport = false;
bool gLastDeathValid = false;
cocos2d::CCPoint gLastDeathPos{0.f, 0.f};

// Saved simulation slots (save/load simulation state).
struct PlayerSnapshot {
    bool valid = false;
    int mode = kModeCube;
    float x = 0.f;
    float y = 0.f;
    double yVel = 0.0;
    double gravity = 1.0;
    float gravityMod = 1.0f;
    float speed = 1.0f;
    bool upsideDown = false;
};
struct SavedSlot {
    bool valid = false;
    PlayerSnapshot players[2];
};
constexpr int kSlotCount = 16;
SavedSlot gSlots[kSlotCount];
bool gPrevSave = false;
bool gPrevLoad = false;

// Rewind ring buffer.
struct RewindEntry {
    double time = 0.0;
    PlayerSnapshot players[2];
};
std::deque<RewindEntry> gRewind;
double gPracticeClock = 0.0;
double gRewindLastUsed = -1.0;
bool gPrevRewind = false;

// Input demo state.
double gClickAccum = 0.0;
bool gClickAlt = false;
bool gPrevClickDemo = false;
double gHoldTimer = 0.0;
bool gHoldActive = false;
bool gHoldPlayer1 = true;
bool gHoldPlayer2 = false;
bool gPrevHoldDemo = false;

double levelPercentOf(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return 0.0;
    const float endX = layer->m_endXPosition;
    if (endX <= 1.0f) return 0.0;
    const double pct = static_cast<double>(player->getPositionX()) / static_cast<double>(endX) * 100.0;
    return std::clamp(pct, 0.0, 100.0);
}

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
    if (key == "Mouse") return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    return false;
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
    const double pct = levelPercentOf(layer, player);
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
        const std::string key = sSetting("practice.toggle-noclip", "key", "N");
        if (key == "Mouse") {
            const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (down && !gMouseTogglePrev) gToggleOn = !gToggleOn;
            gMouseTogglePrev = down;
        }
        if (gToggleOn) return true;
    } else {
        gToggleInit = false;
        gMouseTogglePrev = false;
    }
    (void)layer;
    (void)player;
    return false;
}

double currentAccuracy() {
    const std::uint64_t total = gNoclipFrames + gCollisions;
    if (total == 0) return 100.0;
    return static_cast<double>(gNoclipFrames) * 100.0 / static_cast<double>(total);
}

void queueOnLimitAction(PlayLayer* layer, std::string const& action) {
    if (action == "Restart") {
        gWantRestart = true;
    } else if (action == "Pause") {
        gWantPause = true;
    } else {
        gWantDisableNoclip = true;
    }
    (void)layer;
}

bool shouldBlockDeath(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return false;
    if (!layer->m_player1) return false; // not a live gameplay layer (editor preview, etc.)

    // noclip-managed paths (base practice.noclip plus its section/player/limit qualifiers).
    if (noclipSourcesActive(layer, player)) {
        if (gNoclipLockedOut) return false;
        if (!playerSelected(layer, player)) return false;
        if (!sectionSelected(layer, player)) return false;

        ++gCollisions;
        ++gIgnoredDeaths;

        if (enabled("practice.noclip-death-limit")) {
            const int limit = std::clamp(iSetting("practice.noclip-death-limit", "limit", 3), 1, 100);
            if (gIgnoredDeaths >= limit) {
                queueOnLimitAction(layer, sSetting("practice.noclip-death-limit", "on-limit", "Disable Noclip"));
                gIgnoredDeaths = 0;
            }
        }
        if (enabled("practice.noclip-accuracy-limit")) {
            const double minAccuracy = std::clamp(fSetting("practice.noclip-accuracy-limit", "min-accuracy", 50.0), 1.0, 100.0);
            if (gNoclipFrames > 0 && currentAccuracy() < minAccuracy) {
                queueOnLimitAction(layer, sSetting("practice.noclip-accuracy-limit", "on-limit", "Disable Noclip"));
            }
        }
        if (enabled("practice.noclip-collision-counter")) {
            const int threshold = std::clamp(iSetting("practice.noclip-collision-counter", "reset-threshold", 0), 0, 100);
            if (threshold > 0 && gCollisions >= static_cast<std::uint64_t>(threshold)) {
                gCollisions = 0;
                gNoclipFrames = 0;
            }
        }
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
    gNoclipFrames = 0;
    gCollisions = 0;
    gLastDeathValid = false;
    gHoldActive = false;
    gHoldTimer = 0.0;
}

int playerMode(PlayerObject* p) {
    if (!p) return kModeCube;
    if (p->m_isShip) return kModeShip;
    if (p->m_isBall) return kModeBall;
    if (p->m_isBird) return kModeUfo;
    if (p->m_isDart) return kModeWave;
    if (p->m_isRobot) return kModeRobot;
    if (p->m_isSpider) return kModeSpider;
    if (p->m_isSwing) return kModeSwing;
    return kModeCube;
}

void turnOffModes(PlayerObject* p) {
    if (!p) return;
    if (p->m_isShip) p->toggleFlyMode(false, true);
    if (p->m_isBall) p->toggleRollMode(false, true);
    if (p->m_isBird) p->toggleBirdMode(false, true);
    if (p->m_isDart) p->toggleDartMode(false, true);
    if (p->m_isRobot) p->toggleRobotMode(false, true);
    if (p->m_isSpider) p->toggleSpiderMode(false, true);
    if (p->m_isSwing) p->toggleSwingMode(false, true);
}

bool setPlayerMode(PlayerObject* p, int mode) {
    if (!p) return false;
    if (playerMode(p) == mode) return false;
    turnOffModes(p);
    switch (mode) {
        case kModeShip: p->toggleFlyMode(true, true); break;
        case kModeBall: p->toggleRollMode(true, true); break;
        case kModeUfo: p->toggleBirdMode(true, true); break;
        case kModeWave: p->toggleDartMode(true, true); break;
        case kModeRobot: p->toggleRobotMode(true, true); break;
        case kModeSpider: p->toggleSpiderMode(true, true); break;
        case kModeSwing: p->toggleSwingMode(true, true); break;
        default: break;
    }
    return true;
}

int modeFromName(std::string const& name) {
    if (name == "Ship") return kModeShip;
    if (name == "Ball") return kModeBall;
    if (name == "UFO") return kModeUfo;
    if (name == "Wave") return kModeWave;
    if (name == "Robot") return kModeRobot;
    if (name == "Spider") return kModeSpider;
    if (name == "Swing") return kModeSwing;
    return kModeCube;
}

bool isMini(PlayerObject* p) {
    return p && p->m_vehicleSize <= 0.8f;
}

void restoreModeState(PlayerObject* p, ModeState& st) {
    if (!p) return;
    if (st.savedMode >= 0) {
        setPlayerMode(p, st.savedMode);
        st.savedMode = -1;
    }
    if (st.miniApplied) {
        const bool want = st.savedMini;
        if (isMini(p) != want) p->togglePlayerScale(want, true);
        st.miniApplied = false;
    }
}

PlayerSnapshot capturePlayer(PlayerObject* p) {
    PlayerSnapshot s;
    if (!p) return s;
    s.valid = true;
    s.mode = playerMode(p);
    s.x = p->getPositionX();
    s.y = p->getPositionY();
    s.yVel = p->m_yVelocity;
    s.gravity = p->m_gravity;
    s.gravityMod = p->m_gravityMod;
    s.speed = p->m_playerSpeed;
    s.upsideDown = p->m_isUpsideDown;
    return s;
}

void applyPlayer(PlayerObject* p, PlayerSnapshot const& s) {
    if (!p || !s.valid) return;
    setPlayerMode(p, s.mode);
    p->setPosition(cocos2d::CCPoint{s.x, s.y});
    p->m_yVelocity = s.yVel;
    p->m_gravity = s.gravity;
    p->m_gravityMod = s.gravityMod;
    p->m_playerSpeed = s.speed;
    p->m_isUpsideDown = s.upsideDown;
}

void updateTint(PlayLayer* layer, bool noclipActive) {
    PlayerObject* target = layer ? layer->m_player1 : nullptr;
    const bool want = noclipActive && enabled("practice.noclip-visual-feedback") && target;
    if (want) {
        if (gTintPlayer != target) {
            if (gTintPlayer && gTintApplied) gTintPlayer->setColor(gTintOriginal);
            gTintPlayer = target;
            gTintOriginal = target->getColor();
            gTintApplied = false;
        }
        if (!gTintApplied) {
            target->setColor(cocos2d::ccColor3B{255, 200, 80});
            gTintApplied = true;
        }
    } else if (gTintApplied) {
        if (gTintPlayer) gTintPlayer->setColor(gTintOriginal);
        gTintApplied = false;
        gTintPlayer = nullptr;
    }
}

void updateFieldAdjustments(PlayLayer* layer) {
    PlayerObject* players[2] = {layer ? layer->m_player1 : nullptr, layer ? layer->m_player2 : nullptr};

    const bool grabEnabled = enabled("practice.gravity-adjustment") || enabled("practice.force-gravity");
    const bool speedEnabled = enabled("practice.player-speed-adjustment");
    const double gravityScale = std::clamp(fSetting("practice.gravity-adjustment", "scale", 1.0), 0.25, 4.0);
    const std::string gravityDir = enabled("practice.force-gravity")
        ? sSetting("practice.force-gravity", "direction", "Down")
        : sSetting("practice.gravity-adjustment", "direction", "Normal");
    const float speedMult = static_cast<float>(std::clamp(fSetting("practice.player-speed-adjustment", "multiplier", 1.0), 0.25, 4.0));

    for (int i = 0; i < 2; ++i) {
        PlayerObject* p = players[i];
        if (!p) continue;
        if (grabEnabled) {
            if (!gFieldState[i].gravitySaved) {
                gFieldState[i].baseGravity = p->m_gravity;
                gFieldState[i].gravitySaved = true;
            }
            const double base = gFieldState[i].baseGravity;
            double desired = base * gravityScale;
            if (gravityDir == "Up" || gravityDir == "Inverted") desired = -std::abs(base) * gravityScale;
            else if (gravityDir == "Down") desired = std::abs(base) * gravityScale;
            p->m_gravity = desired;
        } else if (gFieldState[i].gravitySaved) {
            p->m_gravity = gFieldState[i].baseGravity;
            gFieldState[i].gravitySaved = false;
        }
        if (speedEnabled) {
            if (!gFieldState[i].speedSaved) {
                gFieldState[i].baseSpeed = p->m_playerSpeed;
                gFieldState[i].speedSaved = true;
            }
            p->m_playerSpeed = gFieldState[i].baseSpeed * speedMult;
        } else if (gFieldState[i].speedSaved) {
            p->m_playerSpeed = gFieldState[i].baseSpeed;
            gFieldState[i].speedSaved = false;
        }
    }
}

void updateModeAdjustments(PlayLayer* layer) {
    PlayerObject* players[2] = {layer ? layer->m_player1 : nullptr, layer ? layer->m_player2 : nullptr};
    const bool gamemodeOn = enabled("practice.gamemode-selector");
    const int targetMode = gamemodeOn ? modeFromName(sSetting("practice.gamemode-selector", "mode", "Cube")) : kModeCube;
    const bool miniModuleOn = enabled("practice.force-mini");
    const std::string miniState = sSetting("practice.force-mini", "state", "Force Mini");
    const std::string miniPlayers = sSetting("practice.force-mini", "players", "Both");

    for (int i = 0; i < 2; ++i) {
        PlayerObject* p = players[i];
        if (!p) continue;
        ModeState& st = gModeState[i];

        if (gamemodeOn) {
            if (st.savedMode < 0) st.savedMode = playerMode(p);
            setPlayerMode(p, targetMode);
        } else if (st.savedMode >= 0) {
            setPlayerMode(p, st.savedMode);
            st.savedMode = -1;
        }

        bool wantMini = false;
        bool haveMiniChoice = false;
        if (miniModuleOn) {
            const bool applies = miniPlayers == "Both" ||
                (i == 0 && miniPlayers == "Player 1") ||
                (i == 1 && miniPlayers == "Player 2");
            if (applies && miniState != "Leave") {
                wantMini = miniState == "Force Mini";
                haveMiniChoice = true;
            }
        }
        if (!haveMiniChoice && enabled("practice.player-size-adjustment")) {
            wantMini = fSetting("practice.player-size-adjustment", "scale", 1.0) <= 0.75;
            haveMiniChoice = true;
        }
        if (haveMiniChoice) {
            if (!st.miniApplied) {
                st.savedMini = isMini(p);
                st.miniApplied = true;
            }
            if (isMini(p) != wantMini) p->togglePlayerScale(wantMini, true);
        } else if (st.miniApplied) {
            if (isMini(p) != st.savedMini) p->togglePlayerScale(st.savedMini, true);
            st.miniApplied = false;
        }
    }
    (void)gSizeMiniApplied;
}

void updatePositionAndVelocity(PlayLayer* layer) {
    PlayerObject* p = layer ? layer->m_player1 : nullptr;
    if (!p) return;

    if (enabled("practice.position-adjustment")) {
        const int wantX = std::clamp(iSetting("practice.position-adjustment", "x", 0), -10000, 10000);
        const int wantY = std::clamp(iSetting("practice.position-adjustment", "y", 0), -10000, 10000);
        const int dx = wantX - gAppliedPosX;
        const int dy = wantY - gAppliedPosY;
        if (dx != 0 || dy != 0) {
            const cocos2d::CCPoint pos = p->getPosition();
            p->setPosition(cocos2d::CCPoint{pos.x + static_cast<float>(dx), pos.y + static_cast<float>(dy)});
            gAppliedPosX = wantX;
            gAppliedPosY = wantY;
        }
        gPrevPosAdj = true;
    } else if (gPrevPosAdj) {
        gAppliedPosX = 0;
        gAppliedPosY = 0;
        gPrevPosAdj = false;
    }

    const bool velAdj = enabled("practice.velocity-adjustment");
    if (velAdj && !gPrevVelAdj) {
        const double yOff = static_cast<double>(std::clamp(iSetting("practice.velocity-adjustment", "y-offset", 0), -100, 100));
        p->m_yVelocity += (yOff / 100.0) * kReferenceSpeed;
    }
    gPrevVelAdj = velAdj;

    const bool physicsReset = enabled("practice.physics-reset");
    if (physicsReset && !gPrevPhysicsReset) {
        if (bSetting("practice.physics-reset", "clear-velocity", true)) p->m_yVelocity = 0.0;
    }
    gPrevPhysicsReset = physicsReset;

    const bool teleport = enabled("practice.practice-teleport");
    if (teleport && !gPrevTeleport) {
        if (sSetting("practice.practice-teleport", "target", "Cursor") == "Saved Point" && gLastDeathValid) {
            p->setPosition(gLastDeathPos);
        }
    }
    gPrevTeleport = teleport;
}

void updateSnapshots(PlayLayer* layer) {
    if (!layer || !layer->m_player1) return;

    const bool doSave = enabled("practice.save-simulation-state");
    if (doSave && !gPrevSave) {
        const int slot = std::clamp(iSetting("practice.save-simulation-state", "slot", 1), 1, kSlotCount) - 1;
        gSlots[slot].players[0] = capturePlayer(layer->m_player1);
        gSlots[slot].players[1] = capturePlayer(layer->m_player2);
        gSlots[slot].valid = true;
    }
    gPrevSave = doSave;

    const bool doLoad = enabled("practice.load-simulation-state");
    if (doLoad && !gPrevLoad) {
        const int slot = std::clamp(iSetting("practice.load-simulation-state", "slot", 1), 1, kSlotCount) - 1;
        if (gSlots[slot].valid) {
            applyPlayer(layer->m_player1, gSlots[slot].players[0]);
            if (layer->m_player2) applyPlayer(layer->m_player2, gSlots[slot].players[1]);
        }
    }
    gPrevLoad = doLoad;

    const bool rewind = enabled("practice.rewind-simulation");
    if (rewind) {
        RewindEntry entry;
        entry.time = gPracticeClock;
        entry.players[0] = capturePlayer(layer->m_player1);
        entry.players[1] = capturePlayer(layer->m_player2);
        gRewind.push_back(entry);
        while (gRewind.size() > 4096) gRewind.pop_front();
        if (!gPrevRewind) {
            const double window = std::clamp(fSetting("practice.rewind-simulation", "seconds", 5.0), 1.0, 30.0);
            const double cutoff = gPracticeClock - window;
            RewindEntry chosen = gRewind.front();
            for (auto const& e : gRewind) {
                if (e.time <= cutoff) chosen = e;
                else break;
            }
            applyPlayer(layer->m_player1, chosen.players[0]);
            if (layer->m_player2) applyPlayer(layer->m_player2, chosen.players[1]);
            gRewindLastUsed = chosen.time;
            gRewind.clear();
        }
    } else if (gPrevRewind) {
        gRewind.clear();
    }
    gPrevRewind = rewind;
    (void)gRewindLastUsed;
}

void updateInputDemos(PlayLayer* layer) {
    if (!layer) return;

    const bool clickDemo = enabled("practice.automatic-click-pattern-demo");
    if (clickDemo) {
        const double cps = std::clamp(fSetting("practice.automatic-click-pattern-demo", "cps", 8.0), 1.0, 30.0);
        const std::string pattern = sSetting("practice.automatic-click-pattern-demo", "pattern", "Single");
        const double interval = 1.0 / cps;
        gClickAccum += 1.0 / 60.0;
        int guard = 0;
        while (gClickAccum >= interval && guard < 4) {
            gClickAccum -= interval;
            int count = 1;
            if (pattern == "Double") count = 2;
            else if (pattern == "Triple") count = 3;
            else if (pattern == "Alternating") {
                count = gClickAlt ? 2 : 1;
                gClickAlt = !gClickAlt;
            }
            for (int i = 0; i < count; ++i) {
                layer->handleButton(true, 1, true);
                layer->handleButton(false, 1, true);
            }
            ++guard;
        }
    } else if (gPrevClickDemo) {
        gClickAccum = 0.0;
        gClickAlt = false;
    }
    gPrevClickDemo = clickDemo;

    const bool holdDemo = enabled("practice.hold-duration-demonstration");
    if (holdDemo) {
        const std::string target = sSetting("practice.hold-duration-demonstration", "target", "Player 1");
        const double holdSeconds = static_cast<double>(std::clamp(iSetting("practice.hold-duration-demonstration", "duration-ticks", 120), 1, 1200)) / 240.0;
        if (!gPrevHoldDemo) {
            gHoldPlayer1 = target == "Player 1" || target == "Both";
            gHoldPlayer2 = target == "Player 2" || target == "Both";
            if (gHoldPlayer1) layer->handleButton(true, 1, true);
            if (gHoldPlayer2) layer->handleButton(true, 1, false);
            gHoldActive = true;
            gHoldTimer = 0.0;
        }
        if (gHoldActive) {
            gHoldTimer += 1.0 / 60.0;
            if (gHoldTimer >= holdSeconds) {
                if (gHoldPlayer1) layer->handleButton(false, 1, true);
                if (gHoldPlayer2) layer->handleButton(false, 1, false);
                gHoldActive = false;
            }
        }
    } else if (gPrevHoldDemo && gHoldActive) {
        if (gHoldPlayer1) layer->handleButton(false, 1, true);
        if (gHoldPlayer2) layer->handleButton(false, 1, false);
        gHoldActive = false;
    }
    gPrevHoldDemo = holdDemo;
}

} // namespace

void fillSnapshot(practice::PracticeSnapshot& out) {
    PlayLayer* layer = PlayLayer::get();
    out.active = layer != nullptr && layer->m_player1 != nullptr;
    out.noclipActive = gNoclipActiveCached;
    out.toggleNoclip = gToggleOn;
    out.noclipAccuracy = currentAccuracy();
    out.survivedFrames = gNoclipFrames;
    out.collisions = gCollisions;
    if (layer && layer->m_player1) {
        PlayerObject* p = layer->m_player1;
        out.playerX = p->getPositionX();
        out.playerY = p->getPositionY();
        out.velocityY = p->m_yVelocity;
        out.gravity = p->m_gravity;
        out.playerSpeed = p->m_playerSpeed;
        out.attempts = layer->m_attempts;
        out.attemptTime = layer->m_attemptTime;
        out.levelTime = layer->m_timePlayed;
        out.randomSeed = layer->m_randomSeed;
        out.tickIndex = layer->m_tickIndex;
    }
    out.invincibleHitsLeft = gInvincibleHitsLeft;
    for (int i = 0; i < kSlotCount; ++i) out.saveSlotFilled[i] = gSlots[i].valid;
}

void clearSavedSlotsImpl() {
    for (int i = 0; i < kSlotCount; ++i) gSlots[i].valid = false;
}

} // namespace pulse::runtime::practicedetail

namespace pulse::runtime::practice {

PracticeSnapshot snapshot() {
    PracticeSnapshot s;
    practicedetail::fillSnapshot(s);
    return s;
}

void clearSavedSlots() {
    practicedetail::clearSavedSlotsImpl();
}

} // namespace pulse::runtime::practice

using namespace pulse::runtime;
using namespace pulse::runtime::practicedetail;

class $modify(PulsePracticeRuntimeLayer, GJBaseGameLayer) {
    void update(float dt) {
        ensureListener();
        PlayLayer* play = PlayLayer::get();
        if (!play || static_cast<GJBaseGameLayer*>(play) != this || dt <= 0.0f) {
            GJBaseGameLayer::update(dt);
            return;
        }

        if (gWantRestart) {
            gWantRestart = false;
            play->resetLevelFromStart();
            return;
        }
        if (gWantPause) {
            gWantPause = false;
            play->pauseGame(false);
            return;
        }
        if (gWantDisableNoclip) {
            gWantDisableNoclip = false;
            gNoclipLockedOut = true;
        }

        gPracticeClock += static_cast<double>(dt);

        PlayerObject* p1 = play->m_player1;
        const bool noclipActive = p1 && noclipSourcesActive(play, p1) && !gNoclipLockedOut;
        gNoclipActiveCached = noclipActive;
        if (noclipActive) ++gNoclipFrames;

        updateTint(play, noclipActive);
        updateFieldAdjustments(play);
        updateModeAdjustments(play);
        updatePositionAndVelocity(play);
        updateSnapshots(play);
        updateInputDemos(play);

        GJBaseGameLayer::update(dt);
    }
};

class $modify(PulsePracticeDeathLayer, PlayLayer) {
    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (player) {
            gLastDeathPos = cocos2d::CCPoint{player->getPositionX(), player->getPositionY()};
            gLastDeathValid = true;
        }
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

    void onExit() {
        for (int i = 0; i < 2; ++i) {
            PlayerObject* p = i == 0 ? this->m_player1 : this->m_player2;
            restoreModeState(p, gModeState[i]);
            gFieldState[i].gravitySaved = false;
            gFieldState[i].speedSaved = false;
        }
        if (gTintApplied && gTintPlayer) {
            gTintPlayer->setColor(gTintOriginal);
            gTintApplied = false;
            gTintPlayer = nullptr;
        }
        if (gHoldActive) {
            if (gHoldPlayer1) this->handleButton(false, 1, true);
            if (gHoldPlayer2) this->handleButton(false, 1, false);
            gHoldActive = false;
        }
        PlayLayer::onExit();
    }
};

$on_mod(Loaded) {
    pulse::runtime::practicedetail::ensureListener();
}
