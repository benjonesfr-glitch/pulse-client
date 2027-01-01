#include "TestHarness.hpp"

#include "analytics/Recommendations.hpp"
#include "analytics/Statistics.hpp"
#include "analytics/Visualization.hpp"
#include "core/Json.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace pulse;
using namespace pulse::analytics;

namespace {

StatsFilter filterFor(Bucket bucket) {
    StatsFilter filter;
    filter.bucket = bucket;
    return filter;
}

AttemptRecord makeAttempt(std::uint64_t id, std::int64_t timestampMs, double percent, double durationMs,
                          std::string levelKey = "level-a", std::string levelName = "Level A",
                          GameMode mode = GameMode::Cube) {
    AttemptRecord record;
    record.id = id;
    record.timestampMs = timestampMs;
    record.levelKey = std::move(levelKey);
    record.levelName = std::move(levelName);
    record.percent = percent;
    record.durationMs = durationMs;
    record.gamemode = mode;
    return record;
}

ClickRecord makeClick(std::int64_t timestampMs, double cps, double holdMs = 0.0, std::string levelKey = "level-a") {
    ClickRecord record;
    record.timestampMs = timestampMs;
    record.cps = cps;
    record.holdMs = holdMs;
    record.levelKey = std::move(levelKey);
    return record;
}

TimingRecord makeTiming(std::int64_t timestampMs, double offsetMs, std::string levelKey = "level-a") {
    TimingRecord record;
    record.timestampMs = timestampMs;
    record.offsetMs = offsetMs;
    record.levelKey = std::move(levelKey);
    return record;
}

// Minimal RFC 4180 reader used to prove exported CSV round-trips as data.
std::vector<std::vector<std::string>> parseCsv(const std::string& text) {
    std::vector<std::vector<std::string>> rows;
    std::vector<std::string> row;
    std::string field;
    bool inQuotes = false;
    bool fieldStarted = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    field.push_back('"');
                    ++i;
                } else {
                    inQuotes = false;
                }
            } else {
                field.push_back(c);
            }
            continue;
        }
        if (c == '"' && field.empty()) {
            inQuotes = true;
            fieldStarted = true;
        } else if (c == ',') {
            row.push_back(field);
            field.clear();
            fieldStarted = true;
        } else if (c == '\n') {
            row.push_back(field);
            field.clear();
            rows.push_back(row);
            row.clear();
            fieldStarted = false;
        } else if (c == '\r') {
            continue;
        } else {
            field.push_back(c);
            fieldStarted = true;
        }
    }
    if (fieldStarted || !row.empty()) {
        row.push_back(field);
        rows.push_back(row);
    }
    return rows;
}

std::string csvValue(const std::vector<std::vector<std::string>>& rows, std::string_view key) {
    for (const auto& row : rows) {
        if (row.size() >= 2 && row[0] == key) return row[1];
    }
    return {};
}

std::size_t countLines(const std::string& text) {
    std::size_t lines = 0;
    for (char c : text) {
        if (c == '\n') ++lines;
    }
    return lines;
}

Summary makeBaseSummary() {
    Summary summary;
    summary.gamemodes.resize(kGameModeCount);
    for (std::size_t i = 0; i < kGameModeCount; ++i) {
        summary.gamemodes[i].gamemode = static_cast<GameMode>(i);
    }
    return summary;
}

bool sameRecommendation(const Recommendation& a, const Recommendation& b) {
    return a.id == b.id && a.title == b.title && a.reason == b.reason && a.evidence == b.evidence &&
           a.confidence == b.confidence && a.score == b.score && a.mode == b.mode &&
           a.suggestedModule == b.suggestedModule && a.priority == b.priority &&
           a.sampleSize == b.sampleSize && a.suggestedAction == b.suggestedAction;
}

const Recommendation* findRecommendation(const std::vector<Recommendation>& list, std::string_view id) {
    for (const auto& rec : list) {
        if (rec.id == id) return &rec;
    }
    return nullptr;
}

bool anyEvidenceContains(const Recommendation& rec, std::string_view needle) {
    for (const auto& line : rec.evidence) {
        if (line.find(needle) != std::string::npos) return true;
    }
    return false;
}

} // namespace

PULSE_TEST(aggregation_math) {
    StatsTracker tracker;
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(1, 1000, 40.0, 1000.0)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(2, 2000, 60.0, 2000.0)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(3, 3000, 100.0, 3000.0)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(4, 4000, 80.0, 4000.0, "level-a", "Level A", GameMode::Ship)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(5, 5000, 50.0, 5000.0)));

    PULSE_CHECK(tracker.appendClickRecord(makeClick(1000, 4.0, 80.0)));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(2000, 6.0)));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(3000, 8.0)));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(4000, 10.0, 120.0)));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(5000, 0.0)));

    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1000, -30.0)));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(2000, -25.0)));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(3000, 5.0)));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(4000, 0.0)));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(5000, 40.0)));

    const Summary s = tracker.summarize(StatsFilter{});
    PULSE_CHECK(s.bucket == Bucket::Unassisted);
    PULSE_EQ(s.totalAttempts, std::size_t{5});
    PULSE_EQ(s.sessionAttempts, std::size_t{0});
    PULSE_EQ(s.completions, std::size_t{1});
    PULSE_EQ(s.deaths, std::size_t{4});
    PULSE_NEAR(s.completionRate, 0.2, 1e-9);
    PULSE_NEAR(s.totalDurationMs, 15000.0, 1e-9);
    PULSE_NEAR(s.averageDurationMs, 3000.0, 1e-9);
    PULSE_NEAR(s.bestPercent, 100.0, 1e-9);
    PULSE_NEAR(s.averagePercent, 66.0, 1e-9);
    PULSE_NEAR(s.averageRunLength, 57.5, 1e-9);

    // Death distribution: 40, 50, 60, 80 land in buckets 8, 10, 12, 16.
    PULSE_EQ(s.deathsByBucket.totalDeaths, std::size_t{4});
    PULSE_EQ(s.deathsByBucket.counts[8], 1u);
    PULSE_EQ(s.deathsByBucket.counts[10], 1u);
    PULSE_EQ(s.deathsByBucket.counts[12], 1u);
    PULSE_EQ(s.deathsByBucket.counts[16], 1u);
    PULSE_EQ(s.deathsByBucket.counts[0], 0u);
    PULSE_NEAR(s.deathsByBucket.shares[8], 0.25, 1e-9);
    PULSE_EQ(s.deathsByBucket.topBucket, std::size_t{8});
    PULSE_NEAR(s.deathsByBucket.topShare, 0.25, 1e-9);

    // Level time: one level, 5 attempts, 15 s total.
    PULSE_EQ(s.levels.size(), std::size_t{1});
    PULSE_EQ(s.levels[0].levelKey, std::string("level-a"));
    PULSE_EQ(s.levels[0].levelName, std::string("Level A"));
    PULSE_EQ(s.levels[0].attempts, std::size_t{5});
    PULSE_NEAR(s.levels[0].totalDurationMs, 15000.0, 1e-9);
    PULSE_NEAR(s.levels[0].averageDurationMs, 3000.0, 1e-9);
    PULSE_NEAR(s.levels[0].bestPercent, 100.0, 1e-9);
    PULSE_NEAR(s.levels[0].averagePercent, 66.0, 1e-9);

    // Gamemode stats: 14 slots, Cube 4 attempts avg 62.5, Ship 1 attempt avg 80.
    PULSE_EQ(s.gamemodes.size(), kGameModeCount);
    const auto& cube = s.gamemodes[static_cast<std::size_t>(GameMode::Cube)];
    const auto& ship = s.gamemodes[static_cast<std::size_t>(GameMode::Ship)];
    const auto& wave = s.gamemodes[static_cast<std::size_t>(GameMode::Wave)];
    PULSE_EQ(cube.attempts, std::size_t{4});
    PULSE_NEAR(cube.averagePercent, 62.5, 1e-9);
    PULSE_NEAR(cube.bestPercent, 100.0, 1e-9);
    PULSE_NEAR(cube.totalDurationMs, 11000.0, 1e-9);
    PULSE_NEAR(cube.averageDurationMs, 2750.0, 1e-9);
    PULSE_NEAR(cube.completionRate, 0.25, 1e-9);
    PULSE_EQ(ship.attempts, std::size_t{1});
    PULSE_NEAR(ship.averagePercent, 80.0, 1e-9);
    PULSE_NEAR(ship.totalDurationMs, 4000.0, 1e-9);
    PULSE_EQ(wave.attempts, std::size_t{0});

    // Click / hold aggregates.
    PULSE_EQ(s.clickSamples, std::size_t{5});
    PULSE_NEAR(s.averageCps, 5.6, 1e-9);
    PULSE_NEAR(s.peakCps, 10.0, 1e-9);
    PULSE_EQ(s.holdSamples, std::size_t{2});
    PULSE_NEAR(s.averageHoldMs, 100.0, 1e-9);
    PULSE_NEAR(s.peakHoldMs, 120.0, 1e-9);

    // Timing: 2 early, 1 late, 2 on time; mean -2 ms; population stddev sqrt(626).
    PULSE_EQ(s.timing.sampleCount, std::size_t{5});
    PULSE_EQ(s.timing.earlyCount, std::size_t{2});
    PULSE_EQ(s.timing.lateCount, std::size_t{1});
    PULSE_EQ(s.timing.onTimeCount, std::size_t{2});
    PULSE_NEAR(s.timing.earlyRatio, 0.4, 1e-9);
    PULSE_NEAR(s.timing.lateRatio, 0.2, 1e-9);
    PULSE_NEAR(s.timing.onTimeRatio, 0.4, 1e-9);
    PULSE_NEAR(s.timing.meanOffsetMs, -2.0, 1e-9);
    PULSE_NEAR(s.timing.meanAbsoluteOffsetMs, 20.0, 1e-9);
    PULSE_NEAR(s.timing.stddevMs, std::sqrt(626.0), 1e-9);
    PULSE_NEAR(s.timing.consistencyScore, 1.0 - std::sqrt(626.0) / 100.0, 1e-9);

    // Improvement deltas: older half [40, 60], newer half [100, 80, 50].
    PULSE_CHECK(s.improvement.available);
    PULSE_EQ(s.improvement.previousAttempts, std::size_t{2});
    PULSE_EQ(s.improvement.recentAttempts, std::size_t{3});
    PULSE_NEAR(s.improvement.bestPercentDelta, 40.0, 1e-9);
    PULSE_NEAR(s.improvement.averagePercentDelta, 230.0 / 3.0 - 50.0, 1e-9);
    PULSE_NEAR(s.improvement.averageRunLengthDelta, 65.0 - 50.0, 1e-9);
    PULSE_NEAR(s.improvement.averageDurationMsDelta, 4000.0 - 1500.0, 1e-9);
    PULSE_NEAR(s.improvement.completionRateDelta, 1.0 / 3.0, 1e-9);

    PULSE_EQ(s.percentSequence.size(), std::size_t{5});
    PULSE_NEAR(s.percentSequence[0], 40.0, 1e-9);
    PULSE_NEAR(s.percentSequence[4], 50.0, 1e-9);

    // Five attempts is below the default ten-sample floor.
    PULSE_CHECK(!s.completion.available);
    PULSE_NEAR(s.completion.probability, 0.0, 1e-9);
    PULSE_CHECK(!s.completion.warning.empty());
    PULSE_EQ(s.completion.attempts, std::size_t{5});
    PULSE_EQ(s.completion.completions, std::size_t{1});
}

PULSE_TEST(validation_rejects_bad_records) {
    StatsTracker tracker;
    AttemptRecord bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.percent = std::numeric_limits<double>::quiet_NaN();
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.durationMs = -1.0;
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.durationMs = std::numeric_limits<double>::infinity();
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.practiceSpeed = 0.0;
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.timestampMs = -1;
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.sectionStart = 40.0;
    bad.sectionEnd = 30.0;
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.gamemode = static_cast<GameMode>(200);
    PULSE_CHECK(!tracker.appendAttempt(bad));
    bad = makeAttempt(1, 1000, 50.0, 1000.0);
    bad.sessionKind = static_cast<SessionKind>(9);
    PULSE_CHECK(!tracker.appendAttempt(bad));
    PULSE_EQ(tracker.retainedAttempts(Bucket::Unassisted), std::size_t{0});

    // Valid records are normalized: percent and section bounds clamp to [0, 100].
    AttemptRecord high = makeAttempt(2, 1000, 140.0, 1000.0);
    high.sectionStart = -5.0;
    high.sectionEnd = 50.0;
    PULSE_CHECK(tracker.appendAttempt(high));
    AttemptRecord low = makeAttempt(3, 2000, -10.0, 1000.0);
    low.sectionStart = 10.0;
    low.sectionEnd = 250.0;
    PULSE_CHECK(tracker.appendAttempt(low));
    const Dataset& data = tracker.dataset(Bucket::Unassisted);
    PULSE_EQ(data.attempts.size(), std::size_t{2});
    PULSE_NEAR(data.attempts[0].percent, 100.0, 1e-9);
    PULSE_NEAR(*data.attempts[0].sectionStart, 0.0, 1e-9);
    PULSE_NEAR(*data.attempts[0].sectionEnd, 50.0, 1e-9);
    PULSE_NEAR(data.attempts[1].percent, 0.0, 1e-9);
    PULSE_NEAR(*data.attempts[1].sectionStart, 10.0, 1e-9);
    PULSE_NEAR(*data.attempts[1].sectionEnd, 100.0, 1e-9);

    ClickRecord badClick = makeClick(1000, -0.5);
    PULSE_CHECK(!tracker.appendClickRecord(badClick));
    badClick = makeClick(1000, 5.0);
    badClick.holdMs = -2.0;
    PULSE_CHECK(!tracker.appendClickRecord(badClick));
    badClick = makeClick(-1, 5.0);
    PULSE_CHECK(!tracker.appendClickRecord(badClick));
    badClick = makeClick(1000, 5.0);
    badClick.assisted = true;
    badClick.sessionKind = static_cast<SessionKind>(4);
    PULSE_CHECK(!tracker.appendClickRecord(badClick));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(1000, 5.0)));
    PULSE_EQ(tracker.retainedClickRecords(Bucket::Unassisted), std::size_t{1});

    TimingRecord badTiming = makeTiming(1000, std::numeric_limits<double>::quiet_NaN());
    PULSE_CHECK(!tracker.appendTimingRecord(badTiming));
    badTiming = makeTiming(-1, 0.0);
    PULSE_CHECK(!tracker.appendTimingRecord(badTiming));
    badTiming = makeTiming(1000, 4.0);
    badTiming.sessionKind = static_cast<SessionKind>(7);
    PULSE_CHECK(!tracker.appendTimingRecord(badTiming));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1000, 4.0)));
    PULSE_EQ(tracker.retainedTimingRecords(Bucket::Unassisted), std::size_t{1});
}

