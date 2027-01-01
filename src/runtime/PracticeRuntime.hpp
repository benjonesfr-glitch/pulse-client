#pragma once

// Live practice/simulation state captured by PracticeRuntime.cpp. Overlay and
// HUD modules can read this snapshot for the practice.* inspectors, noclip
// accuracy display and score readouts. Values are refreshed every gameplay
// update and reflect the most recent active PlayLayer.

#include <cstdint>

namespace pulse::runtime::practice {

struct PracticeSnapshot {
    bool active = false;
    bool noclipActive = false;
    bool toggleNoclip = false;
    double noclipAccuracy = 100.0;
    std::uint64_t survivedFrames = 0;
    std::uint64_t collisions = 0;
    double playerX = 0.0;
    double playerY = 0.0;
    double velocityY = 0.0;
    double gravity = 1.0;
    float playerSpeed = 1.0f;
    int attempts = 0;
    double attemptTime = 0.0;
    double levelTime = 0.0;
    std::uint64_t randomSeed = 0;
    int tickIndex = 0;
    int invincibleHitsLeft = -1;
    bool saveSlotFilled[16] = {};
};

PracticeSnapshot snapshot();
void clearSavedSlots();

} // namespace pulse::runtime::practice
