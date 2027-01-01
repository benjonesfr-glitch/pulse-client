#include "analytics/Visualization.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace pulse::analytics {

namespace {

constexpr std::int64_t kMsPerDay = 86400000LL;
constexpr std::size_t kMaxGapFilledBuckets = 4000;
constexpr long long kMaxTimingHistogramHalfBins = 240;

std::string formatNumber(double value, int precision) {
    if (!std::isfinite(value)) value = 0.0;
    if (value == 0.0) value = 0.0;
    char buffer[64];
    auto result = std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, precision);
    if (result.ec != std::errc{}) return "0";
    return std::string(buffer, result.ptr);
}

std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    const std::int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) --q;
    return q;
}

// Howard Hinnant's civil-from-days conversion (proleptic Gregorian calendar).
void civilFromDays(std::int64_t z, std::int64_t& year, unsigned& month, unsigned& day) {
    z += 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const auto doe = static_cast<unsigned>(z - era * 146097);              // [0, 146096]
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; // [0, 399]
    const auto y = static_cast<std::int64_t>(yoe) + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);          // [0, 365]
    const unsigned mp = (5 * doy + 2) / 153;                               // [0, 11]
    day = doy - (153 * mp + 2) / 5 + 1;                                    // [1, 31]
    month = mp < 10 ? mp + 3 : mp - 9;                                     // [1, 12]
    year = y + (month <= 2 ? 1 : 0);
}

std::string formatDay(std::int64_t dayIndex) {
    std::int64_t year = 0;
    unsigned month = 1;
    unsigned day = 1;
    civilFromDays(dayIndex, year, month, day);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04lld-%02u-%02u", static_cast<long long>(year), month, day);
    return buffer;
}

std::string formatMonth(std::int64_t monthIndex) {
    const std::int64_t year = floorDiv(monthIndex, 12);
    const std::int64_t month = monthIndex - year * 12 + 1;
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%04lld-%02lld", static_cast<long long>(year), static_cast<long long>(month));
    return buffer;
}

} // namespace

Heatmap buildHeatmap(const DeathDistribution& distribution, std::string label) {
    Heatmap heatmap;
    heatmap.label = std::move(label);
    heatmap.totalDeaths = distribution.totalDeaths;
    heatmap.cells.resize(kDeathBucketCount);

    std::uint32_t maxCount = 0;
    for (std::uint32_t count : distribution.counts) maxCount = std::max(maxCount, count);

    for (std::size_t i = 0; i < kDeathBucketCount; ++i) {
        HeatmapCell& cell = heatmap.cells[i];
        cell.startPercent = deathBucketLowerPercent(i);
        cell.endPercent = deathBucketUpperPercent(i);
        cell.count = distribution.counts[i];
        cell.share = distribution.shares[i];
        cell.intensity = maxCount == 0 ? 0.0 : static_cast<double>(distribution.counts[i]) / static_cast<double>(maxCount);
    }
    return heatmap;
}

GraphSeries buildProgressSeries(const StatsTracker& tracker, const StatsFilter& filter, std::string label) {
    GraphSeries series;
    series.label = label.empty() ? "Progress over attempts" : std::move(label);
    series.xLabel = "attempt";
    series.yLabel = "percent";
    const auto attempts = tracker.filteredAttempts(filter);
    series.points.reserve(attempts.size());
    for (std::size_t i = 0; i < attempts.size(); ++i) {
        series.points.push_back(Point{static_cast<double>(i + 1), attempts[i].percent});
    }
    return series;
}

GraphSeries buildCpsTimeline(const StatsTracker& tracker, const StatsFilter& filter, std::string label) {
    GraphSeries series;
    series.label = label.empty() ? "CPS over time" : std::move(label);
    series.xLabel = "time (ms)";
    series.yLabel = "CPS";
    const auto clicks = tracker.filteredClicks(filter);
    series.points.reserve(clicks.size());
    for (const auto& record : clicks) {
        series.points.push_back(Point{static_cast<double>(record.timestampMs), record.cps});
    }
    return series;
}

