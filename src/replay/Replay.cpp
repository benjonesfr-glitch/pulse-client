#include "replay/Replay.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstring>
#include <fstream>
#include <limits>
#include <system_error>

namespace pulse {

namespace {

std::uint16_t readU16(const std::uint8_t* data) {
    return static_cast<std::uint16_t>(data[0]) | (static_cast<std::uint16_t>(data[1]) << 8);
}

std::uint32_t readU32(const std::uint8_t* data) {
    return static_cast<std::uint32_t>(data[0]) | (static_cast<std::uint32_t>(data[1]) << 8)
        | (static_cast<std::uint32_t>(data[2]) << 16) | (static_cast<std::uint32_t>(data[3]) << 24);
}

void appendU16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
}

void appendU32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    out.push_back(static_cast<std::uint8_t>(value & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
}

void setError(std::string* error, std::string text) {
    if (error) *error = std::move(text);
}

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string trim(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return std::string(text.substr(begin, end - begin));
}

std::string lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool readFileBytes(const std::filesystem::path& path, std::size_t maxBytes, std::vector<std::uint8_t>& out, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) {
        setError(error, "file does not exist: " + path.string());
        return false;
    }
    auto size = std::filesystem::file_size(path, ec);
    if (ec) {
        setError(error, "cannot stat file: " + path.string());
        return false;
    }
    if (size > maxBytes) {
        setError(error, "file exceeds size limit");
        return false;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        setError(error, "cannot open file: " + path.string());
        return false;
    }
    out.resize(static_cast<std::size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size))) {
        out.clear();
        setError(error, "cannot read file: " + path.string());
        return false;
    }
    return true;
}

bool writeFileBytes(const std::filesystem::path& path, std::span<const std::uint8_t> bytes, std::string* error) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            setError(error, "cannot create directory: " + path.parent_path().string());
            return false;
        }
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        setError(error, "cannot open file for writing: " + path.string());
        return false;
    }
    if (!bytes.empty()) {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    out.flush();
    if (!out) {
        setError(error, "cannot write file: " + path.string());
        return false;
    }
    return true;
}

bool stringField(const json::Value& obj, std::string_view key, std::string& out, std::string* error) {
    if (!obj.contains(key)) return true;
    const auto& value = obj.at(key);
    if (!value.isString()) {
        setError(error, "metadata field '" + std::string(key) + "' must be a string");
        return false;
    }
    if (value.asString().size() > kReplayMaxTextLength) {
        setError(error, "metadata field '" + std::string(key) + "' exceeds text limit");
        return false;
    }
    out = value.asString();
    return true;
}

bool intField(const json::Value& obj, std::string_view key, std::int64_t& out, std::int64_t minValue, std::int64_t maxValue, std::string* error) {
    if (!obj.contains(key)) return true;
    const auto& value = obj.at(key);
    if (!value.isNumber()) {
        setError(error, "metadata field '" + std::string(key) + "' must be a number");
        return false;
    }
    double number = value.asNumber();
    if (!(number >= static_cast<double>(minValue) && number <= static_cast<double>(maxValue))) {
        setError(error, "metadata field '" + std::string(key) + "' is out of range");
        return false;
    }
    out = static_cast<std::int64_t>(number);
    return true;
}

bool boolField(const json::Value& obj, std::string_view key, bool& out, std::string* error) {
    if (!obj.contains(key)) return true;
    const auto& value = obj.at(key);
    if (!value.isBool()) {
        setError(error, "metadata field '" + std::string(key) + "' must be a boolean");
        return false;
    }
    out = value.asBool();
    return true;
}

constexpr std::array<std::uint8_t, 8> kJournalMagic = {'P', 'U', 'L', 'S', 'E', 'J', 'R', 'N'};

} // namespace

// ---------------------------------------------------------------------------
// ReplayCodec
// ---------------------------------------------------------------------------

std::uint32_t ReplayCodec::checksum(std::span<const std::uint8_t> bytes) {
    std::uint32_t hash = 0x811C9DC5u;
    for (std::uint8_t byte : bytes) {
        hash ^= byte;
        hash *= 0x01000193u;
    }
    return hash;
}

