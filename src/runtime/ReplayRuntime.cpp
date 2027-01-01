// Runtime owner for Replay, Macro Studio and Frame Correction.
//
// Lifecycle:
//   PlayLayer::resetLevel / destroyPlayer / levelComplete / onExit drive the
//   attempt clock and recording/playback boundaries. GJBaseGameLayer::update
//   advances the tick clock, injects due playback events and journals active
//   recordings. GJBaseGameLayer::handleButton captures real inputs and blocks
//   manual input while replay playback is driving the attempt.
//
// Module actions are edge-triggered from CCDirector::drawScene so they work in
// gameplay, pause menus and the main menu. Persistent switches (auto-record,
// playback, record) are read every frame. All state lives here; no duplicate
// flags are cached elsewhere.

#include "runtime/RuntimeSupport.hpp"

#include "replay/Correction.hpp"
#include "replay/Macro.hpp"

#include <Geode/modify/CCDirector.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace pulse::runtime::replaydetail {

using pulse::runtime::bSetting;
using pulse::runtime::enabled;
using pulse::runtime::fSetting;
using pulse::runtime::iSetting;
using pulse::runtime::sSetting;
using pulse::runtime::status;

namespace {

constexpr double kTickHz = kSimulationTickHz;
constexpr std::uint32_t kMaxPlaybackTick = 5000000u;
constexpr std::size_t kManualMaxEvents = 500000u;

// Guards synthetic handleButton injections so they pass through to the game
// without being recorded or blocked by the playback input filter.
bool gInjecting = false;

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

int clampInt(int value, int lo, int hi) {
    return std::clamp(value, lo, hi);
}

std::uint32_t clampTick(std::int64_t value) {
    if (value <= 0) return 0;
    return static_cast<std::uint32_t>(std::min<std::int64_t>(value, static_cast<std::int64_t>(kMaxPlaybackTick)));
}

std::uint64_t fnv1a(std::string_view data) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

struct LevelInfo {
    std::string key;
    std::string levelId;
    std::string name;
    std::string creator;
    std::string fingerprint;
};

LevelInfo infoFor(PlayLayer* layer) {
    LevelInfo info;
    info.levelId = "0";
    info.name = "Unknown";
    if (!layer || !layer->m_level) {
        info.key = "unknown";
        return info;
    }
    auto* level = layer->m_level;
    info.name = level->m_levelName;
    info.creator = level->m_creatorName;
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%016llx",
                  static_cast<unsigned long long>(fnv1a(level->m_levelString)));
    info.fingerprint = buffer;
    const int id = static_cast<int>(level->m_levelID.value());
    if (id > 0) {
        info.levelId = std::to_string(id);
        info.key = "level:" + info.levelId;
    } else {
        info.key = "local:" + info.name + ":" + info.fingerprint;
    }
    return info;
}

std::optional<std::uint8_t> replayButtonForGd(int gdButton) {
    switch (gdButton) {
        case 1: return 0; // Jump
        case 2: return 1; // Left
        case 3: return 2; // Right
        default: return std::nullopt;
    }
}

int gdButtonForReplay(std::uint8_t replayButton) {
    switch (replayButton) {
        case 0: return 1;
        case 1: return 2;
        case 2: return 3;
        default: return 0;
    }
}

std::string buttonName(std::uint8_t button) {
    switch (button) {
        case 0: return "Jump";
        case 1: return "Left";
        case 2: return "Right";
        case 3: return "Down";
        default: return "Button" + std::to_string(button);
    }
}

std::string sanitizeBase(std::string_view base) {
    std::string out = ReplayLibrary::sanitizeBaseName(base);
    if (out.empty()) out = "replay";
    return out;
}

std::uint32_t replayDuration(const Replay& replay) {
    std::uint32_t maxTick = replay.metadata.durationTicks;
    for (const auto& event : replay.events) maxTick = std::max(maxTick, event.tick);
    return maxTick;
}

struct RuntimeState {
    PlayLayer* layer = nullptr;
    bool attemptActive = false;
    double attemptElapsed = 0.0;
    std::uint32_t sessionTickOffset = 0;
    std::uint32_t lastRecordedTick = 0;
    std::uint32_t lastPlayheadTick = 0;
    std::optional<Replay> lastRecorded;

    LevelInfo level;
    bool hasLevel = false;

    ReplayRecorder recorder;
    bool recording = false;
    bool recordingLive = false;
    bool recordingAuto = false;
    bool recordingPerAttempt = false;
    std::string recordingMode = "Attempt";
    std::string recordingBase;
    std::uint32_t journalEvents = 0;
    double journalTimer = 0.0;
    bool journalActive = false;
    std::filesystem::path journalPath;

    ReplayPlayback playback;
    bool playbackActive = false;
    bool playbackPaused = false;
    bool pauseFreezesClock = true;
    double playbackClock = 0.0;
    std::string playbackId;
    std::uint32_t playbackStartTick = 0;
    std::uint32_t playbackEndTick = 0;
    std::uint32_t loopsDone = 0;

    std::optional<Replay> resumeReplay;
    std::string resumeId;
    bool resumeIsLoop = false;

    bool hasSectionOverride = false;
    std::uint32_t sectionOverrideStart = 0;
    std::uint32_t sectionOverrideEnd = 0;

    std::optional<MacroEditor> editor;
    std::string editorId;
    std::string editorName;
    bool editorEdited = false;
    bool hasCorrected = false;
    Replay correctedReplay;
    std::optional<Replay> baseReplay;

    std::vector<TimingComparison> lastComparisons;
    int lastCorrectedCount = 0;

    std::unordered_map<std::string, bool> prev;
    bool seeded = false;
    bool recoveryChecked = false;
    bool pendingLoop = false;
    std::unordered_set<std::string> importedFiles;
};

RuntimeState& state() {
    static RuntimeState s;
    return s;
}

ReplayLibrary& library() {
    return PulseClient::get().library();
}

std::string entryName(const ReplayLibraryEntry& entry) {
    return entry.levelName.empty() ? entry.name : entry.levelName;
}

std::optional<Replay> loadLatestForLevel(const std::string& levelId, const std::string& levelName,
                                         std::string* outId = nullptr, std::string* outError = nullptr) {
    if (levelId.empty() && levelName.empty()) return std::nullopt;
    ReplaySearchQuery query;
    const bool onlineId = !levelId.empty() && levelId != "0";
    if (onlineId) query.levelId = levelId;
    auto entries = library().search(query);
    const ReplayLibraryEntry* best = nullptr;
    for (const auto& entry : entries) {
        if (onlineId) {
            if (entry.levelId != levelId) continue;
        } else {
            if (!levelName.empty() && entryName(entry) != levelName) continue;
            if (!levelId.empty() && !entry.levelId.empty() && entry.levelId != levelId) continue;
        }
        if (!best || entry.modifiedAt > best->modifiedAt) best = &entry;
    }
    if (!best) return std::nullopt;
    std::string error;
    auto replay = library().load(best->id, &error);
    if (!replay) {
        if (outError) *outError = error;
        return std::nullopt;
    }
    if (outId) *outId = best->id;
    return replay;
}

std::optional<Replay> loadSelectedOrLatest(std::string* outId = nullptr, std::string* outError = nullptr) {
    auto& st = state();
    if (!st.editorId.empty() && library().contains(st.editorId)) {
        std::string error;
        auto replay = library().load(st.editorId, &error);
        if (replay) {
            if (outId) *outId = st.editorId;
            return replay;
        }
        if (outError) *outError = error;
        return std::nullopt;
    }
    if (st.hasLevel) {
        std::string id;
        std::string error;
        auto replay = loadLatestForLevel(st.level.levelId, st.level.name, &id, &error);
        if (replay) {
            if (outId) *outId = id;
            return replay;
        }
        if (outError && !error.empty()) *outError = error;
    }
    auto entries = library().list();
    const ReplayLibraryEntry* best = nullptr;
    for (const auto& entry : entries) {
        if (!best || entry.modifiedAt > best->modifiedAt) best = &entry;
    }
    if (!best) {
        if (outError) *outError = "no replays in library";
        return std::nullopt;
    }
    std::string error;
    auto replay = library().load(best->id, &error);
    if (!replay) {
        if (outError) *outError = error;
        return std::nullopt;
    }
    if (outId) *outId = best->id;
    return replay;
}

std::uint32_t currentAttemptTick() {
    auto& st = state();
    const double seconds = std::max(0.0, st.attemptElapsed);
    return static_cast<std::uint32_t>(std::llround(seconds * kTickHz));
}

std::uint32_t currentRecordTick() {
    auto& st = state();
    return currentAttemptTick() + st.sessionTickOffset;
}

std::uint32_t playheadTick() {
    auto& st = state();
    if (st.playbackActive && st.playback.loaded()) {
        return clampTick(std::llround(std::max(0.0, st.playbackClock) * kTickHz));
    }
    return st.attemptActive ? currentAttemptTick() : st.lastPlayheadTick;
}

double playbackSpeed() {
    if (!enabled("replay.speed")) return 1.0;
    return std::clamp(fSetting("replay.speed", "speed", 1.0), 0.1, 4.0);
}

ReplayMetadata makeMetadata(bool autoMode, const std::string& base) {
    auto& st = state();
    ReplayMetadata meta;
    meta.formatVersion = kReplayFormatVersion;
    meta.clientVersion = std::string(kClientVersion);
    meta.gameVersion = "2.2091";
    meta.levelId = st.hasLevel ? st.level.levelId : "0";
    meta.levelName = st.hasLevel ? st.level.name : "Unknown";
    meta.creatorName = st.hasLevel ? st.level.creator : "";
    meta.levelFingerprint = st.hasLevel ? st.level.fingerprint : "";
    meta.createdAt = nowMs();
    meta.modifiedAt = meta.createdAt;
    meta.tags = {autoMode ? "auto" : "manual"};
    meta.manual = !autoMode;
    if (st.layer && st.layer->m_level) {
        meta.practice = st.layer->m_isPracticeMode;
        meta.platformer = st.layer->m_isPlatformer;
        meta.dual = st.layer->m_gameState.m_isDualMode;
    }
    meta.assisted = PulseClient::get().session().attemptAssisted();
    meta.notes = base;
    return meta;
}

void clearJournal() {
    auto& st = state();
    if (!st.journalPath.empty()) {
        std::error_code ec;
        std::filesystem::remove(st.journalPath, ec);
        st.journalPath.clear();
    }
    st.journalEvents = 0;
    st.journalTimer = 0.0;
    st.journalActive = false;
}

void startRecording(bool autoMode, const std::string& base) {
    auto& st = state();
    if (st.recording) return;
    std::string cleanBase = sanitizeBase(base);
    ReplayMetadata meta = makeMetadata(autoMode, cleanBase);
    std::size_t maxEvents = kManualMaxEvents;
    if (autoMode) {
        int configured = clampInt(iSetting("replay.auto-record", "max-events", 50000), 1000, 500000);
        maxEvents = static_cast<std::size_t>(configured);
    }
    st.recorder = ReplayRecorder(meta, maxEvents);
    st.recording = true;
    st.recordingLive = false;
    st.recordingAuto = autoMode;
    st.recordingBase = cleanBase;
    st.recordingMode = autoMode ? "Attempt" : sSetting("replay.record", "mode", "Attempt");
    st.recordingPerAttempt = autoMode || st.recordingMode == "Attempt";
    st.lastRecordedTick = 0;
    st.sessionTickOffset = 0;
    st.journalTimer = 0.0;
    st.journalEvents = 0;
    st.journalActive = false;
}

void releaseHeldInRecorder(std::uint32_t tick) {
    auto& st = state();
    if (!st.recording) return;
    const std::uint32_t releaseTick = tick >= std::numeric_limits<std::uint32_t>::max() - 1 ? tick : tick + 1;
    bool released = false;
    for (std::uint8_t player = 1; player <= 2; ++player) {
        for (std::uint8_t button = 0; button < kReplayButtonCount; ++button) {
            if (!st.recorder.isHeld(player, button)) continue;
            if (st.recorder.recordRelease(releaseTick, player, button)) {
                st.lastRecordedTick = std::max(st.lastRecordedTick, releaseTick);
                released = true;
            }
        }
    }
    if (released) {
        st.lastRecordedTick = std::max(st.lastRecordedTick, releaseTick);
    }
}

