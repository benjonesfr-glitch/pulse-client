#include "core/Session.hpp"

#include <algorithm>

namespace pulse {

void SessionIntegrity::beginAttempt(std::string_view levelKey, std::string_view levelName,
                                    const std::vector<std::pair<std::string, Classification>>& activeModules,
                                    std::int64_t simulationTick) {
    if (m_active.active) {
        // A new attempt implicitly abandons the previous unfinished one. It is
        // recorded conservatively as an assisted incomplete attempt if it was tainted.
        if (m_active.assisted) {
            endAttempt(false, 0.0);
        } else {
            m_active = ActiveAttempt{};
        }
    }
    m_active = ActiveAttempt{};
    m_active.active = true;
    m_active.id = m_nextId++;
    m_active.levelKey = std::string(levelKey);
    m_active.levelName = std::string(levelName);
    for (const auto& [moduleId, classification] : activeModules) {
        if (requiresIsolation(classification)) {
            markAssistance(classification, moduleId, simulationTick);
        }
    }
}

bool SessionIntegrity::markAssistance(Classification classification, std::string_view moduleId, std::int64_t simulationTick) {
    if (!requiresIsolation(classification)) return false;

    bool newlyLatched = false;
    if (m_active.active && !m_active.assisted) {
        m_active.assisted = true;
        newlyLatched = true;
    }
    m_sessionAssisted = true;

    if (m_active.active) {
        if (classificationRank(classification) > classificationRank(m_active.highest)) {
            m_active.highest = classification;
        }
        auto uses = std::find_if(m_active.uses.begin(), m_active.uses.end(), [&](const auto& use) {
            return use.moduleId == moduleId && use.classification == classification;
        });
        if (uses == m_active.uses.end()) {
            m_active.uses.push_back(AssistanceUse{std::string(moduleId), classification, simulationTick});
            newlyLatched = true;
        }
    }
    return newlyLatched;
}

SessionKind SessionIntegrity::classify(const SessionRecord& record) {
    if (record.highestClassification == Classification::Green) return SessionKind::Unassisted;
    // Purple marks TAS/replay input manipulation; Orange marks direct physics
    // or input modification. Yellow-only attempts are practice assistance.
    if (record.highestClassification == Classification::Purple) return SessionKind::AssistedReplay;
    if (record.highestClassification == Classification::Orange) return SessionKind::AssistedReplay;
    return SessionKind::AssistedPractice;
}

SessionRecord SessionIntegrity::endAttempt(bool completed, double percent) {
    SessionRecord record;
    if (!m_active.active) return record;
    record.id = m_active.id;
    record.levelKey = m_active.levelKey;
    record.levelName = m_active.levelName;
    record.completed = completed;
    record.bestPercent = std::clamp(percent, 0.0, 100.0);
    record.highestClassification = m_active.highest;
    record.uses = m_active.uses;
    record.progressAllowed = !m_active.assisted && completed;
    record.kind = classify(record);
    m_active = ActiveAttempt{};
    m_history.push_back(record);
    if (m_history.size() > kMaxHistory) {
        m_history.erase(m_history.begin(), m_history.begin() + static_cast<std::ptrdiff_t>(m_history.size() - kMaxHistory));
    }
    return record;
}

void SessionIntegrity::cancelAttempt() {
    m_active = ActiveAttempt{};
}

void SessionIntegrity::clearHistory() {
    m_history.clear();
}

std::size_t SessionIntegrity::unassistedCount() const {
    return static_cast<std::size_t>(std::count_if(m_history.begin(), m_history.end(), [](const auto& record) {
        return record.kind == SessionKind::Unassisted;
    }));
}

std::size_t SessionIntegrity::assistedCount() const {
    return m_history.size() - unassistedCount();
}

} // namespace pulse
