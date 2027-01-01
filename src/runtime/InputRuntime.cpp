#include "runtime/RuntimeSupport.hpp"
#include "runtime/InputRuntime.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

using namespace geode::prelude;

namespace pulse::runtime::input {

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t kHistoryCap = 100;
constexpr std::size_t kCpsWindowCap = 4096;

struct State {
    Clock::time_point start = Clock::now();
    std::uint64_t presses = 0;
    std::uint64_t releases = 0;
    std::uint64_t totalEvents = 0;
    std::deque<double> pressTimes;   // all press timestamps, bounded
    std::deque<InputEvent> history;
    double lastPressTime = -1.0;
    double lastReleaseTime = -1.0;
    double lastHoldMs = 0.0;
    double lastReleaseMs = 0.0;
    double lastGapMs = 0.0;
    double maxCps = 0.0;
    bool playerHeld[2] = {false, false};
    double playerPressTime[2] = {-1.0, -1.0};
    int playerButton[2] = {0, 0};
    double playerLastDownTime[2] = {-1.0, -1.0};

    // Aggregated timing/diagnostic counters.
    double holdSumMs = 0.0;
    double releaseSumMs = 0.0;
    double gapSumMs = 0.0;
    double maxGapMs = 0.0;
    std::uint64_t holdSamples = 0;
    std::uint64_t releaseSamples = 0;
    std::uint64_t gapSamples = 0;
    std::uint64_t doubleInputs = 0;
    std::uint64_t missedInputs = 0;
    std::uint64_t duplicateEvents = 0;
};

State& state() {
    static State s;
    return s;
}

double nowSeconds() {
    State& s = state();
    return std::chrono::duration<double>(Clock::now() - s.start).count();
}

double cpsInWindow(const std::deque<double>& times, double now, double windowSeconds) {
    const double cutoff = now - windowSeconds;
    std::size_t count = 0;
    for (auto it = times.rbegin(); it != times.rend(); ++it) {
        if (*it < cutoff) break;
        ++count;
    }
    return static_cast<double>(count) / windowSeconds;
}

double duplicateWindowMs() {
    if (!pulse::runtime::enabled("input.duplicate-event-diagnostics")) return 10.0;
    return std::clamp(static_cast<double>(pulse::runtime::iSetting("input.duplicate-event-diagnostics", "window-ms", 10)), 0.0, 100.0);
}

double doubleInputWindowMs() {
    if (!pulse::runtime::enabled("input.double-input-detection")) return 0.0;
    const int ticks = std::clamp(pulse::runtime::iSetting("input.double-input-detection", "window-ticks", 2), 1, 24);
    return static_cast<double>(ticks) * (1000.0 / 240.0);
}

double missedHoldLimitMs() {
    if (!pulse::runtime::enabled("input.missed-input-detection")) return -1.0;
    const std::string mode = pulse::runtime::sSetting("input.missed-input-detection", "mode", "Both");
    if (mode != "Sustained Hold" && mode != "Both") return -1.0;
    const int ticks = std::clamp(pulse::runtime::iSetting("input.missed-input-detection", "max-hold-ticks", 240), 1, 1200);
    return static_cast<double>(ticks) * (1000.0 / 240.0);
}

void record(bool down, int button, bool isPlayer1) {
    State& s = state();
    const double now = nowSeconds();
    const int playerIndex = isPlayer1 ? 0 : 1;
    ++s.totalEvents;

    InputEvent event;
    event.timeSeconds = now;
    event.button = button;
    event.down = down;
    event.playerOne = isPlayer1;
    s.history.push_back(event);
    while (s.history.size() > kHistoryCap) s.history.pop_front();

    // The game reports button id 1 as the primary jump click and 2 as the
    // secondary/dual click; statistics track primary presses for CPS.
    const bool primary = button == 1;

    if (down) {
        ++s.presses;
        const double dupWindow = duplicateWindowMs();
        if (s.playerHeld[playerIndex] && s.playerButton[playerIndex] == button &&
            s.playerPressTime[playerIndex] >= 0.0 &&
            (now - s.playerPressTime[playerIndex]) * 1000.0 <= dupWindow) {
            ++s.duplicateEvents;
        }
        const double doubleWindow = doubleInputWindowMs();
        if (doubleWindow > 0.0 && s.playerLastDownTime[playerIndex] >= 0.0 &&
            (now - s.playerLastDownTime[playerIndex]) * 1000.0 <= doubleWindow) {
            ++s.doubleInputs;
        }
        s.playerLastDownTime[playerIndex] = now;

        if (primary) {
            if (s.lastPressTime >= 0.0) {
                const double gap = (now - s.lastPressTime) * 1000.0;
                s.lastGapMs = gap;
                s.gapSumMs += gap;
                ++s.gapSamples;
                s.maxGapMs = std::max(s.maxGapMs, gap);
            }
            if (s.lastReleaseTime >= 0.0) {
                const double releaseGap = (now - s.lastReleaseTime) * 1000.0;
                s.lastReleaseMs = releaseGap;
                s.releaseSumMs += releaseGap;
                ++s.releaseSamples;
            }
            s.lastPressTime = now;
            s.pressTimes.push_back(now);
            while (s.pressTimes.size() > kCpsWindowCap) s.pressTimes.pop_front();
            s.maxCps = std::max(s.maxCps, cpsInWindow(s.pressTimes, now, 1.0));
        }
        if (!s.playerHeld[playerIndex]) {
            s.playerHeld[playerIndex] = true;
            s.playerPressTime[playerIndex] = now;
            s.playerButton[playerIndex] = button;
        }
    } else {
        ++s.releases;
        if (s.playerHeld[playerIndex] && s.playerButton[playerIndex] == button) {
            s.playerHeld[playerIndex] = false;
            if (s.playerPressTime[playerIndex] >= 0.0) {
                const double holdMs = (now - s.playerPressTime[playerIndex]) * 1000.0;
                s.lastHoldMs = holdMs;
                s.holdSumMs += holdMs;
                ++s.holdSamples;
                const double missedLimit = missedHoldLimitMs();
                if (missedLimit > 0.0 && holdMs > missedLimit) {
                    ++s.missedInputs;
                }
            }
            s.playerPressTime[playerIndex] = -1.0;
            s.playerButton[playerIndex] = 0;
        }
        if (primary) s.lastReleaseTime = now;
    }
}

} // namespace

