#pragma once

#include "analytics/Statistics.hpp"
#include "core/Json.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace pulse::analytics {

struct Point {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const Point&) const = default;
};

// A single labeled numeric series. `categories`, when non-empty, is aligned
// with `points` and gives a display name to each point (gamemodes, dates).
struct GraphSeries {
    std::string label;
    std::string xLabel;
    std::string yLabel;
    std::vector<Point> points;
    std::vector<std::string> categories;

    bool operator==(const GraphSeries&) const = default;
};

struct HeatmapCell {
    double startPercent = 0.0;
    double endPercent = 0.0;
    std::size_t count = 0;
    double share = 0.0;
    double intensity = 0.0; // count / busiest cell count, in [0, 1]
};

struct Heatmap {
    std::string label;
    std::vector<HeatmapCell> cells; // always kDeathBucketCount cells, low to high
    std::size_t totalDeaths = 0;
};

// Heatmap data derived from the death distribution. Intensity is relative to
// the busiest bucket; an empty distribution yields all-zero cells.
Heatmap buildHeatmap(const DeathDistribution& distribution, std::string label = "Deaths by progress");

// --- Series builders -------------------------------------------------------

// Attempt percent over attempt number (x = 1..n, chronological order).
GraphSeries buildProgressSeries(const StatsTracker& tracker, const StatsFilter& filter,
                                std::string label = "Progress over attempts");

// CPS samples over timestamp (x = timestampMs, y = cps).
GraphSeries buildCpsTimeline(const StatsTracker& tracker, const StatsFilter& filter,
                             std::string label = "CPS over time");

// Histogram of timing offsets. Bins are binWidthMs wide starting at zero;
// bin k covers [k * width, (k + 1) * width) and is plotted at its centre.
// |offset| beyond 240 bins (4.8 s at 10 ms) is clamped into the edge bins.
GraphSeries buildTimingHistogram(const StatsTracker& tracker, const StatsFilter& filter,
                                 double binWidthMs = 10.0,
                                 std::string label = "Timing offsets");

// Rolling timing consistency: for each timing sample i (x = i + 1), y is
// clamp01(1 - stddevMs / kTimingConsistencyScaleMs) over the trailing window
// of at most windowSize samples ending at i.
GraphSeries buildConsistencySeries(const StatsTracker& tracker, const StatsFilter& filter,
                                   std::size_t windowSize = 10,
                                   std::string label = "Timing consistency");

enum class GamemodeMetric : std::uint8_t {
    Attempts = 0,
    BestPercent,
    AveragePercent,
    TotalDurationMs,
};

// One point per gamemode with at least one filtered attempt, in GameMode enum
// order. x = 1..k, categories carry the gamemode names.
GraphSeries buildGamemodeComparison(const StatsTracker& tracker, const StatsFilter& filter,
                                    GamemodeMetric metric = GamemodeMetric::AveragePercent,
                                    std::string label = {});

enum class ActivityGranularity : std::uint8_t {
    Daily = 0,
    Weekly,
    Monthly,
};

// Attempt counts per UTC day / ISO week (weeks start Monday, x = week index)
// / calendar month. Empty periods between the first and last occupied bucket
// are zero-filled up to 4000 buckets; wider spans list occupied buckets only.
// Points are ordered by ascending bucket; categories hold the period label
// ("YYYY-MM-DD", week-start "YYYY-MM-DD", "YYYY-MM").
GraphSeries buildActivitySeries(const StatsTracker& tracker, const StatsFilter& filter,
                                ActivityGranularity granularity = ActivityGranularity::Daily,
                                std::string label = {});

// --- Downsampling ----------------------------------------------------------

enum class DownsampleMethod : std::uint8_t {
    Lttb = 0,      // Largest-Triangle-Three-Buckets, preserves first and last point
    BucketAverage, // contiguous near-equal buckets, each replaced by its mean (x, y)
};

// Deterministic reduction to at most maxPoints points (label/xLabel/yLabel
// always preserved; Lttb carries the selected points' categories, while
// BucketAverage clears categories because buckets span several labels).
// points.size() <= maxPoints returns a copy. maxPoints == 0 yields an empty
// point list. For Lttb, maxPoints == 1 keeps the first point and maxPoints == 2
// keeps first + last. BucketAverage with maxPoints == 1 returns the mean of
// all points.
GraphSeries downsample(const GraphSeries& series, std::size_t maxPoints,
                       DownsampleMethod method = DownsampleMethod::Lttb);

// --- Export ----------------------------------------------------------------

// Plain-text vertical column chart: label line, min/max line, `height` rows of
// `width` characters ('#' columns over ' '), an axis rule, and an axis note.
// Series longer than width are reduced with BucketAverage for display only.
// Deterministic for identical input.
std::string graphSeriesToAscii(const GraphSeries& series, std::size_t width = 48, std::size_t height = 10);

json::Value graphSeriesToJson(const GraphSeries& series);
json::Value heatmapToJson(const Heatmap& heatmap);
std::string graphSeriesToJsonString(const GraphSeries& series, int indent = -1);
std::string heatmapToJsonString(const Heatmap& heatmap, int indent = -1);

} // namespace pulse::analytics
