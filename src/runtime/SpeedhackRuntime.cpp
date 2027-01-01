#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/Keyboard.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <string>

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
bool gPrevClassic = false;
bool gPrevRamp = false;
bool gPrevProgression = false;
bool gPrevCustomMs = false;

double gSmoothMultiplier = 1.0;
double gSlowUntilSeconds = 0.0;
double gSlowTarget = 0.5;
bool gNormalUntilReset = false;
int gPendingTicks = 0;
int gPendingFrames = 0;
double gPendingMs = 0.0;

double gClassicAccumulator = 0.0;
double gRampStartSeconds = 0.0;
double gProgressionSpeed = 0.7;
int gProgressionSuccesses = 0;
int gProgressionFailures = 0;
int gProgressionBucket = 0;

bool gAudioForced = false;
float gAudioLastApplied = 1.0f;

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
    if (key == "Mouse4") return (GetAsyncKeyState(VK_XBUTTON1) & 0x8000) != 0;
    if (key == "Mouse5") return (GetAsyncKeyState(VK_XBUTTON2) & 0x8000) != 0;
    return false;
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
        const double low = std::clamp(fSetting("speedhack.speed-slider", "min", 0.01), 0.01, 1.0);
        const double high = std::clamp(fSetting("speedhack.speed-slider", "max", 2.0), 1.0, 10.0);
        return std::clamp(fSetting("speedhack.speed-slider", "value", 1.0), std::min(low, high), std::max(low, high));
    }
    if (enabled("speedhack.speed-presets")) {
        return parsePreset(sSetting("speedhack.speed-presets", "preset", "1.00x"));
    }
    if (enabled("speedhack.speedhack")) {
        return presetOrMultiplier("speedhack.speedhack");
    }
    return 1.0;
}

bool gamemodeMatches(PlayerObject* player, std::string const& mode) {
    if (!player) return false;
    if (mode == "Ship") return player->m_isShip;
    if (mode == "Ball") return player->m_isBall;
    if (mode == "UFO") return player->m_isBird;
    if (mode == "Wave") return player->m_isDart;
    if (mode == "Robot") return player->m_isRobot;
    if (mode == "Spider") return player->m_isSpider;
    if (mode == "Swing") return player->m_isSwing;
    return !player->m_isShip && !player->m_isBall && !player->m_isBird && !player->m_isDart &&
        !player->m_isRobot && !player->m_isSpider && !player->m_isSwing;
}

