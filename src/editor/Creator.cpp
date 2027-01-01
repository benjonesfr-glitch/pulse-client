#include "editor/Creator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <map>
#include <random>
#include <tuple>
#include <utility>

namespace pulse::editor {

// ===========================================================================
// MathCurve
// ===========================================================================

double MathCurve::clamp01(double t) {
    if (!(t > 0.0)) return 0.0; // also maps NaN to 0
    if (t > 1.0) return 1.0;
    return t;
}

double MathCurve::lerp(double a, double b, double t) {
    return a + (b - a) * t;
}

double MathCurve::degrees(double radians) {
    return radians * (180.0 / kPi);
}

double MathCurve::radians(double degrees) {
    return degrees * (kPi / 180.0);
}

double MathCurve::normalizeDegrees(double degrees) {
    if (!std::isfinite(degrees)) return 0.0;
    double wrapped = std::fmod(degrees + 180.0, 360.0);
    if (wrapped < 0.0) wrapped += 360.0;
    return wrapped - 180.0;
}

double MathCurve::headingDegrees(Vec2 tangent) {
    if (tangent.x == 0.0 && tangent.y == 0.0) return 0.0;
    return degrees(std::atan2(tangent.y, tangent.x));
}

Vec2 MathCurve::quadraticBezier(Vec2 p0, Vec2 p1, Vec2 p2, double t) {
    const double u = 1.0 - t;
    return Vec2{
        u * u * p0.x + 2.0 * u * t * p1.x + t * t * p2.x,
        u * u * p0.y + 2.0 * u * t * p1.y + t * t * p2.y,
    };
}

Vec2 MathCurve::cubicBezier(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, double t) {
    const double u = 1.0 - t;
    const double uu = u * u;
    const double tt = t * t;
    return Vec2{
        uu * u * p0.x + 3.0 * uu * t * p1.x + 3.0 * u * tt * p2.x + tt * t * p3.x,
        uu * u * p0.y + 3.0 * uu * t * p1.y + 3.0 * u * tt * p2.y + tt * t * p3.y,
    };
}

Vec2 MathCurve::quadraticBezierTangent(Vec2 p0, Vec2 p1, Vec2 p2, double t) {
    const double u = 1.0 - t;
    return Vec2{
        2.0 * u * (p1.x - p0.x) + 2.0 * t * (p2.x - p1.x),
        2.0 * u * (p1.y - p0.y) + 2.0 * t * (p2.y - p1.y),
    };
}

Vec2 MathCurve::cubicBezierTangent(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, double t) {
    const double u = 1.0 - t;
    return Vec2{
        3.0 * u * u * (p1.x - p0.x) + 6.0 * u * t * (p2.x - p1.x) + 3.0 * t * t * (p3.x - p2.x),
        3.0 * u * u * (p1.y - p0.y) + 6.0 * u * t * (p2.y - p1.y) + 3.0 * t * t * (p3.y - p2.y),
    };
}

Vec2 MathCurve::ellipsePoint(Vec2 center, double radiusX, double radiusY, double angleDegrees) {
    const double rad = radians(angleDegrees);
    return Vec2{center.x + radiusX * std::cos(rad), center.y + radiusY * std::sin(rad)};
}

Vec2 MathCurve::spiralPoint(Vec2 center, double startRadius, double endRadius, double startAngleDegrees,
                            double turns, double t) {
    const double rad = radians(startAngleDegrees) + 2.0 * kPi * turns * t;
    const double radius = lerp(startRadius, endRadius, t);
    return Vec2{center.x + radius * std::cos(rad), center.y + radius * std::sin(rad)};
}

Vec2 MathCurve::spiralTangent(Vec2 center, double startRadius, double endRadius, double startAngleDegrees,
                              double turns, double t) {
    (void)center;
    const double rad = radians(startAngleDegrees) + 2.0 * kPi * turns * t;
    const double radius = lerp(startRadius, endRadius, t);
    const double dr = endRadius - startRadius;
    const double dtheta = 2.0 * kPi * turns;
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    return Vec2{dr * c - radius * s * dtheta, dr * s + radius * c * dtheta};
}

double MathCurve::waveValue(double baseY, double amplitude, double frequencyCycles, double phaseDegrees, double t) {
    return baseY + amplitude * std::sin(2.0 * kPi * frequencyCycles * t + radians(phaseDegrees));
}

double MathCurve::waveSlope(double amplitude, double frequencyCycles, double phaseDegrees, double t, double length) {
    const double phase = 2.0 * kPi * frequencyCycles * t + radians(phaseDegrees);
    return length * amplitude * 2.0 * kPi * frequencyCycles * std::cos(phase);
}

std::vector<Vec2> MathCurve::sampleQuadratic(Vec2 p0, Vec2 p1, Vec2 p2, int segments) {
    const int count = std::clamp(segments, 0, 4096);
    std::vector<Vec2> points;
    points.reserve(static_cast<std::size_t>(count) + 1u);
    for (int i = 0; i <= count; ++i) {
        const double t = count == 0 ? 0.0 : static_cast<double>(i) / static_cast<double>(count);
        points.push_back(quadraticBezier(p0, p1, p2, t));
    }
    return points;
}

std::vector<Vec2> MathCurve::sampleCubic(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, int segments) {
    const int count = std::clamp(segments, 0, 4096);
    std::vector<Vec2> points;
    points.reserve(static_cast<std::size_t>(count) + 1u);
    for (int i = 0; i <= count; ++i) {
        const double t = count == 0 ? 0.0 : static_cast<double>(i) / static_cast<double>(count);
        points.push_back(cubicBezier(p0, p1, p2, p3, t));
    }
    return points;
}

// ===========================================================================
// StructureGenerator
// ===========================================================================

namespace {

int objectCap(int requested) {
    if (requested <= 0) return 0;
    return std::min(requested, StructureGenerator::kHardMaxObjects);
}

EditorObject makeObject(int id, double x, double y, double rotation, int layer, const std::vector<int>& groups) {
    EditorObject object;
    object.id = id;
    object.x = x;
    object.y = y;
    object.rotation = rotation;
    object.scaleX = 1.0;
    object.scaleY = 1.0;
    object.layer = layer;
    object.groups = groups;
    return object;
}

// Deterministic 53-bit uniform sample in [0, 1) built straight from mt19937
// words, so results do not depend on the standard library's distribution.
double uniform01(std::mt19937& rng) {
    const std::uint64_t hi = static_cast<std::uint64_t>(rng() >> 5); // 27 bits
    const std::uint64_t lo = static_cast<std::uint64_t>(rng() >> 6); // 26 bits
    return static_cast<double>((hi << 26) | lo) / 9007199254740992.0;
}

double uniformRange(std::mt19937& rng, double a, double b) {
    if (b < a) std::swap(a, b);
    return a + (b - a) * uniform01(rng);
}

int nextIdAfter(const std::vector<EditorObject>& objects) {
    int maxId = 0;
    for (const auto& object : objects) maxId = std::max(maxId, object.id);
    return maxId + 1;
}

std::vector<EditorObject> keepOriginals(const std::vector<EditorObject>& objects, int cap) {
    std::vector<EditorObject> out;
    if (cap <= 0) return out;
    const std::size_t count = std::min(objects.size(), static_cast<std::size_t>(cap));
    out.assign(objects.begin(), objects.begin() + static_cast<std::ptrdiff_t>(count));
    return out;
}

} // namespace

std::vector<EditorObject> StructureGenerator::line(const LineParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int segments = std::clamp(params.segments, 1, 4096);
    const long long total = std::min<long long>(static_cast<long long>(segments) + 1, cap);
    const double dx = params.end.x - params.start.x;
    const double dy = params.end.y - params.start.y;
    const double rotation = MathCurve::headingDegrees(Vec2{dx, dy});
    out.reserve(static_cast<std::size_t>(total));
    for (long long i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(segments);
        out.push_back(makeObject(params.startId + static_cast<int>(i), MathCurve::lerp(params.start.x, params.end.x, t),
                                 MathCurve::lerp(params.start.y, params.end.y, t), rotation, params.layer,
                                 params.groups));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::rectangle(const RectangleParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    if (!params.filled) {
        const double x0 = params.x;
        const double y0 = params.y;
        const double x1 = params.x + params.width;
        const double y1 = params.y + params.height;
        const std::array<Vec2, 4> corners{Vec2{x0, y0}, Vec2{x1, y0}, Vec2{x1, y1}, Vec2{x0, y1}};
        const int count = std::min<int>(4, cap);
        for (int i = 0; i < count; ++i) {
            out.push_back(makeObject(params.startId + i, corners[static_cast<std::size_t>(i)].x,
                                     corners[static_cast<std::size_t>(i)].y, 0.0, params.layer, params.groups));
        }
        return out;
    }
    const double width = std::fabs(params.width);
    const double height = std::fabs(params.height);
    const double spacing = params.spacing > 0.0 ? params.spacing : 1.0;
    const long long cols = std::min<long long>(static_cast<long long>(std::floor(width / spacing)) + 1, cap);
    const long long rows = std::min<long long>(static_cast<long long>(std::floor(height / spacing)) + 1, cap);
    out.reserve(static_cast<std::size_t>(std::min<long long>(cols * rows, cap)));
    int id = params.startId;
    for (long long row = 0; row < rows && out.size() < static_cast<std::size_t>(cap); ++row) {
        for (long long col = 0; col < cols && out.size() < static_cast<std::size_t>(cap); ++col) {
            out.push_back(makeObject(id++, params.x + static_cast<double>(col) * spacing,
                                     params.y + static_cast<double>(row) * spacing, 0.0, params.layer, params.groups));
        }
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::circle(const CircleParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int segments = std::clamp(params.segments, 3, 4096);
    const long long total = std::min<long long>(segments + (params.closed ? 0 : 1), cap);
    out.reserve(static_cast<std::size_t>(total));
    for (long long i = 0; i < total; ++i) {
        const double angle = params.startAngle + 360.0 * static_cast<double>(i) / static_cast<double>(segments);
        const Vec2 point = MathCurve::ellipsePoint(params.center, params.radius, params.radius, angle);
        out.push_back(makeObject(params.startId + static_cast<int>(i), point.x, point.y,
                                 MathCurve::normalizeDegrees(angle + 90.0), params.layer, params.groups));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::quadraticBezier(const QuadraticBezierParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int segments = std::clamp(params.segments, 1, 4096);
    const long long total = std::min<long long>(static_cast<long long>(segments) + 1, cap);
    out.reserve(static_cast<std::size_t>(total));
    for (long long i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(segments);
        const Vec2 point = MathCurve::quadraticBezier(params.start, params.control, params.end, t);
        const Vec2 tangent = MathCurve::quadraticBezierTangent(params.start, params.control, params.end, t);
        out.push_back(makeObject(params.startId + static_cast<int>(i), point.x, point.y,
                                 MathCurve::headingDegrees(tangent), params.layer, params.groups));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::cubicBezier(const CubicBezierParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int segments = std::clamp(params.segments, 1, 4096);
    const long long total = std::min<long long>(static_cast<long long>(segments) + 1, cap);
    out.reserve(static_cast<std::size_t>(total));
    for (long long i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(segments);
        const Vec2 point = MathCurve::cubicBezier(params.start, params.control1, params.control2, params.end, t);
        const Vec2 tangent = MathCurve::cubicBezierTangent(params.start, params.control1, params.control2, params.end, t);
        out.push_back(makeObject(params.startId + static_cast<int>(i), point.x, point.y,
                                 MathCurve::headingDegrees(tangent), params.layer, params.groups));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::bezier(const BezierParams& params) {
    if (params.controlPoints.size() == 3) {
        QuadraticBezierParams p;
        p.start = params.controlPoints[0];
        p.control = params.controlPoints[1];
        p.end = params.controlPoints[2];
        p.segments = params.segments;
        p.layer = params.layer;
        p.startId = params.startId;
        p.maxObjects = params.maxObjects;
        p.groups = params.groups;
        return quadraticBezier(p);
    }
    if (params.controlPoints.size() == 4) {
        CubicBezierParams p;
        p.start = params.controlPoints[0];
        p.control1 = params.controlPoints[1];
        p.control2 = params.controlPoints[2];
        p.end = params.controlPoints[3];
        p.segments = params.segments;
        p.layer = params.layer;
        p.startId = params.startId;
        p.maxObjects = params.maxObjects;
        p.groups = params.groups;
        return cubicBezier(p);
    }
    return {};
}

std::vector<EditorObject> StructureGenerator::spiral(const SpiralParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int segments = std::clamp(params.segments, 1, 4096);
    const long long total = std::min<long long>(static_cast<long long>(segments) + 1, cap);
    out.reserve(static_cast<std::size_t>(total));
    for (long long i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(segments);
        const Vec2 point = MathCurve::spiralPoint(params.center, params.startRadius, params.endRadius,
                                                  params.startAngle, params.turns, t);
        const Vec2 tangent = MathCurve::spiralTangent(params.center, params.startRadius, params.endRadius,
                                                      params.startAngle, params.turns, t);
        out.push_back(makeObject(params.startId + static_cast<int>(i), point.x, point.y,
                                 MathCurve::headingDegrees(tangent), params.layer, params.groups));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::waveform(const WaveformParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int samples = std::clamp(params.samples, 1, 4096);
    const long long total = std::min<long long>(static_cast<long long>(samples) + 1, cap);
    out.reserve(static_cast<std::size_t>(total));
    for (long long i = 0; i < total; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(samples);
        const double x = params.startX + params.length * t;
        const double y = MathCurve::waveValue(params.startY, params.amplitude, params.frequency, params.phase, t);
        const double slope = MathCurve::waveSlope(params.amplitude, params.frequency, params.phase, t, params.length);
        out.push_back(makeObject(params.startId + static_cast<int>(i), x, y,
                                 MathCurve::headingDegrees(Vec2{params.length, slope}), params.layer, params.groups));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::gradientStrip(const GradientStripParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int steps = std::clamp(params.steps, 1, 4096);
    const int total = std::min(steps, cap);
    const double stepW = params.width / static_cast<double>(steps);
    const double stepH = params.height / static_cast<double>(steps);
    out.reserve(static_cast<std::size_t>(total));
    auto mixChannel = [](std::uint8_t a, std::uint8_t b, double t) -> double {
        const double value = MathCurve::lerp(static_cast<double>(a), static_cast<double>(b), t);
        return std::clamp(std::floor(value + 0.5), 0.0, 255.0);
    };
    for (int i = 0; i < total; ++i) {
        const double t = steps == 1 ? 0.0 : static_cast<double>(i) / static_cast<double>(steps - 1);
        EditorObject object = makeObject(params.startId + i,
                                         params.x + (params.vertical ? 0.0 : static_cast<double>(i) * stepW),
                                         params.y + (params.vertical ? static_cast<double>(i) * stepH : 0.0),
                                         0.0, params.layer, params.groups);
        object.scaleX = params.vertical ? params.width : stepW;
        object.scaleY = params.vertical ? stepH : params.height;
        object.props["gradientT"] = t;
        object.props["red"] = mixChannel(params.startColor.r, params.endColor.r, t);
        object.props["green"] = mixChannel(params.startColor.g, params.endColor.g, t);
        object.props["blue"] = mixChannel(params.startColor.b, params.endColor.b, t);
        out.push_back(std::move(object));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::randomDecoration(const DecorationParams& params) {
    const int cap = objectCap(params.maxObjects);
    std::vector<EditorObject> out;
    if (cap == 0) return out;
    const int count = std::min(std::max(params.count, 0), cap);
    std::mt19937 rng(params.seed);
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double x = uniformRange(rng, params.minX, params.maxX);
        const double y = uniformRange(rng, params.minY, params.maxY);
        const double rotation = uniformRange(rng, params.minRotation, params.maxRotation);
        const double scaleX = uniformRange(rng, params.minScale, params.maxScale);
        const double scaleY = uniformRange(rng, params.minScale, params.maxScale);
        EditorObject object = makeObject(params.startId + i, x, y, rotation, params.layer, params.groups);
        object.scaleX = scaleX;
        object.scaleY = scaleY;
        out.push_back(std::move(object));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::mirrorHorizontal(const std::vector<EditorObject>& objects, double axisX,
                                                               int maxObjects) {
    const int cap = objectCap(maxObjects);
    std::vector<EditorObject> out = keepOriginals(objects, cap);
    if (out.size() >= static_cast<std::size_t>(cap)) return out;
    int id = nextIdAfter(out);
    const std::size_t originalCount = out.size();
    for (std::size_t i = 0; i < originalCount && out.size() < static_cast<std::size_t>(cap); ++i) {
        EditorObject copy = out[i];
        copy.id = id++;
        copy.x = 2.0 * axisX - copy.x;
        copy.rotation = MathCurve::normalizeDegrees(-copy.rotation);
        copy.scaleX = -copy.scaleX;
        out.push_back(std::move(copy));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::mirrorVertical(const std::vector<EditorObject>& objects, double axisY,
                                                             int maxObjects) {
    const int cap = objectCap(maxObjects);
    std::vector<EditorObject> out = keepOriginals(objects, cap);
    if (out.size() >= static_cast<std::size_t>(cap)) return out;
    int id = nextIdAfter(out);
    const std::size_t originalCount = out.size();
    for (std::size_t i = 0; i < originalCount && out.size() < static_cast<std::size_t>(cap); ++i) {
        EditorObject copy = out[i];
        copy.id = id++;
        copy.y = 2.0 * axisY - copy.y;
        copy.rotation = MathCurve::normalizeDegrees(-copy.rotation);
        copy.scaleY = -copy.scaleY;
        out.push_back(std::move(copy));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::mirrorBoth(const std::vector<EditorObject>& objects, double axisX,
                                                         double axisY, int maxObjects) {
    const int cap = objectCap(maxObjects);
    std::vector<EditorObject> out = keepOriginals(objects, cap);
    if (out.size() >= static_cast<std::size_t>(cap)) return out;
    int id = nextIdAfter(out);
    const std::size_t originalCount = out.size();
    // Horizontal mirror, then vertical mirror of the kept originals, then the
    // both-axes copy. Each phase is truncated by the same global cap.
    for (std::size_t i = 0; i < originalCount && out.size() < static_cast<std::size_t>(cap); ++i) {
        EditorObject copy = out[i];
        copy.id = id++;
        copy.x = 2.0 * axisX - copy.x;
        copy.rotation = MathCurve::normalizeDegrees(-copy.rotation);
        copy.scaleX = -copy.scaleX;
        out.push_back(std::move(copy));
    }
    for (std::size_t i = 0; i < originalCount && out.size() < static_cast<std::size_t>(cap); ++i) {
        EditorObject copy = out[i];
        copy.id = id++;
        copy.y = 2.0 * axisY - copy.y;
        copy.rotation = MathCurve::normalizeDegrees(-copy.rotation);
        copy.scaleY = -copy.scaleY;
        out.push_back(std::move(copy));
    }
    for (std::size_t i = 0; i < originalCount && out.size() < static_cast<std::size_t>(cap); ++i) {
        EditorObject copy = out[i];
        copy.id = id++;
        copy.x = 2.0 * axisX - copy.x;
        copy.y = 2.0 * axisY - copy.y;
        copy.scaleX = -copy.scaleX;
        copy.scaleY = -copy.scaleY;
        out.push_back(std::move(copy));
    }
    return out;
}

std::vector<EditorObject> StructureGenerator::symmetryRepeat(const std::vector<EditorObject>& objects, int copies,
                                                             Vec2 center, int maxObjects) {
    const int cap = objectCap(maxObjects);
    std::vector<EditorObject> out = keepOriginals(objects, cap);
    if (out.empty() || cap == 0) return out;
    const int instances = std::clamp(copies, 1, 4096);
    if (instances == 1) return out;
    const std::size_t originalCount = out.size();
    int id = nextIdAfter(out);
    for (int k = 1; k < instances && out.size() < static_cast<std::size_t>(cap); ++k) {
        const double angle = 360.0 * static_cast<double>(k) / static_cast<double>(instances);
        const double rad = MathCurve::radians(angle);
        const double c = std::cos(rad);
        const double s = std::sin(rad);
        for (std::size_t i = 0; i < originalCount && out.size() < static_cast<std::size_t>(cap); ++i) {
            const EditorObject& source = out[i];
            EditorObject copy = source;
            const double dx = source.x - center.x;
            const double dy = source.y - center.y;
            copy.id = id++;
            copy.x = center.x + dx * c - dy * s;
            copy.y = center.y + dx * s + dy * c;
            copy.rotation = MathCurve::normalizeDegrees(source.rotation + angle);
            out.push_back(std::move(copy));
        }
    }
    return out;
}

// ===========================================================================
// ImageConverter
// ===========================================================================

namespace {

constexpr int kMaxImageDimension = 16384;
constexpr std::uint64_t kMaxImagePixels = 64ull * 1024ull * 1024ull;
constexpr std::size_t kMaxImageInputBytes = 160ull * 1024ull * 1024ull;
constexpr int kHardImageObjects = 65536;

std::uint16_t readU16Le(std::string_view data, std::size_t offset) {
    return static_cast<std::uint16_t>(static_cast<std::uint8_t>(data[offset]))
        | static_cast<std::uint16_t>(static_cast<std::uint16_t>(static_cast<std::uint8_t>(data[offset + 1])) << 8);
}

std::uint32_t readU32Le(std::string_view data, std::size_t offset) {
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[offset]))
        | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[offset + 1])) << 8)
        | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[offset + 2])) << 16)
        | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(data[offset + 3])) << 24);
}

bool isAsciiSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

// Token reader for PPM headers and P3 rasters. `#` starts a comment that runs
// to the end of the line, anywhere between tokens.
struct PpmTokenReader {
    std::string_view data;
    std::size_t pos = 0;

    void skipSpaceAndComments() {
        while (pos < data.size()) {
            const char c = data[pos];
            if (isAsciiSpace(c)) {
                ++pos;
            } else if (c == '#') {
                while (pos < data.size() && data[pos] != '\n' && data[pos] != '\r') ++pos;
            } else {
                break;
            }
        }
    }

    bool nextToken(std::string_view& token) {
        skipSpaceAndComments();
        if (pos >= data.size()) return false;
        const std::size_t start = pos;
        while (pos < data.size() && !isAsciiSpace(data[pos]) && data[pos] != '#') ++pos;
        token = data.substr(start, pos - start);
        return !token.empty();
    }

    bool nextInt(int& out) {
        std::string_view token;
        if (!nextToken(token)) return false;
        long long value = 0;
        for (char c : token) {
            if (c < '0' || c > '9') return false;
            value = value * 10 + (c - '0');
            if (value > 1000000000LL) return false;
        }
        out = static_cast<int>(value);
        return true;
    }
};

std::uint8_t scaleChannel(unsigned value, unsigned maxval) {
    if (maxval == 255u) return static_cast<std::uint8_t>(std::min(value, 255u));
    const unsigned scaled = (value * 255u + maxval / 2u) / maxval;
    return static_cast<std::uint8_t>(std::min(scaled, 255u));
}

// Quantised grid cell.
struct Cell {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    int alpha = 0; // 0..255 averaged alpha
};

struct CellGrid {
    int width = 0;
    int height = 0;
    std::vector<Cell> cells;
    bool valid() const { return width > 0 && height > 0 && cells.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height); }
};

int clampSetting(int value, int low, int high) {
    return std::clamp(value, low, high);
}

CellGrid buildCellGrid(const RgbaImage& image, int resolution, int transparencyThreshold, double& cellSizeOut) {
    CellGrid grid;
    if (!image.valid()) return grid;
    const int sw = image.width;
    const int sh = image.height;
    const int maxDim = std::max(sw, sh);
    int gw = sw;
    int gh = sh;
    if (maxDim > resolution) {
        const double scale = static_cast<double>(resolution) / static_cast<double>(maxDim);
        gw = std::max(1, static_cast<int>(std::llround(static_cast<double>(sw) * scale)));
        gh = std::max(1, static_cast<int>(std::llround(static_cast<double>(sh) * scale)));
        gw = std::min(gw, resolution);
        gh = std::min(gh, resolution);
    }
    grid.width = gw;
    grid.height = gh;
    grid.cells.resize(static_cast<std::size_t>(gw) * static_cast<std::size_t>(gh));
    for (int gy = 0; gy < gh; ++gy) {
        const int sy0 = static_cast<int>((static_cast<long long>(gy) * sh) / gh);
        int sy1 = static_cast<int>((static_cast<long long>(gy + 1) * sh) / gh);
        if (sy1 <= sy0) sy1 = sy0 + 1;
        sy1 = std::min(sy1, sh);
        for (int gx = 0; gx < gw; ++gx) {
            const int sx0 = static_cast<int>((static_cast<long long>(gx) * sw) / gw);
            int sx1 = static_cast<int>((static_cast<long long>(gx + 1) * sw) / gw);
            if (sx1 <= sx0) sx1 = sx0 + 1;
            sx1 = std::min(sx1, sw);
            double sumR = 0.0, sumG = 0.0, sumB = 0.0, sumA = 0.0, sumWeight = 0.0;
            long long samples = 0;
            for (int sy = sy0; sy < sy1; ++sy) {
                for (int sx = sx0; sx < sx1; ++sx) {
                    const std::size_t offset = (static_cast<std::size_t>(sy) * static_cast<std::size_t>(sw)
                                                + static_cast<std::size_t>(sx)) * 4u;
                    const double a = static_cast<double>(image.pixels[offset + 3]) / 255.0;
                    sumR += static_cast<double>(image.pixels[offset + 0]) * a;
                    sumG += static_cast<double>(image.pixels[offset + 1]) * a;
                    sumB += static_cast<double>(image.pixels[offset + 2]) * a;
                    sumA += a;
                    sumWeight += a;
                    ++samples;
                }
            }
            Cell cell;
            if (samples > 0) {
                cell.alpha = static_cast<int>(std::llround((sumA / static_cast<double>(samples)) * 255.0));
                if (cell.alpha < 0) cell.alpha = 0;
                if (cell.alpha > 255) cell.alpha = 255;
            }
            if (sumWeight > 0.0) {
                cell.r = sumR / sumWeight;
                cell.g = sumG / sumWeight;
                cell.b = sumB / sumWeight;
            }
            grid.cells[static_cast<std::size_t>(gy) * static_cast<std::size_t>(gw) + static_cast<std::size_t>(gx)] = cell;
        }
    }
    (void)transparencyThreshold;
    (void)cellSizeOut;
    return grid;
}

bool cellVisible(const Cell& cell, int threshold) {
    return cell.alpha > 0 && cell.alpha >= threshold;
}

int packRgb(int r, int g, int b) {
    return (std::clamp(r, 0, 255) << 16) | (std::clamp(g, 0, 255) << 8) | std::clamp(b, 0, 255);
}

Rgb unpackRgb(int packed) {
    return Rgb{static_cast<std::uint8_t>((packed >> 16) & 0xFF),
               static_cast<std::uint8_t>((packed >> 8) & 0xFF),
               static_cast<std::uint8_t>(packed & 0xFF)};
}

struct ColorEntry {
    Rgb color;
    std::uint64_t count = 0;
};

struct ColorBox {
    std::size_t begin = 0;
    std::size_t end = 0; // exclusive
};

std::vector<Rgb> medianCutPalette(const std::vector<ColorEntry>& sortedEntries, int maxColors) {
    std::vector<ColorEntry> entries = sortedEntries;
    std::vector<ColorBox> boxes;
    boxes.push_back(ColorBox{0, entries.size()});
    auto rangeOf = [&](const ColorBox& box, int channel) -> int {
        int lo = 255, hi = 0;
        for (std::size_t i = box.begin; i < box.end; ++i) {
            const Rgb& c = entries[i].color;
            const int v = channel == 0 ? c.r : (channel == 1 ? c.g : c.b);
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
        return hi - lo;
    };
    auto countOf = [&](const ColorBox& box) -> std::uint64_t {
        std::uint64_t total = 0;
        for (std::size_t i = box.begin; i < box.end; ++i) total += entries[i].count;
        return total;
    };
    while (static_cast<int>(boxes.size()) < maxColors) {
        int bestBox = -1;
        int bestRange = -1;
        std::uint64_t bestCount = 0;
        for (std::size_t i = 0; i < boxes.size(); ++i) {
            if (boxes[i].end - boxes[i].begin < 2) continue;
            const int range = std::max({rangeOf(boxes[i], 0), rangeOf(boxes[i], 1), rangeOf(boxes[i], 2)});
            const std::uint64_t count = countOf(boxes[i]);
            if (range > bestRange || (range == bestRange && count > bestCount)) {
                bestRange = range;
                bestCount = count;
                bestBox = static_cast<int>(i);
            }
        }
        if (bestBox < 0) break;
        const ColorBox box = boxes[static_cast<std::size_t>(bestBox)];
        int channel = 0;
        int bestChannelRange = -1;
        for (int c = 0; c < 3; ++c) {
            const int range = rangeOf(box, c);
            if (range > bestChannelRange) {
                bestChannelRange = range;
                channel = c;
            }
        }
        auto channelValue = [channel](const Rgb& c) -> int {
            return channel == 0 ? c.r : (channel == 1 ? c.g : c.b);
        };
        std::sort(entries.begin() + static_cast<std::ptrdiff_t>(box.begin),
                  entries.begin() + static_cast<std::ptrdiff_t>(box.end),
                  [&](const ColorEntry& a, const ColorEntry& b) {
                      const int va = channelValue(a.color);
                      const int vb = channelValue(b.color);
                      if (va != vb) return va < vb;
                      if (a.color.r != b.color.r) return a.color.r < b.color.r;
                      if (a.color.g != b.color.g) return a.color.g < b.color.g;
                      return a.color.b < b.color.b;
                  });
        const std::uint64_t total = countOf(box);
        std::uint64_t cumulative = 0;
        std::size_t split = box.begin + 1;
        for (std::size_t i = box.begin; i < box.end; ++i) {
            cumulative += entries[i].count;
            if (cumulative * 2 >= total) {
                split = i + 1;
                break;
            }
        }
        split = std::clamp(split, box.begin + 1, box.end - 1);
        boxes[static_cast<std::size_t>(bestBox)] = ColorBox{box.begin, split};
        boxes.push_back(ColorBox{split, box.end});
    }
    std::vector<Rgb> palette;
    palette.reserve(boxes.size());
    for (const auto& box : boxes) {
        double sr = 0.0, sg = 0.0, sb = 0.0;
        std::uint64_t weight = 0;
        for (std::size_t i = box.begin; i < box.end; ++i) {
            const double w = static_cast<double>(entries[i].count);
            sr += entries[i].color.r * w;
            sg += entries[i].color.g * w;
            sb += entries[i].color.b * w;
            weight += entries[i].count;
        }
        if (weight == 0) continue;
        Rgb color;
        color.r = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::llround(sr / static_cast<double>(weight))), 0, 255));
        color.g = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::llround(sg / static_cast<double>(weight))), 0, 255));
        color.b = static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::llround(sb / static_cast<double>(weight))), 0, 255));
        palette.push_back(color);
    }
    std::sort(palette.begin(), palette.end(), [](const Rgb& a, const Rgb& b) {
        if (a.r != b.r) return a.r < b.r;
        if (a.g != b.g) return a.g < b.g;
        return a.b < b.b;
    });
    palette.erase(std::unique(palette.begin(), palette.end()), palette.end());
    return palette;
}

std::vector<Rgb> buildPalette(const CellGrid& grid, int threshold, int maxColors, const std::vector<Rgb>& explicitPalette) {
    if (!explicitPalette.empty()) {
        std::vector<Rgb> palette = explicitPalette;
        if (palette.size() > 256u) palette.resize(256u);
        return palette;
    }
    std::map<int, std::uint64_t> histogram;
    for (const Cell& cell : grid.cells) {
        if (!cellVisible(cell, threshold)) continue;
        const int r = std::clamp(static_cast<int>(std::llround(cell.r)), 0, 255);
        const int g = std::clamp(static_cast<int>(std::llround(cell.g)), 0, 255);
        const int b = std::clamp(static_cast<int>(std::llround(cell.b)), 0, 255);
        ++histogram[packRgb(r, g, b)];
    }
    if (histogram.empty()) return {};
    std::vector<ColorEntry> entries;
    entries.reserve(histogram.size());
    for (const auto& [packed, count] : histogram) entries.push_back(ColorEntry{unpackRgb(packed), count});
    if (static_cast<int>(entries.size()) <= maxColors) {
        std::vector<Rgb> palette;
        palette.reserve(entries.size());
        for (const auto& entry : entries) palette.push_back(entry.color);
        return palette;
    }
    return medianCutPalette(entries, maxColors);
}

int nearestPaletteIndex(const std::vector<Rgb>& palette, double r, double g, double b) {
    int best = 0;
    double bestDistance = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < palette.size(); ++i) {
        const double dr = r - static_cast<double>(palette[i].r);
        const double dg = g - static_cast<double>(palette[i].g);
        const double db = b - static_cast<double>(palette[i].b);
        const double distance = dr * dr + dg * dg + db * db;
        if (distance < bestDistance) {
            bestDistance = distance;
            best = static_cast<int>(i);
        }
    }
    return best;
}

std::vector<int> quantizeGrid(const CellGrid& grid, int threshold, const std::vector<Rgb>& palette, bool dithering) {
    const int w = grid.width;
    const int h = grid.height;
    std::vector<int> indices(grid.cells.size(), -1);
    if (palette.empty()) return indices;
    std::vector<double> workR(grid.cells.size());
    std::vector<double> workG(grid.cells.size());
    std::vector<double> workB(grid.cells.size());
    for (std::size_t i = 0; i < grid.cells.size(); ++i) {
        workR[i] = grid.cells[i].r;
        workG[i] = grid.cells[i].g;
        workB[i] = grid.cells[i].b;
    }
    auto isOpaque = [&](int x, int y) -> bool {
        return cellVisible(grid.cells[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)], threshold);
    };
    auto addError = [&](int x, int y, double er, double eg, double eb, double factor) {
        if (x < 0 || y < 0 || x >= w || y >= h) return;
        if (!isOpaque(x, y)) return;
        const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
        workR[idx] += er * factor;
        workG[idx] += eg * factor;
        workB[idx] += eb * factor;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (!isOpaque(x, y)) continue;
            const std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const double r = std::clamp(workR[idx], 0.0, 255.0);
            const double g = std::clamp(workG[idx], 0.0, 255.0);
            const double b = std::clamp(workB[idx], 0.0, 255.0);
            const int chosen = nearestPaletteIndex(palette, r, g, b);
            indices[idx] = chosen;
            if (dithering) {
                const Rgb& target = palette[static_cast<std::size_t>(chosen)];
                const double er = r - static_cast<double>(target.r);
                const double eg = g - static_cast<double>(target.g);
                const double eb = b - static_cast<double>(target.b);
                addError(x + 1, y, er, eg, eb, 7.0 / 16.0);
                addError(x - 1, y + 1, er, eg, eb, 3.0 / 16.0);
                addError(x, y + 1, er, eg, eb, 5.0 / 16.0);
                addError(x + 1, y + 1, er, eg, eb, 1.0 / 16.0);
            }
        }
    }
    return indices;
}

struct EmitContext {
    int layer = 0;
    int startId = 1;
    int startGroup = 0;
    double cellSize = 1.0;
    int cap = 0;
};

EditorObject makeImageObject(int id, int gx, int gy, int cellsW, int cellsH, const Rgb& color, int colorIndex,
                             const EmitContext& ctx) {
    EditorObject object;
    object.id = id;
    object.x = static_cast<double>(gx) * ctx.cellSize;
    object.y = static_cast<double>(gy) * ctx.cellSize;
    object.rotation = 0.0;
    object.scaleX = static_cast<double>(cellsW) * ctx.cellSize;
    object.scaleY = static_cast<double>(cellsH) * ctx.cellSize;
    object.layer = ctx.layer;
    if (ctx.startGroup > 0) object.groups.push_back(ctx.startGroup);
    object.props["red"] = static_cast<double>(color.r);
    object.props["green"] = static_cast<double>(color.g);
    object.props["blue"] = static_cast<double>(color.b);
    object.props["colorIndex"] = static_cast<double>(colorIndex);
    object.props["gridX"] = static_cast<double>(gx);
    object.props["gridY"] = static_cast<double>(gy);
    object.props["cellsW"] = static_cast<double>(cellsW);
    object.props["cellsH"] = static_cast<double>(cellsH);
    return object;
}

std::vector<EditorObject> emitObjects(const CellGrid& grid, const std::vector<int>& indices,
                                      const std::vector<Rgb>& palette, bool mergeRectangles,
                                      const EmitContext& ctx, bool applyCap) {
    std::vector<EditorObject> out;
    if (grid.width <= 0 || grid.height <= 0) return out;
    const int w = grid.width;
    const int h = grid.height;
    const std::size_t limit = applyCap ? static_cast<std::size_t>(ctx.cap) : std::numeric_limits<std::size_t>::max();
    if (limit == 0) return out;
    int nextId = ctx.startId;
    auto emit = [&](int gx, int gy, int cw, int ch, int colorIndex) {
        if (out.size() >= limit) return;
        out.push_back(makeImageObject(nextId++, gx, gy, cw, ch, palette[static_cast<std::size_t>(colorIndex)], colorIndex, ctx));
    };
    if (!mergeRectangles) {
        for (int y = 0; y < h && out.size() < limit; ++y) {
            for (int x = 0; x < w && out.size() < limit; ++x) {
                const int idx = indices[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)];
                if (idx < 0) continue;
                emit(x, y, 1, 1, idx);
            }
        }
        return out;
    }
    std::vector<std::uint8_t> visited(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
    for (int y = 0; y < h && out.size() < limit; ++y) {
        for (int x = 0; x < w && out.size() < limit; ++x) {
            const std::size_t base = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            const int idx = indices[base];
            if (idx < 0 || visited[base]) continue;
            int right = x;
            while (right < w) {
                const std::size_t cell = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(right);
                if (indices[cell] != idx || visited[cell]) break;
                ++right;
            }
            int bottom = y + 1;
            while (bottom < h) {
                bool matches = true;
                for (int cx = x; cx < right; ++cx) {
                    const std::size_t cell = static_cast<std::size_t>(bottom) * static_cast<std::size_t>(w) + static_cast<std::size_t>(cx);
                    if (indices[cell] != idx || visited[cell]) {
                        matches = false;
                        break;
                    }
                }
                if (!matches) break;
                ++bottom;
            }
            for (int cy = y; cy < bottom; ++cy) {
                for (int cx = x; cx < right; ++cx) {
                    visited[static_cast<std::size_t>(cy) * static_cast<std::size_t>(w) + static_cast<std::size_t>(cx)] = 1;
                }
            }
            emit(x, y, right - x, bottom - y, idx);
        }
    }
    return out;
}

std::vector<EditorObject> convertImpl(const RgbaImage& image, const ImageConversionSettings& settings, bool applyCap) {
    if (!image.valid()) return {};
    const int resolution = clampSetting(settings.resolution, 1, 256);
    const int maxColors = clampSetting(settings.maxColors, 1, 256);
    const int threshold = clampSetting(settings.transparencyThreshold, 0, 255);
    double cellSize = settings.cellSize;
    if (!(cellSize > 0.0) || !std::isfinite(cellSize)) cellSize = 1.0;
    CellGrid grid = buildCellGrid(image, resolution, threshold, cellSize);
    if (!grid.valid()) return {};
    const std::vector<Rgb> palette = buildPalette(grid, threshold, maxColors, settings.palette);
    if (palette.empty()) return {};
    const std::vector<int> indices = quantizeGrid(grid, threshold, palette, settings.dithering);
    EmitContext ctx;
    ctx.layer = settings.layer;
    ctx.startId = settings.startId;
    ctx.startGroup = settings.startGroup;
    ctx.cellSize = cellSize;
    ctx.cap = clampSetting(settings.maxObjects, 0, kHardImageObjects);
    return emitObjects(grid, indices, palette, settings.mergeRectangles, ctx, applyCap);
}

} // namespace

