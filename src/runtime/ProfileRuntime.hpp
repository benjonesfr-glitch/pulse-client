#pragma once

#include "core/Types.hpp"

#include <string>
#include <string_view>

class PlayLayer;

namespace pulse::runtime {

// Runtime glue for ProfileManager: applies built-in/custom profiles to the live
// ModuleManager (which fires change callbacks so hooks react immediately), keeps
// the selected profile id persisted in config, and applies per-level profile
// mappings when a PlayLayer enters a mapped level.
class ProfileRuntime {
public:
    static ProfileRuntime& get();

    // Idempotent. Ensures built-ins exist without clobbering loaded custom data.
    void initialize();

    // Applies a profile and calls PulseClient::save() so module flags, settings
    // and the active profile id persist across launches.
    OperationResult applyProfile(std::string_view id, bool persist = true);

    // Cycles through profiles in display order (positive = next, negative = prev).
    bool cycleProfile(int direction = 1, bool persist = true);

    // Per-level profile mapping (PULSE Memory persistence).
    bool setLevelProfile(std::string_view levelKey, std::string_view profileId, bool persist = true);
    bool clearLevelProfile(std::string_view levelKey, bool persist = true);
    OperationResult applyForLevel(std::string_view levelKey, bool persist = true);

    // Hook entry point: called after PlayLayer::init succeeds.
    void onLevelEntered(PlayLayer* layer);

    const std::string& activeProfile() const;
    std::string activeProfileName() const;

private:
    ProfileRuntime() = default;

    bool m_initialized = false;
};

} // namespace pulse::runtime
