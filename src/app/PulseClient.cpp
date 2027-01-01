#include "app/PulseClient.hpp"

#include "modules/ModuleCatalog.hpp"
#include "systems/Theme.hpp"
#include "ui/PulseOverlay.hpp"

#include <Geode/loader/Loader.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/utils/general.hpp>
#include <Geode/Enums.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace geode::prelude;

namespace pulse {

namespace {

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

int gdButtonForReplayButton(std::uint8_t replayButton) {
    switch (replayButton) {
        case 0: return 1; // Jump
        case 1: return 2; // Left
        case 2: return 3; // Right
        default: return 0; // Down has no GJBaseGameLayer::handleButton equivalent here
    }
}

std::optional<std::uint8_t> replayButtonForGdButton(int gdButton) {
    switch (gdButton) {
        case 1: return 0;
        case 2: return 1;
        case 3: return 2;
        default: return std::nullopt;
    }
}

std::uint64_t fnv1a(std::string_view data) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string keyNameFromCode(int keyCode) {
    if (keyCode >= 0x41 && keyCode <= 0x5A) return std::string(1, static_cast<char>(keyCode));
    if (keyCode >= 0x30 && keyCode <= 0x39) return std::string(1, static_cast<char>(keyCode));
    if (keyCode >= 0x70 && keyCode <= 0x87) return "F" + std::to_string(keyCode - 0x70 + 1);
    switch (keyCode) {
        case 0x09: return "TAB";
        case 0x1B: return "ESCAPE";
        case 0x20: return "SPACE";
        case 0x0D: return "ENTER";
        case 0x08: return "BACKSPACE";
        case 0x2E: return "DELETE";
        case 0x2D: return "INSERT";
        case 0x24: return "HOME";
        case 0x23: return "END";
        case 0x21: return "PAGEUP";
        case 0x22: return "PAGEDOWN";
        case 0x26: return "UP";
        case 0x28: return "DOWN";
        case 0x25: return "LEFT";
        case 0x27: return "RIGHT";
        case 0x10: return "SHIFT";
        case 0x11: return "CTRL";
        case 0x12: return "ALT";
        case 0x13: return "PAUSE";
        case 0x2C: return "PRINTSCREEN";
        default: return "KEY" + std::to_string(keyCode);
    }
}

cocos2d::CCPoint playerPositionInObjectLayer(PlayLayer* layer, PlayerObject* player) {
    if (!layer || !player) return {0.f, 0.f};
    cocos2d::CCPoint world = player->getPosition();
    if (auto* parent = player->getParent()) {
        world = parent->convertToWorldSpace(world);
    }
    if (layer->m_objectLayer) {
        return layer->m_objectLayer->convertToNodeSpace(world);
    }
    return world;
}

} // namespace

PulseClient& PulseClient::get() {
    static PulseClient instance;
    return instance;
}

void PulseClient::initialize() {
    if (m_initialized) return;
    m_initialized = true;

    auto* mod = Mod::get();
    m_dataDir = std::filesystem::path(mod->getSaveDir().string()) / "pulse";
    m_replayDir = m_dataDir / "replays";
    std::error_code ec;
    std::filesystem::create_directories(m_replayDir, ec);
    std::filesystem::create_directories(m_dataDir / "exports", ec);
    std::filesystem::create_directories(m_dataDir / "backups", ec);
    m_library = ReplayLibrary(m_replayDir);
    m_library.ensureDirectory();

    auto recovery = ReplayLibrary::recoverJournals(m_replayDir);
    if (!recovery.ok) {
        log::warn("PULSE replay journal recovery: {}", recovery.message);
    }

    auto loadResult = m_config.loadFromFile(m_dataDir / "config.json");
    if (loadResult.recoveredFromCorruption) {
        log::warn("PULSE configuration was corrupt; defaults restored (backup: {})", loadResult.corruptBackup.string());
    }

    registerModuleCatalog(m_modules);
    m_profiles.initializeBuiltins();
    registerKeybindActions();

    // Theme before UI reads it.
    m_themeName = m_config.root().at("ui").at("theme").asStringOr("Midnight");

    if (const auto& modules = m_config.root().at("modules"); modules.isObject()) {
        std::string error;
        if (!m_modules.loadState(modules, &error)) log::warn("PULSE module state: {}", error);
    }
    if (const auto& binds = m_config.root().at("keybinds"); binds.isObject()) {
        std::string error;
        if (!m_keybinds.loadState(binds, &error)) log::warn("PULSE keybind state: {}", error);
    }
    if (const auto& profiles = m_config.root().at("profiles"); profiles.isObject()) {
        std::string error;
        if (!m_profiles.loadState(profiles, &error)) log::warn("PULSE profile state: {}", error);
    }

    m_modules.setChangeCallback([this](std::string_view id) { onModuleChanged(id); });

    m_keyListener = KeyboardInputEvent().listen([this](KeyboardInputData& data) {
        const bool release = data.action == KeyboardInputData::Action::Release;
        const bool repeat = data.action == KeyboardInputData::Action::Repeat;
        onKeyPress(static_cast<int>(data.key), static_cast<std::uint8_t>(data.modifiers), release, repeat);
    });

    m_mouseListener = MouseInputEvent().listen([this](MouseInputData& data) {
        if (!m_panelOpen) return;
        if (auto* overlay = PulseOverlay::shared()) {
            overlay->handleMouseButton(static_cast<int>(data.button),
                                       data.action == MouseInputData::Action::Press,
                                       static_cast<std::uint8_t>(data.modifiers));
        }
    });
    m_scrollListener = ScrollWheelEvent().listen([this](double, double yoff) {
        if (!m_panelOpen) return;
        if (auto* overlay = PulseOverlay::shared()) overlay->handleScroll(yoff);
    });

    refreshSettingsCache();
    m_lastTickWall = std::chrono::steady_clock::now();
    m_lastStatus = "PULSE ready";
    m_toastText.clear();
    m_toastRemaining = 0.0;
    log::info("PULSE Client {} initialized ({} modules, save dir {})", kClientVersion, m_modules.order().size(), m_dataDir.string());
}

void PulseClient::shutdown() {
    if (!m_initialized) return;
    save();
    m_initialized = false;
}

void PulseClient::registerKeybindActions() {
    auto parse = [](const char* text) -> std::vector<KeyChord> {
        auto chord = KeyChord::parse(text);
        return chord ? std::vector<KeyChord>{*chord} : std::vector<KeyChord>{};
    };
    m_keybinds.registerAction(KeybindAction{"ui.toggle", "Toggle PULSE Menu", "Open or close the PULSE overlay.", parse("TAB")});
    m_keybinds.registerAction(KeybindAction{"general.instant-restart", "Instant Restart", "Restart the level from the start.", parse("R")});
    m_keybinds.registerAction(KeybindAction{"general.quick-exit", "Quick Exit", "Exit the current level.", parse("Q")});
    m_keybinds.registerAction(KeybindAction{"general.copy-info", "Copy Level Info", "Copy level and session status to the clipboard.", parse("F9")});
    m_keybinds.registerAction(KeybindAction{"practice.noclip", "Toggle No-Clip", "Toggle the No-Clip Practice module.", parse("N")});
    m_keybinds.registerAction(KeybindAction{"replay.playback", "Toggle Replay Playback", "Toggle Replay Playback for the next attempt.", parse("F6")});
}

void PulseClient::loadPersistentState() {
    // Reserved for hot-reload; initialize() performs the initial load.
}

void PulseClient::persistManagers() {
    auto& root = m_config.root();
    if (!root.isObject()) root = ConfigStore::defaultDocument();
    root["schemaVersion"] = kConfigSchemaVersion;
    root["modules"] = m_modules.saveState();
    root["keybinds"] = m_keybinds.saveState();
    root["profiles"] = m_profiles.saveState();
    root["ui"]["theme"] = m_themeName;
}

void PulseClient::save() {
    if (m_dataDir.empty()) return;
    persistManagers();
    if (!m_config.saveToFile(m_dataDir / "config.json")) {
        log::warn("PULSE could not write configuration");
    }
}

void PulseClient::setStatus(std::string text) {
    m_lastStatus = std::move(text);
    if (m_modules.isEnabled("general.notifications")) {
        m_toastText = m_lastStatus;
        m_toastRemaining = 2.5;
    }
}

void PulseClient::setPanelOpen(bool open) {
    if (m_panelOpen == open) return;
    m_panelOpen = open;
    log::info("PULSE panel {}", open ? "opened" : "closed");
    if (open) ensureOverlay();
    if (auto* overlay = PulseOverlay::shared()) overlay->setPanelVisible(open);
}

void PulseClient::togglePanel() {
    setPanelOpen(!m_panelOpen);
}

void PulseClient::ensureOverlay() {
    auto* director = cocos2d::CCDirector::sharedDirector();
    if (!director) return;
    auto* scene = director->getRunningScene();
    if (!scene) return;
    auto* overlay = PulseOverlay::shared();
    if (!overlay) return;
    if (overlay->getParent() != scene) {
        overlay->removeFromParentAndCleanup(false);
        scene->addChild(overlay, 100000);
        // Running scenes can be scaled by GD's resolution fit; normalise the
        // overlay so its layout points map 1:1 onto CCDirector::getWinSize().
        float parentScale = scene->getScale();
        if (scene->getParent()) parentScale *= scene->getParent()->getScale();
        if (parentScale <= 0.01f || parentScale > 100.f) parentScale = 1.f;
        overlay->setScale(1.f / parentScale);
        const CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
        log::info("PULSE overlay attached (scene scale {:.3f}, win {:.0f}x{:.0f}, scene {:.0f}x{:.0f} anchor {:.2f},{:.2f})",
                  parentScale, win.width, win.height, scene->getContentSize().width, scene->getContentSize().height,
                  scene->getAnchorPoint().x, scene->getAnchorPoint().y);
        overlay->onAttachedToScene();
    }
}

void PulseClient::onMenuEntered() {
    ensureOverlay();
}

void PulseClient::onEditorOpened() {
    ensureOverlay();
}

// ---------------------------------------------------------------------------
// Input capture and dispatch
// ---------------------------------------------------------------------------

void PulseClient::onKeyPress(int keyCode, std::uint8_t modifiers, bool release, bool repeat) {
    if (release || repeat) return;
    log::debug("PULSE key {} (0x{:02X}) mods {}", keyCode, keyCode, modifiers);
    if (keyCode == 0x09) { // TAB
        togglePanel();
        return;
    }
    auto* overlay = PulseOverlay::shared();
    if (m_panelOpen) {
        if (overlay && overlay->handleKey(keyCode, modifiers)) return;
        if (keyCode == 0x1B) { // Escape closes the panel after popovers/search released it
            setPanelOpen(false);
            return;
        }
        return;
    }
    if ((modifiers & 2) && keyCode == 0x50) { // CTRL+P focuses the search field
        if (overlay) overlay->openPalette();
        else togglePanel();
        return;
    }
    if (overlay && overlay->handleHotkey(keyCode, modifiers)) return;

    KeyChord chord;
    chord.key = keyNameFromCode(keyCode);
    chord.modifiers = modifiers;
    auto action = m_keybinds.findAction(chord);
    if (!action) return;

    if (*action == "ui.toggle") {
        togglePanel();
    } else if (*action == "general.instant-restart" || *action == "general.quick-exit" || *action == "general.copy-info") {
        auto* layer = m_activePlayLayer;
        if (!layer) return;
        if (*action == "general.instant-restart" && m_modules.isEnabled("general.instant-restart")) {
            layer->resetLevelFromStart();
        } else if (*action == "general.quick-exit" && m_modules.isEnabled("general.quick-exit")) {
            layer->onQuit();
        } else if (*action == "general.copy-info" && m_modules.isEnabled("general.copy-info")) {
            std::string info = "PULSE | " + m_levelName + " | attempt " + std::to_string(m_stats.attempts)
                + " | best " + std::to_string(static_cast<int>(m_stats.bestPercent)) + "% | status "
                + (m_session.attemptAssisted() ? "ASSISTED" : "CLEAN") + " | tick " + std::to_string(m_currentTick);
            geode::utils::clipboard::write(info);
            setStatus("Copied level info");
        }
    } else if (*action == "practice.noclip") {
        m_modules.toggle("practice.noclip");
    } else if (*action == "replay.playback") {
        m_modules.toggle("replay.playback");
    }
}

void PulseClient::onModuleChanged(std::string_view id) {
    auto* state = m_modules.find(id);
    if (!state) return;

    if (state->enabled && requiresIsolation(state->def.classification) && m_attemptActive) {
        m_session.markAssistance(state->def.classification, state->def.id, static_cast<std::int64_t>(m_currentTick));
        m_stats.assistLatched = m_session.attemptAssisted();
        setStatus("Assisted run latched (" + std::string(classificationName(state->def.classification)) + ")");
    }

    if (id == "replay.auto-record") {
        if (state->enabled && m_attemptActive && !m_recording) beginRecording();
        if (!state->enabled && m_recording) {
            saveReplayIfRecording(false);
            m_recording = false;
        }
    } else if (id == "replay.playback") {
        if (state->enabled) {
            setStatus("Replay playback armed");
        } else {
            stopPlayback();
            setStatus("Replay playback off");
        }
    }

    refreshSettingsCache();
    save();
}

void PulseClient::refreshSettingsCache() {
    if (auto* mod = m_modules.find("replay.playback")) {
        m_blockPlaybackInput = mod->values.count("block-input") ? mod->values.at("block-input").asBool(true) : true;
    }
    if (auto* mod = m_modules.find("practice.death-markers")) {
        m_maxMarkers = mod->values.count("max-markers") ? mod->values.at("max-markers").asInt(50) : 50;
        m_maxMarkers = std::clamp(m_maxMarkers, 1, 200);
    }
    if (auto* mod = m_modules.find("hitboxes.player")) {
        m_hitboxFill = mod->values.count("fill") ? mod->values.at("fill").asBool(true) : true;
    }
    if (auto* mod = m_modules.find("hitboxes.objects")) {
        m_hitboxObjectsFill = mod->values.count("fill") ? mod->values.at("fill").asBool(true) : true;
        m_hitboxSolids = mod->values.count("solids") ? mod->values.at("solids").asBool(true) : true;
        m_hitboxHazards = mod->values.count("hazards") ? mod->values.at("hazards").asBool(true) : true;
        m_hitboxInteractives = mod->values.count("interactives") ? mod->values.at("interactives").asBool(true) : true;
    }
}

bool PulseClient::filterGameplayInput(bool down, int gdButton, bool isPlayer1) {
    if (m_injectingInput) return false; // synthetic playback input is always passed through
    if (!m_attemptActive) return false;
    if (m_playbackActive && m_blockPlaybackInput) return true;

    if (m_modules.isEnabled("replay.auto-record")) {
        auto button = replayButtonForGdButton(gdButton);
        if (button) {
            const std::uint8_t player = isPlayer1 ? 1 : 2;
            OperationResult result = down ? m_recorder.recordPress(m_currentTick, player, *button)
                                          : m_recorder.recordRelease(m_currentTick, player, *button);
            (void)result;
        }
    }
    if (down && gdButton != 0) {
        m_pressTimes.push_back(m_attemptElapsed);
        ++m_stats.levelInputs;
        ++m_stats.totalInputs;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Attempt lifecycle
// ---------------------------------------------------------------------------

std::string PulseClient::levelKeyFor(PlayLayer* layer, std::string& name, std::string& creator, std::string& fingerprint) {
    if (!layer || !layer->m_level) {
        name = "Unknown";
        creator = "";
        fingerprint = "";
        return "unknown";
    }
    auto* level = layer->m_level;
    name = level->m_levelName;
    creator = level->m_creatorName;
    const std::uint64_t hash = fnv1a(level->m_levelString);
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(hash));
    fingerprint = buffer;
    if (level->m_levelID.value() > 0) {
        return "level:" + std::to_string(static_cast<int>(level->m_levelID.value()));
    }
    return "local:" + name + ":" + fingerprint;
}

void PulseClient::beginRecording() {
    ReplayMetadata meta;
    meta.clientVersion = std::string(kClientVersion);
    meta.gameVersion = "2.2091";
    meta.levelId = m_levelId;
    meta.levelName = m_levelName;
    meta.creatorName = m_creatorName;
    meta.levelFingerprint = m_levelFingerprint;
    meta.createdAt = nowMs();
    meta.modifiedAt = meta.createdAt;
    meta.tags = {"auto"};

    int maxEvents = 50000;
    if (auto* mod = m_modules.find("replay.auto-record")) {
        if (mod->values.count("max-events")) maxEvents = mod->values.at("max-events").asInt(50000);
    }
    maxEvents = std::clamp(maxEvents, 1000, 500000);

    auto result = m_recorder.begin(meta);
    (void)result;
    // begin() does not resize the recorder's cap, so rebuild if needed.
    if (m_recorder.maxEvents() != static_cast<std::size_t>(maxEvents)) {
        m_recorder = ReplayRecorder(meta, static_cast<std::size_t>(maxEvents));
    }
    m_recording = true;
    m_stats.replayEvents = 0;
}

void PulseClient::saveReplayIfRecording(bool completed) {
    if (!m_recording) return;
    if (m_recorder.eventCount() == 0) {
        m_recording = false;
        return;
    }
    m_recorder.setDurationTicks(m_currentTick);
    std::string error;
    auto replay = m_recorder.snapshot(&error);
    m_recording = false;
    m_stats.replayEvents = 0;
    if (!replay) {
        setStatus("Replay snapshot failed: " + error);
        log::warn("PULSE replay snapshot failed: {}", error);
        return;
    }
    replay->metadata.modifiedAt = nowMs();
    replay->metadata.practice = m_activePlayLayer ? m_activePlayLayer->m_isPracticeMode : false;
    replay->metadata.assisted = m_session.attemptAssisted();
    replay->metadata.platformer = m_activePlayLayer ? m_activePlayLayer->m_isPlatformer : false;
    replay->metadata.dual = m_activePlayLayer ? m_activePlayLayer->m_gameState.m_isDualMode : false;
    replay->metadata.durationTicks = m_currentTick;
    if (completed) replay->metadata.tags.push_back("complete");

    const std::string base = ReplayLibrary::sanitizeBaseName("level-" + m_levelId + "-auto");
    std::string id;
    auto saved = m_library.saveNew(*replay, base, &id);
    if (!saved.ok) {
        setStatus("Replay save failed: " + saved.message);
        log::warn("PULSE replay save failed: {}", saved.message);
        return;
    }
    setStatus("Replay saved: " + id + " (" + std::to_string(replay->events.size()) + " events)");
}

std::optional<Replay> PulseClient::findLatestReplayForLevel() const {
    ReplaySearchQuery query;
    query.levelId = m_levelId;
    auto entries = m_library.search(query);
    const ReplayLibraryEntry* best = nullptr;
    for (const auto& entry : entries) {
        if (entry.levelName != m_levelName) continue;
        if (!best || entry.modifiedAt > best->modifiedAt) best = &entry;
    }
    if (!best) return std::nullopt;
    std::string error;
    auto replay = m_library.load(best->id, &error);
    if (!replay) log::warn("PULSE could not load replay {}: {}", best->id, error);
    return replay;
}

void PulseClient::stopPlayback() {
    if (!m_playbackActive) {
        m_playback.unload();
        m_playbackLoadedForAttempt = false;
        return;
    }
    // Release any buttons the replay still holds so the player is not stuck holding.
    if (auto* replay = m_playback.replay(); replay && m_activePlayLayer) {
        for (std::uint8_t player = 1; player <= 2; ++player) {
            for (std::uint8_t button = 0; button < kReplayButtonCount; ++button) {
                if (m_playback.isDown(player, button)) {
                    const int gdButton = gdButtonForReplayButton(button);
                    if (gdButton != 0) injectInput(m_activePlayLayer, false, gdButton, player == 1);
                }
            }
        }
    }
    m_playbackActive = false;
    m_playback.unload();
    m_playbackLoadedForAttempt = false;
}

void PulseClient::injectInput(PlayLayer* layer, bool down, int gdButton, bool isPlayer1) {
    if (!layer || gdButton == 0) return;
    m_injectingInput = true;
    layer->handleButton(down, gdButton, isPlayer1);
    m_injectingInput = false;
}

void PulseClient::processPlayback(PlayLayer* layer) {
    if (!m_playbackActive || !layer) return;
    const std::uint32_t tick = m_currentTick;
    if (tick > 0) {
        auto events = m_playback.advanceTo(tick);
        for (const auto& event : events) {
            const int gdButton = gdButtonForReplayButton(event.button);
            if (gdButton != 0) injectInput(layer, event.down, gdButton, event.player == 1);
        }
    }
}

void PulseClient::onAttemptStart(PlayLayer* layer) {
    if (!layer) return;
    ensureOverlay();

    if (m_attemptActive) {
        // Previous attempt ended without a death/complete callback (for example a
        // manual retry): record it as an incomplete attempt, never as clean.
        saveReplayIfRecording(false);
        finalizeAttempt(false, m_lastPercent);
    }

    m_activePlayLayer = layer;
    std::string name, creator, fingerprint;
    std::string key = levelKeyFor(layer, name, creator, fingerprint);
    const bool levelChanged = key != m_levelKey;
    if (levelChanged) {
        stopPlayback();
        m_markers.clear();
        m_markersKey = key;
    }
    m_levelKey = key;
    m_levelName = name;
    m_creatorName = creator;
    m_levelFingerprint = fingerprint;
    m_levelId = (layer->m_level && layer->m_level->m_levelID.value() > 0)
                    ? std::to_string(static_cast<int>(layer->m_level->m_levelID.value()))
                    : "0";

    if (m_drawOwner != layer) {
        m_drawOwner = layer;
        m_markerDraw = nullptr;
        m_hitboxDraw = nullptr;
        m_hitboxWasVisible = false;
    }

    m_attemptActive = true;
    m_attemptElapsed = 0.0;
    m_currentTick = 0;
    m_lastPercent = 0.0;
    m_retryDelayRemaining = 0.0;
    m_pressTimes.clear();
    m_stats.currentTick = 0;
    m_stats.levelSeconds = 0.0;
    m_stats.levelInputs = 0;

    std::vector<std::pair<std::string, Classification>> activeNonGreen;
    for (const auto* state : m_modules.all()) {
        if (state->enabled && requiresIsolation(state->def.classification)) {
            activeNonGreen.emplace_back(state->def.id, state->def.classification);
        }
    }
    m_session.beginAttempt(m_levelKey, m_levelName, activeNonGreen, 0);
    m_stats.assistLatched = m_session.attemptAssisted();
    ++m_stats.attempts;
    updateLevelDrawNodes(layer);
    drawMarkers();

    if (m_modules.isEnabled("replay.auto-record")) {
        beginRecording();
    }

    stopPlayback();
    if (m_modules.isEnabled("replay.playback")) {
        if (auto replay = findLatestReplayForLevel()) {
            auto loaded = m_playback.load(*replay);
            if (loaded.ok) {
                m_playback.seek(0);
                m_playbackLoadedForAttempt = true;
                m_playbackActive = true;
                // Events exactly at tick 0 were already applied by seek(0); replay them
                // into the game and continue with advanceTo() for later ticks.
                for (const auto& event : replay->events) {
                    if (event.tick != 0) break;
                    const int gdButton = gdButtonForReplayButton(event.button);
                    if (gdButton != 0) injectInput(layer, event.down, gdButton, event.player == 1);
                }
                setStatus("Playback: " + std::to_string(replay->events.size()) + " events");
            }
        } else {
            setStatus("Playback armed: no replay for this level yet");
        }
    }
}

void PulseClient::updateLevelDrawNodes(PlayLayer* layer) {
    if (!layer || !layer->m_objectLayer) return;
    if (!m_markerDraw) {
        m_markerDraw = cocos2d::CCDrawNode::create();
        if (m_markerDraw) {
            m_markerDraw->setID("pulse-death-markers");
            layer->m_objectLayer->addChild(m_markerDraw, 1000);
        }
    }
    if (!m_hitboxDraw) {
        m_hitboxDraw = cocos2d::CCDrawNode::create();
        if (m_hitboxDraw) {
            m_hitboxDraw->setID("pulse-player-hitbox");
            layer->m_objectLayer->addChild(m_hitboxDraw, 1001);
        }
    }
}

void PulseClient::drawMarkers() {
    if (!m_markerDraw) return;
    m_markerDraw->clear();
    for (const auto& marker : m_markers) {
        cocos2d::ccColor4F dot{1.0f, 0.25f, 0.3f, 0.85f};
        m_markerDraw->drawDot(marker.position, 7.0f, dot);
        cocos2d::ccColor4F ring{1.0f, 0.85f, 0.85f, 0.95f};
        cocos2d::ccColor4F empty{0.0f, 0.0f, 0.0f, 0.0f};
        m_markerDraw->drawCircle(marker.position, 9.0f, empty, 1.5f, ring, 16);
    }
}

void PulseClient::updateHitbox(PlayLayer* layer) {
    if (!layer) return;
    const bool wantPlayer = m_modules.isEnabled("hitboxes.player");
    const bool wantObjects = m_modules.isEnabled("hitboxes.objects");
    const bool show = (wantPlayer && layer->m_player1) || wantObjects;
    if (!show) {
        if (m_hitboxDraw && m_hitboxWasVisible) m_hitboxDraw->clear();
        m_hitboxWasVisible = false;
        return;
    }
    if (!m_hitboxDraw) return;
    m_hitboxDraw->clear();
    m_hitboxWasVisible = true;

    if (wantObjects) drawObjectHitboxes(layer);
    if (wantPlayer) drawPlayerHitbox(layer);
}

void PulseClient::drawPlayerHitbox(PlayLayer* layer) {
    PlayerObject* player = layer ? layer->m_player1 : nullptr;
    if (!player || player->m_isDead || player->m_isHidden) return;

    const cocos2d::CCPoint pos = playerPositionInObjectLayer(layer, player);

    // GD's player collision box is 30x30 for cube/ball/wave/robot/spider/swing
    // and 30x20 for ship/UFO, scaled by the vehicle size (mini = 0.6).
    float halfW = 15.0f;
    float halfH = 15.0f;
    if (player->m_isShip || player->m_isBird) halfH = 10.0f;

    float scale = 1.0f;
    const float vehicle = player->m_vehicleSize;
    if (vehicle > 0.2f && vehicle < 1.05f) scale = vehicle;
    halfW *= scale;
    halfH *= scale;

    cocos2d::ccColor4F border{0.34f, 1.0f, 0.62f, 0.98f};
    cocos2d::ccColor4F fill{0.34f, 1.0f, 0.62f, m_hitboxFill ? 0.18f : 0.0f};
    m_hitboxDraw->drawRect(cocos2d::CCPoint{pos.x - halfW, pos.y - halfH},
                           cocos2d::CCPoint{pos.x + halfW, pos.y + halfH}, fill, 1.5f, border);
    cocos2d::ccColor4F center{1.0f, 1.0f, 1.0f, 0.92f};
    m_hitboxDraw->drawDot(pos, 1.8f, center);
}

void PulseClient::drawObjectHitboxes(PlayLayer* layer) {
    if (!layer || !layer->m_objects || !layer->m_objectLayer || !m_hitboxDraw) return;

    const cocos2d::CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    const cocos2d::CCPoint cornerA = layer->m_objectLayer->convertToNodeSpace(cocos2d::CCPoint{0.f, 0.f});
    const cocos2d::CCPoint cornerB = layer->m_objectLayer->convertToNodeSpace(cocos2d::CCPoint{win.width, win.height});
    const float margin = 80.f;
    const float minX = std::min(cornerA.x, cornerB.x) - margin;
    const float maxX = std::max(cornerA.x, cornerB.x) + margin;
    const float minY = std::min(cornerA.y, cornerB.y) - margin;
    const float maxY = std::max(cornerA.y, cornerB.y) + margin;

    cocos2d::CCArray* objects = layer->m_objects;
    const unsigned int total = objects->count();
    const unsigned int scanLimit = std::min(total, 30000u);
    constexpr int kMaxBoxesPerFrame = 1400;
    int drawn = 0;

    for (unsigned int i = 0; i < scanLimit && drawn < kMaxBoxesPerFrame; ++i) {
        auto* raw = objects->objectAtIndex(i);
        if (!raw) continue;
        auto* object = static_cast<GameObject*>(raw);
        if (!object->isVisible()) continue;

        int kind = 0; // 1 = solid, 2 = hazard, 3 = interactive
        switch (object->getType()) {
            case GameObjectType::Solid:
            case GameObjectType::Slope:
            case GameObjectType::Breakable:
            case GameObjectType::CollisionObject:
                kind = 1;
                break;
            case GameObjectType::Hazard:
            case GameObjectType::AnimatedHazard:
                kind = 2;
                break;
            case GameObjectType::InverseGravityPortal:
            case GameObjectType::NormalGravityPortal:
            case GameObjectType::ShipPortal:
            case GameObjectType::CubePortal:
            case GameObjectType::YellowJumpPad:
            case GameObjectType::PinkJumpPad:
            case GameObjectType::GravityPad:
            case GameObjectType::YellowJumpRing:
            case GameObjectType::PinkJumpRing:
            case GameObjectType::GravityRing:
            case GameObjectType::InverseMirrorPortal:
            case GameObjectType::NormalMirrorPortal:
            case GameObjectType::BallPortal:
            case GameObjectType::RegularSizePortal:
            case GameObjectType::MiniSizePortal:
            case GameObjectType::UfoPortal:
            case GameObjectType::SecretCoin:
            case GameObjectType::DualPortal:
            case GameObjectType::SoloPortal:
            case GameObjectType::WavePortal:
            case GameObjectType::RobotPortal:
            case GameObjectType::TeleportPortal:
            case GameObjectType::GreenRing:
            case GameObjectType::Collectible:
            case GameObjectType::UserCoin:
            case GameObjectType::DropRing:
            case GameObjectType::SpiderPortal:
            case GameObjectType::RedJumpPad:
            case GameObjectType::RedJumpRing:
            case GameObjectType::CustomRing:
            case GameObjectType::DashRing:
            case GameObjectType::GravityDashRing:
            case GameObjectType::SwingPortal:
            case GameObjectType::GravityTogglePortal:
            case GameObjectType::SpiderOrb:
            case GameObjectType::SpiderPad:
            case GameObjectType::TeleportOrb:
                kind = 3;
                break;
            default:
                continue;
        }

        if (kind == 1 && !m_hitboxSolids) continue;
        if (kind == 2 && !m_hitboxHazards) continue;
        if (kind == 3 && !m_hitboxInteractives) continue;

        const cocos2d::CCRect rect = object->getObjectRect();
        if (rect.size.width <= 0.f || rect.size.height <= 0.f) continue;
        if (rect.origin.x > maxX || rect.origin.x + rect.size.width < minX) continue;
        if (rect.origin.y > maxY || rect.origin.y + rect.size.height < minY) continue;

        float r = 0.30f, g = 0.95f, b = 0.55f;
        if (kind == 2) { r = 1.0f; g = 0.26f; b = 0.32f; }
        else if (kind == 3) { r = 1.0f; g = 0.82f; b = 0.28f; }

        cocos2d::ccColor4F border{r, g, b, 0.95f};
        cocos2d::ccColor4F fill{r, g, b, m_hitboxObjectsFill ? 0.18f : 0.0f};
        m_hitboxDraw->drawRect(cocos2d::CCPoint{rect.origin.x, rect.origin.y},
                               cocos2d::CCPoint{rect.origin.x + rect.size.width, rect.origin.y + rect.size.height},
                               fill, 1.0f, border);
        ++drawn;
    }
}

void PulseClient::clearLevelDrawNodes() {
    if (m_markerDraw) {
        m_markerDraw->removeFromParent();
        m_markerDraw = nullptr;
    }
    if (m_hitboxDraw) {
        m_hitboxDraw->removeFromParent();
        m_hitboxDraw = nullptr;
    }
    m_drawOwner = nullptr;
    m_hitboxWasVisible = false;
}

double PulseClient::currentPercent(PlayLayer* layer, PlayerObject* player) const {
    if (!layer || !player) return 0.0;
    const float endX = layer->m_endXPosition;
    if (endX <= 1.0f) return 0.0;
    const double percent = (static_cast<double>(player->getPositionX()) / static_cast<double>(endX)) * 100.0;
    return std::clamp(percent, 0.0, 100.0);
}

void PulseClient::onAttemptTick(PlayLayer* layer, float dt) {
    if (!layer) return;
    if (layer != m_activePlayLayer || (!m_attemptActive && m_activePlayLayer != layer)) {
        // Covers the rare case where the first resetLevel happened before hooks were live.
        onAttemptStart(layer);
    }
    ensureOverlay();

    if (dt > 0.0f) {
        const float ms = dt * 1000.0f;
        m_stats.frameMs = m_stats.frameMs <= 0.0f ? ms : (m_stats.frameMs * 0.9f + ms * 0.1f);
        const float fps = 1000.0f / std::max(m_stats.frameMs, 0.01f);
        m_stats.fps = m_stats.fps <= 0.0f ? fps : (m_stats.fps * 0.9f + fps * 0.1f);
    }

    if (m_toastRemaining > 0.0) {
        m_toastRemaining = std::max(0.0, m_toastRemaining - static_cast<double>(dt));
    }

    if (m_attemptActive) {
        m_attemptElapsed += static_cast<double>(dt);
        m_stats.sessionSeconds += static_cast<double>(dt);
        m_stats.levelSeconds += static_cast<double>(dt);
        m_currentTick = static_cast<std::uint32_t>(std::max<long long>(0, std::llround(m_attemptElapsed * kSimulationTickHz)));
        m_stats.currentTick = m_currentTick;

        if (m_recording) m_stats.replayEvents = static_cast<int>(m_recorder.eventCount());

        if (layer->m_player1) {
            const double percent = currentPercent(layer, layer->m_player1);
            if (percent > m_lastPercent) m_lastPercent = percent;
        }
        processPlayback(layer);
    }

    if (m_retryDelayRemaining > 0.0) {
        m_retryDelayRemaining -= static_cast<double>(dt);
        if (m_retryDelayRemaining <= 0.0 && m_activePlayLayer && !m_attemptActive) {
            m_activePlayLayer->resetLevel();
        }
    }

    updateHitbox(layer);
}

void PulseClient::finalizeAttempt(bool completed, double percent) {
    if (!m_attemptActive) return;
    const SessionRecord record = m_session.endAttempt(completed, percent);
    m_attemptActive = false;
    m_stats.assistLatched = m_session.attemptAssisted();
    m_stats.lastPercent = record.bestPercent;
    if (record.bestPercent > m_stats.bestPercent) m_stats.bestPercent = record.bestPercent;
    if (record.completed) {
        if (record.assisted()) {
            ++m_stats.assistedCompletions;
            setStatus("Assisted completion (not a clean run)");
        } else {
            ++m_stats.cleanCompletions;
            setStatus("Clean completion recorded");
        }
    }
}

void PulseClient::onPlayerDeath(PlayLayer* layer, PlayerObject* player) {
    if (!layer || layer != m_activePlayLayer || !m_attemptActive) return;

    const double percent = currentPercent(layer, player);
    m_lastPercent = std::max(m_lastPercent, percent);
    ++m_stats.deaths;

    if (m_modules.isEnabled("practice.death-markers") && player && layer->m_objectLayer) {
        const cocos2d::CCPoint local = playerPositionInObjectLayer(layer, player);
        m_markers.push_back(DeathMarker{local, m_currentTick});
        m_maxMarkers = std::clamp(m_maxMarkers, 1, 200);
        if (static_cast<int>(m_markers.size()) > m_maxMarkers) {
            m_markers.erase(m_markers.begin(), m_markers.begin() + (static_cast<std::ptrdiff_t>(m_markers.size()) - m_maxMarkers));
        }
        drawMarkers();
    }

    saveReplayIfRecording(false);
    finalizeAttempt(false, percent);

    if (m_modules.isEnabled("general.autoretry")) {
        double delay = 0.35;
        if (auto* mod = m_modules.find("general.autoretry")) {
            if (mod->values.count("delay")) delay = mod->values.at("delay").asDouble(0.35);
        }
        m_retryDelayRemaining = std::max(0.0, delay) + 0.0001;
    }
}

void PulseClient::onLevelComplete(PlayLayer* layer) {
    if (!layer || layer != m_activePlayLayer) return;
    if (!m_attemptActive) return;
    m_lastPercent = 100.0;
    saveReplayIfRecording(true);
    finalizeAttempt(true, 100.0);
    stopPlayback();
}

void PulseClient::onAttemptQuit(PlayLayer* layer) {
    if (!layer || layer != m_activePlayLayer) return;
    if (m_attemptActive) {
        saveReplayIfRecording(false);
        finalizeAttempt(false, m_lastPercent);
    }
    stopPlayback();
    m_retryDelayRemaining = 0.0;
    m_activePlayLayer = nullptr;
    clearLevelDrawNodes();
}

void PulseClient::onLevelExit(PlayLayer* layer) {
    if (layer != m_activePlayLayer) return;
    onAttemptQuit(layer);
}

bool PulseClient::shouldBlockDeath() const {
    return m_attemptActive && m_modules.isEnabled("practice.noclip");
}

// ---------------------------------------------------------------------------
// Themes
// ---------------------------------------------------------------------------

const Theme* PulseClient::activeTheme() const {
    static const std::vector<Theme> fallback{Theme{"midnight", "Midnight", 1, {98, 138, 255, 255}, {18, 22, 38, 246}, {224, 230, 244, 255}}};
    const auto& presets = ThemeLibrary::presets();
    for (const Theme& theme : presets) {
        if (theme.id == m_themeName || theme.name == m_themeName) return &theme;
    }
    if (!presets.empty()) return &presets.front();
    return &fallback.front();
}

void PulseClient::cycleTheme(int direction) {
    const auto& presets = ThemeLibrary::presets();
    if (presets.empty()) return;
    const Theme* current = activeTheme();
    int index = 0;
    for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
        if (presets[static_cast<std::size_t>(i)].id == current->id) { index = i; break; }
    }
    const int count = static_cast<int>(presets.size());
    index = ((index + direction) % count + count) % count;
    m_themeName = presets[static_cast<std::size_t>(index)].id;
    save();
    if (auto* overlay = PulseOverlay::shared()) overlay->applyTheme();
    setStatus("Theme: " + std::string(presets[static_cast<std::size_t>(index)].name));
}

void PulseClient::selectTheme(std::string_view idOrName) {
    const auto& presets = ThemeLibrary::presets();
    for (const Theme& theme : presets) {
        if (theme.id == idOrName || theme.name == idOrName) {
            m_themeName = theme.id;
            save();
            if (auto* overlay = PulseOverlay::shared()) overlay->applyTheme();
            setStatus("Theme: " + std::string(theme.name));
            return;
        }
    }
}

void PulseClient::accentColor(int& r, int& g, int& b) const {
    const Theme* theme = activeTheme();
    r = theme->accent.r;
    g = theme->accent.g;
    b = theme->accent.b;
}

void PulseClient::tickToast(float dt) {
    if (m_toastRemaining > 0.0f) {
        m_toastRemaining = std::max(0.0, m_toastRemaining - static_cast<double>(dt));
    }
}

float PulseClient::cps() const {
    const double cutoff = m_attemptElapsed - 1.0;
    int count = 0;
    for (auto it = m_pressTimes.rbegin(); it != m_pressTimes.rend(); ++it) {
        if (*it >= cutoff) ++count;
        else break;
    }
    return static_cast<float>(count);
}

} // namespace pulse