GraphSeries buildTimingHistogram(const StatsTracker& tracker, const StatsFilter& filter, double binWidthMs,
                                 std::string label) {
    GraphSeries series;
    series.label = label.empty() ? "Timing offsets" : std::move(label);
    series.xLabel = "offset (ms)";
    series.yLabel = "samples";

    const auto records = tracker.filteredTiming(filter);
    if (records.empty()) return series;

    if (!std::isfinite(binWidthMs) || binWidthMs <= 0.0) binWidthMs = 10.0;

    double maxAbs = 0.0;
    for (const auto& record : records) maxAbs = std::max(maxAbs, std::fabs(record.offsetMs));
    double halfBinsRaw = std::ceil(maxAbs / binWidthMs);
    if (!std::isfinite(halfBinsRaw) || halfBinsRaw < 1.0) halfBinsRaw = 1.0;
    const auto halfBins = static_cast<std::size_t>(
        std::min<double>(halfBinsRaw, static_cast<double>(kMaxTimingHistogramHalfBins)));
    const long long k = static_cast<long long>(halfBins);

    std::vector<std::size_t> counts(static_cast<std::size_t>(2 * k), 0);
    const double limit = static_cast<double>(k) * binWidthMs;
    for (const auto& record : records) {
        double offset = record.offsetMs;
        if (offset > limit) offset = limit;
        if (offset < -limit) offset = -limit;
        long long bin = static_cast<long long>(std::floor(offset / binWidthMs));
        if (bin < -k) bin = -k;
        if (bin > k - 1) bin = k - 1;
        ++counts[static_cast<std::size_t>(bin + k)];
    }

    series.points.reserve(counts.size());
    for (long long bin = -k; bin < k; ++bin) {
        const double centre = (static_cast<double>(bin) + 0.5) * binWidthMs;
        series.points.push_back(Point{centre, static_cast<double>(counts[static_cast<std::size_t>(bin + k)])});
    }
    return series;
}

GraphSeries buildConsistencySeries(const StatsTracker& tracker, const StatsFilter& filter, std::size_t windowSize,
                                   std::string label) {
    GraphSeries series;
    series.label = label.empty() ? "Timing consistency" : std::move(label);
    series.xLabel = "sample";
    series.yLabel = "consistency";
    const auto records = tracker.filteredTiming(filter);
    if (records.empty()) return series;
    if (windowSize < 1) windowSize = 1;

    series.points.reserve(records.size());
    for (std::size_t i = 0; i < records.size(); ++i) {
        const std::size_t start = i + 1 > windowSize ? i + 1 - windowSize : 0;
        const std::size_t count = i + 1 - start;
        double sum = 0.0;
        for (std::size_t j = start; j <= i; ++j) sum += records[j].offsetMs;
        const double mean = sum / static_cast<double>(count);
        double variance = 0.0;
        for (std::size_t j = start; j <= i; ++j) {
            const double diff = records[j].offsetMs - mean;
            variance += diff * diff;
        }
        const double stddev = std::sqrt(variance / static_cast<double>(count));
        const double consistency = clamp01(1.0 - stddev / kTimingConsistencyScaleMs);
        series.points.push_back(Point{static_cast<double>(i + 1), consistency});
    }
    return series;
}

GraphSeries buildGamemodeComparison(const StatsTracker& tracker, const StatsFilter& filter, GamemodeMetric metric,
                                    std::string label) {
    GraphSeries series;
    series.xLabel = "gamemode";
    switch (metric) {
        case GamemodeMetric::Attempts:
            series.label = label.empty() ? "Gamemode attempts" : std::move(label);
            series.yLabel = "attempts";
            break;
        case GamemodeMetric::BestPercent:
            series.label = label.empty() ? "Gamemode best percent" : std::move(label);
            series.yLabel = "percent";
            break;
        case GamemodeMetric::AveragePercent:
            series.label = label.empty() ? "Gamemode average percent" : std::move(label);
            series.yLabel = "percent";
            break;
        case GamemodeMetric::TotalDurationMs:
            series.label = label.empty() ? "Gamemode total duration" : std::move(label);
            series.yLabel = "ms";
            break;
    }

    const Summary summary = tracker.summarize(filter);
    double position = 0.0;
    for (const auto& mode : summary.gamemodes) {
        if (mode.attempts == 0) continue;
        double value = 0.0;
        switch (metric) {
            case GamemodeMetric::Attempts: value = static_cast<double>(mode.attempts); break;
            case GamemodeMetric::BestPercent: value = mode.bestPercent; break;
            case GamemodeMetric::AveragePercent: value = mode.averagePercent; break;
            case GamemodeMetric::TotalDurationMs: value = mode.totalDurationMs; break;
        }
        position += 1.0;
        series.points.push_back(Point{position, value});
        series.categories.emplace_back(gameModeName(mode.gamemode));
    }
    return series;
}

