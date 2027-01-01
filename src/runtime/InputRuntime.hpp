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
    // Lifetime totals since the last reset().
    std::uint64_t presses = 0;
    std::uint64_t releases = 0;
    std::uint64_t totalEvents = 0;
    // Rate metrics.
    double currentCps = 0.0;
    double averageCps = 0.0;
    double maximumCps = 0.0;
    // Timing samples (milliseconds).
    double lastHoldMs = 0.0;
    double lastReleaseMs = 0.0;
    double lastGapMs = 0.0;
    double averageHoldMs = 0.0;
    double averageReleaseMs = 0.0;
    double averageGapMs = 0.0;
    double maxGapMs = 0.0;
    std::uint64_t timingSamples = 0;
    // Diagnostics counters.
    std::uint64_t doubleInputs = 0;
    std::uint64_t missedInputs = 0;
    std::uint64_t duplicateEvents = 0;
    // Held state.
    bool playerOneHeld = false;
    bool playerTwoHeld = false;
    std::vector<InputEvent> recent;
};

InputSnapshot snapshot();
void reset();
void recordEvent(bool down, int button, bool isPlayer1);

} // namespace pulse::runtime::input
