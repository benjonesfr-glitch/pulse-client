#include "TestHarness.hpp"

#include "replay/Correction.hpp"
#include "replay/Macro.hpp"
#include "replay/Replay.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace pulse;

namespace {

ReplayEvent ev(std::uint32_t tick, std::uint8_t player, std::uint8_t button, bool down, std::uint8_t origin = 0) {
    return ReplayEvent{tick, player, button, down, origin};
}

Replay makeReplay(std::uint32_t duration = 1000) {
    Replay replay;
    replay.metadata.levelId = "1234567";
    replay.metadata.levelName = "Stereo Test";
    replay.metadata.creatorName = "Olivia";
    replay.metadata.levelFingerprint = "fp-deadbeef";
    replay.metadata.durationTicks = duration;
    replay.metadata.createdAt = 1700000000000;
    replay.metadata.modifiedAt = 1700000001000;
    replay.metadata.notes = "wave section is rough";
    replay.metadata.tags = {"wave", "practice"};
    replay.metadata.platformer = true;
    replay.metadata.dual = true;
    replay.metadata.startState = json::Value::object();
    replay.metadata.startState["x"] = 15;
    replay.metadata.simulationSettings = json::Value::object();
    replay.metadata.simulationSettings["physicsModel"] = "approximate";
    return replay;
}

Replay replayFrom(std::vector<ReplayEvent> events, std::uint32_t duration = 1000) {
    Replay replay = makeReplay(duration);
    replay.events = std::move(events);
    return replay;
}

std::vector<std::uint8_t> encodeOrThrow(const Replay& replay) {
    std::string error;
    auto bytes = ReplayCodec::encode(replay, &error);
    PULSE_CHECK(bytes.has_value());
    return *bytes;
}

std::filesystem::path uniqueTempDir(const char* name) {
    auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = std::filesystem::temp_directory_path() / ("pulse_replay_" + std::string(name) + "_" + std::to_string(stamp));
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

struct TempDirGuard {
    std::filesystem::path path;
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
};

} // namespace

// ---------------------------------------------------------------------------
// Replay codec
// ---------------------------------------------------------------------------

PULSE_TEST(replay_codec_roundtrip) {
    Replay original = replayFrom({
        ev(0, 1, 0, false),
        ev(0, 1, 0, true),
        ev(12, 1, 0, false),
        ev(40, 2, 2, true),
        ev(41, 2, 2, false),
        ev(100, 1, 1, true, 1),
        ev(160, 1, 1, false, 1),
    }, 240);
    original.metadata.practice = true;

    auto bytes = encodeOrThrow(original);
    std::string error;
    auto decoded = ReplayCodec::decode(bytes, &error);
    PULSE_CHECK(decoded.has_value());
    PULSE_EQ(error, std::string());
    PULSE_EQ(decoded->events.size(), static_cast<std::size_t>(7));
    PULSE_EQ(decoded->metadata.levelId, original.metadata.levelId);
    PULSE_EQ(decoded->metadata.levelName, original.metadata.levelName);
    PULSE_EQ(decoded->metadata.creatorName, original.metadata.creatorName);
    PULSE_EQ(decoded->metadata.levelFingerprint, original.metadata.levelFingerprint);
    PULSE_EQ(decoded->metadata.durationTicks, 240u);
    PULSE_EQ(decoded->metadata.createdAt, original.metadata.createdAt);
    PULSE_EQ(decoded->metadata.modifiedAt, original.metadata.modifiedAt);
    PULSE_EQ(decoded->metadata.notes, original.metadata.notes);
    PULSE_EQ(decoded->metadata.tags.size(), static_cast<std::size_t>(2));
    PULSE_EQ(decoded->metadata.tags[0], std::string("wave"));
    PULSE_EQ(decoded->metadata.tags[1], std::string("practice"));
    PULSE_EQ(decoded->metadata.assisted, false);
    PULSE_EQ(decoded->metadata.practice, true);
    PULSE_EQ(decoded->metadata.platformer, true);
    PULSE_EQ(decoded->metadata.dual, true);
    PULSE_EQ(decoded->metadata.manual, false);
    PULSE_EQ(decoded->metadata.startState.at("x").asInt(), 15);
    PULSE_EQ(decoded->metadata.simulationSettings.at("physicsModel").asString(), std::string("approximate"));
    for (std::size_t i = 0; i < original.events.size(); ++i) {
        PULSE_CHECK(decoded->events[i] == original.events[i]);
    }
    PULSE_CHECK(*decoded == original);

    // Magic and header numbers are fixed so the format is externally testable.
    PULSE_EQ(bytes[0], static_cast<std::uint8_t>('P'));
    PULSE_EQ(bytes[7], static_cast<std::uint8_t>('0'));
    PULSE_EQ(static_cast<int>(bytes[8]) | (static_cast<int>(bytes[9]) << 8), 1);
}

PULSE_TEST(replay_checksum_corruption_rejected) {
    Replay original = replayFrom({ev(5, 1, 0, true), ev(20, 1, 0, false)}, 100);
    auto bytes = encodeOrThrow(original);
    PULSE_CHECK(bytes.size() > 12);
    auto corrupted = bytes;
    corrupted[corrupted.size() - 12] ^= 0x01; // flip a bit inside the payload
    std::string error;
    auto decoded = ReplayCodec::decode(corrupted, &error);
    PULSE_CHECK(!decoded.has_value());
    PULSE_CHECK(error.find("checksum") != std::string::npos);

    // Flipping the stored checksum itself is also caught.
    auto corruptedTrailer = bytes;
    corruptedTrailer.back() ^= 0xFF;
    error.clear();
    PULSE_CHECK(!ReplayCodec::decode(corruptedTrailer, &error).has_value());
    PULSE_CHECK(error.find("checksum") != std::string::npos);
}

PULSE_TEST(replay_version_rejection) {
    Replay original = replayFrom({ev(5, 1, 0, true), ev(20, 1, 0, false)}, 100);
    auto bytes = encodeOrThrow(original);
    auto patched = bytes;
    patched[8] = 2;
    patched[9] = 0;
    std::string error;
    auto decoded = ReplayCodec::decode(patched, &error);
    PULSE_CHECK(!decoded.has_value());
    PULSE_CHECK(error.find("version 2") != std::string::npos);

    Replay wrongMeta = original;
    wrongMeta.metadata.formatVersion = 7;
    PULSE_CHECK(!ReplayCodec::encode(wrongMeta, &error).has_value());
    PULSE_CHECK(error.find("version") != std::string::npos);
}

PULSE_TEST(replay_oversized_and_truncated_rejected) {
    Replay original = replayFrom({ev(5, 1, 0, true), ev(20, 1, 0, false)}, 100);
    auto bytes = encodeOrThrow(original);
    const std::size_t headerLen = static_cast<std::size_t>(bytes[12]) | (static_cast<std::size_t>(bytes[13]) << 8)
        | (static_cast<std::size_t>(bytes[14]) << 16) | (static_cast<std::size_t>(bytes[15]) << 24);
    const std::size_t countOffset = 16 + headerLen;

    auto patched = bytes;
    const std::uint32_t badCount = static_cast<std::uint32_t>(kReplayMaxEvents + 1);
    patched[countOffset] = static_cast<std::uint8_t>(badCount & 0xFF);
    patched[countOffset + 1] = static_cast<std::uint8_t>((badCount >> 8) & 0xFF);
    patched[countOffset + 2] = static_cast<std::uint8_t>((badCount >> 16) & 0xFF);
    patched[countOffset + 3] = static_cast<std::uint8_t>((badCount >> 24) & 0xFF);
    std::string error;
    PULSE_CHECK(!ReplayCodec::decode(patched, &error).has_value());
    PULSE_CHECK(error.find("event count") != std::string::npos);

    // Truncated payload (and its checksum) is rejected before decoding.
    auto truncated = bytes;
    truncated.pop_back();
    error.clear();
    PULSE_CHECK(!ReplayCodec::decode(truncated, &error).has_value());
    PULSE_CHECK(error.find("truncated") != std::string::npos);

    // Trailing garbage is rejected.
    auto trailing = bytes;
    trailing.push_back(0);
    error.clear();
    PULSE_CHECK(!ReplayCodec::decode(trailing, &error).has_value());
    PULSE_CHECK(error.find("trailing") != std::string::npos);

    // Bad magic and too-short input.
    auto badMagic = bytes;
    badMagic[0] = 'X';
    error.clear();
    PULSE_CHECK(!ReplayCodec::decode(badMagic, &error).has_value());
    PULSE_CHECK(error.find("magic") != std::string::npos);
    error.clear();
    PULSE_CHECK(!ReplayCodec::decode(std::vector<std::uint8_t>{1, 2, 3}, &error).has_value());

    // Inputs over the 64 MiB ceiling are rejected up front.
    std::vector<std::uint8_t> huge(kReplayMaxBytes + 1, 0);
    error.clear();
    PULSE_CHECK(!ReplayCodec::decode(huge, &error).has_value());
    PULSE_CHECK(error.find("64 MiB") != std::string::npos);
}

PULSE_TEST(replay_validation_rejects_malformed_events) {
    std::string error;
    auto badPlayer = replayFrom({ev(5, 3, 0, true)}, 100);
    PULSE_CHECK(!ReplayCodec::validate(badPlayer));
    PULSE_CHECK(!ReplayCodec::encode(badPlayer, &error).has_value());
    PULSE_CHECK(error.find("player") != std::string::npos);

    auto badButton = replayFrom({ev(5, 1, 9, true)}, 100);
    PULSE_CHECK(!ReplayCodec::validate(badButton));

    auto badOrigin = replayFrom({ev(5, 1, 0, true, 2)}, 100);
    PULSE_CHECK(!ReplayCodec::validate(badOrigin));

    auto unordered = replayFrom({ev(30, 1, 0, false), ev(5, 1, 0, true)}, 100);
    error.clear();
    PULSE_CHECK(!ReplayCodec::encode(unordered, &error).has_value());
    PULSE_CHECK(error.find("order") != std::string::npos);

    auto duplicate = replayFrom({ev(5, 1, 0, true), ev(5, 1, 0, true)}, 100);
    PULSE_CHECK(!ReplayCodec::validate(duplicate));

    auto beyondDuration = replayFrom({ev(105, 1, 0, true)}, 100);
    error.clear();
    PULSE_CHECK(!ReplayCodec::encode(beyondDuration, &error).has_value());
    PULSE_CHECK(error.find("duration") != std::string::npos);

    // Canonical order puts release before press on the same tick (same-tick tap).
    auto tap = replayFrom({ev(10, 1, 0, false), ev(10, 1, 0, true)}, 100);
    PULSE_CHECK(ReplayCodec::validate(tap));
    auto tapBytes = encodeOrThrow(tap);
    auto tapDecoded = ReplayCodec::decode(tapBytes);
    PULSE_CHECK(tapDecoded.has_value());
    PULSE_EQ(tapDecoded->events.size(), static_cast<std::size_t>(2));
}

// ---------------------------------------------------------------------------
// Recorder / playback
// ---------------------------------------------------------------------------

PULSE_TEST(replay_recorder_ordering_and_limits) {
    ReplayMetadata meta = makeReplay().metadata;
    meta.durationTicks = 0;
    ReplayRecorder recorder(meta, 6);
    PULSE_CHECK(recorder.recordPress(10, 1, 0).ok);
    PULSE_CHECK(recorder.isHeld(1, 0));
    PULSE_CHECK(!recorder.recordPress(11, 1, 0).ok);          // already held
    PULSE_CHECK(!recorder.recordRelease(12, 2, 0).ok);        // P2 not held
    PULSE_CHECK(recorder.recordPress(12, 2, 2).ok);           // same-tick ordering handled by sort
    PULSE_CHECK(recorder.recordRelease(15, 1, 0).ok);
    PULSE_CHECK(!recorder.recordPress(9, 1, 1).ok);           // tick goes backwards
    PULSE_CHECK(!recorder.recordPress(20, 1, 7).ok);          // invalid button
    PULSE_CHECK(!recorder.recordPress(20, 0, 0).ok);          // invalid player
    PULSE_CHECK(recorder.recordRelease(22, 2, 2).ok);
    PULSE_CHECK(recorder.recordPress(30, 1, 3).ok);
    PULSE_CHECK(recorder.recordRelease(40, 1, 3).ok);
    PULSE_EQ(recorder.eventCount(), static_cast<std::size_t>(6));
    PULSE_CHECK(recorder.full());
    PULSE_CHECK(!recorder.recordPress(50, 2, 0).ok);          // bounded at capacity
    PULSE_CHECK(!recorder.isHeld(1, 0));

    std::string error;
    auto snap = recorder.snapshot(&error);
    PULSE_CHECK(snap.has_value());
    PULSE_EQ(snap->events.size(), static_cast<std::size_t>(6));
    PULSE_EQ(snap->metadata.durationTicks, 40u);
    PULSE_CHECK(ReplayCodec::validate(*snap));
    for (std::size_t i = 1; i < snap->events.size(); ++i) {
        PULSE_CHECK(compareReplayEvents(snap->events[i - 1], snap->events[i]) < 0);
    }
    PULSE_EQ(snap->events[0].tick, 10u); // press P1
    PULSE_EQ(snap->events[1].tick, 12u); // press P2 after P1 at tick 12
    PULSE_CHECK(snap->events[0].down);
    PULSE_CHECK(snap->events[1].down);

    // Round-trips through the codec.
    auto bytes = encodeOrThrow(*snap);
    PULSE_CHECK(ReplayCodec::decode(bytes).has_value());

    recorder.begin(meta);
    PULSE_EQ(recorder.eventCount(), static_cast<std::size_t>(0));
    PULSE_CHECK(!recorder.isHeld(1, 0));
}

PULSE_TEST(replay_playback_scheduling_seek_restart) {
    Replay replay = replayFrom({
        ev(0, 1, 0, true),
        ev(10, 1, 0, false),
        ev(25, 2, 2, true),
        ev(30, 1, 0, true),
        ev(60, 1, 0, false),
    }, 100);
    ReplayPlayback playback;
    PULSE_CHECK(!playback.advanceTo(5).size());
    PULSE_CHECK(!playback.loaded());
    PULSE_CHECK(playback.load(replay).ok);
    PULSE_EQ(playback.durationTicks(), 100u);
    PULSE_EQ(playback.eventCount(), static_cast<std::size_t>(5));
    PULSE_EQ(playback.tick(), 0u);

    auto fired = playback.advanceTo(0);
    PULSE_EQ(fired.size(), static_cast<std::size_t>(1));
    PULSE_CHECK(playback.isDown(1, 0));

    fired = playback.advanceTo(9);
    PULSE_EQ(fired.size(), static_cast<std::size_t>(0));
    PULSE_CHECK(playback.isDown(1, 0));

    fired = playback.advanceTo(10);
    PULSE_EQ(fired.size(), static_cast<std::size_t>(1));
    PULSE_CHECK(!playback.isDown(1, 0));

    // Backwards advance does not rewind or re-fire events.
    PULSE_EQ(playback.advanceTo(5).size(), static_cast<std::size_t>(0));
    PULSE_EQ(playback.tick(), 10u);

    fired = playback.advanceTo(30);
    PULSE_EQ(fired.size(), static_cast<std::size_t>(2));
    PULSE_EQ(fired[0].tick, 25u);
    PULSE_EQ(fired[1].tick, 30u);
    PULSE_CHECK(playback.isDown(2, 2));
    PULSE_CHECK(playback.isDown(1, 0));

    fired = playback.advanceTo(100);
    PULSE_EQ(fired.size(), static_cast<std::size_t>(1));
    PULSE_CHECK(!playback.isDown(1, 0));
    PULSE_CHECK(playback.finished());

    // Seek rebuilds held state without firing anything.
    PULSE_CHECK(playback.seek(27).ok);
    PULSE_CHECK(playback.isDown(2, 2));
    PULSE_CHECK(!playback.isDown(1, 0));
    PULSE_EQ(playback.cursor(), static_cast<std::size_t>(3));
    PULSE_CHECK(playback.seek(10).ok);
    PULSE_CHECK(!playback.isDown(2, 2));
    PULSE_CHECK(playback.seek(0).ok);
    PULSE_CHECK(playback.isDown(1, 0));

    // restart() rewinds to tick 0 and applies tick-0 events, like seek(0).
    playback.restart();
    PULSE_EQ(playback.tick(), 0u);
    PULSE_CHECK(playback.isDown(1, 0));
    fired = playback.advanceTo(30);
    PULSE_EQ(fired.size(), static_cast<std::size_t>(3));
    PULSE_EQ(fired[0].tick, 10u);
    PULSE_EQ(fired[2].tick, 30u);

    playback.reset();
    PULSE_EQ(playback.tick(), 0u);
    PULSE_EQ(playback.cursor(), static_cast<std::size_t>(0));
    PULSE_CHECK(!playback.isDown(2, 2));

    // Invalid replays are refused by load.
    Replay broken = replay;
    broken.events[0].player = 5;
    std::string error;
    ReplayPlayback rejected;
    PULSE_CHECK(!rejected.load(broken).ok);
}

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------

PULSE_TEST(replay_library_crud_and_no_overwrite) {
    TempDirGuard guard{uniqueTempDir("lib")};
    ReplayLibrary library(guard.path / "replays");
    Replay a = replayFrom({ev(10, 1, 0, true), ev(30, 1, 0, false)}, 200);
    a.metadata.levelName = "Stereo Test";

    std::string id1;
    PULSE_CHECK(library.saveNew(a, "My Level!!", &id1).ok);
    PULSE_EQ(id1, std::string("my-level"));
    PULSE_CHECK(library.contains(id1));
    PULSE_EQ(library.saveNew(a, "My Level!!", nullptr).ok, true);
    std::string id2;
    PULSE_CHECK(library.saveNew(a, "my-level", &id2).ok);
    PULSE_EQ(id2, std::string("my-level-3"));

    // Original saved file is untouched by the second and third save. saveNew
    // stamps createdAt/modifiedAt, so compare the content fields directly.
    auto loaded = library.load(id1);
    PULSE_CHECK(loaded.has_value());
    PULSE_CHECK(loaded->events == a.events);
    PULSE_EQ(loaded->metadata.levelId, a.metadata.levelId);
    PULSE_EQ(loaded->metadata.levelName, a.metadata.levelName);
    PULSE_CHECK(loaded->metadata.createdAt > 0);
    PULSE_CHECK(loaded->metadata.modifiedAt >= loaded->metadata.createdAt);
    PULSE_EQ(loaded->metadata.tags.size(), static_cast<std::size_t>(2));

    // saveNew defaults the base name to the level name when none is given.
    std::string id4;
    PULSE_CHECK(library.saveNew(a, "", &id4).ok);
    PULSE_EQ(id4, std::string("stereo-test"));

    // Missing / invalid ids never throw.
    std::string error;
    PULSE_CHECK(!library.load("../escape", &error).has_value());
    PULSE_CHECK(!library.load("does-not-exist").has_value());
    PULSE_CHECK(!library.overwrite("does-not-exist", a).ok);

    // Rename changes the display name but keeps the id and stored bytes valid.
    PULSE_CHECK(library.rename(id1, "Wave Practice").ok);
    auto renamed = library.load(id1);
    PULSE_CHECK(renamed.has_value());
    PULSE_EQ(renamed->metadata.levelName, std::string("Wave Practice"));

    // Tags and notes.
    PULSE_CHECK(library.updateTags(id1, {"wave", "hard", "wave"}).ok);
    PULSE_CHECK(library.updateNotes(id1, "second half needs work").ok);
    auto updated = library.load(id1);
    PULSE_CHECK(updated.has_value());
    PULSE_EQ(updated->metadata.tags.size(), static_cast<std::size_t>(2));
    PULSE_EQ(updated->metadata.notes, std::string("second half needs work"));
    PULSE_CHECK(library.updateTags(id1, {"wave", "hard", "wave"}).ok);

    // Duplicate creates a new entry with a fresh id.
    std::string dupId;
    PULSE_CHECK(library.duplicate(id1, &dupId).ok);
    PULSE_CHECK(dupId != id1);
    PULSE_CHECK(library.contains(dupId));
    auto dup = library.load(dupId);
    PULSE_CHECK(dup.has_value());
    PULSE_EQ(dup->events.size(), loaded->events.size());
    PULSE_EQ(dup->metadata.notes, std::string("second half needs work"));

    // List has every pulse file; malformed files are skipped, not fatal.
    { std::ofstream junk(guard.path / "replays" / "broken.pulse", std::ios::binary); junk << "not a replay"; }
    // Files: my-level, my-level-2, my-level-3, stereo-test, my-level-copy.
    auto listed = library.list();
    PULSE_EQ(listed.size(), static_cast<std::size_t>(5));
    bool foundDup = false;
    for (const auto& entry : listed) foundDup = foundDup || entry.id == dupId;
    PULSE_CHECK(foundDup);

    // Search by text, tag and level id.
    ReplaySearchQuery byText;
    byText.text = "second half";
    auto textHits = library.search(byText);
    PULSE_EQ(textHits.size(), static_cast<std::size_t>(2));
    ReplaySearchQuery byTag;
    byTag.tag = "HARD";
    PULSE_EQ(library.search(byTag).size(), static_cast<std::size_t>(2));
    ReplaySearchQuery byName;
    byName.text = "wave prac";
    auto nameHits = library.search(byName);
    // Original "Wave Practice" and its duplicate "Wave Practice copy".
    PULSE_EQ(nameHits.size(), static_cast<std::size_t>(2));
    bool nameHitHasOriginal = false;
    for (const auto& entry : nameHits) nameHitHasOriginal = nameHitHasOriginal || entry.id == id1;
    PULSE_CHECK(nameHitHasOriginal);
    ReplaySearchQuery byCopy;
    byCopy.text = "practice copy";
    PULSE_EQ(library.search(byCopy).size(), static_cast<std::size_t>(1));
    ReplaySearchQuery byLevel;
    byLevel.levelId = "999";
    PULSE_EQ(library.search(byLevel).size(), static_cast<std::size_t>(0));

    // Export / import round-trip, import never overwrites.
    auto exported = library.exportReplay(id1, &error);
    PULSE_CHECK(exported.has_value());
    std::string importedId;
    PULSE_CHECK(library.importReplay(*exported, "imported-copy", &importedId).ok);
    auto imported = library.load(importedId);
    PULSE_CHECK(imported.has_value());
    PULSE_CHECK(imported->events == updated->events);
    std::string importedId2;
    PULSE_CHECK(library.importReplay(*exported, "imported-copy", &importedId2).ok);
    PULSE_EQ(importedId2, std::string("imported-copy-2"));
    PULSE_CHECK(!library.importReplay(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>("junk"), 4)).ok);

