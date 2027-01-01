#pragma once

#include "core/Types.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pulse {

enum class SessionKind : std::uint8_t { Unassisted, AssistedPractice, AssistedReplay };

inline constexpr std::string_view sessionKindName(SessionKind kind) {
    switch (kind) {
        case SessionKind::Unassisted: return "unassisted";
        case SessionKind::AssistedPractice: return "assisted-practice";
        case SessionKind::AssistedReplay: return "assisted-replay";
    }
    return "unknown";
}

struct AssistanceUse {
    std::string moduleId;
    Classification classification = Classification::Green;
    std::int64_t simulationTick = 0;
};

struct SessionRecord {
    std::uint64_t id = 0;
    std::string levelKey;
    std::string levelName;
    bool completed = false;
    double bestPercent = 0.0;
    SessionKind kind = SessionKind::Unassisted;
    Classification highestClassification = Classification::Green;
    bool progressAllowed = false;
    std::vector<AssistanceUse> uses;

    bool assisted() const { return highestClassification != Classification::Green; }
};

struct ActiveAttempt {
    bool active = false;
    std::uint64_t id = 0;
    std::string levelKey;
    std::string levelName;
    bool assisted = false;
    Classification highest = Classification::Green;
    std::vector<AssistanceUse> uses;
};

// Central integrity latch. Any non-green module active at attempt start, or used
// during the attempt, latches that attempt as assisted. Ending or disabling the
// module does not clear the latch; the attempt remains marked until it ends.
class SessionIntegrity {
public:
    void beginAttempt(std::string_view levelKey, std::string_view levelName,
                      const std::vector<std::pair<std::string, Classification>>& activeModules,
                      std::int64_t simulationTick = 0);
    bool markAssistance(Classification classification, std::string_view moduleId, std::int64_t simulationTick);
    SessionRecord endAttempt(bool completed, double percent);
    void cancelAttempt();

    bool attemptActive() const { return m_active.active; }
    bool attemptAssisted() const { return m_active.assisted; }
    const ActiveAttempt& activeAttempt() const { return m_active; }
    bool progressAllowed() const { return m_active.active && !m_active.assisted; }

    // Session-wide latch: once ANY non-green module has been used at any point
    // in this game session, the session summary is no longer a clean session.
    bool sessionTouchedByAssistance() const { return m_sessionAssisted; }

    static SessionKind classify(const SessionRecord& record);
    static std::string statisticsBucket(SessionRecord const& record) {
        return std::string(sessionKindName(record.kind));
    }

    const std::vector<SessionRecord>& history() const { return m_history; }
    void clearHistory();
    std::size_t unassistedCount() const;
    std::size_t assistedCount() const;

private:
    ActiveAttempt m_active;
    std::vector<SessionRecord> m_history;
    std::uint64_t m_nextId = 1;
    bool m_sessionAssisted = false;
    static constexpr std::size_t kMaxHistory = 2000;
};

} // namespace pulse