json::Value ReplayCodec::metadataToJson(const ReplayMetadata& meta) {
    json::Value root = json::Value::object();
    root["formatVersion"] = static_cast<int>(kReplayFileFormatVersion);
    root["clientVersion"] = meta.clientVersion;
    root["gameVersion"] = meta.gameVersion;
    root["levelId"] = meta.levelId;
    root["levelName"] = meta.levelName;
    root["creatorName"] = meta.creatorName;
    root["levelFingerprint"] = meta.levelFingerprint;
    root["durationTicks"] = static_cast<std::int64_t>(meta.durationTicks);
    root["createdAt"] = meta.createdAt;
    root["modifiedAt"] = meta.modifiedAt;
    root["notes"] = meta.notes;
    json::Value tags = json::Value::array();
    for (const auto& tag : meta.tags) tags.push(tag);
    root["tags"] = std::move(tags);
    json::Value flags = json::Value::object();
    flags["assisted"] = meta.assisted;
    flags["practice"] = meta.practice;
    flags["platformer"] = meta.platformer;
    flags["dual"] = meta.dual;
    flags["manual"] = meta.manual;
    root["flags"] = std::move(flags);
    root["startState"] = meta.startState;
    root["simulationSettings"] = meta.simulationSettings;
    return root;
}

std::optional<ReplayMetadata> ReplayCodec::metadataFromJson(const json::Value& value, std::string* error) {
    if (!value.isObject()) {
        setError(error, "replay header must be a JSON object");
        return std::nullopt;
    }
    ReplayMetadata meta;
    std::int64_t version = kReplayFileFormatVersion;
    if (!intField(value, "formatVersion", version, 0, 65535, error)) return std::nullopt;
    if (version != static_cast<std::int64_t>(kReplayFileFormatVersion)) {
        setError(error, "unsupported replay format version " + std::to_string(version));
        return std::nullopt;
    }
    meta.formatVersion = static_cast<std::uint16_t>(version);
    if (!stringField(value, "clientVersion", meta.clientVersion, error)) return std::nullopt;
    if (!stringField(value, "gameVersion", meta.gameVersion, error)) return std::nullopt;
    if (!stringField(value, "levelId", meta.levelId, error)) return std::nullopt;
    if (!stringField(value, "levelName", meta.levelName, error)) return std::nullopt;
    if (!stringField(value, "creatorName", meta.creatorName, error)) return std::nullopt;
    if (!stringField(value, "levelFingerprint", meta.levelFingerprint, error)) return std::nullopt;
    if (!stringField(value, "notes", meta.notes, error)) return std::nullopt;

    std::int64_t duration = 0;
    if (!intField(value, "durationTicks", duration, 0, std::numeric_limits<std::uint32_t>::max(), error)) return std::nullopt;
    meta.durationTicks = static_cast<std::uint32_t>(duration);
    if (!intField(value, "createdAt", meta.createdAt, std::numeric_limits<std::int64_t>::min() / 2, std::numeric_limits<std::int64_t>::max() / 2, error)) return std::nullopt;
    if (!intField(value, "modifiedAt", meta.modifiedAt, std::numeric_limits<std::int64_t>::min() / 2, std::numeric_limits<std::int64_t>::max() / 2, error)) return std::nullopt;

    if (value.contains("tags")) {
        const auto& tags = value.at("tags");
        if (!tags.isArray()) {
            setError(error, "metadata field 'tags' must be an array");
            return std::nullopt;
        }
        if (tags.size() > kReplayMaxTags) {
            setError(error, "metadata field 'tags' exceeds maximum tag count");
            return std::nullopt;
        }
        for (const auto& tag : tags.asArray()) {
            if (!tag.isString()) {
                setError(error, "metadata 'tags' entries must be strings");
                return std::nullopt;
            }
            if (tag.asString().empty() || tag.asString().size() > kReplayMaxTagLength) {
                setError(error, "metadata tag length is out of range");
                return std::nullopt;
            }
            meta.tags.push_back(tag.asString());
        }
    }

    if (value.contains("flags")) {
        const auto& flags = value.at("flags");
        if (!flags.isObject()) {
            setError(error, "metadata field 'flags' must be an object");
            return std::nullopt;
        }
        if (!boolField(flags, "assisted", meta.assisted, error)) return std::nullopt;
        if (!boolField(flags, "practice", meta.practice, error)) return std::nullopt;
        if (!boolField(flags, "platformer", meta.platformer, error)) return std::nullopt;
        if (!boolField(flags, "dual", meta.dual, error)) return std::nullopt;
        if (!boolField(flags, "manual", meta.manual, error)) return std::nullopt;
    }

    if (value.contains("startState")) meta.startState = value.at("startState");
    if (value.contains("simulationSettings")) meta.simulationSettings = value.at("simulationSettings");
    return meta;
}

