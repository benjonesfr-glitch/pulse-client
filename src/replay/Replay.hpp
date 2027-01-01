#pragma once

#include "core/Json.hpp"
#include "core/Types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

// ---------------------------------------------------------------------------
// Replay format constants. The on-disk format is versioned; see
// docs/developer/replay-format.md for the byte layout and validation rules.
// ---------------------------------------------------------------------------

inline constexpr std::uint16_t kReplayFileFormatVersion = 1;
inline constexpr std::array<std::uint8_t, 8> kReplayMagic = {'P', 'U', 'L', 'S', 'R', 'P', '1', '0'};
inline constexpr std::size_t kReplayMaxBytes = 64ull * 1024ull * 1024ull;
inline constexpr std::size_t kReplayMaxEvents = 5000000ull;
inline constexpr std::size_t kReplayMaxHeaderBytes = 1024ull * 1024ull;
inline constexpr std::size_t kReplayMaxTags = 64;
inline constexpr std::size_t kReplayMaxTagLength = 64;
inline constexpr std::size_t kReplayMaxTextLength = 4096;
inline constexpr std::uint8_t kReplayMinPlayer = 1;
inline constexpr std::uint8_t kReplayMaxPlayer = 2;

enum class ReplayButton : std::uint8_t {
    Jump = 0,
    Left = 1,
    Right = 2,
    Down = 3,
    Count = 4
};
inline constexpr std::uint8_t kReplayButtonCount = static_cast<std::uint8_t>(ReplayButton::Count);

enum class ReplayOrigin : std::uint8_t {
    Original = 0,
    Corrected = 1
};

// One input transition. Events are stored in strictly increasing key order:
// (tick, player, button, down) with release (down=false) sorting before press
// (down=true) at the same tick, so a same-tick tap is representable.
struct ReplayEvent {
    std::uint32_t tick = 0;
    std::uint8_t player = 1;   // 1 or 2
    std::uint8_t button = 0;   // < kReplayButtonCount
    bool down = false;
    std::uint8_t origin = 0;   // 0 = original recording, 1 = corrected

    bool operator==(const ReplayEvent& other) const = default;
    auto operator<=>(const ReplayEvent& other) const = default;
};

struct ReplayMetadata {
    std::uint16_t formatVersion = kReplayFormatVersion;
    std::string clientVersion = std::string(kClientVersion);
    std::string gameVersion = "2.2091";
    std::string levelId;
    std::string levelName;
    std::string creatorName;
    std::string levelFingerprint;
    std::uint32_t durationTicks = 0;
    std::int64_t createdAt = 0;
    std::int64_t modifiedAt = 0;
    std::string notes;
    std::vector<std::string> tags;
    bool assisted = false;
    bool practice = false;
    bool platformer = false;
    bool dual = false;
    bool manual = false;
    json::Value startState = json::Value::object();
    json::Value simulationSettings = json::Value::object();

    bool operator==(const ReplayMetadata& other) const = default;
};

struct Replay {
    ReplayMetadata metadata;
    std::vector<ReplayEvent> events;

    bool operator==(const Replay& other) const = default;
};

// Canonical comparator for replay events: tick, player, button, then release
// before press.
inline int compareReplayEvents(const ReplayEvent& a, const ReplayEvent& b) {
    if (a.tick != b.tick) return a.tick < b.tick ? -1 : 1;
    if (a.player != b.player) return a.player < b.player ? -1 : 1;
    if (a.button != b.button) return a.button < b.button ? -1 : 1;
    if (a.down != b.down) return a.down < b.down ? -1 : 1;
    return 0;
}

inline bool replayEventLess(const ReplayEvent& a, const ReplayEvent& b) {
    return compareReplayEvents(a, b) < 0;
}

inline bool isValidReplayPlayer(std::uint8_t player) {
    return player >= kReplayMinPlayer && player <= kReplayMaxPlayer;
}

inline bool isValidReplayButton(std::uint8_t button) {
    return button < kReplayButtonCount;
}

