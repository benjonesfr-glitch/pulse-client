#include "runtime/DisplayRuntime.hpp"

#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/CCDirector.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif

using namespace geode::prelude;

namespace pulse::runtime::displaydetail {

namespace {

using Clock = std::chrono::steady_clock;

// Frame timing.
Clock::time_point gLastFrame{};
bool gHasLastFrame = false;
std::uint64_t gFrameCount = 0;
double gAccumMs = 0.0;
double gSampleTimerMs = 0.0;
double gMeasuredFps = 0.0;
bool gTextDirty = true;

// Frame-rate policy. The director's own interval before PULSE first overrode it
// is preserved so disabling every frame-rate module restores vanilla exactly.
bool gIntervalOverridden = false;
double gSavedInterval = 1.0 / 60.0;
double gAppliedInterval = 0.0;

// VSync policy. gSavedSwapInterval is the swap interval implied by GD's own
// vsync option at the moment PULSE first took control.
bool gVsyncOverridden = false;
int gSavedSwapInterval = 1;
int gAppliedSwapInterval = -999;

// FPS counter overlay. gRoot is retained by us so it survives scene switches
// and can be reparented onto the next running scene.
cocos2d::CCNode* gRoot = nullptr;
cocos2d::CCLabelBMFont* gLabel = nullptr;
cocos2d::CCLayerColor* gBg = nullptr;
bool gOverlayWasVisible = false;

#ifdef _WIN32
using WglSwapIntervalFn = BOOL(WINAPI*)(int);

// GLFW's symbols are statically linked into Geometry Dash and not exported for
// mods to import, so vsync goes through the WGL swap-control extension resolved
// from the live OpenGL context instead (opengl32.dll is queried dynamically to
// avoid adding a link dependency the mod target does not carry).
WglSwapIntervalFn resolveSwapInterval() {
    static bool resolved = false;
    static WglSwapIntervalFn fn = nullptr;
    if (!resolved) {
        resolved = true;
        HMODULE glModule = GetModuleHandleA("opengl32.dll");
        if (!glModule) return nullptr;
        using WglGetProcAddressFn = PROC(WINAPI*)(LPCSTR);
        auto getProc = reinterpret_cast<WglGetProcAddressFn>(
            GetProcAddress(glModule, "wglGetProcAddress"));
        if (!getProc) return nullptr;
        fn = reinterpret_cast<WglSwapIntervalFn>(getProc("wglSwapIntervalEXT"));
    }
    return fn;
}

void applySwapInterval(int interval) {
    if (auto fn = resolveSwapInterval()) {
        fn(interval);
    }
}

bool windowFocused() {
    // Compare the foreground window's owning process against ours: GD does not
    // export its HWND or GLFW window to mods, but process identity answers the
    // only question the background throttle needs.
    HWND foreground = GetForegroundWindow();
    if (!foreground) return true;
    DWORD pid = 0;
    GetWindowThreadProcessId(foreground, &pid);
    if (pid == 0) return true;
    return pid == GetCurrentProcessId();
}
#else
void applySwapInterval(int) {}

bool windowFocused() {
    return true;
}
#endif

double clampDouble(double value, double lo, double hi) {
    return std::clamp(value, lo, hi);
}

void applyFramePolicy(cocos2d::CCDirector* director) {
    if (!director) return;

    const bool unlock = enabled("display.fps-unlock");
    const bool cap = enabled("display.fps-cap");
    const bool background = enabled("display.background-fps");
    const bool focused = windowFocused();

    bool wantOverride = false;
    double targetFps = 60.0;

    if (unlock) {
        const bool requireForeground = bSetting("display.fps-unlock", "require-foreground", true);
        if (!requireForeground || focused) {
            targetFps = clampDouble(
                static_cast<double>(iSetting("display.fps-unlock", "target-fps", 480)), 30.0, 1000.0);
            wantOverride = true;
        }
    }

    if (cap) {
        const double capped = clampDouble(
            static_cast<double>(iSetting("display.fps-cap", "cap", 120)), 30.0, 480.0);
        if (!wantOverride) {
            targetFps = capped;
            wantOverride = true;
        } else {
            targetFps = std::min(targetFps, capped);
        }
    }

    // While unfocused the background throttle wins over unlock/cap so the
    // window actually drops its rate when the player alt-tabs away.
    if (background && !focused) {
        targetFps = clampDouble(
            static_cast<double>(iSetting("display.background-fps", "fps", 30)), 5.0, 240.0);
        wantOverride = true;
    }

    if (wantOverride) {
        if (!gIntervalOverridden) {
            const double current = director->getAnimationInterval();
            gSavedInterval = current > 0.0 ? current : (1.0 / 60.0);
            gIntervalOverridden = true;
            gAppliedInterval = 0.0;
        }
        const double desired = 1.0 / std::max(targetFps, 1.0);
        // Compare against the director's live value, not our cached one: GD's
        // own updateCustomFPS can reset the interval behind us after a game
        // settings change, and the override must win while enabled.
        const double liveInterval = director->getAnimationInterval();
        if (std::fabs(liveInterval - desired) > 1e-9) {
            director->setAnimationInterval(desired);
            const double readBack = director->getAnimationInterval();
            gAppliedInterval = readBack > 0.0 ? readBack : desired;
        } else {
            gAppliedInterval = liveInterval > 0.0 ? liveInterval : desired;
        }
    } else if (gIntervalOverridden) {
        director->setAnimationInterval(gSavedInterval);
        gIntervalOverridden = false;
        gAppliedInterval = 0.0;
    }
}

void applyVsyncPolicy() {
    // Without a resolvable WGL swap-control entry point (non-Windows or a
    // driver that does not expose the extension) leave vsync untouched rather
    // than pretending the toggle worked.
    if (!resolveSwapInterval()) return;

    if (enabled("display.vsync")) {
        if (!gVsyncOverridden) {
            auto* gm = GameManager::sharedState();
            gSavedSwapInterval = (gm && gm->m_vsyncEnabled) ? 1 : 0;
            gVsyncOverridden = true;
            gAppliedSwapInterval = -999;
        }
        const std::string mode = sSetting("display.vsync", "mode", "On");
        const int desired = mode == "Off" ? 0 : (mode == "Adaptive" ? -1 : 1);
        if (gAppliedSwapInterval != desired) {
            applySwapInterval(desired);
            gAppliedSwapInterval = desired;
        }
    } else if (gVsyncOverridden) {
        applySwapInterval(gSavedSwapInterval);
        gAppliedSwapInterval = gSavedSwapInterval;
        gVsyncOverridden = false;
    }
}

bool ensureOverlay() {
    if (gRoot) return gLabel != nullptr;
    gRoot = cocos2d::CCNode::create();
    if (!gRoot) return false;
    gRoot->retain();
    gRoot->setAnchorPoint({0.f, 0.f});
    gRoot->setPosition({0.f, 0.f});

    gBg = cocos2d::CCLayerColor::create({10, 12, 18, 140}, 10.f, 10.f);
    if (gBg) {
        gBg->setAnchorPoint({0.f, 0.f});
        gBg->ignoreAnchorPointForPosition(false);
        gRoot->addChild(gBg, 0);
    }

    gLabel = cocos2d::CCLabelBMFont::create("-- FPS", "chatFont.fnt");
    if (gLabel) {
        gLabel->setAnchorPoint({0.f, 1.f});
        gLabel->setColor({238, 238, 242});
        gRoot->addChild(gLabel, 1);
    }
    gTextDirty = true;
    gOverlayWasVisible = false;
    return gLabel != nullptr;
}

void updateOverlay(cocos2d::CCDirector* director) {
    const bool show = enabled("display.fps-counter");
    if (!show) {
        if (gRoot) gRoot->setVisible(false);
        gOverlayWasVisible = false;
        return;
    }
    if (!ensureOverlay() || !director) return;
    auto* scene = director->getRunningScene();
    if (!scene) {
        gRoot->setVisible(false);
        gOverlayWasVisible = false;
        return;
    }

    if (gRoot->getParent() != scene) {
        if (gRoot->getParent()) gRoot->removeFromParentAndCleanup(false);
        scene->addChild(gRoot, 99990);
    }

    const cocos2d::CCSize win = director->getWinSize();
    const float winW = std::max(240.f, win.width);
    const float winH = std::max(160.f, win.height);
    gRoot->setContentSize({winW, winH});

    float parentScale = scene->getScale();
    if (scene->getParent()) parentScale *= scene->getParent()->getScale();
    if (parentScale <= 0.01f || parentScale > 100.f) parentScale = 1.f;
    gRoot->setScale(1.f / parentScale);

    if (!gOverlayWasVisible) {
        gTextDirty = true;
        gOverlayWasVisible = true;
    }
    gRoot->setVisible(true);

    if (gTextDirty) {
        char buffer[48];
        if (gMeasuredFps > 0.0) {
            std::snprintf(buffer, sizeof(buffer), "%d FPS", static_cast<int>(std::lround(gMeasuredFps)));
        } else {
            std::snprintf(buffer, sizeof(buffer), "-- FPS");
        }
        gLabel->setString(buffer);
        gTextDirty = false;
    }

    const float userScale = static_cast<float>(
        clampDouble(fSetting("display.fps-counter", "scale", 0.8), 0.5, 2.0));
    const float labelScale = 0.5f * userScale;
    gLabel->setScale(labelScale);

    const std::string corner = sSetting("display.fps-counter", "corner", "Top Right");
    const bool right = corner.find("Right") != std::string::npos;
    const bool bottom = corner.find("Bottom") != std::string::npos;
    gLabel->setAnchorPoint({right ? 1.f : 0.f, 1.f});

    const cocos2d::CCSize rawSize = gLabel->getContentSize();
    const float textW = rawSize.width * labelScale;
    const float textH = rawSize.height * labelScale;
    const float margin = 6.f;
    const float x = right ? (winW - margin) : margin;
    const float topY = bottom ? (margin + textH) : (winH - margin);
    gLabel->setPosition({x, topY});

    const bool background = bSetting("display.fps-counter", "background", true);
    if (gBg) {
        gBg->setVisible(background);
        if (background) {
            const float bgW = textW + 8.f;
            const float bgH = textH + 6.f;
            const float bgX = right ? (x - textW - 4.f) : (x - 4.f);
            const float bgY = topY - textH - 3.f;
            gBg->setPosition({bgX, bgY});
            gBg->setContentSize({bgW, bgH});
        }
    }
}

void sampleFrameTime() {
    const auto now = Clock::now();
    if (!gHasLastFrame) {
        gHasLastFrame = true;
        gLastFrame = now;
        return;
    }
    const double deltaMs =
        std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(now - gLastFrame).count();
    gLastFrame = now;

    // Long stalls (focus loss, loading screens, breakpoints) are not frame
    // times; drop them and restart the sampling window rather than reporting
    // a fictitious low FPS.
    if (deltaMs <= 0.0 || deltaMs > 1000.0) {
        gFrameCount = 0;
        gAccumMs = 0.0;
        gSampleTimerMs = 0.0;
        return;
    }

    ++gFrameCount;
    gAccumMs += deltaMs;
    gSampleTimerMs += deltaMs;

    const double windowMs = clampDouble(
        static_cast<double>(iSetting("display.fps-counter", "update-ms", 250)), 50.0, 2000.0);
    if (gSampleTimerMs >= windowMs && gAccumMs > 0.0) {
        gMeasuredFps = static_cast<double>(gFrameCount) * 1000.0 / gAccumMs;
        gFrameCount = 0;
        gAccumMs = 0.0;
        gSampleTimerMs = 0.0;
        gTextDirty = true;
    }
}

} // namespace

void beforeDraw() {
    auto* director = cocos2d::CCDirector::sharedDirector();
    if (!director) return;
    sampleFrameTime();
    applyFramePolicy(director);
    applyVsyncPolicy();
    updateOverlay(director);
}

void detachOverlay() {
    if (gRoot && gRoot->getParent()) {
        gRoot->removeFromParentAndCleanup(false);
    }
    gOverlayWasVisible = false;
}

float measuredFps() {
    return static_cast<float>(gMeasuredFps);
}

double appliedFrameInterval() {
    return gIntervalOverridden ? gAppliedInterval : 0.0;
}

} // namespace pulse::runtime::displaydetail

namespace pulse::runtime::display {

float measuredFps() {
    return displaydetail::measuredFps();
}

double appliedFrameInterval() {
    return displaydetail::appliedFrameInterval();
}

} // namespace pulse::runtime::display

class $modify(PulseDisplayDirector, cocos2d::CCDirector) {
    void drawScene() {
        pulse::runtime::displaydetail::beforeDraw();
        cocos2d::CCDirector::drawScene();
    }

    void willSwitchToScene(cocos2d::CCScene* scene) {
        // Detach before the outgoing scene is torn down so the retained
        // counter node is never freed with it; the next frame reattaches it to
        // the incoming scene.
        pulse::runtime::displaydetail::detachOverlay();
        cocos2d::CCDirector::willSwitchToScene(scene);
    }
};
