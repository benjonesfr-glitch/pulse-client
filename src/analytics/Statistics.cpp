#include "analytics/Statistics.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace pulse::analytics {

namespace {

constexpr std::size_t bucketIndex(Bucket bucket) {
    return bucket == Bucket::Assisted ? 1u : 0u;
}

bool validGameMode(GameMode mode) {
    return static_cast<std::size_t>(mode) < kGameModeCount;
}

bool validSessionKind(SessionKind kind) {
    switch (kind) {
        case SessionKind::Unassisted:
        case SessionKind::AssistedPractice:
        case SessionKind::AssistedReplay:
            return true;
    }
    return false;
}

bool validLevelKey(const StatsFilter& filter, std::string_view levelKey) {
    return !filter.levelKey || *filter.levelKey == levelKey;
}

bool validTimeRange(const StatsFilter& filter, std::int64_t timestampMs) {
    if (filter.fromMs && timestampMs < *filter.fromMs) return false;
    if (filter.toMs && timestampMs > *filter.toMs) return false;
    return true;
}

bool validSessionKind(const StatsFilter& filter, SessionKind kind) {
    return !filter.sessionKind || *filter.sessionKind == kind;
}

template <typename T>
void pushRetained(std::vector<T>& items, T&& item, std::size_t cap, std::size_t& dropped) {
    if (items.size() >= cap) {
        items.erase(items.begin());
        ++dropped;
    }
    items.push_back(std::move(item));
}

double clampPercent(double value) {
    if (value < 0.0) return 0.0;
    if (value > 100.0) return 100.0;
    return value;
}

bool isComplete(double percent) {
    return percent >= kCompletePercent - 1e-9;
}

// Validates and normalizes an attempt in place. Shared by append and import.
bool normalizeAttempt(AttemptRecord& record) {
    if (record.timestampMs < 0) return false;
    if (!std::isfinite(record.percent)) return false;
    if (!std::isfinite(record.durationMs) || record.durationMs < 0.0) return false;
    if (!std::isfinite(record.practiceSpeed) || record.practiceSpeed <= 0.0) return false;
    if (!validGameMode(record.gamemode) || !validSessionKind(record.sessionKind)) return false;
    record.percent = clampPercent(record.percent);
    if (record.sectionStart) {
        if (!std::isfinite(*record.sectionStart)) return false;
        *record.sectionStart = clampPercent(*record.sectionStart);
    }
    if (record.sectionEnd) {
        if (!std::isfinite(*record.sectionEnd)) return false;
        *record.sectionEnd = clampPercent(*record.sectionEnd);
    }
    if (record.sectionStart && record.sectionEnd && *record.sectionEnd < *record.sectionStart) {
        return false;
    }
    return true;
}

bool normalizeClick(ClickRecord& record) {
    if (record.timestampMs < 0) return false;
    if (!std::isfinite(record.cps) || record.cps < 0.0) return false;
    if (!std::isfinite(record.holdMs) || record.holdMs < 0.0) return false;
    if (!validSessionKind(record.sessionKind)) return false;
    return true;
}

bool normalizeTiming(TimingRecord& record) {
    if (record.timestampMs < 0) return false;
    if (!std::isfinite(record.offsetMs)) return false;
    if (!validSessionKind(record.sessionKind)) return false;
    return true;
}

TimingStats computeTimingStats(const std::vector<TimingRecord>& records) {
    TimingStats stats;
    stats.sampleCount = records.size();
    if (records.empty()) return stats;

    double sum = 0.0;
    for (const auto& record : records) {
        sum += record.offsetMs;
        if (record.offsetMs < -kTimingOnTimeToleranceMs) ++stats.earlyCount;
        else if (record.offsetMs > kTimingOnTimeToleranceMs) ++stats.lateCount;
        else ++stats.onTimeCount;
    }
    const double n = static_cast<double>(records.size());
    stats.meanOffsetMs = sum / n;

    double absSum = 0.0;
    for (const auto& record : records) {
        absSum += std::fabs(record.offsetMs);
    }
    stats.meanAbsoluteOffsetMs = absSum / n;

    double variance = 0.0;
    for (const auto& record : records) {
        const double diff = record.offsetMs - stats.meanOffsetMs;
        variance += diff * diff;
    }
    stats.stddevMs = std::sqrt(variance / n);
    stats.consistencyScore = clamp01(1.0 - stats.stddevMs / kTimingConsistencyScaleMs);

    stats.earlyRatio = static_cast<double>(stats.earlyCount) / n;
    stats.lateRatio = static_cast<double>(stats.lateCount) / n;
    stats.onTimeRatio = static_cast<double>(stats.onTimeCount) / n;
    return stats;
}

double completionRateOf(const std::vector<AttemptRecord>& attempts, std::size_t begin, std::size_t end) {
    if (end <= begin) return 0.0;
    std::size_t completions = 0;
    for (std::size_t i = begin; i < end; ++i) {
        if (isComplete(attempts[i].percent)) ++completions;
    }
    return static_cast<double>(completions) / static_cast<double>(end - begin);
}

double bestPercentOf(const std::vector<AttemptRecord>& attempts, std::size_t begin, std::size_t end) {
    double best = 0.0;
    for (std::size_t i = begin; i < end; ++i) best = std::max(best, attempts[i].percent);
    return best;
}

double averagePercentOf(const std::vector<AttemptRecord>& attempts, std::size_t begin, std::size_t end) {
    if (end <= begin) return 0.0;
    double sum = 0.0;
    for (std::size_t i = begin; i < end; ++i) sum += attempts[i].percent;
    return sum / static_cast<double>(end - begin);
}

double averageDurationOf(const std::vector<AttemptRecord>& attempts, std::size_t begin, std::size_t end) {
    if (end <= begin) return 0.0;
    double sum = 0.0;
    for (std::size_t i = begin; i < end; ++i) sum += attempts[i].durationMs;
    return sum / static_cast<double>(end - begin);
}

double averageRunLengthOf(const std::vector<AttemptRecord>& attempts, std::size_t begin, std::size_t end) {
    double sum = 0.0;
    std::size_t deaths = 0;
    for (std::size_t i = begin; i < end; ++i) {
        if (!isComplete(attempts[i].percent)) {
            sum += attempts[i].percent;
            ++deaths;
        }
    }
    return deaths == 0 ? 0.0 : sum / static_cast<double>(deaths);
}

std::string formatNumber(double value, int precision = 4) {
    if (!std::isfinite(value)) value = 0.0;
    if (value == 0.0) value = 0.0; // normalize -0
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, precision);
    if (result.ec != std::errc{}) return "0";
    return std::string(buffer, result.ptr);
}

std::string csvEscape(std::string_view field) {
    const bool needsQuotes = field.find_first_of(",\"\r\n") != std::string_view::npos;
    if (!needsQuotes) return std::string(field);
    std::string out;
    out.reserve(field.size() + 2);
    out.push_back('"');
    for (char c : field) {
        if (c == '"') out.push_back('"');
        out.push_back(c);
    }
    out.push_back('"');
    return out;
}

std::string formatDoubleCsv(double value) {
    return formatNumber(value, 4);
}