PULSE_TEST(bucket_separation) {
    StatsTracker tracker;
    AttemptRecord unassisted = makeAttempt(1, 1000, 30.0, 1000.0);
    PULSE_CHECK(tracker.appendAttempt(unassisted));

    AttemptRecord flagged = makeAttempt(2, 2000, 90.0, 1000.0);
    flagged.assisted = true;
    PULSE_CHECK(tracker.appendAttempt(flagged));

    AttemptRecord practice = makeAttempt(3, 3000, 100.0, 1000.0);
    practice.sessionKind = SessionKind::AssistedPractice;
    PULSE_CHECK(tracker.appendAttempt(practice));

    PULSE_CHECK(tracker.appendClickRecord(makeClick(1000, 5.0)));
    ClickRecord assistedClick = makeClick(2000, 11.0);
    assistedClick.assisted = true;
    PULSE_CHECK(tracker.appendClickRecord(assistedClick));
    ClickRecord replayClick = makeClick(3000, 13.0);
    replayClick.sessionKind = SessionKind::AssistedReplay;
    PULSE_CHECK(tracker.appendClickRecord(replayClick));

    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1000, 0.0)));
    TimingRecord assistedTiming = makeTiming(2000, 50.0);
    assistedTiming.assisted = true;
    PULSE_CHECK(tracker.appendTimingRecord(assistedTiming));

    PULSE_EQ(tracker.retainedAttempts(Bucket::Unassisted), std::size_t{1});
    PULSE_EQ(tracker.retainedAttempts(Bucket::Assisted), std::size_t{2});
    PULSE_EQ(tracker.retainedClickRecords(Bucket::Unassisted), std::size_t{1});
    PULSE_EQ(tracker.retainedClickRecords(Bucket::Assisted), std::size_t{2});
    PULSE_EQ(tracker.retainedTimingRecords(Bucket::Unassisted), std::size_t{1});
    PULSE_EQ(tracker.retainedTimingRecords(Bucket::Assisted), std::size_t{1});

    const Summary u = tracker.summarize(StatsFilter{});
    const Summary a = tracker.summarize(filterFor(Bucket::Assisted));
    PULSE_CHECK(u.bucket == Bucket::Unassisted);
    PULSE_CHECK(a.bucket == Bucket::Assisted);

    PULSE_EQ(u.totalAttempts, std::size_t{1});
    PULSE_NEAR(u.bestPercent, 30.0, 1e-9);
    PULSE_NEAR(u.averageCps, 5.0, 1e-9);
    PULSE_EQ(u.timing.sampleCount, std::size_t{1});
    PULSE_NEAR(u.timing.meanOffsetMs, 0.0, 1e-9);

    PULSE_EQ(a.totalAttempts, std::size_t{2});
    PULSE_EQ(a.completions, std::size_t{1});
    PULSE_NEAR(a.bestPercent, 100.0, 1e-9);
    PULSE_NEAR(a.averagePercent, 95.0, 1e-9);
    PULSE_NEAR(a.averageCps, 12.0, 1e-9);
    PULSE_NEAR(a.peakCps, 13.0, 1e-9);
    PULSE_EQ(a.clickSamples, std::size_t{2});
    PULSE_EQ(a.timing.sampleCount, std::size_t{1});
    PULSE_NEAR(a.timing.meanOffsetMs, 50.0, 1e-9);
    PULSE_EQ(a.practice.attempts, std::size_t{1});
    PULSE_EQ(a.practice.successes, std::size_t{1});

    // A default-constructed filter reads only the unassisted bucket.
    PULSE_EQ(tracker.summarize(StatsFilter{}).totalAttempts, std::size_t{1});

    // Non-Unassisted SessionKind routes to assisted even without the flag.
    StatsTracker routed;
    AttemptRecord replay = makeAttempt(10, 500, 70.0, 100.0);
    replay.sessionKind = SessionKind::AssistedReplay;
    PULSE_CHECK(routed.appendAttempt(replay));
    PULSE_EQ(routed.retainedAttempts(Bucket::Unassisted), std::size_t{0});
    PULSE_EQ(routed.retainedAttempts(Bucket::Assisted), std::size_t{1});
    PULSE_CHECK(bucketOf(replay) == Bucket::Assisted);
    PULSE_CHECK(bucketOf(unassisted) == Bucket::Unassisted);
}

PULSE_TEST(session_tracker_playtime) {
    SessionTracker session(1000);
    PULSE_CHECK(!session.hasSession());
    PULSE_CHECK(!session.active());
    PULSE_CHECK(!session.tick(100)); // inactive: ignored
    PULSE_EQ(session.playtimeMs(), std::int64_t{0});
    PULSE_EQ(session.elapsedMs(), std::int64_t{0});

    session.begin(0);
    PULSE_CHECK(session.hasSession());
    PULSE_CHECK(session.active());
    PULSE_CHECK(session.tick(500));
    PULSE_EQ(session.playtimeMs(), std::int64_t{500});
    PULSE_CHECK(session.tick(1200));
    PULSE_EQ(session.playtimeMs(), std::int64_t{1200});
    PULSE_CHECK(session.tick(2000)); // gap 800 <= 1000 counted
    PULSE_EQ(session.playtimeMs(), std::int64_t{2000});
    PULSE_CHECK(!session.tick(5000)); // gap 3000 > 1000 counts as idle
    PULSE_EQ(session.playtimeMs(), std::int64_t{2000});
    PULSE_EQ(session.elapsedMs(), std::int64_t{5000});
    PULSE_EQ(session.idleMs(), std::int64_t{3000});
    PULSE_CHECK(!session.tick(4000)); // backwards: ignored, last activity stays 5000
    PULSE_EQ(session.lastActivityMs(), std::int64_t{5000});
    PULSE_EQ(session.playtimeMs(), std::int64_t{2000});

    session.end(5600); // gap 600 counted, then inactive
    PULSE_CHECK(!session.active());
    PULSE_EQ(session.playtimeMs(), std::int64_t{2600});
    PULSE_EQ(session.elapsedMs(), std::int64_t{5600});
    PULSE_EQ(session.idleMs(), std::int64_t{3000});
    PULSE_CHECK(!session.tick(6000));

    // begin() resets the window.
    session.begin(10000);
    PULSE_CHECK(session.active());
    PULSE_EQ(session.playtimeMs(), std::int64_t{0});
    PULSE_EQ(session.startMs(), std::int64_t{10000});
    PULSE_CHECK(session.tick(10001)); // gap 1 ms counted
    PULSE_EQ(session.playtimeMs(), std::int64_t{1});
    session.end(10001);
    PULSE_EQ(session.elapsedMs(), std::int64_t{1});
}

PULSE_TEST(session_attempts_window) {
    StatsTracker tracker;
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(1, 500, 20.0, 500.0)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(2, 1000, 30.0, 500.0)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(3, 2500, 40.0, 500.0)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(4, 3000, 50.0, 500.0)));

    PULSE_EQ(tracker.summarize(StatsFilter{}).sessionAttempts, std::size_t{0});

    tracker.beginSession(1000);
    PULSE_CHECK(tracker.session().active());
    PULSE_CHECK(tracker.tickSession(3000));
    tracker.endSession(3000);
    PULSE_EQ(tracker.session().playtimeMs(), std::int64_t{2000});
    PULSE_EQ(tracker.session().elapsedMs(), std::int64_t{2000});
    // Window [1000, 3000]: records 2, 3, 4 (record 1 at 500 is outside).
    PULSE_EQ(tracker.summarize(StatsFilter{}).sessionAttempts, std::size_t{3});

    // While active, attempts at or after the session start count.
    tracker.beginSession(1500);
    PULSE_CHECK(!tracker.tickSession(1000000)); // idle gap > 120 s
    PULSE_EQ(tracker.session().playtimeMs(), std::int64_t{0});
    PULSE_EQ(tracker.summarize(StatsFilter{}).sessionAttempts, std::size_t{2});
    tracker.endSession(1000000);
    PULSE_EQ(tracker.summarize(StatsFilter{}).sessionAttempts, std::size_t{2});
    PULSE_EQ(tracker.session().playtimeMs(), std::int64_t{0});
}

PULSE_TEST(practice_success_tracking) {
    StatsTracker tracker;
    auto practice = [](std::uint64_t id, std::int64_t ts, double percent, double speed,
                       std::optional<double> start, std::optional<double> end) {
        AttemptRecord record = makeAttempt(id, ts, percent, 1000.0);
        record.sessionKind = SessionKind::AssistedPractice;
        record.practiceSpeed = speed;
        record.sectionStart = start;
        record.sectionEnd = end;
        return record;
    };
    PULSE_CHECK(tracker.appendAttempt(practice(1, 1000, 35.0, 0.5, 20.0, 40.0))); // section miss
    PULSE_CHECK(tracker.appendAttempt(practice(2, 2000, 40.0, 0.75, 20.0, 40.0))); // section clear (exact bound)
    PULSE_CHECK(tracker.appendAttempt(practice(3, 3000, 30.0, 0.5, 0.0, 30.0)));  // section clear
    PULSE_CHECK(tracker.appendAttempt(practice(4, 4000, 100.0, 1.0, std::nullopt, std::nullopt))); // full clear

    AttemptRecord replay = makeAttempt(5, 5000, 100.0, 1000.0);
    replay.sessionKind = SessionKind::AssistedReplay;
    PULSE_CHECK(tracker.appendAttempt(replay)); // not a practice attempt

    StatsFilter filter = filterFor(Bucket::Assisted);
    const Summary s = tracker.summarize(filter);
    PULSE_EQ(s.totalAttempts, std::size_t{5});
    PULSE_EQ(s.practice.attempts, std::size_t{4});
    PULSE_EQ(s.practice.successes, std::size_t{3});
    PULSE_EQ(s.practice.sectionAttempts, std::size_t{3});
    PULSE_EQ(s.practice.sectionSuccesses, std::size_t{2});
    PULSE_NEAR(s.practice.successRate, 0.75, 1e-9);
    PULSE_NEAR(s.practice.sectionSuccessRate, 2.0 / 3.0, 1e-9);
    PULSE_NEAR(s.practice.averagePercent, 51.25, 1e-9);
    PULSE_NEAR(s.practice.averagePracticeSpeed, 0.6875, 1e-9);

    // Practice records never leak into the unassisted summary.
    const Summary u = tracker.summarize(StatsFilter{});
    PULSE_EQ(u.totalAttempts, std::size_t{0});
    PULSE_EQ(u.practice.attempts, std::size_t{0});
    PULSE_NEAR(u.practice.successRate, 0.0, 1e-9);

    // SessionKind filter narrows attempts and practice counts.
    StatsFilter practiceOnly = filterFor(Bucket::Assisted);
    practiceOnly.sessionKind = SessionKind::AssistedPractice;
    const Summary p = tracker.summarize(practiceOnly);
    PULSE_EQ(p.totalAttempts, std::size_t{4});
    PULSE_EQ(p.practice.attempts, std::size_t{4});
    PULSE_EQ(p.completions, std::size_t{1});

    // A practice attempt without sectionEnd only succeeds at 100%.
    StatsTracker strict;
    AttemptRecord sectionless = makeAttempt(1, 1000, 99.0, 500.0);
    sectionless.sessionKind = SessionKind::AssistedPractice;
    PULSE_CHECK(strict.appendAttempt(sectionless));
    const Summary one = strict.summarize(filterFor(Bucket::Assisted));
    PULSE_EQ(one.practice.attempts, std::size_t{1});
    PULSE_EQ(one.practice.successes, std::size_t{0});
    PULSE_EQ(one.practice.sectionAttempts, std::size_t{0});
    PULSE_NEAR(one.practice.sectionSuccessRate, 0.0, 1e-9);
}

