#include "physics/FrameAnalyzer.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

namespace pulse {

namespace {

TimingWindowResult scanWindow(std::uint32_t centerTick, int radiusRaw,
                              const std::function<bool(std::uint32_t)>& eval,
                              std::string conditions, std::size_t sampleCap) {
    TimingWindowResult result;
    result.centerTick = centerTick;
    result.earliestTick = centerTick;
    result.latestTick = centerTick;
    result.conditions = std::move(conditions);
    result.maxRadiusTicks = radiusRaw;
    result.exhaustive = false;

    const int radius = std::min(radiusRaw, kAnalyzerMaxScanRadiusTicks);
    result.radiusClamped = radiusRaw > kAnalyzerMaxScanRadiusTicks;

    std::size_t tested = 0;
    const bool unlimited = (sampleCap == 0);
    const auto budgetLeft = [&]() { return unlimited || tested < sampleCap; };
    const auto invoke = [&](std::uint32_t tick) {
        ++tested;
        return static_cast<bool>(eval(tick));
    };

    if (!budgetLeft()) {
        result.clippedByCap = true;
        return result;
    }

    if (!invoke(centerTick)) {
        result.samplesTested = tested;
        result.centerValid = false;
        result.contiguousWindow = false;
        result.windowTicks = 0;
        result.windowMs = 0.0;
        result.confidence = 0.0;
        return result;
    }
    result.centerValid = true;

    const std::int64_t leftReach64 = std::min<std::int64_t>(radius, static_cast<std::int64_t>(centerTick));
    const std::int64_t rightSpace = static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max() - centerTick);
    const std::int64_t rightReach64 = std::min<std::int64_t>(radius, rightSpace);
    const int leftReach = static_cast<int>(leftReach64);
    const int rightReach = static_cast<int>(rightReach64);

    int leftValid = 0;
    int rightValid = 0;
    bool leftStopped = false;
    bool rightStopped = false;
    bool leftFailure = false;
    bool rightFailure = false;

    for (int offset = 1; offset <= radius && !(leftStopped && rightStopped); ++offset) {
        if (!leftStopped && offset <= leftReach) {
            if (!budgetLeft()) break;
            const std::uint32_t tick = centerTick - static_cast<std::uint32_t>(offset);
            if (invoke(tick)) {
                ++leftValid;
            } else {
                leftStopped = true;
                leftFailure = true;
            }
        }
        if (!rightStopped && offset <= rightReach) {
            if (!budgetLeft()) break;
            const std::uint32_t tick = centerTick + static_cast<std::uint32_t>(offset);
            if (invoke(tick)) {
                ++rightValid;
            } else {
                rightStopped = true;
                rightFailure = true;
            }
        }
    }

    const bool pendingLeft = !leftStopped && leftValid < leftReach;
    const bool pendingRight = !rightStopped && rightValid < rightReach;
    result.clippedByCap = (pendingLeft || pendingRight) && !budgetLeft();

    const bool leftDomainEdge = static_cast<std::int64_t>(centerTick) < static_cast<std::int64_t>(radius);
    const bool rightDomainEdge = rightSpace < static_cast<std::int64_t>(radius);
    const bool leftRadiusBound = !leftStopped && radius > 0 && leftReach == radius && leftValid == leftReach;
    const bool rightRadiusBound = !rightStopped && radius > 0 && rightReach == radius && rightValid == rightReach;

    result.leftValidTicks = leftValid;
    result.rightValidTicks = rightValid;
    result.earliestTick = centerTick - static_cast<std::uint32_t>(leftValid);
    result.latestTick = centerTick + static_cast<std::uint32_t>(rightValid);
    result.windowTicks = leftValid + rightValid + 1;
    result.windowMs = ticksToMs(result.windowTicks);
    result.samplesTested = tested;
    result.contiguousWindow = true;
    result.leftBoundedByFailure = leftFailure;
    result.rightBoundedByFailure = rightFailure;
    result.leftBoundedByRadius = leftRadiusBound;
    result.rightBoundedByRadius = rightRadiusBound;
    result.invalidArguments = false;

    // Coverage: how many of the evaluations needed to establish the result were
    // actually performed. A side terminated by a failure needs its one failing
    // probe; an untested side needs its full reachable span.
    const std::size_t leftNeeded = leftFailure ? static_cast<std::size_t>(leftValid + 1)
                                               : static_cast<std::size_t>(leftReach);
    const std::size_t rightNeeded = rightFailure ? static_cast<std::size_t>(rightValid + 1)
                                                 : static_cast<std::size_t>(rightReach);
    const std::size_t needed = 1 + leftNeeded + rightNeeded;
    const double coverage = needed > 0
        ? std::min(1.0, static_cast<double>(tested) / static_cast<double>(needed))
        : 1.0;