GraphSeries buildActivitySeries(const StatsTracker& tracker, const StatsFilter& filter, ActivityGranularity granularity,
                                std::string label) {
    GraphSeries series;
    switch (granularity) {
        case ActivityGranularity::Daily:
            series.label = label.empty() ? "Daily attempts" : std::move(label);
            series.xLabel = "day";
            break;
        case ActivityGranularity::Weekly:
            series.label = label.empty() ? "Weekly attempts" : std::move(label);
            series.xLabel = "week";
            break;
        case ActivityGranularity::Monthly:
        default:
            series.label = label.empty() ? "Monthly attempts" : std::move(label);
            series.xLabel = "month";
            break;
    }
    series.yLabel = "attempts";

    const auto attempts = tracker.filteredAttempts(filter);
    if (attempts.empty()) return series;

    auto bucketOfDay = [granularity](std::int64_t day) -> std::int64_t {
        switch (granularity) {
            case ActivityGranularity::Daily: return day;
            // 1970-01-01 was a Thursday; shifting by 3 days aligns weeks to Monday.
            case ActivityGranularity::Weekly: return floorDiv(day + 3, 7);
            case ActivityGranularity::Monthly: {
                std::int64_t year = 0;
                unsigned month = 1;
                unsigned dom = 1;
                civilFromDays(day, year, month, dom);
                return year * 12 + static_cast<std::int64_t>(month) - 1;
            }
        }
        return day;
    };
    auto labelForBucket = [granularity](std::int64_t bucket) -> std::string {
        switch (granularity) {
            case ActivityGranularity::Daily: return formatDay(bucket);
            case ActivityGranularity::Weekly: return formatDay(bucket * 7 - 3); // Monday of that week
            case ActivityGranularity::Monthly: return formatMonth(bucket);
        }
        return formatDay(bucket);
    };

    std::map<std::int64_t, std::size_t> counts;
    for (const auto& record : attempts) {
        const std::int64_t day = floorDiv(record.timestampMs, kMsPerDay);
        ++counts[bucketOfDay(day)];
    }
    const std::int64_t first = counts.begin()->first;
    const std::int64_t last = counts.rbegin()->first;
    const std::uint64_t span = static_cast<std::uint64_t>(last - first);

    if (span < kMaxGapFilledBuckets) {
        series.points.reserve(static_cast<std::size_t>(span + 1));
        series.categories.reserve(static_cast<std::size_t>(span + 1));
        for (std::int64_t bucket = first; bucket <= last; ++bucket) {
            auto it = counts.find(bucket);
            const double count = it == counts.end() ? 0.0 : static_cast<double>(it->second);
            series.points.push_back(Point{static_cast<double>(bucket), count});
            series.categories.push_back(labelForBucket(bucket));
        }
    } else {
        series.points.reserve(counts.size());
        series.categories.reserve(counts.size());
        for (const auto& [bucket, count] : counts) {
            series.points.push_back(Point{static_cast<double>(bucket), static_cast<double>(count)});
            series.categories.push_back(labelForBucket(bucket));
        }
    }
    return series;
}

