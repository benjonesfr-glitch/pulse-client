#include "analytics/Recommendations.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <utility>

namespace pulse::analytics {

namespace {

std::string formatNumber(double value, int precision = 1) {
    if (!std::isfinite(value)) value = 0.0;
    if (value == 0.0) value = 0.0;
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, precision);
    if (result.ec != std::errc{}) return "0";
    return std::string(buffer, result.ptr);
}

std::string formatSpeed(double speed) {
    if (!std::isfinite(speed) || speed <= 0.0) speed = 1.0;
    char buffer[32];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), speed);
    if (result.ec != std::errc{}) return "1x";
    return std::string(buffer, result.ptr) + "x";
}

std::string percentText(double ratio) {
    return formatNumber(ratio * 100.0, 1) + "%";
}

double reliability(std::size_t sampleSize, std::size_t floor) {
    const std::size_t effectiveFloor = std::max<std::size_t>(1, floor);
    return clamp01(std::min(1.0, static_cast<double>(sampleSize) / (2.0 * static_cast<double>(effectiveFloor))));
}

RecommendationPriority priorityFor(double score) {
    if (score >= 0.66) return RecommendationPriority::High;
    if (score >= 0.40) return RecommendationPriority::Medium;
    return RecommendationPriority::Low;
}

Recommendation makeRecommendation(std::string id, std::string title, std::string reason,
                                  std::vector<std::string> evidence, double strength, std::size_t sampleSize,
                                  std::size_t sampleFloor, TrainingMode mode, SuggestedModule module,
                                  std::string action) {
    Recommendation rec;
    rec.id = std::move(id);
    rec.title = std::move(title);
    rec.reason = std::move(reason);
    rec.evidence = std::move(evidence);
    rec.sampleSize = sampleSize;
    const double effect = clamp01(strength);
    const double sampleReliability = reliability(sampleSize, sampleFloor);
    rec.confidence = clamp01(sampleReliability * (0.5 + 0.5 * effect));
    rec.score = clamp01(0.6 * effect + 0.4 * rec.confidence);
    rec.priority = priorityFor(rec.score);
    rec.mode = mode;
    rec.suggestedModule = module;
    rec.suggestedAction = std::move(action);
    return rec;
}

RecommendationConfig sanitize(RecommendationConfig config) {
    config.minAttempts = std::max<std::size_t>(1, config.minAttempts);
    config.minTimingSamples = std::max<std::size_t>(1, config.minTimingSamples);
    config.minGamemodeAttempts = std::max<std::size_t>(1, config.minGamemodeAttempts);
    config.minSequenceHalfAttempts = std::max<std::size_t>(1, config.minSequenceHalfAttempts);
    config.minDeathBucketShare = clamp01(config.minDeathBucketShare);
    if (!std::isfinite(config.minGamemodeGapPercent) || config.minGamemodeGapPercent < 0.0) config.minGamemodeGapPercent = 0.0;
    config.timingBiasRatio = clamp01(config.timingBiasRatio);
    config.minConsistencyScore = clamp01(config.minConsistencyScore);
    if (!std::isfinite(config.minLateSessionDeclinePercent) || config.minLateSessionDeclinePercent < 0.0) {
        config.minLateSessionDeclinePercent = 0.0;
    }
    if (!std::isfinite(config.consistencyChallengeSpeed) || config.consistencyChallengeSpeed <= 0.0 ||
        config.consistencyChallengeSpeed > 1.0) {
        config.consistencyChallengeSpeed = 0.5;
    }
    return config;
}

} // namespace

RecommendationEngine::RecommendationEngine(RecommendationConfig config) : m_config(sanitize(config)) {}