OperationResult ImageConverter::loadPpm(std::string_view bytes, RgbaImage& out) {
    if (bytes.size() > kMaxImageInputBytes) return OperationResult::failure("ppm: input exceeds size limit");
    PpmTokenReader reader{bytes, 0};
    std::string_view magic;
    if (!reader.nextToken(magic)) return OperationResult::failure("ppm: missing magic");
    if (magic != "P3" && magic != "P6") return OperationResult::failure("ppm: unsupported magic (expected P3 or P6)");
    int width = 0, height = 0, maxval = 0;
    if (!reader.nextInt(width) || !reader.nextInt(height) || !reader.nextInt(maxval)) {
        return OperationResult::failure("ppm: malformed header");
    }
    if (width <= 0 || height <= 0 || width > kMaxImageDimension || height > kMaxImageDimension) {
        return OperationResult::failure("ppm: dimensions out of range");
    }
    const std::uint64_t pixelCount = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    if (pixelCount > kMaxImagePixels) return OperationResult::failure("ppm: image exceeds pixel limit");
    if (maxval < 1 || maxval > 65535) return OperationResult::failure("ppm: maxval out of range");
    RgbaImage result;
    result.width = width;
    result.height = height;
    result.pixels.resize(static_cast<std::size_t>(pixelCount) * 4u);
    const std::uint64_t samples = pixelCount * 3u;
    if (magic == "P3") {
        for (std::uint64_t i = 0; i < samples; ++i) {
            int value = 0;
            if (!reader.nextInt(value) || value > maxval) return OperationResult::failure("ppm: malformed or out-of-range sample");
            const std::uint8_t channel = scaleChannel(static_cast<unsigned>(value), static_cast<unsigned>(maxval));
            const std::size_t pixel = static_cast<std::size_t>(i / 3u) * 4u;
            result.pixels[pixel + static_cast<std::size_t>(i % 3u)] = channel;
            if (i % 3u == 2u) result.pixels[pixel + 3u] = 255;
        }
    } else {
        if (reader.pos >= bytes.size() || !isAsciiSpace(bytes[reader.pos])) {
            return OperationResult::failure("ppm: missing whitespace after header");
        }
        const char ws = bytes[reader.pos++];
        if (ws == '\r' && reader.pos < bytes.size() && bytes[reader.pos] == '\n') ++reader.pos;
        const std::uint64_t bytesPerSample = maxval > 255 ? 2u : 1u;
        const std::uint64_t required = samples * bytesPerSample;
        if (required > bytes.size() - reader.pos) return OperationResult::failure("ppm: truncated binary raster");
        const auto* data = reinterpret_cast<const unsigned char*>(bytes.data() + reader.pos);
        for (std::uint64_t i = 0; i < samples; ++i) {
            unsigned value = 0;
            if (bytesPerSample == 1) {
                value = data[i];
            } else {
                value = (static_cast<unsigned>(data[i * 2u]) << 8) | static_cast<unsigned>(data[i * 2u + 1u]);
            }
            const std::uint8_t channel = scaleChannel(value, static_cast<unsigned>(maxval));
            const std::size_t pixel = static_cast<std::size_t>(i / 3u) * 4u;
            result.pixels[pixel + static_cast<std::size_t>(i % 3u)] = channel;
            if (i % 3u == 2u) result.pixels[pixel + 3u] = 255;
        }
    }
    out = std::move(result);
    return OperationResult::success();
}