void finishRecording(bool completed, bool save) {
    auto& st = state();
    if (!st.recording) return;
    const std::uint32_t tick = currentRecordTick();
    releaseHeldInRecorder(tick);
    std::uint32_t duration = std::max(tick, st.lastRecordedTick);
    st.recorder.setDurationTicks(duration);

    std::string error;
    auto replay = st.recorder.snapshot(&error);
    const bool wasAuto = st.recordingAuto;
    const std::string base = st.recordingBase;
    st.recording = false;
    st.recordingLive = false;
    st.recordingAuto = false;
    st.recordingPerAttempt = false;
    st.recordingMode.clear();
    st.recordingBase.clear();
    st.sessionTickOffset = 0;
    clearJournal();

    if (!replay) {
        status("Replay snapshot failed: " + error);
        return;
    }
    auto& meta = replay->metadata;
    meta.modifiedAt = nowMs();
    meta.durationTicks = std::max(meta.durationTicks, replayDuration(*replay));
    if (st.layer && st.layer->m_level) {
        meta.practice = st.layer->m_isPracticeMode;
        meta.platformer = st.layer->m_isPlatformer;
        meta.dual = st.layer->m_gameState.m_isDualMode;
    }
    meta.assisted = meta.assisted || PulseClient::get().session().attemptAssisted();
    if (completed) meta.tags.push_back("complete");
    if (meta.tags.size() > kReplayMaxTags) meta.tags.resize(kReplayMaxTags);

    if (replay->events.empty()) {
        status("Recording stopped: no inputs captured");
        return;
    }
    st.lastRecorded = *replay;
    if (!save) {
        st.baseReplay = *replay;
        st.editor.emplace(*replay);
        st.editorId.clear();
        st.editorName = meta.levelName;
        st.editorEdited = false;
        st.hasCorrected = false;
        status("Recording stopped (" + std::to_string(replay->events.size()) + " events)");
        return;
    }
    std::string id;
    auto saved = library().saveNew(*replay, sanitizeBase(base), &id);
    if (!saved) {
        status("Replay save failed: " + saved.message);
        return;
    }
    st.baseReplay = *replay;
    st.editor.emplace(*replay);
    st.editorId = id;
    st.editorName = meta.levelName;
    st.editorEdited = false;
    st.hasCorrected = false;
    status(std::string(wasAuto ? "Auto-recorded replay: " : "Replay saved: ") + id + " (" +
           std::to_string(replay->events.size()) + " events)");
}

void handleOriginalInput(bool down, int gdButton, bool isPlayer1) {
    auto& st = state();
    if (!st.recording) return;
    const bool includeInputs = st.recordingAuto || bSetting("replay.record", "include-inputs", true);
    if (!includeInputs) return;
    auto replayButton = replayButtonForGd(gdButton);
    if (!replayButton) return;
    const std::uint8_t player = isPlayer1 ? 1 : 2;
    const std::uint32_t tick = currentRecordTick();
    if (down) {
        if (st.recorder.isHeld(player, *replayButton)) return;
        if (st.recorder.recordPress(tick, player, *replayButton)) {
            st.lastRecordedTick = std::max(st.lastRecordedTick, tick);
        }
    } else {
        if (!st.recorder.isHeld(player, *replayButton)) return;
        if (st.recorder.recordRelease(tick, player, *replayButton)) {
            st.lastRecordedTick = std::max(st.lastRecordedTick, tick);
        }
    }
}

void injectInput(GJBaseGameLayer* layer, bool down, int gdButton, bool isPlayer1) {
    if (!layer || gdButton == 0) return;
    gInjecting = true;
    layer->handleButton(down, gdButton, isPlayer1);
    gInjecting = false;
}

void injectEvent(PlayLayer* layer, const ReplayEvent& event) {
    if (!layer) return;
    const int gdButton = gdButtonForReplay(event.button);
    if (gdButton != 0) injectInput(layer, event.down, gdButton, event.player == 1);
}

void releasePlaybackHeld(PlayLayer* layer) {
    auto& st = state();
    if (!layer || !st.playback.loaded()) return;
    for (std::uint8_t player = 1; player <= 2; ++player) {
        for (std::uint8_t button = 0; button < kReplayButtonCount; ++button) {
            if (!st.playback.isDown(player, button)) continue;
            const int gdButton = gdButtonForReplay(button);
            if (gdButton != 0) injectInput(layer, false, gdButton, player == 1);
        }
    }
}

void stopPlayback(PlayLayer* layer, bool clearResume) {
    auto& st = state();
    if (layer && st.playback.loaded()) releasePlaybackHeld(layer);
    st.playback.unload();
    st.playbackActive = false;
    st.playbackPaused = false;
    st.playbackId.clear();
    st.playbackStartTick = 0;
    st.playbackEndTick = 0;
    if (clearResume) {
        st.resumeReplay.reset();
        st.resumeId.clear();
        st.resumeIsLoop = false;
    }
}

std::uint32_t effectiveEndLimit(const Replay& replay) {
    auto& st = state();
    if (st.playbackEndTick > 0) return st.playbackEndTick;
    return std::max<std::uint32_t>(1, replayDuration(replay));
}

bool replayCompatible(const Replay& replay, std::string* reason) {
    if (!enabled("replay.compatibility")) return true;
    if (bSetting("replay.compatibility", "check-format-version", true) &&
        replay.metadata.formatVersion != kReplayFormatVersion) {
        if (reason) *reason = "unsupported format version";
        return false;
    }
    auto& st = state();
    if (bSetting("replay.compatibility", "check-level-fingerprint", true) && st.hasLevel &&
        !replay.metadata.levelFingerprint.empty() && !st.level.fingerprint.empty() &&
        replay.metadata.levelFingerprint != st.level.fingerprint) {
        if (reason) *reason = "level fingerprint mismatch";
        return false;
    }
    if (bSetting("replay.compatibility", "check-client-version", false) &&
        replay.metadata.clientVersion != std::string(kClientVersion)) {
        if (reason) *reason = "client version mismatch";
        return false;
    }
    return true;
}

void markPlaybackAssistance() {
    auto& client = PulseClient::get();
    if (!client.session().attemptActive()) return;
    client.session().markAssistance(Classification::Purple, "replay.playback",
                                    static_cast<std::int64_t>(currentAttemptTick()));
}

std::uint32_t nearestEventTick(const Replay& replay, std::uint32_t target) {
    if (replay.events.empty()) return target;
    std::uint32_t best = target;
    std::uint64_t bestDistance = std::numeric_limits<std::uint64_t>::max();
    for (const auto& event : replay.events) {
        const std::uint64_t distance = event.tick >= target
            ? static_cast<std::uint64_t>(event.tick - target)
            : static_cast<std::uint64_t>(target - event.tick);
        if (distance < bestDistance || (distance == bestDistance && event.tick < best)) {
            best = event.tick;
            bestDistance = distance;
        }
    }
    return best;
}

bool startPlayback(PlayLayer* layer, const Replay& replay, const std::string& id, bool manual,
                   bool continuing) {
    auto& st = state();
    std::string incompatReason;
    if (!replayCompatible(replay, &incompatReason)) {
        if (bSetting("replay.compatibility", "block-incompatible", true)) {
            status("Playback blocked: " + incompatReason);
            return false;
        }
    }
    if (st.playbackActive || st.playback.loaded()) {
        stopPlayback(layer, false);
    }
    auto loaded = st.playback.load(replay);
    if (!loaded) {
        status("Playback load failed: " + loaded.message);
        return false;
    }
    if (st.recording) finishRecording(false, true);
    if (enabled("replay.record")) modules().setEnabled("replay.record", false);

    const std::uint32_t duration = replayDuration(replay);
    std::uint32_t startTick = 0;
    std::uint32_t endTick = 0;
    if (st.hasSectionOverride) {
        startTick = st.sectionOverrideStart;
        endTick = st.sectionOverrideEnd;
        st.hasSectionOverride = false;
        st.sectionOverrideStart = 0;
        st.sectionOverrideEnd = 0;
    } else if (enabled("replay.section")) {
        startTick = clampTick(iSetting("replay.section", "start-tick", 0));
        endTick = clampTick(iSetting("replay.section", "end-tick", 0));
    } else {
        if (enabled("replay.start-position")) {
            startTick = clampTick(iSetting("replay.start-position", "start-tick", 0));
            if (bSetting("replay.start-position", "snap-to-event", true) && startTick > 0) {
                startTick = nearestEventTick(replay, startTick);
            }
        }
        if (enabled("replay.end-position")) {
            endTick = clampTick(iSetting("replay.end-position", "end-tick", 0));
        }
    }
    if (duration > 0 && startTick > duration) startTick = duration;
    if (endTick > 0) {
        if (duration > 0 && endTick > duration) endTick = duration;
        if (endTick <= startTick) {
            endTick = std::min<std::uint32_t>(duration > 0 ? duration : startTick + 1, startTick + 1);
            if (endTick <= startTick) endTick = startTick + 1;
        }
    }
    st.playbackStartTick = startTick;
    st.playbackEndTick = endTick;

    st.playbackActive = true;
    st.playbackPaused = false;
    st.playbackId = id;
    if (!continuing) st.loopsDone = 0;

    std::vector<ReplayEvent> initial;
    if (startTick == 0) {
        initial = st.playback.advanceTo(0);
    } else {
        st.playback.seek(startTick - 1);
        initial = st.playback.advanceTo(startTick);
    }
    for (const auto& event : initial) injectEvent(layer, event);
    st.playbackClock = static_cast<double>(startTick) / kTickHz;

    if (manual && !id.empty()) {
        st.resumeId = id;
    }
    markPlaybackAssistance();
    const std::string label = id.empty() ? std::string("edited replay") : id;
    status("Playback: " + label + " (" + std::to_string(replay.events.size()) + " events" +
           (startTick > 0 ? ", from tick " + std::to_string(startTick) : std::string()) + ")");
    return true;
}

std::optional<MacroEditor> snapshotRecordingEditor() {
    auto& st = state();
    if (!st.recording) return std::nullopt;
    std::string error;
    auto snap = st.recorder.snapshot(&error);
    if (!snap) return std::nullopt;
    snap->metadata.durationTicks = std::max(snap->metadata.durationTicks, currentRecordTick());
    return MacroEditor(std::move(*snap));
}

std::optional<Replay> workingReplay() {
    auto& st = state();
    if (st.editor) return st.editor->replay();
    if (st.recording) {
        auto snap = snapshotRecordingEditor();
        if (snap) return snap->replay();
    }
    if (st.lastRecorded) return *st.lastRecorded;
    if (st.hasCorrected) return st.correctedReplay;
    std::string error;
    auto loaded = loadSelectedOrLatest(nullptr, &error);
    if (loaded) return loaded;
    return std::nullopt;
}

bool ensureEditor(std::string* error) {
    auto& st = state();
    if (st.editor) return true;
    if (st.recording) {
        auto snap = snapshotRecordingEditor();
        if (snap) {
            st.editor.emplace(std::move(*snap));
            st.editorId.clear();
            st.editorName = st.level.name;
            return true;
        }
    }
    if (st.lastRecorded) {
        st.editor.emplace(*st.lastRecorded);
        st.editorName = st.lastRecorded->metadata.levelName;
        return true;
    }
    std::string id;
    std::string loadError;
    auto loaded = loadSelectedOrLatest(&id, &loadError);
    if (!loaded) {
        if (error) *error = loadError.empty() ? "no replay loaded" : loadError;
        return false;
    }
    st.editor.emplace(*loaded);
    st.editorId = id;
    st.editorName = loaded->metadata.levelName;
    st.baseReplay = *loaded;
    st.hasCorrected = false;
    st.editorEdited = false;
    return true;
}

