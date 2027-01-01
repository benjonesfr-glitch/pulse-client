#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "core/Types.hpp"

namespace pulse::editor {

// ---------------------------------------------------------------------------
// Shared editor primitives
// ---------------------------------------------------------------------------

struct Vec2 {
    double x = 0.0;
    double y = 0.0;

    bool operator==(const Vec2& other) const = default;
};

struct Rgb {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;

    bool operator==(const Rgb& other) const = default;
};

struct Rgba {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;

    bool operator==(const Rgba& other) const = default;
};

// One editor object. Coordinates and rotation are in world units / degrees.
// `groups` holds group IDs this object belongs to; `props` carries extra
// numeric attributes (colour channels, grid spans, ...).
struct EditorObject {
    int id = 0;
    double x = 0.0;
    double y = 0.0;
    double rotation = 0.0;
    double scaleX = 1.0;
    double scaleY = 1.0;
    int layer = 0;
    std::vector<int> groups;
    std::map<std::string, double> props;

    bool operator==(const EditorObject& other) const = default;
};

struct RgbImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels; // row-major RGB, width * height * 3 bytes

    bool valid() const {
        return width > 0 && height > 0
            && pixels.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 3u;
    }
};

struct RgbaImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels; // row-major RGBA, width * height * 4 bytes

    bool valid() const {
        return width > 0 && height > 0
            && pixels.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    }
};

// ---------------------------------------------------------------------------
// MathCurve — deterministic geometry helpers shared by generators and tools
// ---------------------------------------------------------------------------

struct MathCurve {
    static constexpr double kPi = 3.14159265358979323846;

    static double clamp01(double t);
    static double lerp(double a, double b, double t);
    static double degrees(double radians);
    static double radians(double degrees);
    // Wraps an angle in degrees into [-180, 180).
    static double normalizeDegrees(double degrees);
    // Heading of a tangent vector in degrees; zero vector yields 0.
    static double headingDegrees(Vec2 tangent);

    static Vec2 quadraticBezier(Vec2 p0, Vec2 p1, Vec2 p2, double t);
    static Vec2 cubicBezier(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, double t);
    static Vec2 quadraticBezierTangent(Vec2 p0, Vec2 p1, Vec2 p2, double t);
    static Vec2 cubicBezierTangent(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, double t);

    static Vec2 ellipsePoint(Vec2 center, double radiusX, double radiusY, double angleDegrees);
    static Vec2 spiralPoint(Vec2 center, double startRadius, double endRadius, double startAngleDegrees, double turns, double t);
    static Vec2 spiralTangent(Vec2 center, double startRadius, double endRadius, double startAngleDegrees, double turns, double t);
    static double waveValue(double baseY, double amplitude, double frequencyCycles, double phaseDegrees, double t);
    static double waveSlope(double amplitude, double frequencyCycles, double phaseDegrees, double t, double length);

    static std::vector<Vec2> sampleQuadratic(Vec2 p0, Vec2 p1, Vec2 p2, int segments);
    static std::vector<Vec2> sampleCubic(Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, int segments);
};

// ---------------------------------------------------------------------------
// StructureGenerator — procedural geometry, every output bounded by maxObjects
// ---------------------------------------------------------------------------

