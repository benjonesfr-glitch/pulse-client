#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>

using namespace geode::prelude;

namespace pulse::runtime::speeddetail {

namespace {

geode::ListenerHandle gKeyListener;
bool gListenerInstalled = false;
bool gModShift = false;
bool gModCtrl = false;
bool gModAlt = false;

bool gPrevTempSlow = false;
bool gPrevFrameStep = false;
bool gPrevTickStep = false;
bool gPrevAdvanceOne = false;
bool gPrevAdvanceMany = false;

double gSmoothMultiplier = 1.0;
double gSlowUntilSeconds = 0.0;
double gSlowTarget = 0.5;
bool gNormalUntilReset = false;
int gPendingTicks = 0;
int gPendingFrames = 0;

double nowSeconds() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

double parsePreset(std::string const& text) {
    if (text.size() < 2) return 1.0;
    try {
        std::size_t consumed = 0;
        double value = std::stod(text, &consumed);
        if (consumed == 0) return 1.0;
        return std::clamp(value, 0.01, 10.0);
    } catch (...) {
        return 1.0;
    }
}

void ensureListener() {
    if (gListenerInstalled) return;
    gListenerInstalled = true;
    // KeyboardInputData::key is a cocos key code; modifiers is a bitmask of
    // Shift/Ctrl/Alt/... exposed by Geode. Track the three hold modifiers here.
    gKeyListener = geode::KeyboardInputEvent().listen([](geode::KeyboardInputData& data) {
        const auto mods = static_cast<std::uint8_t>(data.modifiers);
        gModShift = (mods & 1u) != 0;
        gModCtrl = (mods & 2u) != 0;
        gModAlt = (mods & 4u) != 0;
    });
}

bool holdKeyActive(std::string const& key) {
    if (key == "Shift") return gModShift;
    if (key == "Ctrl") return gModCtrl;
    if (key == "Alt") return gModAlt;
    return false; // Mouse4 / Mouse5 hold keys are not polled by this runtime.
}

double presetOrMultiplier(std::string_view id) {
    std::string const preset = sSetting(id, "preset", "1.00x");
    double const mult = std::clamp(fSetting(id, "multiplier", 1.0), 0.01, 10.0);
    if (!preset.empty() && preset != "1.00x") return parsePreset(preset);
    return mult;
}

double baseMultiplierFromModules() {
    if (enabled("speedhack.exact-speed-input")) {
        return std::clamp(fSetting("speedhack.exact-speed-input", "value", 1.0), 0.01, 10.0);
    }
    if (enabled("speedhack.speed-slider")) {
        return std::clamp(fSetting("speedhack.speed-slider", "value", 1.0), 0.01, 10.0);
    }
    if (enabled("speedhack.speed-presets")) {
        return parsePreset(sSetting("speedhack.speed-presets", "preset", "1.00x"));
    }
    if (enabled("speedhack.speedhack")) {
        return presetOrMultiplier("speedhack.speedhack");
    }
    return 1.0;
}

double computeTargetMultiplier() {
    if (gNormalUntilReset) return 1.0;

    double target = baseMultiplierFromModules();

    const double now = nowSeconds();
    if (now < gSlowUntilSeconds) {
        target = std::min(target, gSlowTarget);
    }

    if (enabled("speedhack.hold-to-slow-down") && holdKeyActive(sSetting("speedhack.hold-to-slow-down", "key", "Shift"))) {
        target = std::min(target, std::clamp(fSetting("speedhack.hold-to-slow-down", "target", 0.25), 0.01, 1.0));
    }
    if (enabled("speedhack.hold-to-speed-up") && holdKeyActive(sSetting("speedhack.hold-to-speed-up", "key", "Shift"))) {
        target = std::max(target, std::clamp(fSetting("speedhack.hold-to-speed-up", "target", 2.0), 1.0, 10.0));
    }

    const bool tempSlow = enabled("speedhack.temporary-slow-motion");
    if (tempSlow && !gPrevTempSlow) {
        gSlowTarget = std::clamp(fSetting("speedhack.temporary-slow-motion", "target", 0.5), 0.01, 1.0);
        gSlowUntilSeconds = now + std::clamp(fSetting("speedhack.temporary-slow-motion", "duration", 1.0), 0.1, 10.0);
        target = std::min(target, gSlowTarget);
    }
    gPrevTempSlow = tempSlow;

    return std::clamp(target, 0.01, 10.0);
}

float currentFrameDelta(float dt) {
    const double rawDt = std::max(0.0, static_cast<double>(dt));
    double const target = computeTargetMultiplier();

    if (enabled("speedhack.smooth-speed-transitions")) {
        double const duration = std::clamp(fSetting("speedhack.smooth-speed-transitions", "duration", 0.2), 0.01, 2.0);
        double const alpha = std::clamp(rawDt / duration, 0.0, 1.0);
        gSmoothMultiplier += (target - gSmoothMultiplier) * alpha;
        if (std::abs(target - gSmoothMultiplier) < 0.0005) gSmoothMultiplier = target;
    } else {
        gSmoothMultiplier = target;
    }

    // Bound the delivered delta so a 10x multiplier on a hitched frame cannot
    // hand the physics stepper a multi-second jump.
    double scaled = rawDt * std::clamp(gSmoothMultiplier, 0.01, 10.0);
    return static_cast<float>(std::clamp(scaled, 0.0, 1.0));
}

void resetTransientState() {
    gSmoothMultiplier = 1.0;
    gSlowUntilSeconds = 0.0;
    gNormalUntilReset = false;
    gPendingTicks = 0;
    gPendingFrames = 0;
    gPrevTempSlow = false;
    gPrevFrameStep = false;
    gPrevTickStep = false;
    gPrevAdvanceOne = false;
    gPrevAdvanceMany = false;
}

} // namespace

} // namespace pulse::runtime::speeddetail