std::vector<std::size_t> normalizedSelection(MacroEditor& editor) {
    std::vector<std::size_t> out;
    const auto& events = editor.events();
    auto raw = editor.selection();
    for (std::size_t index : raw) {
        if (index < events.size()) out.push_back(index);
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::optional<std::size_t> nearestIndex(const Replay& replay, std::uint32_t tick, bool wantPress,
                                        bool wantRelease) {
    if (replay.events.empty()) return std::nullopt;
    std::optional<std::size_t> best;
    std::uint64_t bestDistance = std::numeric_limits<std::uint64_t>::max();
    for (std::size_t i = 0; i < replay.events.size(); ++i) {
        const auto& event = replay.events[i];
        if (wantPress && !event.down) continue;
        if (wantRelease && event.down) continue;
        const std::uint64_t distance = event.tick >= tick
            ? static_cast<std::uint64_t>(event.tick - tick)
            : static_cast<std::uint64_t>(tick - event.tick);
        if (!best || distance < bestDistance) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

std::vector<std::size_t> selectionOrNearest(MacroEditor& editor, std::uint32_t tick, bool wantPress,
                                            bool wantRelease) {
    auto selection = normalizedSelection(editor);
    if (!selection.empty()) return selection;
    auto index = nearestIndex(editor.replay(), tick, wantPress, wantRelease);
    if (!index) return {};
    return {*index};
}

std::vector<std::size_t> pressSelectionOrNearest(MacroEditor& editor, std::uint32_t tick) {
    auto selection = normalizedSelection(editor);
    std::vector<std::size_t> presses;
    for (std::size_t index : selection) {
        if (index < editor.events().size() && editor.events()[index].down) presses.push_back(index);
    }
    if (!presses.empty()) return presses;
    auto index = nearestIndex(editor.replay(), tick, true, false);
    if (!index) return {};
    return {*index};
}

std::vector<std::size_t> expandSelectionWithReleases(const MacroEditor& editor,
                                                     const std::vector<std::size_t>& selection) {
    std::vector<std::size_t> expanded = selection;
    const auto& events = editor.events();
    for (std::size_t index : selection) {
        if (index >= events.size() || !events[index].down) continue;
        const auto& press = events[index];
        for (std::size_t j = index + 1; j < events.size(); ++j) {
            const auto& candidate = events[j];
            if (candidate.player != press.player || candidate.button != press.button) continue;
            if (candidate.down) break;
            expanded.push_back(j);
            break;
        }
    }
    std::sort(expanded.begin(), expanded.end());
    expanded.erase(std::unique(expanded.begin(), expanded.end()), expanded.end());
    return expanded;
}

std::optional<Replay> findReferenceReplay(const Replay& current, const std::string& excludeId) {
    auto& st = state();
    const auto entries = library().list();
    const ReplayLibraryEntry* best = nullptr;
    for (const auto& entry : entries) {
        if (!excludeId.empty() && entry.id == excludeId) continue;
        if (st.hasLevel && !st.level.levelId.empty() && st.level.levelId != "0" &&
            !entry.levelId.empty() && entry.levelId != st.level.levelId) {
            continue;
        }
        if (st.hasLevel && (st.level.levelId.empty() || st.level.levelId == "0") &&
            !entry.levelName.empty() && entry.levelName != st.level.name) {
            continue;
        }
        if (!best || entry.modifiedAt > best->modifiedAt) best = &entry;
    }
    if (!best && st.hasLevel) {
        for (const auto& entry : entries) {
            if (!excludeId.empty() && entry.id == excludeId) continue;
            const bool sameName = !entry.levelName.empty() && entry.levelName == st.level.name;
            const bool sameId = !entry.levelId.empty() && entry.levelId == st.level.levelId;
            if (!sameName && !sameId) continue;
            if (!best || entry.modifiedAt > best->modifiedAt) best = &entry;
        }
    }
    if (best) {
        std::string error;
        auto replay = library().load(best->id, &error);
        if (replay) return replay;
    }
    // Fall back to the untouched source of the working copy (for example the
    // original recording after Macro Studio edits made no second replay exist).
    if (st.baseReplay && st.baseReplay->events != current.events) {
        return *st.baseReplay;
    }
    return std::nullopt;
}

std::vector<std::uint32_t> collectPressTicks(const Replay& replay) {
    std::vector<std::uint32_t> ticks;
    ticks.reserve(replay.events.size() / 2 + 1);
    for (const auto& event : replay.events) {
        if (event.down) ticks.push_back(event.tick);
    }
    std::sort(ticks.begin(), ticks.end());
    ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    return ticks;
}

std::vector<std::uint32_t> collectReleaseTicks(const Replay& replay) {
    std::vector<std::uint32_t> ticks;
    for (const auto& event : replay.events) {
        if (!event.down) ticks.push_back(event.tick);
    }
    std::sort(ticks.begin(), ticks.end());
    ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    return ticks;
}

bool saveWorkingReplay(const std::string& baseOverride) {
    auto& st = state();
    std::optional<Replay> working = workingReplay();
    if (!working) {
        status("Nothing to save: no replay loaded or recorded");
        return false;
    }
    Replay replay = *working;
    auto& meta = replay.metadata;
    meta.modifiedAt = nowMs();
    if (meta.createdAt == 0) meta.createdAt = meta.modifiedAt;
    if (st.hasLevel) {
        if (meta.levelId.empty() || meta.levelId == "0") meta.levelId = st.level.levelId;
        if (meta.levelName.empty() || meta.levelName == "Unknown") meta.levelName = st.level.name;
        if (meta.levelFingerprint.empty()) meta.levelFingerprint = st.level.fingerprint;
    }
    meta.durationTicks = std::max(meta.durationTicks, replayDuration(replay));
    bool hasCorrectedOrigin = false;
    for (const auto& event : replay.events) {
        if (event.origin == static_cast<std::uint8_t>(ReplayOrigin::Corrected)) {
            hasCorrectedOrigin = true;
            break;
        }
    }
    if (st.hasCorrected || hasCorrectedOrigin) meta.assisted = true;
    if (meta.assisted) meta.tags.push_back("assisted");

    std::string base = baseOverride;
    if (base.empty()) {
        if (!st.editorId.empty()) {
            base = st.editorId;
            if (st.hasCorrected) base += "-corrected";
            else if (st.editorEdited) base += "-edit";
        } else if (!st.recordingBase.empty()) {
            base = st.recordingBase;
        } else if (!replay.metadata.levelId.empty() && replay.metadata.levelId != "0") {
            base = "level-" + replay.metadata.levelId + "-replay";
        } else {
            base = "replay";
        }
    }
    std::string id;
    auto saved = library().saveNew(replay, sanitizeBase(base), &id);
    if (!saved) {
        status("Save failed: " + saved.message);
        return false;
    }
    st.editorId = id;
    st.lastRecorded = replay;
    st.hasCorrected = false;
    st.editorEdited = false;
    status("Replay saved: " + id + " (" + std::to_string(replay.events.size()) + " events)");
    return true;
}

void replaceEditorWith(const Replay& replay, bool markCorrected) {
    auto& st = state();
    st.editor.emplace(replay);
    st.editorEdited = false;
    if (markCorrected) st.hasCorrected = true;
}

// ---------------------------------------------------------------------------
// Macro Studio actions
// ---------------------------------------------------------------------------

bool requireEditorForAction(std::string* error) {
    if (ensureEditor(error)) return true;
    status("Macro Studio: " + (error && !error->empty() ? *error : std::string("no replay loaded")));
    return false;
}

void actionMacroInsertClick() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t tick = playheadTick();
    const int hold = clampInt(iSetting("macro.insert-click", "default-hold", 1), 1, 480);
    std::uint8_t player = sSetting("macro.insert-click", "default-player", "Player 1") == "Player 2" ? 2 : 1;
    const std::string buttonText = sSetting("macro.insert-click", "default-button", "Jump");
    std::uint8_t button = 0;
    if (buttonText == "Left") button = 1;
    else if (buttonText == "Right") button = 2;
    else if (buttonText == "Down") button = 3;
    ReplayEvent press{tick, player, button, true, 0};
    ReplayEvent release{tick + static_cast<std::uint32_t>(hold), player, button, false, 0};
    auto added = editor.addEvent(press);
    if (!added) {
        status("Insert failed: " + added.message);
        return;
    }
    auto addedRelease = editor.addEvent(release);
    if (!addedRelease) {
        editor.undo();
        status("Insert failed: " + addedRelease.message);
        return;
    }
    state().editorEdited = true;
    editor.setSelection({});
    status("Macro: inserted " + buttonName(button) + " P" + std::to_string(player) + " at tick " +
           std::to_string(tick) + " (hold " + std::to_string(hold) + ")");
}

void actionMacroDeleteClick() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto selection = selectionOrNearest(editor, playheadTick(), false, false);
    if (selection.empty()) {
        status("Delete: no events in timeline");
        return;
    }
    editor.setSelection(selection);
    const std::size_t count = selection.size();
    auto result = editor.removeSelected();
    if (!result) {
        status("Delete failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: deleted " + std::to_string(count) + " event(s)");
}

void actionMacroMoveClick() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto selection = selectionOrNearest(editor, playheadTick(), false, false);
    if (selection.empty()) {
        status("Move: no events in timeline");
        return;
    }
    editor.setSelection(selection);
    const auto& events = editor.events();
    std::uint32_t earliest = std::numeric_limits<std::uint32_t>::max();
    for (std::size_t index : selection) {
        if (index < events.size()) earliest = std::min(earliest, events[index].tick);
    }
    if (earliest == std::numeric_limits<std::uint32_t>::max()) return;
    std::uint32_t target = playheadTick();
    if (bSetting("macro.move-click", "snap-to-grid", true)) {
        const int grid = clampInt(iSetting("macro.move-click", "grid-step", 1), 1, 240);
        target = (target / static_cast<std::uint32_t>(grid)) * static_cast<std::uint32_t>(grid);
    }
    const std::int64_t delta = static_cast<std::int64_t>(target) - static_cast<std::int64_t>(earliest);
    if (delta == 0) {
        status("Move: selection already at tick " + std::to_string(target));
        return;
    }
    auto result = editor.moveSelected(delta);
    if (!result) {
        status("Move failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: moved " + std::to_string(selection.size()) + " event(s) to tick " +
           std::to_string(target));
}

void actionMacroAdjustHold() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto presses = pressSelectionOrNearest(editor, playheadTick());
    if (presses.empty()) {
        status("Adjust Hold: no press events");
        return;
    }
    editor.setSelection(presses);
    const int step = clampInt(iSetting("macro.adjust-hold", "drag-step", 1), 1, 60);
    const int minHold = clampInt(iSetting("macro.adjust-hold", "min-hold", 1), 1, 240);
    (void)minHold;
    auto result = editor.resizeSelectedHolds(step);
    if (!result) {
        status("Adjust Hold failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: extended " + std::to_string(presses.size()) + " hold(s) by +" +
           std::to_string(step) + " ticks");
}

void actionMacroAdjustRelease() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto selection = normalizedSelection(editor);
    std::optional<std::size_t> releaseIndex;
    for (std::size_t index : selection) {
        if (index < editor.events().size() && !editor.events()[index].down) {
            releaseIndex = index;
            break;
        }
    }
    if (!releaseIndex) releaseIndex = nearestIndex(editor.replay(), playheadTick(), false, true);
    if (!releaseIndex) {
        status("Adjust Release: no release events");
        return;
    }
    editor.setSelection({*releaseIndex});
    const bool clampDuration = bSetting("macro.adjust-release", "clamp-to-duration", true);
    const std::uint32_t releaseTick = editor.events()[*releaseIndex].tick;
    const std::uint32_t duration = std::max(editor.durationTicks(), releaseTick);
    if (clampDuration && releaseTick >= duration) {
        status("Adjust Release: at duration limit");
        return;
    }
    auto result = editor.moveEvent(*releaseIndex, 1);
    if (!result) {
        status("Adjust Release failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: release moved to tick " + std::to_string(releaseTick + 1));
}

void actionMacroExactTimestamp() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t target = clampTick(iSetting("macro.exact-timestamp", "tick", 0));
    const bool applySelection = bSetting("macro.exact-timestamp", "apply-to-selection", true);
    if (applySelection) {
        auto selection = selectionOrNearest(editor, playheadTick(), false, false);
        if (selection.empty()) {
            status("Exact Timestamp: no events");
            return;
        }
        if (bSetting("macro.exact-timestamp", "preserve-hold", true)) {
            selection = expandSelectionWithReleases(editor, selection);
        }
        editor.setSelection(selection);
        const auto& events = editor.events();
        std::uint32_t earliest = std::numeric_limits<std::uint32_t>::max();
        for (std::size_t index : selection) {
            if (index < events.size()) earliest = std::min(earliest, events[index].tick);
        }
        if (earliest == std::numeric_limits<std::uint32_t>::max()) return;
        const std::int64_t delta = static_cast<std::int64_t>(target) - static_cast<std::int64_t>(earliest);
        auto result = editor.moveSelected(delta);
        if (!result) {
            status("Exact Timestamp failed: " + result.message);
            return;
        }
        state().editorEdited = true;
        status("Macro: set " + std::to_string(selection.size()) + " event(s) to tick " +
               std::to_string(target));
        return;
    }
    const auto& events = editor.events();
    if (events.empty()) {
        status("Exact Timestamp: no events");
        return;
    }
    const std::int64_t delta = static_cast<std::int64_t>(target) - static_cast<std::int64_t>(events.front().tick);
    auto result = editor.shiftAll(delta);
    if (!result) {
        status("Exact Timestamp failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: timeline starts at tick " + std::to_string(target));
}

void actionMacroInsertTicks() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t at = bSetting("macro.insert-ticks", "insert-at-playhead", true) ? playheadTick() : 0;
    const int count = clampInt(iSetting("macro.insert-ticks", "count", 1), 1, 2400);
    auto result = editor.insertTicks(at, static_cast<std::uint32_t>(count));
    if (!result) {
        status("Insert Ticks failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: inserted " + std::to_string(count) + " ticks at tick " + std::to_string(at));
}

void actionMacroRemoveTicks() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t at = playheadTick();
    const int count = clampInt(iSetting("macro.remove-ticks", "count", 1), 1, 2400);
    auto result = editor.removeTicks(at, static_cast<std::uint32_t>(count));
    if (!result) {
        status("Remove Ticks failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: removed " + std::to_string(count) + " ticks at tick " + std::to_string(at));
}

void actionMacroShiftInputs() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const int offset = clampInt(iSetting("macro.shift-inputs", "offset", 1), -24000, 24000);
    if (offset == 0) {
        status("Shift Inputs: offset is 0");
        return;
    }
    auto selection = normalizedSelection(editor);
    OperationResult result;
    if (bSetting("macro.shift-inputs", "selected-only", false) && !selection.empty()) {
        editor.setSelection(selection);
        result = editor.moveSelected(offset);
    } else {
        result = editor.shiftAll(offset);
    }
    if (!result) {
        status("Shift Inputs failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: shifted inputs by " + std::to_string(offset) + " ticks");
}

void actionMacroCopy() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto selection = selectionOrNearest(editor, playheadTick(), false, false);
    if (selection.empty()) {
        status("Copy: no events");
        return;
    }
    editor.setSelection(selection);
    auto result = editor.copySelected();
    if (!result) {
        status("Copy failed: " + result.message);
        return;
    }
    status("Copied " + std::to_string(selection.size()) + " event(s)");
}

void actionMacroCut() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto selection = selectionOrNearest(editor, playheadTick(), false, false);
    if (selection.empty()) {
        status("Cut: no events");
        return;
    }
    editor.setSelection(selection);
    auto result = editor.cutSelected();
    if (!result) {
        status("Cut failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Cut " + std::to_string(selection.size()) + " event(s)");
}

void actionMacroPaste() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t tick = playheadTick();
    auto result = editor.pasteAt(tick);
    if (!result) {
        status("Paste failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Pasted events at tick " + std::to_string(tick));
}

void actionMacroDuplicate() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto selection = selectionOrNearest(editor, playheadTick(), false, false);
    if (selection.empty()) {
        status("Duplicate: no events");
        return;
    }
    editor.setSelection(selection);
    const int offset = clampInt(iSetting("macro.duplicate", "offset", 12), -24000, 24000);
    auto result = editor.duplicateSelected(offset);
    if (!result) {
        status("Duplicate failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Duplicated " + std::to_string(selection.size()) + " event(s) (+" +
           std::to_string(offset) + " ticks)");
}

void actionMacroUndo() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    if (!editor.undo()) {
        status("Undo: nothing to undo");
        return;
    }
    state().editorEdited = true;
    status("Macro: undo (" + std::to_string(editor.undoDepth()) + " left)");
}

void actionMacroRedo() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    if (!editor.redo()) {
        status("Redo: nothing to redo");
        return;
    }
    state().editorEdited = true;
    status("Macro: redo (" + std::to_string(editor.undoDepth()) + " in stack)");
}