inline std::string_view replayButtonName(std::uint8_t button) {
    switch (button) {
        case static_cast<std::uint8_t>(ReplayButton::Jump): return "jump";
        case static_cast<std::uint8_t>(ReplayButton::Left): return "left";
        case static_cast<std::uint8_t>(ReplayButton::Right): return "right";
        case static_cast<std::uint8_t>(ReplayButton::Down): return "down";
        default: return "unknown";
    }
}

inline bool isValidReplayOrigin(std::uint8_t origin) {
    return origin <= static_cast<std::uint8_t>(ReplayOrigin::Corrected);
}

// Versioned binary codec.
//
// Layout (little-endian):
//   [0..8)    magic "PULSRP10"
//   [8..10)   format version (uint16)
//   [10..12)  reserved flags (uint16, must be 0)
//   [12..16)  header JSON length (uint32)
//   header    UTF-8 JSON object with metadata
//   events    count (uint32) followed by count * 8-byte records
//   trailer   FNV-1a 32 checksum over every preceding byte (uint32)
class ReplayCodec {
public:
    static std::optional<std::vector<std::uint8_t>> encode(const Replay& replay, std::string* error = nullptr);
    static std::optional<Replay> decode(std::span<const std::uint8_t> bytes, std::string* error = nullptr);
    static std::optional<Replay> decode(const std::vector<std::uint8_t>& bytes, std::string* error = nullptr);

    // Returns ok=false with a human-readable reason for the first violation.
    static OperationResult validate(const Replay& replay);

    static std::uint32_t checksum(std::span<const std::uint8_t> bytes);
    static json::Value metadataToJson(const ReplayMetadata& metadata);
    static std::optional<ReplayMetadata> metadataFromJson(const json::Value& value, std::string* error = nullptr);
};

// Collects events in chronological order and snapshots a validated Replay.
// Presses/releases must alternate per (player, button); a release without a
// matching press or a duplicate press is rejected.
class ReplayRecorder {
public:
    explicit ReplayRecorder(ReplayMetadata metadata = {}, std::size_t maxEvents = kReplayMaxEvents);

    OperationResult begin(ReplayMetadata metadata = {});
    void reset();

    OperationResult recordPress(std::uint32_t tick, std::uint8_t player = 1, std::uint8_t button = 0);
    OperationResult recordRelease(std::uint32_t tick, std::uint8_t player = 1, std::uint8_t button = 0);
    OperationResult record(const ReplayEvent& event);

    void setDurationTicks(std::uint32_t ticks);
    bool isHeld(std::uint8_t player, std::uint8_t button) const;
    std::size_t eventCount() const { return m_events.size(); }
    std::size_t maxEvents() const { return m_maxEvents; }
    bool full() const { return m_events.size() >= m_maxEvents; }
    const std::vector<ReplayEvent>& events() const { return m_events; }
    const ReplayMetadata& metadata() const { return m_metadata; }

    // Sorted copy of everything recorded so far. Never throws.
    std::optional<Replay> snapshot(std::string* error = nullptr) const;

private:
    ReplayMetadata m_metadata;
    std::vector<ReplayEvent> m_events;
    std::size_t m_maxEvents = kReplayMaxEvents;
    std::uint32_t m_lastTick = 0;
    bool m_hasEvents = false;
    std::array<std::array<bool, kReplayButtonCount>, 2> m_held{};

    OperationResult append(std::uint32_t tick, std::uint8_t player, std::uint8_t button, bool down, std::uint8_t origin);
};

// Deterministic replay player. Events become visible when the playback tick
// reaches their tick. advanceTo(tick) returns the events fired in
// (previousTick, tick]; seek(tick) rebuilds held state from scratch.
class ReplayPlayback {
public:
    OperationResult load(const Replay& replay);
    void unload();

    bool loaded() const { return m_replay.has_value(); }
    const Replay* replay() const { return m_replay ? &*m_replay : nullptr; }