PULSE_TEST(filters) {
    StatsTracker tracker;
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(1, 1000, 50.0, 1000.0, "lvl-a", "A", GameMode::Cube)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(2, 2000, 60.0, 1000.0, "lvl-b", "B", GameMode::Ship)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(3, 3000, 70.0, 1000.0, "lvl-a", "A", GameMode::Ship)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(4, 4000, 80.0, 1000.0, "lvl-a", "A", GameMode::Cube)));
    AttemptRecord assisted = makeAttempt(5, 5000, 90.0, 1000.0, "lvl-b", "B", GameMode::Cube);
    assisted.assisted = true;
    PULSE_CHECK(tracker.appendAttempt(assisted));

    PULSE_CHECK(tracker.appendClickRecord(makeClick(1000, 4.0, 0.0, "lvl-a")));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(2500, 8.0, 0.0, "lvl-a")));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(3500, 10.0, 0.0, "lvl-b")));
    ClickRecord assistedClick = makeClick(4000, 99.0, 0.0, "lvl-a");
    assistedClick.assisted = true;
    PULSE_CHECK(tracker.appendClickRecord(assistedClick));

    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1000, 0.0, "lvl-a")));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(2000, 5.0, "lvl-b")));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(3000, 50.0, "lvl-a")));
    TimingRecord assistedTiming = makeTiming(1500, 1.0, "lvl-a");
    assistedTiming.assisted = true;
    PULSE_CHECK(tracker.appendTimingRecord(assistedTiming));

    // Level filter: attempts, clicks and timing all narrow to lvl-a (unassisted bucket only).
    StatsFilter levelFilter;
    levelFilter.levelKey = "lvl-a";
    const Summary lvl = tracker.summarize(levelFilter);
    PULSE_EQ(lvl.totalAttempts, std::size_t{3});
    PULSE_NEAR(lvl.bestPercent, 80.0, 1e-9);
    PULSE_NEAR(lvl.averagePercent, 200.0 / 3.0, 1e-9);
    PULSE_EQ(lvl.clickSamples, std::size_t{2});
    PULSE_NEAR(lvl.averageCps, 6.0, 1e-9);
    PULSE_EQ(lvl.timing.sampleCount, std::size_t{2});
    PULSE_NEAR(lvl.timing.meanOffsetMs, 25.0, 1e-9);
    PULSE_EQ(lvl.levels.size(), std::size_t{1});

    // Inclusive date range [2000, 3000].
    StatsFilter dateFilter;
    dateFilter.fromMs = 2000;
    dateFilter.toMs = 3000;
    const Summary dated = tracker.summarize(dateFilter);
    PULSE_EQ(dated.totalAttempts, std::size_t{2});
    PULSE_NEAR(dated.bestPercent, 70.0, 1e-9);
    PULSE_EQ(dated.clickSamples, std::size_t{1}); // only click at 2500
    PULSE_NEAR(dated.averageCps, 8.0, 1e-9);
    PULSE_EQ(dated.timing.sampleCount, std::size_t{2}); // timing at 2000 and 3000 (inclusive)
    PULSE_NEAR(dated.timing.meanOffsetMs, 27.5, 1e-9);

    // Combined level + date + gamemode.
    StatsFilter combined = dateFilter;
    combined.levelKey = "lvl-a";
    const Summary combo = tracker.summarize(combined);
    PULSE_EQ(combo.totalAttempts, std::size_t{1});
    PULSE_NEAR(combo.bestPercent, 70.0, 1e-9);
    PULSE_EQ(combo.clickSamples, std::size_t{1}); // click at 2500 on lvl-a
    PULSE_EQ(combo.timing.sampleCount, std::size_t{1});
    PULSE_NEAR(combo.timing.meanOffsetMs, 50.0, 1e-9);
    PULSE_EQ(combo.completion.attempts, std::size_t{1});
    PULSE_CHECK(!combo.completion.available);

    // Exact timestamp boundary is inclusive.
    StatsFilter exact;
    exact.fromMs = 2000;
    exact.toMs = 2000;
    const Summary point = tracker.summarize(exact);
    PULSE_EQ(point.totalAttempts, std::size_t{1});
    PULSE_NEAR(point.bestPercent, 60.0, 1e-9);

    // Gamemode filter narrows attempts only.
    StatsFilter ship;
    ship.gamemode = GameMode::Ship;
    const Summary ships = tracker.summarize(ship);
    PULSE_EQ(ships.totalAttempts, std::size_t{2});
    PULSE_NEAR(ships.bestPercent, 70.0, 1e-9);
    PULSE_EQ(ships.levels.size(), std::size_t{2});
    PULSE_EQ(ships.gamemodes[static_cast<std::size_t>(GameMode::Ship)].attempts, std::size_t{2});
    PULSE_EQ(ships.gamemodes[static_cast<std::size_t>(GameMode::Cube)].attempts, std::size_t{0});
    PULSE_EQ(ships.clickSamples, std::size_t{3}); // clicks carry no gamemode: all 3 unassisted clicks qualify

    // SessionKind filter combined with bucket.
    StatsFilter practice;
    practice.bucket = Bucket::Assisted;
    practice.sessionKind = SessionKind::AssistedPractice;
    PULSE_EQ(tracker.summarize(practice).totalAttempts, std::size_t{0});

    // Assisted bucket sees only the flagged record.
    StatsFilter assistedFilter = filterFor(Bucket::Assisted);
    const Summary ass = tracker.summarize(assistedFilter);
    PULSE_EQ(ass.totalAttempts, std::size_t{1});
    PULSE_NEAR(ass.averagePercent, 90.0, 1e-9);
    PULSE_EQ(ass.clickSamples, std::size_t{1});
    PULSE_NEAR(ass.averageCps, 99.0, 1e-9);
    PULSE_EQ(ass.timing.sampleCount, std::size_t{1});
    PULSE_NEAR(ass.timing.meanOffsetMs, 1.0, 1e-9);

    // The assisted attempt is on lvl-b; clicks and timing live on lvl-a.
    StatsFilter assistedLevel = filterFor(Bucket::Assisted);
    assistedLevel.levelKey = "lvl-a";
    const Summary assLvl = tracker.summarize(assistedLevel);
    PULSE_EQ(assLvl.totalAttempts, std::size_t{0});
    PULSE_EQ(assLvl.clickSamples, std::size_t{1});
    PULSE_NEAR(assLvl.averageCps, 99.0, 1e-9);
    PULSE_EQ(assLvl.timing.sampleCount, std::size_t{1});
    PULSE_NEAR(assLvl.timing.meanOffsetMs, 1.0, 1e-9);

    StatsFilter assistedLevelB = filterFor(Bucket::Assisted);
    assistedLevelB.levelKey = "lvl-b";
    const Summary assLvlB = tracker.summarize(assistedLevelB);
    PULSE_EQ(assLvlB.totalAttempts, std::size_t{1});
    PULSE_NEAR(assLvlB.bestPercent, 90.0, 1e-9);
    PULSE_EQ(assLvlB.clickSamples, std::size_t{0});
    PULSE_EQ(assLvlB.timing.sampleCount, std::size_t{0});

    // Inverted range yields an empty summary.
    StatsFilter inverted;
    inverted.fromMs = 5000;
    inverted.toMs = 1000;
    const Summary none = tracker.summarize(inverted);
    PULSE_EQ(none.totalAttempts, std::size_t{0});
    PULSE_NEAR(none.bestPercent, 0.0, 1e-9);
    PULSE_CHECK(none.levels.empty());
    PULSE_CHECK(none.percentSequence.empty());
    PULSE_CHECK(!none.completion.available);
    PULSE_CHECK(!none.completion.warning.empty());

    // Filtered accessors return chronological copies.
    StatsFilter tail;
    tail.fromMs = 3000;
    tail.toMs = 5000;
    const auto attempts = tracker.filteredAttempts(tail);
    PULSE_EQ(attempts.size(), std::size_t{2}); // unassisted ts 3000 and 4000; assisted 5000 excluded
    PULSE_EQ(attempts.front().timestampMs, std::int64_t{3000});
    PULSE_EQ(attempts.back().timestampMs, std::int64_t{4000});
    PULSE_EQ(tracker.filteredClicks(tail).size(), std::size_t{1}); // ts 3500
    PULSE_EQ(tracker.filteredTiming(tail).size(), std::size_t{1}); // ts 3000
}

PULSE_TEST(retention_caps) {
    StatsTracker tracker(StatsLimits{3, 2, 2});
    for (std::uint64_t i = 1; i <= 5; ++i) {
        PULSE_CHECK(tracker.appendAttempt(makeAttempt(i, static_cast<std::int64_t>(i * 1000), 10.0 * static_cast<double>(i), 500.0)));
    }
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(100, 9000, 99.0, 500.0))); // sixth unassisted append
    const Dataset& unassisted = tracker.dataset(Bucket::Unassisted);
    PULSE_EQ(unassisted.attempts.size(), std::size_t{3});
    PULSE_EQ(unassisted.droppedAttempts, std::size_t{3});
    PULSE_EQ(unassisted.attempts[0].id, std::uint64_t{4});
    PULSE_EQ(unassisted.attempts[1].id, std::uint64_t{5});
    PULSE_EQ(unassisted.attempts[2].id, std::uint64_t{100});
    PULSE_EQ(tracker.limits().maxAttemptsPerBucket, std::size_t{3});
    PULSE_EQ(tracker.dataset(Bucket::Assisted).attempts.size(), std::size_t{0});

    for (std::uint64_t i = 1; i <= 3; ++i) {
        AttemptRecord assisted = makeAttempt(200 + i, static_cast<std::int64_t>(i * 1000), 50.0, 500.0);
        assisted.assisted = true;
        PULSE_CHECK(tracker.appendAttempt(assisted));
    }
    const Dataset& assisted = tracker.dataset(Bucket::Assisted);
    PULSE_EQ(assisted.attempts.size(), std::size_t{3});
    PULSE_EQ(assisted.attempts[0].id, std::uint64_t{201});
    PULSE_EQ(assisted.attempts[2].id, std::uint64_t{203});
    PULSE_EQ(assisted.droppedAttempts, std::size_t{0});

    for (int i = 1; i <= 3; ++i) {
        PULSE_CHECK(tracker.appendClickRecord(makeClick(static_cast<std::int64_t>(i * 1000), static_cast<double>(i))));
        PULSE_CHECK(tracker.appendTimingRecord(makeTiming(static_cast<std::int64_t>(i * 1000), static_cast<double>(i * 5))));
    }
    PULSE_EQ(tracker.retainedClickRecords(Bucket::Unassisted), std::size_t{2});
    PULSE_EQ(tracker.dataset(Bucket::Unassisted).droppedClickRecords, std::size_t{1});
    PULSE_NEAR(tracker.dataset(Bucket::Unassisted).clicks[0].cps, 2.0, 1e-9);
    PULSE_NEAR(tracker.dataset(Bucket::Unassisted).clicks[1].cps, 3.0, 1e-9);
    PULSE_EQ(tracker.retainedTimingRecords(Bucket::Unassisted), std::size_t{2});
    PULSE_EQ(tracker.dataset(Bucket::Unassisted).droppedTimingRecords, std::size_t{1});
    PULSE_NEAR(tracker.dataset(Bucket::Unassisted).timing[0].offsetMs, 10.0, 1e-9);
    PULSE_NEAR(tracker.dataset(Bucket::Unassisted).timing[1].offsetMs, 15.0, 1e-9);

    // clear() touches one bucket and resets its drop counters.
    tracker.clear(Bucket::Unassisted);
    PULSE_EQ(tracker.retainedAttempts(Bucket::Unassisted), std::size_t{0});
    PULSE_EQ(tracker.dataset(Bucket::Unassisted).droppedAttempts, std::size_t{0});
    PULSE_EQ(tracker.retainedAttempts(Bucket::Assisted), std::size_t{3});
    tracker.clearAll();
    PULSE_EQ(tracker.retainedAttempts(Bucket::Assisted), std::size_t{0});

    // Degenerate limits clamp to at least one record.
    StatsTracker clamped(StatsLimits{0, 0, 0});
    PULSE_EQ(clamped.limits().maxAttemptsPerBucket, std::size_t{1});
    PULSE_EQ(clamped.limits().maxClickRecordsPerBucket, std::size_t{1});
    PULSE_EQ(clamped.limits().maxTimingRecordsPerBucket, std::size_t{1});
    PULSE_CHECK(clamped.appendAttempt(makeAttempt(1, 1000, 10.0, 100.0)));
    PULSE_CHECK(clamped.appendAttempt(makeAttempt(2, 2000, 20.0, 100.0)));
    PULSE_EQ(clamped.retainedAttempts(Bucket::Unassisted), std::size_t{1});
    PULSE_EQ(clamped.dataset(Bucket::Unassisted).attempts[0].id, std::uint64_t{2});
    PULSE_EQ(clamped.dataset(Bucket::Unassisted).droppedAttempts, std::size_t{1});
}