    // Remove.
    PULSE_CHECK(library.remove(dupId).ok);
    PULSE_CHECK(!library.contains(dupId));
    PULSE_CHECK(!library.remove(dupId).ok);
}

PULSE_TEST(replay_library_journal_recovery) {
    TempDirGuard guard{uniqueTempDir("journal")};
    ReplayLibrary library(guard.path / "replays");
    PULSE_CHECK(library.ensureDirectory().ok);

    Replay draft = replayFrom({ev(15, 1, 0, true), ev(45, 1, 0, false)}, 300);
    auto journalPath = guard.path / "replays" / "crash-session.journal";
    PULSE_CHECK(ReplayLibrary::writeJournal(journalPath, draft).ok);
    PULSE_CHECK(std::filesystem::exists(journalPath));

    auto journals = ReplayLibrary::findJournals(guard.path / "replays");
    PULSE_EQ(journals.size(), static_cast<std::size_t>(1));

    auto read = ReplayLibrary::readJournal(journalPath);
    PULSE_CHECK(read.has_value());
    PULSE_CHECK(*read == draft);

    // A journal and a stray corrupt journal: recovery fails on the corrupt one
    // and leaves it on disk for inspection.
    auto corrupt = guard.path / "replays" / "zz-corrupt.journal";
    { std::ofstream out(corrupt, std::ios::binary); out << "garbage"; }
    PULSE_CHECK(!ReplayLibrary::recoverJournals(guard.path / "replays").ok);
    // The valid journal may already have been recovered before the corrupt one.
    std::error_code ec;
    std::filesystem::remove(corrupt, ec);

    PULSE_CHECK(ReplayLibrary::clearJournal(journalPath).ok);
    if (ReplayLibrary::findJournals(guard.path / "replays").empty()) {
        // Nothing to recover is a success and a no-op.
        PULSE_CHECK(ReplayLibrary::recoverJournals(guard.path / "replays").ok);
    }
    // Write a single valid journal and recover it end-to-end.
    PULSE_CHECK(ReplayLibrary::writeJournal(journalPath, draft).ok);
    std::vector<std::string> recovered;
    PULSE_CHECK(ReplayLibrary::recoverJournals(guard.path / "replays", &recovered).ok);
    PULSE_EQ(recovered.size(), static_cast<std::size_t>(1));
    PULSE_CHECK(!std::filesystem::exists(journalPath));
    auto saved = library.load(recovered[0]);
    PULSE_CHECK(saved.has_value());
    PULSE_CHECK(saved->events == draft.events);
}