void actionMacroMerge() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const Replay current = editor.replay();
    auto other = findReferenceReplay(current, state().editorId);
    if (!other) {
        status("Merge: no second replay available for this level");
        return;
    }
    const std::string policy = sSetting("macro.merge", "overlap-policy", "Offset");
    std::uint32_t offset = 0;
    if (policy == "Append") {
        offset = replayDuration(current) + 1;
    } else if (policy == "Overlay") {
        offset = 0;
    } else {
        offset = clampTick(iSetting("macro.merge", "offset", 0));
    }
    if (policy == "Error" && offset <= replayDuration(current) && !other->events.empty()) {
        status("Merge blocked: replay overlaps at offset " + std::to_string(offset));
        return;
    }
    auto result = editor.merge(*other, offset);
    if (!result) {
        status("Merge failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: merged " + std::to_string(other->events.size()) + " event(s) at offset " +
           std::to_string(offset));
}

void actionMacroSplit() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t tick = bSetting("macro.split", "split-at-playhead", true)
        ? playheadTick()
        : clampTick(iSetting("macro.split", "split-tick", 0));
    auto parts = editor.split(tick);
    if (!parts) {
        status("Split failed: split point must be inside the timeline");
        return;
    }
    Replay left = std::move(parts->first);
    Replay right = std::move(parts->second);
    const bool keepBoth = bSetting("macro.split", "keep-both-in-library", false);
    const std::string base = state().editorId.empty() ? std::string("replay") : state().editorId;
    state().editor.emplace(left);
    state().editorEdited = false;
    state().hasCorrected = false;
    if (keepBoth) {
        std::string leftId;
        std::string rightId;
        auto leftResult = library().saveNew(left, sanitizeBase(base + "-left"), &leftId);
        auto rightResult = library().saveNew(right, sanitizeBase(base + "-right"), &rightId);
        if (leftResult) state().editorId = leftId;
        if (!leftResult || !rightResult) {
            status("Split saved left; right failed: " + (!leftResult ? leftResult.message : rightResult.message));
            return;
        }
        status("Macro: split at tick " + std::to_string(tick) + " -> " + leftId + ", " + rightId);
        return;
    }
    status("Macro: split at tick " + std::to_string(tick) + " (left " +
           std::to_string(left.events.size()) + ", right " + std::to_string(right.events.size()) + ")");
}

void actionMacroTrim() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const std::uint32_t start = clampTick(iSetting("macro.trim", "start-tick", 0));
    std::uint32_t end = clampTick(iSetting("macro.trim", "end-tick", 0));
    const std::uint32_t duration = std::max(editor.durationTicks(), replayDuration(editor.replay()));
    if (end == 0 || end <= start) end = std::max(duration, start + 1);
    auto result = editor.trim(start, end);
    if (!result) {
        status("Trim failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: trimmed to [" + std::to_string(start) + ", " + std::to_string(end) + "] ticks");
}

void actionMacroSwapPlayers() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    auto result = editor.swapPlayers();
    if (!result) {
        status("Swap Players failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: swapped player 1 <-> player 2");
}

void actionMacroInputSnapping() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const Replay current = editor.replay();
    auto reference = findReferenceReplay(current, state().editorId);
    if (!reference) {
        status("Input Snapping: no reference replay available");
        return;
    }
    std::vector<std::uint32_t> ticks;
    if (bSetting("macro.input-snapping", "snap-presses", true)) {
        auto presses = collectPressTicks(*reference);
        ticks.insert(ticks.end(), presses.begin(), presses.end());
    }
    if (bSetting("macro.input-snapping", "snap-releases", false)) {
        auto releases = collectReleaseTicks(*reference);
        ticks.insert(ticks.end(), releases.begin(), releases.end());
    }
    std::sort(ticks.begin(), ticks.end());
    ticks.erase(std::unique(ticks.begin(), ticks.end()), ticks.end());
    if (ticks.empty()) {
        status("Input Snapping: reference has no matching ticks");
        return;
    }
    auto selection = normalizedSelection(editor);
    std::vector<std::size_t> presses;
    for (std::size_t index : selection) {
        if (index < editor.events().size() && editor.events()[index].down) presses.push_back(index);
    }
    if (presses.empty()) {
        for (std::size_t i = 0; i < editor.events().size(); ++i) {
            if (editor.events()[i].down) presses.push_back(i);
        }
    }
    if (presses.empty()) {
        status("Input Snapping: no presses to snap");
        return;
    }
    editor.setSelection(presses);
    const int tolerance = clampInt(iSetting("macro.input-snapping", "tolerance", 5), 0, 30);
    auto result = editor.snapSelectedToReference(ticks, static_cast<std::uint32_t>(tolerance));
    if (!result) {
        status("Input Snapping failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Macro: snapped " + std::to_string(presses.size()) + " press(es) within " +
           std::to_string(tolerance) + " ticks");
}

void actionMacroValidation() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    const auto& replay = state().editor->replay();
    auto valid = ReplayCodec::validate(replay);
    if (!valid) {
        status("Validation failed: " + valid.message);
        return;
    }
    status("Validation OK: " + std::to_string(replay.events.size()) + " events, " +
           std::to_string(replayDuration(replay)) + " ticks");
}

void actionMacroSectionSimulation() {
    auto& st = state();
    auto replay = workingReplay();
    if (!replay) {
        status("Section Simulation: no replay loaded");
        return;
    }
    PlayLayer* layer = PlayLayer::get();
    if (!layer || !st.attemptActive) {
        status("Section Simulation: enter a level first");
        return;
    }
    const std::uint32_t start = clampTick(iSetting("macro.section-simulation", "start-tick", 0));
    std::uint32_t end = clampTick(iSetting("macro.section-simulation", "end-tick", 0));
    const std::uint32_t duration = replayDuration(*replay);
    if (duration > 0 && start > duration) {
        status("Section Simulation: start is past replay end");
        return;
    }
    if (end > 0 && end <= start) end = std::min(duration > 0 ? duration : start + 1, start + 1);
    st.sectionOverrideStart = start;
    st.sectionOverrideEnd = end;
    st.hasSectionOverride = true;
    st.resumeReplay = *replay;
    st.resumeId = st.editorId;
    st.resumeIsLoop = false;
    st.loopsDone = 0;
    stopPlayback(layer, false);
    layer->resetLevelFromStart();
    status("Section Simulation: [" + std::to_string(start) + ", " +
           std::to_string(end == 0 ? duration : end) + "] ticks");
}

// ---------------------------------------------------------------------------
// Frame Correction
// ---------------------------------------------------------------------------

CorrectionMode parseCorrectionMode(const std::string& text) {
    if (text == "Analysis") return CorrectionMode::Analysis;
    if (text == "Practice Demonstration") return CorrectionMode::PracticeDemonstration;
    if (text == "Manual Snap") return CorrectionMode::ManualSnap;
    return CorrectionMode::ReplayCorrection;
}

