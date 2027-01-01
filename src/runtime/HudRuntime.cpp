#include "runtime/HudRuntime.hpp"

#include "runtime/RuntimeSupport.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/utils/general.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace pulse::runtime::huddetail {

namespace {

using Clock = std::chrono::steady_clock;

constexpr float kRowScale = 0.45f;
constexpr float kRowMargin = 8.0f;
constexpr float kRowGap = 2.0f;
constexpr double kMaxPressHistorySeconds = 6.0;

struct Slot {
    cocos2d::CCLabelBMFont* main = nullptr;
    cocos2d::CCLabelBMFont* shadow = nullptr;
    std::array<cocos2d::CCLabelBMFont*, 4> outline{};
    std::string text;
    bool visible = false;
    bool touched = false;
};

struct FrameSample {
    double wall = 0.0;
    double ms = 0.0;
};

struct TickSample {
    double wall = 0.0;
    int tick = 0;
};

struct Metrics {
    // frame / simulation timing
    bool hasFps = false;
    double fps = 0.0;
    double frameMs = 0.0;
    double avgFps = 0.0;
    bool hasTps = false;
    double tps = 0.0;
    double tpsDrift = 0.0;

    // input rates
    int cps1s = 0;
    double avgCpsSession = 0.0;
    double avgCpsLevel = 0.0;
    double avgCpsAttempt = 0.0;
    int maxCpsSession = 0;
    int maxCpsLevel = 0;
    int maxCpsAttempt = 0;
    std::time_t maxCpsSessionTime = 0;
    std::time_t maxCpsLevelTime = 0;
    std::time_t maxCpsAttemptTime = 0;

    // progress
    double percent = 0.0;
    double bestPercent = 0.0;

    // attempts / deaths / jumps
    int levelAttempts = 0;
    int sessionAttempts = 0;
    int unassistedAttempts = 0;
    int assistedAttempts = 0;
    int attemptJumps = 0;
    int levelJumps = 0;
    int sessionJumps = 0;
    int levelDeaths = 0;
    int sessionDeaths = 0;
    int levelPracticeDeaths = 0;
    int sessionPracticeDeaths = 0;

    // time / counters
    double attemptSeconds = 0.0;
    double levelSeconds = 0.0;
    double sessionSeconds = 0.0;
    double sessionWallSeconds = 0.0;
    int attemptInputs = 0;
    int levelInputs = 0;
    int sessionInputs = 0;
    int levelFrames = 0;
    int attemptFrames = 0;
    long long sessionFrames = 0;
    unsigned int ticksAttempt = 0;
    unsigned long long ticksLevelTotal = 0;
    unsigned long long ticksSessionTotal = 0;

    // best runs
    double bestRunSeconds = 0.0;
    int bestRunSecondsClicks = 0;
    int bestRunClicks = 0;

    // recording / playback
    bool recording = false;
    int replayEvents = 0;
    bool hasSavedReplays = false;
    int savedReplays = 0;
    bool playback = false;
    double playbackProgress = -1.0;

    // integrity
    std::string integrity = "Unassisted";
    bool integrityAssisted = false;
    std::string integrityHighest = "GREEN";
    std::string latchedModules;

    // system readouts
    bool hasMem = false;
    double memBytes = 0.0;
    double memPeakBytes = 0.0;
    bool hasCpu = false;
    double cpuPercent = 0.0;
    double cpuPeakPercent = 0.0;
    int objectTotal = 0;
    int objectActive = 0;
    bool hasObjectActive = false;

    // level info
    std::string levelName;
    std::string creatorName;
    int levelId = 0;
    bool verified = false;
    int songId = 0;
    int audioTrack = 0;
    bool hasSongInfo = false;
    std::string songTitle;
    std::string songArtist;
    double songElapsed = 0.0;
    double songDuration = 0.0;
    bool hasSongDuration = false;

    // player readouts
    bool hasPlayer = false;
    cocos2d::CCPoint playerPos{0.0f, 0.0f};
    double velX = 0.0;
    double velY = 0.0;
    double rotation = 0.0;
    bool gravityInverted = false;
    int gamemode = 0;
    double speedMultiplier = 1.0;
    bool inputLeft = false;
    bool inputRight = false;
    bool inputJump = false;
    bool hasStartPos = false;
    cocos2d::CCPoint startPos{0.0f, 0.0f};
    int checkpointCount = 0;
    bool hasCheckpointPercent = false;
    double checkpointPercent = 0.0;
};

struct State {
    // ticker / scene nodes
    cocos2d::CCObject* ticker = nullptr;
    cocos2d::CCLayer* root = nullptr;
    cocos2d::CCLayerColor* bg = nullptr;
    bool bgUsed = false;
    std::map<std::string, Slot> slots;
    cocos2d::CCSize win{0.0f, 0.0f};
    std::array<float, 4> cornerCursor{0.0f, 0.0f, 0.0f, 0.0f};

    // frame timing
    bool hasLastTick = false;
    double lastTickSec = 0.0;
    std::deque<FrameSample> frameSamples;
    std::deque<TickSample> tickSamples;
    std::uint64_t gameplayFrameCount = 0;
    double gameplaySeconds = 0.0;

    // level / attempt tracking
    PlayLayer* layer = nullptr;
    std::string levelKey;
    bool hadAttempt = false;
    int prevAttempts = 0;
    int prevDeaths = 0;
    int prevJumps = 0;
    double prevLevelSeconds = 0.0;
    int prevLevelInputs = 0;
    unsigned int prevTick = 0;

    int levelAttempts = 0;
    int levelDeaths = 0;
    int levelPracticeDeaths = 0;
    int sessionPracticeDeaths = 0;
    int levelJumps = 0;
    int sessionJumps = 0;
    double levelSecondsAccum = 0.0;
    int levelInputsAccum = 0;
    double levelBestPercent = 0.0;
    double attemptTimeMax = 0.0;
    int attemptClicksMax = 0;
    double bestRunSeconds = 0.0;
    int bestRunSecondsClicks = 0;
    int bestRunClicks = 0;
    double bestRunClicksSeconds = 0.0;
    double sessionWallSeconds = 0.0;
    int levelFrames = 0;
    int attemptFrames = 0;
    long long sessionFrames = 0;
    unsigned long long ticksLevelTotal = 0;
    unsigned long long ticksSessionTotal = 0;
    std::deque<double> attemptPress;
    std::deque<double> levelPress;
    std::deque<double> sessionPress;
    int maxCpsSession = 0;
    int maxCpsLevel = 0;
    int maxCpsAttempt = 0;
    std::time_t maxCpsSessionTime = 0;
    std::time_t maxCpsLevelTime = 0;
    std::time_t maxCpsAttemptTime = 0;

    // player velocity sampling
    bool hasPrevPos = false;
    cocos2d::CCPoint prevPos{0.0f, 0.0f};
    double prevPosSec = 0.0;
    double velX = 0.0;
    double velY = 0.0;

    // throttled samplers
    double lastMemSampleSec = 0.0;
    double memPeakBytes = 0.0;
    bool hasMem = false;
    bool memApiTried = false;
    double lastCpuSampleSec = 0.0;
    std::uint64_t lastCpuKernel = 0;
    std::uint64_t lastCpuUser = 0;
    double lastCpuWall = 0.0;
    bool hasCpuBaseline = false;
    double cpuPeakPercent = 0.0;
    bool hasCpu = false;
    double objectScanSec = 0.0;
    int objectActive = 0;
    bool hasObjectActive = false;
    double lastLibraryScanSec = 0.0;
    int savedReplayCount = 0;
    bool hasSavedReplayCount = false;
    std::uint32_t playbackDurationTicks = 0;
    bool hasPlaybackDuration = false;
    std::string libraryKey;
    double lastSongLookupSec = 0.0;
    int cachedSongId = -2;
    bool songInfoValid = false;
    std::string songTitle;
    std::string songArtist;
    int songDuration = 0;
    double lastClipboardSec = 0.0;
    std::string clipboardText;