// ---------------------------------------------------------------------------
// MacroEditor
// ---------------------------------------------------------------------------

PULSE_TEST(macro_edit_events_and_clipboard) {
    Replay source = replayFrom({
        ev(10, 1, 0, true),
        ev(30, 1, 0, false),
        ev(50, 2, 0, true),
        ev(70, 2, 0, false),
    }, 100);
    MacroEditor editor(source);
    PULSE_CHECK(!editor.dirty());
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(4));
    PULSE_EQ(editor.original().events.size(), static_cast<std::size_t>(4));

    // add event
    PULSE_CHECK(editor.addEvent(ev(90, 1, 2, true)).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(5));
    PULSE_CHECK(!editor.addEvent(ev(90, 1, 9, true)).ok); // invalid button rejected, no commit
    PULSE_EQ(editor.undoDepth(), static_cast<std::size_t>(1));
    PULSE_EQ(editor.events().back().tick, 90u);
    PULSE_CHECK(editor.dirty());

    // remove event by index
    PULSE_CHECK(editor.removeEvent(4).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(4));
    PULSE_CHECK(!editor.removeEvent(99).ok);

    // selection / box select / remove selected
    auto box = editor.selectBox(40, 60);
    PULSE_EQ(box.size(), static_cast<std::size_t>(1));
    PULSE_EQ(box[0], static_cast<std::size_t>(2));
    PULSE_EQ(editor.selectedEvents().size(), static_cast<std::size_t>(1));
    PULSE_EQ(editor.selectedEvents()[0].player, static_cast<std::uint8_t>(2));
    auto p1Only = editor.selectBox(0, 100, 1);
    PULSE_EQ(p1Only.size(), static_cast<std::size_t>(2));
    PULSE_CHECK(editor.selectedEvents()[1].tick == 30u);

    // copy / paste preserves relative spacing; pasted copies become selected
    PULSE_CHECK(editor.copySelected().ok);
    PULSE_EQ(editor.clipboard().size(), static_cast<std::size_t>(2));
    PULSE_CHECK(editor.pasteAt(200).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(6));
    PULSE_EQ(editor.selection().size(), static_cast<std::size_t>(2));
    PULSE_EQ(editor.events()[4].tick, 200u);
    PULSE_EQ(editor.events()[5].tick, 220u);
    PULSE_EQ(editor.durationTicks(), 220u);

    // duplicate selected by offset
    PULSE_CHECK(editor.duplicateSelected(100).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(8));
    PULSE_EQ(editor.events()[6].tick, 300u);
    PULSE_EQ(editor.events()[7].tick, 320u);
    PULSE_CHECK(!editor.duplicateSelected(0).ok);
    PULSE_CHECK(!editor.duplicateSelected(-500).ok); // would go negative

    // remove selected (the two duplicates)
    PULSE_CHECK(editor.removeSelected().ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(6));
    PULSE_CHECK(editor.selection().empty());
    PULSE_CHECK(!editor.removeSelected().ok);

    // cut selected then paste elsewhere
    editor.setSelection({0, 1});
    PULSE_CHECK(editor.cutSelected().ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(4));
    PULSE_EQ(editor.clipboard().size(), static_cast<std::size_t>(2));
    PULSE_CHECK(editor.pasteAt(0).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(6));

    // move selection as a group: clamps at zero, keeps spacing
    editor.setSelection({0, 1});
    PULSE_CHECK(editor.moveSelected(-500).ok);
    PULSE_EQ(editor.events()[0].tick, 0u);
    PULSE_EQ(editor.events()[1].tick, 20u);
    PULSE_CHECK(editor.moveSelected(5).ok);
    PULSE_EQ(editor.events()[0].tick, 5u);
    PULSE_EQ(editor.events()[1].tick, 25u);
    PULSE_CHECK(!editor.moveSelected(0).ok == false); // zero shift is a valid no-op command

    // move one event
    PULSE_CHECK(editor.moveEvent(0, 7).ok);
    PULSE_EQ(editor.events()[0].tick, 12u);
    PULSE_CHECK(!editor.moveEvent(0, -1000).ok);
    PULSE_CHECK(!editor.moveEvent(999, 1).ok);

    // The original recording was never touched.
    PULSE_CHECK(source.events[0].tick == 10u);
    PULSE_CHECK(source.events[1].tick == 30u);
    PULSE_EQ(source.events.size(), static_cast<std::size_t>(4));
}