CorrectionSettings buildCorrectionSettings() {
    CorrectionSettings s;
    s.mode = parseCorrectionMode(sSetting("correction.frame-correction", "mode", "Replay Correction"));
    const int early = clampInt(iSetting("correction.frame-correction", "early-tolerance", 5), 1, 30);
    const int late = clampInt(iSetting("correction.frame-correction", "late-tolerance", 5), 1, 30);
    // The core engine carries one tolerance per press/release; use the wider of
    // the early/late windows so both sides are eligible, then normalize.
    const std::uint32_t tolerance = static_cast<std::uint32_t>(std::max(early, late));
    s.pressToleranceTicks = tolerance;
    s.releaseToleranceTicks = tolerance;
    s.correctionPercent = static_cast<std::uint8_t>(
        clampInt(iSetting("correction.frame-correction", "correction-strength", 100), 0, 100));
    s.correctPresses = bSetting("correction.frame-correction", "press-correction", true);
    s.correctReleases = bSetting("correction.frame-correction", "release-correction", true);
    s.preserveHoldDuration = bSetting("correction.frame-correction", "preserve-hold-duration", true);
    s.preserveSpacing = bSetting("correction.frame-correction", "preserve-spacing", true);

    if (enabled("correction.correction-tolerance")) {
        s.pressToleranceTicks = static_cast<std::uint32_t>(
            clampInt(iSetting("correction.correction-tolerance", "press-tolerance", 5), 1, 30));
        s.releaseToleranceTicks = static_cast<std::uint32_t>(
            clampInt(iSetting("correction.correction-tolerance", "release-tolerance", 5), 1, 30));
    }
    if (enabled("correction.correction-strength")) {
        s.correctionPercent = static_cast<std::uint8_t>(
            clampInt(iSetting("correction.correction-strength", "strength", 100), 0, 100));
    }
    if (enabled("correction.press-correction") &&
        !bSetting("correction.press-correction", "enabled", true)) {
        s.correctPresses = false;
    }
    if (enabled("correction.release-correction") &&
        !bSetting("correction.release-correction", "enabled", true)) {
        s.correctReleases = false;
    }
    if (enabled("correction.independent-hold-correction")) {
        s.preserveHoldDuration = bSetting("correction.independent-hold-correction", "preserve-hold", true);
    }
    if (enabled("correction.section-specific-correction") &&
        bSetting("correction.section-specific-correction", "enabled", false)) {
        s.sectionOnly = true;
        s.sectionStartTick = clampTick(iSetting("correction.section-specific-correction", "start-tick", 0));
        s.sectionEndTick = clampTick(iSetting("correction.section-specific-correction", "end-tick", 0));
    }
    if (enabled("correction.player-specific-correction") &&
        bSetting("correction.player-specific-correction", "enabled", true)) {
        const std::string scope = sSetting("correction.player-specific-correction", "player-scope", "Both");
        if (scope == "Player 1") s.playerScope = PlayerScope::P1;
        else if (scope == "Player 2") s.playerScope = PlayerScope::P2;
        else s.playerScope = PlayerScope::Both;
    }
    return CorrectionEngine::normalizeSettings(s);
}

ReferenceTiming makeReferenceTiming(const Replay& reference) {
    ReferenceTiming timing;
    bool includeReleases = true;
    std::size_t maxCount = 4096;
    if (enabled("correction.reference-matching")) {
        const std::string matchBy = sSetting("correction.reference-matching", "match-by", "Press Ticks");
        includeReleases = matchBy == "Press & Release" || matchBy == "Nearest Event";
        maxCount = static_cast<std::size_t>(
            clampInt(iSetting("correction.reference-matching", "max-reference-count", 4096), 1, 100000));
    }
    for (const auto& event : reference.events) {
        if (event.down) {
            if (timing.pressTicks.size() < maxCount) timing.pressTicks.push_back(event.tick);
        } else if (includeReleases) {
            if (timing.releaseTicks.size() < maxCount) timing.releaseTicks.push_back(event.tick);
        }
    }
    std::sort(timing.pressTicks.begin(), timing.pressTicks.end());
    std::sort(timing.releaseTicks.begin(), timing.releaseTicks.end());
    timing.pressTicks.erase(std::unique(timing.pressTicks.begin(), timing.pressTicks.end()),
                            timing.pressTicks.end());
    timing.releaseTicks.erase(std::unique(timing.releaseTicks.begin(), timing.releaseTicks.end()),
                              timing.releaseTicks.end());
    return timing;
}

std::vector<std::size_t> selectedPressIndicesForComparisons(const Replay& replay,
                                                            const std::vector<TimingComparison>& comparisons,
                                                            bool wantEarly) {
    constexpr std::uint64_t kNoIndex = std::numeric_limits<std::uint64_t>::max();
    auto keyFor = [](std::uint32_t tick, std::uint8_t player, std::uint8_t button, bool down) {
        return (static_cast<std::uint64_t>(tick) << 16) |
               (static_cast<std::uint64_t>(player) << 9) |
               (static_cast<std::uint64_t>(button) << 1) |
               (down ? 1ull : 0ull);
    };
    std::unordered_map<std::uint64_t, std::size_t> indexByKey;
    for (std::size_t i = 0; i < replay.events.size(); ++i) {
        const auto& e = replay.events[i];
        indexByKey[keyFor(e.tick, e.player, e.button, e.down)] = i;
    }
    std::vector<std::size_t> indices;
    for (const auto& comparison : comparisons) {
        if (comparison.isRelease || !comparison.matched) continue;
        if (!comparison.selectedByPercent) continue;
        if (comparison.correctedTick == comparison.recordedTick) continue;
        if (wantEarly && !comparison.early) continue;
        if (!wantEarly && !comparison.late) continue;
        const auto key = keyFor(comparison.recordedTick, comparison.player, comparison.button, true);
        auto found = indexByKey.find(key);
        if (found != indexByKey.end() && found->second != kNoIndex) indices.push_back(found->second);
    }
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    return indices;
}

int countCorrectedOrigins(const Replay& replay) {
    int count = 0;
    for (const auto& event : replay.events) {
        if (event.origin == static_cast<std::uint8_t>(ReplayOrigin::Corrected)) ++count;
    }
    return count;
}

void runFrameCorrection() {
    auto& st = state();
    std::string error;
    if (!requireEditorForAction(&error)) return;
    const Replay current = st.editor->replay();
    auto reference = findReferenceReplay(current, st.editorId);
    if (!reference) {
        status("Frame Correction: no reference replay found for this level");
        return;
    }
    CorrectionSettings settings = buildCorrectionSettings();
    const ReferenceTiming timing = makeReferenceTiming(*reference);
    auto comparisons = CorrectionEngine::analyze(current, timing, settings);
    st.lastComparisons = comparisons;
    std::size_t matched = 0;
    std::size_t early = 0;
    std::size_t late = 0;
    std::size_t eligible = 0;
    for (const auto& comparison : comparisons) {
        if (!comparison.matched) continue;
        ++matched;
        if (comparison.early) ++early;
        if (comparison.late) ++late;
        if (comparison.selectedByPercent && comparison.correctedTick != comparison.recordedTick) ++eligible;
    }
    if (settings.mode == CorrectionMode::Analysis) {
        status("Frame Correction analysis: " + std::to_string(matched) + "/" +
               std::to_string(comparisons.size()) + " matched (" + std::to_string(early) + " early, " +
               std::to_string(late) + " late), " + std::to_string(eligible) + " in strength");
        return;
    }
    if (settings.mode == CorrectionMode::ManualSnap) {
        status("Frame Correction: Manual Snap mode (use Replay Input Snapping)");
        return;
    }
    Replay corrected = CorrectionEngine::generateCorrected(current, timing, settings);
    if (corrected.events == current.events) {
        st.lastCorrectedCount = 0;
        status("Frame Correction: nothing moved (" + std::to_string(matched) + " matched)");
        return;
    }
    st.correctedReplay = corrected;
    st.hasCorrected = true;
    st.lastCorrectedCount = std::max(0, countCorrectedOrigins(corrected) - countCorrectedOrigins(current));
    replaceEditorWith(corrected, true);
    status("Frame Correction: moved " + std::to_string(st.lastCorrectedCount) + " event(s), " +
           std::to_string(matched) + " matched" +
           (settings.mode == CorrectionMode::PracticeDemonstration ? " (practice demo copy)" : ""));
}

void actionCorrectionReferenceMatching() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    const Replay current = state().editor->replay();
    auto reference = findReferenceReplay(current, state().editorId);
    if (!reference) {
        status("Reference Matching: no reference replay found");
        return;
    }
    CorrectionSettings settings = buildCorrectionSettings();
    const ReferenceTiming timing = makeReferenceTiming(*reference);
    auto comparisons = CorrectionEngine::analyze(current, timing, settings);
    std::size_t matched = 0;
    for (const auto& comparison : comparisons) {
        if (comparison.matched) ++matched;
    }
    state().lastComparisons = std::move(comparisons);
    status("Reference Matching: " + std::to_string(matched) + " matched against " +
           std::to_string(timing.pressTicks.size()) + " reference tick(s)");
}

void actionCorrectionAutomaticAlignment() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const Replay current = editor.replay();
    auto reference = findReferenceReplay(current, state().editorId);
    if (!reference) {
        status("Auto Alignment: no reference replay found");
        return;
    }
    const auto recorded = collectPressTicks(current);
    const auto referenceTicks = collectPressTicks(*reference);
    if (recorded.empty() || referenceTicks.empty()) {
        status("Auto Alignment: need presses in both replays");
        return;
    }
    const int window = clampInt(iSetting("correction.automatic-replay-alignment", "search-window", 30), 1, 240);
    std::unordered_map<int, int> votes;
    for (std::uint32_t r : recorded) {
        for (std::uint32_t ref : referenceTicks) {
            const std::int64_t diff = static_cast<std::int64_t>(ref) - static_cast<std::int64_t>(r);
            if (diff < -window || diff > window) continue;
            ++votes[static_cast<int>(diff)];
        }
    }
    if (votes.empty()) {
        status("Auto Alignment: no offset within +/- " + std::to_string(window) + " ticks");
        return;
    }
    int bestOffset = 0;
    int bestCount = -1;
    for (const auto& [offset, count] : votes) {
        if (count > bestCount || (count == bestCount && std::abs(offset) < std::abs(bestOffset)) ||
            (count == bestCount && std::abs(offset) == std::abs(bestOffset) && offset < bestOffset)) {
            bestOffset = offset;
            bestCount = count;
        }
    }
    if (bestOffset == 0) {
        status("Auto Alignment: already aligned (" + std::to_string(bestCount) + " votes)");
        return;
    }
    auto result = editor.shiftAll(bestOffset);
    if (!result) {
        status("Auto Alignment failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Auto Alignment: shifted by " + std::to_string(bestOffset) + " ticks (" +
           std::to_string(bestCount) + " votes)");
}

void actionCorrectionManualAlignment() {
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *state().editor;
    const int offset = clampInt(iSetting("correction.manual-alignment", "offset", 0), -24000, 24000);
    if (offset == 0) {
        status("Manual Alignment: offset is 0");
        return;
    }
    auto selection = normalizedSelection(editor);
    OperationResult result;
    if (bSetting("correction.manual-alignment", "apply-to-selection", true) && !selection.empty()) {
        editor.setSelection(selection);
        result = editor.moveSelected(offset);
    } else {
        result = editor.shiftAll(offset);
    }
    if (!result) {
        status("Manual Alignment failed: " + result.message);
        return;
    }
    state().editorEdited = true;
    status("Manual Alignment: shifted by " + std::to_string(offset) + " ticks");
}

void actionCorrectionOneSided(bool earlyOnly) {
    auto& st = state();
    std::string error;
    if (!requireEditorForAction(&error)) return;
    const std::string moduleId = earlyOnly ? "correction.early-input-correction" : "correction.late-input-correction";
    const std::string tolKey = earlyOnly ? "early-tolerance" : "late-tolerance";
    if (!bSetting(moduleId, "fix-to-reference", true)) {
        status(std::string(earlyOnly ? "Early" : "Late") + " Correction: fix-to-reference is off");
        return;
    }
    const Replay current = st.editor->replay();
    auto reference = findReferenceReplay(current, st.editorId);
    if (!reference) {
        status("Correction: no reference replay found");
        return;
    }
    CorrectionSettings settings = buildCorrectionSettings();
    settings.pressToleranceTicks = static_cast<std::uint32_t>(
        clampInt(iSetting(moduleId, tolKey, 5), 1, 30));
    settings = CorrectionEngine::normalizeSettings(settings);
    const ReferenceTiming timing = makeReferenceTiming(*reference);
    auto comparisons = CorrectionEngine::analyze(current, timing, settings);
    st.lastComparisons = comparisons;
    auto indices = selectedPressIndicesForComparisons(current, comparisons, earlyOnly);
    if (indices.empty()) {
        status(std::string(earlyOnly ? "Early" : "Late") + " Correction: no eligible presses");
        return;
    }
    auto corrected = CorrectionEngine::snapSelected(current, timing.pressTicks,
                                                    settings.pressToleranceTicks, indices, &settings);
    if (!corrected || corrected->events == current.events) {
        status(std::string(earlyOnly ? "Early" : "Late") + " Correction: nothing moved");
        return;
    }
    replaceEditorWith(*corrected, true);
    st.correctedReplay = *corrected;
    st.lastCorrectedCount = static_cast<int>(indices.size());
    status(std::string(earlyOnly ? "Early" : "Late") + " Correction: moved " +
           std::to_string(indices.size()) + " press(es)");
}