struct LineParams {
    Vec2 start{0.0, 0.0};
    Vec2 end{100.0, 0.0};
    int segments = 1; // >= 1; yields segments + 1 points
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct RectangleParams {
    double x = 0.0;
    double y = 0.0;
    double width = 100.0;
    double height = 100.0;
    bool filled = false;
    double spacing = 40.0; // grid step used when filled
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct CircleParams {
    Vec2 center{0.0, 0.0};
    double radius = 50.0;
    int segments = 24; // >= 3
    double startAngle = 0.0; // degrees
    bool closed = true; // closed: `segments` points; open: `segments + 1` with endpoint
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct QuadraticBezierParams {
    Vec2 start{0.0, 0.0};
    Vec2 control{50.0, 50.0};
    Vec2 end{100.0, 0.0};
    int segments = 16;
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct CubicBezierParams {
    Vec2 start{0.0, 0.0};
    Vec2 control1{33.0, 50.0};
    Vec2 control2{66.0, 50.0};
    Vec2 end{100.0, 0.0};
    int segments = 24;
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

// Generic Bezier: 3 control points -> quadratic, 4 -> cubic, anything else -> empty.
struct BezierParams {
    std::vector<Vec2> controlPoints;
    int segments = 24;
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct SpiralParams {
    Vec2 center{0.0, 0.0};
    double startRadius = 5.0;
    double endRadius = 80.0;
    double startAngle = 0.0; // degrees
    double turns = 3.0; // negative turns spin clockwise
    int segments = 64; // intervals; yields segments + 1 points
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct WaveformParams {
    double startX = 0.0;
    double startY = 0.0;
    double length = 200.0;
    double amplitude = 20.0;
    double frequency = 2.0; // cycles across `length`
    double phase = 0.0; // degrees
    int samples = 64; // intervals; yields samples + 1 points
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct GradientStripParams {
    double x = 0.0;
    double y = 0.0;
    double width = 200.0;
    double height = 40.0;
    Rgb startColor{255, 255, 255};
    Rgb endColor{0, 0, 0};
    int steps = 16;
    bool vertical = false; // false: gradient along +X, true: along +Y
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

struct DecorationParams {
    int count = 32;
    std::uint32_t seed = 1337;
    double minX = -100.0;
    double maxX = 100.0;
    double minY = -100.0;
    double maxY = 100.0;
    double minScale = 0.5;
    double maxScale = 1.5;
    double minRotation = 0.0;
    double maxRotation = 360.0;
    int layer = 0;
    int startId = 1;
    int maxObjects = 1024;
    std::vector<int> groups;
};

enum class MirrorAxis : std::uint8_t { Horizontal = 0, Vertical, Both };

struct StructureGenerator {
    static constexpr int kDefaultMaxObjects = 1024;
    static constexpr int kHardMaxObjects = 8192;

    static std::vector<EditorObject> line(const LineParams& params);
    static std::vector<EditorObject> rectangle(const RectangleParams& params);
    static std::vector<EditorObject> circle(const CircleParams& params);
    static std::vector<EditorObject> quadraticBezier(const QuadraticBezierParams& params);
    static std::vector<EditorObject> cubicBezier(const CubicBezierParams& params);
    static std::vector<EditorObject> bezier(const BezierParams& params);
    static std::vector<EditorObject> spiral(const SpiralParams& params);
    static std::vector<EditorObject> waveform(const WaveformParams& params);
    static std::vector<EditorObject> gradientStrip(const GradientStripParams& params);
    static std::vector<EditorObject> randomDecoration(const DecorationParams& params);

    // Symmetry helpers. Originals keep their IDs; copies receive fresh IDs
    // starting after the highest kept original ID. Total output <= maxObjects.
    static std::vector<EditorObject> mirrorHorizontal(const std::vector<EditorObject>& objects, double axisX,
                                                      int maxObjects = kDefaultMaxObjects);
    static std::vector<EditorObject> mirrorVertical(const std::vector<EditorObject>& objects, double axisY,
                                                    int maxObjects = kDefaultMaxObjects);
    static std::vector<EditorObject> mirrorBoth(const std::vector<EditorObject>& objects, double axisX, double axisY,
                                                int maxObjects = kDefaultMaxObjects);
    // Rotational symmetry: `copies` total instances including the original.
    static std::vector<EditorObject> symmetryRepeat(const std::vector<EditorObject>& objects, int copies,
                                                    Vec2 center = {}, int maxObjects = kDefaultMaxObjects);
};

// ---------------------------------------------------------------------------
// ImageConverter — PPM/BMP loading, deterministic quantisation, grid layout
// ---------------------------------------------------------------------------

struct ImageConversionSettings {
    // Maximum dimension (in grid cells) of the converted image. Images already
    // smaller than this are kept at native size. Clamped to [1, 256].
    int resolution = 64;
    // Palette budget for median-cut quantisation. Clamped to [1, 256].
    // Ignored when an explicit palette is supplied.
    int maxColors = 16;
    // Cells whose averaged alpha is below this value are dropped. Clamped to [0, 255].
    int transparencyThreshold = 128;
    // Hard cap on emitted EditorObjects. 0 emits nothing. Clamped to [0, 65536].
    int maxObjects = 1024;
    // Greedy horizontal-run / rectangle merging. When false every opaque cell
    // becomes its own object.
    bool mergeRectangles = true;
    // Floyd–Steinberg error diffusion against the chosen palette.
    bool dithering = false;
    // Optional explicit palette (order is preserved, capped at 256 entries).
    // Non-empty bypasses median-cut quantisation.
    std::vector<Rgb> palette;
    int layer = 0;
    int startId = 1;
    // When > 0 every emitted object belongs to this group; 0 emits no groups.
    int startGroup = 0;
    // World units per grid cell.
    double cellSize = 1.0;
};

// Loader for uncompressed PPM (P3/P6) and BMP (24/32-bit BI_RGB) byte buffers.
// All loaders validate bounds before reading and never resolve external data.
struct ImageConverter {
    static OperationResult loadPpm(std::string_view bytes, RgbaImage& out);
    static OperationResult loadBmp(std::string_view bytes, RgbaImage& out);
    // Sniffs the P3/P6/BMP magic and dispatches to the matching loader.
    static OperationResult loadImage(std::string_view bytes, RgbaImage& out);

    static RgbImage toRgb(const RgbaImage& image);
    static RgbaImage toRgba(const RgbImage& image);

    // Deterministic conversion. Output objects are cell-aligned rectangles
    // (x, y) top-left origin, scaleX/scaleY in world units, with props:
    // red, green, blue (0..255), colorIndex, gridX, gridY, cellsW, cellsH.
    // Emission stops once settings.maxObjects is reached.
    static std::vector<EditorObject> convert(const RgbaImage& image, const ImageConversionSettings& settings = {});
    static std::vector<EditorObject> convert(const RgbImage& image, const ImageConversionSettings& settings = {});

    // Number of objects conversion would emit without the maxObjects cap.
    static std::size_t estimateObjectCost(const RgbaImage& image, const ImageConversionSettings& settings = {});
    static std::size_t estimateObjectCost(const RgbImage& image, const ImageConversionSettings& settings = {});
};

using CreatorImageConverter = ImageConverter;

} // namespace pulse::editor