OperationResult ReplayCodec::validate(const Replay& replay) {
    const auto& meta = replay.metadata;
    if (meta.formatVersion != kReplayFormatVersion) {
        return OperationResult::failure("unsupported replay format version " + std::to_string(meta.formatVersion));
    }
    auto checkText = [](const std::string& text, const char* name) -> OperationResult {
        if (text.size() > kReplayMaxTextLength) {
            return OperationResult::failure(std::string("metadata field '") + name + "' exceeds text limit");
        }
        return OperationResult::success();
    };
    for (const auto& [text, name] : std::array<std::pair<const std::string*, const char*>, 7>{{
             {&meta.clientVersion, "clientVersion"}, {&meta.gameVersion, "gameVersion"},
             {&meta.levelId, "levelId"}, {&meta.levelName, "levelName"},
             {&meta.creatorName, "creatorName"}, {&meta.levelFingerprint, "levelFingerprint"},
             {&meta.notes, "notes"}}}) {
        auto result = checkText(*text, name);
        if (!result) return result;
    }
    if (meta.tags.size() > kReplayMaxTags) {
        return OperationResult::failure("metadata 'tags' exceeds maximum tag count");
    }
    for (const auto& tag : meta.tags) {
        if (tag.empty() || tag.size() > kReplayMaxTagLength) {
            return OperationResult::failure("metadata tag length is out of range");
        }
    }
    if (!meta.startState.isObject() || !meta.simulationSettings.isObject()) {
        return OperationResult::failure("startState and simulationSettings must be JSON objects");
    }
    if (replay.events.size() > kReplayMaxEvents) {
        return OperationResult::failure("replay event count exceeds limit");
    }
    const ReplayEvent* previous = nullptr;
    for (const auto& event : replay.events) {
        if (!isValidReplayPlayer(event.player)) {
            return OperationResult::failure("event has invalid player id " + std::to_string(event.player));
        }
        if (!isValidReplayButton(event.button)) {
            return OperationResult::failure("event has invalid button id " + std::to_string(event.button));
        }
        if (!isValidReplayOrigin(event.origin)) {
            return OperationResult::failure("event has invalid origin " + std::to_string(event.origin));
        }
        if (event.tick > meta.durationTicks) {
            return OperationResult::failure("event tick exceeds replay duration");
        }
        if (previous && compareReplayEvents(*previous, event) >= 0) {
            return OperationResult::failure("events are not in strictly increasing order at tick " + std::to_string(event.tick));
        }
        previous = &event;
    }
    return OperationResult::success();
}

std::optional<std::vector<std::uint8_t>> ReplayCodec::encode(const Replay& replay, std::string* error) {
    auto valid = validate(replay);
    if (!valid) {
        setError(error, valid.message);
        return std::nullopt;
    }
    json::Value header = metadataToJson(replay.metadata);
    std::string headerText = header.dump();
    if (headerText.size() > kReplayMaxHeaderBytes) {
        setError(error, "replay header exceeds size limit");
        return std::nullopt;
    }
    const std::uint64_t count = replay.events.size();
    const std::uint64_t total = 8ull + 2ull + 2ull + 4ull + headerText.size() + 4ull + count * 8ull + 4ull;
    if (total > kReplayMaxBytes) {
        setError(error, "replay exceeds 64 MiB size limit");
        return std::nullopt;
    }
    std::vector<std::uint8_t> out;
    out.reserve(static_cast<std::size_t>(total));
    out.insert(out.end(), kReplayMagic.begin(), kReplayMagic.end());
    appendU16(out, kReplayFileFormatVersion);
    appendU16(out, 0);
    appendU32(out, static_cast<std::uint32_t>(headerText.size()));
    out.insert(out.end(), headerText.begin(), headerText.end());
    appendU32(out, static_cast<std::uint32_t>(count));
    for (const auto& event : replay.events) {
        appendU32(out, event.tick);
        out.push_back(event.player);
        out.push_back(event.button);
        out.push_back(event.down ? 1u : 0u);
        out.push_back(event.origin);
    }
    appendU32(out, checksum(std::span<const std::uint8_t>(out.data(), out.size())));
    return out;
}

