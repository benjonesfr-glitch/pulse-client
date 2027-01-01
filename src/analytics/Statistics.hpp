#pragma once

#include "core/Json.hpp"
#include "core/Session.hpp"
#include "core/Types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pulse::analytics {

// Schema identifier stamped into every analytics JSON export.
inline constexpr std::string_view kAnalyticsSchema = "pulse.analytics.v1";

// GameMode values 0..Count-1 are indexed directly into per-mode aggregates.
inline constexpr std::size_t kGameModeCount = static_cast<std::size_t>(GameMode::Count);
inline constexpr std::size_t kBucketCount = 2;

// Death distribution: 20 fixed buckets of 5 percentage points. Bucket i covers
// [i * 5, (i + 1) * 5); a percent of exactly 100 (a completion, not a death)
// maps into the last bucket for completeness.
inline constexpr std::size_t kDeathBucketCount = 20;
inline constexpr double kDeathBucketWidthPercent = 5.0;

inline constexpr double kCompletePercent = 100.0;

// Timing offsets within +/- this many milliseconds count as on time.
inline constexpr double kTimingOnTimeToleranceMs = 20.0;
// Timing consistency score = clamp01(1 - stddevMs / kTimingConsistencyScaleMs).
// A standard deviation of 0 ms scores 1.0; 100 ms or more scores 0.0.
inline constexpr double kTimingConsistencyScaleMs = 100.0;

// Completion probability is withheld until this many filtered attempts exist.
inline constexpr std::size_t kCompletionMinSamples = 10;
inline constexpr double kDefaultConfidence = 0.95;

// Gaps between SessionTracker ticks longer than this are treated as idle time.
inline constexpr std::int64_t kSessionIdleGapMs = 120000;

inline constexpr double clamp01(double value) {
    if (!(value > 0.0)) return 0.0; // also normalizes NaN
    return value > 1.0 ? 1.0 : value;
}

// Unassisted and assisted observations live in two physically separate
// datasets. There is deliberately no "All" bucket value and no API returns a
// combined total: every query must name the bucket it reads.
enum class Bucket : std::uint8_t {
    Unassisted = 0,
    Assisted = 1,
};

inline constexpr std::string_view bucketName(Bucket bucket) {
    return bucket == Bucket::Assisted ? "assisted" : "unassisted";
}

// Routing rule: anything flagged assisted, or any non-Unassisted SessionKind,
// belongs to the assisted dataset. Green-module-only runs stay unassisted.
inline constexpr Bucket bucketOf(SessionKind kind, bool assisted) {
    if (assisted || kind != SessionKind::Unassisted) return Bucket::Assisted;
    return Bucket::Unassisted;
}

// Retention caps, applied independently to each bucket. When a bucket is full
// the oldest retained record is dropped before the new one is appended.
struct StatsLimits {
    std::size_t maxAttemptsPerBucket = 2000;
    std::size_t maxClickRecordsPerBucket = 8192;
    std::size_t maxTimingRecordsPerBucket = 4096;

    bool operator==(const StatsLimits&) const = default;
};

struct AttemptRecord {
    std::uint64_t id = 0;
    std::int64_t timestampMs = 0;
    std::string levelKey;
    std::string levelName;
    double percent = 0.0;        // clamped to [0, 100] on append
    double durationMs = 0.0;     // must be finite and >= 0
    std::uint32_t clicks = 0;
    GameMode gamemode = GameMode::Cube;
    SessionKind sessionKind = SessionKind::Unassisted;
    bool assisted = false;
    double practiceSpeed = 1.0;  // must be finite and > 0
    std::optional<double> sectionStart; // optional practice-section bounds, percent
    std::optional<double> sectionEnd;
};

inline Bucket bucketOf(const AttemptRecord& record) {
    return bucketOf(record.sessionKind, record.assisted);
}

// One CPS / hold measurement. `holdMs` of 0 means the sample carries no hold.
struct ClickRecord {
    std::int64_t timestampMs = 0;
    double cps = 0.0;      // finite, >= 0
    double holdMs = 0.0;   // finite, >= 0
    std::string levelKey;
    SessionKind sessionKind = SessionKind::Unassisted;
    bool assisted = false;
};

inline Bucket bucketOf(const ClickRecord& record) {
    return bucketOf(record.sessionKind, record.assisted);
}

// Signed press/release error relative to the target: negative = early,
// positive = late, absolute value = magnitude in milliseconds.
struct TimingRecord {
    std::int64_t timestampMs = 0;
    double offsetMs = 0.0; // finite
    std::string levelKey;
    SessionKind sessionKind = SessionKind::Unassisted;
    bool assisted = false;
};

inline Bucket bucketOf(const TimingRecord& record) {
    return bucketOf(record.sessionKind, record.assisted);
}

// Query filter. `bucket` is mandatory (defaults to Unassisted so an unqualified
// query can never read assisted data). Date bounds are inclusive. gamemode has
// no effect on click/timing records, which carry no gamemode field.
struct StatsFilter {
    Bucket bucket = Bucket::Unassisted;
    std::optional<std::string> levelKey;
    std::optional<std::int64_t> fromMs;
    std::optional<std::int64_t> toMs;
    std::optional<GameMode> gamemode;
    std::optional<SessionKind> sessionKind;
};