// --- JSON encoding helpers -------------------------------------------------

json::Value attemptToJson(const AttemptRecord& record) {
    json::Value obj = json::Value::object();
    const auto idValue = record.id <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())
        ? static_cast<std::int64_t>(record.id)
        : std::numeric_limits<std::int64_t>::max();
    obj["id"] = json::Value(idValue);
    obj["timestampMs"] = json::Value(record.timestampMs);
    obj["levelKey"] = json::Value(record.levelKey);
    obj["levelName"] = json::Value(record.levelName);
    obj["percent"] = json::Value(record.percent);
    obj["durationMs"] = json::Value(record.durationMs);
    obj["clicks"] = json::Value(static_cast<std::int64_t>(record.clicks));
    obj["gamemode"] = json::Value(std::string(gameModeName(record.gamemode)));
    obj["sessionKind"] = json::Value(std::string(sessionKindName(record.sessionKind)));
    obj["assisted"] = json::Value(record.assisted);
    obj["practiceSpeed"] = json::Value(record.practiceSpeed);
    obj["sectionStart"] = record.sectionStart ? json::Value(*record.sectionStart) : json::Value(nullptr);
    obj["sectionEnd"] = record.sectionEnd ? json::Value(*record.sectionEnd) : json::Value(nullptr);
    return obj;
}

json::Value clickToJson(const ClickRecord& record) {
    json::Value obj = json::Value::object();
    obj["timestampMs"] = json::Value(record.timestampMs);
    obj["cps"] = json::Value(record.cps);
    obj["holdMs"] = json::Value(record.holdMs);
    obj["levelKey"] = json::Value(record.levelKey);
    obj["sessionKind"] = json::Value(std::string(sessionKindName(record.sessionKind)));
    obj["assisted"] = json::Value(record.assisted);
    return obj;
}

json::Value timingToJson(const TimingRecord& record) {
    json::Value obj = json::Value::object();
    obj["timestampMs"] = json::Value(record.timestampMs);
    obj["offsetMs"] = json::Value(record.offsetMs);
    obj["levelKey"] = json::Value(record.levelKey);
    obj["sessionKind"] = json::Value(std::string(sessionKindName(record.sessionKind)));
    obj["assisted"] = json::Value(record.assisted);
    return obj;
}

json::Value bucketRecordsToJson(const Dataset& dataset) {
    json::Value obj = json::Value::object();
    json::Value attempts = json::Value::array();
    for (const auto& record : dataset.attempts) attempts.push(attemptToJson(record));
    json::Value clicks = json::Value::array();
    for (const auto& record : dataset.clicks) clicks.push(clickToJson(record));
    json::Value timing = json::Value::array();
    for (const auto& record : dataset.timing) timing.push(timingToJson(record));
    obj["attempts"] = std::move(attempts);
    obj["clicks"] = std::move(clicks);
    obj["timing"] = std::move(timing);
    return obj;
}

json::Value filterToJson(const StatsFilter& filter) {
    json::Value obj = json::Value::object();
    obj["bucket"] = json::Value(std::string(bucketName(filter.bucket)));
    if (filter.levelKey) obj["levelKey"] = json::Value(*filter.levelKey);
    if (filter.fromMs) obj["fromMs"] = json::Value(*filter.fromMs);
    if (filter.toMs) obj["toMs"] = json::Value(*filter.toMs);
    if (filter.gamemode) obj["gamemode"] = json::Value(std::string(gameModeName(*filter.gamemode)));
    if (filter.sessionKind) obj["sessionKind"] = json::Value(std::string(sessionKindName(*filter.sessionKind)));
    return obj;
}

// --- JSON decoding helpers -------------------------------------------------

std::optional<GameMode> gameModeFromName(std::string_view name) {
    for (std::size_t i = 0; i < kGameModeCount; ++i) {
        auto mode = static_cast<GameMode>(i);
        if (gameModeName(mode) == name) return mode;
    }
    return std::nullopt;
}

std::optional<SessionKind> sessionKindFromName(std::string_view name) {
    for (auto kind : {SessionKind::Unassisted, SessionKind::AssistedPractice, SessionKind::AssistedReplay}) {
        if (sessionKindName(kind) == name) return kind;
    }
    return std::nullopt;
}

bool readInteger(const json::Value& obj, std::string_view key, bool required, std::int64_t fallback,
                 std::int64_t minValue, std::int64_t maxValue, std::int64_t& out, std::string& error) {
    if (!obj.contains(key)) {
        if (required) {
            error = "missing required field '" + std::string(key) + "'";
            return false;
        }
        out = fallback;
        return true;
    }
    const auto& field = obj.at(key);
    if (!field.isNumber()) {
        error = "field '" + std::string(key) + "' must be a number";
        return false;
    }
    const double value = field.asNumber();
    if (!std::isfinite(value) || std::floor(value) != value || value < static_cast<double>(minValue) ||
        value > static_cast<double>(maxValue)) {
        error = "field '" + std::string(key) + "' is out of range or not an integer";
        return false;
    }
    out = static_cast<std::int64_t>(value);
    return true;
}

bool readDouble(const json::Value& obj, std::string_view key, bool required, double fallback, double& out,
                std::string& error) {
    if (!obj.contains(key)) {
        if (required) {
            error = "missing required field '" + std::string(key) + "'";
            return false;
        }
        out = fallback;
        return true;
    }
    const auto& field = obj.at(key);
    if (!field.isNumber() || !std::isfinite(field.asNumber())) {
        error = "field '" + std::string(key) + "' must be a finite number";
        return false;
    }
    out = field.asNumber();
    return true;
}

bool readString(const json::Value& obj, std::string_view key, std::string& out, std::string& error) {
    if (!obj.contains(key)) {
        out.clear();
        return true;
    }
    const auto& field = obj.at(key);
    if (!field.isString()) {
        error = "field '" + std::string(key) + "' must be a string";
        return false;
    }
    out = field.asString();
    return true;
}

bool readBool(const json::Value& obj, std::string_view key, bool fallback, bool& out, std::string& error) {
    if (!obj.contains(key)) {
        out = fallback;
        return true;
    }
    const auto& field = obj.at(key);
    if (!field.isBool()) {
        error = "field '" + std::string(key) + "' must be a boolean";
        return false;
    }
    out = field.asBool();
    return true;
}

bool readOptionalSection(const json::Value& obj, std::string_view key, std::optional<double>& out, std::string& error) {
    out.reset();
    if (!obj.contains(key)) return true;
    const auto& field = obj.at(key);
    if (field.isNull()) return true;
    if (!field.isNumber() || !std::isfinite(field.asNumber())) {
        error = "field '" + std::string(key) + "' must be null or a finite number";
        return false;
    }
    out = field.asNumber();
    return true;
}