std::optional<Replay> ReplayCodec::decode(std::span<const std::uint8_t> bytes, std::string* error) {
    if (bytes.size() > kReplayMaxBytes) {
        setError(error, "replay exceeds 64 MiB size limit");
        return std::nullopt;
    }
    if (bytes.size() < 24) {
        setError(error, "replay data is truncated");
        return std::nullopt;
    }
    if (!std::equal(kReplayMagic.begin(), kReplayMagic.end(), bytes.begin())) {
        setError(error, "invalid replay magic");
        return std::nullopt;
    }
    const std::uint16_t version = readU16(bytes.data() + 8);
    if (version != kReplayFileFormatVersion) {
        setError(error, "unsupported replay format version " + std::to_string(version));
        return std::nullopt;
    }
    const std::uint16_t reserved = readU16(bytes.data() + 10);
    if (reserved != 0) {
        setError(error, "replay header has non-zero reserved flags");
        return std::nullopt;
    }
    const std::uint32_t headerLen = readU32(bytes.data() + 12);
    if (headerLen > kReplayMaxHeaderBytes) {
        setError(error, "replay header exceeds size limit");
        return std::nullopt;
    }
    const std::uint64_t fixedFront = 16ull + headerLen;
    if (fixedFront + 4ull + 4ull > bytes.size()) {
        setError(error, "replay data is truncated");
        return std::nullopt;
    }
    const std::uint32_t eventCount = readU32(bytes.data() + fixedFront);
    if (eventCount > kReplayMaxEvents) {
        setError(error, "replay event count exceeds limit");
        return std::nullopt;
    }
    const std::uint64_t expected = fixedFront + 4ull + static_cast<std::uint64_t>(eventCount) * 8ull + 4ull;
    if (expected > kReplayMaxBytes) {
        setError(error, "replay exceeds 64 MiB size limit");
        return std::nullopt;
    }
    if (bytes.size() < expected) {
        setError(error, "replay data is truncated");
        return std::nullopt;
    }
    if (bytes.size() > expected) {
        setError(error, "trailing bytes after replay payload");
        return std::nullopt;
    }
    const std::uint32_t stored = readU32(bytes.data() + expected - 4);
    const std::uint32_t actual = checksum(bytes.subspan(0, static_cast<std::size_t>(expected - 4)));
    if (stored != actual) {
        setError(error, "replay checksum mismatch");
        return std::nullopt;
    }
    auto headerText = std::string_view(reinterpret_cast<const char*>(bytes.data() + 16), headerLen);
    auto parsed = json::parse(headerText);
    if (!parsed) {
        setError(error, "replay header JSON is invalid: " + parsed.error);
        return std::nullopt;
    }
    auto meta = metadataFromJson(*parsed.value, error);
    if (!meta) return std::nullopt;

    Replay replay;
    replay.metadata = std::move(*meta);
    replay.events.reserve(eventCount);
    std::uint64_t offset = fixedFront + 4ull;
    for (std::uint32_t i = 0; i < eventCount; ++i) {
        const std::uint8_t* record = bytes.data() + offset;
        ReplayEvent event;
        event.tick = readU32(record);
        event.player = record[4];
        event.button = record[5];
        if (record[6] > 1) {
            setError(error, "event has invalid down flag");
            return std::nullopt;
        }
        event.down = record[6] == 1;
        event.origin = record[7];
        replay.events.push_back(event);
        offset += 8;
    }
    auto valid = validate(replay);
    if (!valid) {
        setError(error, valid.message);
        return std::nullopt;
    }
    return replay;
}

std::optional<Replay> ReplayCodec::decode(const std::vector<std::uint8_t>& bytes, std::string* error) {
    return decode(std::span<const std::uint8_t>(bytes.data(), bytes.size()), error);
}

// ---------------------------------------------------------------------------
// ReplayRecorder
// ---------------------------------------------------------------------------

ReplayRecorder::ReplayRecorder(ReplayMetadata metadata, std::size_t maxEvents)
    : m_metadata(std::move(metadata)),
      m_maxEvents(std::min(maxEvents, kReplayMaxEvents)) {
    if (m_maxEvents == 0) m_maxEvents = 1;
    m_metadata.formatVersion = kReplayFormatVersion;
}

void ReplayRecorder::reset() {
    m_events.clear();
    m_lastTick = 0;
    m_hasEvents = false;
    for (auto& player : m_held) player.fill(false);
}

OperationResult ReplayRecorder::begin(ReplayMetadata metadata) {
    m_metadata = std::move(metadata);
    m_metadata.formatVersion = kReplayFormatVersion;
    reset();
    return OperationResult::success();
}

OperationResult ReplayRecorder::append(std::uint32_t tick, std::uint8_t player, std::uint8_t button, bool down, std::uint8_t origin) {
    if (!isValidReplayPlayer(player)) return OperationResult::failure("invalid player id");
    if (!isValidReplayButton(button)) return OperationResult::failure("invalid button id");
    if (!isValidReplayOrigin(origin)) return OperationResult::failure("invalid event origin");
    if (m_events.size() >= m_maxEvents) return OperationResult::failure("recorder event limit reached");
    if (m_hasEvents && tick < m_lastTick) return OperationResult::failure("event tick is earlier than the previous event");
    ReplayEvent event{tick, player, button, down, origin};
    m_events.push_back(event);
    m_lastTick = tick;
    m_hasEvents = true;
    return OperationResult::success();
}