void actionCorrectionReplayInputSnapping() {
    auto& st = state();
    std::string error;
    if (!requireEditorForAction(&error)) return;
    auto& editor = *st.editor;
    const Replay current = editor.replay();
    auto reference = findReferenceReplay(current, st.editorId);
    if (!reference) {
        status("Replay Input Snapping: no reference replay found");
        return;
    }
    CorrectionSettings settings = buildCorrectionSettings();
    settings.preserveHoldDuration = bSetting("correction.replay-input-snapping", "preserve-hold", true);
    settings.preserveSpacing = bSetting("correction.replay-input-snapping", "preserve-spacing", true);
    settings = CorrectionEngine::normalizeSettings(settings);
    const std::uint32_t tolerance = static_cast<std::uint32_t>(
        clampInt(iSetting("correction.replay-input-snapping", "tolerance", 5), 1, 30));
    std::vector<std::uint32_t> referenceTicks;
    if (bSetting("correction.replay-input-snapping", "snap-presses", true)) {
        referenceTicks = collectPressTicks(*reference);
    } else {
        status("Replay Input Snapping: press snapping is disabled");
        return;
    }
    if (referenceTicks.empty()) {
        status("Replay Input Snapping: reference has no matching ticks");
        return;
    }
    std::vector<std::size_t> indices;
    auto selection = normalizedSelection(editor);
    for (std::size_t index : selection) {
        if (index < current.events.size() && current.events[index].down) indices.push_back(index);
    }
    if (indices.empty()) {
        for (std::size_t i = 0; i < current.events.size(); ++i) {
            if (current.events[i].down) indices.push_back(i);
        }
    }
    if (indices.empty()) {
        status("Replay Input Snapping: no presses to snap");
        return;
    }
    auto snapped = CorrectionEngine::snapSelected(current, referenceTicks, tolerance, indices, &settings);
    if (!snapped || snapped->events == current.events) {
        status("Replay Input Snapping: nothing moved");
        return;
    }
    st.correctedReplay = *snapped;
    st.hasCorrected = true;
    replaceEditorWith(*snapped, true);
    status("Replay Input Snapping: snapped " + std::to_string(indices.size()) + " press(es) within " +
           std::to_string(tolerance) + " ticks");
}

void actionCorrectionComparison() {
    auto& st = state();
    if (!st.editor || !st.hasCorrected) {
        status("Comparison: no corrected replay loaded");
        return;
    }
    const Replay& corrected = st.editor->replay();
    int changed = countCorrectedOrigins(corrected);
    const Replay* original = st.baseReplay ? &*st.baseReplay : nullptr;
    std::string text = "Comparison: " + std::to_string(changed) + " corrected event(s)";
    if (original) {
        text += ", original " + std::to_string(original->events.size()) + " events";
    }
    status(text);
}

// ---------------------------------------------------------------------------
// Replay transport and library actions
// ---------------------------------------------------------------------------

void actionReplayPause() {
    auto& st = state();
    if (!st.playbackActive) {
        status("Pause: no playback active");
        return;
    }
    st.playbackPaused = true;
    st.pauseFreezesClock = bSetting("replay.pause", "freeze-simulation", true);
    status("Playback paused at tick " +
           std::to_string(static_cast<std::uint32_t>(std::llround(std::max(0.0, st.playbackClock) * kTickHz))));
}

void actionReplayResume() {
    auto& st = state();
    if (!st.playbackActive) {
        status("Resume: no playback active");
        return;
    }
    PlayLayer* layer = PlayLayer::get();
    const std::string mode = sSetting("replay.resume", "resume-mode", "Exact Tick");
    if (mode == "Start") {
        if (layer && st.playback.loaded()) {
            releasePlaybackHeld(layer);
            st.playback.reset();
            std::vector<ReplayEvent> initial;
            if (st.playbackStartTick == 0) {
                initial = st.playback.advanceTo(0);
            } else {
                st.playback.seek(st.playbackStartTick - 1);
                initial = st.playback.advanceTo(st.playbackStartTick);
            }
            for (const auto& event : initial) injectEvent(layer, event);
            st.playbackClock = static_cast<double>(st.playbackStartTick) / kTickHz;
        }
    }
    st.playbackPaused = false;
    status("Playback resumed");
}

void actionReplayStop() {
    auto& st = state();
    PlayLayer* layer = PlayLayer::get();
    const bool wasActive = st.playbackActive || st.playback.loaded();
    stopPlayback(layer, true);
    if (!wasActive) {
        status("Stop: no playback active");
        return;
    }
    if (bSetting("replay.stop", "return-to-start", false) && layer) {
        layer->resetLevelFromStart();
        status("Playback stopped, level restarted");
        return;
    }
    status("Playback stopped");
}

void actionReplayRestartPlayback() {
    auto& st = state();
    PlayLayer* layer = PlayLayer::get();
    if (!layer || !st.attemptActive) {
        status("Restart Playback: enter a level first");
        return;
    }
    std::optional<Replay> replay;
    std::string id;
    if (st.editor) {
        replay = st.editor->replay();
        id = st.editorId;
    } else if (st.recording) {
        replay = workingReplay();
    } else if (st.lastRecorded) {
        replay = *st.lastRecorded;
    } else {
        std::string err;
        if (st.hasLevel) replay = loadLatestForLevel(st.level.levelId, st.level.name, &id, &err);
        if (!replay) replay = loadSelectedOrLatest(&id, &err);
    }
    if (!replay) {
        status("Restart Playback: no replay available for this level");
        return;
    }
    stopPlayback(layer, false);
    st.resumeReplay = *replay;
    st.resumeId = id;
    st.resumeIsLoop = false;
    st.loopsDone = 0;
    if (bSetting("replay.restart-playback", "reset-attempt-state", true)) {
        layer->resetLevelFromStart();
        status("Playback restarting from tick 0");
        return;
    }
    if (startPlayback(layer, *replay, id, true, false)) {
        // started above the current attempt state per explicit setting
    }
}

void actionReplayFrameStep() {
    auto& st = state();
    if (!st.playbackActive || !st.playback.loaded()) {
        status("Frame Step: no playback active");
        return;
    }
    PlayLayer* layer = PlayLayer::get();
    const int step = clampInt(iSetting("replay.frame-step", "step-ticks", 1), 1, 240);
    const std::uint32_t current = static_cast<std::uint32_t>(
        std::llround(std::max(0.0, st.playbackClock) * kTickHz));
    std::uint32_t target = current + static_cast<std::uint32_t>(step);
    const std::uint32_t limit = effectiveEndLimit(*st.playback.replay());
    if (target > limit) target = limit;
    st.playbackPaused = true;
    auto fired = st.playback.advanceTo(target);
    for (const auto& event : fired) injectEvent(layer, event);
    st.playbackClock = static_cast<double>(target) / kTickHz;
    status("Frame Step: tick " + std::to_string(target) + " (+" + std::to_string(step) + ")");
}

void actionReplaySave() {
    saveWorkingReplay("");
}

void actionReplaySaveAs() {
    auto& st = state();
    std::string base;
    if (!st.editorId.empty()) base = st.editorId + "-copy";
    else if (!st.recordingBase.empty()) base = st.recordingBase + "-copy";
    else base = "replay-copy";
    saveWorkingReplay(base);
}

void actionReplayLoad() {
    auto& st = state();
    std::string id;
    std::string error;
    std::optional<Replay> replay;
    if (st.hasLevel) {
        replay = loadLatestForLevel(st.level.levelId, st.level.name, &id, &error);
    }
    if (!replay) replay = loadSelectedOrLatest(&id, &error);
    if (!replay) {
        status("Load: " + (error.empty() ? std::string("no replays in library") : error));
        return;
    }
    st.editor.emplace(*replay);
    st.editorId = id;
    st.editorName = replay->metadata.levelName;
    st.baseReplay = *replay;
    st.lastRecorded = *replay;
    st.editorEdited = false;
    st.hasCorrected = false;
    status("Replay loaded: " + id + " (" + std::to_string(replay->events.size()) + " events)");
}

void actionReplayDelete() {
    auto& st = state();
    std::string id = st.editorId;
    if (id.empty() || !library().contains(id)) {
        status("Delete: no saved replay selected (load or record one first)");
        return;
    }
    const auto sourcePath = library().pathFor(id);
    if (bSetting("replay.delete", "move-to-backup", true)) {
        std::error_code ec;
        const auto backupDir = PulseClient::get().dataDir() / "backups";
        std::filesystem::create_directories(backupDir, ec);
        if (!ec) {
            const auto backupPath = backupDir / (id + ".pulse");
            std::filesystem::copy_file(sourcePath, backupPath, std::filesystem::copy_options::overwrite_existing, ec);
        }
        if (ec) {
            status("Delete: backup failed: " + ec.message());
            return;
        }
    }
    auto removed = library().remove(id);
    if (!removed) {
        status("Delete failed: " + removed.message);
        return;
    }
    st.editorId.clear();
    status("Replay deleted: " + id +
           (bSetting("replay.delete", "move-to-backup", true) ? " (backup kept)" : ""));
}

void actionReplayDuplicate() {
    auto& st = state();
    if (st.editor && st.editor->dirty()) {
        std::string base = st.editorId.empty() ? std::string("replay-copy") : st.editorId + "-copy";
        saveWorkingReplay(base);
        return;
    }
    const std::string id = st.editorId;
    if (id.empty() || !library().contains(id)) {
        status("Duplicate: no saved replay selected");
        return;
    }
    std::string newId;
    auto result = library().duplicate(id, &newId);
    if (!result) {
        status("Duplicate failed: " + result.message);
        return;
    }
    st.editorId = newId;
    status("Duplicated replay: " + newId);
}

void actionReplayLibraryInfo() {
    const auto entries = library().list();
    const ReplayLibraryEntry* newest = nullptr;
    for (const auto& entry : entries) {
        if (!newest || entry.modifiedAt > newest->modifiedAt) newest = &entry;
    }
    std::string text = "Library: " + std::to_string(entries.size()) + " replay(s)";
    if (newest) text += ", newest: " + newest->id;
    status(text);
}

void actionReplaySearch() {
    auto& st = state();
    ReplaySearchQuery query;
    query.text = st.hasLevel ? st.level.name : std::string();
    auto entries = library().search(query);
    std::string text = "Search";
    if (!query.text.empty()) text += " '" + query.text + "'";
    text += ": " + std::to_string(entries.size()) + " match(es)";
    status(text);
}

void actionReplayInfoText(const std::string& kind) {
    auto working = workingReplay();
    if (!working) {
        status(kind + ": no replay loaded or recorded");
        return;
    }
    const auto& meta = working->metadata;
    const std::uint32_t duration = replayDuration(*working);
    if (kind == "Metadata") {
        status("Metadata: level=" + (meta.levelName.empty() ? std::string("unknown") : meta.levelName) +
               " id=" + (meta.levelId.empty() ? std::string("0") : meta.levelId) +
               " events=" + std::to_string(working->events.size()) +
               " duration=" + std::to_string(duration) + "t" +
               (meta.assisted ? " assisted" : " clean"));
    } else if (kind == "Duration") {
        status("Duration: " + std::to_string(duration) + " ticks (" +
               (std::to_string(duration / 240) + "." + std::to_string((duration % 240) * 1000 / 240)) + "s)");
    } else {
        status("Events: " + std::to_string(working->events.size()) + " (" +
               std::to_string(duration) + " ticks)");
    }
}