    Metrics m;
};

State g;

// ---------------------------------------------------------------------------
// Small formatting helpers
// ---------------------------------------------------------------------------

double steadyNowSec() {
    return std::chrono::duration<double>(Clock::now().time_since_epoch()).count();
}

std::string fmtFixed(double value, int precision) {
    if (!std::isfinite(value)) value = 0.0;
    if (value == 0.0) value = 0.0; // drop negative zero
    precision = std::clamp(precision, 0, 4);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", precision, value);
    return std::string(buf);
}

std::string trimZeros(std::string s) {
    if (s.find('.') == std::string::npos) return s;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s.empty() ? "0" : s;
}

std::string fmtNumber(double value, int precision, bool trim) {
    if (precision < 0) precision = 0;
    if (precision > 6) precision = 6;
    std::string s = fmtFixed(value, precision);
    return trim ? trimZeros(s) : s;
}

std::string formatDuration(double seconds, bool millis) {
    if (!std::isfinite(seconds) || seconds < 0.0) seconds = 0.0;
    const long long totalMs = static_cast<long long>(std::llround(seconds * 1000.0));
    const long long ms = totalMs % 1000;
    const long long totalSec = totalMs / 1000;
    const long long s = totalSec % 60;
    const long long m = (totalSec / 60) % 60;
    const long long h = totalSec / 3600;
    char buf[64];
    if (h > 0) {
        if (millis) std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld.%03lld", h, m, s, ms);
        else std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", h, m, s);
    } else {
        if (millis) std::snprintf(buf, sizeof(buf), "%02lld:%02lld.%03lld", m, s, ms);
        else std::snprintf(buf, sizeof(buf), "%02lld:%02lld", m, s);
    }
    return std::string(buf);
}

std::string formatBytes(double bytes) {
    if (!std::isfinite(bytes) || bytes < 0.0) bytes = 0.0;
    const double gb = 1024.0 * 1024.0 * 1024.0;
    if (bytes >= gb) return fmtFixed(bytes / gb, 2) + " GB";
    return fmtFixed(bytes / (1024.0 * 1024.0), 1) + " MB";
}

std::string formatHms(std::time_t value) {
    if (value <= 0) return "--:--:--";
    std::tm tmv{};
    std::tm* ptr = std::localtime(&value);
    if (!ptr) return "--:--:--";
    tmv = *ptr;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    return std::string(buf);
}

std::string formatClock(bool twelveHour, bool showSeconds) {
    const std::time_t now = std::time(nullptr);
    std::tm tmv{};
    std::tm* ptr = std::localtime(&now);
    if (!ptr) return "--:--";
    tmv = *ptr;
    char buf[32];
    if (twelveHour) {
        int hour = tmv.tm_hour % 12;
        if (hour == 0) hour = 12;
        const char* suffix = tmv.tm_hour >= 12 ? "PM" : "AM";
        if (showSeconds) std::snprintf(buf, sizeof(buf), "%d:%02d:%02d %s", hour, tmv.tm_min, tmv.tm_sec, suffix);
        else std::snprintf(buf, sizeof(buf), "%d:%02d %s", hour, tmv.tm_min, suffix);
    } else {
        if (showSeconds) std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
        else std::snprintf(buf, sizeof(buf), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    }
    return std::string(buf);
}

std::string formatDate(const std::string& format) {
    const std::time_t now = std::time(nullptr);
    std::tm tmv{};
    std::tm* ptr = std::localtime(&now);
    if (!ptr) return "--";
    tmv = *ptr;
    char buf[128];
    if (format == "US (MM/DD/YYYY)") {
        std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d", tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_year + 1900);
        return std::string(buf);
    }
    if (format == "EU (DD/MM/YYYY)") {
        std::snprintf(buf, sizeof(buf), "%02d/%02d/%04d", tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_year + 1900);
        return std::string(buf);
    }
    if (format == "Long") {
        static const char* const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
        static const char* const kMonths[] = {"January", "February", "March", "April", "May", "June",
                                              "July", "August", "September", "October", "November", "December"};
        const int wd = (tmv.tm_wday >= 0 && tmv.tm_wday < 7) ? tmv.tm_wday : 0;
        const int mo = (tmv.tm_mon >= 0 && tmv.tm_mon < 12) ? tmv.tm_mon : 0;
        std::snprintf(buf, sizeof(buf), "%s, %s %d, %d", kDays[wd], kMonths[mo], tmv.tm_mday, tmv.tm_year + 1900);
        return std::string(buf);
    }
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday);
    return std::string(buf);
}

std::string sanitizeSingleLine(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    bool lastSpace = false;
    for (const char c : in) {
        const bool isBreak = (c == '\r' || c == '\n' || c == '\t');
        const char ch = isBreak ? ' ' : c;
        if (ch == ' ') {
            if (lastSpace) continue;
            lastSpace = true;
        } else {
            lastSpace = false;
        }
        out.push_back(ch);
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::string trimSpaces(const std::string& in) {
    std::size_t a = 0;
    std::size_t b = in.size();
    while (a < b && (in[a] == ' ' || in[a] == '\t' || in[a] == '\r' || in[a] == '\n')) ++a;
    while (b > a && (in[b - 1] == ' ' || in[b - 1] == '\t' || in[b - 1] == '\r' || in[b - 1] == '\n')) --b;
    return in.substr(a, b - a);
}

std::string toUpperAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    }
    return s;
}

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

std::string applyCaseMode(const std::string& text, const std::string& mode) {
    if (mode == "Uppercase") return toUpperAscii(text);
    if (mode == "Lowercase") return toLowerAscii(text);
    return text;
}

std::string separatorString(const std::string& choice) {
    if (choice == "Space") return " ";
    if (choice == "Dot") return " . ";
    if (choice == "Dash") return " - ";
    return " | ";
}

int cornerOf(const std::string& id) {
    const std::string pos = sSetting(id, "position", "Top Left");
    if (pos == "Top Right") return 1;
    if (pos == "Bottom Left") return 2;
    if (pos == "Bottom Right") return 3;
    return 0;
}

cocos2d::CCPoint anchorForIndex(int index) {
    const int idx = std::clamp(index, 0, 8);
    const int col = idx % 3;
    const int row = idx / 3;
    const float ax = col == 0 ? 0.0f : (col == 1 ? 0.5f : 1.0f);
    const float ay = row == 0 ? 1.0f : (row == 1 ? 0.5f : 0.0f);
    return {ax, ay};
}

int anchorIndexFromName(const std::string& name) {
    static const char* const kNames[9] = {
        "Top Left", "Top Center", "Top Right",
        "Middle Left", "Center", "Middle Right",
        "Bottom Left", "Bottom Center", "Bottom Right"
    };
    for (int i = 0; i < 9; ++i) {
        if (name == kNames[i]) return i;
    }
    return 0;
}

std::string classificationString(Classification c) {
    const std::string_view name = classificationName(c);
    return std::string(name);
}

// ---------------------------------------------------------------------------
// Counting helpers
// ---------------------------------------------------------------------------

int countInWindow(const std::deque<double>& presses, double nowSec, double windowMs) {
    if (presses.empty() || windowMs <= 0.0) return 0;
    const double cutoff = nowSec - windowMs / 1000.0;
    int count = 0;
    for (auto it = presses.rbegin(); it != presses.rend(); ++it) {
        if (*it < cutoff) break;
        ++count;
    }
    return count;
}

void prunePressQueue(std::deque<double>& q, double nowSec) {
    const double cutoff = nowSec - kMaxPressHistorySeconds;
    while (!q.empty() && q.front() < cutoff) q.pop_front();
    while (q.size() > 4000) q.pop_front();
}

void updateMaxCps(double nowSec, std::time_t wallNow) {
    const int sessionCount = countInWindow(g.sessionPress, nowSec, 1000.0);
    if (sessionCount > g.maxCpsSession) {
        g.maxCpsSession = sessionCount;
        g.maxCpsSessionTime = wallNow;
    }
    const int levelCount = countInWindow(g.levelPress, nowSec, 1000.0);
    if (levelCount > g.maxCpsLevel) {
        g.maxCpsLevel = levelCount;
        g.maxCpsLevelTime = wallNow;
    }
    const int attemptCount = countInWindow(g.attemptPress, nowSec, 1000.0);
    if (attemptCount > g.maxCpsAttempt) {
        g.maxCpsAttempt = attemptCount;
        g.maxCpsAttemptTime = wallNow;
    }
}

// ---------------------------------------------------------------------------
// Frame / TPS rolling windows
// ---------------------------------------------------------------------------

struct FrameWindow {
    bool valid = false;
    double fps = 0.0;
    double avgMs = 0.0;
    double peakMs = 0.0;
    double latestMs = 0.0;
    int count = 0;
};

FrameWindow computeFrameWindow(double windowMs) {
    FrameWindow out;
    if (g.frameSamples.empty()) return out;
    double acc = 0.0;
    double peak = 0.0;
    int count = 0;
    for (auto it = g.frameSamples.rbegin(); it != g.frameSamples.rend(); ++it) {
        acc += it->ms;
        if (it->ms > peak) peak = it->ms;
        ++count;
        if (acc >= windowMs) break;
        if (count >= 5000) break;
    }
    if (count < 3 || acc <= 0.0) return out;
    out.valid = true;
    out.count = count;
    out.avgMs = acc / static_cast<double>(count);
    out.fps = static_cast<double>(count) * 1000.0 / acc;
    out.peakMs = peak;
    out.latestMs = g.frameSamples.back().ms;
    return out;
}

struct TpsWindow {
    bool valid = false;
    double tps = 0.0;
    double drift = 0.0;
};

TpsWindow computeTpsWindow(double windowMs, double nowSec) {
    TpsWindow out;
    if (g.tickSamples.size() < 2) return out;
    const double cutoff = nowSec - windowMs / 1000.0;
    const TickSample& newest = g.tickSamples.back();
    if (newest.wall < cutoff) return out;
    const TickSample* oldest = nullptr;
    for (auto it = g.tickSamples.rbegin(); it != g.tickSamples.rend(); ++it) {
        if (it->wall < cutoff) break;
        oldest = &(*it);
    }
    if (!oldest) oldest = &g.tickSamples.back();
    const double span = newest.wall - oldest->wall;
    const double minSpan = std::min(0.05, windowMs / 1000.0 * 0.25);
    if (span < minSpan) return out;
    const double rate = static_cast<double>(newest.tick - oldest->tick) / span;
    if (!std::isfinite(rate)) return out;
    out.valid = true;
    out.tps = rate;
    out.drift = rate - 240.0;
    return out;
}

// ---------------------------------------------------------------------------
// System samplers (Windows)
// ---------------------------------------------------------------------------

#ifdef _WIN32
struct PulseMemoryCounters {
    DWORD cb;
    DWORD PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
};

using GetProcessMemoryInfoFn = BOOL(WINAPI*)(HANDLE, PulseMemoryCounters*, DWORD);

GetProcessMemoryInfoFn resolveMemoryApi() {
    static bool tried = false;
    static GetProcessMemoryInfoFn fn = nullptr;
    if (!tried) {
        tried = true;
        HMODULE kernel = GetModuleHandleA("kernel32.dll");
        if (kernel) {
            fn = reinterpret_cast<GetProcessMemoryInfoFn>(
                reinterpret_cast<void*>(GetProcAddress(kernel, "K32GetProcessMemoryInfo")));
        }
    }
    return fn;
}

bool sampleWorkingSet(double& bytesOut) {
    GetProcessMemoryInfoFn fn = resolveMemoryApi();
    if (!fn) return false;
    PulseMemoryCounters counters{};
    counters.cb = static_cast<DWORD>(sizeof(counters));
    if (!fn(GetCurrentProcess(), &counters, static_cast<DWORD>(sizeof(counters)))) return false;
    if (counters.WorkingSetSize == 0) return false;
    bytesOut = static_cast<double>(counters.WorkingSetSize);
    return true;
}

std::uint64_t fileTimeToU64(const FILETIME& ft) {
    return (static_cast<std::uint64_t>(ft.dwHighDateTime) << 32) | static_cast<std::uint64_t>(ft.dwLowDateTime);
}

bool sampleProcessCpu(double nowSec, double& percentOut) {
    FILETIME creation{}, exitTime{}, kernel{}, user{};
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exitTime, &kernel, &user)) return false;
    const std::uint64_t k = fileTimeToU64(kernel);
    const std::uint64_t u = fileTimeToU64(user);
    if (!g.hasCpuBaseline) {
        g.hasCpuBaseline = true;
        g.lastCpuKernel = k;
        g.lastCpuUser = u;
        g.lastCpuWall = nowSec;
        return false;
    }
    const double wallDelta = nowSec - g.lastCpuWall;
    const std::uint64_t kd = k >= g.lastCpuKernel ? k - g.lastCpuKernel : 0;
    const std::uint64_t ud = u >= g.lastCpuUser ? u - g.lastCpuUser : 0;
    g.lastCpuKernel = k;
    g.lastCpuUser = u;
    g.lastCpuWall = nowSec;
    if (wallDelta < 0.02) return false;
    const double cpuSeconds = static_cast<double>(kd + ud) / 10000000.0;
    percentOut = std::clamp(cpuSeconds / wallDelta * 100.0, 0.0, 6400.0);
    return true;
}
#else
bool sampleWorkingSet(double&) { return false; }
bool sampleProcessCpu(double, double&) { return false; }
#endif

// ---------------------------------------------------------------------------
// Scene nodes / labels
// ---------------------------------------------------------------------------

void ensureBackground() {
    if (g.bg || !g.root) return;
    cocos2d::CCLayerColor* bg = cocos2d::CCLayerColor::create({10, 12, 18, 150}, 10.0f, 10.0f);
    if (!bg) return;
    bg->retain();
    bg->setAnchorPoint({0.0f, 0.0f});
    bg->ignoreAnchorPointForPosition(false);
    bg->setVisible(false);
    g.root->addChild(bg, 0);
    g.bg = bg;
}

void setSlotVisible(Slot& slot, bool visible) {
    if (slot.main) slot.main->setVisible(visible);
    if (slot.shadow) slot.shadow->setVisible(visible);
    for (auto* outline : slot.outline) {
        if (outline) outline->setVisible(visible);
    }
}

void ensureSlotNodes(Slot& slot, bool needShadow, bool needOutline) {
    auto createLabel = [](int zOrder) -> cocos2d::CCLabelBMFont* {
        cocos2d::CCLabelBMFont* label = cocos2d::CCLabelBMFont::create(" ", "chatFont.fnt");
        if (!label) return nullptr;
        label->retain();
        label->setVisible(false);
        if (g.root) g.root->addChild(label, zOrder);
        return label;
    };
    if (!slot.main) {
        slot.main = createLabel(3);
        if (slot.main) slot.main->setColor({242, 243, 248});
    }
    if (needShadow && !slot.shadow) {
        slot.shadow = createLabel(2);
        if (slot.shadow) {
            slot.shadow->setColor({0, 0, 0});
            slot.shadow->setOpacity(170);
        }
    }
    if (needOutline) {
        for (std::size_t i = 0; i < slot.outline.size(); ++i) {
            if (slot.outline[i]) continue;
            slot.outline[i] = createLabel(1);
            if (slot.outline[i]) {
                slot.outline[i]->setColor({0, 0, 0});
                slot.outline[i]->setOpacity(230);
            }
        }
    }
}

struct RowStyle {
    int corner = 0;
    bool freePlacement = false;
    int anchorIdx = 0;
    float offX = 0.0f;
    float offY = 0.0f;
    float scale = kRowScale;
    bool shadow = true;
    bool outline = false;
    bool background = false;
};