bool matchesAttempt(const StatsFilter& filter, const AttemptRecord& record);
bool matchesClick(const StatsFilter& filter, const ClickRecord& record);
bool matchesTiming(const StatsFilter& filter, const TimingRecord& record);

// Tracks active playtime across begin/tick/end calls. A tick whose gap from
// the previous tick exceeds idleGapMs contributes 0 ms of playtime (the whole
// gap counts as idle). Out-of-order ticks (now < last tick) are ignored.
class SessionTracker {
public:
    explicit SessionTracker(std::int64_t idleGapMs = kSessionIdleGapMs);

    void begin(std::int64_t nowMs);
    bool tick(std::int64_t nowMs);
    void end(std::int64_t nowMs);

    bool active() const { return m_active; }
    bool hasSession() const { return m_hasSession; }
    std::int64_t startMs() const { return m_startMs; }
    std::int64_t lastActivityMs() const { return m_lastActivityMs; }
    std::int64_t playtimeMs() const { return m_playtimeMs; }
    std::int64_t elapsedMs() const;
    std::int64_t idleMs() const { return elapsedMs() - m_playtimeMs; }
    std::int64_t idleGapMs() const { return m_idleGapMs; }

private:
    std::int64_t m_idleGapMs = kSessionIdleGapMs;
    bool m_active = false;
    bool m_hasSession = false;
    std::int64_t m_startMs = 0;
    std::int64_t m_lastActivityMs = 0;
    std::int64_t m_playtimeMs = 0;
};

struct DeathDistribution {
    std::array<std::uint32_t, kDeathBucketCount> counts{};
    std::array<double, kDeathBucketCount> shares{};
    std::size_t totalDeaths = 0;
    std::size_t topBucket = 0; // lowest index wins ties
    double topShare = 0.0;
};

std::size_t deathBucketIndex(double percent);
double deathBucketLowerPercent(std::size_t bucketIndex);
double deathBucketUpperPercent(std::size_t bucketIndex);
std::string deathBucketLabel(std::size_t bucketIndex);

struct CompletionEstimate {
    bool available = false; // true only when attempts >= minimumSamples
    std::size_t attempts = 0;
    std::size_t completions = 0;
    double probability = 0.0;   // withheld (0) when !available
    double lowerBound = 0.0;    // Wilson score interval, withheld when !available
    double upperBound = 0.0;
    double confidence = kDefaultConfidence;
    std::size_t minimumSamples = kCompletionMinSamples;
    std::string warning;        // non-empty exactly when !available
};

struct TimingStats {
    std::size_t sampleCount = 0;
    std::size_t earlyCount = 0;
    std::size_t lateCount = 0;
    std::size_t onTimeCount = 0;
    double earlyRatio = 0.0;
    double lateRatio = 0.0;
    double onTimeRatio = 0.0;
    double meanOffsetMs = 0.0;
    double meanAbsoluteOffsetMs = 0.0;
    double stddevMs = 0.0;        // population standard deviation
    double consistencyScore = 0.0; // clamp01(1 - stddevMs / kTimingConsistencyScaleMs)
};

// Practice attempts are records with sessionKind == AssistedPractice. A
// section attempt additionally carries sectionEnd; it succeeds when percent
// reaches sectionEnd. Non-section practice attempts succeed at 100%.
struct PracticeStats {
    std::size_t attempts = 0;
    std::size_t successes = 0;
    std::size_t sectionAttempts = 0;
    std::size_t sectionSuccesses = 0;
    double successRate = 0.0;
    double sectionSuccessRate = 0.0;
    double averagePercent = 0.0;
    double averagePracticeSpeed = 0.0;
};

// Compares the older half (previous) with the newer half (recent) of filtered
// attempts in chronological order. Deltas are recent - previous.
struct ImprovementDeltas {
    bool available = false;
    std::size_t previousAttempts = 0;
    std::size_t recentAttempts = 0;
    double bestPercentDelta = 0.0;
    double averagePercentDelta = 0.0;
    double averageRunLengthDelta = 0.0;
    double averageDurationMsDelta = 0.0;
    double completionRateDelta = 0.0;
};

struct LevelStats {
    std::string levelKey;
    std::string levelName;
    std::size_t attempts = 0;
    std::size_t completions = 0;
    double totalDurationMs = 0.0;
    double averageDurationMs = 0.0;
    double bestPercent = 0.0;
    double averagePercent = 0.0;
};

struct GamemodeStats {
    GameMode gamemode = GameMode::Cube;
    std::size_t attempts = 0;
    std::size_t completions = 0;
    double bestPercent = 0.0;
    double averagePercent = 0.0;
    double totalDurationMs = 0.0;
    double averageDurationMs = 0.0;
    double completionRate = 0.0;
};