bool parseAttemptJson(const json::Value& value, AttemptRecord& out, std::string& error, std::size_t index) {
    const std::string prefix = "attempt[" + std::to_string(index) + "]: ";
    if (!value.isObject()) {
        error = prefix + "not an object";
        return false;
    }
    std::string localError;
    AttemptRecord record;

    std::int64_t integer = 0;
    if (!readInteger(value, "id", false, 0, 0, static_cast<std::int64_t>(9007199254740991LL), integer, localError)) {
        error = prefix + localError;
        return false;
    }
    record.id = static_cast<std::uint64_t>(integer);

    if (!readInteger(value, "timestampMs", true, 0, 0, std::numeric_limits<std::int64_t>::max(), integer, localError)) {
        error = prefix + localError;
        return false;
    }
    record.timestampMs = integer;

    if (!readString(value, "levelKey", record.levelKey, localError) ||
        !readString(value, "levelName", record.levelName, localError)) {
        error = prefix + localError;
        return false;
    }

    if (!readDouble(value, "percent", true, 0.0, record.percent, localError) ||
        !readDouble(value, "durationMs", true, 0.0, record.durationMs, localError)) {
        error = prefix + localError;
        return false;
    }

    if (!readInteger(value, "clicks", false, 0, 0, 4294967295LL, integer, localError)) {
        error = prefix + localError;
        return false;
    }
    record.clicks = static_cast<std::uint32_t>(integer);

    record.gamemode = GameMode::Cube;
    if (value.contains("gamemode")) {
        if (!value.at("gamemode").isString()) {
            error = prefix + "field 'gamemode' must be a string";
            return false;
        }
        auto mode = gameModeFromName(value.at("gamemode").asString());
        if (!mode) {
            error = prefix + "unknown gamemode '" + value.at("gamemode").asString() + "'";
            return false;
        }
        record.gamemode = *mode;
    }

    record.sessionKind = SessionKind::Unassisted;
    if (value.contains("sessionKind")) {
        if (!value.at("sessionKind").isString()) {
            error = prefix + "field 'sessionKind' must be a string";
            return false;
        }
        auto kind = sessionKindFromName(value.at("sessionKind").asString());
        if (!kind) {
            error = prefix + "unknown sessionKind '" + value.at("sessionKind").asString() + "'";
            return false;
        }
        record.sessionKind = *kind;
    }

    if (!readBool(value, "assisted", false, record.assisted, localError) ||
        !readDouble(value, "practiceSpeed", false, 1.0, record.practiceSpeed, localError) ||
        !readOptionalSection(value, "sectionStart", record.sectionStart, localError) ||
        !readOptionalSection(value, "sectionEnd", record.sectionEnd, localError)) {
        error = prefix + localError;
        return false;
    }

    if (!normalizeAttempt(record)) {
        error = prefix + "record failed validation";
        return false;
    }
    out = std::move(record);
    return true;
}

bool parseClickJson(const json::Value& value, ClickRecord& out, std::string& error, std::size_t index) {
    const std::string prefix = "click[" + std::to_string(index) + "]: ";
    if (!value.isObject()) {
        error = prefix + "not an object";
        return false;
    }
    std::string localError;
    ClickRecord record;
    std::int64_t integer = 0;
    if (!readInteger(value, "timestampMs", true, 0, 0, std::numeric_limits<std::int64_t>::max(), integer, localError)) {
        error = prefix + localError;
        return false;
    }
    record.timestampMs = integer;
    if (!readDouble(value, "cps", true, 0.0, record.cps, localError) ||
        !readDouble(value, "holdMs", false, 0.0, record.holdMs, localError) ||
        !readString(value, "levelKey", record.levelKey, localError) ||
        !readBool(value, "assisted", false, record.assisted, localError)) {
        error = prefix + localError;
        return false;
    }
    record.sessionKind = SessionKind::Unassisted;
    if (value.contains("sessionKind")) {
        if (!value.at("sessionKind").isString()) {
            error = prefix + "field 'sessionKind' must be a string";
            return false;
        }
        auto kind = sessionKindFromName(value.at("sessionKind").asString());
        if (!kind) {
            error = prefix + "unknown sessionKind '" + value.at("sessionKind").asString() + "'";
            return false;
        }
        record.sessionKind = *kind;
    }
    if (!normalizeClick(record)) {
        error = prefix + "record failed validation";
        return false;
    }
    out = record;
    return true;
}

bool parseTimingJson(const json::Value& value, TimingRecord& out, std::string& error, std::size_t index) {
    const std::string prefix = "timing[" + std::to_string(index) + "]: ";
    if (!value.isObject()) {
        error = prefix + "not an object";
        return false;
    }
    std::string localError;
    TimingRecord record;
    std::int64_t integer = 0;
    if (!readInteger(value, "timestampMs", true, 0, 0, std::numeric_limits<std::int64_t>::max(), integer, localError)) {
        error = prefix + localError;
        return false;
    }
    record.timestampMs = integer;
    if (!readDouble(value, "offsetMs", true, 0.0, record.offsetMs, localError) ||
        !readString(value, "levelKey", record.levelKey, localError) ||
        !readBool(value, "assisted", false, record.assisted, localError)) {
        error = prefix + localError;
        return false;
    }
    record.sessionKind = SessionKind::Unassisted;
    if (value.contains("sessionKind")) {
        if (!value.at("sessionKind").isString()) {
            error = prefix + "field 'sessionKind' must be a string";
            return false;
        }
        auto kind = sessionKindFromName(value.at("sessionKind").asString());
        if (!kind) {
            error = prefix + "unknown sessionKind '" + value.at("sessionKind").asString() + "'";
            return false;
        }
        record.sessionKind = *kind;
    }
    if (!normalizeTiming(record)) {
        error = prefix + "record failed validation";
        return false;
    }
    out = record;
    return true;
}

double zForConfidence(double requested, double& effective) {
    struct Level {
        double confidence;
        double z;
    };
    constexpr Level levels[] = {
        {0.90, 1.6448536269514722},
        {0.95, 1.959963984540054},
        {0.99, 2.5758293035489004},
    };
    const Level* best = &levels[1];
    double bestDistance = std::numeric_limits<double>::infinity();
    for (const auto& level : levels) {
        const double distance = std::fabs(level.confidence - requested);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = &level;
        }
    }
    effective = best->confidence;
    return best->z;
}

} // namespace

// --- SessionTracker --------------------------------------------------------

SessionTracker::SessionTracker(std::int64_t idleGapMs)
    : m_idleGapMs(idleGapMs < 0 ? 0 : idleGapMs) {}

void SessionTracker::begin(std::int64_t nowMs) {
    m_active = true;
    m_hasSession = true;
    m_startMs = nowMs;
    m_lastActivityMs = nowMs;
    m_playtimeMs = 0;
}

bool SessionTracker::tick(std::int64_t nowMs) {
    if (!m_active) return false;
    if (nowMs < m_lastActivityMs) return false;
    const std::int64_t delta = nowMs - m_lastActivityMs;
    m_lastActivityMs = nowMs;
    if (delta <= m_idleGapMs) {
        m_playtimeMs += delta;
        return true;
    }
    // A gap longer than the idle threshold is counted as idle, not playtime.
    return false;
}

void SessionTracker::end(std::int64_t nowMs) {
    if (!m_active) return;
    (void)tick(nowMs);
    m_active = false;
}

std::int64_t SessionTracker::elapsedMs() const {
    if (!m_hasSession) return 0;
    return m_lastActivityMs - m_startMs;
}