void recordEvent(bool down, int button, bool isPlayer1) {
    record(down, button, isPlayer1);
}

InputSnapshot snapshot() {
    State& s = state();
    const double now = nowSeconds();
    InputSnapshot out;
    out.presses = s.presses;
    out.releases = s.releases;
    out.totalEvents = s.totalEvents;
    out.currentCps = cpsInWindow(s.pressTimes, now, 1.0);
    const double sampleSpan = std::clamp(now, 1.0, 10.0);
    const double cutoff = now - sampleSpan;
    std::size_t inWindow = 0;
    for (auto it = s.pressTimes.rbegin(); it != s.pressTimes.rend(); ++it) {
        if (*it < cutoff) break;
        ++inWindow;
    }
    out.averageCps = static_cast<double>(inWindow) / sampleSpan;
    out.maximumCps = s.maxCps;
    out.lastHoldMs = s.lastHoldMs;
    out.lastReleaseMs = s.lastReleaseMs;
    out.lastGapMs = s.lastGapMs;
    out.averageHoldMs = s.holdSamples > 0 ? s.holdSumMs / static_cast<double>(s.holdSamples) : 0.0;
    out.averageReleaseMs = s.releaseSamples > 0 ? s.releaseSumMs / static_cast<double>(s.releaseSamples) : 0.0;
    out.averageGapMs = s.gapSamples > 0 ? s.gapSumMs / static_cast<double>(s.gapSamples) : 0.0;
    out.maxGapMs = s.maxGapMs;
    out.timingSamples = s.gapSamples;
    out.doubleInputs = s.doubleInputs;
    out.missedInputs = s.missedInputs;
    out.duplicateEvents = s.duplicateEvents;
    out.playerOneHeld = s.playerHeld[0];
    out.playerTwoHeld = s.playerHeld[1];
    out.recent.assign(s.history.begin(), s.history.end());
    return out;
}

void reset() {
    State& s = state();
    s = State{};
    s.start = Clock::now();
}

} // namespace pulse::runtime::input

using namespace pulse::runtime;

class $modify(PulseInputRuntimeLayer, GJBaseGameLayer) {
    void handleButton(bool down, int button, bool isPlayer1) {
        pulse::runtime::input::recordEvent(down, button, isPlayer1);
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};
