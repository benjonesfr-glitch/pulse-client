#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

inline constexpr std::string_view kClientName = "PULSE Client";
inline constexpr std::string_view kClientVersion = "0.1.0";
inline constexpr int kConfigSchemaVersion = 1;
inline constexpr uint16_t kReplayFormatVersion = 1;

// Geometry Dash 2.2+ simulates physics at 240 ticks per second. Rendered frames
// and wall-clock milliseconds are separate units and must never be conflated.
inline constexpr double kSimulationTickHz = 240.0;
inline constexpr double kSimulationTickMs = 1000.0 / kSimulationTickHz;

constexpr double ticksToMs(std::int64_t ticks) {
    return static_cast<double>(ticks) * kSimulationTickMs;
}

constexpr std::int64_t msToTicks(double ms) {
    return static_cast<std::int64_t>(ms / kSimulationTickMs + (ms >= 0.0 ? 0.5 : -0.5));
}

enum class Category : std::uint8_t {
    Favorites = 0,
    General,
    Gameplay,
    Practice,
    Input,
    FrameCorrection,
    Replay,
    MacroStudio,
    Physics,
    Hitboxes,
    StartPositions,
    Visual,
    Player,
    Icons,
    Performance,
    Audio,
    ClickSounds,
    Labels,
    Statistics,
    LevelEditor,
    CreatorTools,
    Renderer,
    Accessibility,
    Keybinds,
    Profiles,
    Plugins,
    Appearance,
    Settings,
    Diagnostics,
    // Expanded client surface (module taxonomy from the UI/expansion spec).
    PulseClient,
    Universal,
    Speedhack,
    Cosmetic,
    Effects,
    Status,
    Display,
    Creator,
    Utilities,
    SessionIntegrity,
    Count
};

inline constexpr std::size_t kCategoryCount = static_cast<std::size_t>(Category::Count);

inline constexpr std::string_view categoryName(Category category) {
    switch (category) {
        case Category::Favorites: return "Favorites";
        case Category::General: return "General";
        case Category::Gameplay: return "Gameplay";
        case Category::Practice: return "Practice";
        case Category::Input: return "Input";
        case Category::FrameCorrection: return "Frame Correction";
        case Category::Replay: return "Replay";
        case Category::MacroStudio: return "Macro Studio";
        case Category::Physics: return "Physics";
        case Category::Hitboxes: return "Hitboxes";
        case Category::StartPositions: return "Start Positions";
        case Category::Visual: return "Visual";
        case Category::Player: return "Player";
        case Category::Icons: return "Icons";
        case Category::Performance: return "Performance";
        case Category::Audio: return "Audio";
        case Category::ClickSounds: return "Click Sounds";
        case Category::Labels: return "Labels";
        case Category::Statistics: return "Statistics";
        case Category::LevelEditor: return "Level Editor";
        case Category::CreatorTools: return "Creator Tools";
        case Category::Renderer: return "Renderer";
        case Category::Accessibility: return "Accessibility";
        case Category::Keybinds: return "Keybinds";
        case Category::Profiles: return "Profiles";
        case Category::Plugins: return "Plugins";
        case Category::Appearance: return "Appearance";
        case Category::Settings: return "Settings";
        case Category::Diagnostics: return "Diagnostics";
        case Category::PulseClient: return "PULSE";
        case Category::Universal: return "Universal";
        case Category::Speedhack: return "Speedhack";
        case Category::Cosmetic: return "Cosmetic";
        case Category::Effects: return "Effects";
        case Category::Status: return "Status";
        case Category::Display: return "Display";
        case Category::Creator: return "Creator";
        case Category::Utilities: return "Utilities";
        case Category::SessionIntegrity: return "Session Integrity";
        case Category::Count: break;
    }
    return "Unknown";
}