GraphSeries downsample(const GraphSeries& series, std::size_t maxPoints, DownsampleMethod method) {
    GraphSeries out;
    out.label = series.label;
    out.xLabel = series.xLabel;
    out.yLabel = series.yLabel;

    const std::size_t n = series.points.size();
    if (maxPoints == 0) return out;
    if (n <= maxPoints) {
        out.points = series.points;
        out.categories = series.categories;
        return out;
    }

    auto emit = [&](std::size_t index) {
        out.points.push_back(series.points[index]);
        if (!series.categories.empty() && index < series.categories.size()) {
            out.categories.push_back(series.categories[index]);
        }
    };

    if (method == DownsampleMethod::BucketAverage) {
        if (maxPoints == 1) {
            double sumX = 0.0;
            double sumY = 0.0;
            for (const auto& point : series.points) {
                sumX += point.x;
                sumY += point.y;
            }
            out.points.push_back(Point{sumX / static_cast<double>(n), sumY / static_cast<double>(n)});
            return out;
        }
        const std::size_t base = n / maxPoints;
        const std::size_t remainder = n % maxPoints;
        std::size_t index = 0;
        out.points.reserve(maxPoints);
        for (std::size_t bucket = 0; bucket < maxPoints; ++bucket) {
            const std::size_t length = base + (bucket < remainder ? 1 : 0);
            double sumX = 0.0;
            double sumY = 0.0;
            for (std::size_t j = 0; j < length; ++j) {
                sumX += series.points[index + j].x;
                sumY += series.points[index + j].y;
            }
            out.points.push_back(Point{sumX / static_cast<double>(length), sumY / static_cast<double>(length)});
            index += length;
        }
        return out;
    }

    // Largest-Triangle-Three-Buckets. First and last points are always kept;
    // each interior bucket keeps the point forming the largest triangle with
    // the previously selected point and the mean of the following bucket.
    if (maxPoints == 1) {
        emit(0);
        return out;
    }
    if (maxPoints == 2) {
        emit(0);
        emit(n - 1);
        return out;
    }

    out.points.reserve(maxPoints);
    if (!series.categories.empty()) out.categories.reserve(maxPoints);

    const double every = static_cast<double>(n - 2) / static_cast<double>(maxPoints - 2);
    std::size_t anchor = 0;
    emit(0);

    for (std::size_t i = 0; i + 2 < maxPoints; ++i) {
        // Mean of the next bucket.
        std::size_t avgStart = static_cast<std::size_t>(std::floor(static_cast<double>(i + 1) * every)) + 1;
        std::size_t avgEnd = static_cast<std::size_t>(std::floor(static_cast<double>(i + 2) * every)) + 1;
        if (avgStart >= n) avgStart = n - 1;
        avgEnd = std::min(avgEnd, n);
        if (avgEnd <= avgStart) avgEnd = std::min(n, avgStart + 1);
        double avgX = 0.0;
        double avgY = 0.0;
        for (std::size_t j = avgStart; j < avgEnd; ++j) {
            avgX += series.points[j].x;
            avgY += series.points[j].y;
        }
        const auto avgCount = static_cast<double>(avgEnd - avgStart);
        avgX /= avgCount;
        avgY /= avgCount;

        // Candidates for this bucket (never include the reserved last point).
        std::size_t rangeStart = static_cast<std::size_t>(std::floor(static_cast<double>(i) * every)) + 1;
        std::size_t rangeEnd = static_cast<std::size_t>(std::floor(static_cast<double>(i + 1) * every)) + 1;
        rangeEnd = std::min(rangeEnd, n - 1);
        if (rangeStart >= rangeEnd) rangeStart = rangeEnd > 0 ? rangeEnd - 1 : 0;
        if (rangeStart >= n - 1) rangeStart = n - 2;
        if (rangeEnd <= rangeStart) rangeEnd = rangeStart + 1;

        const double ax = series.points[anchor].x;
        const double ay = series.points[anchor].y;
        double maxArea = -1.0;
        std::size_t chosen = rangeStart;
        for (std::size_t j = rangeStart; j < rangeEnd; ++j) {
            const double area = std::fabs((ax - avgX) * (series.points[j].y - ay) -
                                          (ax - series.points[j].x) * (avgY - ay));
            if (area > maxArea) { // strict: earliest candidate wins ties
                maxArea = area;
                chosen = j;
            }
        }
        emit(chosen);
        anchor = chosen;
    }
    emit(n - 1);
    return out;
}