PULSE_TEST(macro_resize_holds) {
    Replay source = replayFrom({
        ev(10, 1, 0, true),
        ev(30, 1, 0, false),
        ev(60, 2, 0, true),
        ev(80, 2, 0, false),
    }, 100);
    MacroEditor editor(source);
    // Resize existing hold: release moves to press + duration.
    PULSE_CHECK(editor.resizeHold(0, 45).ok);
    PULSE_EQ(editor.events()[0].tick, 10u);
    PULSE_EQ(editor.events()[1].tick, 55u);

    // Zero is rejected; bad index and non-press rejected.
    PULSE_CHECK(!editor.resizeHold(0, 0).ok);
    PULSE_CHECK(!editor.resizeHold(99, 10).ok);
    PULSE_CHECK(!editor.resizeHold(1, 10).ok);

    // Resize selected holds by a delta, clamped so release stays after press.
    auto p2Press = editor.selectBox(60, 60);
    PULSE_EQ(p2Press.size(), static_cast<std::size_t>(1));
    PULSE_CHECK(editor.resizeSelectedHolds(-100).ok);
    PULSE_EQ(editor.events()[2].tick, 60u);
    PULSE_EQ(editor.events()[3].tick, 61u);
    editor.setSelection({3}); // releases only -> nothing to resize
    PULSE_CHECK(!editor.resizeSelectedHolds(10).ok);

    // Resize an unpaired press: creates the release.
    PULSE_CHECK(editor.addEvent(ev(100, 2, 0, true)).ok);
    PULSE_CHECK(editor.resizeHold(4, 20).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(6));
    PULSE_EQ(editor.events()[4].tick, 100u);
    PULSE_EQ(editor.events()[5].tick, 120u);
    PULSE_CHECK(!editor.events()[5].down);
    PULSE_EQ(editor.events()[5].player, static_cast<std::uint8_t>(2));
    PULSE_CHECK(editor.original().events.size() == 4u);
}