    const auto sideCertainty = [](bool failure, bool radiusBound, bool domainEdge, int reach) -> double {
        if (failure || domainEdge) return 1.0;
        if (reach <= 0) return 0.25;  // radius 0: nothing beyond the centre was sampled
        if (radiusBound) return static_cast<double>(reach) / static_cast<double>(reach + 1);
        return 1.0;  // truncated by the sample cap; coverage carries that penalty
    };
    const double leftCert = sideCertainty(leftFailure, leftRadiusBound, leftDomainEdge, leftReach);
    const double rightCert = sideCertainty(rightFailure, rightRadiusBound, rightDomainEdge, rightReach);
    const double boundaryFactor = 0.5 * (leftCert + rightCert);
    result.confidence = std::clamp(coverage * boundaryFactor, 0.0, kAnalyzerMaxConfidence);
    return result;
}

std::string formatMs(double ms) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << ms;
    return out.str();
}

} // namespace

TimingWindowResult FrameAnalyzer::invalidResult(std::uint32_t centerTick, int maxRadiusTicks,
                                                const std::string& conditions) {
    TimingWindowResult result;
    result.centerTick = centerTick;
    result.earliestTick = centerTick;
    result.latestTick = centerTick;
    result.maxRadiusTicks = maxRadiusTicks;
    result.conditions = conditions;
    result.exhaustive = false;
    result.invalidArguments = true;
    return result;
}

TimingWindowResult FrameAnalyzer::analyzeWindow(std::uint32_t centerTick, int maxRadiusTicks,
                                                const Evaluator& evaluator, const std::string& conditions,
                                                std::size_t sampleCap) const {
    if (!evaluator || maxRadiusTicks < 0) {
        return invalidResult(centerTick, maxRadiusTicks, conditions);
    }
    return scanWindow(centerTick, maxRadiusTicks, evaluator, conditions, sampleCap);
}

TimingWindowResult FrameAnalyzer::analyzeHoldWindow(std::uint32_t centerTick, int holdTicks, int maxRadiusTicks,
                                                    const HoldEvaluator& evaluator, const std::string& conditions,
                                                    std::size_t sampleCap) const {
    if (!evaluator || maxRadiusTicks < 0 || holdTicks <= 0) {
        return invalidResult(centerTick, maxRadiusTicks, conditions);
    }
    std::string combined = conditions;
    if (!combined.empty()) combined += "; ";
    combined += "hold=" + std::to_string(holdTicks) + " ticks";
    const Evaluator wrapped = [&evaluator, holdTicks](std::uint32_t startTick) {
        return evaluator(startTick, holdTicks);
    };
    return scanWindow(centerTick, maxRadiusTicks, wrapped, std::move(combined), sampleCap);
}

std::vector<TimingSample> sampleTiming(const FrameAnalyzer::Evaluator& evaluator, std::uint32_t startTick,
                                       int count, std::size_t sampleCap) {
    std::vector<TimingSample> samples;
    if (!evaluator || count <= 0) return samples;

    const std::int64_t maxCount = static_cast<std::int64_t>(kAnalyzerMaxScanRadiusTicks) * 2 + 1;
    std::int64_t n = std::min<std::int64_t>(count, maxCount);
    const std::int64_t room = static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max() - startTick) + 1;
    n = std::min(n, room);
    if (sampleCap > 0 && static_cast<std::uint64_t>(sampleCap) < static_cast<std::uint64_t>(n)) {
        n = static_cast<std::int64_t>(sampleCap);
    }
    if (n <= 0) return samples;

    samples.reserve(static_cast<std::size_t>(n));
    for (std::int64_t i = 0; i < n; ++i) {
        const std::uint32_t tick = startTick + static_cast<std::uint32_t>(i);
        samples.push_back(TimingSample{tick, static_cast<bool>(evaluator(tick))});
    }
    return samples;
}

