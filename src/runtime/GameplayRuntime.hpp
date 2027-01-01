#pragma once

// Live gameplay timer/status snapshot filled by GameplayRuntime.cpp each
// gameplay update. HUD modules can render the gameplay.level-timer,
// gameplay.attempt-timer, gameplay.session-timer and best-run readouts from
// this data; nothing here changes level state.

#include <cstdint>

namespace pulse::runtime::gameplay {

struct GameplaySnapshot {
    bool active = false;
    double currentPercent = 0.0;
    double attemptTime = 0.0;
    double bestAttemptTime = 0.0;
    double levelTime = 0.0;
    double sessionSeconds = 0.0;
    int attempts = 0;
    int loopCount = 0;
    bool retryPending = false;
    bool practiceMode = false;
};

GameplaySnapshot snapshot();
void resetSessionTimer();

} // namespace pulse::runtime::gameplay