void drawRow(const std::string& id, const std::string& text, const RowStyle& style) {
    if (text.empty() || !g.root) return;
    Slot& slot = g.slots[id];
    ensureSlotNodes(slot, style.shadow, style.outline);
    if (!slot.main) return;

    if (slot.text != text) {
        slot.text = text;
        const char* cstr = text.c_str();
        slot.main->setString(cstr);
        if (slot.shadow) slot.shadow->setString(cstr);
        for (auto* outline : slot.outline) {
            if (outline) outline->setString(cstr);
        }
    }

    const float sc = std::max(0.05f, style.scale);
    slot.main->setScale(sc);
    if (slot.shadow) slot.shadow->setScale(sc);
    for (auto* outline : slot.outline) {
        if (outline) outline->setScale(sc);
    }

    const cocos2d::CCSize raw = slot.main->getContentSize();
    const float tw = std::max(1.0f, raw.width * sc);
    const float th = std::max(1.0f, raw.height * sc);
    const float winW = g.win.width;
    const float winH = g.win.height;

    cocos2d::CCPoint anchor{0.0f, 1.0f};
    cocos2d::CCPoint pos{0.0f, 0.0f};
    if (style.freePlacement) {
        anchor = anchorForIndex(style.anchorIdx);
        const float insetX = anchor.x <= 0.0f ? 8.0f : (anchor.x >= 1.0f ? -8.0f : 0.0f);
        const float insetY = anchor.y <= 0.0f ? 8.0f : (anchor.y >= 1.0f ? -8.0f : 0.0f);
        pos.setPoint(winW * anchor.x + insetX + style.offX, winH * anchor.y + insetY + style.offY);
    } else {
        const int k = std::clamp(style.corner, 0, 3);
        const bool right = (k == 1 || k == 3);
        const bool bottom = (k >= 2);
        anchor.setPoint(right ? 1.0f : 0.0f, bottom ? 0.0f : 1.0f);
        const float x = right ? (winW - kRowMargin) : kRowMargin;
        const float y = g.cornerCursor[static_cast<std::size_t>(k)];
        pos.setPoint(x, y);
        if (bottom) g.cornerCursor[static_cast<std::size_t>(k)] = y + th + kRowGap;
        else g.cornerCursor[static_cast<std::size_t>(k)] = y - th - kRowGap;
    }

    slot.main->setAnchorPoint(anchor);
    slot.main->setPosition(pos);
    if (slot.shadow) {
        slot.shadow->setAnchorPoint(anchor);
        slot.shadow->setPosition({pos.x + 1.5f, pos.y - 1.5f});
    }
    const cocos2d::CCPoint outlineOffsets[4] = {
        {1.5f, 0.0f}, {-1.5f, 0.0f}, {0.0f, 1.5f}, {0.0f, -1.5f}
    };
    for (std::size_t i = 0; i < slot.outline.size(); ++i) {
        if (!slot.outline[i]) continue;
        slot.outline[i]->setAnchorPoint(anchor);
        slot.outline[i]->setPosition({pos.x + outlineOffsets[i].x, pos.y + outlineOffsets[i].y});
    }

    setSlotVisible(slot, true);
    slot.visible = true;
    slot.touched = true;

    if (style.background) {
        ensureBackground();
        if (g.bg) {
            const float pad = 4.0f;
            const float bx = anchor.x > 0.5f ? (pos.x - tw - pad) : (pos.x - pad);
            const float by = anchor.y > 0.5f ? (pos.y - th - pad) : (pos.y - pad);
            g.bg->setPosition({bx, by});
            g.bg->setContentSize({tw + pad * 2.0f, th + pad * 2.0f});
            g.bg->setVisible(true);
            g.bgUsed = true;
        }
    }
}

void hideUnusedSlots() {
    for (auto& entry : g.slots) {
        Slot& slot = entry.second;
        if (slot.touched) {
            slot.touched = false;
            continue;
        }
        if (slot.visible) {
            setSlotVisible(slot, false);
            slot.visible = false;
        }
    }
}

void releaseLabel(cocos2d::CCLabelBMFont*& label) {
    if (!label) return;
    label->removeFromParentAndCleanup(false);
    label->release();
    label = nullptr;
}

void destroyNodes() {
    if (g.root && g.root->getParent()) g.root->removeFromParentAndCleanup(false);
    for (auto& entry : g.slots) {
        Slot& slot = entry.second;
        releaseLabel(slot.main);
        releaseLabel(slot.shadow);
        for (auto& outline : slot.outline) releaseLabel(outline);
    }
    g.slots.clear();
    if (g.bg) {
        g.bg->removeFromParentAndCleanup(false);
        g.bg->release();
        g.bg = nullptr;
    }
    if (g.root) {
        g.root->release();
        g.root = nullptr;
    }
}

bool attachRoot(cocos2d::CCDirector* director, cocos2d::CCScene* scene) {
    if (!director || !scene) return false;
    if (!g.root) {
        g.root = cocos2d::CCLayer::create();
        if (!g.root) return false;
        g.root->retain();
        g.root->setAnchorPoint({0.0f, 0.0f});
        g.root->setPosition({0.0f, 0.0f});
    }
    if (g.root->getParent() != scene) {
        if (g.root->getParent()) g.root->removeFromParentAndCleanup(false);
        scene->addChild(g.root, 99995);
    }
    const cocos2d::CCSize win = director->getWinSize();
    const float winW = std::max(240.0f, win.width);
    const float winH = std::max(160.0f, win.height);
    g.win = cocos2d::CCSize(winW, winH);
    g.root->setContentSize(g.win);
    float parentScale = scene->getScale();
    if (scene->getParent()) parentScale *= scene->getParent()->getScale();
    if (!(parentScale > 0.01f) || parentScale > 100.0f) parentScale = 1.0f;
    g.root->setScale(1.0f / parentScale);
    return true;
}

void hideRoot() {
    if (g.root) g.root->setVisible(false);
}

// ---------------------------------------------------------------------------
// Config-backed label text
// ---------------------------------------------------------------------------

bool readLabelConfigText(const std::string& id, std::string& out) {
    const auto& root = PulseClient::get().config().root();
    if (!root.isObject() || !root.contains("labels")) return false;
    const json::Value& labels = root.at("labels");
    auto extract = [&out](const json::Value& entry) -> bool {
        if (!entry.isObject()) return false;
        static const char* const kKeys[] = {"text", "format", "template", "content", "value"};
        for (const char* key : kKeys) {
            if (!entry.contains(key)) continue;
            const json::Value& val = entry.at(key);
            if (val.isString()) {
                out = val.asString();
                return true;
            }
        }
        return false;
    };
    if (labels.isArray()) {
        for (const auto& entry : labels.asArray()) {
            if (!entry.isObject()) continue;
            std::string eid;
            static const char* const kIdKeys[] = {"id", "moduleId", "module", "key"};
            for (const char* key : kIdKeys) {
                if (entry.contains(key) && entry.at(key).isString()) {
                    eid = entry.at(key).asString();
                    break;
                }
            }
            if (eid == id) return extract(entry);
        }
    } else if (labels.isObject()) {
        if (labels.contains(id)) return extract(labels.at(id));
    }
    return false;
}

// ---------------------------------------------------------------------------
// Metrics / tracking
// ---------------------------------------------------------------------------

void resetLevelState(PlayLayer* layer, const std::string& key) {
    g.layer = layer;
    g.levelKey = key;
    g.hadAttempt = false;
    g.prevAttempts = 0;
    g.prevDeaths = 0;
    g.prevJumps = 0;
    g.prevLevelSeconds = 0.0;
    g.prevLevelInputs = 0;
    g.prevTick = 0;

    g.levelAttempts = 0;
    g.levelDeaths = 0;
    g.levelPracticeDeaths = 0;
    g.levelJumps = 0;
    g.levelSecondsAccum = 0.0;
    g.levelInputsAccum = 0;
    g.levelBestPercent = 0.0;
    g.attemptTimeMax = 0.0;
    g.attemptClicksMax = 0;
    g.bestRunSeconds = 0.0;
    g.bestRunSecondsClicks = 0;
    g.bestRunClicks = 0;
    g.bestRunClicksSeconds = 0.0;
    g.levelFrames = 0;
    g.attemptFrames = 0;
    g.ticksLevelTotal = 0;
    g.attemptPress.clear();
    g.levelPress.clear();
    g.maxCpsLevel = 0;
    g.maxCpsAttempt = 0;
    g.maxCpsLevelTime = 0;
    g.maxCpsAttemptTime = 0;
    g.hasPrevPos = false;
    g.prevPos.setPoint(0.0f, 0.0f);
    g.prevPosSec = 0.0;
    g.velX = 0.0;
    g.velY = 0.0;
    g.objectScanSec = 0.0;
    g.objectActive = 0;
    g.hasObjectActive = false;
    g.lastLibraryScanSec = 0.0;
    g.savedReplayCount = 0;
    g.hasSavedReplayCount = false;
    g.playbackDurationTicks = 0;
    g.hasPlaybackDuration = false;
    g.libraryKey.clear();
    g.lastSongLookupSec = 0.0;
    g.cachedSongId = -2;
    g.songInfoValid = false;
    g.songTitle.clear();
    g.songArtist.clear();
    g.songDuration = 0;
    g.tickSamples.clear();
}

void finalizeRun() {
    if (!g.hadAttempt) return;
    if (g.attemptTimeMax > g.bestRunSeconds) {
        g.bestRunSeconds = g.attemptTimeMax;
        g.bestRunSecondsClicks = g.attemptClicksMax;
    }
    if (g.attemptClicksMax > g.bestRunClicks) {
        g.bestRunClicks = g.attemptClicksMax;
        g.bestRunClicksSeconds = g.attemptTimeMax;
    }
}

void trackAttemptAndInputs(PlayLayer* layer, PulseClient& client, double nowSec, std::time_t wallNow) {
    const auto& st = client.stats();
    const bool active = client.attemptActive();

    const std::string& keyRef = client.levelKey();
    if (layer != g.layer || keyRef != g.levelKey) {
        resetLevelState(layer, keyRef);
        g.prevAttempts = st.attempts;
        g.prevDeaths = st.deaths;
        g.prevJumps = layer->m_jumps;
        g.prevLevelSeconds = st.levelSeconds;
        g.prevLevelInputs = st.levelInputs;
        g.prevTick = st.currentTick;
        if (active) {
            g.levelAttempts = 1;
            g.hadAttempt = true;
            g.attemptTimeMax = st.levelSeconds;
            g.attemptClicksMax = st.levelInputs;
        }
    }

    bool newAttempt = false;
    if (st.attempts != g.prevAttempts) {
        const int delta = st.attempts - g.prevAttempts;
        g.levelAttempts += delta > 0 ? delta : 1;
        g.prevAttempts = st.attempts;
        newAttempt = true;
    }
    if (st.levelInputs < g.prevLevelInputs || st.levelSeconds + 0.05 < g.prevLevelSeconds) {
        newAttempt = true;
    }
    if (newAttempt) {
        if (g.hadAttempt) finalizeRun();
        g.hadAttempt = true;
        g.attemptTimeMax = st.levelSeconds;
        g.attemptClicksMax = st.levelInputs;
        g.attemptFrames = 0;
        g.attemptPress.clear();
        g.maxCpsAttempt = 0;
        g.maxCpsAttemptTime = 0;
        g.prevLevelSeconds = 0.0;
        g.prevLevelInputs = 0;
    }

    const double dSec = st.levelSeconds >= g.prevLevelSeconds ? st.levelSeconds - g.prevLevelSeconds : st.levelSeconds;
    if (dSec > 0.0 && dSec < 5.0) g.levelSecondsAccum += dSec;
    int dIn = st.levelInputs >= g.prevLevelInputs ? st.levelInputs - g.prevLevelInputs : st.levelInputs;
    if (dIn < 0) dIn = 0;
    if (dIn > 200) dIn = 200;
    if (dIn > 0 && active) {
        for (int i = 0; i < dIn; ++i) {
            g.attemptPress.push_back(nowSec);
            g.levelPress.push_back(nowSec);
            g.sessionPress.push_back(nowSec);
        }
        g.levelInputsAccum += dIn;
        updateMaxCps(nowSec, wallNow);
    }
    g.prevLevelSeconds = st.levelSeconds;
    g.prevLevelInputs = st.levelInputs;
    if (active) {
        if (st.levelSeconds > g.attemptTimeMax) g.attemptTimeMax = st.levelSeconds;
        if (st.levelInputs > g.attemptClicksMax) g.attemptClicksMax = st.levelInputs;
    }

    prunePressQueue(g.attemptPress, nowSec);
    prunePressQueue(g.levelPress, nowSec);
    prunePressQueue(g.sessionPress, nowSec);

    const int jumpsNow = layer->m_jumps;
    if (jumpsNow >= 0) {
        if (jumpsNow >= g.prevJumps && jumpsNow - g.prevJumps <= 500) {
            const int dj = jumpsNow - g.prevJumps;
            g.levelJumps += dj;
            g.sessionJumps += dj;
        }
        g.prevJumps = jumpsNow;
    }

    if (st.deaths > g.prevDeaths) {
        const int dd = st.deaths - g.prevDeaths;
        g.levelDeaths += dd;
        if (layer->m_isPracticeMode) {
            g.levelPracticeDeaths += dd;
            g.sessionPracticeDeaths += dd;
        }
        g.prevDeaths = st.deaths;
    } else if (st.deaths < g.prevDeaths) {
        g.prevDeaths = st.deaths;
    }

    if (active) {
        const unsigned int tk = st.currentTick;
        if (tk >= g.prevTick) {
            const unsigned int dtk = tk - g.prevTick;
            g.ticksLevelTotal += dtk;
            g.ticksSessionTotal += dtk;
        } else {
            g.ticksLevelTotal += tk;
            g.ticksSessionTotal += tk;
        }
        g.prevTick = tk;
    } else {
        g.prevTick = st.currentTick;
    }

    const int tickIdx = layer->m_tickIndex;
    if (!layer->m_isPaused) {
        if (!g.tickSamples.empty() && tickIdx < g.tickSamples.back().tick) g.tickSamples.clear();
        g.tickSamples.push_back({nowSec, tickIdx});
        while (!g.tickSamples.empty() && g.tickSamples.front().wall < nowSec - 6.0) g.tickSamples.pop_front();
        while (g.tickSamples.size() > 3000) g.tickSamples.pop_front();
    } else {
        g.tickSamples.clear();
    }
}