PULSE_TEST(macro_timeline_commands) {
    Replay source = replayFrom({
        ev(10, 1, 0, true),
        ev(20, 1, 0, false),
        ev(30, 2, 2, true),
        ev(40, 2, 2, false),
    }, 100);
    MacroEditor editor(source);

    // shift all (positive and negative clamp)
    PULSE_CHECK(editor.shiftAll(5).ok);
    PULSE_EQ(editor.events()[0].tick, 15u);
    PULSE_EQ(editor.events()[3].tick, 45u);
    PULSE_EQ(editor.durationTicks(), 105u);
    // Negative shift clamps so the earliest event lands on tick 0 while
    // keeping relative spacing (15/25/35/45 -> 0/10/20/30, duration 105-15).
    PULSE_CHECK(editor.shiftAll(-100).ok);
    PULSE_EQ(editor.events()[0].tick, 0u);
    PULSE_EQ(editor.events()[1].tick, 10u);
    PULSE_EQ(editor.events()[2].tick, 20u);
    PULSE_EQ(editor.events()[3].tick, 30u);
    PULSE_EQ(editor.durationTicks(), 90u);

    // insert ticks shifts events at/after the insertion point and grows duration
    PULSE_CHECK(editor.insertTicks(3, 10).ok);
    PULSE_EQ(editor.events()[0].tick, 0u);
    PULSE_EQ(editor.events()[1].tick, 20u);
    PULSE_EQ(editor.events()[2].tick, 30u);
    PULSE_EQ(editor.events()[3].tick, 40u);
    PULSE_EQ(editor.durationTicks(), 100u);
    PULSE_CHECK(!editor.insertTicks(0, 0).ok);

    // remove ticks drops events in range, pulls later events back
    PULSE_CHECK(editor.removeTicks(20, 10).ok);
    // tick 20 was in [20,30) -> dropped; 30 moves to 20; 40 moves to 30
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(3));
    PULSE_EQ(editor.events()[0].tick, 0u);
    PULSE_EQ(editor.events()[1].tick, 20u);
    PULSE_EQ(editor.events()[2].tick, 30u);
    PULSE_EQ(editor.durationTicks(), 90u);
    PULSE_CHECK(!editor.removeTicks(0, 0).ok);

    // trim keeps [start, end] and rebases to zero
    MacroEditor trimEditor(source);
    PULSE_CHECK(trimEditor.trim(15, 35).ok);
    PULSE_EQ(trimEditor.events().size(), static_cast<std::size_t>(2));
    PULSE_EQ(trimEditor.events()[0].tick, 5u);  // release at 20
    PULSE_EQ(trimEditor.events()[1].tick, 15u); // press at 30
    PULSE_EQ(trimEditor.durationTicks(), 20u);
    PULSE_CHECK(!trimEditor.trim(50, 50).ok);

    // split is non-mutating and produces two independent halves
    auto halves = trimEditor.split(10);
    PULSE_CHECK(halves.has_value());
    PULSE_EQ(halves->first.events.size(), static_cast<std::size_t>(1));
    PULSE_EQ(halves->first.events[0].tick, 5u);
    PULSE_EQ(halves->first.metadata.durationTicks, 10u);
    PULSE_EQ(halves->second.events.size(), static_cast<std::size_t>(1));
    PULSE_EQ(halves->second.events[0].tick, 5u);
    PULSE_EQ(halves->second.metadata.durationTicks, 10u);
    PULSE_CHECK(ReplayCodec::validate(halves->first));
    PULSE_CHECK(ReplayCodec::validate(halves->second));

    // merge appends the other replay with an offset and extends duration
    MacroEditor mergeEditor(source);
    Replay other = replayFrom({ev(5, 1, 2, true), ev(15, 1, 2, false)}, 50);
    PULSE_CHECK(mergeEditor.merge(other, 100).ok);
    PULSE_EQ(mergeEditor.events().size(), static_cast<std::size_t>(6));
    PULSE_EQ(mergeEditor.events()[4].tick, 105u);
    PULSE_EQ(mergeEditor.events()[5].tick, 115u);
    PULSE_EQ(mergeEditor.durationTicks(), 150u);

    // add a duplicate when merging onto itself -> collapsed to canonical key
    PULSE_CHECK(mergeEditor.merge(source, 0).ok);
    PULSE_EQ(mergeEditor.events().size(), static_cast<std::size_t>(6));

    // swap players
    MacroEditor swapEditor(source);
    PULSE_CHECK(swapEditor.swapPlayers().ok);
    PULSE_EQ(swapEditor.events()[0].player, static_cast<std::uint8_t>(2));
    PULSE_EQ(swapEditor.events()[2].player, static_cast<std::uint8_t>(1));

    // mirror players reverses the timeline across the duration
    MacroEditor mirrorEditor(source);
    PULSE_CHECK(mirrorEditor.mirrorPlayers().ok);
    PULSE_EQ(mirrorEditor.events()[0].tick, 60u); // was 40 release
    PULSE_EQ(mirrorEditor.events()[3].tick, 90u); // was 10 press
    PULSE_CHECK(ReplayCodec::validate(mirrorEditor.replay()));

    // reverse selected order: reverses event order across occupied tick slots
    MacroEditor reverseEditor(replayFrom({
        ev(10, 1, 0, true),
        ev(20, 1, 0, false),
        ev(50, 2, 0, true),
        ev(70, 2, 0, false),
    }, 100));
    reverseEditor.setSelection({0, 1, 2, 3});
    PULSE_CHECK(reverseEditor.reverseSelectedOrder().ok);
    PULSE_EQ(reverseEditor.events()[0].tick, 10u);
    PULSE_EQ(reverseEditor.events()[0].player, static_cast<std::uint8_t>(2));
    PULSE_EQ(reverseEditor.events()[0].button, static_cast<std::uint8_t>(0));
    PULSE_CHECK(!reverseEditor.events()[0].down);
    PULSE_EQ(reverseEditor.events()[1].tick, 20u);
    PULSE_CHECK(reverseEditor.events()[1].down);
    PULSE_EQ(reverseEditor.events()[2].tick, 50u);
    PULSE_EQ(reverseEditor.events()[2].player, static_cast<std::uint8_t>(1));
    PULSE_EQ(reverseEditor.events()[3].tick, 70u);
    reverseEditor.setSelection({0});
    PULSE_CHECK(!reverseEditor.reverseSelectedOrder().ok);

    // snap selected to nearest reference tick within tolerance, release follows
    MacroEditor snapEditor(replayFrom({
        ev(103, 1, 0, true),
        ev(123, 1, 0, false),
        ev(150, 2, 0, true),
        ev(170, 2, 0, false),
    }, 200));
    snapEditor.setSelection({0, 2});
    PULSE_CHECK(snapEditor.snapSelectedToReference({100, 260}, 5).ok);
    PULSE_EQ(snapEditor.events()[0].tick, 100u);
    PULSE_EQ(snapEditor.events()[1].tick, 120u); // hold of 20 preserved
    PULSE_EQ(snapEditor.events()[2].tick, 150u); // 10 away from 260 -> untouched
    PULSE_EQ(snapEditor.events()[3].tick, 170u);
    PULSE_EQ(snapEditor.events()[0].origin, static_cast<std::uint8_t>(1));
    PULSE_EQ(snapEditor.events()[1].origin, static_cast<std::uint8_t>(1));
    PULSE_EQ(snapEditor.events()[2].origin, static_cast<std::uint8_t>(0));
    PULSE_CHECK(!snapEditor.snapSelectedToReference({}, 5).ok);

    // Tie: equidistant reference ticks resolve to the earlier one.
    MacroEditor tieEditor(replayFrom({ev(105, 1, 0, true), ev(125, 1, 0, false)}, 200));
    tieEditor.setSelection({0});
    PULSE_CHECK(tieEditor.snapSelectedToReference({110, 100}, 5).ok);
    PULSE_EQ(tieEditor.events()[0].tick, 100u);
}