OperationResult ReplayRecorder::recordPress(std::uint32_t tick, std::uint8_t player, std::uint8_t button) {
    if (!isValidReplayPlayer(player)) return OperationResult::failure("invalid player id");
    if (!isValidReplayButton(button)) return OperationResult::failure("invalid button id");
    if (m_held[player - 1][button]) return OperationResult::failure("button is already held");
    auto result = append(tick, player, button, true, static_cast<std::uint8_t>(ReplayOrigin::Original));
    if (result) m_held[player - 1][button] = true;
    return result;
}

OperationResult ReplayRecorder::recordRelease(std::uint32_t tick, std::uint8_t player, std::uint8_t button) {
    if (!isValidReplayPlayer(player)) return OperationResult::failure("invalid player id");
    if (!isValidReplayButton(button)) return OperationResult::failure("invalid button id");
    if (!m_held[player - 1][button]) return OperationResult::failure("button is not held");
    auto result = append(tick, player, button, false, static_cast<std::uint8_t>(ReplayOrigin::Original));
    if (result) m_held[player - 1][button] = false;
    return result;
}

OperationResult ReplayRecorder::record(const ReplayEvent& event) {
    if (!isValidReplayPlayer(event.player)) return OperationResult::failure("invalid player id");
    if (!isValidReplayButton(event.button)) return OperationResult::failure("invalid button id");
    if (!isValidReplayOrigin(event.origin)) return OperationResult::failure("invalid event origin");
    bool& held = m_held[event.player - 1][event.button];
    if (event.down && held) return OperationResult::failure("button is already held");
    if (!event.down && !held) return OperationResult::failure("button is not held");
    auto result = append(event.tick, event.player, event.button, event.down, event.origin);
    if (result) held = event.down;
    return result;
}

void ReplayRecorder::setDurationTicks(std::uint32_t ticks) {
    m_metadata.durationTicks = ticks;
}

bool ReplayRecorder::isHeld(std::uint8_t player, std::uint8_t button) const {
    if (!isValidReplayPlayer(player) || !isValidReplayButton(button)) return false;
    return m_held[player - 1][button];
}

std::optional<Replay> ReplayRecorder::snapshot(std::string* error) const {
    Replay result;
    result.metadata = m_metadata;
    result.metadata.formatVersion = kReplayFormatVersion;
    result.events = m_events;
    std::stable_sort(result.events.begin(), result.events.end(), replayEventLess);
    std::uint32_t maxTick = result.metadata.durationTicks;
    if (!result.events.empty()) maxTick = std::max(maxTick, result.events.back().tick);
    result.metadata.durationTicks = maxTick;
    auto valid = ReplayCodec::validate(result);
    if (!valid) {
        setError(error, valid.message);
        return std::nullopt;
    }
    return result;
}

// ---------------------------------------------------------------------------
// ReplayPlayback
// ---------------------------------------------------------------------------

OperationResult ReplayPlayback::load(const Replay& replay) {
    auto valid = ReplayCodec::validate(replay);
    if (!valid) return OperationResult::failure(valid.message);
    m_replay = replay;
    m_durationTicks = replay.metadata.durationTicks;
    reset();
    return OperationResult::success();
}

void ReplayPlayback::unload() {
    m_replay.reset();
    m_durationTicks = 0;
    m_tick = 0;
    m_cursor = 0;
    for (auto& player : m_down) player.fill(false);
}

void ReplayPlayback::apply(const ReplayEvent& event) {
    if (!isValidReplayPlayer(event.player) || !isValidReplayButton(event.button)) return;
    m_down[event.player - 1][event.button] = event.down;
}

void ReplayPlayback::reset() {
    m_tick = 0;
    m_cursor = 0;
    for (auto& player : m_down) player.fill(false);
}

OperationResult ReplayPlayback::seek(std::uint32_t tick) {
    if (!m_replay) return OperationResult::failure("no replay loaded");
    reset();
    m_tick = tick;
    const auto& events = m_replay->events;
    while (m_cursor < events.size() && events[m_cursor].tick <= tick) {
        apply(events[m_cursor]);
        ++m_cursor;
    }
    return OperationResult::success();
}

std::vector<ReplayEvent> ReplayPlayback::advanceTo(std::uint32_t tick) {
    std::vector<ReplayEvent> fired;
    if (!m_replay || tick < m_tick) return fired;
    m_tick = tick;
    const auto& events = m_replay->events;
    while (m_cursor < events.size() && events[m_cursor].tick <= tick) {
        fired.push_back(events[m_cursor]);
        apply(events[m_cursor]);
        ++m_cursor;
    }
    return fired;
}