void refreshLibraryCache(PulseClient& client, double nowSec) {
    const bool keyChanged = g.libraryKey != g.levelKey;
    if (!keyChanged && g.hasSavedReplayCount && nowSec - g.lastLibraryScanSec < 2.0) return;
    g.lastLibraryScanSec = nowSec;
    g.libraryKey = g.levelKey;
    int count = 0;
    std::uint32_t bestTicks = 0;
    std::int64_t bestModified = -1;
    bool found = false;
    const auto entries = client.library().list();
    for (const auto& entry : entries) {
        if (entry.levelId != g.levelKey) continue;
        ++count;
        if (!found || entry.modifiedAt > bestModified) {
            found = true;
            bestModified = entry.modifiedAt;
            bestTicks = entry.durationTicks;
        }
    }
    g.savedReplayCount = count;
    g.hasSavedReplayCount = true;
    g.playbackDurationTicks = bestTicks;
    g.hasPlaybackDuration = found && bestTicks > 0;
}

void refreshSongInfo(PlayLayer* layer, double nowSec) {
    const int sid = layer->m_level ? layer->m_level->m_songID : 0;
    const int track = layer->m_level ? layer->m_level->m_audioTrack : 0;
    if (sid != g.cachedSongId || nowSec - g.lastSongLookupSec > 2.0) {
        g.cachedSongId = sid;
        g.lastSongLookupSec = nowSec;
        g.songInfoValid = false;
        g.songTitle.clear();
        g.songArtist.clear();
        g.songDuration = 0;
        SongInfoObject* info = nullptr;
        if (auto* mgr = MusicDownloadManager::sharedState()) {
            if (sid > 0) info = mgr->getSongInfoObject(sid);
            if ((!info || info->m_songName.empty()) && track > 0) {
                SongInfoObject* alt = mgr->getSongInfoObject(track);
                if (alt && !alt->m_songName.empty()) info = alt;
            }
        }
        if (info && !info->m_songName.empty()) {
            g.songInfoValid = true;
            g.songTitle = info->m_songName;
            g.songArtist = info->m_artistName;
            g.songDuration = info->m_duration > 0 ? info->m_duration : 0;
        }
    }
}

void buildMetrics(PlayLayer* layer, PulseClient& client, double nowSec, std::time_t wallNow, const cocos2d::CCSize& win) {
    Metrics& m = g.m;
    const auto& st = client.stats();

    // Frame timing values used by tokens / labels.hud.
    const FrameWindow fw = computeFrameWindow(500.0);
    m.hasFps = fw.valid;
    m.fps = fw.valid ? fw.fps : 0.0;
    m.frameMs = fw.valid ? fw.latestMs : 0.0;
    m.avgFps = g.gameplaySeconds > 0.05 ? static_cast<double>(g.gameplayFrameCount) / g.gameplaySeconds : 0.0;
    const TpsWindow tw = computeTpsWindow(1000.0, nowSec);
    m.hasTps = tw.valid;
    m.tps = tw.valid ? tw.tps : 0.0;
    m.tpsDrift = tw.valid ? tw.drift : 0.0;

    // Input rates.
    m.cps1s = countInWindow(g.attemptPress, nowSec, 1000.0);
    m.avgCpsSession = st.sessionSeconds > 0.05 ? static_cast<double>(st.totalInputs) / st.sessionSeconds : 0.0;
    m.avgCpsLevel = g.levelSecondsAccum > 0.05 ? static_cast<double>(g.levelInputsAccum) / g.levelSecondsAccum : 0.0;
    m.avgCpsAttempt = st.levelSeconds > 0.05 ? static_cast<double>(st.levelInputs) / st.levelSeconds : 0.0;
    m.maxCpsSession = g.maxCpsSession;
    m.maxCpsLevel = g.maxCpsLevel;
    m.maxCpsAttempt = g.maxCpsAttempt;
    m.maxCpsSessionTime = g.maxCpsSessionTime;
    m.maxCpsLevelTime = g.maxCpsLevelTime;
    m.maxCpsAttemptTime = g.maxCpsAttemptTime;

    // Progress / best unassisted percent for the current level.
    double pct = static_cast<double>(layer->getCurrentPercent());
    if (!std::isfinite(pct)) pct = 0.0;
    pct = std::clamp(pct, 0.0, 100.0);
    m.percent = pct;
    const auto& session = client.session();
    const ActiveAttempt& aa = session.activeAttempt();
    if (aa.active && !aa.assisted && pct > g.levelBestPercent) g.levelBestPercent = pct;
    m.bestPercent = g.levelBestPercent;

    // Attempts / deaths / jumps.
    m.levelAttempts = g.levelAttempts;
    m.sessionAttempts = st.attempts;
    int unassisted = static_cast<int>(session.unassistedCount());
    int assisted = static_cast<int>(session.assistedCount());
    if (aa.active) {
        if (aa.assisted) ++assisted;
        else ++unassisted;
    }
    m.unassistedAttempts = unassisted;
    m.assistedAttempts = assisted;
    m.attemptJumps = layer->m_jumps;
    m.levelJumps = g.levelJumps;
    m.sessionJumps = g.sessionJumps;
    m.levelDeaths = g.levelDeaths;
    m.sessionDeaths = st.deaths;
    m.levelPracticeDeaths = g.levelPracticeDeaths;
    m.sessionPracticeDeaths = g.sessionPracticeDeaths;

    // Clocks / counters.
    m.attemptSeconds = st.levelSeconds;
    m.levelSeconds = g.levelSecondsAccum;
    m.sessionSeconds = st.sessionSeconds;
    m.sessionWallSeconds = g.sessionWallSeconds;
    m.attemptInputs = st.levelInputs;
    m.levelInputs = g.levelInputsAccum;
    m.sessionInputs = st.totalInputs;
    m.levelFrames = g.levelFrames;
    m.attemptFrames = g.attemptFrames;
    m.sessionFrames = g.sessionFrames;
    m.ticksAttempt = st.currentTick;
    m.ticksLevelTotal = g.ticksLevelTotal;
    m.ticksSessionTotal = g.ticksSessionTotal;

    // Best runs.
    m.bestRunSeconds = g.bestRunSeconds;
    m.bestRunSecondsClicks = g.bestRunSecondsClicks;
    m.bestRunClicks = g.bestRunClicks;

    // Recording / playback.
    m.recording = client.recording();
    m.replayEvents = st.replayEvents;
    refreshLibraryCache(client, nowSec);
    m.hasSavedReplays = g.hasSavedReplayCount;
    m.savedReplays = g.savedReplayCount;
    m.playback = client.playbackActive();
    if (m.playback && g.hasPlaybackDuration) {
        m.playbackProgress = std::clamp(static_cast<double>(st.currentTick) / static_cast<double>(g.playbackDurationTicks) * 100.0, 0.0, 100.0);
    } else {
        m.playbackProgress = -1.0;
    }

    // Integrity / assistance.
    Classification highest = Classification::Green;
    bool hasIntegrityData = false;
    bool assistedNow = false;
    const std::vector<AssistanceUse>* uses = nullptr;
    if (aa.active) {
        hasIntegrityData = true;
        assistedNow = aa.assisted;
        highest = aa.highest;
        uses = &aa.uses;
    } else if (!session.history().empty()) {
        hasIntegrityData = true;
        const SessionRecord& record = session.history().back();
        assistedNow = record.assisted();
        highest = record.highestClassification;
        uses = &record.uses;
    }
    m.integrityHighest = classificationString(hasIntegrityData ? highest : Classification::Green);
    m.integrityAssisted = hasIntegrityData ? assistedNow : false;
    m.integrity = m.integrityAssisted ? "Assisted" : "Unassisted";
    m.latchedModules.clear();
    if (uses) {
        std::vector<std::string> seen;
        for (const auto& use : *uses) {
            if (use.moduleId.empty()) continue;
            bool dup = false;
            for (const auto& existing : seen) {
                if (existing == use.moduleId) {
                    dup = true;
                    break;
                }
            }
            if (dup) continue;
            seen.push_back(use.moduleId);
            if (!m.latchedModules.empty()) m.latchedModules += ", ";
            m.latchedModules += use.moduleId;
        }
    }

    // Memory / CPU sampling (only while their modules are enabled).
    if (enabled("status.memory-usage")) {
        const double interval = std::clamp(static_cast<double>(iSetting("status.memory-usage", "sample-ms", 500)), 100.0, 5000.0) / 1000.0;
        if (!g.hasMem || nowSec - g.lastMemSampleSec >= interval) {
            g.lastMemSampleSec = nowSec;
            double bytes = 0.0;
            if (sampleWorkingSet(bytes)) {
                g.hasMem = true;
                g.memPeakBytes = std::max(g.memPeakBytes, bytes);
                m.memBytes = bytes;
            }
        }
        if (g.hasMem) {
            m.hasMem = true;
            m.memPeakBytes = g.memPeakBytes;
        }
    }
    if (enabled("status.cpu-usage")) {
        const double interval = std::clamp(static_cast<double>(iSetting("status.cpu-usage", "sample-ms", 500)), 100.0, 5000.0) / 1000.0;
        if (nowSec - g.lastCpuSampleSec >= interval) {
            g.lastCpuSampleSec = nowSec;
            double percent = 0.0;
            if (sampleProcessCpu(nowSec, percent)) {
                g.hasCpu = true;
                g.cpuPeakPercent = std::max(g.cpuPeakPercent, percent);
                m.cpuPercent = percent;
            }
        }
        if (g.hasCpu) {
            m.hasCpu = true;
            m.cpuPeakPercent = g.cpuPeakPercent;
        }
    }

    // Object counts.
    if (layer->m_objects) m.objectTotal = static_cast<int>(layer->m_objects->count());
    else if (layer->m_level) m.objectTotal = layer->m_level->m_objectCount.value();
    else m.objectTotal = 0;

    if (enabled("status.object-count")) {
        if (g.hasObjectActive && nowSec - g.objectScanSec < 0.5) {
            m.objectActive = g.objectActive;
            m.hasObjectActive = true;
        } else if (layer->m_objects && layer->m_player1) {
            g.objectScanSec = nowSec;
            const ccArray* arr = layer->m_objects->data;
            const float px = layer->m_player1->m_position.x;
            const float py = layer->m_player1->m_position.y;
            const float halfW = std::max(200.0f, win.width * 0.55f + 80.0f);
            const float halfH = std::max(200.0f, win.height * 0.75f);
            int active = 0;
            if (arr && arr->arr) {
                const unsigned int limit = std::min<unsigned int>(arr->num, 20000u);
                for (unsigned int i = 0; i < limit; ++i) {
                    auto* obj = static_cast<GameObject*>(arr->arr[i]);
                    if (!obj) continue;
                    const cocos2d::CCPoint p = obj->getPosition();
                    if (p.x >= px - halfW && p.x <= px + halfW && p.y >= py - halfH && p.y <= py + halfH) ++active;
                }
            }
            g.objectActive = active;
            g.hasObjectActive = true;
            m.objectActive = active;
            m.hasObjectActive = true;
        }
    }

    // Song info.
    refreshSongInfo(layer, nowSec);
    GJGameLevel* level = layer->m_level;
    if (level) {
        m.levelName = level->m_levelName;
        m.creatorName = level->m_creatorName;
        m.levelId = level->m_levelID.value();
        m.verified = level->m_isVerified.value() != 0;
        m.songId = level->m_songID;
        m.audioTrack = level->m_audioTrack;
    } else {
        m.levelName.clear();
        m.creatorName.clear();
        m.levelId = 0;
        m.verified = false;
        m.songId = 0;
        m.audioTrack = 0;
    }
    m.hasSongInfo = g.songInfoValid;
    if (g.songInfoValid) {
        m.songTitle = g.songTitle;
        m.songArtist = g.songArtist;
    } else if (m.songId > 0) {
        m.songTitle = "Song #" + std::to_string(m.songId);
        m.songArtist.clear();
    } else if (m.audioTrack >= 0) {
        m.songTitle = "Track " + std::to_string(m.audioTrack);
        m.songArtist.clear();
    } else {
        m.songTitle.clear();
        m.songArtist.clear();
    }
    m.songElapsed = std::max(0.0, static_cast<double>(layer->m_gameState.m_totalTime));
    m.songDuration = m.hasSongInfo && g.songDuration > 0 ? static_cast<double>(g.songDuration) : 0.0;
    m.hasSongDuration = m.songDuration > 0.0;

    // Player readouts.
    PlayerObject* player = layer->m_player1;
    m.hasPlayer = player != nullptr;
    if (player) {
        m.playerPos = player->m_position;
        m.rotation = static_cast<double>(player->getRotation());
        m.rotation = std::fmod(m.rotation, 360.0);
        if (m.rotation < 0.0) m.rotation += 360.0;
        m.gravityInverted = player->m_isUpsideDown;
        if (player->m_isShip) m.gamemode = 1;
        else if (player->m_isBird) m.gamemode = 2;
        else if (player->m_isBall) m.gamemode = 3;
        else if (player->m_isDart) m.gamemode = 4;
        else if (player->m_isRobot) m.gamemode = 5;
        else if (player->m_isSpider) m.gamemode = 6;
        else if (player->m_isSwing) m.gamemode = 7;
        else m.gamemode = 0;
        const double speed = static_cast<double>(player->m_playerSpeed);
        m.speedMultiplier = speed > 0.01 ? speed : static_cast<double>(player->m_speedMultiplier);
        m.inputLeft = player->m_holdingLeft;
        m.inputRight = player->m_holdingRight;
        bool jumpHeld = false;
        const auto it = player->m_holdingButtons.find(1);
        if (it != player->m_holdingButtons.end()) jumpHeld = it->second;
        m.inputJump = jumpHeld;

        if (!layer->m_isPaused) {
            if (!g.hasPrevPos) {
                g.hasPrevPos = true;
                g.prevPos = player->m_position;
                g.prevPosSec = nowSec;
            } else {
                const double dtv = nowSec - g.prevPosSec;
                if (dtv > 1e-4 && dtv < 0.5) {
                    const double dx = static_cast<double>(player->m_position.x) - static_cast<double>(g.prevPos.x);
                    const double dy = static_cast<double>(player->m_position.y) - static_cast<double>(g.prevPos.y);
                    if (std::fabs(dx) < 4000.0 && std::fabs(dy) < 4000.0) {
                        g.velX = dx / dtv;
                        g.velY = dy / dtv;
                    }
                }
                g.prevPos = player->m_position;
                g.prevPosSec = nowSec;
            }
        }
    }
    m.velX = g.velX;
    m.velY = g.velY;

    m.hasStartPos = layer->m_startPosObject != nullptr;
    if (m.hasStartPos) {
        const cocos2d::CCPoint sp = layer->m_startPosObject->getPosition();
        m.startPos.setPoint(sp.x, sp.y);
    }

    m.checkpointCount = layer->m_checkpointArray ? static_cast<int>(layer->m_checkpointArray->count()) : 0;
    m.hasCheckpointPercent = false;
    m.checkpointPercent = 0.0;
    if (layer->m_checkpointArray && m.checkpointCount > 0) {
        auto* lastObj = static_cast<CheckpointObject*>(layer->m_checkpointArray->lastObject());
        if (lastObj && lastObj->m_player1Checkpoint) {
            const double endX = static_cast<double>(layer->m_endXPosition);
            if (endX > 1.0) {
                const double cpX = static_cast<double>(lastObj->m_player1Checkpoint->m_position.x);
                m.checkpointPercent = std::clamp(cpX / endX * 100.0, 0.0, 100.0);
                m.hasCheckpointPercent = true;
            }
        }
    }

    // Keep wall time source referenced for future timestamps.
    (void)wallNow;
}

