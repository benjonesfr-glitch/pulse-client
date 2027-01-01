#pragma once

// Live input statistics captured from gameplay button events by
// InputRuntime.cpp. HUD/overlay code can read these snapshots for the
// input.* display modules; nothing here mutates or synthesizes input.

#include <cstdint>
#include <vector>

namespace pulse::runtime::input {

struct InputEvent {
    double timeSeconds = 0.0;
    int button = 0;
    bool down = false;
    bool playerOne = true;
};

struct InputSnapshot {
    std::uint64_t presses = 0;
    std::uint64_t releases = 0;
    double currentCps = 0.0;
    double averageCps = 0.0;
    double maximumCps = 0.0;
    double lastHoldMs = 0.0;
    double lastReleaseMs = 0.0;
    double lastGapMs = 0.0;
    bool playerOneHeld = false;
    bool playerTwoHeld = false;
    std::vector<InputEvent> recent;
};

InputSnapshot snapshot();
void reset();
void recordEvent(bool down, int button, bool isPlayer1);

} // namespace pulse::runtime::input