bool ReplayPlayback::isDown(std::uint8_t player, std::uint8_t button) const {
    if (!isValidReplayPlayer(player) || !isValidReplayButton(button)) return false;
    return m_down[player - 1][button];
}

// ---------------------------------------------------------------------------
// ReplayLibrary
// ---------------------------------------------------------------------------

ReplayLibrary::ReplayLibrary(std::filesystem::path directory)
    : m_directory(std::move(directory)) {}

bool ReplayLibrary::isValidId(std::string_view id) {
    if (id.empty() || id.size() > 128) return false;
    if (id == "." || id == "..") return false;
    for (char c : id) {
        const unsigned char ch = static_cast<unsigned char>(c);
        if (!(std::isalnum(ch) || c == '-' || c == '_')) return false;
    }
    return true;
}

std::string ReplayLibrary::sanitizeBaseName(std::string_view name) {
    std::string out;
    bool lastDash = false;
    for (char c : name) {
        const unsigned char ch = static_cast<unsigned char>(c);
        if (std::isalnum(ch) || c == '_') {
            out.push_back(static_cast<char>(std::tolower(ch)));
            lastDash = false;
        } else if (!lastDash && !out.empty()) {
            out.push_back('-');
            lastDash = true;
        }
        if (out.size() >= 80) break;
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    if (out.empty()) out = "replay";
    return out;
}

OperationResult ReplayLibrary::ensureDirectory() const {
    std::error_code ec;
    std::filesystem::create_directories(m_directory, ec);
    if (ec) return OperationResult::failure("cannot create replay directory: " + ec.message());
    if (!std::filesystem::is_directory(m_directory, ec)) {
        return OperationResult::failure("replay directory path is not a directory");
    }
    return OperationResult::success();
}

std::filesystem::path ReplayLibrary::pathFor(std::string_view id) const {
    return m_directory / (std::string(id) + ".pulse");
}

OperationResult ReplayLibrary::saveNew(const Replay& replay, const std::string& desiredBaseName, std::string* outId) {
    auto dir = ensureDirectory();
    if (!dir) return dir;
    std::string validationError;
    auto encoded = ReplayCodec::encode(replay, &validationError);
    if (!encoded) {
        return OperationResult::failure(validationError.empty() ? "replay failed validation" : validationError);
    }
    std::string base = desiredBaseName.empty() ? (replay.metadata.levelName.empty() ? "replay" : replay.metadata.levelName) : desiredBaseName;
    base = sanitizeBaseName(base);
    std::string candidate = base;
    std::error_code ec;
    for (int suffix = 2; suffix < 1000000; ++suffix) {
        if (!std::filesystem::exists(pathFor(candidate), ec) && !ec) break;
        candidate = base + "-" + std::to_string(suffix);
        ec.clear();
    }
    if (std::filesystem::exists(pathFor(candidate), ec)) {
        return OperationResult::failure("could not allocate a unique replay id");
    }
    Replay copy = replay;
    std::int64_t now = nowMs();
    if (copy.metadata.createdAt == 0) copy.metadata.createdAt = now;
    copy.metadata.modifiedAt = now;
    auto stamped = ReplayCodec::encode(copy, nullptr);
    if (!stamped) return OperationResult::failure("replay failed validation");
    std::string writeError;
    if (!writeFileBytes(pathFor(candidate), *stamped, &writeError)) {
        return OperationResult::failure(writeError);
    }
    if (outId) *outId = candidate;
    return OperationResult::success(candidate);
}

OperationResult ReplayLibrary::overwrite(std::string_view id, const Replay& replay) {
    if (!isValidId(id)) return OperationResult::failure("invalid replay id");
    if (!contains(id)) return OperationResult::failure("replay does not exist: " + std::string(id));
    Replay copy = replay;
    copy.metadata.modifiedAt = nowMs();
    std::string error;
    auto encoded = ReplayCodec::encode(copy, &error);
    if (!encoded) return OperationResult::failure(error);
    auto path = pathFor(id);
    auto temp = path;
    temp += ".tmp";
    if (!writeFileBytes(temp, *encoded, &error)) return OperationResult::failure(error);
    std::error_code ec;
    std::filesystem::remove(path, ec);
    ec.clear();
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return OperationResult::failure("cannot replace replay file: " + ec.message());
    }
    return OperationResult::success();
}

std::optional<Replay> ReplayLibrary::load(std::string_view id, std::string* error) const {
    if (!isValidId(id)) {
        setError(error, "invalid replay id");
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(pathFor(id), kReplayMaxBytes, bytes, error)) return std::nullopt;
    return ReplayCodec::decode(bytes, error);
}