// --- Matching --------------------------------------------------------------

bool matchesAttempt(const StatsFilter& filter, const AttemptRecord& record) {
    if (bucketOf(record) != filter.bucket) return false;
    if (!validLevelKey(filter, record.levelKey)) return false;
    if (!validTimeRange(filter, record.timestampMs)) return false;
    if (filter.gamemode && record.gamemode != *filter.gamemode) return false;
    if (!validSessionKind(filter, record.sessionKind)) return false;
    return true;
}

bool matchesClick(const StatsFilter& filter, const ClickRecord& record) {
    if (bucketOf(record) != filter.bucket) return false;
    if (!validLevelKey(filter, record.levelKey)) return false;
    if (!validTimeRange(filter, record.timestampMs)) return false;
    if (!validSessionKind(filter, record.sessionKind)) return false;
    return true;
}

bool matchesTiming(const StatsFilter& filter, const TimingRecord& record) {
    if (bucketOf(record) != filter.bucket) return false;
    if (!validLevelKey(filter, record.levelKey)) return false;
    if (!validTimeRange(filter, record.timestampMs)) return false;
    if (!validSessionKind(filter, record.sessionKind)) return false;
    return true;
}

// --- Death buckets ---------------------------------------------------------

std::size_t deathBucketIndex(double percent) {
    if (!(percent > 0.0)) return 0; // NaN and negatives map to the first bucket
    if (percent >= 100.0) return kDeathBucketCount - 1;
    const auto index = static_cast<std::size_t>(percent / kDeathBucketWidthPercent);
    return index >= kDeathBucketCount ? kDeathBucketCount - 1 : index;
}

double deathBucketLowerPercent(std::size_t bucketIndexValue) {
    return static_cast<double>(bucketIndexValue) * kDeathBucketWidthPercent;
}

double deathBucketUpperPercent(std::size_t bucketIndexValue) {
    return bucketIndexValue + 1 >= kDeathBucketCount
        ? kCompletePercent
        : static_cast<double>(bucketIndexValue + 1) * kDeathBucketWidthPercent;
}

std::string deathBucketLabel(std::size_t bucketIndexValue) {
    return formatNumber(deathBucketLowerPercent(bucketIndexValue), 0) + "-" +
           formatNumber(deathBucketUpperPercent(bucketIndexValue), 0) + "%";
}

// --- StatsTracker ----------------------------------------------------------

StatsTracker::StatsTracker(StatsLimits limits) : m_limits(limits) {
    if (m_limits.maxAttemptsPerBucket < 1) m_limits.maxAttemptsPerBucket = 1;
    if (m_limits.maxClickRecordsPerBucket < 1) m_limits.maxClickRecordsPerBucket = 1;
    if (m_limits.maxTimingRecordsPerBucket < 1) m_limits.maxTimingRecordsPerBucket = 1;
}

bool StatsTracker::appendAttempt(AttemptRecord record) {
    if (!normalizeAttempt(record)) return false;
    const Bucket bucket = bucketOf(record);
    auto& dataset = m_data[bucketIndex(bucket)];
    pushRetained(dataset.attempts, std::move(record), m_limits.maxAttemptsPerBucket, dataset.droppedAttempts);
    return true;
}

bool StatsTracker::appendClickRecord(ClickRecord record) {
    if (!normalizeClick(record)) return false;
    const Bucket bucket = bucketOf(record);
    auto& dataset = m_data[bucketIndex(bucket)];
    pushRetained(dataset.clicks, std::move(record), m_limits.maxClickRecordsPerBucket, dataset.droppedClickRecords);
    return true;
}

bool StatsTracker::appendTimingRecord(TimingRecord record) {
    if (!normalizeTiming(record)) return false;
    const Bucket bucket = bucketOf(record);
    auto& dataset = m_data[bucketIndex(bucket)];
    pushRetained(dataset.timing, std::move(record), m_limits.maxTimingRecordsPerBucket, dataset.droppedTimingRecords);
    return true;
}

const Dataset& StatsTracker::dataset(Bucket bucket) const {
    return m_data[bucketIndex(bucket)];
}

void StatsTracker::clear(Bucket bucket) {
    m_data[bucketIndex(bucket)] = Dataset{};
}

void StatsTracker::clearAll() {
    m_data[0] = Dataset{};
    m_data[1] = Dataset{};
}

std::vector<AttemptRecord> StatsTracker::filteredAttempts(const StatsFilter& filter) const {
    std::vector<AttemptRecord> result;
    for (const auto& record : dataset(filter.bucket).attempts) {
        if (matchesAttempt(filter, record)) result.push_back(record);
    }
    std::stable_sort(result.begin(), result.end(), [](const AttemptRecord& a, const AttemptRecord& b) {
        return a.timestampMs < b.timestampMs;
    });
    return result;
}

std::vector<ClickRecord> StatsTracker::filteredClicks(const StatsFilter& filter) const {
    std::vector<ClickRecord> result;
    for (const auto& record : dataset(filter.bucket).clicks) {
        if (matchesClick(filter, record)) result.push_back(record);
    }
    std::stable_sort(result.begin(), result.end(), [](const ClickRecord& a, const ClickRecord& b) {
        return a.timestampMs < b.timestampMs;
    });
    return result;
}

std::vector<TimingRecord> StatsTracker::filteredTiming(const StatsFilter& filter) const {
    std::vector<TimingRecord> result;
    for (const auto& record : dataset(filter.bucket).timing) {
        if (matchesTiming(filter, record)) result.push_back(record);
    }
    std::stable_sort(result.begin(), result.end(), [](const TimingRecord& a, const TimingRecord& b) {
        return a.timestampMs < b.timestampMs;
    });
    return result;
}

CompletionEstimate StatsTracker::estimateCompletion(const StatsFilter& filter, std::size_t minimumSamples,
                                                    double confidence) const {
    const std::size_t threshold = std::max<std::size_t>(1, minimumSamples);
    CompletionEstimate estimate;
    estimate.minimumSamples = threshold;

    for (const auto& record : dataset(filter.bucket).attempts) {
        if (!matchesAttempt(filter, record)) continue;
        ++estimate.attempts;
        if (isComplete(record.percent)) ++estimate.completions;
    }

    double effectiveConfidence = kDefaultConfidence;
    const double z = zForConfidence(confidence, effectiveConfidence);
    estimate.confidence = effectiveConfidence;

    if (estimate.attempts < threshold) {
        estimate.available = false;
        estimate.probability = 0.0;
        estimate.lowerBound = 0.0;
        estimate.upperBound = 0.0;
        estimate.warning = "Small sample: " + std::to_string(estimate.attempts) +
                           " attempt(s) is below the minimum of " + std::to_string(threshold) +
                           "; completion probability is withheld and must not be treated as reliable.";
        return estimate;
    }

    const double n = static_cast<double>(estimate.attempts);
    const double phat = static_cast<double>(estimate.completions) / n;
    const double z2 = z * z;
    const double denominator = 1.0 + z2 / n;
    const double centre = (phat + z2 / (2.0 * n)) / denominator;
    const double margin = z * std::sqrt((phat * (1.0 - phat)) / n + z2 / (4.0 * n * n)) / denominator;

    estimate.available = true;
    estimate.probability = phat;
    estimate.lowerBound = std::min(phat, clamp01(centre - margin));
    estimate.upperBound = std::max(phat, clamp01(centre + margin));
    estimate.warning.clear();
    return estimate;
}