double computeTargetMultiplier(PlayLayer* play, double rawDt) {
    if (gNormalUntilReset) return 1.0;

    double target = baseMultiplierFromModules();
    const double now = nowSeconds();
    const double pct = play ? std::clamp(static_cast<double>(play->getCurrentPercent()), 0.0, 100.0) : 0.0;
    PlayerObject* player = play ? play->m_player1 : nullptr;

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

    if (enabled("speedhack.speed-by-percentage") && play) {
        const double start = std::clamp(fSetting("speedhack.speed-by-percentage", "start-percent", 0.0), 0.0, 100.0);
        const double end = std::clamp(fSetting("speedhack.speed-by-percentage", "end-percent", 50.0), 0.0, 100.0);
        if (pct >= std::min(start, end) && pct <= std::max(start, end)) {
            target = std::clamp(fSetting("speedhack.speed-by-percentage", "multiplier", 0.5), 0.01, 10.0);
        }
    }

    if (enabled("speedhack.speed-by-section") && play) {
        // Every odd-numbered section of section-length percent runs at the
        // section multiplier; even sections keep the base speed.
        const int length = std::clamp(iSetting("speedhack.speed-by-section", "section-length", 10), 1, 100);
        const int index = static_cast<int>(pct / static_cast<double>(length));
        if ((index % 2) == 1) {
            target = std::clamp(fSetting("speedhack.speed-by-section", "multiplier", 0.75), 0.01, 10.0);
        }
    }

    if (enabled("speedhack.speed-by-gamemode") && player) {
        if (gamemodeMatches(player, sSetting("speedhack.speed-by-gamemode", "gamemode", "Wave"))) {
            target = std::clamp(fSetting("speedhack.speed-by-gamemode", "multiplier", 0.75), 0.01, 10.0);
        }
    }

    const bool ramp = enabled("speedhack.speed-ramp");
    if (ramp) {
        if (!gPrevRamp) gRampStartSeconds = now;
        const double startSpeed = std::clamp(fSetting("speedhack.speed-ramp", "start-speed", 0.25), 0.01, 10.0);
        const double endSpeed = std::clamp(fSetting("speedhack.speed-ramp", "end-speed", 2.0), 0.01, 10.0);
        const double duration = std::clamp(fSetting("speedhack.speed-ramp", "duration", 30.0), 0.5, 600.0);
        const double t = std::clamp((now - gRampStartSeconds) / duration, 0.0, 1.0);
        target = startSpeed + (endSpeed - startSpeed) * t;
    }
    gPrevRamp = ramp;

    if (enabled("speedhack.slow-motion-before-sections") && play) {
        const int sectionLength = std::clamp(iSetting("speedhack.slow-motion-before-sections", "section-length", 10), 1, 100);
        const int leadTicks = std::clamp(iSetting("speedhack.slow-motion-before-sections", "lead-ticks", 24), 1, 480);
        // Approximate a tick's level progress as one second's worth of the
        // section: sectionLength percent per 240 ticks at 1x.
        const double leadPercent = static_cast<double>(sectionLength) * static_cast<double>(leadTicks) / 240.0;
        const double boundary = (std::floor(pct / static_cast<double>(sectionLength)) + 1.0) * static_cast<double>(sectionLength);
        if (boundary > 0.0 && boundary < 100.5 && pct >= boundary - leadPercent && pct <= boundary) {
            target = std::min(target, std::clamp(fSetting("speedhack.slow-motion-before-sections", "target", 0.5), 0.01, 1.0));
        }
    }

    const bool progression = enabled("speedhack.automatic-practice-speed-progression") && play && play->m_isPracticeMode;
    if (progression) {
        if (!gPrevProgression) {
            gProgressionSpeed = std::clamp(fSetting("speedhack.automatic-practice-speed-progression", "start-speed", 0.70), 0.10, 1.0);
            gProgressionSuccesses = 0;
            gProgressionFailures = 0;
            gProgressionBucket = static_cast<int>(pct / 10.0);
        }
        const double step = fSetting("speedhack.automatic-practice-speed-progression", "increment", 0.05);
        const int needSuccesses = std::clamp(iSetting("speedhack.automatic-practice-speed-progression", "successes", 3), 1, 20);
        const double maxSpeed = std::clamp(fSetting("speedhack.automatic-practice-speed-progression", "max-speed", 1.0), 0.10, 2.0);
        const int bucket = static_cast<int>(pct / 10.0);
        if (bucket > gProgressionBucket) {
            gProgressionBucket = bucket;
            ++gProgressionSuccesses;
            gProgressionFailures = 0;
            if (gProgressionSuccesses >= needSuccesses) {
                gProgressionSpeed = std::min(maxSpeed, gProgressionSpeed + step);
                gProgressionSuccesses = 0;
            }
        }
        target = gProgressionSpeed;
    }
    gPrevProgression = progression;

    (void)rawDt;
    return std::clamp(target, 0.01, 10.0);
}