bool ReplayLibrary::contains(std::string_view id) const {
    if (!isValidId(id)) return false;
    std::error_code ec;
    return std::filesystem::is_regular_file(pathFor(id), ec);
}

std::vector<ReplayLibraryEntry> ReplayLibrary::list() const {
    std::vector<ReplayLibraryEntry> entries;
    std::error_code ec;
    if (!std::filesystem::is_directory(m_directory, ec)) return entries;
    for (const auto& item : std::filesystem::directory_iterator(m_directory, ec)) {
        if (ec) break;
        if (!item.is_regular_file(ec)) continue;
        const auto& path = item.path();
        if (path.extension() != ".pulse") continue;
        std::string id = path.stem().string();
        if (!isValidId(id)) continue;
        std::string error;
        auto replay = load(id, &error);
        if (!replay) continue;
        ReplayLibraryEntry entry;
        entry.id = id;
        entry.fileName = path.filename().string();
        entry.name = replay->metadata.levelName.empty() ? id : replay->metadata.levelName;
        entry.levelId = replay->metadata.levelId;
        entry.levelName = replay->metadata.levelName;
        entry.tags = replay->metadata.tags;
        entry.durationTicks = replay->metadata.durationTicks;
        entry.eventCount = replay->events.size();
        entry.modifiedAt = replay->metadata.modifiedAt;
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    return entries;
}

std::vector<ReplayLibraryEntry> ReplayLibrary::search(const ReplaySearchQuery& query) const {
    std::vector<ReplayLibraryEntry> out;
    const std::string text = lower(query.text);
    const std::string tag = lower(query.tag);
    for (const auto& entry : list()) {
        if (!query.levelId.empty() && entry.levelId != query.levelId) continue;
        if (!tag.empty()) {
            bool hasTag = false;
            for (const auto& entryTag : entry.tags) {
                if (lower(entryTag) == tag) {
                    hasTag = true;
                    break;
                }
            }
            if (!hasTag) continue;
        }
        if (!text.empty()) {
            std::string haystack = lower(entry.id + "\n" + entry.name + "\n" + entry.levelName + "\n" + entry.levelId);
            std::string error;
            if (auto replay = load(entry.id, &error)) {
                haystack += "\n" + lower(replay->metadata.notes);
                for (const auto& entryTag : replay->metadata.tags) haystack += "\n" + lower(entryTag);
            }
            for (const auto& entryTag : entry.tags) haystack += "\n" + lower(entryTag);
            if (haystack.find(text) == std::string::npos) continue;
        }
        out.push_back(entry);
    }
    return out;
}

OperationResult ReplayLibrary::rename(std::string_view id, const std::string& newName) {
    if (newName.empty() || newName.size() > kReplayMaxTextLength) {
        return OperationResult::failure("replay name is empty or too long");
    }
    std::string error;
    auto replay = load(id, &error);
    if (!replay) return OperationResult::failure(error);
    replay->metadata.levelName = trim(newName);
    return overwrite(id, *replay);
}

OperationResult ReplayLibrary::duplicate(std::string_view id, std::string* outId) {
    std::string error;
    auto replay = load(id, &error);
    if (!replay) return OperationResult::failure(error);
    std::string base = std::string(id) + "-copy";
    if (!replay->metadata.levelName.empty()) replay->metadata.levelName += " copy";
    return saveNew(*replay, base, outId);
}

OperationResult ReplayLibrary::updateTags(std::string_view id, const std::vector<std::string>& tags) {
    if (tags.size() > kReplayMaxTags) return OperationResult::failure("too many tags");
    std::vector<std::string> cleaned;
    for (const auto& raw : tags) {
        std::string tag = trim(raw);
        if (tag.empty()) return OperationResult::failure("tag must not be empty");
        if (tag.size() > kReplayMaxTagLength) return OperationResult::failure("tag is too long");
        if (std::find(cleaned.begin(), cleaned.end(), tag) == cleaned.end()) cleaned.push_back(std::move(tag));
    }
    std::string error;
    auto replay = load(id, &error);
    if (!replay) return OperationResult::failure(error);
    replay->metadata.tags = std::move(cleaned);
    return overwrite(id, *replay);
}

OperationResult ReplayLibrary::updateNotes(std::string_view id, const std::string& notes) {
    if (notes.size() > kReplayMaxTextLength) return OperationResult::failure("notes exceed text limit");
    std::string error;
    auto replay = load(id, &error);
    if (!replay) return OperationResult::failure(error);
    replay->metadata.notes = notes;
    return overwrite(id, *replay);
}

OperationResult ReplayLibrary::remove(std::string_view id) {
    if (!isValidId(id)) return OperationResult::failure("invalid replay id");
    std::error_code ec;
    if (!std::filesystem::is_regular_file(pathFor(id), ec)) {
        return OperationResult::failure("replay does not exist: " + std::string(id));
    }
    if (!std::filesystem::remove(pathFor(id), ec) || ec) {
        return OperationResult::failure("cannot remove replay file");
    }
    return OperationResult::success();
}

std::optional<std::vector<std::uint8_t>> ReplayLibrary::exportReplay(std::string_view id, std::string* error) const {
    if (!isValidId(id)) {
        setError(error, "invalid replay id");
        return std::nullopt;
    }
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(pathFor(id), kReplayMaxBytes, bytes, error)) return std::nullopt;
    return bytes;
}