// ---------------------------------------------------------------------------
// Token resolution and templating
// ---------------------------------------------------------------------------

std::string gamemodeName(int gamemode) {
    switch (gamemode) {
        case 1: return "Ship";
        case 2: return "UFO";
        case 3: return "Ball";
        case 4: return "Wave";
        case 5: return "Robot";
        case 6: return "Spider";
        case 7: return "Swing";
        default: return "Cube";
    }
}

std::string speedMultiplierLabel(double speed) {
    if (speed <= 0.0) return "1.0x";
    if (speed < 0.90) return "0.5x";
    if (speed < 1.12) return "1.0x";
    if (speed < 1.37) return "2.0x";
    if (speed < 1.62) return "3.0x";
    return "4.0x";
}

std::string speedNameLabel(double speed) {
    if (speed <= 0.0) return "Normal";
    if (speed < 0.90) return "Slow";
    if (speed < 1.12) return "Normal";
    if (speed < 1.37) return "Fast";
    if (speed < 1.62) return "Faster";
    return "Fastest";
}

std::string tokenValue(std::string_view rawName, bool trimDecimals) {
    const std::string name = toLowerAscii(trimSpaces(std::string(rawName)));
    const Metrics& m = g.m;
    auto num = [trimDecimals](double value, int precision) { return fmtNumber(value, precision, trimDecimals); };
    auto pctStr = [&num](double value) { return num(value, 1) + "%"; };

    if (name == "fps") return m.hasFps ? num(m.fps, 1) : std::string();
    if (name == "frame_time" || name == "frametime" || name == "frame_ms") return m.hasFps ? num(m.frameMs, 2) : std::string();
    if (name == "tps") return m.hasTps ? num(m.tps, 1) : std::string();
    if (name == "cps") return std::to_string(m.cps1s);
    if (name == "avg_cps" || name == "avgcps" || name == "average_cps") return num(m.avgCpsSession, 1);
    if (name == "max_cps" || name == "maxcps") return std::to_string(m.maxCpsSession);
    if (name == "percent" || name == "percentage" || name == "current_percent") return pctStr(m.percent);
    if (name == "best" || name == "best_percent" || name == "bestpercentage") return pctStr(m.bestPercent);
    if (name == "attempts" || name == "session_attempts") return std::to_string(m.sessionAttempts);
    if (name == "level_attempts") return std::to_string(m.levelAttempts);
    if (name == "jumps") return std::to_string(m.attemptJumps);
    if (name == "deaths") return std::to_string(m.levelDeaths);
    if (name == "level_time" || name == "timer") return formatDuration(m.levelSeconds, false);
    if (name == "session_time") return formatDuration(m.sessionSeconds, false);
    if (name == "clock") return formatClock(false, true);
    if (name == "date") return formatDate("ISO (YYYY-MM-DD)");
    if (name == "level_name" || name == "name") return m.levelName.empty() ? "Unknown" : m.levelName;
    if (name == "level_id" || name == "id") return m.levelId > 0 ? std::to_string(m.levelId) : std::string("Local");
    if (name == "creator" || name == "creator_name") return m.creatorName.empty() ? "Unknown" : m.creatorName;
    if (name == "song" || name == "song_name") {
        if (m.songTitle.empty()) return std::string();
        if (m.songArtist.empty()) return m.songTitle;
        return m.songTitle + " - " + m.songArtist;
    }
    if (name == "song_time") {
        std::string out = formatDuration(m.songElapsed, false);
        if (m.hasSongDuration) out += " / " + formatDuration(m.songDuration, false);
        return out;
    }
    if (name == "gamemode" || name == "mode") return gamemodeName(m.gamemode);
    if (name == "speed") return speedMultiplierLabel(m.speedMultiplier);
    if (name == "position" || name == "pos") return num(m.playerPos.x, 0) + ", " + num(m.playerPos.y, 0);
    if (name == "velocity" || name == "vel") return num(m.velX, 1) + ", " + num(m.velY, 1);
    if (name == "rotation" || name == "rot") return num(m.rotation, 1);
    if (name == "gravity") return m.gravityInverted ? "Inverted" : "Normal";
    if (name == "startpos") return m.hasStartPos ? "Used" : "Level Start";
    if (name == "checkpoint" || name == "checkpoints") return m.checkpointCount > 0 ? ("#" + std::to_string(m.checkpointCount)) : "none";
    if (name == "objects") return std::to_string(m.objectTotal);
    if (name == "memory" || name == "mem") return m.hasMem ? formatBytes(m.memBytes) : std::string();
    if (name == "cpu") return m.hasCpu ? num(m.cpuPercent, 1) + "%" : std::string();
    if (name == "status" || name == "integrity") return m.integrity;
    if (name == "ticks") return std::to_string(m.ticksAttempt);
    if (name == "frames") return std::to_string(m.levelFrames);
    if (name == "gpu" || name == "vram" || name == "practice_accuracy" || name == "total_playtime" ||
        name == "noclip_accuracy" || name == "noclip_deaths") {
        return std::string();
    }
    return std::string();
}

std::string expandInlineTemplate(const std::string& tmpl, bool showUnavailable, bool trimDecimals) {
    std::string out;
    out.reserve(tmpl.size() + 32);
    std::size_t i = 0;
    while (i < tmpl.size()) {
        const char c = tmpl[i];
        if (c == '{') {
            const std::size_t close = tmpl.find('}', i + 1);
            if (close != std::string::npos) {
                const std::string name = tmpl.substr(i + 1, close - i - 1);
                if (!name.empty() && name.find('{') == std::string::npos) {
                    const std::string value = tokenValue(name, trimDecimals);
                    if (value.empty()) {
                        if (showUnavailable) out += "{" + name + "}";
                    } else {
                        out += value;
                    }
                    i = close + 1;
                    continue;
                }
            }
        }
        out.push_back(c);
        ++i;
    }
    return out;
}