Summary StatsTracker::summarize(const StatsFilter& filter) const {
    Summary summary;
    summary.bucket = filter.bucket;

    const std::vector<AttemptRecord> ordered = filteredAttempts(filter);
    const std::size_t n = ordered.size();
    summary.totalAttempts = n;

    // Session attempts: records inside the current/last play session window.
    if (m_session.hasSession()) {
        const std::int64_t windowStart = m_session.startMs();
        const std::int64_t windowEnd = m_session.active()
            ? std::numeric_limits<std::int64_t>::max()
            : m_session.lastActivityMs();
        for (const auto& record : ordered) {
            if (record.timestampMs >= windowStart && record.timestampMs <= windowEnd) ++summary.sessionAttempts;
        }
    }

    double durationSum = 0.0;
    double percentSum = 0.0;
    double runSum = 0.0;
    std::size_t runCount = 0;
    double practicePercentSum = 0.0;
    double practiceSpeedSum = 0.0;

    for (const auto& record : ordered) {
        summary.percentSequence.push_back(record.percent);
        durationSum += record.durationMs;
        percentSum += record.percent;
        summary.bestPercent = std::max(summary.bestPercent, record.percent);

        if (isComplete(record.percent)) {
            ++summary.completions;
        } else {
            ++summary.deaths;
            runSum += record.percent;
            ++runCount;
            const std::size_t index = deathBucketIndex(record.percent);
            ++summary.deathsByBucket.counts[index];
        }

        if (record.sessionKind == SessionKind::AssistedPractice) {
            ++summary.practice.attempts;
            practicePercentSum += record.percent;
            practiceSpeedSum += record.practiceSpeed;
            const bool hasSection = record.sectionEnd.has_value();
            if (hasSection) ++summary.practice.sectionAttempts;
            const bool success = hasSection ? (record.percent >= *record.sectionEnd - 1e-9) : isComplete(record.percent);
            if (success) {
                ++summary.practice.successes;
                if (hasSection) ++summary.practice.sectionSuccesses;
            }
        }

    }

    summary.gamemodes.resize(kGameModeCount);
    for (std::size_t i = 0; i < kGameModeCount; ++i) {
        summary.gamemodes[i].gamemode = static_cast<GameMode>(i);
    }

    summary.completionRate = n == 0 ? 0.0 : static_cast<double>(summary.completions) / static_cast<double>(n);
    summary.totalDurationMs = durationSum;
    summary.averageDurationMs = n == 0 ? 0.0 : durationSum / static_cast<double>(n);
    summary.averagePercent = n == 0 ? 0.0 : percentSum / static_cast<double>(n);
    summary.averageRunLength = runCount == 0 ? 0.0 : runSum / static_cast<double>(runCount);

    // Death distribution shares.
    summary.deathsByBucket.totalDeaths = summary.deaths;
    std::uint32_t topCount = 0;
    for (std::size_t i = 0; i < kDeathBucketCount; ++i) {
        const std::uint32_t count = summary.deathsByBucket.counts[i];
        summary.deathsByBucket.shares[i] = summary.deaths == 0
            ? 0.0
            : static_cast<double>(count) / static_cast<double>(summary.deaths);
        if (count > topCount) { // strict: lowest index wins ties
            topCount = count;
            summary.deathsByBucket.topBucket = i;
        }
    }
    summary.deathsByBucket.topShare = summary.deaths == 0
        ? 0.0
        : static_cast<double>(topCount) / static_cast<double>(summary.deaths);

    // Level breakdown.
    struct LevelAccumulator {
        LevelStats stats;
        double percentSum = 0.0;
    };
    std::map<std::string, LevelAccumulator> levelMap;
    for (const auto& record : ordered) {
        auto& accumulator = levelMap[record.levelKey];
        accumulator.stats.levelKey = record.levelKey;
        if (!record.levelName.empty()) accumulator.stats.levelName = record.levelName;
        ++accumulator.stats.attempts;
        if (isComplete(record.percent)) ++accumulator.stats.completions;
        accumulator.stats.totalDurationMs += record.durationMs;
        accumulator.stats.bestPercent = std::max(accumulator.stats.bestPercent, record.percent);
        accumulator.percentSum += record.percent;

        auto& mode = summary.gamemodes[static_cast<std::size_t>(record.gamemode)];
        mode.gamemode = record.gamemode;
        ++mode.attempts;
        if (isComplete(record.percent)) ++mode.completions;
        mode.totalDurationMs += record.durationMs;
        mode.bestPercent = std::max(mode.bestPercent, record.percent);
        mode.averagePercent += record.percent; // finalized below
    }
    summary.levels.reserve(levelMap.size());
    for (auto& [key, accumulator] : levelMap) {
        auto& stats = accumulator.stats;
        stats.averagePercent = stats.attempts == 0 ? 0.0 : accumulator.percentSum / static_cast<double>(stats.attempts);
        stats.averageDurationMs = stats.attempts == 0 ? 0.0 : stats.totalDurationMs / static_cast<double>(stats.attempts);
        summary.levels.push_back(stats);
    }
    std::sort(summary.levels.begin(), summary.levels.end(), [](const LevelStats& a, const LevelStats& b) {
        if (a.totalDurationMs != b.totalDurationMs) return a.totalDurationMs > b.totalDurationMs;
        return a.levelKey < b.levelKey;
    });

    for (auto& mode : summary.gamemodes) {
        if (mode.attempts == 0) continue;
        mode.averagePercent /= static_cast<double>(mode.attempts);
        mode.averageDurationMs = mode.totalDurationMs / static_cast<double>(mode.attempts);
        mode.completionRate = static_cast<double>(mode.completions) / static_cast<double>(mode.attempts);
    }

    // Click and hold aggregates.
    const std::vector<ClickRecord> clicks = filteredClicks(filter);
    summary.clickSamples = clicks.size();
    if (!clicks.empty()) {
        double cpsSum = 0.0;
        double holdSum = 0.0;
        for (const auto& record : clicks) {
            cpsSum += record.cps;
            summary.peakCps = std::max(summary.peakCps, record.cps);
            if (record.holdMs > 0.0) {
                ++summary.holdSamples;
                holdSum += record.holdMs;
                summary.peakHoldMs = std::max(summary.peakHoldMs, record.holdMs);
            }
        }
        summary.averageCps = cpsSum / static_cast<double>(clicks.size());
        summary.averageHoldMs = summary.holdSamples == 0 ? 0.0 : holdSum / static_cast<double>(summary.holdSamples);
    }

    // Timing aggregates.
    summary.timing = computeTimingStats(filteredTiming(filter));

    // Practice aggregates.
    if (summary.practice.attempts > 0) {
        const double count = static_cast<double>(summary.practice.attempts);
        summary.practice.successRate = static_cast<double>(summary.practice.successes) / count;
        summary.practice.sectionSuccessRate = summary.practice.sectionAttempts == 0
            ? 0.0
            : static_cast<double>(summary.practice.sectionSuccesses) / static_cast<double>(summary.practice.sectionAttempts);
        summary.practice.averagePercent = practicePercentSum / count;
        summary.practice.averagePracticeSpeed = practiceSpeedSum / count;
    }

    // Improvement deltas: older half vs newer half of the chronological runs.
    if (n >= 2) {
        const std::size_t previousCount = n / 2;
        const std::size_t recentStart = previousCount;
        const std::size_t recentCount = n - previousCount;
        summary.improvement.available = true;
        summary.improvement.previousAttempts = previousCount;
        summary.improvement.recentAttempts = recentCount;
        summary.improvement.bestPercentDelta =
            bestPercentOf(ordered, recentStart, n) - bestPercentOf(ordered, 0, previousCount);
        summary.improvement.averagePercentDelta =
            averagePercentOf(ordered, recentStart, n) - averagePercentOf(ordered, 0, previousCount);
        summary.improvement.averageRunLengthDelta =
            averageRunLengthOf(ordered, recentStart, n) - averageRunLengthOf(ordered, 0, previousCount);
        summary.improvement.averageDurationMsDelta =
            averageDurationOf(ordered, recentStart, n) - averageDurationOf(ordered, 0, previousCount);
        summary.improvement.completionRateDelta =
            completionRateOf(ordered, recentStart, n) - completionRateOf(ordered, 0, previousCount);
    }

    summary.completion = estimateCompletion(filter);
    return summary;
}

