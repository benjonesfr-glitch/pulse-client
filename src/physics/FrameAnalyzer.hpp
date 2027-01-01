#pragma once

// Sampled timing-window analysis and creator balancing helpers.
//
// Everything here is sampled: results describe the ticks that were actually
// evaluated. `exhaustive` is always false and `confidence` is a coverage-based
// heuristic, never a mathematical proof that a timing window cannot be wider.

#include "core/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pulse {

// Upper bound applied to maxRadiusTicks so a hostile radius cannot spin forever.
inline constexpr int kAnalyzerMaxScanRadiusTicks = 1'000'000;
// Confidence cap even when both boundaries were terminated by observed failures.
inline constexpr double kAnalyzerMaxConfidence = 0.99;

struct TimingWindowResult {
    std::uint32_t earliestTick = 0;
    std::uint32_t latestTick = 0;
    int windowTicks = 0;
    double windowMs = 0.0;
    std::size_t samplesTested = 0;
    double confidence = 0.0;
    std::string conditions;
    bool contiguousWindow = false;
    // Always false. Sampling can never prove that no wider window exists.
    bool exhaustive = false;

    // Diagnostics (not exhaustive).
    std::uint32_t centerTick = 0;
    int maxRadiusTicks = 0;
    int leftValidTicks = 0;
    int rightValidTicks = 0;
    bool centerValid = false;
    bool leftBoundedByFailure = false;
    bool rightBoundedByFailure = false;
    bool leftBoundedByRadius = false;
    bool rightBoundedByRadius = false;
    bool radiusClamped = false;
    bool clippedByCap = false;
    bool invalidArguments = false;

    bool valid() const { return windowTicks > 0; }
};

struct TimingSample {
    std::uint32_t tick = 0;
    bool valid = false;
};

struct TimingHistogramBin {
    std::uint32_t startTick = 0;
    std::uint32_t endTick = 0;
    std::size_t samples = 0;
    std::size_t validSamples = 0;
    double validRatio = 0.0;
};

enum class TimingDifficulty : std::uint8_t { Unknown = 0, Tight, Moderate, Forgiving };

struct TimingSuggestion {
    int rank = 0;  // 0 = most precise (tightest) section
    std::string conditions;
    std::uint32_t earliestTick = 0;
    std::uint32_t latestTick = 0;
    int windowTicks = 0;
    double windowMs = 0.0;
    double confidence = 0.0;
    std::size_t samplesTested = 0;
    TimingDifficulty difficulty = TimingDifficulty::Unknown;
    std::string suggestion;
};

struct BalancingReport {
    std::vector<TimingSuggestion> suggestions;  // tightest window first
    std::size_t consideredSections = 0;
    std::size_t rejectedSections = 0;
    int tightestWindowTicks = 0;
    double tightestWindowMs = 0.0;
    std::string summary;
};

class FrameAnalyzer {
public:
    using Evaluator = std::function<bool(std::uint32_t tick)>;
    using HoldEvaluator = std::function<bool(std::uint32_t startTick, int holdTicks)>;

    // Scans outward from centerTick to find the maximal contiguous valid window
    // within [centerTick - maxRadiusTicks, centerTick + maxRadiusTicks].
    //
    // - centerTick is always evaluated first. sampleCap == 0 means "no explicit
    //   cap" (still bounded by maxRadiusTicks and kAnalyzerMaxScanRadiusTicks).
    // - A positive sampleCap is a hard ceiling on evaluator calls.
    // - Stops expanding a side at its first invalid tick.
    // - confidence is derived from tested coverage and whether boundaries were
    //   confirmed by a failure (vs. hitting the radius or the sample cap).
    // - exhaustive is always false.
    TimingWindowResult analyzeWindow(std::uint32_t centerTick, int maxRadiusTicks, const Evaluator& evaluator,
                                     const std::string& conditions = {}, std::size_t sampleCap = 0) const;

    // Same scan, but each candidate tick is a hold start: the evaluator receives
    // (startTick, holdTicks) and the reported window describes valid start ticks.
    TimingWindowResult analyzeHoldWindow(std::uint32_t centerTick, int holdTicks, int maxRadiusTicks,
                                         const HoldEvaluator& evaluator, const std::string& conditions = {},
                                         std::size_t sampleCap = 0) const;

    static TimingWindowResult invalidResult(std::uint32_t centerTick, int maxRadiusTicks,
                                            const std::string& conditions);
};

// Evaluates count ticks starting at startTick, capped at sampleCap (0 = no cap,
// still bounded by kAnalyzerMaxScanRadiusTicks * 2 + 1). Invalid args -> empty.
std::vector<TimingSample> sampleTiming(const FrameAnalyzer::Evaluator& evaluator, std::uint32_t startTick,
                                       int count, std::size_t sampleCap = 0);

// Groups samples into at most binCount contiguous tick-range bins (binCount is
// clamped to [1, 1024]). Empty samples or binCount == 0 -> empty.
std::vector<TimingHistogramBin> timingHistogram(const std::vector<TimingSample>& samples, std::size_t binCount = 24);

// Given timing windows (e.g. from several sections), produces structured
// suggestions ordered most precise (smallest window) first. Invalid windows
// (windowTicks <= 0) are counted in rejectedSections and skipped.
BalancingReport recommendBalancing(const std::vector<TimingWindowResult>& results);

} // namespace pulse