PULSE_TEST(macro_undo_redo_and_bounded_stack) {
    Replay source = replayFrom({ev(10, 1, 0, true), ev(30, 1, 0, false)}, 100);
    MacroEditor editor(source);
    PULSE_CHECK(!editor.canUndo());
    PULSE_CHECK(!editor.canRedo());
    PULSE_CHECK(!editor.undo());
    PULSE_CHECK(!editor.redo());

    PULSE_CHECK(editor.addEvent(ev(50, 1, 0, true)).ok);
    PULSE_CHECK(editor.moveEvent(2, 5).ok);
    PULSE_CHECK(editor.insertTicks(40, 3).ok);
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(3));
    PULSE_EQ(editor.undoDepth(), static_cast<std::size_t>(3));
    auto afterAll = editor.events();

    // undo all three -> original editable state
    PULSE_CHECK(editor.undo());
    PULSE_CHECK(editor.undo());
    PULSE_CHECK(editor.undo());
    PULSE_CHECK(!editor.undo());
    PULSE_EQ(editor.events().size(), static_cast<std::size_t>(2));
    PULSE_CHECK(editor.events() == source.events);
    PULSE_EQ(editor.durationTicks(), 100u);
    PULSE_EQ(editor.redoDepth(), static_cast<std::size_t>(3));

    // redo all three
    PULSE_CHECK(editor.redo());
    PULSE_CHECK(editor.redo());
    PULSE_CHECK(editor.redo());
    PULSE_CHECK(!editor.redo());
    PULSE_CHECK(editor.events() == afterAll);

    // A new command clears the redo stack.
    PULSE_CHECK(editor.undo());
    PULSE_EQ(editor.redoDepth(), static_cast<std::size_t>(1));
    PULSE_CHECK(editor.removeEvent(0).ok);
    PULSE_CHECK(!editor.canRedo());

    // Undo stack is capped at 256: 300 commands keep only the newest 256.
    MacroEditor capped(replayFrom({}, 10));
    for (int i = 0; i < 300; ++i) {
        PULSE_CHECK(capped.insertTicks(0, 1).ok);
    }
    PULSE_EQ(capped.undoDepth(), static_cast<std::size_t>(256));
    int undone = 0;
    while (capped.undo()) ++undone;
    PULSE_EQ(undone, 256);
    // Oldest 44 commands fell off the stack: 300 - 256 remain applied.
    PULSE_EQ(capped.durationTicks(), 54u);
    int redone = 0;
    while (capped.redo()) ++redone;
    PULSE_EQ(redone, 256);
    PULSE_EQ(capped.durationTicks(), 310u);

    // Original is still the untouched recording.
    PULSE_CHECK(source.events[0].tick == 10u);
    PULSE_EQ(source.events.size(), static_cast<std::size_t>(2));
}

// ---------------------------------------------------------------------------
// CorrectionEngine
// ---------------------------------------------------------------------------

PULSE_TEST(correction_example_and_tolerance) {
    // Required example: reference 500, recorded 503, tolerance 5 ->
    // corrected 500, delta +3, late, matched.
    Replay recorded = replayFrom({ev(503, 1, 0, true), ev(523, 1, 0, false)}, 1000);
    CorrectionSettings settings;
    settings.pressToleranceTicks = 5;
    std::vector<std::uint32_t> reference{500};

    auto comparisons = CorrectionEngine::analyze(recorded, reference, settings);
    PULSE_EQ(comparisons.size(), static_cast<std::size_t>(1));
    const auto& c = comparisons[0];
    PULSE_EQ(c.recordedTick, 503u);
    PULSE_EQ(c.referenceTick, 500u);
    PULSE_EQ(c.deltaTicks, static_cast<std::int64_t>(3));
    PULSE_CHECK(c.late);
    PULSE_CHECK(!c.early);
    PULSE_CHECK(c.matched);
    PULSE_EQ(c.correctedTick, 500u);
    PULSE_CHECK(c.label.find("late") != std::string::npos);
    PULSE_CHECK(c.label.find("+3") != std::string::npos);
    // Analysis never mutates the recording.
    PULSE_EQ(recorded.events[0].tick, 503u);

    // Early and on-time labels.
    Replay mixed = replayFrom({
        ev(497, 1, 0, true), ev(517, 1, 0, false),
        ev(600, 1, 0, true), ev(620, 1, 0, false),
    }, 1000);
    auto mixedCmp = CorrectionEngine::analyze(mixed, {500, 600}, settings);
    PULSE_EQ(mixedCmp.size(), static_cast<std::size_t>(2));
    PULSE_CHECK(mixedCmp[0].early);
    PULSE_CHECK(!mixedCmp[0].late);
    PULSE_EQ(mixedCmp[0].deltaTicks, static_cast<std::int64_t>(-3));
    PULSE_EQ(mixedCmp[0].correctedTick, 500u);
    PULSE_CHECK(mixedCmp[0].label.find("early") != std::string::npos);
    PULSE_CHECK(mixedCmp[1].matched);
    PULSE_EQ(mixedCmp[1].deltaTicks, static_cast<std::int64_t>(0));
    PULSE_CHECK(!mixedCmp[1].late && !mixedCmp[1].early);
    PULSE_EQ(mixedCmp[1].label, std::string("on time"));

    // Out of tolerance: recorded 506 vs reference 500, tol 5 -> unmatched,
    // stays at 506, remains in the corrected copy untouched.
    Replay late = replayFrom({ev(506, 1, 0, true), ev(526, 1, 0, false)}, 1000);
    auto lateCmp = CorrectionEngine::analyze(late, reference, settings);
    PULSE_EQ(lateCmp.size(), static_cast<std::size_t>(1));
    PULSE_CHECK(!lateCmp[0].matched);
    PULSE_CHECK(!lateCmp[0].late);
    PULSE_EQ(lateCmp[0].correctedTick, 506u);
    PULSE_CHECK(lateCmp[0].label.find("out of tolerance") != std::string::npos);
    auto lateCorrected = CorrectionEngine::generateCorrected(late, reference, settings);
    PULSE_EQ(lateCorrected.events[0].tick, 506u);
    PULSE_EQ(lateCorrected.events[0].origin, static_cast<std::uint8_t>(0));

    // Negative delta (recorded before reference) and nearest selection.
    Replay before = replayFrom({ev(498, 1, 0, true), ev(518, 1, 0, false)}, 1000);
    auto beforeCmp = CorrectionEngine::analyze(before, reference, settings);
    PULSE_EQ(beforeCmp[0].deltaTicks, static_cast<std::int64_t>(-2));
    PULSE_CHECK(beforeCmp[0].early);

    // Tolerance and percent clamping to documented ranges.
    CorrectionSettings clamped = CorrectionEngine::normalizeSettings(CorrectionSettings{CorrectionMode::ReplayCorrection, 0, 99, 250});
    PULSE_EQ(clamped.pressToleranceTicks, 1u);
    PULSE_EQ(clamped.releaseToleranceTicks, 30u);
    PULSE_EQ(static_cast<int>(clamped.correctionPercent), 100);
    // Effective tolerance of 0 behaves like 1, so a 2-tick offset is unmatched.
    CorrectionSettings zeroTol;
    zeroTol.pressToleranceTicks = 0;
    Replay twoOff = replayFrom({ev(502, 1, 0, true), ev(522, 1, 0, false)}, 1000);
    PULSE_CHECK(!CorrectionEngine::analyze(twoOff, reference, zeroTol)[0].matched);
}