bool isPurePlaceholderChunk(const std::string& chunk) {
    bool hasPlaceholder = false;
    std::size_t i = 0;
    while (i < chunk.size()) {
        const char c = chunk[i];
        if (c == ' ' || c == '\t') {
            ++i;
            continue;
        }
        if (c != '{') return false;
        const std::size_t close = chunk.find('}', i + 1);
        if (close == std::string::npos) return false;
        if (close == i + 1) return false;
        hasPlaceholder = true;
        i = close + 1;
    }
    return hasPlaceholder;
}

std::string composeFormattedText(const std::string& tmpl, const std::string& separator, int maxTokens,
                                 bool trimDecimals, bool showUnavailable) {
    std::vector<std::string> chunks;
    const bool hasExplicitSeparators = tmpl.find('|') != std::string::npos ||
                                       tmpl.find(',') != std::string::npos ||
                                       tmpl.find(';') != std::string::npos;
    if (hasExplicitSeparators) {
        std::string current;
        for (const char c : tmpl) {
            if (c == '|' || c == ',' || c == ';') {
                chunks.push_back(current);
                current.clear();
            } else {
                current.push_back(c);
            }
        }
        chunks.push_back(current);
    } else {
        // If the template is a whitespace-separated list of pure placeholders,
        // treat each placeholder as its own token so the separator setting applies.
        bool allPure = true;
        std::vector<std::string> words;
        std::string current;
        for (const char c : tmpl) {
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                if (!current.empty()) {
                    words.push_back(current);
                    current.clear();
                }
            } else {
                current.push_back(c);
            }
        }
        if (!current.empty()) words.push_back(current);
        if (words.size() > 1) {
            for (const auto& w : words) {
                if (!isPurePlaceholderChunk(w)) {
                    allPure = false;
                    break;
                }
            }
        } else {
            allPure = false;
        }
        if (allPure) chunks = std::move(words);
        else chunks.push_back(tmpl);
    }

    std::vector<std::string> emitted;
    for (const auto& rawChunk : chunks) {
        const std::string chunk = trimSpaces(rawChunk);
        if (chunk.empty()) continue;
        const std::string expanded = expandInlineTemplate(chunk, showUnavailable, trimDecimals);
        if (expanded.empty()) continue;
        if (isPurePlaceholderChunk(chunk)) {
            bool allEmpty = true;
            for (const char c : expanded) {
                if (c != ' ' && c != '\t') {
                    allEmpty = false;
                    break;
                }
            }
            if (allEmpty && !showUnavailable) continue;
        }
        emitted.push_back(trimSpaces(expanded));
        if (static_cast<int>(emitted.size()) >= std::max(1, maxTokens)) break;
    }

    std::string out;
    for (std::size_t i = 0; i < emitted.size(); ++i) {
        if (i > 0) out += separator;
        out += emitted[i];
    }
    return out;
}

std::string composeSessionSummary() {
    const Metrics& m = g.m;
    std::string out = "Attempts " + std::to_string(m.sessionAttempts);
    out += " | Best " + fmtNumber(m.bestPercent, 1, true) + "%";
    out += " | Time " + formatDuration(m.sessionSeconds, false);
    out += " | Avg CPS " + fmtNumber(m.avgCpsSession, 1, true);
    return out;
}

// ---------------------------------------------------------------------------
// Render: labels.hud
// ---------------------------------------------------------------------------

void renderHud(const Metrics& m) {
    if (!enabled("labels.hud")) return;
    std::string line;
    auto addPiece = [&line](const std::string& piece) {
        if (piece.empty()) return;
        if (!line.empty()) line += "  |  ";
        line += piece;
    };
    if (bSetting("labels.hud", "show-fps", true)) {
        addPiece(m.hasFps ? (std::to_string(static_cast<long long>(std::llround(m.fps))) + " FPS") : std::string("-- FPS"));
    }
    if (bSetting("labels.hud", "show-cps", true)) {
        addPiece(std::to_string(m.cps1s) + " CPS");
    }
    if (bSetting("labels.hud", "show-attempts", true)) {
        addPiece(std::to_string(m.levelAttempts) + " ATT");
    }
    if (bSetting("labels.hud", "show-timer", true)) {
        addPiece(formatDuration(m.levelSeconds, false));
    }
    if (bSetting("labels.hud", "show-status", true)) {
        addPiece(m.integrity);
    }
    RowStyle style;
    style.corner = cornerOf("labels.hud");
    style.scale = 0.5f * static_cast<float>(std::clamp(fSetting("labels.hud", "scale", 0.7), 0.5, 1.3));
    style.shadow = true;
    style.outline = false;
    style.background = bSetting("labels.hud", "background", true);
    drawRow("labels.hud", line, style);
}

// ---------------------------------------------------------------------------
// Render: status.* modules
// ---------------------------------------------------------------------------

RowStyle rowStyleFor(const std::string& id) {
    RowStyle style;
    style.corner = cornerOf(id);
    style.scale = kRowScale;
    style.shadow = true;
    style.outline = false;
    return style;
}

void renderStatusModules(PlayLayer* layer, double nowSec, std::time_t wallNow) {
    const Metrics& m = g.m;
    (void)layer;
    (void)wallNow;

    if (enabled("status.fps-counter")) {
        const int prec = std::clamp(iSetting("status.fps-counter", "precision", 0), 0, 2);
        const double winMs = std::clamp(static_cast<double>(iSetting("status.fps-counter", "window-ms", 500)), 100.0, 5000.0);
        const FrameWindow fw = computeFrameWindow(winMs);
        std::string text = "FPS: --";
        if (fw.valid) {
            text = "FPS: " + fmtNumber(fw.fps, prec, false);
            if (bSetting("status.fps-counter", "show-average", false) && m.avgFps > 0.0) {
                text += " (avg " + fmtNumber(m.avgFps, prec, false) + ")";
            }
        }
        drawRow("status.fps-counter", text, rowStyleFor("status.fps-counter"));
    }

    if (enabled("status.frame-time")) {
        const int prec = std::clamp(iSetting("status.frame-time", "precision", 2), 0, 3);
        const double winMs = std::clamp(static_cast<double>(iSetting("status.frame-time", "window-ms", 1000)), 100.0, 5000.0);
        const FrameWindow fw = computeFrameWindow(winMs);
        std::string text = "Frame: --";
        if (fw.valid) {
            text = "Frame: " + fmtNumber(fw.latestMs, prec, false) + " ms | Avg: " + fmtNumber(fw.avgMs, prec, false) + " ms";
            if (bSetting("status.frame-time", "show-peak", true)) {
                text += " | Peak: " + fmtNumber(fw.peakMs, prec, false) + " ms";
            }
        }
        drawRow("status.frame-time", text, rowStyleFor("status.frame-time"));
    }

    if (enabled("status.tps-display")) {
        const double winMs = std::clamp(static_cast<double>(iSetting("status.tps-display", "window-ms", 1000)), 100.0, 5000.0);
        const TpsWindow tw = computeTpsWindow(winMs, nowSec);
        std::string text = "TPS: --";
        if (tw.valid) {
            text = "TPS: " + fmtNumber(tw.tps, 1, false);
            if (bSetting("status.tps-display", "show-drift", true)) {
                text += " | Drift: ";
                if (tw.drift >= 0.0) text += "+";
                text += fmtNumber(tw.drift, 1, false) + " Hz";
            }
        }
        drawRow("status.tps-display", text, rowStyleFor("status.tps-display"));
    }

    if (enabled("status.frame-counter")) {
        const bool resetOnRestart = bSetting("status.frame-counter", "reset-on-restart", false);
        const bool showTotal = bSetting("status.frame-counter", "show-total", false);
        const int primary = resetOnRestart ? m.attemptFrames : m.levelFrames;
        std::string text = "Frames: " + std::to_string(primary);
        if (showTotal) text += " (Session: " + std::to_string(m.sessionFrames) + ")";
        drawRow("status.frame-counter", text, rowStyleFor("status.frame-counter"));
    }

    if (enabled("status.tick-counter")) {
        const bool resetOnRestart = bSetting("status.tick-counter", "reset-on-restart", true);
        const bool showSession = bSetting("status.tick-counter", "show-session-total", false);
        const unsigned long long primary = resetOnRestart
            ? static_cast<unsigned long long>(m.ticksAttempt)
            : m.ticksLevelTotal;
        std::string text = "Ticks: " + std::to_string(primary);
        if (showSession) text += " (Session: " + std::to_string(m.ticksSessionTotal) + ")";
        drawRow("status.tick-counter", text, rowStyleFor("status.tick-counter"));
    }

    if (enabled("status.memory-usage")) {
        const bool showPeak = bSetting("status.memory-usage", "show-peak", true);
        std::string text = m.hasMem ? ("Mem: " + formatBytes(m.memBytes)) : std::string("Mem: N/A");
        if (m.hasMem && showPeak) text += " (peak " + formatBytes(m.memPeakBytes) + ")";
        drawRow("status.memory-usage", text, rowStyleFor("status.memory-usage"));
    }

    if (enabled("status.cpu-usage")) {
        const bool showPeak = bSetting("status.cpu-usage", "show-peak", false);
        std::string text = m.hasCpu ? ("CPU: " + fmtNumber(m.cpuPercent, 1, false) + "%") : std::string("CPU: --");
        if (m.hasCpu && showPeak) text += " (peak " + fmtNumber(m.cpuPeakPercent, 1, false) + "%)";
        drawRow("status.cpu-usage", text, rowStyleFor("status.cpu-usage"));
    }

    if (enabled("status.gpu-usage")) {
        std::string text = "GPU: N/A";
        if (bSetting("status.gpu-usage", "show-vram", true)) text += " | VRAM: N/A";
        drawRow("status.gpu-usage", text, rowStyleFor("status.gpu-usage"));
    }

    if (enabled("status.object-count")) {
        std::string text = "Objects: " + std::to_string(m.objectTotal);
        if (bSetting("status.object-count", "show-active", true)) {
            text += " (active " + (m.hasObjectActive ? std::to_string(m.objectActive) : std::string("--")) + ")";
        }
        drawRow("status.object-count", text, rowStyleFor("status.object-count"));
    }

    if (enabled("status.input-state")) {
        std::string text = "Input: --";
        if (m.hasPlayer) {
            if (sSetting("status.input-state", "style", "Text") == "Indicators") {
                text = "Input: L[" + std::string(m.inputLeft ? "+" : "-") + "] R[" +
                       std::string(m.inputRight ? "+" : "-") + "] J[" + std::string(m.inputJump ? "+" : "-") + "]";
            } else {
                text = std::string("Input: Left=") + (m.inputLeft ? "1" : "0") +
                       " Right=" + (m.inputRight ? "1" : "0") +
                       " Jump=" + (m.inputJump ? "1" : "0");
            }
        }
        drawRow("status.input-state", text, rowStyleFor("status.input-state"));
    }

    if (enabled("status.recording-state")) {
        std::string text = m.recording ? ("REC: active (" + std::to_string(m.replayEvents) + " events)") : std::string("REC: idle");
        if (bSetting("status.recording-state", "show-replay-count", true) && m.hasSavedReplays) {
            text += " | Saved: " + std::to_string(m.savedReplays);
        }
        drawRow("status.recording-state", text, rowStyleFor("status.recording-state"));
    }

    if (enabled("status.playback-state")) {
        std::string text = "Playback: idle";
        if (m.playback) {
            text = "Playback: " + fmtNumber(m.attemptSeconds, 2, false) + "s";
            if (bSetting("status.playback-state", "show-progress", true)) {
                if (m.playbackProgress >= 0.0) text += " | Progress: " + fmtNumber(m.playbackProgress, 1, false) + "%";
                else text += " | Progress: --";
            }
        }
        drawRow("status.playback-state", text, rowStyleFor("status.playback-state"));
    }

    if (enabled("status.assisted-session-state")) {
        std::string text = std::string("Integrity: ") + (m.integrityAssisted ? "ASSISTED" : "UNASSISTED") +
                           " (" + m.integrityHighest + ")";
        if (bSetting("status.assisted-session-state", "show-latched-modules", true) && !m.latchedModules.empty()) {
            text += " | Modules: " + m.latchedModules;
        }
        drawRow("status.assisted-session-state", text, rowStyleFor("status.assisted-session-state"));
    }
}