// --- CSV export ------------------------------------------------------------

std::string StatsTracker::exportAttemptsCsv(const StatsFilter& filter) const {
    std::string out;
    out += "bucket,id,timestampMs,levelKey,levelName,percent,durationMs,clicks,gamemode,sessionKind,assisted,practiceSpeed,sectionStart,sectionEnd\n";
    for (const auto& record : filteredAttempts(filter)) {
        out += bucketName(bucketOf(record));
        out.push_back(',');
        out += std::to_string(record.id);
        out.push_back(',');
        out += std::to_string(record.timestampMs);
        out.push_back(',');
        out += csvEscape(record.levelKey);
        out.push_back(',');
        out += csvEscape(record.levelName);
        out.push_back(',');
        out += formatDoubleCsv(record.percent);
        out.push_back(',');
        out += formatDoubleCsv(record.durationMs);
        out.push_back(',');
        out += std::to_string(record.clicks);
        out.push_back(',');
        out += gameModeName(record.gamemode);
        out.push_back(',');
        out += sessionKindName(record.sessionKind);
        out.push_back(',');
        out += record.assisted ? "true" : "false";
        out.push_back(',');
        out += formatDoubleCsv(record.practiceSpeed);
        out.push_back(',');
        out += record.sectionStart ? formatDoubleCsv(*record.sectionStart) : std::string();
        out.push_back(',');
        out += record.sectionEnd ? formatDoubleCsv(*record.sectionEnd) : std::string();
        out.push_back('\n');
    }
    return out;
}

std::string StatsTracker::exportSummaryCsv(const StatsFilter& filter) const {
    const Summary summary = summarize(filter);
    std::string out;
    auto row = [&out](std::string_view key, std::string_view value) {
        out += csvEscape(key);
        out.push_back(',');
        out += csvEscape(value);
        out.push_back('\n');
    };
    auto rowInt = [&row](std::string_view key, std::size_t value) {
        row(key, std::to_string(value));
    };
    auto rowNum = [&row](std::string_view key, double value) {
        row(key, formatDoubleCsv(value));
    };
    auto rowBool = [&row](std::string_view key, bool value) {
        row(key, value ? "true" : "false");
    };

    out += "metric,value\n";
    row("bucket", bucketName(summary.bucket));
    rowInt("totalAttempts", summary.totalAttempts);
    rowInt("sessionAttempts", summary.sessionAttempts);
    rowInt("completions", summary.completions);
    rowInt("deaths", summary.deaths);
    rowNum("completionRate", summary.completionRate);
    rowNum("totalDurationMs", summary.totalDurationMs);
    rowNum("averageDurationMs", summary.averageDurationMs);
    rowNum("bestPercent", summary.bestPercent);
    rowNum("averagePercent", summary.averagePercent);
    rowNum("averageRunLength", summary.averageRunLength);
    rowInt("clickSamples", summary.clickSamples);
    rowNum("averageCps", summary.averageCps);
    rowNum("peakCps", summary.peakCps);
    rowInt("holdSamples", summary.holdSamples);
    rowNum("averageHoldMs", summary.averageHoldMs);
    rowNum("peakHoldMs", summary.peakHoldMs);

    rowInt("timing.sampleCount", summary.timing.sampleCount);
    rowInt("timing.earlyCount", summary.timing.earlyCount);
    rowInt("timing.lateCount", summary.timing.lateCount);
    rowInt("timing.onTimeCount", summary.timing.onTimeCount);
    rowNum("timing.earlyRatio", summary.timing.earlyRatio);
    rowNum("timing.lateRatio", summary.timing.lateRatio);
    rowNum("timing.onTimeRatio", summary.timing.onTimeRatio);
    rowNum("timing.meanOffsetMs", summary.timing.meanOffsetMs);
    rowNum("timing.meanAbsoluteOffsetMs", summary.timing.meanAbsoluteOffsetMs);
    rowNum("timing.stddevMs", summary.timing.stddevMs);
    rowNum("timing.consistencyScore", summary.timing.consistencyScore);

    rowInt("practice.attempts", summary.practice.attempts);
    rowInt("practice.successes", summary.practice.successes);
    rowInt("practice.sectionAttempts", summary.practice.sectionAttempts);
    rowInt("practice.sectionSuccesses", summary.practice.sectionSuccesses);
    rowNum("practice.successRate", summary.practice.successRate);
    rowNum("practice.sectionSuccessRate", summary.practice.sectionSuccessRate);
    rowNum("practice.averagePercent", summary.practice.averagePercent);
    rowNum("practice.averagePracticeSpeed", summary.practice.averagePracticeSpeed);

    rowBool("improvement.available", summary.improvement.available);
    rowInt("improvement.previousAttempts", summary.improvement.previousAttempts);
    rowInt("improvement.recentAttempts", summary.improvement.recentAttempts);
    rowNum("improvement.bestPercentDelta", summary.improvement.bestPercentDelta);
    rowNum("improvement.averagePercentDelta", summary.improvement.averagePercentDelta);
    rowNum("improvement.averageRunLengthDelta", summary.improvement.averageRunLengthDelta);
    rowNum("improvement.averageDurationMsDelta", summary.improvement.averageDurationMsDelta);
    rowNum("improvement.completionRateDelta", summary.improvement.completionRateDelta);

    rowBool("completion.available", summary.completion.available);
    rowNum("completion.probability", summary.completion.probability);
    rowNum("completion.lowerBound", summary.completion.lowerBound);
    rowNum("completion.upperBound", summary.completion.upperBound);
    rowNum("completion.confidence", summary.completion.confidence);
    rowInt("completion.minimumSamples", summary.completion.minimumSamples);
    row("completion.warning", summary.completion.warning);

    for (std::size_t i = 0; i < kDeathBucketCount; ++i) {
        char key[48];
        std::snprintf(key, sizeof(key), "deathBucket.%02zu.count", i);
        rowInt(key, summary.deathsByBucket.counts[i]);
        std::snprintf(key, sizeof(key), "deathBucket.%02zu.share", i);
        rowNum(key, summary.deathsByBucket.shares[i]);
    }

    for (const auto& level : summary.levels) {
        row("level." + level.levelKey + ".attempts", std::to_string(level.attempts));
        row("level." + level.levelKey + ".totalDurationMs", formatDoubleCsv(level.totalDurationMs));
        row("level." + level.levelKey + ".bestPercent", formatDoubleCsv(level.bestPercent));
    }

    for (const auto& mode : summary.gamemodes) {
        if (mode.attempts == 0) continue;
        const std::string prefix = "gamemode." + std::string(gameModeName(mode.gamemode)) + ".";
        row(prefix + "attempts", std::to_string(mode.attempts));
        row(prefix + "averagePercent", formatDoubleCsv(mode.averagePercent));
        row(prefix + "bestPercent", formatDoubleCsv(mode.bestPercent));
    }
    return out;
}