void actionReplayRecovery() {
    std::vector<std::string> ids;
    auto result = ReplayLibrary::recoverJournals(PulseClient::get().replayDir(), &ids);
    if (!result) {
        status("Recovery failed: " + result.message);
        return;
    }
    if (ids.empty()) {
        status("Recovery: no journals to recover");
        return;
    }
    state().editorId = ids.back();
    status("Recovered " + std::to_string(ids.size()) + " replay journal(s): " + ids.back());
}

bool readBoundedFile(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes, std::string* error) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kReplayMaxBytes) {
        if (error) *error = "file unreadable or exceeds 64 MiB";
        return false;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        if (error) *error = "could not open file";
        return false;
    }
    bytes.resize(static_cast<std::size_t>(size));
    if (size > 0) input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!input && size > 0) {
        if (error) *error = "could not read file";
        return false;
    }
    return true;
}

void actionReplayImport() {
    auto& st = state();
    std::error_code ec;
    const auto importsDir = PulseClient::get().dataDir() / "imports";
    std::filesystem::create_directories(importsDir, ec);
    if (ec) {
        status("Import: could not create " + importsDir.string());
        return;
    }
    std::size_t scanned = 0;
    for (const auto& entry : std::filesystem::directory_iterator(importsDir, ec)) {
        if (ec) break;
        if (++scanned > 256) break;
        if (!entry.is_regular_file()) continue;
        const auto path = entry.path();
        if (path.extension() != ".pulse") continue;
        const std::string fileName = path.filename().string();
        if (st.importedFiles.contains(fileName)) continue;
        st.importedFiles.insert(fileName);
        std::vector<std::uint8_t> bytes;
        std::string error;
        if (!readBoundedFile(path, bytes, &error)) {
            status("Import failed for " + fileName + ": " + error);
            return;
        }
        std::string id;
        auto imported = library().importReplay(bytes, path.stem().string(), &id);
        if (!imported) {
            status("Import failed: " + imported.message);
            return;
        }
        std::filesystem::rename(path, path.string() + ".imported", ec);
        st.editorId = id;
        status("Imported replay: " + id + " (" + std::to_string(bytes.size()) + " bytes)");
        return;
    }
    status("Import: drop a .pulse file into " + importsDir.string());
}

void actionReplayExport() {
    auto working = workingReplay();
    if (!working) {
        status("Export: no replay loaded or recorded");
        return;
    }
    std::string error;
    auto encoded = ReplayCodec::encode(*working, &error);
    if (!encoded) {
        status("Export failed: " + error);
        return;
    }
    std::error_code ec;
    const auto exportsDir = PulseClient::get().dataDir() / "exports";
    std::filesystem::create_directories(exportsDir, ec);
    if (ec) {
        status("Export: could not create " + exportsDir.string());
        return;
    }
    std::string base = state().editorId.empty() ? std::string("replay") : state().editorId;
    base = sanitizeBase(base);
    auto path = exportsDir / (base + ".pulse");
    if (std::filesystem::exists(path, ec)) {
        path = exportsDir / (base + "-" + std::to_string(nowMs()) + ".pulse");
    }
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        status("Export: could not write " + path.string());
        return;
    }
    output.write(reinterpret_cast<const char*>(encoded->data()),
                 static_cast<std::streamsize>(encoded->size()));
    if (!output) {
        status("Export failed while writing " + path.string());
        return;
    }
    status("Exported: " + path.string());
}

void actionReplayOpenFolder() {
    status("Replay folder: " + PulseClient::get().replayDir().string());
}

// ---------------------------------------------------------------------------
// Lifecycle, playback clock and action polling
// ---------------------------------------------------------------------------

std::string defaultRecordingBase(const char* suffix) {
    auto& st = state();
    const std::string levelId = st.hasLevel ? st.level.levelId : std::string("0");
    return "level-" + levelId + "-" + suffix;
}

void writeRecordingJournal() {
    auto& st = state();
    if (!st.recording) return;
    if (!enabled("replay.recovery")) return;
    if (!bSetting("replay.recovery", "crash-journal", true)) return;
    if (st.recorder.events().empty()) return;
    std::string error;
    auto snap = st.recorder.snapshot(&error);
    if (!snap) return;
    snap->metadata.durationTicks = std::max(snap->metadata.durationTicks, currentRecordTick());
    const auto dir = PulseClient::get().replayDir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return;
    const std::string base = st.recordingBase.empty() ? std::string("recording") : st.recordingBase;
    const auto path = dir / (sanitizeBase(base) + ".journal");
    auto written = ReplayLibrary::writeJournal(path, *snap);
    if (!written) return;
    st.journalPath = path;
    st.journalActive = true;
    st.journalEvents = snap->events.size();
}

void updateJournal(double step) {
    auto& st = state();
    if (!st.recording) return;
    st.journalTimer += step;
    const int interval = clampInt(iSetting("replay.recovery", "autosave-interval", 5), 1, 120);
    if (st.journalTimer < static_cast<double>(interval)) return;
    st.journalTimer = 0.0;
    writeRecordingJournal();
}

void disableRecordModule() {
    if (enabled("replay.record")) modules().setEnabled("replay.record", false);
}

void disablePlaybackModule() {
    if (enabled("replay.playback")) modules().setEnabled("replay.playback", false);
}

bool loopRequested() {
    auto& st = state();
    if (enabled("replay.section") && bSetting("replay.section", "loop-section", false)) return true;
    if (!enabled("replay.loop")) return false;
    const std::uint32_t count = static_cast<std::uint32_t>(
        clampInt(iSetting("replay.loop", "loop-count", 0), 0, 999));
    if (count == 0) return true;
    return st.loopsDone + 1 < count;
}

std::optional<Replay> replayForPlayback(std::string* outId, std::string* outError) {
    auto& st = state();
    if (st.editor) {
        if (outId) *outId = st.editorId;
        return st.editor->replay();
    }
    if (st.lastRecorded) {
        if (outId) *outId = st.editorId;
        return *st.lastRecorded;
    }
    if (st.hasLevel) {
        std::string id;
        std::string error;
        auto replay = loadLatestForLevel(st.level.levelId, st.level.name, &id, &error);
        if (replay) {
            if (outId) *outId = id;
            return replay;
        }
        if (outError && !error.empty()) *outError = error;
    }
    return loadSelectedOrLatest(outId, outError);
}

bool startPlaybackFromSelection(PlayLayer* layer, bool manual) {
    std::string id;
    std::string error;
    auto replay = replayForPlayback(&id, &error);
    if (!replay) {
        status("Playback: " + (error.empty() ? std::string("no replay available for this level") : error));
        disablePlaybackModule();
        return false;
    }
    return startPlayback(layer, *replay, id, manual, false);
}

void startAttemptRecording(PlayLayer* layer) {
    (void)layer;
    if (enabled("replay.playback")) return;
    if (enabled("replay.auto-record")) {
        startRecording(true, defaultRecordingBase("auto"));
        return;
    }
    if (enabled("replay.record")) {
        const std::string mode = sSetting("replay.record", "mode", "Attempt");
        if (mode == "Session") startRecording(false, defaultRecordingBase("session"));
        else if (mode == "Manual") startRecording(false, defaultRecordingBase("manual"));
        else startRecording(false, defaultRecordingBase("recording"));
    }
}

void onPlayLayerReset(PlayLayer* layer) {
    auto& st = state();
    if (!layer || !layer->m_level) {
        st.attemptActive = false;
        st.recordingLive = false;
        return;
    }
    const std::uint32_t previousAttemptTick = currentAttemptTick();
    st.layer = layer;
    st.level = infoFor(layer);
    st.hasLevel = true;
    st.attemptActive = true;
    st.attemptElapsed = 0.0;
    st.lastPlayheadTick = 0;

    if (st.pendingLoop) {
        st.pendingLoop = false;
        if (st.resumeReplay) {
            auto replay = *st.resumeReplay;
            const std::string id = st.resumeId;
            st.resumeReplay.reset();
            st.resumeId.clear();
            st.resumeIsLoop = false;
            if (startPlayback(layer, replay, id, true, true)) return;
        }
    }

    if (st.playbackActive || st.playback.loaded()) stopPlayback(layer, false);

    if (st.resumeReplay) {
        auto replay = *st.resumeReplay;
        const std::string id = st.resumeId;
        const bool wasLoop = st.resumeIsLoop;
        st.resumeReplay.reset();
        st.resumeId.clear();
        st.resumeIsLoop = false;
        if (!wasLoop && startPlayback(layer, replay, id, true, false)) return;
    }

    if (st.recording && !st.recordingLive) {
        // Toggled on outside an attempt (menu): drop the empty pre-level stub
        // so the real attempt below records with proper level metadata.
        finishRecording(false, false);
    }

    if (st.recording && !st.recordingAuto &&
        (st.recordingMode == "Session" || st.recordingMode == "Manual")) {
        // Session / Manual recordings keep rolling across attempts: release
        // anything still held, then shift the new attempt past captured ticks.
        const std::uint32_t releaseAt = std::max(st.lastRecordedTick,
                                                 st.sessionTickOffset + previousAttemptTick);
        releaseHeldInRecorder(releaseAt);
        st.sessionTickOffset = st.lastRecordedTick + 1;
        st.recordingLive = true;
    } else {
        if (st.recording) finishRecording(false, true);
        startAttemptRecording(layer);
        st.recordingLive = st.recording;
    }

    if (!st.playbackActive && !st.playback.loaded() && enabled("replay.playback")) {
        if (startPlaybackFromSelection(layer, true)) return;
    }
}

void onPlayLayerDestroy(PlayLayer* layer) {
    auto& st = state();
    if (st.layer != layer || !st.attemptActive) return;
    if (!st.recording || st.recordingAuto) {
        if (st.recording && st.recordingAuto) finishRecording(false, true);
        return;
    }
    if (st.recordingMode != "Attempt") return; // session / manual recordings span deaths
    const bool save = bSetting("replay.save", "auto-save-on-completion", true);
    finishRecording(false, save);
    disableRecordModule();
}

void onPlayLayerComplete(PlayLayer* layer) {
    auto& st = state();
    if (st.layer != layer || !st.attemptActive) return;
    if (!st.recording) return;
    const bool save = st.recordingAuto || bSetting("replay.save", "auto-save-on-completion", true);
    finishRecording(true, save);
    if (!st.recordingAuto) disableRecordModule();
}

void onPlayLayerExit(PlayLayer* layer) {
    auto& st = state();
    if (st.layer == layer) {
        if (st.recording) {
            const bool save = st.recordingAuto || bSetting("replay.save", "auto-save-on-completion", true);
            finishRecording(false, save);
            if (!st.recordingAuto) disableRecordModule();
        }
        if (st.playbackActive || st.playback.loaded()) stopPlayback(layer, true);
        st.attemptActive = false;
        st.recordingLive = false;
        st.layer = nullptr;
        st.pendingLoop = false;
        st.resumeReplay.reset();
        st.resumeId.clear();
        st.resumeIsLoop = false;
        st.hasSectionOverride = false;
    }
}

bool handlePlaybackEnd(PlayLayer* layer) {
    auto& st = state();
    if (!st.playback.loaded()) return false;
    if (loopRequested()) {
        releasePlaybackHeld(layer);
        Replay copy = *st.playback.replay();
        std::string id = st.playbackId;
        const std::uint32_t start = st.playbackStartTick;
        const std::uint32_t end = st.playbackEndTick;
        st.resumeReplay = std::move(copy);
        st.resumeId = std::move(id);
        st.resumeIsLoop = true;
        st.sectionOverrideStart = start;
        st.sectionOverrideEnd = end;
        st.hasSectionOverride = true;
        st.loopsDone += 1;
        st.pendingLoop = true;
        st.playback.unload();
        st.playbackActive = false;
        st.playbackPaused = false;
        st.playbackId.clear();
        layer->resetLevelFromStart();
        return true;
    }
    stopPlayback(layer, true);
    disablePlaybackModule();
    status("Playback finished");
    return false;
}