OperationResult ReplayLibrary::importReplay(std::span<const std::uint8_t> bytes, const std::string& desiredBaseName, std::string* outId) {
    std::string error;
    auto replay = ReplayCodec::decode(bytes, &error);
    if (!replay) return OperationResult::failure(error);
    std::string base = desiredBaseName.empty() ? replay->metadata.levelName : desiredBaseName;
    if (base.empty()) base = "imported";
    return saveNew(*replay, base, outId);
}

OperationResult ReplayLibrary::writeJournal(const std::filesystem::path& journalPath, const Replay& replay) {
    std::string error;
    auto encoded = ReplayCodec::encode(replay, &error);
    if (!encoded) return OperationResult::failure(error);
    std::vector<std::uint8_t> bytes;
    bytes.reserve(kJournalMagic.size() + encoded->size());
    bytes.insert(bytes.end(), kJournalMagic.begin(), kJournalMagic.end());
    bytes.insert(bytes.end(), encoded->begin(), encoded->end());
    auto temp = journalPath;
    temp += ".tmp";
    if (!writeFileBytes(temp, bytes, &error)) return OperationResult::failure(error);
    std::error_code ec;
    std::filesystem::remove(journalPath, ec);
    ec.clear();
    std::filesystem::rename(temp, journalPath, ec);
    if (ec) {
        std::filesystem::remove(temp, ec);
        return OperationResult::failure("cannot commit journal file: " + ec.message());
    }
    return OperationResult::success();
}

std::optional<Replay> ReplayLibrary::readJournal(const std::filesystem::path& journalPath, std::string* error) {
    std::vector<std::uint8_t> bytes;
    if (!readFileBytes(journalPath, kReplayMaxBytes + kJournalMagic.size(), bytes, error)) return std::nullopt;
    if (bytes.size() < kJournalMagic.size() || !std::equal(kJournalMagic.begin(), kJournalMagic.end(), bytes.begin())) {
        setError(error, "invalid journal magic");
        return std::nullopt;
    }
    return ReplayCodec::decode(std::span<const std::uint8_t>(bytes.data() + kJournalMagic.size(), bytes.size() - kJournalMagic.size()), error);
}

std::vector<std::filesystem::path> ReplayLibrary::findJournals(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(directory, ec)) return out;
    for (const auto& item : std::filesystem::directory_iterator(directory, ec)) {
        if (ec) break;
        if (!item.is_regular_file(ec)) continue;
        if (item.path().extension() == ".journal") out.push_back(item.path());
    }
    std::sort(out.begin(), out.end());
    return out;
}

OperationResult ReplayLibrary::recoverJournals(const std::filesystem::path& directory, std::vector<std::string>* outIds) {
    ReplayLibrary library(directory);
    auto dir = library.ensureDirectory();
    if (!dir) return dir;
    OperationResult result = OperationResult::success();
    for (const auto& journal : findJournals(directory)) {
        std::string error;
        auto replay = readJournal(journal, &error);
        if (!replay) {
            return OperationResult::failure("journal recovery failed for " + journal.filename().string() + ": " + error);
        }
        std::string base = journal.stem().string();
        if (!base.empty() && base.back() == '.') base.pop_back();
        std::string id;
        auto saved = library.saveNew(*replay, base, &id);
        if (!saved) return OperationResult::failure("journal recovery failed: " + saved.message);
        if (outIds) outIds->push_back(id);
        auto cleared = clearJournal(journal);
        if (!cleared) return cleared;
    }
    return result;
}

OperationResult ReplayLibrary::clearJournal(const std::filesystem::path& journalPath) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(journalPath, ec)) {
        return OperationResult::success();
    }
    if (!std::filesystem::remove(journalPath, ec) || ec) {
        return OperationResult::failure("cannot remove journal file");
    }
    return OperationResult::success();
}

} // namespace pulse