// --- JSON export -----------------------------------------------------------

json::Value StatsTracker::summaryToJson(const Summary& summary) {
    auto num = [](double value) { return json::Value(value); };
    auto size = [](std::size_t value) { return json::Value(static_cast<std::int64_t>(value)); };

    json::Value obj = json::Value::object();
    obj["bucket"] = json::Value(std::string(bucketName(summary.bucket)));
    obj["totalAttempts"] = size(summary.totalAttempts);
    obj["sessionAttempts"] = size(summary.sessionAttempts);
    obj["completions"] = size(summary.completions);
    obj["deaths"] = size(summary.deaths);
    obj["completionRate"] = num(summary.completionRate);
    obj["totalDurationMs"] = num(summary.totalDurationMs);
    obj["averageDurationMs"] = num(summary.averageDurationMs);
    obj["bestPercent"] = num(summary.bestPercent);
    obj["averagePercent"] = num(summary.averagePercent);
    obj["averageRunLength"] = num(summary.averageRunLength);
    obj["clickSamples"] = size(summary.clickSamples);
    obj["averageCps"] = num(summary.averageCps);
    obj["peakCps"] = num(summary.peakCps);
    obj["holdSamples"] = size(summary.holdSamples);
    obj["averageHoldMs"] = num(summary.averageHoldMs);
    obj["peakHoldMs"] = num(summary.peakHoldMs);

    json::Value timing = json::Value::object();
    timing["sampleCount"] = size(summary.timing.sampleCount);
    timing["earlyCount"] = size(summary.timing.earlyCount);
    timing["lateCount"] = size(summary.timing.lateCount);
    timing["onTimeCount"] = size(summary.timing.onTimeCount);
    timing["earlyRatio"] = num(summary.timing.earlyRatio);
    timing["lateRatio"] = num(summary.timing.lateRatio);
    timing["onTimeRatio"] = num(summary.timing.onTimeRatio);
    timing["meanOffsetMs"] = num(summary.timing.meanOffsetMs);
    timing["meanAbsoluteOffsetMs"] = num(summary.timing.meanAbsoluteOffsetMs);
    timing["stddevMs"] = num(summary.timing.stddevMs);
    timing["consistencyScore"] = num(summary.timing.consistencyScore);
    obj["timing"] = std::move(timing);

    json::Value practice = json::Value::object();
    practice["attempts"] = size(summary.practice.attempts);
    practice["successes"] = size(summary.practice.successes);
    practice["sectionAttempts"] = size(summary.practice.sectionAttempts);
    practice["sectionSuccesses"] = size(summary.practice.sectionSuccesses);
    practice["successRate"] = num(summary.practice.successRate);
    practice["sectionSuccessRate"] = num(summary.practice.sectionSuccessRate);
    practice["averagePercent"] = num(summary.practice.averagePercent);
    practice["averagePracticeSpeed"] = num(summary.practice.averagePracticeSpeed);
    obj["practice"] = std::move(practice);

    json::Value improvement = json::Value::object();
    improvement["available"] = summary.improvement.available;
    improvement["previousAttempts"] = size(summary.improvement.previousAttempts);
    improvement["recentAttempts"] = size(summary.improvement.recentAttempts);
    improvement["bestPercentDelta"] = num(summary.improvement.bestPercentDelta);
    improvement["averagePercentDelta"] = num(summary.improvement.averagePercentDelta);
    improvement["averageRunLengthDelta"] = num(summary.improvement.averageRunLengthDelta);
    improvement["averageDurationMsDelta"] = num(summary.improvement.averageDurationMsDelta);
    improvement["completionRateDelta"] = num(summary.improvement.completionRateDelta);
    obj["improvement"] = std::move(improvement);

    json::Value completion = json::Value::object();
    completion["available"] = summary.completion.available;
    completion["attempts"] = size(summary.completion.attempts);
    completion["completions"] = size(summary.completion.completions);
    completion["probability"] = num(summary.completion.probability);
    completion["lowerBound"] = num(summary.completion.lowerBound);
    completion["upperBound"] = num(summary.completion.upperBound);
    completion["confidence"] = num(summary.completion.confidence);
    completion["minimumSamples"] = size(summary.completion.minimumSamples);
    completion["warning"] = summary.completion.warning;
    obj["completion"] = std::move(completion);

    json::Value deathBuckets = json::Value::array();
    for (std::size_t i = 0; i < kDeathBucketCount; ++i) {
        json::Value cell = json::Value::object();
        cell["startPercent"] = num(deathBucketLowerPercent(i));
        cell["endPercent"] = num(deathBucketUpperPercent(i));
        cell["count"] = size(summary.deathsByBucket.counts[i]);
        cell["share"] = num(summary.deathsByBucket.shares[i]);
        deathBuckets.push(std::move(cell));
    }
    obj["deathBuckets"] = std::move(deathBuckets);

    json::Value levels = json::Value::array();
    for (const auto& level : summary.levels) {
        json::Value entry = json::Value::object();
        entry["levelKey"] = json::Value(level.levelKey);
        entry["levelName"] = json::Value(level.levelName);
        entry["attempts"] = size(level.attempts);
        entry["completions"] = size(level.completions);
        entry["totalDurationMs"] = num(level.totalDurationMs);
        entry["averageDurationMs"] = num(level.averageDurationMs);
        entry["bestPercent"] = num(level.bestPercent);
        entry["averagePercent"] = num(level.averagePercent);
        levels.push(std::move(entry));
    }
    obj["levels"] = std::move(levels);

    json::Value gamemodes = json::Value::array();
    for (const auto& mode : summary.gamemodes) {
        json::Value entry = json::Value::object();
        entry["gamemode"] = json::Value(std::string(gameModeName(mode.gamemode)));
        entry["attempts"] = size(mode.attempts);
        entry["completions"] = size(mode.completions);
        entry["bestPercent"] = num(mode.bestPercent);
        entry["averagePercent"] = num(mode.averagePercent);
        entry["totalDurationMs"] = num(mode.totalDurationMs);
        entry["averageDurationMs"] = num(mode.averageDurationMs);
        entry["completionRate"] = num(mode.completionRate);
        gamemodes.push(std::move(entry));
    }
    obj["gamemodes"] = std::move(gamemodes);

    json::Value sequence = json::Value::array();
    for (double percent : summary.percentSequence) sequence.push(json::Value(percent));
    obj["percentSequence"] = std::move(sequence);

    return obj;
}