std::string graphSeriesToAscii(const GraphSeries& series, std::size_t width, std::size_t height) {
    width = std::clamp<std::size_t>(width, 1, 512);
    height = std::clamp<std::size_t>(height, 1, 128);

    std::string out;
    out += series.label.empty() ? "(unlabeled)" : series.label;
    out.push_back('\n');
    if (series.points.empty()) {
        out += "(no data)\n";
        return out;
    }

    const GraphSeries display = series.points.size() > width
        ? downsample(series, width, DownsampleMethod::BucketAverage)
        : series;

    double minY = std::numeric_limits<double>::infinity();
    double maxY = -std::numeric_limits<double>::infinity();
    for (const auto& point : display.points) {
        minY = std::min(minY, point.y);
        maxY = std::max(maxY, point.y);
    }
    if (!std::isfinite(minY) || !std::isfinite(maxY)) {
        minY = 0.0;
        maxY = 0.0;
    }

    const std::size_t columns = display.points.size();
    std::vector<std::string> canvas(height, std::string(columns, ' '));
    for (std::size_t column = 0; column < columns; ++column) {
        const double y = display.points[column].y;
        double normalized = 0.0;
        if (maxY > minY) {
            normalized = (y - minY) / (maxY - minY);
        } else {
            normalized = y > 0.0 ? 1.0 : 0.0;
        }
        if (!std::isfinite(normalized) || normalized <= 0.0) continue;
        normalized = std::clamp(normalized, 0.0, 1.0);
        auto filled = static_cast<std::size_t>(std::llround(normalized * static_cast<double>(height)));
        filled = std::clamp<std::size_t>(filled, 1, height);
        for (std::size_t row = 0; row < filled; ++row) {
            canvas[height - 1 - row][column] = '#';
        }
    }

    out += "y " + formatNumber(minY, 2) + " .. " + formatNumber(maxY, 2) + "\n";
    for (std::size_t row = 0; row < height; ++row) {
        out.push_back('|');
        out += canvas[row];
        out.push_back('|');
        out.push_back('\n');
    }
    out.push_back('+');
    out.append(columns, '-');
    out += "+\n";
    if (!series.xLabel.empty() || !series.yLabel.empty()) {
        out += "x: " + series.xLabel + " | y: " + series.yLabel + "\n";
    }
    return out;
}

json::Value graphSeriesToJson(const GraphSeries& series) {
    json::Value obj = json::Value::object();
    obj["label"] = json::Value(series.label);
    obj["xLabel"] = json::Value(series.xLabel);
    obj["yLabel"] = json::Value(series.yLabel);
    json::Value points = json::Value::array();
    for (const auto& point : series.points) {
        json::Value entry = json::Value::object();
        entry["x"] = json::Value(point.x);
        entry["y"] = json::Value(point.y);
        points.push(std::move(entry));
    }
    obj["points"] = std::move(points);
    json::Value categories = json::Value::array();
    for (const auto& category : series.categories) categories.push(json::Value(category));
    obj["categories"] = std::move(categories);
    return obj;
}

json::Value heatmapToJson(const Heatmap& heatmap) {
    json::Value obj = json::Value::object();
    obj["label"] = json::Value(heatmap.label);
    obj["totalDeaths"] = json::Value(static_cast<std::int64_t>(heatmap.totalDeaths));
    json::Value cells = json::Value::array();
    for (const auto& cell : heatmap.cells) {
        json::Value entry = json::Value::object();
        entry["startPercent"] = json::Value(cell.startPercent);
        entry["endPercent"] = json::Value(cell.endPercent);
        entry["count"] = json::Value(static_cast<std::int64_t>(cell.count));
        entry["share"] = json::Value(cell.share);
        entry["intensity"] = json::Value(cell.intensity);
        cells.push(std::move(entry));
    }
    obj["cells"] = std::move(cells);
    return obj;
}

std::string graphSeriesToJsonString(const GraphSeries& series, int indent) {
    return graphSeriesToJson(series).dump(indent);
}

std::string heatmapToJsonString(const Heatmap& heatmap, int indent) {
    return heatmapToJson(heatmap).dump(indent);
}

} // namespace pulse::analytics