PULSE_TEST(heatmap_buckets) {
    PULSE_EQ(deathBucketIndex(-5.0), std::size_t{0});
    PULSE_EQ(deathBucketIndex(0.0), std::size_t{0});
    PULSE_EQ(deathBucketIndex(4.999), std::size_t{0});
    PULSE_EQ(deathBucketIndex(5.0), std::size_t{1});
    PULSE_EQ(deathBucketIndex(34.9), std::size_t{6});
    PULSE_EQ(deathBucketIndex(35.0), std::size_t{7});
    PULSE_EQ(deathBucketIndex(95.0), std::size_t{19});
    PULSE_EQ(deathBucketIndex(99.999), std::size_t{19});
    PULSE_EQ(deathBucketIndex(100.0), std::size_t{19});
    PULSE_NEAR(deathBucketLowerPercent(7), 35.0, 1e-9);
    PULSE_NEAR(deathBucketUpperPercent(7), 40.0, 1e-9);
    PULSE_NEAR(deathBucketUpperPercent(19), 100.0, 1e-9);
    PULSE_EQ(deathBucketLabel(0), std::string("0-5%"));
    PULSE_EQ(deathBucketLabel(19), std::string("95-100%"));

    StatsTracker tracker;
    const double percents[] = {2.0, 3.5, 4.0, 37.0, 97.0, 100.0, 100.0};
    for (std::uint64_t i = 0; i < 7; ++i) {
        PULSE_CHECK(tracker.appendAttempt(makeAttempt(i + 1, static_cast<std::int64_t>((i + 1) * 1000), percents[i], 1000.0)));
    }
    const Summary s = tracker.summarize(StatsFilter{});
    PULSE_EQ(s.totalAttempts, std::size_t{7});
    PULSE_EQ(s.completions, std::size_t{2});
    PULSE_EQ(s.deathsByBucket.totalDeaths, std::size_t{5});
    PULSE_EQ(s.deathsByBucket.counts[0], 3u);
    PULSE_EQ(s.deathsByBucket.counts[7], 1u);
    PULSE_EQ(s.deathsByBucket.counts[19], 1u);
    PULSE_EQ(s.deathsByBucket.topBucket, std::size_t{0});
    PULSE_NEAR(s.deathsByBucket.topShare, 0.6, 1e-9);
    PULSE_NEAR(s.deathsByBucket.shares[0], 0.6, 1e-9);
    PULSE_NEAR(s.deathsByBucket.shares[7], 0.2, 1e-9);

    const Heatmap heat = buildHeatmap(s.deathsByBucket);
    PULSE_EQ(heat.label, std::string("Deaths by progress"));
    PULSE_EQ(heat.totalDeaths, std::size_t{5});
    PULSE_EQ(heat.cells.size(), kDeathBucketCount);
    PULSE_EQ(heat.cells[0].count, std::size_t{3});
    PULSE_NEAR(heat.cells[0].share, 0.6, 1e-9);
    PULSE_NEAR(heat.cells[0].intensity, 1.0, 1e-9);
    PULSE_NEAR(heat.cells[0].startPercent, 0.0, 1e-9);
    PULSE_NEAR(heat.cells[0].endPercent, 5.0, 1e-9);
    PULSE_EQ(heat.cells[7].count, std::size_t{1});
    PULSE_NEAR(heat.cells[7].intensity, 1.0 / 3.0, 1e-9);
    PULSE_EQ(heat.cells[19].count, std::size_t{1});
    PULSE_NEAR(heat.cells[19].intensity, 1.0 / 3.0, 1e-9);
    PULSE_EQ(heat.cells[5].count, std::size_t{0});
    PULSE_NEAR(heat.cells[5].intensity, 0.0, 1e-9);

    // Empty distribution stays empty and finite.
    const DeathDistribution empty;
    const Heatmap emptyHeat = buildHeatmap(empty, "Empty");
    PULSE_EQ(emptyHeat.label, std::string("Empty"));
    PULSE_EQ(emptyHeat.totalDeaths, std::size_t{0});
    PULSE_EQ(emptyHeat.cells.size(), kDeathBucketCount);
    for (const auto& cell : emptyHeat.cells) {
        PULSE_EQ(cell.count, std::size_t{0});
        PULSE_NEAR(cell.intensity, 0.0, 1e-9);
    }

    // JSON export parses and carries every bucket.
    auto parsed = json::parse(heatmapToJsonString(heat, 2));
    PULSE_CHECK(static_cast<bool>(parsed));
    const json::Value& root = *parsed.value;
    PULSE_EQ(root.at("label").asString(), std::string("Deaths by progress"));
    PULSE_EQ(root.at("totalDeaths").asInt(), 5);
    PULSE_EQ(root.at("cells").size(), kDeathBucketCount);
    PULSE_EQ(root.at("cells")[0].at("count").asInt(), 3);
    PULSE_NEAR(root.at("cells")[7].at("intensity").asNumber(), 1.0 / 3.0, 1e-9);
}

PULSE_TEST(completion_confidence) {
    // Exactly 10 attempts, 5 completions: textbook Wilson 95% interval.
    StatsTracker tracker;
    for (int i = 1; i <= 10; ++i) {
        const double percent = i <= 5 ? 100.0 : 50.0;
        PULSE_CHECK(tracker.appendAttempt(makeAttempt(static_cast<std::uint64_t>(i), static_cast<std::int64_t>(i * 1000), percent, 1000.0)));
    }
    StatsFilter filter;
    const CompletionEstimate est = tracker.estimateCompletion(filter);
    PULSE_CHECK(est.available);
    PULSE_EQ(est.attempts, std::size_t{10});
    PULSE_EQ(est.completions, std::size_t{5});
    PULSE_NEAR(est.probability, 0.5, 1e-12);
    PULSE_NEAR(est.confidence, 0.95, 1e-12);
    PULSE_EQ(est.minimumSamples, std::size_t{10});
    PULSE_NEAR(est.lowerBound, 0.236593, 4e-4);
    PULSE_NEAR(est.upperBound, 0.763407, 4e-4);
    PULSE_CHECK(est.lowerBound < est.probability && est.probability < est.upperBound);
    PULSE_CHECK(est.warning.empty());

    // Summary embeds the same estimate.
    const Summary s = tracker.summarize(filter);
    PULSE_CHECK(s.completion.available);
    PULSE_NEAR(s.completion.probability, 0.5, 1e-12);
    PULSE_NEAR(s.completion.lowerBound, est.lowerBound, 1e-12);

    // Confidence levels: supported values are matched to the nearest of 0.90/0.95/0.99.
    const CompletionEstimate c90 = tracker.estimateCompletion(filter, 10, 0.90);
    PULSE_NEAR(c90.confidence, 0.90, 1e-12);
    PULSE_CHECK(c90.lowerBound > est.lowerBound && c90.lowerBound < 0.5); // narrower interval at lower confidence
    PULSE_CHECK(c90.upperBound < est.upperBound && c90.upperBound > 0.5);
    const CompletionEstimate c99 = tracker.estimateCompletion(filter, 10, 0.99);
    PULSE_NEAR(c99.confidence, 0.99, 1e-12);
    PULSE_CHECK(c99.lowerBound < est.lowerBound);
    PULSE_CHECK(c99.upperBound > est.upperBound);
    const CompletionEstimate nearest = tracker.estimateCompletion(filter, 10, 0.70);
    PULSE_NEAR(nearest.confidence, 0.90, 1e-12);

    // Extreme rates stay inside [0, 1].
    StatsFilter onlyCompletions;
    StatsTracker wins;
    for (int i = 1; i <= 10; ++i) {
        PULSE_CHECK(wins.appendAttempt(makeAttempt(static_cast<std::uint64_t>(i), static_cast<std::int64_t>(i * 1000), 100.0, 1000.0)));
    }
    const CompletionEstimate perfect = wins.estimateCompletion(onlyCompletions);
    PULSE_CHECK(perfect.available);
    PULSE_NEAR(perfect.probability, 1.0, 1e-12);
    PULSE_NEAR(perfect.upperBound, 1.0, 1e-12);
    PULSE_CHECK(perfect.lowerBound > 0.6 && perfect.lowerBound < 1.0);

    StatsTracker losses;
    for (int i = 1; i <= 10; ++i) {
        PULSE_CHECK(losses.appendAttempt(makeAttempt(static_cast<std::uint64_t>(i), static_cast<std::int64_t>(i * 1000), 10.0, 1000.0)));
    }
    const CompletionEstimate zero = losses.estimateCompletion(onlyCompletions);
    PULSE_CHECK(zero.available);
    PULSE_NEAR(zero.probability, 0.0, 1e-12);
    PULSE_NEAR(zero.lowerBound, 0.0, 1e-12);
    PULSE_CHECK(zero.upperBound > 0.0 && zero.upperBound < 0.4);

    // Small samples: estimate withheld, explicit warning, counts still reported.
    StatsTracker small;
    for (int i = 1; i <= 4; ++i) {
        const double percent = i <= 2 ? 100.0 : 40.0;
        PULSE_CHECK(small.appendAttempt(makeAttempt(static_cast<std::uint64_t>(i), static_cast<std::int64_t>(i * 1000), percent, 500.0)));
    }
    const CompletionEstimate withheld = small.estimateCompletion(filter);
    PULSE_CHECK(!withheld.available);
    PULSE_EQ(withheld.attempts, std::size_t{4});
    PULSE_EQ(withheld.completions, std::size_t{2});
    PULSE_NEAR(withheld.probability, 0.0, 1e-12);
    PULSE_NEAR(withheld.lowerBound, 0.0, 1e-12);
    PULSE_NEAR(withheld.upperBound, 0.0, 1e-12);
    PULSE_EQ(withheld.minimumSamples, std::size_t{10});
    PULSE_CHECK(withheld.warning.find("Small sample") != std::string::npos);
    PULSE_CHECK(withheld.warning.find("4") != std::string::npos);
    PULSE_CHECK(!small.summarize(filter).completion.available);

    // Custom threshold: available once the sample reaches the floor.
    const CompletionEstimate custom = small.estimateCompletion(filter, 4, 0.95);
    PULSE_CHECK(custom.available);
    PULSE_NEAR(custom.probability, 0.5, 1e-12);
    PULSE_CHECK(custom.lowerBound < 0.5 && custom.upperBound > 0.5);
    PULSE_CHECK(custom.warning.empty());
    PULSE_CHECK(!small.estimateCompletion(filter, 5, 0.95).available);

    // Empty sample always warns.
    StatsTracker empty;
    const CompletionEstimate none = empty.estimateCompletion(filter);
    PULSE_CHECK(!none.available);
    PULSE_CHECK(!none.warning.empty());
    PULSE_EQ(none.attempts, std::size_t{0});
}

PULSE_TEST(series_downsampling) {
    GraphSeries big;
    big.label = "big";
    big.xLabel = "i";
    big.yLabel = "v";
    for (int i = 0; i < 1000; ++i) {
        big.points.push_back(Point{static_cast<double>(i), std::sin(i * 0.37) * 50.0 + i * 0.05});
        big.categories.push_back("c" + std::to_string(i));
    }

    // LTTB: exact target size, endpoints preserved, strictly increasing x, aligned categories.
    const GraphSeries lttb = downsample(big, 50, DownsampleMethod::Lttb);
    PULSE_EQ(lttb.points.size(), std::size_t{50});
    PULSE_EQ(lttb.label, std::string("big"));
    PULSE_EQ(lttb.xLabel, std::string("i"));
    PULSE_EQ(lttb.yLabel, std::string("v"));
    PULSE_EQ(lttb.points.front().x, big.points.front().x);
    PULSE_EQ(lttb.points.back().x, big.points.back().x);
    PULSE_EQ(lttb.points.front().y, big.points.front().y);
    PULSE_EQ(lttb.points.back().y, big.points.back().y);
    PULSE_EQ(lttb.categories.size(), std::size_t{50});
    PULSE_EQ(lttb.categories.front(), std::string("c0"));
    PULSE_EQ(lttb.categories.back(), std::string("c999"));
    for (std::size_t i = 0; i < lttb.points.size(); ++i) {
        PULSE_CHECK(lttb.points[i].x > (i == 0 ? -1.0 : lttb.points[i - 1].x));
        PULSE_CHECK(lttb.points[i].x >= 0.0 && lttb.points[i].x <= 999.0);
        PULSE_EQ(lttb.categories[i], "c" + std::to_string(static_cast<int>(lttb.points[i].x)));
    }
    PULSE_CHECK(downsample(big, 50, DownsampleMethod::Lttb) == lttb); // deterministic

    // Degenerate targets.
    const GraphSeries zero = downsample(big, 0, DownsampleMethod::Lttb);
    PULSE_CHECK(zero.points.empty());
    PULSE_EQ(zero.label, std::string("big"));
    const GraphSeries one = downsample(big, 1, DownsampleMethod::Lttb);
    PULSE_EQ(one.points.size(), std::size_t{1});
    PULSE_EQ(one.points[0].x, 0.0);
    PULSE_EQ(one.categories.size(), std::size_t{1});
    PULSE_EQ(one.categories[0], std::string("c0"));
    const GraphSeries two = downsample(big, 2, DownsampleMethod::Lttb);
    PULSE_EQ(two.points.size(), std::size_t{2});
    PULSE_EQ(two.points[0].x, 0.0);
    PULSE_EQ(two.points[1].x, 999.0);
    PULSE_EQ(two.categories[0], std::string("c0"));
    PULSE_EQ(two.categories[1], std::string("c999"));

    // No reduction needed: exact copy.
    PULSE_CHECK(downsample(big, 1000, DownsampleMethod::Lttb) == big);
    PULSE_CHECK(downsample(big, 5000, DownsampleMethod::BucketAverage) == big);

    // Small LTTB case: 5 points down to 4 keeps endpoints and one interior point.
    GraphSeries small;
    small.label = "small";
    for (int i = 0; i < 5; ++i) small.points.push_back(Point{static_cast<double>(i), static_cast<double>(i * i)});
    const GraphSeries smallDown = downsample(small, 4, DownsampleMethod::Lttb);
    PULSE_EQ(smallDown.points.size(), std::size_t{4});
    PULSE_EQ(smallDown.points.front().x, 0.0);
    PULSE_EQ(smallDown.points.back().x, 4.0);

    // BucketAverage: 11 points -> 4 near-equal buckets of sizes 3, 3, 3, 2.
    GraphSeries linear;
    linear.label = "linear";
    for (int i = 0; i <= 10; ++i) linear.points.push_back(Point{static_cast<double>(i), static_cast<double>(i)});
    const GraphSeries avg = downsample(linear, 4, DownsampleMethod::BucketAverage);
    PULSE_EQ(avg.points.size(), std::size_t{4});
    PULSE_NEAR(avg.points[0].x, 1.0, 1e-12);
    PULSE_NEAR(avg.points[0].y, 1.0, 1e-12);
    PULSE_NEAR(avg.points[1].x, 4.0, 1e-12);
    PULSE_NEAR(avg.points[1].y, 4.0, 1e-12);
    PULSE_NEAR(avg.points[2].x, 7.0, 1e-12);
    PULSE_NEAR(avg.points[2].y, 7.0, 1e-12);
    PULSE_NEAR(avg.points[3].x, 9.5, 1e-12);
    PULSE_NEAR(avg.points[3].y, 9.5, 1e-12);
    PULSE_CHECK(avg.categories.empty());
    PULSE_CHECK(downsample(linear, 4, DownsampleMethod::BucketAverage) == avg);

    const GraphSeries avgOne = downsample(linear, 1, DownsampleMethod::BucketAverage);
    PULSE_EQ(avgOne.points.size(), std::size_t{1});
    PULSE_NEAR(avgOne.points[0].x, 5.0, 1e-12);
    PULSE_NEAR(avgOne.points[0].y, 5.0, 1e-12);
    const GraphSeries avgZero = downsample(linear, 0, DownsampleMethod::BucketAverage);
    PULSE_CHECK(avgZero.points.empty());
}