    void reset();
    OperationResult seek(std::uint32_t tick);
    void restart() { (void)seek(0); }
    std::vector<ReplayEvent> advanceTo(std::uint32_t tick);

    std::uint32_t tick() const { return m_tick; }
    std::uint32_t durationTicks() const { return m_durationTicks; }
    bool isDown(std::uint8_t player, std::uint8_t button) const;
    std::size_t cursor() const { return m_cursor; }
    std::size_t eventCount() const { return m_replay ? m_replay->events.size() : 0; }
    bool finished() const { return m_cursor >= eventCount(); }

private:
    std::optional<Replay> m_replay;
    std::uint32_t m_durationTicks = 0;
    std::uint32_t m_tick = 0;
    std::size_t m_cursor = 0;
    std::array<std::array<bool, kReplayButtonCount>, 2> m_down{};

    void apply(const ReplayEvent& event);
};

struct ReplayLibraryEntry {
    std::string id;
    std::string fileName;
    std::string name;
    std::string levelId;
    std::string levelName;
    std::vector<std::string> tags;
    std::uint32_t durationTicks = 0;
    std::size_t eventCount = 0;
    std::int64_t modifiedAt = 0;
};

struct ReplaySearchQuery {
    std::string text;     // case-insensitive substring over name, levelName, levelId, tags, notes
    std::string tag;      // exact case-insensitive tag filter
    std::string levelId;  // exact level id filter
};

// File-backed replay store rooted at one directory. Each replay is one
// `<id>.pulse` file encoded by ReplayCodec. saveNew and importReplay never
// overwrite an existing file: collisions get a numeric suffix.
class ReplayLibrary {
public:
    explicit ReplayLibrary(std::filesystem::path directory);

    const std::filesystem::path& directory() const { return m_directory; }
    OperationResult ensureDirectory() const;
    std::filesystem::path pathFor(std::string_view id) const;

    // Saves as a new entry. `desiredBaseName` is sanitised; if the resulting id
    // exists, `-2`, `-3`, ... is appended until free. outId receives the id.
    OperationResult saveNew(const Replay& replay, const std::string& desiredBaseName = {}, std::string* outId = nullptr);

    // Explicitly replaces an existing entry. Fails if the id does not exist.
    OperationResult overwrite(std::string_view id, const Replay& replay);

    std::optional<Replay> load(std::string_view id, std::string* error = nullptr) const;
    bool contains(std::string_view id) const;

    std::vector<ReplayLibraryEntry> list() const;
    std::vector<ReplayLibraryEntry> search(const ReplaySearchQuery& query) const;

    OperationResult rename(std::string_view id, const std::string& newName);
    OperationResult duplicate(std::string_view id, std::string* outId = nullptr);
    OperationResult updateTags(std::string_view id, const std::vector<std::string>& tags);
    OperationResult updateNotes(std::string_view id, const std::string& notes);
    OperationResult remove(std::string_view id);

    std::optional<std::vector<std::uint8_t>> exportReplay(std::string_view id, std::string* error = nullptr) const;
    OperationResult importReplay(std::span<const std::uint8_t> bytes, const std::string& desiredBaseName = {}, std::string* outId = nullptr);

    // Journal helpers for crash recovery. A journal is a header ("PULSEJRN")
    // followed by a regular encoded replay. `recoverJournal` imports the
    // journal as a new library entry and removes the journal on success.
    static OperationResult writeJournal(const std::filesystem::path& journalPath, const Replay& replay);
    static std::optional<Replay> readJournal(const std::filesystem::path& journalPath, std::string* error = nullptr);
    static std::vector<std::filesystem::path> findJournals(const std::filesystem::path& directory);
    static OperationResult recoverJournals(const std::filesystem::path& directory, std::vector<std::string>* outIds = nullptr);
    static OperationResult clearJournal(const std::filesystem::path& journalPath);

    static bool isValidId(std::string_view id);
    static std::string sanitizeBaseName(std::string_view name);

private:
    std::filesystem::path m_directory;
};

} // namespace pulse