PULSE_TEST(correction_generate_modes_filters_and_original_preserved) {
    Replay recorded = replayFrom({
        ev(103, 1, 0, true), ev(123, 1, 0, false),
        ev(204, 2, 0, true), ev(224, 2, 0, false),
        ev(404, 1, 1, true), ev(424, 1, 1, false),
    }, 600);
    const Replay snapshot = recorded;
    std::vector<std::uint32_t> reference{100, 200, 400, 500, 600};

    CorrectionSettings settings;
    settings.pressToleranceTicks = 5;
    settings.mode = CorrectionMode::ReplayCorrection;
    auto corrected = CorrectionEngine::generateCorrected(recorded, reference, settings);
    // Original untouched.
    PULSE_CHECK(recorded == snapshot);
    PULSE_EQ(corrected.events.size(), static_cast<std::size_t>(6));
    PULSE_EQ(corrected.events[0].tick, 100u);
    PULSE_EQ(corrected.events[0].origin, static_cast<std::uint8_t>(1));
    PULSE_EQ(corrected.events[1].tick, 120u); // release followed the hold
    PULSE_EQ(corrected.events[1].origin, static_cast<std::uint8_t>(1));
    PULSE_EQ(corrected.events[2].tick, 200u);
    PULSE_EQ(corrected.events[3].tick, 220u);
    PULSE_EQ(corrected.events[4].tick, 400u);
    PULSE_EQ(corrected.events[5].tick, 420u);
    PULSE_CHECK(ReplayCodec::validate(corrected));

    // Unmatched events are preserved in the corrected copy.
    Replay withUnmatched = replayFrom({
        ev(103, 1, 0, true), ev(123, 1, 0, false),
        ev(455, 1, 2, true), ev(475, 1, 2, false),
    }, 600);
    auto preserved = CorrectionEngine::generateCorrected(withUnmatched, reference, settings);
    PULSE_EQ(preserved.events[2].tick, 455u);
    PULSE_EQ(preserved.events[2].origin, static_cast<std::uint8_t>(0));
    PULSE_EQ(preserved.events[3].tick, 475u);

    // Analysis mode returns an unchanged copy.
    settings.mode = CorrectionMode::Analysis;
    auto analysisCopy = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_CHECK(analysisCopy.events == recorded.events);
    // ManualSnap mode returns an unchanged copy.
    settings.mode = CorrectionMode::ManualSnap;
    auto manualCopy = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_CHECK(manualCopy.events == recorded.events);
    // PracticeDemonstration applies corrections like ReplayCorrection.
    settings.mode = CorrectionMode::PracticeDemonstration;
    auto practiceCopy = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_CHECK(practiceCopy.events == corrected.events);

    // Player scope filter: only P1 events corrected.
    settings = CorrectionSettings{};
    settings.pressToleranceTicks = 5;
    settings.playerScope = PlayerScope::P1;
    auto p1Only = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_EQ(p1Only.events[0].tick, 100u);
    PULSE_EQ(p1Only.events[2].tick, 204u); // P2 untouched
    PULSE_EQ(p1Only.events[3].tick, 224u);
    settings.playerScope = PlayerScope::P2;
    auto p2Only = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_EQ(p2Only.events[0].tick, 103u);
    PULSE_EQ(p2Only.events[2].tick, 200u);

    // Section filter: only events inside [start, end] corrected.
    settings = CorrectionSettings{};
    settings.pressToleranceTicks = 5;
    settings.sectionOnly = true;
    settings.sectionStartTick = 150;
    settings.sectionEndTick = 300;
    auto sectioned = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_EQ(sectioned.events[0].tick, 103u);
    PULSE_EQ(sectioned.events[1].tick, 123u);
    PULSE_EQ(sectioned.events[2].tick, 200u);
    PULSE_EQ(sectioned.events[3].tick, 220u);
    PULSE_EQ(sectioned.events[4].tick, 404u);
    PULSE_EQ(sectioned.events[5].tick, 424u);
    auto sectionedCmp = CorrectionEngine::analyze(recorded, reference, settings);
    PULSE_EQ(sectionedCmp.size(), static_cast<std::size_t>(1));
    PULSE_EQ(sectionedCmp[0].recordedTick, 204u);

    // correctPresses disabled: nothing moves.
    settings = CorrectionSettings{};
    settings.pressToleranceTicks = 5;
    settings.correctPresses = false;
    settings.correctReleases = false;
    auto noPresses = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_CHECK(noPresses.events == recorded.events);
    PULSE_CHECK(CorrectionEngine::analyze(recorded, reference, settings).empty());
}

PULSE_TEST(correction_percent_gate_and_ties) {
    Replay recorded = replayFrom({
        ev(102, 1, 0, true), ev(122, 1, 0, false),
        ev(204, 1, 2, true), ev(224, 1, 2, false),
        ev(302, 2, 0, true), ev(322, 2, 0, false),
        ev(404, 2, 2, true), ev(424, 2, 2, false),
    }, 600);
    std::vector<std::uint32_t> reference{100, 200, 300, 400};
    CorrectionSettings settings;
    settings.pressToleranceTicks = 5;
    settings.correctionPercent = 50;
    auto half = CorrectionEngine::generateCorrected(recorded, reference, settings);
    int movedPresses = 0;
    for (const auto& event : half.events) {
        if (event.down && event.origin == 1) ++movedPresses;
    }
    // Exactly floor(4 * 50 / 100) matched presses are corrected; the release
    // paired with each corrected press follows it.
    PULSE_EQ(movedPresses, 2);
    PULSE_EQ(half.events[0].tick, 102u); // first match skipped
    PULSE_EQ(half.events[1].tick, 122u);
    PULSE_EQ(half.events[2].tick, 200u); // second match corrected
    PULSE_EQ(half.events[3].tick, 220u); // its release follows
    PULSE_EQ(half.events[4].tick, 302u); // third match skipped
    PULSE_EQ(half.events[6].tick, 400u); // fourth match corrected
    PULSE_EQ(half.events[7].tick, 420u);

    settings.correctionPercent = 0;
    auto none = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_CHECK(none.events == recorded.events);
    settings.correctionPercent = 100;
    auto all = CorrectionEngine::generateCorrected(recorded, reference, settings);
    PULSE_EQ(all.events[6].tick, 400u);

    // Tie-break: equidistant references pick the earlier tick; nearest wins.
    Replay tie = replayFrom({ev(105, 1, 0, true), ev(125, 1, 0, false)}, 300);
    settings = CorrectionSettings{};
    settings.pressToleranceTicks = 10;
    auto tieCmp = CorrectionEngine::analyze(tie, {110, 100}, settings);
    PULSE_EQ(tieCmp[0].referenceTick, 100u);
    PULSE_EQ(tieCmp[0].deltaTicks, static_cast<std::int64_t>(5));
    PULSE_EQ(tieCmp[0].correctedTick, 100u);
    auto tieCorrected = CorrectionEngine::generateCorrected(tie, {100, 110}, settings);
    PULSE_EQ(tieCorrected.events[0].tick, 100u);
    PULSE_EQ(tieCorrected.events[1].tick, 120u);
    auto nearestCmp = CorrectionEngine::analyze(tie, {100, 108}, settings);
    PULSE_EQ(nearestCmp[0].referenceTick, 108u);
    PULSE_EQ(nearestCmp[0].deltaTicks, static_cast<std::int64_t>(-3));
}