float currentFrameDelta(PlayLayer* play, float dt) {
    const double rawDt = std::max(0.0, static_cast<double>(dt));
    double const target = computeTargetMultiplier(play, rawDt);

    if (enabled("speedhack.smooth-speed-transitions")) {
        double const duration = std::clamp(fSetting("speedhack.smooth-speed-transitions", "duration", 0.2), 0.01, 2.0);
        std::string const easing = sSetting("speedhack.smooth-speed-transitions", "easing", "Ease In Out");
        double const alpha = std::clamp(rawDt / duration, 0.0, 1.0);
        double eased = alpha;
        if (easing == "Ease In") eased = alpha * alpha;
        else if (easing == "Ease Out") eased = 1.0 - (1.0 - alpha) * (1.0 - alpha);
        else if (easing == "Ease In Out") eased = alpha * alpha * (3.0 - 2.0 * alpha);
        gSmoothMultiplier += (target - gSmoothMultiplier) * eased;
        if (std::abs(target - gSmoothMultiplier) < 0.0005) gSmoothMultiplier = target;
    } else {
        gSmoothMultiplier = target;
    }

    // Bound the delivered delta so a 10x multiplier on a hitched frame cannot
    // hand the physics stepper a multi-second jump.
    double scaled = rawDt * std::clamp(gSmoothMultiplier, 0.01, 10.0);
    return static_cast<float>(std::clamp(scaled, 0.0, 1.0));
}

void applyAudioSpeed(PlayLayer* play, double effectiveMultiplier) {
    if (!play) return;
    float desired = 1.0f;
    bool managed = false;

    if (enabled("speedhack.independent-music-speed")) {
        managed = true;
        if (bSetting("speedhack.independent-music-speed", "follow-simulation", false)) {
            desired = static_cast<float>(std::clamp(effectiveMultiplier, 0.01, 10.0));
        } else {
            desired = static_cast<float>(std::clamp(fSetting("speedhack.independent-music-speed", "music-speed", 1.0), 0.01, 10.0));
        }
    } else if (enabled("speedhack.practice-audio-speed") && play->m_isPracticeMode) {
        managed = true;
        const std::string mode = sSetting("speedhack.practice-audio-speed", "mode", "Follow Speed");
        if (mode == "Follow Speed") desired = static_cast<float>(std::clamp(effectiveMultiplier, 0.01, 10.0));
        else if (mode == "Fixed") desired = 1.0f;
        else if (mode == "Mute On Slow") desired = effectiveMultiplier < 0.999 ? 0.0f : static_cast<float>(std::clamp(effectiveMultiplier, 0.01, 10.0));
    }

    if (!managed && enabled("speedhack.classic-speed-mode") && bSetting("speedhack.classic-speed-mode", "sync-audio", true)) {
        managed = true;
        desired = static_cast<float>(std::clamp(effectiveMultiplier, 0.01, 10.0));
    }

    if (managed) {
        if (!gAudioForced || desired != gAudioLastApplied) {
            play->m_speedhackAudio = desired;
            gAudioLastApplied = desired;
            gAudioForced = true;
        }
    } else if (gAudioForced) {
        play->m_speedhackAudio = 1.0f;
        gAudioLastApplied = 1.0f;
        gAudioForced = false;
    }
}

void resetTransientState() {
    gSmoothMultiplier = 1.0;
    gSlowUntilSeconds = 0.0;
    gNormalUntilReset = false;
    gPendingTicks = 0;
    gPendingFrames = 0;
    gPendingMs = 0.0;
    gClassicAccumulator = 0.0;
    gProgressionSuccesses = 0;
    gProgressionFailures = 0;
    gPrevTempSlow = false;
    gPrevFrameStep = false;
    gPrevTickStep = false;
    gPrevAdvanceOne = false;
    gPrevAdvanceMany = false;
    gPrevRamp = false;
    gPrevProgression = false;
    gPrevCustomMs = false;
}

} // namespace

} // namespace pulse::runtime::speeddetail

using namespace pulse::runtime;
using namespace pulse::runtime::speeddetail;