OperationResult ImageConverter::loadBmp(std::string_view bytes, RgbaImage& out) {
    if (bytes.size() > kMaxImageInputBytes) return OperationResult::failure("bmp: input exceeds size limit");
    if (bytes.size() < 54) return OperationResult::failure("bmp: truncated header");
    if (bytes[0] != 'B' || bytes[1] != 'M') return OperationResult::failure("bmp: bad magic");
    const std::uint32_t pixelOffset = readU32Le(bytes, 10);
    const std::uint32_t dibSize = readU32Le(bytes, 14);
    if (dibSize < 40 || static_cast<std::uint64_t>(dibSize) + 14u > bytes.size()) {
        return OperationResult::failure("bmp: unsupported or truncated DIB header");
    }
    const std::uint32_t rawWidth = readU32Le(bytes, 18);
    const std::int32_t width = static_cast<std::int32_t>(rawWidth);
    const std::int32_t signedHeight = static_cast<std::int32_t>(readU32Le(bytes, 22));
    const std::uint16_t planes = readU16Le(bytes, 26);
    const std::uint16_t bpp = readU16Le(bytes, 28);
    const std::uint32_t compression = readU32Le(bytes, 30);
    if (planes != 1) return OperationResult::failure("bmp: invalid plane count");
    if (bpp != 24 && bpp != 32) return OperationResult::failure("bmp: only 24/32-bit BMP supported");
    if (compression != 0) return OperationResult::failure("bmp: only uncompressed BI_RGB supported");
    if (width <= 0 || width > kMaxImageDimension) return OperationResult::failure("bmp: width out of range");
    if (signedHeight == 0 || signedHeight == std::numeric_limits<std::int32_t>::min()) {
        return OperationResult::failure("bmp: height out of range");
    }
    const bool topDown = signedHeight < 0;
    const std::int64_t height64 = topDown ? -static_cast<std::int64_t>(signedHeight) : static_cast<std::int64_t>(signedHeight);
    if (height64 > kMaxImageDimension) return OperationResult::failure("bmp: height out of range");
    const int height = static_cast<int>(height64);
    const std::uint64_t pixelCount = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    if (pixelCount > kMaxImagePixels) return OperationResult::failure("bmp: image exceeds pixel limit");
    const std::uint64_t bytesPerPixel = bpp / 8u;
    const std::uint64_t stride = ((static_cast<std::uint64_t>(width) * bytesPerPixel + 3u) / 4u) * 4u;
    if (pixelOffset < 54u || pixelOffset >= bytes.size()) return OperationResult::failure("bmp: pixel offset out of range");
    const std::uint64_t required = stride * static_cast<std::uint64_t>(height);
    if (required > bytes.size() - pixelOffset) return OperationResult::failure("bmp: truncated pixel data");
    // Some writers emit 32-bit BI_RGB with an all-zero alpha channel meaning
    // "opaque"; honour stored alpha only when at least one pixel sets it.
    bool hasStoredAlpha = false;
    if (bpp == 32) {
        for (std::uint64_t row = 0; row < static_cast<std::uint64_t>(height) && !hasStoredAlpha; ++row) {
            const std::size_t rowStart = static_cast<std::size_t>(pixelOffset + row * stride);
            for (int x = 0; x < width; ++x) {
                if (bytes[rowStart + static_cast<std::size_t>(x) * 4u + 3u] != 0) {
                    hasStoredAlpha = true;
                    break;
                }
            }
        }
    }
    RgbaImage result;
    result.width = width;
    result.height = height;
    result.pixels.resize(static_cast<std::size_t>(pixelCount) * 4u);
    for (int y = 0; y < height; ++y) {
        const int srcRow = topDown ? y : (height - 1 - y);
        const std::size_t rowStart = static_cast<std::size_t>(pixelOffset + static_cast<std::uint64_t>(srcRow) * stride);
        for (int x = 0; x < width; ++x) {
            const std::size_t src = rowStart + static_cast<std::size_t>(x) * static_cast<std::size_t>(bytesPerPixel);
            const std::size_t dst = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4u;
            result.pixels[dst + 0] = static_cast<std::uint8_t>(bytes[src + 2]);
            result.pixels[dst + 1] = static_cast<std::uint8_t>(bytes[src + 1]);
            result.pixels[dst + 2] = static_cast<std::uint8_t>(bytes[src + 0]);
            result.pixels[dst + 3] = (bpp == 32 && hasStoredAlpha) ? static_cast<std::uint8_t>(bytes[src + 3]) : 255;
        }
    }
    out = std::move(result);
    return OperationResult::success();
}