PULSE_TEST(correction_hold_duration_and_spacing) {
    // Hold preservation: press 503 release 523 (hold 20) -> 500 / 520.
    Replay held = replayFrom({ev(503, 1, 0, true), ev(523, 1, 0, false)}, 1000);
    CorrectionSettings settings;
    settings.pressToleranceTicks = 5;
    settings.preserveHoldDuration = true;
    auto preserved = CorrectionEngine::generateCorrected(held, {500}, settings);
    PULSE_EQ(preserved.events[0].tick, 500u);
    PULSE_EQ(preserved.events[1].tick, 520u);

    // Hold released: only the press moves, release stays at its recorded tick.
    settings.preserveHoldDuration = false;
    auto splitHold = CorrectionEngine::generateCorrected(held, {500}, settings);
    PULSE_EQ(splitHold.events[0].tick, 500u);
    PULSE_EQ(splitHold.events[1].tick, 523u);
    PULSE_EQ(splitHold.events[1].origin, static_cast<std::uint8_t>(0));

    // Release-side matching with explicit reference release ticks.
    ReferenceTiming timing{{500}, {518}};
    settings.preserveHoldDuration = false;
    settings.correctReleases = true;
    settings.releaseToleranceTicks = 5;
    auto releaseMatched = CorrectionEngine::generateCorrected(held, timing, settings);
    PULSE_EQ(releaseMatched.events[0].tick, 500u);
    PULSE_EQ(releaseMatched.events[1].tick, 518u);
    PULSE_EQ(releaseMatched.events[1].origin, static_cast<std::uint8_t>(1));
    auto referenceCmp = CorrectionEngine::analyze(held, timing, settings);
    PULSE_EQ(referenceCmp.size(), static_cast<std::size_t>(2));
    PULSE_CHECK(!referenceCmp[0].isRelease);
    PULSE_CHECK(referenceCmp[1].isRelease);
    PULSE_EQ(referenceCmp[1].recordedTick, 523u);
    PULSE_EQ(referenceCmp[1].referenceTick, 518u);
    PULSE_EQ(referenceCmp[1].deltaTicks, static_cast<std::int64_t>(5));
    PULSE_CHECK(referenceCmp[1].matched);

    // correctReleases disabled keeps the release fixed even with hold preservation on.
    settings = CorrectionSettings{};
    settings.pressToleranceTicks = 5;
    settings.preserveHoldDuration = true;
    settings.correctReleases = false;
    auto noRelease = CorrectionEngine::generateCorrected(held, timing, settings);
    PULSE_EQ(noRelease.events[0].tick, 500u);
    PULSE_EQ(noRelease.events[1].tick, 523u);

    // Spacing guard: two back-to-back holds. First corrects to 500/520.
    // Second recorded at 524 with nearest reference 519 would cross the first
    // release (519 < 520), so it is left untouched.
    Replay adjacent = replayFrom({
        ev(503, 1, 0, true), ev(523, 1, 0, false),
        ev(524, 1, 0, true), ev(544, 1, 0, false),
    }, 700);
    settings = CorrectionSettings{};
    settings.pressToleranceTicks = 5;
    settings.preserveSpacing = true;
    auto guarded = CorrectionEngine::generateCorrected(adjacent, {500, 519}, settings);
    PULSE_EQ(guarded.events[0].tick, 500u);
    PULSE_EQ(guarded.events[1].tick, 520u);
    PULSE_EQ(guarded.events[2].tick, 524u);
    PULSE_EQ(guarded.events[3].tick, 544u);
    PULSE_CHECK(ReplayCodec::validate(guarded));

    // With spacing preservation off the second hold also snaps (519/539);
    // canonical sorting keeps the event list valid.
    settings.preserveSpacing = false;
    auto unguarded = CorrectionEngine::generateCorrected(adjacent, {500, 519}, settings);
    PULSE_EQ(unguarded.events.size(), static_cast<std::size_t>(4));
    bool has519 = false;
    for (const auto& event : unguarded.events) has519 = has519 || (event.tick == 519u && event.down);
    PULSE_CHECK(has519);
    PULSE_CHECK(ReplayCodec::validate(unguarded));
}

PULSE_TEST(correction_manual_snap_selected) {
    Replay recorded = replayFrom({
        ev(103, 1, 0, true), ev(123, 1, 0, false),
        ev(204, 2, 0, true), ev(224, 2, 0, false),
        ev(350, 1, 2, true), ev(370, 1, 2, false),
    }, 500);
    const Replay snapshot = recorded;

    // Snap only the first press: release follows preserving the 20-tick hold.
    CorrectionSettings settings;
    settings.pressToleranceTicks = 5;
    auto snapped = CorrectionEngine::snapSelected(recorded, {100, 200}, 5, {0}, &settings);
    PULSE_CHECK(snapped.has_value());
    PULSE_CHECK(recorded == snapshot);
    PULSE_EQ(snapped->events[0].tick, 100u);
    PULSE_EQ(snapped->events[1].tick, 120u);
    PULSE_EQ(snapped->events[2].tick, 204u); // not selected, untouched
    PULSE_EQ(snapped->events[4].tick, 350u); // no reference within tolerance
    PULSE_EQ(snapped->events[0].origin, static_cast<std::uint8_t>(1));

    // Snap both presses; tolerance 5 rejects the third (7 away from 357).
    auto two = CorrectionEngine::snapSelected(recorded, {100, 200, 357}, 5, {0, 2, 4}, &settings);
    PULSE_CHECK(two.has_value());
    PULSE_EQ(two->events[0].tick, 100u);
    PULSE_EQ(two->events[2].tick, 200u);
    PULSE_EQ(two->events[4].tick, 350u);

    // Nothing selected / nothing in tolerance / empty reference list.
    PULSE_CHECK(!CorrectionEngine::snapSelected(recorded, {100}, 5, {}, &settings).has_value());
    PULSE_CHECK(!CorrectionEngine::snapSelected(recorded, {100}, 2, {0, 2, 4}, &settings).has_value());
    PULSE_CHECK(!CorrectionEngine::snapSelected(recorded, {}, 5, {0}, &settings).has_value());

    // Tie-break in manual snap picks the earlier reference tick.
    auto tie = CorrectionEngine::snapSelected(recorded, {110, 100}, 5, {0}, &settings);
    PULSE_CHECK(tie.has_value());
    PULSE_EQ(tie->events[0].tick, 100u);

    // Selection indices refer to valid events only; releases alone are no-ops.
    PULSE_CHECK(!CorrectionEngine::snapSelected(recorded, {100}, 5, {1}, &settings).has_value());
    PULSE_CHECK(!CorrectionEngine::snapSelected(recorded, {100}, 5, {999}, &settings).has_value());

    // Equidistant on-time press stays put but still counts as matched.
    Replay exact = replayFrom({ev(100, 1, 0, true), ev(120, 1, 0, false)}, 300);
    auto unchanged = CorrectionEngine::snapSelected(exact, {100}, 5, {0}, &settings);
    PULSE_CHECK(unchanged.has_value());
    PULSE_CHECK(unchanged->events == exact.events);
}