// ---------------------------------------------------------------------------
// Render: stats.* modules
// ---------------------------------------------------------------------------

void renderStatsModules(double nowSec) {
    const Metrics& m = g.m;

    if (enabled("stats.cps-counter")) {
        const double winMs = std::clamp(static_cast<double>(iSetting("stats.cps-counter", "window-ms", 1000)), 250.0, 5000.0);
        const int prec = std::clamp(iSetting("stats.cps-counter", "precision", 0), 0, 2);
        const double cps = static_cast<double>(countInWindow(g.attemptPress, nowSec, winMs)) * 1000.0 / winMs;
        const std::string text = "CPS: " + fmtNumber(cps, prec, false);
        drawRow("stats.cps-counter", text, rowStyleFor("stats.cps-counter"));
    }

    if (enabled("stats.average-cps")) {
        const std::string scope = sSetting("stats.average-cps", "scope", "Session");
        const int prec = std::clamp(iSetting("stats.average-cps", "precision", 1), 0, 2);
        double avg = m.avgCpsSession;
        if (scope == "Level") avg = m.avgCpsLevel;
        else if (scope == "Attempt") avg = m.avgCpsAttempt;
        const std::string text = "Avg CPS: " + fmtNumber(avg, prec, false);
        drawRow("stats.average-cps", text, rowStyleFor("stats.average-cps"));
    }

    if (enabled("stats.maximum-cps")) {
        const std::string scope = sSetting("stats.maximum-cps", "scope", "Session");
        int peak = m.maxCpsSession;
        std::time_t when = m.maxCpsSessionTime;
        if (scope == "Level") {
            peak = m.maxCpsLevel;
            when = m.maxCpsLevelTime;
        } else if (scope == "Attempt") {
            peak = m.maxCpsAttempt;
            when = m.maxCpsAttemptTime;
        }
        std::string text = "Max CPS: " + std::to_string(peak);
        if (bSetting("stats.maximum-cps", "show-timestamp", false) && when > 0) {
            text += " @ " + formatHms(when);
        }
        drawRow("stats.maximum-cps", text, rowStyleFor("stats.maximum-cps"));
    }

    if (enabled("stats.current-percentage")) {
        const int prec = std::clamp(iSetting("stats.current-percentage", "precision", 2), 0, 3);
        std::string text = "Progress: " + fmtNumber(m.percent, prec, false) + "%";
        if (bSetting("stats.current-percentage", "show-bar", false)) {
            const int filled = std::clamp(static_cast<int>(std::lround(m.percent / 10.0)), 0, 10);
            text += " [" + std::string(static_cast<std::size_t>(filled), '#') +
                    std::string(static_cast<std::size_t>(10 - filled), '-') + "]";
        }
        drawRow("stats.current-percentage", text, rowStyleFor("stats.current-percentage"));
    }

    if (enabled("stats.best-percentage")) {
        const int prec = std::clamp(iSetting("stats.best-percentage", "precision", 2), 0, 3);
        std::string text = "Best: " + fmtNumber(m.bestPercent, prec, false) + "%";
        if (bSetting("stats.best-percentage", "show-delta", true)) {
            const double delta = m.bestPercent - m.percent;
            text += " (delta ";
            if (delta >= 0.0) text += "+";
            text += fmtNumber(delta, prec, false) + "%)";
        }
        drawRow("stats.best-percentage", text, rowStyleFor("stats.best-percentage"));
    }

    if (enabled("stats.best-run")) {
        const std::string metric = sSetting("stats.best-run", "metric", "Both");
        std::string text;
        if (metric == "Duration") {
            text = "Best Run: " + fmtNumber(g.bestRunSeconds, 2, false) + "s";
        } else if (metric == "Clicks") {
            text = "Best Run: " + std::to_string(g.bestRunClicks) + " clicks";
        } else {
            text = "Best Run: " + fmtNumber(g.bestRunSeconds, 2, false) + "s / " +
                   std::to_string(g.bestRunSecondsClicks) + " clicks";
        }
        drawRow("stats.best-run", text, rowStyleFor("stats.best-run"));
    }

    if (enabled("stats.current-run")) {
        std::string text = "Run: " + fmtNumber(m.attemptSeconds, 2, false) + "s";
        if (bSetting("stats.current-run", "show-clicks", true)) {
            text += " / " + std::to_string(m.attemptInputs) + " clicks";
        }
        drawRow("stats.current-run", text, rowStyleFor("stats.current-run"));
    }

    if (enabled("stats.attempts")) {
        std::string text = "Attempts: " + std::to_string(m.levelAttempts);
        if (bSetting("stats.attempts", "show-session-total", true)) {
            text += " (Session: " + std::to_string(m.sessionAttempts) + ")";
        }
        drawRow("stats.attempts", text, rowStyleFor("stats.attempts"));
    }

    if (enabled("stats.session-attempts")) {
        std::string text = "Session Attempts: " + std::to_string(m.sessionAttempts);
        if (bSetting("stats.session-attempts", "show-assisted-separately", true)) {
            text += " (" + std::to_string(m.unassistedAttempts) + " clean / " +
                    std::to_string(m.assistedAttempts) + " assisted)";
        }
        drawRow("stats.session-attempts", text, rowStyleFor("stats.session-attempts"));
    }

    if (enabled("stats.jumps")) {
        std::string text = "Jumps: " + std::to_string(m.attemptJumps);
        if (bSetting("stats.jumps", "show-session-total", true)) {
            text += " (Session: " + std::to_string(m.sessionJumps) + ")";
        }
        drawRow("stats.jumps", text, rowStyleFor("stats.jumps"));
    }

    if (enabled("stats.deaths")) {
        std::string text = "Deaths: " + std::to_string(m.levelDeaths);
        if (bSetting("stats.deaths", "show-session-total", true)) {
            text += " (Session: " + std::to_string(m.sessionDeaths) + ")";
        }
        drawRow("stats.deaths", text, rowStyleFor("stats.deaths"));
    }

    if (enabled("stats.practice-accuracy")) {
        // No checkpoint-pass/fail sample source is exposed to the runtime.
        drawRow("stats.practice-accuracy", "Practice Accuracy: N/A", rowStyleFor("stats.practice-accuracy"));
    }

    if (enabled("stats.practice-deaths")) {
        std::string text = "Practice Deaths: " + std::to_string(m.levelPracticeDeaths);
        if (bSetting("stats.practice-deaths", "show-share", true)) {
            const double share = m.levelDeaths > 0
                ? static_cast<double>(m.levelPracticeDeaths) / static_cast<double>(m.levelDeaths) * 100.0
                : 0.0;
            text += " (" + fmtNumber(share, 1, false) + "% of deaths)";
        }
        drawRow("stats.practice-deaths", text, rowStyleFor("stats.practice-deaths"));
    }

    if (enabled("stats.noclip-accuracy")) {
        drawRow("stats.noclip-accuracy", "Noclip Accuracy: N/A", rowStyleFor("stats.noclip-accuracy"));
    }

    if (enabled("stats.noclip-deaths")) {
        drawRow("stats.noclip-deaths", "Noclip Deaths: N/A", rowStyleFor("stats.noclip-deaths"));
    }

    if (enabled("stats.level-time")) {
        const bool millis = bSetting("stats.level-time", "show-milliseconds", false);
        const std::string text = "Level Time: " + formatDuration(m.levelSeconds, millis);
        drawRow("stats.level-time", text, rowStyleFor("stats.level-time"));
    }

    if (enabled("stats.session-time")) {
        const bool includePause = bSetting("stats.session-time", "include-pause", false);
        const double seconds = includePause ? m.sessionWallSeconds : m.sessionSeconds;
        const std::string text = "Session Time: " + formatDuration(seconds, false);
        drawRow("stats.session-time", text, rowStyleFor("stats.session-time"));
    }

    if (enabled("stats.total-playtime")) {
        // Profile persistence stores no lifetime playtime total.
        drawRow("stats.total-playtime", "Total Playtime: N/A", rowStyleFor("stats.total-playtime"));
    }

    if (enabled("stats.clock")) {
        const bool twelve = sSetting("stats.clock", "format", "24 Hour") == "12 Hour";
        const bool showSeconds = bSetting("stats.clock", "show-seconds", true);
        const std::string text = "Clock: " + formatClock(twelve, showSeconds);
        drawRow("stats.clock", text, rowStyleFor("stats.clock"));
    }

    if (enabled("stats.date")) {
        const std::string fmt = sSetting("stats.date", "format", "ISO (YYYY-MM-DD)");
        const std::string text = "Date: " + formatDate(fmt);
        drawRow("stats.date", text, rowStyleFor("stats.date"));
    }

    if (enabled("stats.level-name")) {
        std::string name = m.levelName.empty() ? "Unknown" : m.levelName;
        if (bSetting("stats.level-name", "truncate-long", true)) {
            const int maxLen = std::clamp(iSetting("stats.level-name", "max-length", 32), 8, 80);
            if (static_cast<int>(name.size()) > maxLen) {
                if (maxLen > 3) name = name.substr(0, static_cast<std::size_t>(maxLen - 3)) + "...";
                else name = name.substr(0, static_cast<std::size_t>(maxLen));
            }
        }
        drawRow("stats.level-name", "Level: " + name, rowStyleFor("stats.level-name"));
    }

    if (enabled("stats.level-id")) {
        std::string text;
        if (m.levelId > 0) text = "Level ID: " + std::to_string(m.levelId);
        else text = bSetting("stats.level-id", "label-local", true) ? "Level ID: Local" : "Level ID: 0";
        drawRow("stats.level-id", text, rowStyleFor("stats.level-id"));
    }

    if (enabled("stats.creator-name")) {
        std::string text = "Creator: " + (m.creatorName.empty() ? std::string("Unknown") : m.creatorName);
        if (bSetting("stats.creator-name", "show-verified", true) && m.verified) text += " (Verified)";
        drawRow("stats.creator-name", text, rowStyleFor("stats.creator-name"));
    }

    if (enabled("stats.song-name")) {
        const std::string fmt = sSetting("stats.song-name", "format", "Title");
        const std::string title = m.songTitle.empty() ? "N/A" : m.songTitle;
        const std::string artist = m.songArtist;
        std::string text;
        if (fmt == "Title") {
            text = "Song: " + title;
        } else if (fmt == "Artist - Title") {
            text = artist.empty() ? ("Song: " + title) : ("Song: " + artist + " - " + title);
        } else {
            text = artist.empty() ? ("Song: " + title) : ("Song: " + title + " - " + artist);
        }
        drawRow("stats.song-name", text, rowStyleFor("stats.song-name"));
    }

    if (enabled("stats.song-time")) {
        const bool showTotal = bSetting("stats.song-time", "show-total", true);
        const bool millis = bSetting("stats.song-time", "show-milliseconds", false);
        std::string text = "Song: " + formatDuration(m.songElapsed, millis);
        if (showTotal) {
            text += " / ";
            text += m.hasSongDuration ? formatDuration(m.songDuration, millis) : std::string("--");
        }
        drawRow("stats.song-time", text, rowStyleFor("stats.song-time"));
    }

    if (enabled("stats.song-progress")) {
        const int prec = std::clamp(iSetting("stats.song-progress", "precision", 1), 0, 3);
        std::string text = "Song Progress: N/A";
        if (m.hasSongDuration && m.songDuration > 0.0) {
            const double progress = std::clamp(m.songElapsed / m.songDuration * 100.0, 0.0, 100.0);
            text = "Song Progress: " + fmtNumber(progress, prec, false) + "%";
        }
        drawRow("stats.song-progress", text, rowStyleFor("stats.song-progress"));
    }

    if (enabled("stats.current-position")) {
        const std::string axes = sSetting("stats.current-position", "axes", "Both");
        const int prec = std::clamp(iSetting("stats.current-position", "precision", 0), 0, 2);
        std::string text = "Pos: --";
        if (m.hasPlayer) {
            if (axes == "X Only") text = "Pos X: " + fmtNumber(m.playerPos.x, prec, false);
            else if (axes == "Y Only") text = "Pos Y: " + fmtNumber(m.playerPos.y, prec, false);
            else text = "Pos: " + fmtNumber(m.playerPos.x, prec, false) + ", " + fmtNumber(m.playerPos.y, prec, false);
        }
        drawRow("stats.current-position", text, rowStyleFor("stats.current-position"));
    }

    if (enabled("stats.current-velocity")) {
        const std::string axes = sSetting("stats.current-velocity", "axes", "Both");
        const int prec = std::clamp(iSetting("stats.current-velocity", "precision", 1), 0, 2);
        std::string text = "Vel: --";
        if (m.hasPlayer) {
            if (axes == "X Only") text = "Vel X: " + fmtNumber(m.velX, prec, false);
            else if (axes == "Y Only") text = "Vel Y: " + fmtNumber(m.velY, prec, false);
            else text = "Vel: " + fmtNumber(m.velX, prec, false) + ", " + fmtNumber(m.velY, prec, false);
        }
        drawRow("stats.current-velocity", text, rowStyleFor("stats.current-velocity"));
    }

    if (enabled("stats.current-rotation")) {
        const int prec = std::clamp(iSetting("stats.current-rotation", "precision", 1), 0, 2);
        std::string text = "Rotation: --";
        if (m.hasPlayer) text = "Rotation: " + fmtNumber(m.rotation, prec, false) + " deg";
        drawRow("stats.current-rotation", text, rowStyleFor("stats.current-rotation"));
    }

    if (enabled("stats.current-gravity")) {
        const bool indicator = sSetting("stats.current-gravity", "style", "Text") == "Indicator";
        std::string text;
        if (indicator) text = std::string("Gravity: ") + (m.gravityInverted ? "^ Inverted" : "v Normal");
        else text = std::string("Gravity: ") + (m.gravityInverted ? "Inverted" : "Normal");
        drawRow("stats.current-gravity", text, rowStyleFor("stats.current-gravity"));
    }

    if (enabled("stats.current-gamemode")) {
        const std::string casing = sSetting("stats.current-gamemode", "casing", "Title Case");
        std::string mode = gamemodeName(m.gamemode);
        if (casing == "Uppercase") mode = toUpperAscii(mode);
        else if (casing == "Lowercase") mode = toLowerAscii(mode);
        drawRow("stats.current-gamemode", "Mode: " + mode, rowStyleFor("stats.current-gamemode"));
    }

    if (enabled("stats.current-speed")) {
        const std::string style = sSetting("stats.current-speed", "style", "Multiplier");
        const std::string mult = speedMultiplierLabel(m.speedMultiplier);
        const std::string name = speedNameLabel(m.speedMultiplier);
        std::string text;
        if (style == "Name") text = "Speed: " + name;
        else if (style == "Both") text = "Speed: " + mult + " (" + name + ")";
        else text = "Speed: " + mult;
        drawRow("stats.current-speed", text, rowStyleFor("stats.current-speed"));
    }

    if (enabled("stats.current-startpos")) {
        std::string text = "StartPos: Level Start";
        if (m.hasStartPos) {
            text = "StartPos: Used";
            if (bSetting("stats.current-startpos", "show-coordinates", false)) {
                text += " (" + fmtNumber(m.startPos.x, 0, false) + ", " + fmtNumber(m.startPos.y, 0, false) + ")";
            }
        }
        drawRow("stats.current-startpos", text, rowStyleFor("stats.current-startpos"));
    }

    if (enabled("stats.current-checkpoint")) {
        std::string text = "Checkpoint: none";
        if (m.checkpointCount > 0) {
            text = "Checkpoint: #" + std::to_string(m.checkpointCount);
            if (bSetting("stats.current-checkpoint", "show-percentage", true) && m.hasCheckpointPercent) {
                const int prec = std::clamp(iSetting("stats.current-checkpoint", "precision", 0), 0, 2);
                text += " (" + fmtNumber(m.checkpointPercent, prec, false) + "%)";
            }
        }
        drawRow("stats.current-checkpoint", text, rowStyleFor("stats.current-checkpoint"));
    }
}