std::vector<Recommendation> RecommendationEngine::generate(const Summary& summary) const {
    const RecommendationConfig& cfg = m_config;
    std::vector<Recommendation> recommendations;

    // 1. Death-bucket concentration.
    const DeathDistribution& deaths = summary.deathsByBucket;
    if (deaths.totalDeaths >= cfg.minAttempts && deaths.topBucket < kDeathBucketCount) {
        const double share = deaths.topShare;
        if (share >= cfg.minDeathBucketShare && share > 0.0) {
            const std::size_t bucket = deaths.topBucket;
            const std::string label = deathBucketLabel(bucket);
            const double lower = deathBucketLowerPercent(bucket);
            const double upper = deathBucketUpperPercent(bucket);
            const std::uint32_t bucketDeaths = deaths.counts[bucket];

            std::vector<std::string> evidence;
            evidence.push_back("deaths analysed: " + std::to_string(deaths.totalDeaths) + " of " +
                               std::to_string(summary.totalAttempts) + " attempts");
            evidence.push_back("busiest death bucket: " + label + " with " + std::to_string(bucketDeaths) +
                               " deaths (" + percentText(share) + " of deaths)");
            evidence.push_back("best percent so far: " + formatNumber(summary.bestPercent, 1) + "%");

            const std::string action = "Run 10 section-practice attempts covering " + label +
                                       " (enter at " + formatNumber(lower, 0) + "%) and isolate the first obstacle after " +
                                       formatNumber(lower, 0) + "%.";
            recommendations.push_back(makeRecommendation(
                "death-bucket", "Drill the " + label + " death zone",
                "Most failed attempts end between " + formatNumber(lower, 0) + "% and " + formatNumber(upper, 0) + "%.",
                std::move(evidence), share, deaths.totalDeaths, cfg.minAttempts, TrainingMode::Practice,
                SuggestedModule::Practice, action));
        }
    }

    // 2. Weakest gamemode among those with enough attempts.
    const GamemodeStats* weakest = nullptr;
    const GamemodeStats* strongest = nullptr;
    std::size_t qualifying = 0;
    for (const auto& mode : summary.gamemodes) {
        if (mode.attempts < cfg.minGamemodeAttempts) continue;
        ++qualifying;
        if (!weakest || mode.averagePercent < weakest->averagePercent ||
            (mode.averagePercent == weakest->averagePercent && mode.completionRate < weakest->completionRate)) {
            weakest = &mode;
        }
        if (!strongest || mode.averagePercent > strongest->averagePercent ||
            (mode.averagePercent == strongest->averagePercent && mode.completionRate > strongest->completionRate)) {
            strongest = &mode;
        }
    }
    if (weakest && strongest && qualifying >= 2 && weakest != strongest) {
        const double gap = strongest->averagePercent - weakest->averagePercent;
        if (gap >= cfg.minGamemodeGapPercent && gap > 0.0) {
            const std::string weakName(gameModeName(weakest->gamemode));
            const std::string strongName(gameModeName(strongest->gamemode));
            std::vector<std::string> evidence;
            evidence.push_back("weakest gamemode: " + weakName + " averages " +
                               formatNumber(weakest->averagePercent, 1) + "% over " +
                               std::to_string(weakest->attempts) + " attempts (" +
                               percentText(weakest->completionRate) + " completion)");
            evidence.push_back("strongest gamemode: " + strongName + " averages " +
                               formatNumber(strongest->averagePercent, 1) + "% over " +
                               std::to_string(strongest->attempts) + " attempts (" +
                               percentText(strongest->completionRate) + " completion)");
            evidence.push_back("average reach gap: " + formatNumber(gap, 1) + " percentage points");
            recommendations.push_back(makeRecommendation(
                "weakest-gamemode", "Strengthen " + weakName + " runs",
                "Average reach in " + weakName + " is " + formatNumber(gap, 1) + " points below " + strongName + ".",
                std::move(evidence), clamp01(gap / 40.0), weakest->attempts, cfg.minGamemodeAttempts,
                TrainingMode::Practice, SuggestedModule::Practice,
                "Spend one focused block on " + weakName + " levels (at least 5 attempts each) before returning to " +
                    strongName + "."));
        }
    }

    // 3-5. Timing rules.
    const TimingStats& timing = summary.timing;
    if (timing.sampleCount >= cfg.minTimingSamples) {
        const std::string sampleText = std::to_string(timing.sampleCount);
        const std::string offsetSummary = "mean offset: " + formatNumber(timing.meanOffsetMs, 1) +
                                          " ms; mean absolute offset: " + formatNumber(timing.meanAbsoluteOffsetMs, 1) + " ms";

        if (timing.earlyRatio >= cfg.timingBiasRatio && timing.earlyRatio > 0.0) {
            std::vector<std::string> evidence;
            evidence.push_back("early inputs (below -" + formatNumber(kTimingOnTimeToleranceMs, 0) + " ms): " +
                               std::to_string(timing.earlyCount) + " of " + sampleText + " (" +
                               percentText(timing.earlyRatio) + ")");
            evidence.push_back("late inputs: " + std::to_string(timing.lateCount) + " (" +
                               percentText(timing.lateRatio) + "), on time: " + std::to_string(timing.onTimeCount) + " (" +
                               percentText(timing.onTimeRatio) + ")");
            evidence.push_back(offsetSummary);
            recommendations.push_back(makeRecommendation(
                "timing-bias-early", "Shift inputs later (early bias)",
                percentText(timing.earlyRatio) + " of timed inputs land more than " +
                    formatNumber(kTimingOnTimeToleranceMs, 0) + " ms early.",
                std::move(evidence), timing.earlyRatio, timing.sampleCount, cfg.minTimingSamples,
                TrainingMode::InputTiming, SuggestedModule::ClickSounds,
                "Repeat the trouble section with click-sound feedback and aim for the centre of the target window."));
        }

        if (timing.lateRatio >= cfg.timingBiasRatio && timing.lateRatio > 0.0) {
            std::vector<std::string> evidence;
            evidence.push_back("late inputs (above +" + formatNumber(kTimingOnTimeToleranceMs, 0) + " ms): " +
                               std::to_string(timing.lateCount) + " of " + sampleText + " (" +
                               percentText(timing.lateRatio) + ")");
            evidence.push_back("early inputs: " + std::to_string(timing.earlyCount) + " (" +
                               percentText(timing.earlyRatio) + "), on time: " + std::to_string(timing.onTimeCount) + " (" +
                               percentText(timing.onTimeRatio) + ")");
            evidence.push_back(offsetSummary);
            recommendations.push_back(makeRecommendation(
                "timing-bias-late", "Shift inputs earlier (late bias)",
                percentText(timing.lateRatio) + " of timed inputs land more than " +
                    formatNumber(kTimingOnTimeToleranceMs, 0) + " ms late.",
                std::move(evidence), timing.lateRatio, timing.sampleCount, cfg.minTimingSamples,
                TrainingMode::ReplayReview, SuggestedModule::Replay,
                "Watch replays of the section and note where each press or release arrives after the target."));
        }

        if (timing.consistencyScore < cfg.minConsistencyScore) {
            const double strength = clamp01(1.0 - timing.consistencyScore);
            const std::string speed = formatSpeed(cfg.consistencyChallengeSpeed);
            std::vector<std::string> evidence;
            evidence.push_back("timing standard deviation: " + formatNumber(timing.stddevMs, 1) +
                               " ms (consistency scale " + formatNumber(kTimingConsistencyScaleMs, 0) + " ms)");
            evidence.push_back("consistency score: " + formatNumber(timing.consistencyScore, 2) +
                               " over " + sampleText + " timing samples");
            evidence.push_back("mean absolute offset: " + formatNumber(timing.meanAbsoluteOffsetMs, 1) + " ms");
            evidence.push_back("suggested practice speed: " + speed);
            recommendations.push_back(makeRecommendation(
                "consistency-challenge", "Consistency challenge at reduced speed",
                "Timing spread is high: a " + formatNumber(timing.stddevMs, 1) +
                    " ms standard deviation gives a consistency score of " +
                    formatNumber(timing.consistencyScore, 2) + ".",
                std::move(evidence), strength, timing.sampleCount, cfg.minTimingSamples, TrainingMode::SpeedControl,
                SuggestedModule::Practice,
                "Play at " + speed + " practice speed until three consecutive clean runs, then raise the speed one step."));
        }
    }

    // 6. Late-session decline: older half vs newer half of chronological attempts.
    const std::vector<double>& sequence = summary.percentSequence;
    if (sequence.size() >= 2 * cfg.minSequenceHalfAttempts) {
        const std::size_t half = sequence.size() / 2;
        double previousSum = 0.0;
        double recentSum = 0.0;
        for (std::size_t i = 0; i < half; ++i) previousSum += sequence[i];
        for (std::size_t i = half; i < sequence.size(); ++i) recentSum += sequence[i];
        const double previousAverage = previousSum / static_cast<double>(half);
        const double recentAverage = recentSum / static_cast<double>(sequence.size() - half);
        const double decline = previousAverage - recentAverage;
        if (decline >= cfg.minLateSessionDeclinePercent && decline > 0.0) {
            std::vector<std::string> evidence;
            evidence.push_back("older half: " + formatNumber(previousAverage, 1) + "% average over " +
                               std::to_string(half) + " attempts");
            evidence.push_back("newer half: " + formatNumber(recentAverage, 1) + "% average over " +
                               std::to_string(sequence.size() - half) + " attempts");
            evidence.push_back("decline: " + formatNumber(decline, 1) + " percentage points (threshold " +
                               formatNumber(cfg.minLateSessionDeclinePercent, 1) + ")");
            recommendations.push_back(makeRecommendation(
                "late-session-decline", "Schedule breaks between attempt blocks",
                "Average reach drops " + formatNumber(decline, 1) + " points in the later half of the session.",
                std::move(evidence), clamp01(decline / 25.0), sequence.size(), cfg.minSequenceHalfAttempts,
                TrainingMode::SessionPlanning, SuggestedModule::Session,
                "Cap practice blocks at " + std::to_string(half) +
                    " attempts with a short break, then restart the block fresh."));
        }
    }

    std::sort(recommendations.begin(), recommendations.end(), [](const Recommendation& a, const Recommendation& b) {
        if (a.score != b.score) return a.score > b.score;
        if (a.confidence != b.confidence) return a.confidence > b.confidence;
        return a.id < b.id;
    });
    if (recommendations.size() > cfg.maxRecommendations) recommendations.resize(cfg.maxRecommendations);
    return recommendations;
}

std::vector<Recommendation> RecommendationEngine::generate(const StatsTracker& tracker, const StatsFilter& filter) const {
    return generate(tracker.summarize(filter));
}

} // namespace pulse::analytics