OperationResult ImageConverter::loadImage(std::string_view bytes, RgbaImage& out) {
    if (bytes.size() >= 2 && bytes[0] == 'B' && bytes[1] == 'M') return loadBmp(bytes, out);
    if (bytes.size() >= 2 && bytes[0] == 'P' && (bytes[1] == '3' || bytes[1] == '6')) return loadPpm(bytes, out);
    return OperationResult::failure("image: unrecognised format (expected PPM P3/P6 or BMP)");
}

RgbImage ImageConverter::toRgb(const RgbaImage& image) {
    RgbImage result;
    if (!image.valid()) return result;
    result.width = image.width;
    result.height = image.height;
    const std::size_t pixels = static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    result.pixels.resize(pixels * 3u);
    for (std::size_t i = 0; i < pixels; ++i) {
        result.pixels[i * 3u + 0] = image.pixels[i * 4u + 0];
        result.pixels[i * 3u + 1] = image.pixels[i * 4u + 1];
        result.pixels[i * 3u + 2] = image.pixels[i * 4u + 2];
    }
    return result;
}

RgbaImage ImageConverter::toRgba(const RgbImage& image) {
    RgbaImage result;
    if (!image.valid()) return result;
    result.width = image.width;
    result.height = image.height;
    const std::size_t pixels = static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height);
    result.pixels.resize(pixels * 4u);
    for (std::size_t i = 0; i < pixels; ++i) {
        result.pixels[i * 4u + 0] = image.pixels[i * 3u + 0];
        result.pixels[i * 4u + 1] = image.pixels[i * 3u + 1];
        result.pixels[i * 4u + 2] = image.pixels[i * 3u + 2];
        result.pixels[i * 4u + 3] = 255;
    }
    return result;
}

std::vector<EditorObject> ImageConverter::convert(const RgbaImage& image, const ImageConversionSettings& settings) {
    return convertImpl(image, settings, true);
}

std::vector<EditorObject> ImageConverter::convert(const RgbImage& image, const ImageConversionSettings& settings) {
    return convert(toRgba(image), settings);
}

std::size_t ImageConverter::estimateObjectCost(const RgbaImage& image, const ImageConversionSettings& settings) {
    return convertImpl(image, settings, false).size();
}

std::size_t ImageConverter::estimateObjectCost(const RgbImage& image, const ImageConversionSettings& settings) {
    return estimateObjectCost(toRgba(image), settings);
}

} // namespace pulse::editor

