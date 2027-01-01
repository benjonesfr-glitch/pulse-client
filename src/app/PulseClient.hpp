#pragma once

#include "core/Config.hpp"
#include "core/Keybinds.hpp"
#include "core/Modules.hpp"
#include "core/Profiles.hpp"
#include "core/Session.hpp"
#include "core/Types.hpp"
#include "replay/Replay.hpp"

#include <Geode/Geode.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

struct SessionStats {
    int attempts = 0;
    int deaths = 0;
    int cleanCompletions = 0;
    int assistedCompletions = 0;
    int totalInputs = 0;
    int levelInputs = 0;
    double bestPercent = 0.0;
    double lastPercent = 0.0;
    double sessionSeconds = 0.0;
    double cleanupSeconds = 0.0;
    double levelSeconds = 0.0;
    float fps = 0.0f;
    float frameMs = 0.0f;
    std::uint32_t currentTick = 0;
    int replayEvents = 0;
    bool assistLatched = false;
};

struct DeathMarker {
    cocos2d::CCPoint position;
    std::uint32_t tick = 0;
};

// Central runtime owner. Hooks translate Geometry Dash callbacks into method
// calls here; UI reads state through const accessors. All persistent state is
// owned by the core managers so the runtime layer holds no duplicate flags.
class PulseClient {
public:
    static PulseClient& get();

    void initialize();
    void shutdown();
    void save();

    ConfigStore& config() { return m_config; }
    ModuleManager& modules() { return m_modules; }
    KeybindManager& keybinds() { return m_keybinds; }
    ProfileManager& profiles() { return m_profiles; }
    SessionIntegrity& session() { return m_session; }
    ReplayLibrary& library() { return m_library; }

    const std::filesystem::path& dataDir() const { return m_dataDir; }
    const std::filesystem::path& replayDir() const { return m_replayDir; }
    const SessionStats& stats() const { return m_stats; }
    const std::vector<DeathMarker>& deathMarkers() const { return m_markers; }
    const std::string& levelName() const { return m_levelName; }
    const std::string& levelKey() const { return m_levelKey; }
    const std::string& creatorName() const { return m_creatorName; }
    bool attemptActive() const { return m_attemptActive; }
    bool playbackActive() const { return m_playbackActive; }
    bool recording() const { return m_recording; }
    bool panelOpen() const { return m_panelOpen; }
    void setPanelOpen(bool open);
    void togglePanel();
    const std::string& lastStatus() const { return m_lastStatus; }
    void setStatus(std::string text);

    // Messages shown by the overlay toast. Survives scene changes.
    const std::string& toastText() const { return m_toastText; }
    double toastRemaining() const { return m_toastRemaining; }
    void tickToast(float dt);

    // Presses per second over the last second of the active attempt.
    float cps() const;

    // Overlay lifetime.
    void ensureOverlay();

    // Game hooks.
    void onAttemptStart(PlayLayer* layer);
    void onAttemptTick(PlayLayer* layer, float dt);
    void onAttemptQuit(PlayLayer* layer);
    void onLevelExit(PlayLayer* layer);
    bool shouldBlockDeath() const;
    void onPlayerDeath(PlayLayer* layer, PlayerObject* player);
    void onLevelComplete(PlayLayer* layer);
    // Returns true when the original gameplay input should be suppressed.
    bool filterGameplayInput(bool down, int gdButton, bool isPlayer1);
    void onEditorOpened();
    void onMenuEntered();

    void onModuleChanged(std::string_view id);
    void onKeyPress(int keyCode, std::uint8_t modifiers, bool release, bool repeat);

    // Theme helpers (colour values are RGB 0-255).
    const std::string& themeName() const { return m_themeName; }
    const struct Theme* activeTheme() const;
    void cycleTheme(int direction = 1);
    void selectTheme(std::string_view idOrName);
    void accentColor(int& r, int& g, int& b) const;

    PulseClient(const PulseClient&) = delete;
    PulseClient& operator=(const PulseClient&) = delete;

private:
    PulseClient() = default;

    void registerKeybindActions();
    void refreshSettingsCache();
    void loadPersistentState();
    void persistManagers();
    void beginRecording();
    void saveReplayIfRecording(bool completed);
    void stopPlayback();
    void injectInput(PlayLayer* layer, bool down, int gdButton, bool isPlayer1);
    void processPlayback(PlayLayer* layer);
    void finalizeAttempt(bool completed, double percent);
    double currentPercent(PlayLayer* layer, PlayerObject* player) const;
    void updateLevelDrawNodes(PlayLayer* layer);
    void drawMarkers();
    void updateHitbox(PlayLayer* layer);
    void drawPlayerHitbox(PlayLayer* layer);
    void drawObjectHitboxes(PlayLayer* layer);
    void clearLevelDrawNodes();
    std::optional<Replay> findLatestReplayForLevel() const;
    static std::string levelKeyFor(PlayLayer* layer, std::string& name, std::string& creator, std::string& fingerprint);

    // Managers
    ConfigStore m_config;
    ModuleManager m_modules;
    KeybindManager m_keybinds;
    ProfileManager m_profiles;
    ReplayLibrary m_library{std::filesystem::path("replays")};
    SessionIntegrity m_session;

    std::filesystem::path m_dataDir;
    std::filesystem::path m_replayDir;
    bool m_initialized = false;
    geode::ListenerHandle m_keyListener;
    geode::ListenerHandle m_mouseListener;
    geode::ListenerHandle m_scrollListener;

    // Level state
    PlayLayer* m_activePlayLayer = nullptr;
    PlayLayer* m_drawOwner = nullptr;
    std::string m_levelKey;
    std::string m_levelName;
    std::string m_creatorName;
    std::string m_levelFingerprint;
    std::string m_levelId;
    bool m_attemptActive = false;
    double m_attemptElapsed = 0.0;
    std::uint32_t m_currentTick = 0;
    double m_lastPercent = 0.0;
    double m_retryDelayRemaining = 0.0;
    std::vector<DeathMarker> m_markers;
    std::string m_markersKey;
    cocos2d::CCDrawNode* m_markerDraw = nullptr;
    cocos2d::CCDrawNode* m_hitboxDraw = nullptr;
    bool m_hitboxWasVisible = false;
    std::vector<double> m_pressTimes;

    // Input / replay
    ReplayRecorder m_recorder;
    bool m_recording = false;
    ReplayPlayback m_playback;
    bool m_playbackActive = false;
    bool m_injectingInput = false;
    std::size_t m_playbackTick0Cursor = 0;
    bool m_playbackLoadedForAttempt = false;
    int m_replayButtonSetting = 0;

    // Settings cache
    bool m_blockPlaybackInput = true;
    int m_maxMarkers = 50;
    bool m_hitboxFill = true;
    bool m_hitboxObjectsFill = true;
    bool m_hitboxSolids = true;
    bool m_hitboxHazards = true;
    bool m_hitboxInteractives = true;

    // UI state
    bool m_panelOpen = false;
    std::string m_themeName = "Midnight";
    std::string m_lastStatus = "Idle";
    std::string m_toastText;
    double m_toastRemaining = 0.0;
    SessionStats m_stats;
    std::chrono::steady_clock::time_point m_lastTickWall{};
};

} // namespace pulse