PULSE_TEST(visualization_builders) {
    StatsTracker tracker;
    constexpr std::int64_t kDay = 86400000;
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(1, 0, 50.0, 1000.0, "lvl", "Lvl", GameMode::Cube)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(2, 3600000, 100.0, 2000.0, "lvl", "Lvl", GameMode::Cube)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(3, 1 * kDay, 40.0, 3000.0, "lvl", "Lvl", GameMode::Ship)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(4, 9 * kDay, 60.0, 4000.0, "lvl", "Lvl", GameMode::Cube)));
    PULSE_CHECK(tracker.appendAttempt(makeAttempt(5, 32 * kDay, 30.0, 5000.0, "lvl", "Lvl", GameMode::Cube)));
    StatsFilter filter;

    // Progress over attempts: chronological x = 1..5.
    const GraphSeries progress = buildProgressSeries(tracker, filter);
    PULSE_EQ(progress.label, std::string("Progress over attempts"));
    PULSE_EQ(progress.xLabel, std::string("attempt"));
    PULSE_EQ(progress.yLabel, std::string("percent"));
    PULSE_EQ(progress.points.size(), std::size_t{5});
    const double expectedProgress[] = {50.0, 100.0, 40.0, 60.0, 30.0};
    for (std::size_t i = 0; i < 5; ++i) {
        PULSE_NEAR(progress.points[i].x, static_cast<double>(i + 1), 1e-12);
        PULSE_NEAR(progress.points[i].y, expectedProgress[i], 1e-12);
    }
    PULSE_CHECK(progress.categories.empty());

    // Gamemode comparisons: Cube (4 attempts, avg 60, best 100, 12 s), Ship (1, 40, 40, 3 s).
    const GraphSeries avgModes = buildGamemodeComparison(tracker, filter);
    PULSE_EQ(avgModes.label, std::string("Gamemode average percent"));
    PULSE_EQ(avgModes.yLabel, std::string("percent"));
    PULSE_EQ(avgModes.points.size(), std::size_t{2});
    PULSE_NEAR(avgModes.points[0].x, 1.0, 1e-12);
    PULSE_NEAR(avgModes.points[0].y, 60.0, 1e-12);
    PULSE_NEAR(avgModes.points[1].x, 2.0, 1e-12);
    PULSE_NEAR(avgModes.points[1].y, 40.0, 1e-12);
    PULSE_EQ(avgModes.categories.size(), std::size_t{2});
    PULSE_EQ(avgModes.categories[0], std::string("Cube"));
    PULSE_EQ(avgModes.categories[1], std::string("Ship"));

    const GraphSeries modeAttempts = buildGamemodeComparison(tracker, filter, GamemodeMetric::Attempts);
    PULSE_EQ(modeAttempts.label, std::string("Gamemode attempts"));
    PULSE_EQ(modeAttempts.points.size(), std::size_t{2});
    PULSE_NEAR(modeAttempts.points[0].y, 4.0, 1e-12);
    PULSE_NEAR(modeAttempts.points[1].y, 1.0, 1e-12);

    const GraphSeries modeBest = buildGamemodeComparison(tracker, filter, GamemodeMetric::BestPercent, "Custom");
    PULSE_EQ(modeBest.label, std::string("Custom"));
    PULSE_NEAR(modeBest.points[0].y, 100.0, 1e-12);
    PULSE_NEAR(modeBest.points[1].y, 40.0, 1e-12);

    const GraphSeries modeTime = buildGamemodeComparison(tracker, filter, GamemodeMetric::TotalDurationMs);
    PULSE_NEAR(modeTime.points[0].y, 12000.0, 1e-12);
    PULSE_NEAR(modeTime.points[1].y, 3000.0, 1e-12);

    // Daily activity: day 0..32 zero-filled (33 points).
    const GraphSeries daily = buildActivitySeries(tracker, filter, ActivityGranularity::Daily);
    PULSE_EQ(daily.label, std::string("Daily attempts"));
    PULSE_EQ(daily.points.size(), std::size_t{33});
    PULSE_EQ(daily.categories.size(), std::size_t{33});
    PULSE_NEAR(daily.points[0].x, 0.0, 1e-12);
    PULSE_NEAR(daily.points[0].y, 2.0, 1e-12);
    PULSE_NEAR(daily.points[1].y, 1.0, 1e-12);
    PULSE_NEAR(daily.points[2].y, 0.0, 1e-12);
    PULSE_NEAR(daily.points[9].y, 1.0, 1e-12);
    PULSE_NEAR(daily.points[32].x, 32.0, 1e-12);
    PULSE_NEAR(daily.points[32].y, 1.0, 1e-12);
    PULSE_EQ(daily.categories[0], std::string("1970-01-01"));
    PULSE_EQ(daily.categories[9], std::string("1970-01-10"));
    PULSE_EQ(daily.categories[32], std::string("1970-02-02"));
    double dailyTotal = 0.0;
    for (const auto& point : daily.points) dailyTotal += point.y;
    PULSE_NEAR(dailyTotal, 5.0, 1e-12);

    // Weekly activity: Monday-start weeks; weeks 0, 1, 5 occupied, gaps zero-filled.
    const GraphSeries weekly = buildActivitySeries(tracker, filter, ActivityGranularity::Weekly);
    PULSE_EQ(weekly.label, std::string("Weekly attempts"));
    PULSE_EQ(weekly.points.size(), std::size_t{6});
    const double expectedWeekly[] = {3.0, 1.0, 0.0, 0.0, 0.0, 1.0};
    for (std::size_t i = 0; i < 6; ++i) {
        PULSE_NEAR(weekly.points[i].x, static_cast<double>(i), 1e-12);
        PULSE_NEAR(weekly.points[i].y, expectedWeekly[i], 1e-12);
    }
    PULSE_EQ(weekly.categories[0], std::string("1969-12-29"));
    PULSE_EQ(weekly.categories[1], std::string("1970-01-05"));
    PULSE_EQ(weekly.categories[5], std::string("1970-02-02"));

    // Monthly activity: Jan 1970 = 4 attempts, Feb 1970 = 1 attempt.
    const GraphSeries monthly = buildActivitySeries(tracker, filter, ActivityGranularity::Monthly);
    PULSE_EQ(monthly.label, std::string("Monthly attempts"));
    PULSE_EQ(monthly.points.size(), std::size_t{2});
    PULSE_NEAR(monthly.points[0].x, 1970.0 * 12.0, 1e-9);
    PULSE_NEAR(monthly.points[0].y, 4.0, 1e-12);
    PULSE_NEAR(monthly.points[1].x, 1970.0 * 12.0 + 1.0, 1e-9);
    PULSE_NEAR(monthly.points[1].y, 1.0, 1e-12);
    PULSE_EQ(monthly.categories[0], std::string("1970-01"));
    PULSE_EQ(monthly.categories[1], std::string("1970-02"));

    // Empty tracker yields empty labeled series.
    StatsTracker empty;
    const GraphSeries emptyDaily = buildActivitySeries(empty, filter, ActivityGranularity::Daily);
    PULSE_CHECK(emptyDaily.points.empty());
    PULSE_EQ(emptyDaily.label, std::string("Daily attempts"));

    // CPS timeline sorts samples by timestamp.
    StatsTracker cpsTracker;
    PULSE_CHECK(cpsTracker.appendClickRecord(makeClick(3000, 6.0)));
    PULSE_CHECK(cpsTracker.appendClickRecord(makeClick(500, 9.0)));
    PULSE_CHECK(cpsTracker.appendClickRecord(makeClick(1000, 4.0)));
    const GraphSeries cps = buildCpsTimeline(cpsTracker, filter);
    PULSE_EQ(cps.points.size(), std::size_t{3});
    PULSE_NEAR(cps.points[0].x, 500.0, 1e-12);
    PULSE_NEAR(cps.points[0].y, 9.0, 1e-12);
    PULSE_NEAR(cps.points[1].x, 1000.0, 1e-12);
    PULSE_NEAR(cps.points[1].y, 4.0, 1e-12);
    PULSE_NEAR(cps.points[2].x, 3000.0, 1e-12);
    PULSE_NEAR(cps.points[2].y, 6.0, 1e-12);
    PULSE_EQ(cps.label, std::string("CPS over time"));

    // Timing histogram: 10 ms bins centred on k*10 + 5 ms, K = 3 so 6 points.
    StatsTracker histTracker;
    const double offsets[] = {-12.0, -3.0, 0.0, 4.0, 8.0, 15.0, 22.0};
    for (std::size_t i = 0; i < 7; ++i) {
        PULSE_CHECK(histTracker.appendTimingRecord(makeTiming(static_cast<std::int64_t>((i + 1) * 1000), offsets[i])));
    }
    const GraphSeries hist = buildTimingHistogram(histTracker, filter, 10.0);
    PULSE_EQ(hist.label, std::string("Timing offsets"));
    PULSE_EQ(hist.points.size(), std::size_t{6});
    const double expectedX[] = {-25.0, -15.0, -5.0, 5.0, 15.0, 25.0};
    const double expectedY[] = {0.0, 1.0, 1.0, 3.0, 1.0, 1.0};
    for (std::size_t i = 0; i < 6; ++i) {
        PULSE_NEAR(hist.points[i].x, expectedX[i], 1e-12);
        PULSE_NEAR(hist.points[i].y, expectedY[i], 1e-12);
    }
    // Empty timing gives an empty histogram; invalid bin width falls back to 10 ms.
    PULSE_CHECK(buildTimingHistogram(empty, filter).points.empty());
    const GraphSeries fallback = buildTimingHistogram(histTracker, filter, 0.0);
    PULSE_EQ(fallback.points.size(), std::size_t{6});
    PULSE_NEAR(fallback.points[3].y, 3.0, 1e-12);

    // Rolling consistency, window 3: only the last window is spread out.
    StatsTracker consistencyTracker;
    PULSE_CHECK(consistencyTracker.appendTimingRecord(makeTiming(1000, 0.0)));
    PULSE_CHECK(consistencyTracker.appendTimingRecord(makeTiming(2000, 0.0)));
    PULSE_CHECK(consistencyTracker.appendTimingRecord(makeTiming(3000, 0.0)));
    PULSE_CHECK(consistencyTracker.appendTimingRecord(makeTiming(4000, 100.0)));
    const GraphSeries consistency = buildConsistencySeries(consistencyTracker, filter, 3);
    PULSE_EQ(consistency.label, std::string("Timing consistency"));
    PULSE_EQ(consistency.points.size(), std::size_t{4});
    PULSE_NEAR(consistency.points[0].y, 1.0, 1e-12);
    PULSE_NEAR(consistency.points[1].y, 1.0, 1e-12);
    PULSE_NEAR(consistency.points[2].y, 1.0, 1e-12);
    // Window [0, 0, 100]: population stddev = sqrt(2222.2222) = 47.140452 ms.
    PULSE_NEAR(consistency.points[3].y, 1.0 - std::sqrt(2222.222222222222) / 100.0, 1e-9);
    PULSE_NEAR(consistency.points[3].x, 4.0, 1e-12);
    PULSE_CHECK(buildConsistencySeries(empty, filter).points.empty());

    // ASCII rendering is deterministic and structurally stable.
    const std::string ascii = graphSeriesToAscii(progress, 20, 4);
    PULSE_CHECK(ascii.find("Progress over attempts") != std::string::npos);
    PULSE_CHECK(ascii.find("#") != std::string::npos);
    PULSE_EQ(countLines(ascii), std::size_t{8}); // label + range + 4 rows + axis + note
    PULSE_EQ(graphSeriesToAscii(progress, 20, 4), ascii);
    std::size_t rowCount = 0;
    std::size_t start = 0;
    while (start < ascii.size()) {
        const std::size_t end = ascii.find('\n', start);
        if (end == std::string::npos) break;
        const std::string line = ascii.substr(start, end - start);
        if (!line.empty() && line.front() == '|') {
            PULSE_EQ(line.size(), std::size_t{7}); // '|' + 5 columns + '|'
            ++rowCount;
        }
        start = end + 1;
    }
    PULSE_EQ(rowCount, std::size_t{4});
    const GraphSeries emptySeries{"empty", "", "", {}, {}};
    PULSE_CHECK(graphSeriesToAscii(emptySeries).find("(no data)") != std::string::npos);

    // JSON series export parses and matches the series.
    auto parsed = json::parse(graphSeriesToJsonString(avgModes, 2));
    PULSE_CHECK(static_cast<bool>(parsed));
    const json::Value& root = *parsed.value;
    PULSE_EQ(root.at("label").asString(), std::string("Gamemode average percent"));
    PULSE_EQ(root.at("xLabel").asString(), std::string("gamemode"));
    PULSE_EQ(root.at("yLabel").asString(), std::string("percent"));
    PULSE_EQ(root.at("points").size(), std::size_t{2});
    PULSE_NEAR(root.at("points")[0].at("y").asNumber(), 60.0, 1e-12);
    PULSE_EQ(root.at("categories").size(), std::size_t{2});
    PULSE_EQ(root.at("categories")[1].asString(), std::string("Ship"));
    PULSE_EQ(graphSeriesToJsonString(avgModes, 2), graphSeriesToJsonString(avgModes, 2));
}