bool replayAdvanceTick(PlayLayer* layer, float dt) {
    auto& st = state();
    if (!st.attemptActive || st.layer != layer) return false;
    if (!(dt > 0.0f)) return false;
    if (st.playbackActive && st.playback.loaded() && st.playbackPaused && st.pauseFreezesClock) {
        // Paused playback with freeze-simulation: skip GJBaseGameLayer::update
        // entirely so physics, particles and the attempt clock stay put.
        markPlaybackAssistance();
        return true;
    }
    const double step = std::min(static_cast<double>(dt), 0.25);
    st.attemptElapsed += step;
    st.lastPlayheadTick = currentAttemptTick();
    updateJournal(step);

    if (!st.playbackActive || !st.playback.loaded() || st.playbackPaused) return false;
    const Replay* replay = st.playback.replay();
    if (!replay) return false;
    markPlaybackAssistance();
    const std::uint32_t limit = effectiveEndLimit(*replay);
    st.playbackClock += step * playbackSpeed();
    const double maxSeconds = static_cast<double>(limit) / kTickHz;
    if (st.playbackClock > maxSeconds) st.playbackClock = maxSeconds;
    const std::uint32_t target = clampTick(std::llround(st.playbackClock * kTickHz));
    auto fired = st.playback.advanceTo(target);
    for (const auto& event : fired) injectEvent(layer, event);
    if (target >= limit) return handlePlaybackEnd(layer);
    return false;
}

bool replayFilterButton(PlayLayer* layer, bool down, int gdButton, bool isPlayer1) {
    auto& st = state();
    if (gInjecting) return false;
    if (st.layer != layer || !st.attemptActive) return false;
    if (st.playbackActive) {
        const bool blockInput = !enabled("replay.playback") ||
                                bSetting("replay.playback", "block-input", true);
        if (blockInput) return true;
    }
    handleOriginalInput(down, gdButton, isPlayer1);
    return false;
}

const std::vector<std::string>& actionIds() {
    static const std::vector<std::string> ids = {
        "replay.pause", "replay.resume", "replay.stop", "replay.restart-playback",
        "replay.frame-step", "replay.metadata", "replay.duration", "replay.event-count",
        "replay.save", "replay.save-as", "replay.load", "replay.delete", "replay.duplicate",
        "replay.library", "replay.search", "replay.recovery", "replay.import",
        "replay.export", "replay.open-folder",
        "macro.insert-click", "macro.delete-click", "macro.move-click", "macro.adjust-hold",
        "macro.adjust-release", "macro.exact-timestamp", "macro.insert-ticks",
        "macro.remove-ticks", "macro.shift-inputs", "macro.copy", "macro.cut", "macro.paste",
        "macro.duplicate", "macro.undo", "macro.redo", "macro.merge", "macro.split",
        "macro.trim", "macro.swap-players", "macro.input-snapping",
        "macro.section-simulation", "macro.validation", "macro.original-comparison",
        "correction.frame-correction", "correction.reference-matching",
        "correction.automatic-replay-alignment", "correction.manual-alignment",
        "correction.early-input-correction", "correction.late-input-correction",
        "correction.replay-input-snapping", "correction.corrected-replay-comparison",
    };
    return ids;
}

void dispatchAction(const std::string& id) {
    if (id == "replay.pause") actionReplayPause();
    else if (id == "replay.resume") actionReplayResume();
    else if (id == "replay.stop") actionReplayStop();
    else if (id == "replay.restart-playback") actionReplayRestartPlayback();
    else if (id == "replay.frame-step") actionReplayFrameStep();
    else if (id == "replay.metadata") actionReplayInfoText("Metadata");
    else if (id == "replay.duration") actionReplayInfoText("Duration");
    else if (id == "replay.event-count") actionReplayInfoText("Events");
    else if (id == "replay.save") actionReplaySave();
    else if (id == "replay.save-as") actionReplaySaveAs();
    else if (id == "replay.load") actionReplayLoad();
    else if (id == "replay.delete") actionReplayDelete();
    else if (id == "replay.duplicate") actionReplayDuplicate();
    else if (id == "replay.library") actionReplayLibraryInfo();
    else if (id == "replay.search") actionReplaySearch();
    else if (id == "replay.recovery") actionReplayRecovery();
    else if (id == "replay.import") actionReplayImport();
    else if (id == "replay.export") actionReplayExport();
    else if (id == "replay.open-folder") actionReplayOpenFolder();
    else if (id == "macro.insert-click") actionMacroInsertClick();
    else if (id == "macro.delete-click") actionMacroDeleteClick();
    else if (id == "macro.move-click") actionMacroMoveClick();
    else if (id == "macro.adjust-hold") actionMacroAdjustHold();
    else if (id == "macro.adjust-release") actionMacroAdjustRelease();
    else if (id == "macro.exact-timestamp") actionMacroExactTimestamp();
    else if (id == "macro.insert-ticks") actionMacroInsertTicks();
    else if (id == "macro.remove-ticks") actionMacroRemoveTicks();
    else if (id == "macro.shift-inputs") actionMacroShiftInputs();
    else if (id == "macro.copy") actionMacroCopy();
    else if (id == "macro.cut") actionMacroCut();
    else if (id == "macro.paste") actionMacroPaste();
    else if (id == "macro.duplicate") actionMacroDuplicate();
    else if (id == "macro.undo") actionMacroUndo();
    else if (id == "macro.redo") actionMacroRedo();
    else if (id == "macro.merge") actionMacroMerge();
    else if (id == "macro.split") actionMacroSplit();
    else if (id == "macro.trim") actionMacroTrim();
    else if (id == "macro.swap-players") actionMacroSwapPlayers();
    else if (id == "macro.input-snapping") actionMacroInputSnapping();
    else if (id == "macro.section-simulation") actionMacroSectionSimulation();
    else if (id == "macro.validation") actionMacroValidation();
    else if (id == "macro.original-comparison") {
        auto& st = state();
        if (!requireEditorForAction(nullptr)) return;
        std::size_t changed = 0;
        std::size_t total = 0;
        if (st.baseReplay) {
            const auto& original = st.baseReplay->events;
            const auto& current = st.editor->events();
            total = std::max(original.size(), current.size());
            const std::size_t common = std::min(original.size(), current.size());
            for (std::size_t i = 0; i < common; ++i) {
                const auto& a = original[i];
                const auto& b = current[i];
                if (a.tick != b.tick || a.player != b.player || a.button != b.button ||
                    a.down != b.down || a.origin != b.origin) {
                    ++changed;
                }
            }
            changed += total - common;
            status("Original comparison: " + std::to_string(changed) + " of " +
                   std::to_string(total) + " event slot(s) differ");
        } else {
            status("Original comparison: " +
                   std::to_string(st.editor->original().events.size()) + " original, " +
                   std::to_string(st.editor->events().size()) + " current event(s)");
        }
    }
    else if (id == "correction.frame-correction") runFrameCorrection();
    else if (id == "correction.reference-matching") actionCorrectionReferenceMatching();
    else if (id == "correction.automatic-replay-alignment") actionCorrectionAutomaticAlignment();
    else if (id == "correction.manual-alignment") actionCorrectionManualAlignment();
    else if (id == "correction.early-input-correction") actionCorrectionOneSided(true);
    else if (id == "correction.late-input-correction") actionCorrectionOneSided(false);
    else if (id == "correction.replay-input-snapping") actionCorrectionReplayInputSnapping();
    else if (id == "correction.corrected-replay-comparison") actionCorrectionComparison();
}

void pollActions() {
    auto& st = state();
    if (!st.seeded) {
        for (const auto& id : actionIds()) st.prev[id] = enabled(id);
        st.prev["replay.record"] = enabled("replay.record");
        st.prev["replay.playback"] = enabled("replay.playback");
        st.prev["replay.auto-record"] = enabled("replay.auto-record");
        st.seeded = true;
    }

    if (!st.recoveryChecked) {
        st.recoveryChecked = true;
        if (enabled("replay.recovery") && bSetting("replay.recovery", "recover-on-start", true)) {
            std::vector<std::string> ids;
            auto recovered = ReplayLibrary::recoverJournals(PulseClient::get().replayDir(), &ids);
            if (recovered && !ids.empty()) {
                st.editorId = ids.back();
                status("Recovered " + std::to_string(ids.size()) + " replay journal(s)");
            }
        }
    }

    // replay.auto-record: on starts recording in an active attempt (or the
    // next one), off stops and saves any auto recording in progress.
    const bool autoOn = enabled("replay.auto-record");
    const bool prevAuto = st.prev["replay.auto-record"];
    if (autoOn != prevAuto) {
        if (autoOn) {
            if (st.attemptActive && st.layer && !st.playbackActive &&
                !enabled("replay.playback") && !st.recording) {
                startRecording(true, defaultRecordingBase("auto"));
                st.recordingLive = true;
                status("Auto-record started (tick " + std::to_string(currentRecordTick()) + ")");
            }
        } else if (st.recording && st.recordingAuto) {
            finishRecording(false, true);
        }
    }
    st.prev["replay.auto-record"] = autoOn;

    // replay.record: on starts a manual recording, off stops and saves it.
    bool rec = enabled("replay.record");
    const bool prevRec = st.prev["replay.record"];
    if (rec != prevRec) {
        if (rec) {
            if (!st.recording) {
                if (st.playbackActive) {
                    status("Record: stop playback first");
                    modules().setEnabled("replay.record", false);
                    st.prev["replay.record"] = false;
                    rec = false;
                } else {
                    startRecording(false, defaultRecordingBase("manual"));
                    st.recordingLive = st.attemptActive && st.layer && !enabled("replay.playback");
                    status("Recording started (tick " + std::to_string(currentRecordTick()) + ")");
                }
            }
        } else if (st.recording && !st.recordingAuto) {
            const bool save = bSetting("replay.save", "auto-save-on-completion", true);
            finishRecording(true, save);
        }
    }
    st.prev["replay.record"] = rec;

    // replay.playback: on starts playback (now or on the next attempt), off stops it.
    const bool playbackOn = enabled("replay.playback");
    const bool prevPlayback = st.prev["replay.playback"];
    if (playbackOn != prevPlayback) {
        if (playbackOn) {
            PlayLayer* layer = PlayLayer::get();
            if (layer && st.attemptActive && st.layer == layer) {
                startPlaybackFromSelection(layer, true);
            } else {
                status("Playback armed for next attempt");
            }
        } else if (st.playbackActive || st.pendingLoop) {
            st.pendingLoop = false;
            stopPlayback(PlayLayer::get(), true);
            status("Playback disabled");
        }
    }
    st.prev["replay.playback"] = playbackOn;

    // One-shot action modules: rising edge fires once, then auto-disables.
    for (const auto& id : actionIds()) {
        const bool on = enabled(id);
        const bool was = st.prev[id];
        if (on && !was) {
            dispatchAction(id);
            if (enabled(id)) modules().setEnabled(id, false);
            st.prev[id] = false;
        } else {
            st.prev[id] = on;
        }
    }
}

} // namespace

} // namespace pulse::runtime::replaydetail

using namespace pulse::runtime;
using namespace pulse::runtime::replaydetail;

class $modify(PulseReplayPlayLayer, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        onPlayLayerReset(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        onPlayLayerDestroy(this);
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        onPlayLayerComplete(this);
        PlayLayer::levelComplete();
    }

    void onExit() {
        onPlayLayerExit(this);
        PlayLayer::onExit();
    }
};

class $modify(PulseReplayGameLayer, GJBaseGameLayer) {
    void update(float dt) {
        PlayLayer* play = PlayLayer::get();
        if (play && static_cast<GJBaseGameLayer*>(play) == this) {
            if (replayAdvanceTick(play, dt)) return;
        }
        GJBaseGameLayer::update(dt);
    }

    void handleButton(bool down, int button, bool isPlayer1) {
        PlayLayer* play = PlayLayer::get();
        if (play && static_cast<GJBaseGameLayer*>(play) == this) {
            if (replayFilterButton(play, down, button, isPlayer1)) return;
        }
        GJBaseGameLayer::handleButton(down, button, isPlayer1);
    }
};

class $modify(PulseReplayDirector, cocos2d::CCDirector) {
    void drawScene() {
        pollActions();
        cocos2d::CCDirector::drawScene();
    }
};