using namespace pulse::runtime;
using namespace pulse::runtime::speeddetail;

class $modify(PulseSpeedhackLayer, GJBaseGameLayer) {
    void update(float dt) {
        ensureListener();
        PlayLayer* play = PlayLayer::get();
        if (!play || static_cast<GJBaseGameLayer*>(play) != this || dt <= 0.0f || play->m_isPaused) {
            GJBaseGameLayer::update(dt);
            return;
        }

        const bool freeze = enabled("speedhack.simulation-freeze") || enabled("practice.freeze-simulation");

        const bool frameStep = enabled("speedhack.frame-step");
        if (frameStep && !gPrevFrameStep) {
            int amount = iSetting("speedhack.frame-step", "frames", 1);
            if (enabled("speedhack.custom-step-amount") && sSetting("speedhack.custom-step-amount", "unit", "Ticks") == "Frames") {
                amount = iSetting("speedhack.custom-step-amount", "amount", amount);
            }
            gPendingFrames += std::clamp(amount, 1, 120);
        }
        gPrevFrameStep = frameStep;

        const bool tickStep = enabled("speedhack.tick-step");
        if (tickStep && !gPrevTickStep) {
            int amount = iSetting("speedhack.tick-step", "ticks", 1);
            if (enabled("speedhack.custom-step-amount") && sSetting("speedhack.custom-step-amount", "unit", "Ticks") == "Ticks") {
                amount = iSetting("speedhack.custom-step-amount", "amount", amount);
            }
            gPendingTicks += std::clamp(amount, 1, 240);
        }
        gPrevTickStep = tickStep;

        const bool advanceOne = enabled("practice.advance-one-tick");
        if (advanceOne && !gPrevAdvanceOne) {
            if (sSetting("practice.advance-one-tick", "unit", "Tick") == "Frame") {
                ++gPendingFrames;
            } else {
                ++gPendingTicks;
            }
        }
        gPrevAdvanceOne = advanceOne;

        const bool advanceMany = enabled("practice.advance-multiple-ticks");
        if (advanceMany && !gPrevAdvanceMany) {
            gPendingTicks += std::clamp(iSetting("practice.advance-multiple-ticks", "ticks", 10), 1, 240);
        }
        gPrevAdvanceMany = advanceMany;

        if (freeze) {
            if (gPendingTicks > 0) {
                --gPendingTicks;
                // Advance exactly one 240 Hz simulation tick.
                GJBaseGameLayer::update(static_cast<float>(pulse::kSimulationTickMs / 1000.0));
                return;
            }
            if (gPendingFrames > 0) {
                --gPendingFrames;
                GJBaseGameLayer::update(dt);
                return;
            }
            return; // frozen: physics does not advance
        }

        // Pending steps only matter while frozen; drop stale requests.
        gPendingTicks = 0;
        gPendingFrames = 0;

        float const scaled = currentFrameDelta(dt);
        GJBaseGameLayer::update(scaled);
    }
};

class $modify(PulseSpeedhackPlayLayer, PlayLayer) {
    void resetLevel() {
        resetTransientState();
        PlayLayer::resetLevel();
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        const double now = nowSeconds();
        if (enabled("speedhack.slow-motion-on-death")) {
            gSlowTarget = std::clamp(fSetting("speedhack.slow-motion-on-death", "target", 0.25), 0.01, 1.0);
            gSlowUntilSeconds = now + std::clamp(fSetting("speedhack.slow-motion-on-death", "duration", 1.5), 0.1, 10.0);
        }
        if (enabled("speedhack.restore-normal-speed")) {
            const std::string trigger = sSetting("speedhack.restore-normal-speed", "trigger", "All");
            if (trigger == "On Death" || trigger == "All") gNormalUntilReset = true;
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void onExit() {
        if (enabled("speedhack.restore-normal-speed")) {
            const std::string trigger = sSetting("speedhack.restore-normal-speed", "trigger", "All");
            if (trigger == "On Exit" || trigger == "All") gNormalUntilReset = true;
        }
        PlayLayer::onExit();
    }
};