PULSE_TEST(recommendations_rules) {
    RecommendationEngine engine;

    // --- death-bucket rule.
    Summary deaths = makeBaseSummary();
    deaths.totalAttempts = 20;
    deaths.deaths = 12;
    deaths.bestPercent = 88.0;
    deaths.deathsByBucket.totalDeaths = 12;
    deaths.deathsByBucket.counts[7] = 6;  // 35-40%: label "35-40%"
    deaths.deathsByBucket.counts[12] = 3; // 60-65%
    deaths.deathsByBucket.counts[19] = 3;
    deaths.deathsByBucket.topBucket = 7;
    deaths.deathsByBucket.topShare = 0.5;
    auto list = engine.generate(deaths);
    const Recommendation* deathRec = findRecommendation(list, "death-bucket");
    PULSE_CHECK(deathRec != nullptr);
    PULSE_EQ(deathRec->sampleSize, std::size_t{12});
    PULSE_CHECK(deathRec->title.find("35-40%") != std::string::npos);
    PULSE_CHECK(deathRec->reason.find("35%") != std::string::npos && deathRec->reason.find("40%") != std::string::npos);
    PULSE_CHECK(anyEvidenceContains(*deathRec, "6 deaths"));
    PULSE_CHECK(anyEvidenceContains(*deathRec, "50.0%"));
    PULSE_CHECK(deathRec->suggestedModule == SuggestedModule::Practice);
    PULSE_CHECK(deathRec->mode == TrainingMode::Practice);
    PULSE_CHECK(deathRec->confidence > 0.0 && deathRec->confidence <= 1.0);
    PULSE_CHECK(deathRec->score > 0.0 && deathRec->score <= 1.0);
    PULSE_CHECK(deathRec->priority == RecommendationPriority::Medium);
    PULSE_EQ(std::string(suggestedModuleName(deathRec->suggestedModule)), std::string("practice"));
    PULSE_EQ(std::string(trainingModeName(deathRec->mode)), std::string("practice"));

    // Evidence changes: moving the hot bucket moves the recommendation text.
    Summary moved = deaths;
    moved.deathsByBucket.counts[7] = 2;
    moved.deathsByBucket.counts[12] = 7;
    moved.deathsByBucket.topBucket = 12;
    moved.deathsByBucket.topShare = 7.0 / 12.0;
    auto movedList = engine.generate(moved);
    const Recommendation* movedRec = findRecommendation(movedList, "death-bucket");
    PULSE_CHECK(movedRec != nullptr);
    PULSE_CHECK(movedRec->title.find("60-65%") != std::string::npos);
    PULSE_CHECK(movedRec->title != deathRec->title);
    PULSE_CHECK(movedRec->score > deathRec->score);

    // Small sample: silent below minAttempts.
    Summary smallDeath = deaths;
    smallDeath.deathsByBucket.totalDeaths = 4;
    smallDeath.deathsByBucket.counts[7] = 4;
    smallDeath.deathsByBucket.topShare = 1.0;
    PULSE_CHECK(findRecommendation(engine.generate(smallDeath), "death-bucket") == nullptr);
    RecommendationConfig lowFloor;
    lowFloor.minAttempts = 2;
    RecommendationEngine eager(lowFloor);
    PULSE_CHECK(findRecommendation(eager.generate(smallDeath), "death-bucket") != nullptr);

    // Diffuse deaths below share threshold: silent.
    Summary diffuse = deaths;
    diffuse.deathsByBucket.topShare = 0.20;
    PULSE_CHECK(findRecommendation(engine.generate(diffuse), "death-bucket") == nullptr);

    // --- weakest-gamemode rule.
    Summary modes = makeBaseSummary();
    auto& cube = modes.gamemodes[static_cast<std::size_t>(GameMode::Cube)];
    cube.attempts = 15;
    cube.averagePercent = 80.0;
    cube.completionRate = 0.4;
    cube.bestPercent = 100.0;
    auto& wave = modes.gamemodes[static_cast<std::size_t>(GameMode::Wave)];
    wave.attempts = 8;
    wave.averagePercent = 45.0;
    wave.completionRate = 0.1;
    wave.bestPercent = 70.0;
    auto& ship = modes.gamemodes[static_cast<std::size_t>(GameMode::Ship)];
    ship.attempts = 2; // below the per-mode floor of 3: ignored
    ship.averagePercent = 10.0;
    auto modeList = engine.generate(modes);
    const Recommendation* weakRec = findRecommendation(modeList, "weakest-gamemode");
    PULSE_CHECK(weakRec != nullptr);
    PULSE_EQ(weakRec->sampleSize, std::size_t{8});
    PULSE_CHECK(weakRec->title.find("Wave") != std::string::npos);
    PULSE_CHECK(weakRec->reason.find("35.0") != std::string::npos);
    PULSE_CHECK(anyEvidenceContains(*weakRec, "45.0%"));
    PULSE_CHECK(anyEvidenceContains(*weakRec, "80.0%"));
    PULSE_CHECK(weakRec->suggestedModule == SuggestedModule::Practice);
    PULSE_CHECK(weakRec->mode == TrainingMode::Practice);

    // Raising the weak mode's sample above the floor makes it the weakest.
    Summary weakShip = modes;
    weakShip.gamemodes[static_cast<std::size_t>(GameMode::Ship)].attempts = 4;
    auto shipList = engine.generate(weakShip);
    const Recommendation* shipRec = findRecommendation(shipList, "weakest-gamemode");
    PULSE_CHECK(shipRec != nullptr);
    PULSE_CHECK(shipRec->title.find("Ship") != std::string::npos);

    // Narrow gap or single qualifying mode: silent.
    Summary closeModes = modes;
    closeModes.gamemodes[static_cast<std::size_t>(GameMode::Wave)].averagePercent = 75.0;
    PULSE_CHECK(findRecommendation(engine.generate(closeModes), "weakest-gamemode") == nullptr);
    Summary singleMode = modes;
    singleMode.gamemodes[static_cast<std::size_t>(GameMode::Wave)].attempts = 2;
    PULSE_CHECK(findRecommendation(engine.generate(singleMode), "weakest-gamemode") == nullptr);

    // --- timing bias rules.
    Summary early = makeBaseSummary();
    early.timing.sampleCount = 20;
    early.timing.earlyCount = 13;
    early.timing.earlyRatio = 0.65;
    early.timing.lateCount = 3;
    early.timing.lateRatio = 0.15;
    early.timing.onTimeCount = 4;
    early.timing.onTimeRatio = 0.20;
    early.timing.meanOffsetMs = -22.0;
    early.timing.meanAbsoluteOffsetMs = 26.0;
    early.timing.stddevMs = 12.0;
    early.timing.consistencyScore = 0.88;
    auto earlyList = engine.generate(early);
    const Recommendation* earlyRec = findRecommendation(earlyList, "timing-bias-early");
    PULSE_CHECK(earlyRec != nullptr);
    PULSE_CHECK(findRecommendation(earlyList, "timing-bias-late") == nullptr);
    PULSE_CHECK(findRecommendation(earlyList, "consistency-challenge") == nullptr);
    PULSE_EQ(earlyRec->sampleSize, std::size_t{20});
    PULSE_CHECK(earlyRec->suggestedModule == SuggestedModule::ClickSounds);
    PULSE_CHECK(earlyRec->mode == TrainingMode::InputTiming);
    PULSE_CHECK(anyEvidenceContains(*earlyRec, "13 of 20"));
    PULSE_CHECK(anyEvidenceContains(*earlyRec, "65.0%"));
    PULSE_CHECK(earlyRec->confidence > 0.7 && earlyRec->confidence < 0.9);
    PULSE_CHECK(earlyRec->priority == RecommendationPriority::High);

    Summary late = early;
    late.timing.earlyCount = 1;
    late.timing.earlyRatio = 0.05;
    late.timing.lateCount = 16;
    late.timing.lateRatio = 0.80;
    late.timing.onTimeCount = 3;
    late.timing.onTimeRatio = 0.15;
    late.timing.meanOffsetMs = 30.0;
    auto lateList = engine.generate(late);
    const Recommendation* lateRec = findRecommendation(lateList, "timing-bias-late");
    PULSE_CHECK(lateRec != nullptr);
    PULSE_CHECK(findRecommendation(lateList, "timing-bias-early") == nullptr);
    PULSE_CHECK(lateRec->suggestedModule == SuggestedModule::Replay);
    PULSE_CHECK(lateRec->mode == TrainingMode::ReplayReview);
    PULSE_CHECK(lateRec->score > earlyRec->score); // 0.80 vs 0.65 effect

    // Just below the bias ratio: silent.
    Summary borderline = early;
    borderline.timing.earlyRatio = 0.59;
    PULSE_CHECK(findRecommendation(engine.generate(borderline), "timing-bias-early") == nullptr);
    // Too few timing samples: every timing rule stays silent.
    Summary fewTiming = early;
    fewTiming.timing.sampleCount = 9;
    fewTiming.timing.earlyRatio = 0.95;
    fewTiming.timing.consistencyScore = 0.2;
    auto fewList = engine.generate(fewTiming);
    PULSE_CHECK(findRecommendation(fewList, "timing-bias-early") == nullptr);
    PULSE_CHECK(findRecommendation(fewList, "consistency-challenge") == nullptr);

    // --- consistency challenge rule.
    Summary noisy = makeBaseSummary();
    noisy.timing.sampleCount = 20;
    noisy.timing.earlyCount = 6;
    noisy.timing.earlyRatio = 0.30;
    noisy.timing.lateCount = 6;
    noisy.timing.lateRatio = 0.30;
    noisy.timing.onTimeCount = 8;
    noisy.timing.onTimeRatio = 0.40;
    noisy.timing.meanAbsoluteOffsetMs = 48.0;
    noisy.timing.stddevMs = 55.0;
    noisy.timing.consistencyScore = 0.45;
    auto noisyList = engine.generate(noisy);
    const Recommendation* consistentRec = findRecommendation(noisyList, "consistency-challenge");
    PULSE_CHECK(consistentRec != nullptr);
    PULSE_CHECK(findRecommendation(noisyList, "timing-bias-early") == nullptr);
    PULSE_CHECK(consistentRec->mode == TrainingMode::SpeedControl);
    PULSE_CHECK(consistentRec->suggestedModule == SuggestedModule::Practice);
    PULSE_CHECK(consistentRec->sampleSize == std::size_t{20});
    PULSE_CHECK(anyEvidenceContains(*consistentRec, "55.0 ms"));
    PULSE_CHECK(anyEvidenceContains(*consistentRec, "0.5x"));
    PULSE_CHECK(consistentRec->title.find("reduced speed") != std::string::npos);

    Summary stable = noisy;
    stable.timing.stddevMs = 20.0;
    stable.timing.consistencyScore = 0.80;
    PULSE_CHECK(findRecommendation(engine.generate(stable), "consistency-challenge") == nullptr);
    Summary boundary = noisy;
    boundary.timing.consistencyScore = 0.60; // strict "< minConsistencyScore": 0.60 does not fire
    PULSE_CHECK(findRecommendation(engine.generate(boundary), "consistency-challenge") == nullptr);

    // --- late-session decline rule.
    Summary fading = makeBaseSummary();
    fading.totalAttempts = 10;
    fading.percentSequence = {80, 82, 84, 86, 88, 55, 53, 51, 49, 47}; // 84 -> 51, decline 33
    auto fadeList = engine.generate(fading);
    const Recommendation* fadeRec = findRecommendation(fadeList, "late-session-decline");
    PULSE_CHECK(fadeRec != nullptr);
    PULSE_EQ(fadeRec->sampleSize, std::size_t{10});
    PULSE_CHECK(fadeRec->suggestedModule == SuggestedModule::Session);
    PULSE_CHECK(fadeRec->mode == TrainingMode::SessionPlanning);
    PULSE_CHECK(fadeRec->priority == RecommendationPriority::High);
    PULSE_CHECK(anyEvidenceContains(*fadeRec, "84.0%"));
    PULSE_CHECK(anyEvidenceContains(*fadeRec, "51.0%"));
    PULSE_CHECK(anyEvidenceContains(*fadeRec, "33.0 percentage points"));

    Summary recovered = fading;
    recovered.percentSequence = {80, 82, 84, 86, 88, 78, 77, 76, 75, 74}; // decline 10 >= 8 fires
    PULSE_CHECK(findRecommendation(engine.generate(recovered), "late-session-decline") != nullptr);
    Summary improving = fading;
    improving.percentSequence = {60, 62, 64, 66, 68, 80, 82, 84, 86, 88}; // recent higher: no decline
    PULSE_CHECK(findRecommendation(engine.generate(improving), "late-session-decline") == nullptr);
    Summary mild = fading;
    mild.percentSequence = {80, 80, 80, 80, 80, 73, 73, 73, 73, 73}; // 7 point drop below threshold 8
    PULSE_CHECK(findRecommendation(engine.generate(mild), "late-session-decline") == nullptr);
    Summary exact = fading;
    exact.percentSequence = {80, 80, 80, 80, 80, 72, 72, 72, 72, 72}; // exactly 8 points fires
    PULSE_CHECK(findRecommendation(engine.generate(exact), "late-session-decline") != nullptr);
    Summary shortSeq = fading;
    shortSeq.percentSequence = {80, 80, 80};
    PULSE_CHECK(findRecommendation(engine.generate(shortSeq), "late-session-decline") == nullptr);
}

