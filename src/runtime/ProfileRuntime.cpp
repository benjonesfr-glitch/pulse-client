#include "runtime/ProfileRuntime.hpp"

#include "runtime/RuntimeSupport.hpp"

#include <Geode/loader/Mod.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <cstdint>
#include <cstdio>
#include <string>

using namespace geode::prelude;

namespace pulse::runtime {

namespace {

std::uint64_t fnv1a(std::string_view data) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : data) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::string levelKeyFor(PlayLayer* layer) {
    if (!layer || !layer->m_level) return {};
    const int levelId = static_cast<int>(layer->m_level->m_levelID.value());
    if (levelId > 0) return "level:" + std::to_string(levelId);
    char buffer[32];
    const std::uint64_t hash = fnv1a(layer->m_level->m_levelString);
    std::snprintf(buffer, sizeof(buffer), "%016llx", static_cast<unsigned long long>(hash));
    return "local:" + std::string(layer->m_level->m_levelName) + ":" + buffer;
}

} // namespace

ProfileRuntime& ProfileRuntime::get() {
    static ProfileRuntime instance;
    return instance;
}

void ProfileRuntime::initialize() {
    if (m_initialized) return;
    m_initialized = true;
    auto& profiles = PulseClient::get().profiles();
    if (profiles.profiles().empty()) profiles.initializeBuiltins();
}

OperationResult ProfileRuntime::applyProfile(std::string_view id, bool persist) {
    initialize();
    auto& client = PulseClient::get();
    const Profile* profile = client.profiles().find(id);
    if (!profile) return OperationResult::failure("Unknown profile: " + std::string(id));
    if (!client.profiles().activate(id, client.modules())) {
        return OperationResult::failure("Profile could not be applied: " + std::string(id));
    }
    status("Profile: " + profile->name);
    if (persist) client.save();
    return OperationResult::success("Profile applied: " + std::string(id));
}

bool ProfileRuntime::cycleProfile(int direction, bool persist) {
    initialize();
    auto& client = PulseClient::get();
    const auto& list = client.profiles().profiles();
    if (list.empty() || direction == 0) return false;
    const std::string& active = client.profiles().activeProfile();
    int index = -1;
    for (int i = 0; i < static_cast<int>(list.size()); ++i) {
        if (list[static_cast<std::size_t>(i)].id == active) {
            index = i;
            break;
        }
    }
    const int count = static_cast<int>(list.size());
    index = ((index + direction) % count + count) % count;
    return applyProfile(list[static_cast<std::size_t>(index)].id, persist).ok;
}

bool ProfileRuntime::setLevelProfile(std::string_view levelKey, std::string_view profileId, bool persist) {
    initialize();
    auto& client = PulseClient::get();
    if (!client.profiles().setLevelProfile(levelKey, profileId)) return false;
    if (persist) client.save();
    return true;
}

bool ProfileRuntime::clearLevelProfile(std::string_view levelKey, bool persist) {
    initialize();
    auto& client = PulseClient::get();
    if (!client.profiles().clearLevelProfile(levelKey)) return false;
    if (persist) client.save();
    return true;
}

OperationResult ProfileRuntime::applyForLevel(std::string_view levelKey, bool persist) {
    initialize();
    if (levelKey.empty()) return OperationResult::success();
    auto& profiles = PulseClient::get().profiles();
    auto mapped = profiles.levelProfile(levelKey);
    if (!mapped) return OperationResult::success();
    return applyProfile(*mapped, persist);
}

void ProfileRuntime::onLevelEntered(PlayLayer* layer) {
    initialize();
    const std::string key = levelKeyFor(layer);
    if (key.empty()) return;
    auto& profiles = PulseClient::get().profiles();
    auto mapped = profiles.levelProfile(key);
    if (!mapped) return;
    auto result = applyProfile(*mapped, true);
    if (!result.ok) log::warn("PULSE per-level profile failed for {}: {}", key, result.message);
}

const std::string& ProfileRuntime::activeProfile() const {
    return PulseClient::get().profiles().activeProfile();
}

std::string ProfileRuntime::activeProfileName() const {
    const auto& profiles = PulseClient::get().profiles();
    const Profile* profile = profiles.find(profiles.activeProfile());
    return profile ? profile->name : std::string();
}

} // namespace pulse::runtime

class $modify(PulseProfilePlayLayer, PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        pulse::runtime::ProfileRuntime::get().onLevelEntered(this);
        return true;
    }
};

$on_mod(Loaded) {
    pulse::runtime::ProfileRuntime::get().initialize();
}