std::vector<TimingHistogramBin> timingHistogram(const std::vector<TimingSample>& samples, std::size_t binCount) {
    std::vector<TimingHistogramBin> bins;
    if (samples.empty() || binCount == 0) return bins;

    std::uint32_t minTick = samples.front().tick;
    std::uint32_t maxTick = samples.front().tick;
    for (const auto& sample : samples) {
        minTick = std::min(minTick, sample.tick);
        maxTick = std::max(maxTick, sample.tick);
    }
    const std::uint64_t span = static_cast<std::uint64_t>(maxTick - minTick) + 1;
    const std::size_t effective = std::min({binCount, static_cast<std::size_t>(1024), samples.size()});
    if (effective == 0) return bins;

    bins.resize(effective);
    for (std::size_t i = 0; i < effective; ++i) {
        const std::uint64_t startOff = (span * i) / effective;
        const std::uint64_t endOff = (span * (i + 1)) / effective;  // exclusive
        bins[i].startTick = minTick + static_cast<std::uint32_t>(startOff);
        bins[i].endTick = minTick + static_cast<std::uint32_t>(endOff - 1);
    }
    for (const auto& sample : samples) {
        const std::uint64_t offset = static_cast<std::uint64_t>(sample.tick - minTick);
        std::size_t bin = static_cast<std::size_t>((offset * effective) / span);
        if (bin >= effective) bin = effective - 1;
        ++bins[bin].samples;
        if (sample.valid) ++bins[bin].validSamples;
    }
    for (auto& bin : bins) {
        bin.validRatio = bin.samples > 0
            ? static_cast<double>(bin.validSamples) / static_cast<double>(bin.samples)
            : 0.0;
    }
    return bins;
}

BalancingReport recommendBalancing(const std::vector<TimingWindowResult>& results) {
    BalancingReport report;
    report.consideredSections = results.size();

    std::vector<const TimingWindowResult*> valid;
    valid.reserve(results.size());
    for (const auto& result : results) {
        if (result.windowTicks > 0 && result.earliestTick <= result.latestTick) {
            valid.push_back(&result);
        } else {
            ++report.rejectedSections;
        }
    }
    std::stable_sort(valid.begin(), valid.end(), [](const TimingWindowResult* a, const TimingWindowResult* b) {
        if (a->windowTicks != b->windowTicks) return a->windowTicks < b->windowTicks;
        if (a->windowMs != b->windowMs) return a->windowMs < b->windowMs;
        if (a->confidence != b->confidence) return a->confidence > b->confidence;
        return a->conditions < b->conditions;
    });

    report.suggestions.reserve(valid.size());
    for (std::size_t i = 0; i < valid.size(); ++i) {
        const TimingWindowResult& r = *valid[i];
        TimingSuggestion s;
        s.rank = static_cast<int>(i);
        s.conditions = r.conditions;
        s.earliestTick = r.earliestTick;
        s.latestTick = r.latestTick;
        s.windowTicks = r.windowTicks;
        s.windowMs = r.windowMs;
        s.confidence = r.confidence;
        s.samplesTested = r.samplesTested;
        if (r.windowMs <= 25.0) s.difficulty = TimingDifficulty::Tight;
        else if (r.windowMs <= 50.0) s.difficulty = TimingDifficulty::Moderate;
        else s.difficulty = TimingDifficulty::Forgiving;

        const std::string name = r.conditions.empty() ? std::string("section") : r.conditions;
        const std::string numbers = formatMs(r.windowMs) + " ms / " + std::to_string(r.windowTicks) + " ticks";
        switch (s.difficulty) {
            case TimingDifficulty::Tight:
                s.suggestion = "Tight window (" + numbers + "): consider widening by 1-2 ticks, shifting the hazard, or adding a visual cue for " + name + ".";
                break;
            case TimingDifficulty::Moderate:
                s.suggestion = "Moderate window (" + numbers + "): playable; re-check " + name + " after changing nearby objects.";
                break;
            case TimingDifficulty::Forgiving:
                s.suggestion = "Comfortable window (" + numbers + "): forgiving timing for " + name + ".";
                break;
            case TimingDifficulty::Unknown:
            default:
                s.suggestion = "Unclassified window (" + numbers + ") for " + name + ".";
                break;
        }
        report.suggestions.push_back(std::move(s));
    }

    if (!report.suggestions.empty()) {
        const TimingSuggestion& top = report.suggestions.front();
        report.tightestWindowTicks = top.windowTicks;
        report.tightestWindowMs = top.windowMs;
        const std::string name = top.conditions.empty() ? std::string("section") : top.conditions;
        report.summary = "Tightest sampled section: " + name + " (" + formatMs(top.windowMs) + " ms / " +
                         std::to_string(top.windowTicks) + " ticks). " + std::to_string(report.rejectedSections) +
                         " invalid window(s) ignored. Confidence reflects sampled coverage only (exhaustive=false).";
    } else {
        report.summary = "No valid timing windows to rank. Confidence reflects sampled coverage only (exhaustive=false).";
    }
    return report;
}

} // namespace pulse