PULSE_TEST(recommendations_ordering_and_determinism) {
    Summary combined = makeBaseSummary();
    combined.totalAttempts = 30;
    combined.deaths = 12;
    combined.bestPercent = 88.0;
    combined.deathsByBucket.totalDeaths = 12;
    combined.deathsByBucket.counts[6] = 6;  // 30-35%
    combined.deathsByBucket.counts[11] = 3; // 55-60%
    combined.deathsByBucket.counts[18] = 3; // 90-95%
    combined.deathsByBucket.topBucket = 6;
    combined.deathsByBucket.topShare = 0.5;

    auto& cube = combined.gamemodes[static_cast<std::size_t>(GameMode::Cube)];
    cube.attempts = 15;
    cube.averagePercent = 80.0;
    cube.completionRate = 0.4;
    auto& wave = combined.gamemodes[static_cast<std::size_t>(GameMode::Wave)];
    wave.attempts = 8;
    wave.averagePercent = 45.0;
    wave.completionRate = 0.1;
    combined.gamemodes[static_cast<std::size_t>(GameMode::Ship)].attempts = 2;
    combined.gamemodes[static_cast<std::size_t>(GameMode::Ship)].averagePercent = 10.0;

    combined.timing.sampleCount = 20;
    combined.timing.earlyCount = 13;
    combined.timing.earlyRatio = 0.65;
    combined.timing.lateCount = 3;
    combined.timing.lateRatio = 0.15;
    combined.timing.onTimeCount = 4;
    combined.timing.onTimeRatio = 0.20;
    combined.timing.meanOffsetMs = -22.0;
    combined.timing.meanAbsoluteOffsetMs = 26.0;
    combined.timing.stddevMs = 55.0;
    combined.timing.consistencyScore = 0.45;

    combined.percentSequence = {80, 82, 84, 86, 88, 55, 53, 51, 49, 47};

    RecommendationEngine engine;
    const auto first = engine.generate(combined);
    const auto second = engine.generate(combined);
    PULSE_EQ(first.size(), std::size_t{5});
    PULSE_EQ(second.size(), first.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        PULSE_CHECK(sameRecommendation(first[i], second[i]));
    }

    // Exact score-descending order for this fixture.
    const std::vector<std::string> expectedIds = {
        "late-session-decline", "weakest-gamemode", "timing-bias-early", "consistency-challenge", "death-bucket"};
    for (std::size_t i = 0; i < expectedIds.size(); ++i) {
        PULSE_EQ(first[i].id, expectedIds[i]);
    }
    for (std::size_t i = 1; i < first.size(); ++i) {
        PULSE_CHECK(first[i - 1].score >= first[i].score);
        if (first[i - 1].score == first[i].score) {
            PULSE_CHECK(first[i - 1].confidence >= first[i].confidence);
            if (first[i - 1].confidence == first[i].confidence) PULSE_CHECK(first[i - 1].id < first[i].id);
        }
    }
    const std::size_t expectedSizes[] = {10, 8, 20, 20, 12};
    const RecommendationPriority expectedPriorities[] = {
        RecommendationPriority::High, RecommendationPriority::High, RecommendationPriority::High,
        RecommendationPriority::Medium, RecommendationPriority::Medium};
    for (std::size_t i = 0; i < first.size(); ++i) {
        PULSE_EQ(first[i].sampleSize, expectedSizes[i]);
        PULSE_CHECK(first[i].priority == expectedPriorities[i]);
        PULSE_CHECK(std::find_if(first.begin(), first.begin() + static_cast<std::ptrdiff_t>(i),
                                 [&](const Recommendation& rec) { return rec.id == first[i].id; }) ==
                    first.begin() + static_cast<std::ptrdiff_t>(i)); // ids unique
        PULSE_CHECK(!first[i].title.empty());
        PULSE_CHECK(!first[i].reason.empty());
        PULSE_CHECK(!first[i].evidence.empty());
        PULSE_CHECK(!first[i].suggestedAction.empty());
    }
    // Scores: 1.0, 0.9, 0.72, 0.64, 0.60 (0.6*strength + 0.4*confidence).
    PULSE_NEAR(first[0].score, 1.0, 1e-9);
    PULSE_NEAR(first[1].score, 0.9, 1e-9);
    PULSE_NEAR(first[2].score, 0.72, 1e-9);
    PULSE_NEAR(first[3].score, 0.64, 1e-9);
    PULSE_NEAR(first[4].score, 0.60, 1e-9);
    PULSE_NEAR(first[2].confidence, 0.825, 1e-9); // 1.0 * (0.5 + 0.5 * 0.65)

    // maxRecommendations truncates the deterministic order.
    RecommendationConfig cappedConfig;
    cappedConfig.maxRecommendations = 2;
    RecommendationEngine capped(cappedConfig);
    const auto cappedList = capped.generate(combined);
    PULSE_EQ(cappedList.size(), std::size_t{2});
    PULSE_EQ(cappedList[0].id, std::string("late-session-decline"));
    PULSE_EQ(cappedList[1].id, std::string("weakest-gamemode"));

    // Empty summary produces no recommendations.
    PULSE_CHECK(engine.generate(Summary{}).empty());
    PULSE_CHECK(engine.generate(makeBaseSummary()).empty());

    // Tracker-based overload matches the summary-based overload.
    StatsTracker tracker;
    constexpr std::int64_t kDay = 86400000;
    for (int i = 0; i < 12; ++i) {
        const double percent = i < 6 ? 40.0 + i : 30.0; // drops 40->30, all deaths in 30-45 buckets
        PULSE_CHECK(tracker.appendAttempt(makeAttempt(static_cast<std::uint64_t>(i + 1),
                                                      1000 + static_cast<std::int64_t>(i) * kDay, percent, 1000.0)));
    }
    for (int i = 0; i < 12; ++i) {
        PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1000 + static_cast<std::int64_t>(i) * 1000, i < 9 ? -30.0 : 30.0)));
    }
    const StatsFilter filter;
    const auto fromTracker = engine.generate(tracker, filter);
    const auto fromSummary = engine.generate(tracker.summarize(filter));
    PULSE_EQ(fromTracker.size(), fromSummary.size());
    for (std::size_t i = 0; i < fromTracker.size(); ++i) {
        PULSE_CHECK(sameRecommendation(fromTracker[i], fromSummary[i]));
    }
    PULSE_CHECK(findRecommendation(fromTracker, "death-bucket") != nullptr);
    PULSE_CHECK(findRecommendation(fromTracker, "timing-bias-early") != nullptr);
    PULSE_CHECK(findRecommendation(fromTracker, "late-session-decline") != nullptr);
    // If the tracker climbs instead of dropping, late-session decline disappears.
    StatsTracker climbing;
    for (int i = 0; i < 12; ++i) {
        PULSE_CHECK(climbing.appendAttempt(makeAttempt(static_cast<std::uint64_t>(i + 1),
                                                       1000 + static_cast<std::int64_t>(i) * kDay,
                                                       i < 6 ? 20.0 : 70.0, 1000.0)));
    }
    PULSE_CHECK(findRecommendation(engine.generate(climbing, filter), "late-session-decline") == nullptr);
}

