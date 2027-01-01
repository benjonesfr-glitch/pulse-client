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

void record(bool down, int button, bool isPlayer1) {
    State& s = state();
    const double now = nowSeconds();
    const int playerIndex = isPlayer1 ? 0 : 1;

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
        if (primary) {
            if (s.lastPressTime >= 0.0) s.lastGapMs = (now - s.lastPressTime) * 1000.0;
            if (s.lastReleaseTime >= 0.0) s.lastReleaseMs = (now - s.lastReleaseTime) * 1000.0;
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
                s.lastHoldMs = (now - s.playerPressTime[playerIndex]) * 1000.0;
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