class $modify(PulseSpeedhackLayer, GJBaseGameLayer) {
    void update(float dt) {
        ensureListener();
        PlayLayer* play = PlayLayer::get();
        if (!play || static_cast<GJBaseGameLayer*>(play) != this || dt <= 0.0f) {
            GJBaseGameLayer::update(dt);
            return;
        }
        if (play->m_isPaused) {
            if (enabled("speedhack.restore-normal-speed") && bSetting("speedhack.restore-normal-speed", "restore-on-pause", true)) {
                gNormalUntilReset = true;
                gSmoothMultiplier = 1.0;
            }
            GJBaseGameLayer::update(dt);
            return;
        }

        const bool freeze = enabled("speedhack.simulation-freeze") || enabled("practice.freeze-simulation");
        const bool classic = enabled("speedhack.classic-speed-mode");
        if (classic && !gPrevClassic) gClassicAccumulator = 0.0;
        gPrevClassic = classic;

        if (freeze && enabled("speedhack.custom-step-amount") &&
            sSetting("speedhack.custom-step-amount", "unit", "Ticks") == "Milliseconds") {
            const int amount = std::clamp(iSetting("speedhack.custom-step-amount", "amount", 16), 1, 1000);
            if (!gPrevCustomMs) gPendingMs += static_cast<double>(amount);
            gPrevCustomMs = true;
        } else if (!enabled("speedhack.custom-step-amount")) {
            gPrevCustomMs = false;
        }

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
                const float tickDt = static_cast<float>(pulse::kSimulationTickMs / 1000.0);
                applyAudioSpeed(play, 1.0);
                GJBaseGameLayer::update(tickDt);
                return;
            }
            if (gPendingFrames > 0) {
                --gPendingFrames;
                applyAudioSpeed(play, 1.0);
                GJBaseGameLayer::update(dt);
                return;
            }
            if (gPendingMs > 0.0) {
                const double ms = gPendingMs;
                gPendingMs = 0.0;
                applyAudioSpeed(play, 1.0);
                GJBaseGameLayer::update(static_cast<float>(std::clamp(ms / 1000.0, 0.0, 1.0)));
                return;
            }
            return; // frozen: physics does not advance
        }

        // Pending steps only matter while frozen; drop stale requests.
        gPendingTicks = 0;
        gPendingFrames = 0;
        gPendingMs = 0.0;

        float scaled = currentFrameDelta(play, dt);
        if (classic && sSetting("speedhack.classic-speed-mode", "mode", "Classic") == "Classic") {
            // Classic mode quantizes the scaled delta to whole 240 Hz simulation
            // ticks and carries the remainder, so mechanics that assume whole
            // ticks stay in lock-step with the original speed path.
            const double tick = pulse::kSimulationTickMs / 1000.0;
            gClassicAccumulator += static_cast<double>(scaled);
            int ticks = static_cast<int>(gClassicAccumulator / tick);
            ticks = std::clamp(ticks, 0, 16);
            gClassicAccumulator -= static_cast<double>(ticks) * tick;
            if (gClassicAccumulator > tick * 4.0) gClassicAccumulator = tick * 4.0;
            scaled = static_cast<float>(static_cast<double>(ticks) * tick);
        }
        applyAudioSpeed(play, static_cast<double>(scaled) / std::max(0.0001, static_cast<double>(dt)));
        if (scaled <= 0.0f) return;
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
        if (enabled("speedhack.automatic-practice-speed-progression") && this->m_isPracticeMode) {
            gProgressionSuccesses = 0;
            ++gProgressionFailures;
            const int needFailures = std::clamp(iSetting("speedhack.automatic-practice-speed-progression", "failures", 5), 1, 20);
            const double step = fSetting("speedhack.automatic-practice-speed-progression", "increment", 0.05);
            if (gProgressionFailures >= needFailures) {
                gProgressionSpeed = std::max(0.10, gProgressionSpeed - step);
                gProgressionFailures = 0;
            }
            gProgressionBucket = 0;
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
        if (gAudioForced) {
            this->m_speedhackAudio = 1.0f;
            gAudioLastApplied = 1.0f;
            gAudioForced = false;
        }
        PlayLayer::onExit();
    }
};