struct Summary {
    Bucket bucket = Bucket::Unassisted;
    std::size_t totalAttempts = 0;
    // Attempts inside the current/last SessionTracker window [start, end],
    // intersected with the filter.
    std::size_t sessionAttempts = 0;
    std::size_t completions = 0;
    std::size_t deaths = 0;
    double completionRate = 0.0;
    double totalDurationMs = 0.0;
    double averageDurationMs = 0.0;
    double bestPercent = 0.0;
    double averagePercent = 0.0;
    // Mean percent reached by non-completing attempts (0 when there are none).
    double averageRunLength = 0.0;
    std::size_t clickSamples = 0;
    double averageCps = 0.0;
    double peakCps = 0.0;
    std::size_t holdSamples = 0; // click records with holdMs > 0
    double averageHoldMs = 0.0;
    double peakHoldMs = 0.0;
    DeathDistribution deathsByBucket;
    TimingStats timing;
    PracticeStats practice;
    ImprovementDeltas improvement;
    // Sorted by totalDurationMs descending, then levelKey ascending.
    std::vector<LevelStats> levels;
    // Always kGameModeCount entries in GameMode enum order (zeroed if unused).
    std::vector<GamemodeStats> gamemodes;
    // Filtered attempt percents in chronological order.
    std::vector<double> percentSequence;
    CompletionEstimate completion;
};

struct Dataset {
    std::vector<AttemptRecord> attempts;
    std::vector<ClickRecord> clicks;
    std::vector<TimingRecord> timing;
    std::size_t droppedAttempts = 0;
    std::size_t droppedClickRecords = 0;
    std::size_t droppedTimingRecords = 0;
};

class StatsTracker {
public:
    explicit StatsTracker(StatsLimits limits = {});

    const StatsLimits& limits() const { return m_limits; }

    // Invalid records are rejected (return false) and never stored:
    // non-finite values, negative timestamps/durations/cps/hold, practiceSpeed
    // <= 0, bytes-unsafe enum values, or sectionEnd < sectionStart. Percent
    // and section bounds are clamped to [0, 100] once validated.
    bool appendAttempt(AttemptRecord record);
    bool appendClickRecord(ClickRecord record);
    bool appendTimingRecord(TimingRecord record);

    const Dataset& dataset(Bucket bucket) const;
    std::size_t retainedAttempts(Bucket bucket) const { return dataset(bucket).attempts.size(); }
    std::size_t retainedClickRecords(Bucket bucket) const { return dataset(bucket).clicks.size(); }
    std::size_t retainedTimingRecords(Bucket bucket) const { return dataset(bucket).timing.size(); }

    // Clears the named bucket only. clearAll() clears both buckets; it is the
    // only operation that touches both, and it never mixes their contents.
    void clear(Bucket bucket);
    void clearAll();

    // Playtime session hooks forwarded to the embedded SessionTracker.
    void beginSession(std::int64_t nowMs) { m_session.begin(nowMs); }
    bool tickSession(std::int64_t nowMs) { return m_session.tick(nowMs); }
    void endSession(std::int64_t nowMs) { m_session.end(nowMs); }
    const SessionTracker& session() const { return m_session; }

    Summary summarize(const StatsFilter& filter) const;

    // Empirical completion rate with a Wilson score interval. Supported
    // confidence levels are 0.90, 0.95 and 0.99; the nearest is used and
    // reported back in `confidence`. Below minimumSamples the estimate is
    // withheld (available=false, probability=0, warning non-empty).
    CompletionEstimate estimateCompletion(const StatsFilter& filter,
                                          std::size_t minimumSamples = kCompletionMinSamples,
                                          double confidence = kDefaultConfidence) const;

    // Bucket/filter matches, sorted by timestampMs ascending (stable).
    std::vector<AttemptRecord> filteredAttempts(const StatsFilter& filter) const;
    std::vector<ClickRecord> filteredClicks(const StatsFilter& filter) const;
    std::vector<TimingRecord> filteredTiming(const StatsFilter& filter) const;

    // Deterministic RFC 4180 CSV exports for the filter's bucket.
    std::string exportAttemptsCsv(const StatsFilter& filter) const;
    std::string exportSummaryCsv(const StatsFilter& filter) const;

    // JSON export of the filter's bucket only (includes "bucket", "filter",
    // records and "summary"). Deterministic key order and number formatting.
    std::string exportJson(const StatsFilter& filter, int indent = -1) const;

    // Both buckets side by side under separate "unassisted" and "assisted"
    // keys. There is no combined totals object anywhere in the document.
    std::string exportAllJson(int indent = -1) const;

    // Restores records from exportAllJson() or exportJson() output. On any
    // validation error nothing changes and failure is returned with a reason.
    // Records are validated against their target bucket (a record routed to
    // the other bucket rejects the whole import). Present buckets replace
    // their previous contents and obey the tracker's retention limits.
    OperationResult importJson(std::string_view text);

    static json::Value summaryToJson(const Summary& summary);

private:
    StatsLimits m_limits;
    std::array<Dataset, kBucketCount> m_data;
    SessionTracker m_session;
};

} // namespace pulse::analytics
