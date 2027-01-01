#pragma once

#include "analytics/Statistics.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pulse::analytics {

// Transparent, rule-based training recommendations. Every number in a
// recommendation is derived from the Summary passed in; there is no network
// call, no model and no hidden state. Identical input yields identical output.

enum class SuggestedModule : std::uint8_t {
    None = 0,
    Practice,
    Replay,
    Input,
    ClickSounds,
    Physics,
    Statistics,
    Session,
};

inline constexpr std::string_view suggestedModuleName(SuggestedModule module) {
    switch (module) {
        case SuggestedModule::None: return "none";
        case SuggestedModule::Practice: return "practice";
        case SuggestedModule::Replay: return "replay";
        case SuggestedModule::Input: return "input";
        case SuggestedModule::ClickSounds: return "click-sounds";
        case SuggestedModule::Physics: return "physics";
        case SuggestedModule::Statistics: return "statistics";
        case SuggestedModule::Session: return "session";
    }
    return "none";
}

enum class TrainingMode : std::uint8_t {
    Practice = 0,
    ReplayReview,
    InputTiming,
    SpeedControl,
    SessionPlanning,
};

inline constexpr std::string_view trainingModeName(TrainingMode mode) {
    switch (mode) {
        case TrainingMode::Practice: return "practice";
        case TrainingMode::ReplayReview: return "replay-review";
        case TrainingMode::InputTiming: return "input-timing";
        case TrainingMode::SpeedControl: return "speed-control";
        case TrainingMode::SessionPlanning: return "session-planning";
    }
    return "practice";
}

enum class RecommendationPriority : std::uint8_t {
    Low = 0,
    Medium,
    High,
};

inline constexpr std::string_view priorityName(RecommendationPriority priority) {
    switch (priority) {
        case RecommendationPriority::Low: return "low";
        case RecommendationPriority::Medium: return "medium";
        case RecommendationPriority::High: return "high";
    }
    return "low";
}

struct Recommendation {
    std::string id;                      // stable machine id, e.g. "death-bucket"
    std::string title;
    std::string reason;
    std::vector<std::string> evidence;   // human-readable lines carrying the numbers
    double confidence = 0.0;             // [0, 1], grows with sample size and effect size
    double score = 0.0;                  // [0, 1] priority score, higher = more important
    TrainingMode mode = TrainingMode::Practice;
    SuggestedModule suggestedModule = SuggestedModule::Practice;
    RecommendationPriority priority = RecommendationPriority::Low;
    std::size_t sampleSize = 0;          // evidence count backing this rule
    std::string suggestedAction;         // concrete next training step
};

// Thresholds and sample floors. Every rule stays silent below its floor.
struct RecommendationConfig {
    std::size_t minAttempts = 5;             // death-bucket rule floor (deaths)
    std::size_t minTimingSamples = 10;       // timing bias and consistency floor
    std::size_t minGamemodeAttempts = 3;     // per-gamemode floor
    std::size_t minSequenceHalfAttempts = 2; // attempts required in each session half
    double minDeathBucketShare = 0.25;       // top bucket must hold >= 25% of deaths
    double minGamemodeGapPercent = 10.0;     // weakest-vs-strongest average percent gap
    double timingBiasRatio = 0.60;           // early or late share needed to flag bias
    double minConsistencyScore = 0.60;       // below this triggers consistency challenge
    double minLateSessionDeclinePercent = 8.0; // second-half average drop in percentage points
    double consistencyChallengeSpeed = 0.5;  // suggested practice speed for the challenge
    std::size_t maxRecommendations = 8;
};

// Formulas (all clamped to [0, 1]):
//   reliability(n, floor) = min(1, n / (2 * floor))   for n >= floor
//   confidence            = reliability * (0.5 + 0.5 * strength)
//   score                 = 0.6 * strength + 0.4 * confidence
//   priority              = High if score >= 0.66, Medium if score >= 0.40, else Low
// Ordering: score descending, then confidence descending, then id ascending.
class RecommendationEngine {
public:
    explicit RecommendationEngine(RecommendationConfig config = {});

    const RecommendationConfig& config() const { return m_config; }

    // Rules, in evaluation order:
    //  1. death-bucket          deaths >= minAttempts and top death bucket share >= minDeathBucketShare
    //  2. weakest-gamemode      >= 2 gamemodes with minGamemodeAttempts; avg gap >= minGamemodeGapPercent
    //  3. timing-bias-early     timing samples >= minTimingSamples; earlyRatio >= timingBiasRatio
    //  4. timing-bias-late      timing samples >= minTimingSamples; lateRatio >= timingBiasRatio
    //  5. consistency-challenge timing samples >= minTimingSamples; consistencyScore < minConsistencyScore
    //  6. late-session-decline  both halves >= minSequenceHalfAttempts; avg drop >= minLateSessionDeclinePercent
    std::vector<Recommendation> generate(const Summary& summary) const;

    // Convenience: summarizes the tracker under the filter (bucket included).
    std::vector<Recommendation> generate(const StatsTracker& tracker, const StatsFilter& filter) const;

private:
    RecommendationConfig m_config;
};

} // namespace pulse::analytics