// ---------------------------------------------------------------------------
// Render: label.custom-text / label.custom-formatting
// ---------------------------------------------------------------------------

void renderCustomLabels(double nowSec) {
    if (enabled("label.custom-text")) {
        const std::string source = sSetting("label.custom-text", "source", "Editor Text");
        std::string text;
        if (source == "Clipboard") {
            if (g.lastClipboardSec <= 0.0 || nowSec - g.lastClipboardSec >= 0.5) {
                g.lastClipboardSec = nowSec;
                g.clipboardText = sanitizeSingleLine(geode::utils::clipboard::read());
            }
            text = g.clipboardText;
        } else if (source == "Session Summary") {
            text = composeSessionSummary();
        } else if (source == "Custom Format") {
            std::string tmpl;
            if (!readLabelConfigText("label.custom-text", tmpl) || tmpl.empty()) {
                tmpl = "{fps}|{cps}|{attempts}|{best}";
            }
            text = expandInlineTemplate(tmpl, false, true);
        } else {
            std::string editorText;
            if (!readLabelConfigText("label.custom-text", editorText) || editorText.empty()) {
                editorText = sSetting("label.custom-text", "text", "");
            }
            if (editorText.empty()) editorText = "PULSE";
            text = sanitizeSingleLine(editorText);
        }
        const int maxLen = std::clamp(iSetting("label.custom-text", "max-length", 120), 1, 256);
        if (static_cast<int>(text.size()) > maxLen) text.resize(static_cast<std::size_t>(maxLen));

        RowStyle style;
        style.freePlacement = true;
        style.anchorIdx = anchorIndexFromName(sSetting("label.custom-text", "anchor", "Top Left"));
        style.offX = static_cast<float>(iSetting("label.custom-text", "x-offset", 0));
        style.offY = static_cast<float>(iSetting("label.custom-text", "y-offset", 0));
        style.scale = 0.5f * static_cast<float>(std::clamp(fSetting("label.custom-text", "scale", 1.0), 0.25, 3.0));
        style.shadow = bSetting("label.custom-text", "shadow", true);
        style.outline = bSetting("label.custom-text", "outline", false);
        drawRow("label.custom-text", text, style);
    }

    if (enabled("label.custom-formatting")) {
        std::string tmpl;
        if (!readLabelConfigText("label.custom-formatting", tmpl) || tmpl.empty()) {
            tmpl = "{fps}|{cps}|{attempts}|{best}";
        }
        const bool trimDecimals = bSetting("label.custom-formatting", "trim-decimals", true);
        const bool showUnavailable = bSetting("label.custom-formatting", "show-unavailable", false);
        const int maxTokens = std::clamp(iSetting("label.custom-formatting", "max-tokens", 8), 1, 32);
        const std::string separator = separatorString(sSetting("label.custom-formatting", "separator", "Pipe"));
        std::string text = composeFormattedText(tmpl, separator, maxTokens, trimDecimals, showUnavailable);
        text = applyCaseMode(text, sSetting("label.custom-formatting", "case", "As Typed"));

        RowStyle style;
        style.freePlacement = true;
        style.anchorIdx = anchorIndexFromName(sSetting("label.custom-formatting", "anchor", "Top Left"));
        style.offX = 0.0f;
        style.offY = 0.0f;
        style.scale = kRowScale;
        style.shadow = true;
        style.outline = false;
        drawRow("label.custom-formatting", text, style);
    }
}

void renderAll(PlayLayer* layer, double nowSec, std::time_t wallNow) {
    if (!g.root) return;
    g.win = g.root->getContentSize();
    for (std::size_t k = 0; k < g.cornerCursor.size(); ++k) {
        const bool top = k < 2;
        g.cornerCursor[k] = top ? (g.win.height - kRowMargin) : kRowMargin;
    }
    g.bgUsed = false;

    renderHud(g.m);
    renderStatusModules(layer, nowSec, wallNow);
    renderStatsModules(nowSec);
    renderCustomLabels(nowSec);

    hideUnusedSlots();
    if (g.bg && !g.bgUsed) g.bg->setVisible(false);
}

// ---------------------------------------------------------------------------
// Tick entry + lifecycle
// ---------------------------------------------------------------------------

void tickRuntime(float dt) {
    (void)dt;
    const double nowSec = steadyNowSec();
    const std::time_t wallNow = std::time(nullptr);
    double dtSec = 0.0;
    bool hasDt = false;
    if (g.hasLastTick) {
        dtSec = nowSec - g.lastTickSec;
        if (dtSec > 0.0 && dtSec <= 1.0) hasDt = true;
    }
    g.hasLastTick = true;
    g.lastTickSec = nowSec;

    auto* director = cocos2d::CCDirector::sharedDirector();
    PlayLayer* layer = director ? PlayLayer::get() : nullptr;
    if (!layer || !director) {
        hideRoot();
        if (g.layer) {
            finalizeRun();
            resetLevelState(nullptr, std::string());
            g.hasLastTick = true;
            g.lastTickSec = nowSec;
        }
        g.frameSamples.clear();
        g.tickSamples.clear();
        return;
    }

    if (hasDt) {
        const double dtMs = dtSec * 1000.0;
        if (dtMs > 1000.0) {
            g.frameSamples.clear();
        } else if (dtMs > 0.0) {
            g.frameSamples.push_back({nowSec, dtMs});
            while (!g.frameSamples.empty() && g.frameSamples.front().wall < nowSec - 6.0) g.frameSamples.pop_front();
            while (g.frameSamples.size() > 6000) g.frameSamples.pop_front();
            ++g.gameplayFrameCount;
            g.gameplaySeconds += dtSec;
        }
    }

    auto& client = PulseClient::get();
    if (hasDt) g.sessionWallSeconds += dtSec;

    trackAttemptAndInputs(layer, client, nowSec, wallNow);
    if (!layer->m_isPaused) {
        ++g.levelFrames;
        ++g.sessionFrames;
        if (client.attemptActive()) ++g.attemptFrames;
    }
    const cocos2d::CCSize win = director->getWinSize();
    buildMetrics(layer, client, nowSec, wallNow, win);

    auto* scene = director->getRunningScene();
    if (client.panelOpen() || !scene || layer->getParent() == nullptr) {
        hideRoot();
        return;
    }
    if (!attachRoot(director, scene)) {
        hideRoot();
        return;
    }
    g.root->setVisible(true);
    renderAll(layer, nowSec, wallNow);
}

class HudTicker : public cocos2d::CCObject {
public:
    void update(float dt) override {
        tickRuntime(dt);
    }
};

void ensureTicker() {
    if (g.ticker) return;
    auto* ticker = new HudTicker();
    if (!ticker) return;
    ticker->retain();
    auto* scheduler = cocos2d::CCScheduler::get();
    if (!scheduler) {
        ticker->release();
        return;
    }
    scheduler->scheduleUpdateForTarget(ticker, 0, false);
    g.ticker = ticker;
}

void shutdownHud() {
    if (g.ticker) {
        if (auto* scheduler = cocos2d::CCScheduler::get()) {
            scheduler->unscheduleUpdateForTarget(g.ticker);
        }
        g.ticker->release();
        g.ticker = nullptr;
    }
    destroyNodes();
    g = State{};
}

} // namespace

} // namespace pulse::runtime::huddetail

namespace pulse::runtime::hud {

void ensure() {
    huddetail::ensureTicker();
}

void shutdown() {
    huddetail::shutdownHud();
}

} // namespace pulse::runtime::hud

class $modify(PulseHudPlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        pulse::runtime::hud::ensure();
        return true;
    }
};