inline constexpr std::string_view categorySlug(Category category) {
    switch (category) {
        case Category::Favorites: return "favorites";
        case Category::General: return "general";
        case Category::Gameplay: return "gameplay";
        case Category::Practice: return "practice";
        case Category::Input: return "input";
        case Category::FrameCorrection: return "frame-correction";
        case Category::Replay: return "replay";
        case Category::MacroStudio: return "macro-studio";
        case Category::Physics: return "physics";
        case Category::Hitboxes: return "hitboxes";
        case Category::StartPositions: return "start-positions";
        case Category::Visual: return "visual";
        case Category::Player: return "player";
        case Category::Icons: return "icons";
        case Category::Performance: return "performance";
        case Category::Audio: return "audio";
        case Category::ClickSounds: return "click-sounds";
        case Category::Labels: return "labels";
        case Category::Statistics: return "statistics";
        case Category::LevelEditor: return "level-editor";
        case Category::CreatorTools: return "creator-tools";
        case Category::Renderer: return "renderer";
        case Category::Accessibility: return "accessibility";
        case Category::Keybinds: return "keybinds";
        case Category::Profiles: return "profiles";
        case Category::Plugins: return "plugins";
        case Category::Appearance: return "appearance";
        case Category::Settings: return "settings";
        case Category::Diagnostics: return "diagnostics";
        case Category::PulseClient: return "pulse-client";
        case Category::Universal: return "universal";
        case Category::Speedhack: return "speedhack";
        case Category::Cosmetic: return "cosmetic";
        case Category::Effects: return "effects";
        case Category::Status: return "status";
        case Category::Display: return "display";
        case Category::Creator: return "creator";
        case Category::Utilities: return "utilities";
        case Category::SessionIntegrity: return "session-integrity";
        case Category::Count: break;
    }
    return "unknown";
}

inline std::optional<Category> categoryFromSlug(std::string_view slug) {
    for (std::size_t i = 0; i < kCategoryCount; ++i) {
        auto category = static_cast<Category>(i);
        if (categorySlug(category) == slug) return category;
    }
    return std::nullopt;
}

// Assistance classification. Green modules never taint a run; any other class
// used during an attempt latches that attempt as assisted for its whole lifetime.
enum class Classification : std::uint8_t {
    Green = 0,
    Yellow,
    Orange,
    Purple,
    Count
};

inline constexpr std::string_view classificationName(Classification c) {
    switch (c) {
        case Classification::Green: return "GREEN";
        case Classification::Yellow: return "YELLOW";
        case Classification::Orange: return "ORANGE";
        case Classification::Purple: return "PURPLE";
        case Classification::Count: break;
    }
    return "UNKNOWN";
}

inline constexpr std::string_view classificationDescription(Classification c) {
    switch (c) {
        case Classification::Green: return "Cosmetic and informational";
        case Classification::Yellow: return "Practice assistance";
        case Classification::Orange: return "Physics or input modification";
        case Classification::Purple: return "Replay and TAS";
        case Classification::Count: break;
    }
    return "";
}

inline std::optional<Classification> classificationFromString(std::string_view text) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(Classification::Count); ++i) {
        auto c = static_cast<Classification>(i);
        if (classificationName(c) == text) return c;
    }
    return std::nullopt;
}

inline constexpr bool requiresIsolation(Classification c) {
    return c != Classification::Green;
}

inline constexpr std::size_t classificationRank(Classification c) {
    return static_cast<std::size_t>(c);
}

enum class GameMode : std::uint8_t {
    Cube = 0,
    Ship,
    Ball,
    Ufo,
    Wave,
    Robot,
    Spider,
    Swing,
    PlatformerCube,
    PlatformerShip,
    PlatformerUfo,
    PlatformerRobot,
    PlatformerSpider,
    PlatformerSwing,
    Count
};

inline constexpr std::string_view gameModeName(GameMode mode) {
    switch (mode) {
        case GameMode::Cube: return "Cube";
        case GameMode::Ship: return "Ship";
        case GameMode::Ball: return "Ball";
        case GameMode::Ufo: return "UFO";
        case GameMode::Wave: return "Wave";
        case GameMode::Robot: return "Robot";
        case GameMode::Spider: return "Spider";
        case GameMode::Swing: return "Swing";
        case GameMode::PlatformerCube: return "Platformer Cube";
        case GameMode::PlatformerShip: return "Platformer Ship";
        case GameMode::PlatformerUfo: return "Platformer UFO";
        case GameMode::PlatformerRobot: return "Platformer Robot";
        case GameMode::PlatformerSpider: return "Platformer Spider";
        case GameMode::PlatformerSwing: return "Platformer Swing";
        case GameMode::Count: break;
    }
    return "Unknown";
}

inline constexpr bool isPlatformer(GameMode mode) {
    return static_cast<std::uint8_t>(mode) >= static_cast<std::uint8_t>(GameMode::PlatformerCube)
        && mode != GameMode::Count;
}

struct OperationResult {
    bool ok = true;
    std::string message;

    static OperationResult success(std::string text = {}) {
        return OperationResult{true, std::move(text)};
    }
    static OperationResult failure(std::string text) {
        return OperationResult{false, std::move(text)};
    }
    explicit operator bool() const { return ok; }
};

} // namespace pulse