PULSE_TEST(export_import_roundtrip) {
    const std::string weirdKey = "lvl,\"quoted\"\nline";
    const std::string weirdName = "My, \"Level\"\nName";

    StatsTracker tracker(StatsLimits{10, 10, 10});
    AttemptRecord first = makeAttempt(1, 1000, 40.0, 1500.5, weirdKey, weirdName, GameMode::Cube);
    first.clicks = 12;
    PULSE_CHECK(tracker.appendAttempt(first));
    AttemptRecord second = makeAttempt(2, 2000, 100.0, 2500.25, weirdKey, weirdName, GameMode::Cube);
    second.clicks = 20;
    PULSE_CHECK(tracker.appendAttempt(second));
    AttemptRecord flagged = makeAttempt(3, 3000, 90.0, 1000.0, "assist,\"key\"", "Assist Level", GameMode::Cube);
    flagged.assisted = true;
    PULSE_CHECK(tracker.appendAttempt(flagged));
    AttemptRecord practice = makeAttempt(4, 4000, 42.0, 800.0, weirdKey, "Practice", GameMode::Cube);
    practice.sessionKind = SessionKind::AssistedPractice;
    practice.sectionStart = 10.0;
    practice.sectionEnd = 40.0;
    practice.practiceSpeed = 0.5;
    PULSE_CHECK(tracker.appendAttempt(practice));

    PULSE_CHECK(tracker.appendClickRecord(makeClick(1000, 5.5, 90.0, weirdKey)));
    PULSE_CHECK(tracker.appendClickRecord(makeClick(1500, 6.5, 0.0, weirdKey)));
    ClickRecord assistedClick = makeClick(3000, 12.0, 0.0, weirdKey);
    assistedClick.assisted = true;
    PULSE_CHECK(tracker.appendClickRecord(assistedClick));

    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1000, -12.0, weirdKey)));
    PULSE_CHECK(tracker.appendTimingRecord(makeTiming(1500, 18.0, weirdKey)));
    TimingRecord assistedTiming = makeTiming(3000, 30.0, weirdKey);
    assistedTiming.assisted = true;
    PULSE_CHECK(tracker.appendTimingRecord(assistedTiming));

    const StatsFilter unassistedFilter;
    StatsFilter assistedFilter = filterFor(Bucket::Assisted);

    // --- Attempts CSV: RFC 4180 escaping and single-bucket contents.
    const std::string attemptsCsv = tracker.exportAttemptsCsv(unassistedFilter);
    PULSE_EQ(tracker.exportAttemptsCsv(unassistedFilter), attemptsCsv); // deterministic
    PULSE_CHECK(attemptsCsv.find("\"lvl,\"\"quoted\"\"\nline\"") != std::string::npos);
    PULSE_CHECK(attemptsCsv.find("\"My, \"\"Level\"\"\nName\"") != std::string::npos);
    const auto csvRows = parseCsv(attemptsCsv);
    PULSE_EQ(csvRows.size(), std::size_t{3}); // header + 2 unassisted attempts
    PULSE_EQ(csvRows[0].size(), std::size_t{14});
    PULSE_EQ(csvRows[0][0], std::string("bucket"));
    PULSE_EQ(csvRows[0][13], std::string("sectionEnd"));
    PULSE_EQ(csvRows[1].size(), std::size_t{14});
    PULSE_EQ(csvRows[1][0], std::string("unassisted"));
    PULSE_EQ(csvRows[1][1], std::string("1"));
    PULSE_EQ(csvRows[1][2], std::string("1000"));
    PULSE_EQ(csvRows[1][3], weirdKey);
    PULSE_EQ(csvRows[1][4], weirdName);
    PULSE_EQ(csvRows[1][5], std::string("40.0000"));
    PULSE_EQ(csvRows[1][6], std::string("1500.5000"));
    PULSE_EQ(csvRows[1][7], std::string("12"));
    PULSE_EQ(csvRows[1][8], std::string("Cube"));
    PULSE_EQ(csvRows[1][9], std::string("unassisted"));
    PULSE_EQ(csvRows[1][10], std::string("false"));
    PULSE_EQ(csvRows[1][11], std::string("1.0000"));
    PULSE_EQ(csvRows[1][12], std::string());
    PULSE_EQ(csvRows[1][13], std::string());
    PULSE_EQ(csvRows[2][1], std::string("2"));
    PULSE_EQ(csvRows[2][5], std::string("100.0000"));
    PULSE_EQ(csvRows[2][6], std::string("2500.2500"));
    PULSE_EQ(csvRows[2][7], std::string("20"));
    // The assisted records never appear in an unassisted export.
    PULSE_CHECK(attemptsCsv.find("assist,\"\"key\"\"") == std::string::npos);
    PULSE_CHECK(attemptsCsv.find("assisted-practice") == std::string::npos);

    // Assisted CSV carries only the two assisted attempts, with section fields.
    const std::string assistedCsv = tracker.exportAttemptsCsv(assistedFilter);
    const auto assistedRows = parseCsv(assistedCsv);
    PULSE_EQ(assistedRows.size(), std::size_t{3});
    PULSE_EQ(assistedRows[1][0], std::string("assisted"));
    PULSE_EQ(assistedRows[1][8], std::string("Cube"));
    PULSE_EQ(assistedRows[1][10], std::string("true"));
    PULSE_EQ(assistedRows[2][9], std::string("assisted-practice"));
    PULSE_EQ(assistedRows[2][11], std::string("0.5000"));
    PULSE_EQ(assistedRows[2][12], std::string("10.0000"));
    PULSE_EQ(assistedRows[2][13], std::string("40.0000"));

    // --- Summary CSV: parseable metric/value rows.
    const auto summaryRows = parseCsv(tracker.exportSummaryCsv(unassistedFilter));
    PULSE_EQ(summaryRows[0].size(), std::size_t{2});
    PULSE_EQ(summaryRows[0][0], std::string("metric"));
    PULSE_EQ(csvValue(summaryRows, "bucket"), std::string("unassisted"));
    PULSE_EQ(csvValue(summaryRows, "totalAttempts"), std::string("2"));
    PULSE_EQ(csvValue(summaryRows, "completions"), std::string("1"));
    PULSE_EQ(csvValue(summaryRows, "deaths"), std::string("1"));
    PULSE_EQ(csvValue(summaryRows, "bestPercent"), std::string("100.0000"));
    PULSE_EQ(csvValue(summaryRows, "averagePercent"), std::string("70.0000"));
    PULSE_EQ(csvValue(summaryRows, "totalDurationMs"), std::string("4000.7500"));
    PULSE_EQ(csvValue(summaryRows, "averageCps"), std::string("6.0000"));
    PULSE_EQ(csvValue(summaryRows, "peakCps"), std::string("6.5000"));
    PULSE_EQ(csvValue(summaryRows, "holdSamples"), std::string("1"));
    PULSE_EQ(csvValue(summaryRows, "averageHoldMs"), std::string("90.0000"));
    PULSE_EQ(csvValue(summaryRows, "timing.sampleCount"), std::string("2"));
    PULSE_EQ(csvValue(summaryRows, "timing.earlyCount"), std::string("0")); // -12 ms is within the 20 ms on-time band
    PULSE_EQ(csvValue(summaryRows, "timing.lateCount"), std::string("0"));  // +18 ms is within the 20 ms on-time band
    PULSE_EQ(csvValue(summaryRows, "timing.onTimeCount"), std::string("2"));
    PULSE_EQ(csvValue(summaryRows, "timing.stddevMs"), std::string("15.0000"));
    PULSE_EQ(csvValue(summaryRows, "timing.consistencyScore"), std::string("0.8500"));
    PULSE_EQ(csvValue(summaryRows, "practice.attempts"), std::string("0"));
    PULSE_EQ(csvValue(summaryRows, "completion.available"), std::string("false"));
    PULSE_CHECK(csvValue(summaryRows, "completion.warning").find("Small sample") != std::string::npos);
    PULSE_EQ(csvValue(summaryRows, "deathBucket.08.count"), std::string("1")); // 40% -> bucket 8
    PULSE_EQ(tracker.exportSummaryCsv(unassistedFilter), tracker.exportSummaryCsv(unassistedFilter));

    const auto assistedSummaryRows = parseCsv(tracker.exportSummaryCsv(assistedFilter));
    PULSE_EQ(csvValue(assistedSummaryRows, "bucket"), std::string("assisted"));
    PULSE_EQ(csvValue(assistedSummaryRows, "totalAttempts"), std::string("2"));
    PULSE_EQ(csvValue(assistedSummaryRows, "practice.attempts"), std::string("1"));
    PULSE_EQ(csvValue(assistedSummaryRows, "practice.successes"), std::string("1"));
    PULSE_EQ(csvValue(assistedSummaryRows, "practice.sectionSuccesses"), std::string("1"));
    PULSE_EQ(csvValue(assistedSummaryRows, "practice.averagePracticeSpeed"), std::string("0.5000"));
    PULSE_EQ(csvValue(assistedSummaryRows, "timing.meanOffsetMs"), std::string("30.0000"));

    // --- JSON export for one bucket.
    const std::string unassistedJson = tracker.exportJson(unassistedFilter, 2);
    PULSE_EQ(tracker.exportJson(unassistedFilter, 2), unassistedJson); // deterministic
    auto parsedSingle = json::parse(unassistedJson);
    PULSE_CHECK(static_cast<bool>(parsedSingle));
    const json::Value& single = *parsedSingle.value;
    PULSE_EQ(single.at("schema").asString(), std::string("pulse.analytics.v1"));
    PULSE_EQ(single.at("bucket").asString(), std::string("unassisted"));
    PULSE_CHECK(!single.contains("assisted"));
    PULSE_EQ(single.at("filter").at("bucket").asString(), std::string("unassisted"));
    PULSE_EQ(single.at("attempts").size(), std::size_t{2});
    PULSE_EQ(single.at("clicks").size(), std::size_t{2});
    PULSE_EQ(single.at("timing").size(), std::size_t{2});
    for (const auto& entry : single.at("attempts").asArray()) {
        PULSE_CHECK(!entry.at("assisted").asBool(true));
        PULSE_EQ(entry.at("sessionKind").asString(), std::string("unassisted"));
    }
    PULSE_EQ(single.at("attempts")[0].at("levelKey").asString(), weirdKey);
    PULSE_EQ(single.at("attempts")[0].at("levelName").asString(), weirdName);
    PULSE_NEAR(single.at("attempts")[0].at("durationMs").asNumber(), 1500.5, 1e-9);
    PULSE_NEAR(single.at("attempts")[1].at("percent").asNumber(), 100.0, 1e-9);
    PULSE_EQ(single.at("summary").at("bucket").asString(), std::string("unassisted"));
    PULSE_EQ(single.at("summary").at("totalAttempts").asInt(), 2);
    PULSE_EQ(single.at("summary").at("bestPercent").asNumber(), 100.0);
    PULSE_EQ(single.at("summary").at("deathBuckets").size(), kDeathBucketCount);
    PULSE_EQ(single.at("summary").at("gamemodes").size(), kGameModeCount);
    PULSE_EQ(single.at("summary").at("levels").size(), std::size_t{1});
    PULSE_EQ(single.at("summary").at("levels")[0].at("levelKey").asString(), weirdKey);
    PULSE_NEAR(single.at("summary").at("levels")[0].at("totalDurationMs").asNumber(), 4000.75, 1e-9);
    PULSE_EQ(single.at("summary").at("timing").at("sampleCount").asInt(), 2);
    PULSE_NEAR(single.at("summary").at("timing").at("stddevMs").asNumber(), 15.0, 1e-9);
    PULSE_EQ(single.at("summary").at("completion").at("available").asBool(), false);
    PULSE_CHECK(single.at("summary").at("completion").at("warning").asString().find("Small sample") != std::string::npos);

    // --- Both-bucket export: separate unassisted/assisted keys, no merged totals.
    const std::string allJson = tracker.exportAllJson();
    PULSE_EQ(tracker.exportAllJson(), allJson);
    auto parsedAll = json::parse(allJson);
    PULSE_CHECK(static_cast<bool>(parsedAll));
    const json::Value& all = *parsedAll.value;
    PULSE_EQ(all.size(), std::size_t{3});
    PULSE_EQ(all.at("schema").asString(), std::string("pulse.analytics.v1"));
    PULSE_CHECK(!all.contains("totalAttempts"));
    PULSE_CHECK(!all.contains("summary"));
    PULSE_EQ(all.at("unassisted").at("attempts").size(), std::size_t{2});
    PULSE_EQ(all.at("unassisted").at("clicks").size(), std::size_t{2});
    PULSE_EQ(all.at("unassisted").at("timing").size(), std::size_t{2});
    PULSE_EQ(all.at("assisted").at("attempts").size(), std::size_t{2});
    PULSE_EQ(all.at("assisted").at("clicks").size(), std::size_t{1});
    PULSE_EQ(all.at("assisted").at("timing").size(), std::size_t{1});
    PULSE_EQ(all.at("assisted").at("attempts")[1].at("sessionKind").asString(), std::string("assisted-practice"));
    PULSE_NEAR(all.at("assisted").at("attempts")[1].at("sectionStart").asNumber(), 10.0, 1e-9);
    PULSE_NEAR(all.at("assisted").at("attempts")[1].at("sectionEnd").asNumber(), 40.0, 1e-9);
    PULSE_NEAR(all.at("assisted").at("attempts")[1].at("practiceSpeed").asNumber(), 0.5, 1e-9);
    PULSE_NEAR(all.at("assisted").at("attempts")[1].at("percent").asNumber(), 42.0, 1e-9);

    // --- Full import round-trips to the identical export.
    StatsTracker restored;
    const OperationResult imported = restored.importJson(allJson);
    PULSE_CHECK(imported.ok);
    PULSE_EQ(restored.exportAllJson(), allJson);
    PULSE_EQ(restored.retainedAttempts(Bucket::Unassisted), std::size_t{2});
    PULSE_EQ(restored.retainedAttempts(Bucket::Assisted), std::size_t{2});
    const Summary restoredU = restored.summarize(unassistedFilter);
    const Summary originalU = tracker.summarize(unassistedFilter);
    PULSE_EQ(restoredU.totalAttempts, originalU.totalAttempts);
    PULSE_NEAR(restoredU.totalDurationMs, originalU.totalDurationMs, 1e-9);
    PULSE_NEAR(restoredU.averageCps, originalU.averageCps, 1e-9);
    PULSE_NEAR(restoredU.timing.stddevMs, originalU.timing.stddevMs, 1e-9);
    PULSE_NEAR(restoredU.bestPercent, originalU.bestPercent, 1e-9);
    PULSE_NEAR(restoredU.averagePercent, originalU.averagePercent, 1e-9);
    PULSE_NEAR(restoredU.improvement.averagePercentDelta, originalU.improvement.averagePercentDelta, 1e-9);
    const Summary restoredA = restored.summarize(assistedFilter);
    const Summary originalA = tracker.summarize(assistedFilter);
    PULSE_EQ(restoredA.practice.attempts, originalA.practice.attempts);
    PULSE_EQ(restoredA.practice.sectionSuccesses, originalA.practice.sectionSuccesses);
    PULSE_NEAR(restoredA.practice.averagePracticeSpeed, originalA.practice.averagePracticeSpeed, 1e-9);
    PULSE_NEAR(restoredA.timing.meanOffsetMs, originalA.timing.meanOffsetMs, 1e-9);

    // --- Single-bucket import replaces only that bucket.
    StatsTracker singleRestored;
    PULSE_CHECK(singleRestored.importJson(unassistedJson).ok);
    PULSE_EQ(singleRestored.retainedAttempts(Bucket::Unassisted), std::size_t{2});
    PULSE_EQ(singleRestored.retainedAttempts(Bucket::Assisted), std::size_t{0});
    PULSE_NEAR(singleRestored.summarize(unassistedFilter).bestPercent, 100.0, 1e-9);

    // --- Invalid imports are atomic: nothing changes on failure.
    StatsTracker guarded;
    PULSE_CHECK(guarded.appendAttempt(makeAttempt(77, 500, 50.0, 1000.0)));
    const std::string before = guarded.exportAllJson();
    PULSE_CHECK(!guarded.importJson("not json").ok);
    PULSE_CHECK(!guarded.importJson("{\"schema\":\"other\"}").ok);
    PULSE_CHECK(!guarded.importJson("{\"schema\":\"pulse.analytics.v1\"}").ok);
    PULSE_CHECK(!guarded.importJson("[]").ok);
    PULSE_CHECK(!guarded.importJson("{\"schema\":\"pulse.analytics.v1\",\"bucket\":\"both\"}").ok);

    // Record routed to the wrong bucket is rejected rather than silently merged.
    json::Value wrongBucket = all;
    wrongBucket["unassisted"]["attempts"][0]["assisted"] = true;
    const OperationResult wrongBucketResult = guarded.importJson(wrongBucket.dump());
    PULSE_CHECK(!wrongBucketResult.ok);
    PULSE_CHECK(wrongBucketResult.message.find("assisted") != std::string::npos);
    PULSE_EQ(guarded.exportAllJson(), before);

    json::Value negativeDuration = all;
    negativeDuration["assisted"]["attempts"][0]["durationMs"] = -5.0;
    PULSE_CHECK(!guarded.importJson(negativeDuration.dump()).ok);
    PULSE_EQ(guarded.exportAllJson(), before);

    json::Value badMode = all;
    badMode["assisted"]["attempts"][0]["gamemode"] = "NotAMode";
    PULSE_CHECK(!guarded.importJson(badMode.dump()).ok);
    PULSE_EQ(guarded.exportAllJson(), before);

    json::Value badType = all;
    badType["unassisted"]["attempts"][0]["percent"] = "fifty";
    PULSE_CHECK(!guarded.importJson(badType.dump()).ok);
    PULSE_EQ(guarded.exportAllJson(), before);

    json::Value missingTimestamp = all;
    missingTimestamp["unassisted"]["attempts"][0].asObject().erase("timestampMs");
    PULSE_CHECK(!guarded.importJson(missingTimestamp.dump()).ok);
    PULSE_EQ(guarded.exportAllJson(), before);

    // A valid import replaces the guarded tracker's contents.
    PULSE_CHECK(guarded.importJson(allJson).ok);
    PULSE_EQ(guarded.exportAllJson(), allJson);
    PULSE_EQ(guarded.retainedAttempts(Bucket::Unassisted), std::size_t{2});

    // Import honors retention limits (oldest records dropped, counted).
    StatsTracker capped(StatsLimits{1, 1, 1});
    PULSE_CHECK(capped.importJson(allJson).ok);
    PULSE_EQ(capped.retainedAttempts(Bucket::Unassisted), std::size_t{1});
    PULSE_EQ(capped.retainedAttempts(Bucket::Assisted), std::size_t{1});
    PULSE_EQ(capped.dataset(Bucket::Unassisted).droppedAttempts, std::size_t{1});
    PULSE_EQ(capped.dataset(Bucket::Unassisted).attempts[0].id, std::uint64_t{2});
    PULSE_EQ(capped.dataset(Bucket::Unassisted).droppedClickRecords, std::size_t{1});
    PULSE_NEAR(capped.dataset(Bucket::Unassisted).clicks[0].cps, 6.5, 1e-9);
    PULSE_EQ(capped.dataset(Bucket::Unassisted).droppedTimingRecords, std::size_t{1});
    PULSE_NEAR(capped.dataset(Bucket::Unassisted).timing[0].offsetMs, 18.0, 1e-9);
    PULSE_EQ(capped.dataset(Bucket::Assisted).droppedAttempts, std::size_t{1});
    PULSE_EQ(capped.dataset(Bucket::Assisted).attempts[0].id, std::uint64_t{4});
    PULSE_EQ(capped.dataset(Bucket::Assisted).droppedClickRecords, std::size_t{0});
    PULSE_EQ(capped.dataset(Bucket::Assisted).droppedTimingRecords, std::size_t{0});
}