std::string StatsTracker::exportJson(const StatsFilter& filter, int indent) const {
    json::Value root = json::Value::object();
    root["schema"] = json::Value(std::string(kAnalyticsSchema));
    root["bucket"] = json::Value(std::string(bucketName(filter.bucket)));
    root["filter"] = filterToJson(filter);

    const Dataset& source = dataset(filter.bucket);
    Dataset filtered;
    for (const auto& record : source.attempts) {
        if (matchesAttempt(filter, record)) filtered.attempts.push_back(record);
    }
    for (const auto& record : source.clicks) {
        if (matchesClick(filter, record)) filtered.clicks.push_back(record);
    }
    for (const auto& record : source.timing) {
        if (matchesTiming(filter, record)) filtered.timing.push_back(record);
    }

    const json::Value records = bucketRecordsToJson(filtered);
    root["attempts"] = records.at("attempts");
    root["clicks"] = records.at("clicks");
    root["timing"] = records.at("timing");
    root["summary"] = summaryToJson(summarize(filter));
    return root.dump(indent);
}

std::string StatsTracker::exportAllJson(int indent) const {
    json::Value root = json::Value::object();
    root["schema"] = json::Value(std::string(kAnalyticsSchema));
    root["unassisted"] = bucketRecordsToJson(dataset(Bucket::Unassisted));
    root["assisted"] = bucketRecordsToJson(dataset(Bucket::Assisted));
    return root.dump(indent);
}

// --- JSON import -----------------------------------------------------------

OperationResult StatsTracker::importJson(std::string_view text) {
    auto parsed = json::parse(text);
    if (!parsed) return OperationResult::failure("invalid JSON: " + parsed.error);
    const json::Value& root = *parsed.value;
    if (!root.isObject()) return OperationResult::failure("analytics document must be a JSON object");
    if (!root.contains("schema") || !root.at("schema").isString() ||
        root.at("schema").asString() != kAnalyticsSchema) {
        return OperationResult::failure("unsupported or missing analytics schema (expected '" +
                                        std::string(kAnalyticsSchema) + "')");
    }

    auto parseBucket = [this](const json::Value& payload, Bucket target, Dataset& out, std::string& error) -> bool {
        if (!payload.isObject()) {
            error = std::string(bucketName(target)) + " payload must be an object";
            return false;
        }
        Dataset temp;

        if (payload.contains("attempts")) {
            const auto& array = payload.at("attempts");
            if (!array.isArray()) {
                error = "attempts must be an array";
                return false;
            }
            for (std::size_t i = 0; i < array.size(); ++i) {
                AttemptRecord record;
                if (!parseAttemptJson(array[i], record, error, i)) return false;
                if (bucketOf(record) != target) {
                    error = "attempt[" + std::to_string(i) + "] belongs to the " +
                            std::string(bucketName(bucketOf(record))) + " bucket but is inside '" +
                            std::string(bucketName(target)) + "'";
                    return false;
                }
                pushRetained(temp.attempts, std::move(record), m_limits.maxAttemptsPerBucket, temp.droppedAttempts);
            }
        }

        if (payload.contains("clicks")) {
            const auto& array = payload.at("clicks");
            if (!array.isArray()) {
                error = "clicks must be an array";
                return false;
            }
            for (std::size_t i = 0; i < array.size(); ++i) {
                ClickRecord record;
                if (!parseClickJson(array[i], record, error, i)) return false;
                if (bucketOf(record) != target) {
                    error = "click[" + std::to_string(i) + "] belongs to the " +
                            std::string(bucketName(bucketOf(record))) + " bucket but is inside '" +
                            std::string(bucketName(target)) + "'";
                    return false;
                }
                pushRetained(temp.clicks, std::move(record), m_limits.maxClickRecordsPerBucket, temp.droppedClickRecords);
            }
        }

        if (payload.contains("timing")) {
            const auto& array = payload.at("timing");
            if (!array.isArray()) {
                error = "timing must be an array";
                return false;
            }
            for (std::size_t i = 0; i < array.size(); ++i) {
                TimingRecord record;
                if (!parseTimingJson(array[i], record, error, i)) return false;
                if (bucketOf(record) != target) {
                    error = "timing[" + std::to_string(i) + "] belongs to the " +
                            std::string(bucketName(bucketOf(record))) + " bucket but is inside '" +
                            std::string(bucketName(target)) + "'";
                    return false;
                }
                pushRetained(temp.timing, std::move(record), m_limits.maxTimingRecordsPerBucket, temp.droppedTimingRecords);
            }
        }

        out = std::move(temp);
        return true;
    };

    if (root.contains("unassisted") || root.contains("assisted")) {
        std::optional<Dataset> unassisted;
        std::optional<Dataset> assisted;
        std::string error;
        if (root.contains("unassisted")) {
            Dataset parsedBucket;
            if (!parseBucket(root.at("unassisted"), Bucket::Unassisted, parsedBucket, error)) {
                return OperationResult::failure(error);
            }
            unassisted = std::move(parsedBucket);
        }
        if (root.contains("assisted")) {
            Dataset parsedBucket;
            if (!parseBucket(root.at("assisted"), Bucket::Assisted, parsedBucket, error)) {
                return OperationResult::failure(error);
            }
            assisted = std::move(parsedBucket);
        }
        // Commit only after every bucket parsed and validated.
        if (unassisted) m_data[bucketIndex(Bucket::Unassisted)] = std::move(*unassisted);
        if (assisted) m_data[bucketIndex(Bucket::Assisted)] = std::move(*assisted);
        return OperationResult::success("imported analytics snapshot");
    }

    if (root.contains("bucket")) {
        if (!root.at("bucket").isString()) {
            return OperationResult::failure("'bucket' must be 'unassisted' or 'assisted'");
        }
        const std::string& name = root.at("bucket").asString();
        Bucket target;
        if (name == "unassisted") target = Bucket::Unassisted;
        else if (name == "assisted") target = Bucket::Assisted;
        else return OperationResult::failure("'bucket' must be 'unassisted' or 'assisted'");
        Dataset parsedBucket;
        std::string error;
        if (!parseBucket(root, target, parsedBucket, error)) return OperationResult::failure(error);
        m_data[bucketIndex(target)] = std::move(parsedBucket);
        return OperationResult::success("imported " + name + " analytics bucket");
    }

    return OperationResult::failure("expected 'unassisted'/'assisted' buckets or a single-bucket document");
}

} // namespace pulse::analytics
