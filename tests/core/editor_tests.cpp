#include "TestHarness.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "editor/Blueprint.hpp"
#include "editor/Creator.hpp"
#include "editor/EditorAnalysis.hpp"
#include "editor/SvgImport.hpp"

using namespace pulse;
using namespace pulse::editor;

// The shared harness streams values into failure messages; containers and
// EditorObject have no stream operator, so provide dedicated comparators that
// still report the failing expression and source line.
namespace pulse::test {

template <typename T, typename A>
inline void expectEq(const std::vector<T, A>& actual, const std::vector<T, A>& expected, const char* actualExpr,
                     const char* expectedExpr, const char* file, int line) {
    if (!(actual == expected)) {
        std::ostringstream message;
        message << "equality failed: " << actualExpr << " == " << expectedExpr << " (vector sizes " << actual.size()
                << " vs " << expected.size() << ") at " << file << ":" << line;
        throw Failure(message.str());
    }
}

inline void expectEq(const EditorObject& actual, const EditorObject& expected, const char* actualExpr,
                     const char* expectedExpr, const char* file, int line) {
    if (!(actual == expected)) {
        std::ostringstream message;
        message << "equality failed: " << actualExpr << " == " << expectedExpr << " (object id " << actual.id << " vs "
                << expected.id << ") at " << file << ":" << line;
        throw Failure(message.str());
    }
}

} // namespace pulse::test

namespace {

void expectVecNear(Vec2 actual, Vec2 expected, double eps) {
    PULSE_NEAR(actual.x, expected.x, eps);
    PULSE_NEAR(actual.y, expected.y, eps);
}

struct TempDir {
    std::filesystem::path path;

    explicit TempDir(const std::string& tag) {
        static int counter = 0;
        const auto ticks = std::chrono::steady_clock::now().time_since_epoch().count();
        path = std::filesystem::temp_directory_path()
            / ("pulse_editor_test_" + tag + "_" + std::to_string(ticks) + "_" + std::to_string(counter++));
        std::filesystem::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

void writeRawFile(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string readRawFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

RgbaImage makeImage(int width, int height, Rgba fill) {
    RgbaImage image;
    image.width = width;
    image.height = height;
    image.pixels.reserve(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u);
    for (int i = 0; i < width * height; ++i) {
        image.pixels.push_back(fill.r);
        image.pixels.push_back(fill.g);
        image.pixels.push_back(fill.b);
        image.pixels.push_back(fill.a);
    }
    return image;
}

void setPixel(RgbaImage& image, int x, int y, Rgba color) {
    const std::size_t offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width)
                                + static_cast<std::size_t>(x)) * 4u;
    image.pixels[offset + 0] = color.r;
    image.pixels[offset + 1] = color.g;
    image.pixels[offset + 2] = color.b;
    image.pixels[offset + 3] = color.a;
}

Rgba pixelAt(const RgbaImage& image, int x, int y) {
    const std::size_t offset = (static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width)
                                + static_cast<std::size_t>(x)) * 4u;
    return Rgba{image.pixels[offset + 0], image.pixels[offset + 1], image.pixels[offset + 2], image.pixels[offset + 3]};
}

void setU32(std::string& out, std::size_t offset, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) out[offset + static_cast<std::size_t>(i)] = static_cast<char>((value >> (8 * i)) & 0xFF);
}

// Builds an uncompressed BMP from top-down RGBA pixels (bpp 24 or 32).
std::string makeBmp(int width, int height, int bpp, const std::vector<Rgba>& topDown, bool topDownFlag) {
    const int bytesPerPixel = bpp / 8;
    const std::size_t stride = ((static_cast<std::size_t>(width) * static_cast<std::size_t>(bytesPerPixel) + 3u) / 4u) * 4u;
    std::string out(54u, '\0');
    out[0] = 'B';
    out[1] = 'M';
    setU32(out, 2, static_cast<std::uint32_t>(54u + stride * static_cast<std::size_t>(height)));
    setU32(out, 10, 54u);
    setU32(out, 14, 40u);
    setU32(out, 18, static_cast<std::uint32_t>(width));
    setU32(out, 22, static_cast<std::uint32_t>(topDownFlag ? -height : height));
    out[26] = 1;
    out[27] = 0;
    out[28] = static_cast<char>(bpp);
    out[29] = 0;
    setU32(out, 30, 0u);
    setU32(out, 34, static_cast<std::uint32_t>(stride * static_cast<std::size_t>(height)));
    for (int row = 0; row < height; ++row) {
        const int y = topDownFlag ? row : (height - 1 - row);
        std::string line(stride, '\0');
        for (int x = 0; x < width; ++x) {
            const Rgba& p = topDown[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)];
            const std::size_t at = static_cast<std::size_t>(x) * static_cast<std::size_t>(bytesPerPixel);
            line[at + 0] = static_cast<char>(p.b);
            line[at + 1] = static_cast<char>(p.g);
            line[at + 2] = static_cast<char>(p.r);
            if (bpp == 32) line[at + 3] = static_cast<char>(p.a);
        }
        out += line;
    }
    return out;
}

} // namespace

// ===========================================================================
// StructureGenerator / MathCurve
// ===========================================================================

PULSE_TEST(editor_generator_line_and_rectangle) {
    LineParams line;
    line.start = Vec2{0.0, 0.0};
    line.end = Vec2{100.0, 50.0};
    line.segments = 4;
    line.startId = 10;
    line.layer = 3;
    line.groups = {7, 8};
    const auto points = StructureGenerator::line(line);
    PULSE_EQ(points.size(), std::size_t{5});
    PULSE_EQ(points[0].id, 10);
    PULSE_EQ(points[4].id, 14);
    PULSE_EQ(points[0].layer, 3);
    PULSE_EQ(points[2].groups, (std::vector<int>{7, 8}));
    PULSE_NEAR(points[2].x, 50.0, 1e-9);
    PULSE_NEAR(points[2].y, 25.0, 1e-9);
    PULSE_NEAR(points[4].x, 100.0, 1e-9);
    PULSE_NEAR(points[4].y, 50.0, 1e-9);
    PULSE_NEAR(points[0].rotation, std::atan2(50.0, 100.0) * 180.0 / MathCurve::kPi, 1e-9);
    PULSE_EQ(StructureGenerator::line(line), points); // deterministic

    line.segments = 100;
    line.maxObjects = 7;
    PULSE_EQ(StructureGenerator::line(line).size(), std::size_t{7});
    line.maxObjects = 0;
    PULSE_CHECK(StructureGenerator::line(line).empty());
    line.maxObjects = -5;
    PULSE_CHECK(StructureGenerator::line(line).empty());

    RectangleParams rect;
    rect.x = 10.0;
    rect.y = 20.0;
    rect.width = 30.0;
    rect.height = 40.0;
    rect.startId = 5;
    const auto corners = StructureGenerator::rectangle(rect);
    PULSE_EQ(corners.size(), std::size_t{4});
    PULSE_NEAR(corners[0].x, 10.0, 1e-9);
    PULSE_NEAR(corners[0].y, 20.0, 1e-9);
    PULSE_NEAR(corners[1].x, 40.0, 1e-9);
    PULSE_NEAR(corners[1].y, 20.0, 1e-9);
    PULSE_NEAR(corners[2].x, 40.0, 1e-9);
    PULSE_NEAR(corners[2].y, 60.0, 1e-9);
    PULSE_NEAR(corners[3].x, 10.0, 1e-9);
    PULSE_NEAR(corners[3].y, 60.0, 1e-9);
    PULSE_EQ(corners[3].id, 8);

    rect.filled = true;
    rect.spacing = 20.0;
    const auto grid = StructureGenerator::rectangle(rect);
    PULSE_EQ(grid.size(), std::size_t{6}); // 2 cols (0,20) x 3 rows (0,20,40)
    PULSE_NEAR(grid[1].x, 30.0, 1e-9);
    PULSE_NEAR(grid[2].y, 40.0, 1e-9);
    PULSE_NEAR(grid[2].x, 10.0, 1e-9);
    PULSE_EQ(grid[2].id, 7);
    rect.maxObjects = 4;
    PULSE_EQ(StructureGenerator::rectangle(rect).size(), std::size_t{4});
    rect.maxObjects = 0;
    PULSE_CHECK(StructureGenerator::rectangle(rect).empty());
}

PULSE_TEST(editor_generator_circle_and_bezier) {
    CircleParams circle;
    circle.center = Vec2{0.0, 0.0};
    circle.radius = 10.0;
    circle.segments = 4;
    circle.closed = true;
    const auto ring = StructureGenerator::circle(circle);
    PULSE_EQ(ring.size(), std::size_t{4});
    expectVecNear(Vec2{ring[0].x, ring[0].y}, Vec2{10.0, 0.0}, 1e-9);
    expectVecNear(Vec2{ring[1].x, ring[1].y}, Vec2{0.0, 10.0}, 1e-9);
    expectVecNear(Vec2{ring[2].x, ring[2].y}, Vec2{-10.0, 0.0}, 1e-9);
    expectVecNear(Vec2{ring[3].x, ring[3].y}, Vec2{0.0, -10.0}, 1e-9);
    PULSE_NEAR(ring[0].rotation, 90.0, 1e-9);

    circle.closed = false;
    const auto open = StructureGenerator::circle(circle);
    PULSE_EQ(open.size(), std::size_t{5});
    expectVecNear(Vec2{open[4].x, open[4].y}, Vec2{10.0, 0.0}, 1e-9);
    circle.maxObjects = 3;
    PULSE_EQ(StructureGenerator::circle(circle).size(), std::size_t{3});

    QuadraticBezierParams q;
    q.start = Vec2{0.0, 0.0};
    q.control = Vec2{50.0, 100.0};
    q.end = Vec2{100.0, 0.0};
    q.segments = 4;
    q.startId = 20;
    const auto quad = StructureGenerator::quadraticBezier(q);
    PULSE_EQ(quad.size(), std::size_t{5});
    PULSE_EQ(quad[0].id, 20);
    expectVecNear(Vec2{quad[0].x, quad[0].y}, Vec2{0.0, 0.0}, 1e-9);
    expectVecNear(Vec2{quad[2].x, quad[2].y}, Vec2{50.0, 50.0}, 1e-9);
    expectVecNear(Vec2{quad[4].x, quad[4].y}, Vec2{100.0, 0.0}, 1e-9);
    expectVecNear(MathCurve::quadraticBezier(q.start, q.control, q.end, 0.25), Vec2{25.0, 37.5}, 1e-9);

    CubicBezierParams c;
    c.start = Vec2{0.0, 0.0};
    c.control1 = Vec2{0.0, 100.0};
    c.control2 = Vec2{100.0, 100.0};
    c.end = Vec2{100.0, 0.0};
    c.segments = 2;
    const auto cubic = StructureGenerator::cubicBezier(c);
    PULSE_EQ(cubic.size(), std::size_t{3});
    expectVecNear(Vec2{cubic[1].x, cubic[1].y}, Vec2{50.0, 75.0}, 1e-9);
    c.maxObjects = 2;
    PULSE_EQ(StructureGenerator::cubicBezier(c).size(), std::size_t{2});

    BezierParams generic;
    generic.controlPoints = {Vec2{0.0, 0.0}, Vec2{10.0, 10.0}, Vec2{20.0, 0.0}};
    generic.segments = 2;
    PULSE_EQ(StructureGenerator::bezier(generic).size(), std::size_t{3});
    generic.controlPoints.push_back(Vec2{30.0, 10.0});
    PULSE_EQ(StructureGenerator::bezier(generic).size(), std::size_t{3});
    generic.controlPoints = {Vec2{0.0, 0.0}, Vec2{1.0, 1.0}};
    PULSE_CHECK(StructureGenerator::bezier(generic).empty());

    PULSE_NEAR(MathCurve::normalizeDegrees(370.0), 10.0, 1e-9);
    PULSE_NEAR(MathCurve::normalizeDegrees(-370.0), -10.0, 1e-9);
    PULSE_NEAR(MathCurve::normalizeDegrees(180.0), -180.0, 1e-9);
    PULSE_NEAR(MathCurve::lerp(10.0, 20.0, 0.25), 12.5, 1e-12);
    PULSE_NEAR(MathCurve::clamp01(-2.0), 0.0, 1e-12);
    PULSE_NEAR(MathCurve::clamp01(2.0), 1.0, 1e-12);
}

PULSE_TEST(editor_generator_spiral_waveform_gradient) {
    SpiralParams spiral;
    spiral.center = Vec2{0.0, 0.0};
    spiral.startRadius = 10.0;
    spiral.endRadius = 10.0;
    spiral.startAngle = 0.0;
    spiral.turns = 1.0;
    spiral.segments = 4;
    const auto ring = StructureGenerator::spiral(spiral);
    PULSE_EQ(ring.size(), std::size_t{5});
    expectVecNear(Vec2{ring[0].x, ring[0].y}, Vec2{10.0, 0.0}, 1e-9);
    expectVecNear(Vec2{ring[1].x, ring[1].y}, Vec2{0.0, 10.0}, 1e-9);
    expectVecNear(Vec2{ring[2].x, ring[2].y}, Vec2{-10.0, 0.0}, 1e-9);
    expectVecNear(Vec2{ring[4].x, ring[4].y}, Vec2{10.0, 0.0}, 1e-9);
    spiral.segments = 100;
    spiral.maxObjects = 6;
    PULSE_EQ(StructureGenerator::spiral(spiral).size(), std::size_t{6});

    WaveformParams wave;
    wave.startX = 0.0;
    wave.startY = 10.0;
    wave.length = 100.0;
    wave.amplitude = 5.0;
    wave.frequency = 1.0;
    wave.phase = 0.0;
    wave.samples = 4;
    const auto samples = StructureGenerator::waveform(wave);
    PULSE_EQ(samples.size(), std::size_t{5});
    expectVecNear(Vec2{samples[0].x, samples[0].y}, Vec2{0.0, 10.0}, 1e-9);
    expectVecNear(Vec2{samples[1].x, samples[1].y}, Vec2{25.0, 15.0}, 1e-9);
    expectVecNear(Vec2{samples[2].x, samples[2].y}, Vec2{50.0, 10.0}, 1e-9);
    expectVecNear(Vec2{samples[3].x, samples[3].y}, Vec2{75.0, 5.0}, 1e-9);
    expectVecNear(Vec2{samples[4].x, samples[4].y}, Vec2{100.0, 10.0}, 1e-9);
    PULSE_NEAR(samples[1].rotation, 0.0, 1e-9); // crest -> horizontal tangent
    PULSE_CHECK(samples[0].rotation > 45.0 && samples[0].rotation < 90.0); // rising slope

    GradientStripParams strip;
    strip.x = 0.0;
    strip.y = 0.0;
    strip.width = 80.0;
    strip.height = 20.0;
    strip.startColor = Rgb{0, 0, 0};
    strip.endColor = Rgb{255, 128, 0};
    strip.steps = 5;
    strip.startId = 3;
    const auto bars = StructureGenerator::gradientStrip(strip);
    PULSE_EQ(bars.size(), std::size_t{5});
    PULSE_EQ(bars[0].id, 3);
    PULSE_NEAR(bars[0].props.at("red"), 0.0, 1e-9);
    PULSE_NEAR(bars[4].props.at("red"), 255.0, 1e-9);
    PULSE_NEAR(bars[4].props.at("green"), 128.0, 1e-9);
    PULSE_NEAR(bars[2].props.at("red"), 128.0, 1e-9); // 127.5 rounds up
    PULSE_NEAR(bars[2].props.at("green"), 64.0, 1e-9);
    PULSE_NEAR(bars[2].props.at("gradientT"), 0.5, 1e-12);
    PULSE_NEAR(bars[2].x, 32.0, 1e-9);
    PULSE_NEAR(bars[2].scaleX, 16.0, 1e-9);
    PULSE_NEAR(bars[2].scaleY, 20.0, 1e-9);
    strip.maxObjects = 2;
    PULSE_EQ(StructureGenerator::gradientStrip(strip).size(), std::size_t{2});
    // Truncation keeps t relative to the full step count.
    PULSE_NEAR(StructureGenerator::gradientStrip(strip)[1].props.at("gradientT"), 0.25, 1e-12);

    strip.vertical = true;
    strip.steps = 3;
    strip.width = 30.0;
    strip.height = 60.0;
    strip.maxObjects = 100;
    const auto column = StructureGenerator::gradientStrip(strip);
    PULSE_EQ(column.size(), std::size_t{3});
    PULSE_NEAR(column[1].x, 0.0, 1e-9);
    PULSE_NEAR(column[1].y, 20.0, 1e-9);
    PULSE_NEAR(column[1].scaleX, 30.0, 1e-9);
    PULSE_NEAR(column[1].scaleY, 20.0, 1e-9);
}

PULSE_TEST(editor_generator_decoration_and_symmetry) {
    DecorationParams deco;
    deco.count = 10;
    deco.seed = 42;
    deco.minX = -50.0;
    deco.maxX = 50.0;
    deco.minY = -25.0;
    deco.maxY = 25.0;
    deco.minScale = 0.5;
    deco.maxScale = 2.0;
    deco.minRotation = -180.0;
    deco.maxRotation = 180.0;
    deco.startId = 100;
    deco.layer = 4;
    deco.groups = {9};
    deco.maxObjects = 6;
    const auto first = StructureGenerator::randomDecoration(deco);
    PULSE_EQ(first.size(), std::size_t{6});
    PULSE_EQ(first[0].id, 100);
    PULSE_EQ(first[5].id, 105);
    PULSE_EQ(first[0].layer, 4);
    PULSE_EQ(first[0].groups, (std::vector<int>{9}));
    for (const auto& object : first) {
        PULSE_CHECK(object.x >= -50.0 && object.x <= 50.0);
        PULSE_CHECK(object.y >= -25.0 && object.y <= 25.0);
        PULSE_CHECK(object.scaleX >= 0.5 && object.scaleX <= 2.0);
        PULSE_CHECK(object.rotation >= -180.0 && object.rotation <= 180.0);
    }
    // Same seed reproduces; truncation is a prefix of the untruncated run.
    deco.maxObjects = 100;
    const auto fullA = StructureGenerator::randomDecoration(deco);
    const auto fullB = StructureGenerator::randomDecoration(deco);
    PULSE_EQ(fullA.size(), std::size_t{10});
    PULSE_EQ(fullA, fullB);
    for (std::size_t i = 0; i < first.size(); ++i) PULSE_EQ(first[i], fullA[i]);
    deco.seed = 43;
    const auto other = StructureGenerator::randomDecoration(deco);
    PULSE_CHECK(other != fullA);
    deco.count = 1000;
    deco.maxObjects = 12;
    PULSE_EQ(StructureGenerator::randomDecoration(deco).size(), std::size_t{12});

    EditorObject base;
    base.id = 5;
    base.x = 10.0;
    base.y = 3.0;
    base.rotation = 30.0;
    base.scaleX = 2.0;
    base.scaleY = 1.0;
    base.props["tag"] = 7.0;
    const std::vector<EditorObject> seed{base};

    const auto h = StructureGenerator::mirrorHorizontal(seed, 0.0);
    PULSE_EQ(h.size(), std::size_t{2});
    PULSE_EQ(h[0], base);
    PULSE_EQ(h[1].id, 6);
    PULSE_NEAR(h[1].x, -10.0, 1e-9);
    PULSE_NEAR(h[1].y, 3.0, 1e-9);
    PULSE_NEAR(h[1].rotation, -30.0, 1e-9);
    PULSE_NEAR(h[1].scaleX, -2.0, 1e-9);
    PULSE_NEAR(h[1].scaleY, 1.0, 1e-9);
    PULSE_CHECK(h[1].props == base.props);

    const auto v = StructureGenerator::mirrorVertical(seed, 0.0);
    PULSE_EQ(v.size(), std::size_t{2});
    PULSE_NEAR(v[1].x, 10.0, 1e-9);
    PULSE_NEAR(v[1].y, -3.0, 1e-9);
    PULSE_NEAR(v[1].rotation, -30.0, 1e-9);
    PULSE_NEAR(v[1].scaleX, 2.0, 1e-9);
    PULSE_NEAR(v[1].scaleY, -1.0, 1e-9);

    const auto both = StructureGenerator::mirrorBoth(seed, 0.0, 0.0);
    PULSE_EQ(both.size(), std::size_t{4});
    PULSE_EQ(both[3].id, 8);
    PULSE_NEAR(both[3].x, -10.0, 1e-9);
    PULSE_NEAR(both[3].y, -3.0, 1e-9);
    PULSE_NEAR(both[3].rotation, 30.0, 1e-9);
    PULSE_NEAR(both[3].scaleX, -2.0, 1e-9);
    PULSE_NEAR(both[3].scaleY, -1.0, 1e-9);
    PULSE_EQ(StructureGenerator::mirrorBoth(seed, 0.0, 0.0, 3).size(), std::size_t{3});
    PULSE_EQ(StructureGenerator::mirrorHorizontal(seed, 0.0, 1).size(), std::size_t{1});

    EditorObject spoke;
    spoke.id = 1;
    spoke.x = 10.0;
    spoke.y = 0.0;
    const auto ring = StructureGenerator::symmetryRepeat({spoke}, 4, Vec2{0.0, 0.0});
    PULSE_EQ(ring.size(), std::size_t{4});
    PULSE_EQ(ring[0].id, 1);
    PULSE_EQ(ring[1].id, 2);
    PULSE_NEAR(ring[1].x, 0.0, 1e-9);
    PULSE_NEAR(ring[1].y, 10.0, 1e-9);
    PULSE_NEAR(ring[1].rotation, 90.0, 1e-9);
    PULSE_NEAR(ring[2].x, -10.0, 1e-9);
    PULSE_NEAR(ring[3].y, -10.0, 1e-9);
    PULSE_NEAR(ring[3].rotation, -90.0, 1e-9);
    PULSE_EQ(StructureGenerator::symmetryRepeat({spoke}, 10, Vec2{0.0, 0.0}, 7).size(), std::size_t{7});
    PULSE_EQ(StructureGenerator::symmetryRepeat({spoke}, 10, Vec2{0.0, 0.0}, 0).size(), std::size_t{0});
    PULSE_EQ(StructureGenerator::symmetryRepeat({spoke}, 1, Vec2{0.0, 0.0}).size(), std::size_t{1});
}

// ===========================================================================
// ImageConverter
// ===========================================================================

PULSE_TEST(editor_image_loaders_ppm_and_bmp) {
    RgbaImage image;
    std::string p3 = "P3\n# sample comment\n2 2\n255\n255 0 0  0 255 0\n0 0 255  255 255 255\n";
    PULSE_CHECK(ImageConverter::loadPpm(p3, image).ok);
    PULSE_EQ(image.width, 2);
    PULSE_EQ(image.height, 2);
    PULSE_CHECK(image.valid());
    PULSE_CHECK(pixelAt(image, 0, 0) == (Rgba{255, 0, 0, 255}));
    PULSE_CHECK(pixelAt(image, 1, 0) == (Rgba{0, 255, 0, 255}));
    PULSE_CHECK(pixelAt(image, 0, 1) == (Rgba{0, 0, 255, 255}));
    PULSE_CHECK(pixelAt(image, 1, 1) == (Rgba{255, 255, 255, 255}));

    std::string p6 = "P6\n2 1\n255\n";
    p6.push_back(static_cast<char>(255));
    p6.push_back(static_cast<char>(0));
    p6.push_back(static_cast<char>(0));
    p6.push_back(static_cast<char>(0));
    p6.push_back(static_cast<char>(0));
    p6.push_back(static_cast<char>(255));
    PULSE_CHECK(ImageConverter::loadPpm(p6, image).ok);
    PULSE_EQ(image.width, 2);
    PULSE_CHECK(pixelAt(image, 0, 0) == (Rgba{255, 0, 0, 255}));
    PULSE_CHECK(pixelAt(image, 1, 0) == (Rgba{0, 0, 255, 255}));

    std::string p6low = "P6\r\n1 1\r\n15\r\n";
    p6low.push_back(static_cast<char>(15));
    p6low.push_back(static_cast<char>(0));
    p6low.push_back(static_cast<char>(7));
    PULSE_CHECK(ImageConverter::loadPpm(p6low, image).ok);
    PULSE_CHECK(pixelAt(image, 0, 0) == (Rgba{255, 0, 119, 255}));

    std::string p6deep = "P6\n1 1\n1000\n";
    const unsigned samples[3] = {1000u, 0u, 500u};
    for (unsigned value : samples) {
        p6deep.push_back(static_cast<char>((value >> 8) & 0xFF));
        p6deep.push_back(static_cast<char>(value & 0xFF));
    }
    PULSE_CHECK(ImageConverter::loadPpm(p6deep, image).ok);
    PULSE_CHECK(pixelAt(image, 0, 0) == (Rgba{255, 0, 128, 255}));

    std::string truncated = "P6\n2 2\n255\nabc";
    PULSE_CHECK(!ImageConverter::loadPpm(truncated, image).ok);
    PULSE_CHECK(!ImageConverter::loadPpm("P2\n1 1\n255\n0 0 0\n", image).ok);
    PULSE_CHECK(!ImageConverter::loadPpm("P3\n0 1\n255\n", image).ok);
    PULSE_CHECK(!ImageConverter::loadPpm("P3\n1 1\n255\n300 0 0\n", image).ok);
    PULSE_CHECK(!ImageConverter::loadPpm("P3\n1 1\n255\n1 2\n", image).ok);
    PULSE_CHECK(!ImageConverter::loadPpm("", image).ok);

    // 24-bit bottom-up BMP, 2x2.
    std::vector<Rgba> pixels = {
        Rgba{0, 0, 255, 255}, Rgba{255, 255, 255, 255}, // top row
        Rgba{255, 0, 0, 255}, Rgba{0, 255, 0, 255},     // bottom row
    };
    const std::string bmp24 = makeBmp(2, 2, 24, pixels, false);
    PULSE_CHECK(ImageConverter::loadBmp(bmp24, image).ok);
    PULSE_EQ(image.width, 2);
    PULSE_EQ(image.height, 2);
    PULSE_CHECK(pixelAt(image, 0, 0) == pixels[0]);
    PULSE_CHECK(pixelAt(image, 1, 0) == pixels[1]);
    PULSE_CHECK(pixelAt(image, 0, 1) == pixels[2]);
    PULSE_CHECK(pixelAt(image, 1, 1) == pixels[3]);

    // 32-bit top-down BMP honours stored alpha.
    std::vector<Rgba> alphaPixels = {Rgba{10, 20, 30, 128}, Rgba{40, 50, 60, 0}};
    const std::string bmp32 = makeBmp(2, 1, 32, alphaPixels, true);
    PULSE_CHECK(ImageConverter::loadBmp(bmp32, image).ok);
    PULSE_CHECK(pixelAt(image, 0, 0) == (Rgba{10, 20, 30, 128}));
    PULSE_CHECK(pixelAt(image, 1, 0) == (Rgba{40, 50, 60, 0}));

    // All-zero alpha in 32-bit BI_RGB means opaque.
    std::vector<Rgba> zeroAlpha = {Rgba{1, 2, 3, 0}, Rgba{4, 5, 6, 0}};
    const std::string bmp32opaque = makeBmp(2, 1, 32, zeroAlpha, true);
    PULSE_CHECK(ImageConverter::loadBmp(bmp32opaque, image).ok);
    PULSE_CHECK(pixelAt(image, 0, 0) == (Rgba{1, 2, 3, 255}));
    PULSE_CHECK(pixelAt(image, 1, 0) == (Rgba{4, 5, 6, 255}));

    // loadImage sniffs formats.
    PULSE_CHECK(ImageConverter::loadImage(p6, image).ok);
    PULSE_CHECK(ImageConverter::loadImage(bmp24, image).ok);
    PULSE_CHECK(!ImageConverter::loadImage("GIF89a", image).ok);
    PULSE_CHECK(!ImageConverter::loadBmp("BMshort", image).ok);
    std::string badBmp = bmp24;
    badBmp[28] = 8; // 8-bit not supported
    PULSE_CHECK(!ImageConverter::loadBmp(badBmp, image).ok);
    std::string compressed = makeBmp(2, 2, 24, pixels, false);
    compressed[30] = 1; // BI_RLE8
    PULSE_CHECK(!ImageConverter::loadBmp(compressed, image).ok);
    PULSE_CHECK(!ImageConverter::loadBmp(bmp24.substr(0, bmp24.size() - 2), image).ok);

    // Rgb/Rgba conversions.
    RgbaImage rgba;
    rgba.width = 2;
    rgba.height = 1;
    rgba.pixels = {1, 2, 3, 4, 5, 6, 7, 8};
    const RgbImage rgb = ImageConverter::toRgb(rgba);
    PULSE_CHECK(rgb.valid());
    PULSE_EQ(rgb.pixels, (std::vector<std::uint8_t>{1, 2, 3, 5, 6, 7}));
    const RgbaImage round = ImageConverter::toRgba(rgb);
    PULSE_CHECK(round.valid());
    PULSE_EQ(round.pixels, (std::vector<std::uint8_t>{1, 2, 3, 255, 5, 6, 7, 255}));
}

PULSE_TEST(editor_image_conversion_quantize_and_merge) {
    // 4x4: quadrants red / green / blue / white, plus one transparent hole.
    RgbaImage image = makeImage(4, 4, Rgba{250, 10, 10, 255});
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            if (x < 2 && y < 2) setPixel(image, x, y, Rgba{250, 10, 10, 255});
            else if (x >= 2 && y < 2) setPixel(image, x, y, Rgba{10, 250, 10, 255});
            else if (x < 2 && y >= 2) setPixel(image, x, y, Rgba{10, 10, 250, 255});
            else setPixel(image, x, y, Rgba{250, 250, 250, 255});
        }
    }
    setPixel(image, 3, 3, Rgba{0, 0, 0, 0}); // transparent corner cell

    ImageConversionSettings merged;
    merged.maxColors = 4;
    merged.maxObjects = 1000;
    merged.mergeRectangles = true;
    merged.startId = 10;
    merged.cellSize = 4.0;
    const auto mergedObjects = ImageConverter::convert(image, merged);
    // Greedy widest-run + extend-down: red 2x2, green 2x2, blue 2x2, white 2x1,
    // and the leftover white cell beside the transparent corner (1x1) = 5.
    PULSE_EQ(mergedObjects.size(), std::size_t{5});
    PULSE_EQ(mergedObjects[0].id, 10);
    PULSE_EQ(mergedObjects[0].x, 0.0);
    PULSE_EQ(mergedObjects[0].y, 0.0);
    PULSE_EQ(mergedObjects[0].scaleX, 8.0);
    PULSE_EQ(mergedObjects[0].scaleY, 8.0);
    PULSE_EQ(mergedObjects[0].props.at("cellsW"), 2.0);
    PULSE_EQ(mergedObjects[0].props.at("cellsH"), 2.0);
    PULSE_EQ(mergedObjects[1].scaleX, 8.0);
    PULSE_EQ(mergedObjects[1].scaleY, 8.0);
    PULSE_EQ(mergedObjects[2].x, 0.0);
    PULSE_EQ(mergedObjects[2].y, 8.0);
    PULSE_EQ(mergedObjects[2].scaleX, 8.0);
    PULSE_EQ(mergedObjects[2].scaleY, 8.0);
    PULSE_EQ(mergedObjects[3].x, 8.0);
    PULSE_EQ(mergedObjects[3].y, 8.0);
    PULSE_EQ(mergedObjects[3].props.at("cellsW"), 2.0);
    PULSE_EQ(mergedObjects[3].props.at("cellsH"), 1.0);
    PULSE_EQ(mergedObjects[4].x, 8.0);
    PULSE_EQ(mergedObjects[4].y, 12.0);
    PULSE_EQ(mergedObjects[4].props.at("cellsW"), 1.0);
    PULSE_EQ(mergedObjects[4].props.at("cellsH"), 1.0);
    for (const auto& object : mergedObjects) {
        PULSE_CHECK(object.props.at("colorIndex") >= 0.0 && object.props.at("colorIndex") < 4.0);
    }
    // Transparent cell dropped.
    for (const auto& object : mergedObjects) {
        PULSE_CHECK(!(object.props.at("gridX") == 3.0 && object.props.at("gridY") == 3.0));
    }

    ImageConversionSettings perCell = merged;
    perCell.mergeRectangles = false;
    const auto cells = ImageConverter::convert(image, perCell);
    PULSE_EQ(cells.size(), std::size_t{15});
    for (const auto& object : cells) {
        PULSE_EQ(object.scaleX, 4.0);
        PULSE_EQ(object.scaleY, 4.0);
    }
    PULSE_CHECK(mergedObjects.size() < cells.size());

    // Deterministic output across calls.
    PULSE_EQ(ImageConverter::convert(image, merged), mergedObjects);

    // Quantisation budget: 8 distinct grays collapse to <= 2 palette entries.
    RgbaImage grays = makeImage(8, 1, Rgba{0, 0, 0, 255});
    for (int x = 0; x < 8; ++x) {
        const auto v = static_cast<std::uint8_t>(x * 32 + 5);
        setPixel(grays, x, 0, Rgba{v, v, v, 255});
    }
    ImageConversionSettings budget;
    budget.maxColors = 2;
    budget.maxObjects = 64;
    budget.mergeRectangles = false;
    const auto quantized = ImageConverter::convert(grays, budget);
    PULSE_EQ(quantized.size(), std::size_t{8});
    std::set<double> indexes;
    for (const auto& object : quantized) indexes.insert(object.props.at("colorIndex"));
    PULSE_CHECK(indexes.size() <= 2u);
    const auto quantizedAgain = ImageConverter::convert(grays, budget);
    PULSE_EQ(quantized, quantizedAgain);

    // Explicit palette bypasses median cut and preserves order.
    ImageConversionSettings explicitPalette = budget;
    explicitPalette.maxColors = 1;
    explicitPalette.palette = {Rgb{0, 0, 0}, Rgb{255, 255, 255}};
    const auto paletted = ImageConverter::convert(grays, explicitPalette);
    PULSE_EQ(paletted.size(), std::size_t{8});
    PULSE_EQ(paletted[0].props.at("colorIndex"), 0.0);
    PULSE_EQ(paletted[0].props.at("red"), 0.0);
    PULSE_EQ(paletted[7].props.at("colorIndex"), 1.0);
    PULSE_EQ(paletted[7].props.at("red"), 255.0);

    // Dithering is deterministic and still honours the palette.
    ImageConversionSettings dithered = merged;
    dithered.dithering = true;
    dithered.mergeRectangles = false;
    const auto ditherA = ImageConverter::convert(image, dithered);
    const auto ditherB = ImageConverter::convert(image, dithered);
    PULSE_EQ(ditherA, ditherB);
    PULSE_EQ(ditherA.size(), std::size_t{15});

    // maxObjects cap enforced for both merge modes.
    ImageConversionSettings capped = merged;
    capped.maxObjects = 2;
    PULSE_EQ(ImageConverter::convert(image, capped).size(), std::size_t{2});
    capped.maxObjects = 0;
    PULSE_CHECK(ImageConverter::convert(image, capped).empty());

    // Transparency threshold: alpha 128 passes at 128, fails at 129.
    RgbaImage alpha = makeImage(2, 1, Rgba{10, 20, 30, 128});
    setPixel(alpha, 1, 0, Rgba{10, 20, 30, 200});
    ImageConversionSettings threshold;
    threshold.maxObjects = 10;
    threshold.mergeRectangles = false;
    threshold.transparencyThreshold = 128;
    PULSE_EQ(ImageConverter::convert(alpha, threshold).size(), std::size_t{2});
    threshold.transparencyThreshold = 129;
    const auto filtered = ImageConverter::convert(alpha, threshold);
    PULSE_EQ(filtered.size(), std::size_t{1});
    PULSE_EQ(filtered[0].props.at("gridX"), 1.0);

    // Downscaling by max dimension (resolution).
    RgbaImage big = makeImage(8, 4, Rgba{255, 0, 0, 255});
    ImageConversionSettings small;
    small.resolution = 4;
    small.maxObjects = 100;
    small.mergeRectangles = true;
    const auto scaled = ImageConverter::convert(big, small);
    PULSE_EQ(scaled.size(), std::size_t{1});
    PULSE_NEAR(scaled[0].props.at("cellsW"), 4.0, 1e-9);
    PULSE_NEAR(scaled[0].props.at("cellsH"), 2.0, 1e-9);

    // estimateObjectCost ignores maxObjects but applies merging.
    ImageConversionSettings estimate = merged;
    estimate.maxObjects = 1;
    PULSE_EQ(ImageConverter::estimateObjectCost(image, estimate), std::size_t{5});
    estimate.mergeRectangles = false;
    PULSE_EQ(ImageConverter::estimateObjectCost(image, estimate), std::size_t{15});
    const RgbImage rgb = ImageConverter::toRgb(image);
    PULSE_EQ(ImageConverter::estimateObjectCost(rgb, estimate), std::size_t{16}); // alpha lost, corner opaque
    PULSE_CHECK(ImageConverter::convert(RgbaImage{}, merged).empty());
    ImageConversionSettings layerSettings = merged;
    layerSettings.layer = 2;
    layerSettings.startGroup = 5;
    const auto layered = ImageConverter::convert(image, layerSettings);
    PULSE_EQ(layered[0].layer, 2);
    PULSE_EQ(layered[0].groups, (std::vector<int>{5}));
}

// ===========================================================================
// SvgImport
// ===========================================================================

PULSE_TEST(editor_svg_shapes_and_viewbox) {
    const std::string svg = R"SVG(<?xml version="1.0"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 50" width="200" height="100">
  <!-- shapes -->
  <rect x="10" y="10" width="20" height="10"/>
  <circle cx="50" cy="25" r="5"/>
  <ellipse cx="50" cy="25" rx="10" ry="5"/>
  <line x1="0" y1="0" x2="100" y2="50"/>
  <polyline points="0,0 10,10 20,0"/>
  <polygon points="0,0 10,0 10,10"/>
  <path d="M 0 0 L 10 0 H 20 V 10 Z"/>
</svg>)SVG";
    SvgImportSettings settings;
    settings.startId = 100;
    settings.startGroup = 3;
    settings.layer = 2;
    settings.curveSegments = 4;
    SvgImportResult result;
    const OperationResult status = SvgImport::parse(svg, settings, result);
    PULSE_CHECK(status.ok);
    PULSE_EQ(result.viewBoxX, 0.0);
    PULSE_EQ(result.viewBoxY, 0.0);
    PULSE_EQ(result.viewBoxWidth, 100.0);
    PULSE_EQ(result.viewBoxHeight, 50.0);
    PULSE_EQ(result.viewportWidth, 200.0);
    PULSE_EQ(result.viewportHeight, 100.0);
    PULSE_EQ(result.truncated, false);
    PULSE_EQ(result.truncatedObjects, 0);
    PULSE_EQ(result.skippedElements, 0);
    // rect 4 + circle 4 + ellipse 4 + line 2 + polyline 3 + polygon 3 + path 5 (Z closes back to start)
    PULSE_EQ(result.objects.size(), std::size_t{4 + 4 + 4 + 2 + 3 + 3 + 5});
    PULSE_EQ(result.objects[0].id, 100);
    PULSE_EQ(result.objects.back().id, 100 + static_cast<int>(result.objects.size()) - 1);
    PULSE_EQ(result.objects[0].layer, 2);
    PULSE_EQ(result.objects[0].groups, (std::vector<int>{3}));
    PULSE_EQ(result.objects[0].rotation, 0.0);
    PULSE_EQ(result.objects[0].scaleX, 1.0);
    // viewBox scaling 2x.
    PULSE_EQ(result.objects[0].x, 20.0);
    PULSE_EQ(result.objects[0].y, 20.0);
    PULSE_EQ(result.objects[1].x, 60.0);
    PULSE_EQ(result.objects[1].y, 20.0);
    PULSE_EQ(result.objects[0].props.at("svgShape"), static_cast<double>(SvgImport::kShapeRect));
    // line ends at viewBox corner.
    PULSE_EQ(result.objects[12].x, 0.0);
    PULSE_EQ(result.objects[13].x, 200.0);
    PULSE_EQ(result.objects[13].y, 100.0);
    // circle first point at angle 0 -> cx + r.
    PULSE_EQ(result.objects[4].x, (50.0 + 5.0) * 2.0);
    PULSE_EQ(result.objects[4].y, 25.0 * 2.0);
    PULSE_EQ(result.objects[4].props.at("svgShape"), static_cast<double>(SvgImport::kShapeCircle));
    PULSE_EQ(result.objects[8].props.at("svgShape"), static_cast<double>(SvgImport::kShapeEllipse));
    // path vertices after viewBox scale.
    const std::size_t pathStart = 4 + 4 + 4 + 2 + 3 + 3;
    PULSE_EQ(result.objects[pathStart + 0].x, 0.0);
    PULSE_EQ(result.objects[pathStart + 1].x, 20.0);
    PULSE_EQ(result.objects[pathStart + 2].x, 40.0);
    PULSE_EQ(result.objects[pathStart + 2].y, 0.0);
    PULSE_EQ(result.objects[pathStart + 3].x, 40.0);
    PULSE_EQ(result.objects[pathStart + 3].y, 20.0);
    PULSE_EQ(result.objects[pathStart + 4].x, 0.0); // Z closes the subpath
    PULSE_EQ(result.objects[pathStart + 4].y, 0.0);
    PULSE_EQ(result.objects[pathStart + 0].props.at("svgShape"), static_cast<double>(SvgImport::kShapePath));

    // Relative path commands with lowercase m/l/h/v and implicit lineto pairs.
    SvgImportResult relative;
    const OperationResult relStatus = SvgImport::parse(
        "<svg width=\"100\" height=\"100\"><path d=\"m 10 10 l 10 0 h 5 v 5 z\"/></svg>", relative);
    PULSE_CHECK(relStatus.ok);
    PULSE_EQ(relative.objects.size(), std::size_t{5});
    PULSE_EQ(relative.objects[0].x, 10.0);
    PULSE_EQ(relative.objects[0].y, 10.0);
    PULSE_EQ(relative.objects[1].x, 20.0);
    PULSE_EQ(relative.objects[1].y, 10.0);
    PULSE_EQ(relative.objects[2].x, 25.0);
    PULSE_EQ(relative.objects[2].y, 10.0);
    PULSE_EQ(relative.objects[3].x, 25.0);
    PULSE_EQ(relative.objects[3].y, 15.0);
    PULSE_EQ(relative.objects[4].x, 10.0); // implicit close
    PULSE_EQ(relative.objects[4].y, 10.0);

    // Z when already at the subpath start emits no duplicate vertex.
    SvgImportResult alreadyClosed;
    PULSE_CHECK(SvgImport::parse("<svg width=\"10\" height=\"10\"><path d=\"M 2 2 L 8 2 L 8 8 Z M 1 1 Z\"/></svg>", alreadyClosed).ok);
    PULSE_EQ(alreadyClosed.objects.size(), std::size_t{5});
    PULSE_EQ(alreadyClosed.objects[3].x, 2.0);
    PULSE_EQ(alreadyClosed.objects[4].x, 1.0); // second subpath start
    alreadyClosed = SvgImportResult{};
    PULSE_CHECK(SvgImport::parse("<svg width=\"10\" height=\"10\"><path d=\"M 2 2 Z\"/></svg>", alreadyClosed).ok);
    PULSE_EQ(alreadyClosed.objects.size(), std::size_t{1});

    // Extra coordinate pairs after M become implicit L; after m become l.
    SvgImportResult implicit;
    PULSE_CHECK(SvgImport::parse("<svg width=\"50\" height=\"50\"><path d=\"M 5 5 15 5 15 15\"/></svg>", implicit).ok);
    PULSE_EQ(implicit.objects.size(), std::size_t{3});
    PULSE_EQ(implicit.objects[2].x, 15.0);
    PULSE_EQ(implicit.objects[2].y, 15.0);
}

PULSE_TEST(editor_svg_transforms_and_default_viewport) {
    const std::string svg = R"SVG(<svg width="200" height="100">
  <g transform="translate(10,20) scale(2)">
    <rect x="1" y="1" width="2" height="3"/>
    <g transform="rotate(90)">
      <line x1="0" y1="0" x2="10" y2="0"/>
    </g>
  </g>
  <rect transform="matrix(1 0 0 1 5 5)" x="0" y="0" width="1" height="1"/>
</svg>)SVG";
    SvgImportResult result;
    PULSE_CHECK(SvgImport::parse(svg, result).ok);
    PULSE_EQ(result.objects.size(), std::size_t{4 + 2 + 4});
    PULSE_EQ(result.viewportWidth, 200.0);
    PULSE_EQ(result.viewportHeight, 100.0);
    PULSE_EQ(result.viewBoxWidth, 200.0);
    PULSE_EQ(result.viewBoxHeight, 100.0);
    // translate then scale: local (1,1) -> (2,2) -> (12,22); rect 2x3 -> 4x6.
    PULSE_EQ(result.objects[0].x, 12.0);
    PULSE_EQ(result.objects[0].y, 22.0);
    PULSE_EQ(result.objects[1].x, 16.0);
    PULSE_EQ(result.objects[1].y, 22.0);
    PULSE_EQ(result.objects[2].x, 16.0);
    PULSE_EQ(result.objects[2].y, 28.0);
    PULSE_EQ(result.objects[3].x, 12.0);
    PULSE_EQ(result.objects[3].y, 28.0);
    // rotate(90): (10,0) -> (0,10); nested matrix = translate*scale*rotate.
    PULSE_EQ(result.objects[4].x, 10.0);
    PULSE_EQ(result.objects[4].y, 20.0);
    PULSE_NEAR(result.objects[5].x, 10.0, 1e-9);
    PULSE_NEAR(result.objects[5].y, 40.0, 1e-9);
    // matrix translate 5.
    PULSE_EQ(result.objects[6].x, 5.0);
    PULSE_EQ(result.objects[6].y, 5.0);

    // applyTransforms=false ignores transforms but still maps viewBox.
    SvgImportSettings flat;
    flat.applyTransforms = false;
    SvgImportResult untransformed;
    const std::string mapped = "<svg viewBox=\"10 20 100 50\" width=\"200\" height=\"100\">"
                               "<g transform=\"translate(1000,1000)\"><rect x=\"10\" y=\"20\" width=\"10\" height=\"10\"/></g></svg>";
    PULSE_CHECK(SvgImport::parse(mapped, flat, untransformed).ok);
    PULSE_EQ(untransformed.objects.size(), std::size_t{4});
    PULSE_EQ(untransformed.objects[0].x, 0.0);
    PULSE_EQ(untransformed.objects[0].y, 0.0);
    PULSE_EQ(untransformed.objects[2].x, 20.0);
    PULSE_EQ(untransformed.objects[2].y, 20.0);

    // ViewBox only: viewport defaults to viewBox dimensions.
    SvgImportResult vbOnly;
    PULSE_CHECK(SvgImport::parse("<svg viewBox=\"5 5 50 25\"><rect x=\"5\" y=\"5\" width=\"5\" height=\"5\"/></svg>", vbOnly).ok);
    PULSE_EQ(vbOnly.viewportWidth, 50.0);
    PULSE_EQ(vbOnly.viewportHeight, 25.0);
    PULSE_EQ(vbOnly.objects[0].x, 0.0);
    PULSE_EQ(vbOnly.objects[0].y, 0.0);
    PULSE_EQ(vbOnly.objects[1].x, 5.0);

    // Bare svg uses settings default viewport.
    SvgImportSettings defaults;
    defaults.defaultWidth = 320.0;
    defaults.defaultHeight = 240.0;
    SvgImportResult bare;
    PULSE_CHECK(SvgImport::parse("<svg><rect x=\"0\" y=\"0\" width=\"10\" height=\"10\"/></svg>", defaults, bare).ok);
    PULSE_EQ(bare.viewportWidth, 320.0);
    PULSE_EQ(bare.viewportHeight, 240.0);

    // Units: px is treated as user units; transform list with commas/negatives.
    SvgImportResult units;
    PULSE_CHECK(SvgImport::parse("<svg width=\"100px\" height=\"100px\">"
                                 "<line transform=\"translate(1,-2),scale(-1,1)\" x1=\"2\" y1=\"3\" x2=\"4\" y2=\"5\"/></svg>", units).ok);
    PULSE_EQ(units.objects.size(), std::size_t{2});
    PULSE_EQ(units.objects[0].x, -1.0);
    PULSE_EQ(units.objects[0].y, 1.0);
    PULSE_EQ(units.objects[1].x, -3.0);
    PULSE_EQ(units.objects[1].y, 3.0);
}

PULSE_TEST(editor_svg_errors_caps_and_safety) {
    SvgImportResult result;
    PULSE_CHECK(!SvgImport::parse("", result).ok);
    PULSE_CHECK(!SvgImport::parse("not xml", result).ok);
    PULSE_CHECK(!SvgImport::parse("<html><svg/></html>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\" height=\"10\">", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg></g></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><g></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect x=\"1\" y=\"2\"", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"0\" height=\"10\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><circle cx=\"0\" cy=\"0\" r=\"-1\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><ellipse cx=\"0\" cy=\"0\" rx=\"1\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><polyline points=\"1,2,3\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><polygon points=\"a,b\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><path d=\"M 0 0 Q 1 1 2 2\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><path/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\" height=\"10\" transform=\"bogus(1)\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\" height=\"10\" transform=\"rotate(45,1)\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg viewBox=\"0 0 0 10\"/>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg width=\"10\"/></svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\" height=\"10\"/></svg><svg/>", result).ok);
    // Trailing junk after root that is not an element is ignored.
    PULSE_CHECK(SvgImport::parse("<svg><rect width=\"10\" height=\"10\"/></svg> trailing", result).ok);
    // Failed parse leaves caller result untouched.
    const std::size_t kept = result.objects.size();
    PULSE_CHECK(SvgImport::parse("<svg><rect width=\"0\" height=\"1\"/></svg>", result).ok == false);
    PULSE_CHECK(SvgImport::parse("<svg><rect width=\"1\" height=\"1\"/></svg>", result).ok);
    PULSE_EQ(result.objects.size(), std::size_t{4});
    (void)kept;

    // DOCTYPE / ENTITY rejected; unknown entities rejected.
    PULSE_CHECK(!SvgImport::parse("<!DOCTYPE svg [<!ENTITY xxe SYSTEM \"file:///etc/passwd\">]><svg/>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\" height=\"10\"/></svg><!DOCTYPE svg>", result).ok);
    PULSE_CHECK(!SvgImport::parse("<svg><rect width=\"10\" height=\"10\" data-x=\"&unknown;\"/></svg>", result).ok);
    // Decoded built-in and numeric entities.
    SvgImportResult entity;
    PULSE_CHECK(SvgImport::parse("<svg><rect data-a=\"&lt;&amp;&gt;&quot;&apos;&#65;&#x42;\" width=\"1\" height=\"1\"/></svg>", entity).ok);
    PULSE_EQ(entity.objects.size(), std::size_t{4});

    // Object cap: rect gives 4 vertices; cap 5 -> 5 emitted, truncated counted.
    SvgImportSettings capped;
    capped.maxObjects = 5;
    SvgImportResult trunc;
    PULSE_CHECK(SvgImport::parse("<svg><rect width=\"1\" height=\"1\"/><rect width=\"1\" height=\"1\"/><rect width=\"1\" height=\"1\"/></svg>", capped, trunc).ok);
    PULSE_EQ(trunc.objects.size(), std::size_t{5});
    PULSE_EQ(trunc.truncated, true);
    PULSE_EQ(trunc.truncatedObjects, 7);
    capped.maxObjects = 0;
    PULSE_CHECK(SvgImport::parse("<svg><rect width=\"1\" height=\"1\"/></svg>", capped, trunc).ok);
    PULSE_EQ(trunc.objects.size(), std::size_t{0});
    PULSE_EQ(trunc.truncated, true);
    PULSE_EQ(trunc.truncatedObjects, 4);

    // Unknown elements are skipped with their children, counted once each.
    SvgImportSettings skippedSettings;
    SvgImportResult skipped;
    PULSE_CHECK(SvgImport::parse("<svg><defs><rect width=\"5\" height=\"5\"/></defs><script>alert(1)</script>"
                                 "<text>hello</text><rect width=\"1\" height=\"1\"/></svg>", skippedSettings, skipped).ok);
    PULSE_EQ(skipped.objects.size(), std::size_t{4});
    PULSE_EQ(skipped.skippedElements, 3);

    // Depth limit (64) rejects 65 nested groups.
    std::string deep = "<svg>";
    for (int i = 0; i < 70; ++i) deep += "<g>";
    deep += "<rect width=\"1\" height=\"1\"/>";
    for (int i = 0; i < 70; ++i) deep += "</g>";
    deep += "</svg>";
    PULSE_CHECK(!SvgImport::parse(deep, result).ok);

    // Self-closing and namespaced elements parse.
    SvgImportResult namespaced;
    PULSE_CHECK(SvgImport::parse("<svg xmlns:svg=\"urn:x\"><g/><svg:line x1=\"0\" y1=\"0\" x2=\"1\" y2=\"1\"/></svg>", namespaced).ok);
    PULSE_EQ(namespaced.objects.size(), std::size_t{2});

    // import() convenience returns empty on malformed input.
    PULSE_CHECK(SvgImport::import("<svg><rect width=\"1\" height=\"1\"/></svg>").size() == 4u);
    PULSE_CHECK(SvgImport::import("<svg><rect").empty());
}

// ===========================================================================
// Blueprint
// ===========================================================================

PULSE_TEST(editor_blueprint_json_roundtrip_and_validation) {
    Blueprint blueprint;
    blueprint.name = "Arena";
    blueprint.author = "pulse";
    blueprint.metadata["version"] = json::Value("1.0");
    blueprint.metadata["tags"] = json::Value::array();
    blueprint.metadata["tags"].push(json::Value("arena"));
    EditorObject a;
    a.id = 1;
    a.x = 12.5;
    a.y = -4.25;
    a.rotation = 45.0;
    a.scaleX = 2.0;
    a.scaleY = 0.5;
    a.layer = 3;
    a.groups = {4, 9};
    a.props["health"] = 100.0;
    a.props["speed"] = 1.5;
    EditorObject b;
    b.id = 7;
    b.x = 1.0;
    b.y = 2.0;
    blueprint.objects = {a, b};

    PULSE_CHECK(blueprint.validate().ok);
    const json::Value value = blueprint.toJson();
    Blueprint decoded;
    const OperationResult status = Blueprint::fromJson(value, decoded);
    PULSE_CHECK(status.ok);
    PULSE_CHECK(decoded == blueprint);
    PULSE_EQ(decoded.objects.size(), std::size_t{2});
    PULSE_EQ(decoded.metadata.at("version").asString(), std::string("1.0"));

    // Minimal object JSON gets defaults for omitted optional fields.
    json::Value minimal = json::Value::object();
    minimal["formatVersion"] = json::Value(1);
    json::Value objects = json::Value::array();
    json::Value only = json::Value::object();
    only["id"] = json::Value(2);
    only["x"] = json::Value(3.0);
    only["y"] = json::Value(4.0);
    objects.push(only);
    minimal["objects"] = objects;
    Blueprint plain;
    PULSE_CHECK(Blueprint::fromJson(minimal, plain).ok);
    PULSE_EQ(plain.objects[0].id, 2);
    PULSE_EQ(plain.objects[0].rotation, 0.0);
    PULSE_EQ(plain.objects[0].scaleX, 1.0);
    PULSE_EQ(plain.objects[0].scaleY, 1.0);
    PULSE_EQ(plain.objects[0].layer, 0);
    PULSE_CHECK(plain.objects[0].groups.empty());
    PULSE_CHECK(plain.objects[0].props.empty());
    PULSE_CHECK(plain.metadata.isObject());

    // Rejections: malformed roots, wrong versions, missing fields, bad types.
    Blueprint untouched = plain;
    PULSE_CHECK(!Blueprint::fromJson(json::Value::array(), untouched).ok);
    json::Value bad = minimal;
    bad["formatVersion"] = json::Value(2);
    PULSE_CHECK(!Blueprint::fromJson(bad, untouched).ok);
    bad = minimal;
    bad["formatVersion"] = json::Value(1.5);
    PULSE_CHECK(!Blueprint::fromJson(bad, untouched).ok);
    bad = minimal;
    bad["objects"] = json::Value("nope");
    PULSE_CHECK(!Blueprint::fromJson(bad, untouched).ok);
    bad = minimal;
    bad["name"] = json::Value(5);
    PULSE_CHECK(!Blueprint::fromJson(bad, untouched).ok);
    bad = minimal;
    bad["metadata"] = json::Value::array();
    PULSE_CHECK(!Blueprint::fromJson(bad, untouched).ok);
    bad = json::Value::object();
    bad["formatVersion"] = json::Value(1);
    PULSE_CHECK(!Blueprint::fromJson(bad, untouched).ok);

    json::Value badObject = only;
    badObject["id"] = json::Value("1");
    PULSE_CHECK(!objectFromJson(badObject, a).ok);
    badObject = json::Value::object();
    badObject["id"] = json::Value(2);
    badObject["y"] = json::Value(4.0);
    PULSE_CHECK(!objectFromJson(badObject, a).ok);
    badObject = only;
    badObject["y"] = json::Value("4");
    PULSE_CHECK(!objectFromJson(badObject, a).ok);
    badObject = only;
    badObject["layer"] = json::Value(1.25);
    PULSE_CHECK(!objectFromJson(badObject, a).ok);
    badObject = only;
    json::Value badGroups = json::Value::array();
    badGroups.push(json::Value("g"));
    badObject["groups"] = badGroups;
    PULSE_CHECK(!objectFromJson(badObject, a).ok);
    badObject = only;
    json::Value badProps = json::Value::object();
    badProps["k"] = json::Value("v");
    badObject["props"] = badProps;
    PULSE_CHECK(!objectFromJson(badObject, a).ok);
    // fromJson failure leaves output untouched.
    PULSE_CHECK(untouched == plain);

    // validate() bounds and uniqueness.
    Blueprint invalid;
    EditorObject dup;
    dup.id = 1;
    invalid.objects = {dup, dup};
    PULSE_CHECK(!invalid.validate().ok);
    invalid.objects = {dup};
    dup.id = -1;
    invalid.objects = {dup};
    PULSE_CHECK(!invalid.validate().ok);
    invalid.objects.clear();
    invalid.name = std::string(129, 'n');
    PULSE_CHECK(!invalid.validate().ok);
    invalid.name.clear();
    invalid.author = std::string(129, 'a');
    PULSE_CHECK(!invalid.validate().ok);
    invalid.author.clear();
    invalid.formatVersion = 99;
    PULSE_CHECK(!invalid.validate().ok);
    invalid.formatVersion = kBlueprintFormatVersion;
    json::Value bigMeta = json::Value::object();
    bigMeta["blob"] = json::Value(std::string(300u * 1024u, 'x'));
    invalid.metadata = bigMeta;
    PULSE_CHECK(!invalid.validate().ok);
    invalid.metadata = json::Value::object();
    EditorObject huge;
    huge.id = 1;
    huge.x = 1e12;
    invalid.objects = {huge};
    PULSE_CHECK(!invalid.validate().ok);
    huge.x = 0.0;
    huge.groups = {0};
    invalid.objects = {huge};
    PULSE_CHECK(!invalid.validate().ok);
    huge.groups = {1, 1};
    invalid.objects = {huge};
    PULSE_CHECK(invalid.validate().ok);
    huge.props["p"] = 1e30;
    invalid.objects = {huge};
    PULSE_CHECK(!invalid.validate().ok);
    Blueprint badCopy;
    const json::Value invalidJson = invalid.toJson();
    PULSE_CHECK(!Blueprint::fromJson(invalidJson, badCopy).ok);

    // Duplicate ids rejected on decode too.
    json::Value dupJson = minimal;
    json::Value dupList = json::Value::array();
    dupList.push(only);
    dupList.push(only);
    dupJson["objects"] = dupList;
    PULSE_CHECK(!Blueprint::fromJson(dupJson, badCopy).ok);

    // JSON text roundtrip through core parser.
    const std::string text = blueprint.toJson().dump(2);
    const json::ParseResult parsed = json::parse(text);
    PULSE_CHECK(static_cast<bool>(parsed));
    Blueprint reparsed;
    PULSE_CHECK(Blueprint::fromJson(*parsed.value, reparsed).ok);
    PULSE_CHECK(reparsed == blueprint);
}

PULSE_TEST(editor_blueprint_file_save_load_and_backup) {
    TempDir dir("blueprint");
    const std::filesystem::path target = dir.path / "nested" / "level.json";
    Blueprint first;
    first.name = "First";
    first.objects.push_back(EditorObject{1, 2.0, 3.0, 0.0, 1.0, 1.0, 0, {1}, {{"k", 1.0}}});
    PULSE_CHECK(first.saveToFile(target).ok);
    PULSE_CHECK(std::filesystem::exists(target));
    PULSE_CHECK(!std::filesystem::exists(target.string() + ".tmp"));
    PULSE_CHECK(!std::filesystem::exists(target.string() + ".bak"));
    Blueprint loaded;
    PULSE_CHECK(Blueprint::loadFromFile(target, loaded).ok);
    PULSE_CHECK(loaded == first);

    // Second save rotates the old file into .bak.
    Blueprint second = first;
    second.name = "Second";
    EditorObject secondObject;
    secondObject.id = 2;
    secondObject.x = 4.0;
    secondObject.y = 5.0;
    second.objects.push_back(secondObject);
    PULSE_CHECK(second.saveToFile(target).ok);
    PULSE_CHECK(std::filesystem::exists(target.string() + ".bak"));
    Blueprint current;
    Blueprint previous;
    PULSE_CHECK(Blueprint::loadFromFile(target, current).ok);
    PULSE_CHECK(Blueprint::loadFromFile(target.string() + ".bak", previous).ok);
    PULSE_CHECK(current == second);
    PULSE_CHECK(previous == first);
    PULSE_CHECK(!std::filesystem::exists(target.string() + ".tmp"));
    // Save is byte-for-byte deterministic.
    const std::string savedText = readRawFile(target);
    PULSE_CHECK(second.saveToFile(target).ok);
    PULSE_EQ(readRawFile(target), savedText);

    // Invalid blueprint never touches disk.
    Blueprint broken;
    broken.formatVersion = 42;
    PULSE_CHECK(!broken.saveToFile(target).ok);
    PULSE_CHECK(second.saveToFile(target).ok);

    Blueprint scratch;
    PULSE_CHECK(!Blueprint::loadFromFile(dir.path / "missing.json", scratch).ok);
    writeRawFile(dir.path / "empty.json", "");
    PULSE_CHECK(!Blueprint::loadFromFile(dir.path / "empty.json", scratch).ok);
    writeRawFile(dir.path / "garbage.json", "{not json");
    PULSE_CHECK(!Blueprint::loadFromFile(dir.path / "garbage.json", scratch).ok);
    writeRawFile(dir.path / "wrong.json", "[1,2,3]");
    PULSE_CHECK(!Blueprint::loadFromFile(dir.path / "wrong.json", scratch).ok);
    writeRawFile(dir.path / "version.json", "{\"formatVersion\":2,\"objects\":[]}");
    PULSE_CHECK(!Blueprint::loadFromFile(dir.path / "version.json", scratch).ok);
    writeRawFile(dir.path / "good.json", "{\"formatVersion\":1,\"objects\":[]}");
    PULSE_CHECK(Blueprint::loadFromFile(dir.path / "good.json", scratch).ok);
    PULSE_CHECK(scratch.objects.empty());
    // Directory is rejected.
    const std::filesystem::path asDir = dir.path / "dir_target";
    std::filesystem::create_directories(asDir);
    PULSE_CHECK(!first.saveToFile(asDir).ok);
    PULSE_CHECK(!Blueprint::loadFromFile(asDir, scratch).ok);
    PULSE_CHECK(!first.saveToFile("").ok);
    // Empty path via default.
    Blueprint emptyPath;
    PULSE_CHECK(!emptyPath.saveToFile(std::filesystem::path{}).ok);
}

// ===========================================================================
// GroupAnalyzer
// ===========================================================================

PULSE_TEST(editor_group_analyzer_report_and_remap) {
    std::vector<EditorObject> objects;
    objects.push_back(EditorObject{1, 0.0, 0.0, 0.0, 1.0, 1.0, 0, {1, 2, 2}, {}});
    objects.push_back(EditorObject{2, 0.0, 0.0, 0.0, 1.0, 1.0, 0, {2, 3}, {}});
    objects.push_back(EditorObject{3, 0.0, 0.0, 1.0, 0.0, 1.0, 0, {1}, {}});

    const auto references = GroupAnalyzer::collectGroupReferences(objects);
    PULSE_EQ(references.at(1), std::size_t{2});
    PULSE_EQ(references.at(2), std::size_t{3});
    PULSE_EQ(references.at(3), std::size_t{1});

    const auto report = GroupAnalyzer::analyze(objects, {1, 2, 3, 4, 4});
    PULSE_EQ(report.usedGroups, (std::vector<int>{1, 2, 3}));
    PULSE_EQ(report.unusedGroups, (std::vector<int>{4}));
    PULSE_EQ(report.duplicateGroups, (std::vector<int>{2}));
    PULSE_EQ(report.duplicateDeclarations, (std::vector<int>{4}));
    PULSE_EQ(report.missingGroups, (std::vector<int>{}));
    PULSE_EQ(report.invalidGroups, (std::vector<int>{}));
    PULSE_CHECK(GroupAnalyzer::unusedGroupIds(objects, {1, 2, 3, 4}) == std::vector<int>{4});
    PULSE_CHECK((GroupAnalyzer::conflictGroups(objects, {1, 2, 3, 4, 4}) == std::vector<int>{2, 4}));

    // Empty declared list: no missing/unused reporting.
    const auto undeclared = GroupAnalyzer::analyze(objects, {});
    PULSE_CHECK(undeclared.unusedGroups.empty());
    PULSE_CHECK(undeclared.missingGroups.empty());

    // Missing + invalid references.
    std::vector<EditorObject> messy = objects;
    messy[0].groups.push_back(99);
    messy[1].groups.push_back(0);
    const auto messyReport = GroupAnalyzer::analyze(messy, {1, 2, 3});
    PULSE_EQ(messyReport.missingGroups, (std::vector<int>{99}));
    PULSE_EQ(messyReport.invalidGroups, (std::vector<int>{0}));
    PULSE_EQ(messyReport.conflicts, (std::vector<int>{0, 2, 99}));

    // Safe remap: 2 -> 5 preserves 1, 3, 99 and order; collapse 2 joins? here 2 distinct.
    std::vector<EditorObject> remapped;
    PULSE_CHECK(GroupAnalyzer::remapGroupIds(objects, {{2, 5}}, remapped).ok);
    PULSE_EQ(remapped[0].groups, (std::vector<int>{1, 5})); // duplicate 2 collapses to one 5
    PULSE_EQ(remapped[1].groups, (std::vector<int>{5, 3}));
    PULSE_EQ(remapped[2].groups, (std::vector<int>{1}));
    // Remap collision dedupes, preserving first-occurrence order.
    std::vector<EditorObject> collision;
    PULSE_CHECK(GroupAnalyzer::remapGroupIds(objects, {{1, 5}, {2, 5}, {3, 6}}, collision).ok);
    PULSE_EQ(collision[0].groups, (std::vector<int>{5}));
    PULSE_EQ(collision[1].groups, (std::vector<int>{5, 6}));
    PULSE_EQ(collision[2].groups, (std::vector<int>{5}));

    // In-place overload.
    std::vector<EditorObject> inPlace = objects;
    PULSE_CHECK(GroupAnalyzer::remapGroupIds(inPlace, {{1, 10}, {3, 30}}).ok);
    PULSE_EQ(inPlace[0].groups, (std::vector<int>{10, 2}));
    PULSE_EQ(inPlace[1].groups, (std::vector<int>{2, 30}));

    // Invalid mappings fail atomically and leave output untouched.
    std::vector<EditorObject> guard = objects;
    PULSE_CHECK(!GroupAnalyzer::remapGroupIds(guard, {{0, 1}}).ok);
    PULSE_CHECK(!GroupAnalyzer::remapGroupIds(guard, {{1, 0}}).ok);
    PULSE_CHECK(!GroupAnalyzer::remapGroupIds(guard, {{-3, 4}}).ok);
    PULSE_CHECK(!GroupAnalyzer::remapGroupIds(guard, {{1, 2}, {4, -1}}).ok);
    PULSE_EQ(guard, objects);
    std::vector<EditorObject> untouched;
    PULSE_CHECK(GroupAnalyzer::remapGroupIds(objects, {{1, -2}}, untouched).ok == false);
    PULSE_CHECK(untouched.empty());

    // Remap with empty mapping is identity.
    std::vector<EditorObject> identity;
    PULSE_CHECK(GroupAnalyzer::remapGroupIds(objects, {}, identity).ok);
    // Note: duplicate entries normalize; original objects[0] has duplicate 2.
    PULSE_EQ(identity[0].groups, (std::vector<int>{1, 2}));

    // Empty input behaves.
    const auto emptyReport = GroupAnalyzer::analyze({}, {5, 6});
    PULSE_EQ(emptyReport.unusedGroups, (std::vector<int>{5, 6}));
    PULSE_CHECK(GroupAnalyzer::analyze({}, {}).conflicts.empty());
}

// ===========================================================================
// TriggerGraph
// ===========================================================================

PULSE_TEST(editor_trigger_graph_edges_and_order) {
    TriggerDescriptor a{1, "onEnter", 0, 2, 0}; // 1 -> 2
    TriggerDescriptor b{2, "spawn", 10, 0, 10}; // 2 -> group 10 members (2 and 3)
    TriggerDescriptor c{3, "openDoor", 0, 0, 10};
    TriggerDescriptor d{4, "timer", 10, 5, 0}; // 4 -> group 10 + direct 5
    TriggerDescriptor e{5, "onExit", 0, 0, 0};
    TriggerGraph graph;
    PULSE_CHECK(TriggerGraph::build({a, b, c, d, e}, graph).ok);
    PULSE_EQ(graph.nodeCount(), std::size_t{5});
    PULSE_EQ(graph.contains(1), true);
    PULSE_EQ(graph.contains(99), false);
    // 1->2; 2->2,3; 4->2,3 (group 10) + 5 direct; 5 none; 3 none.
    PULSE_EQ(graph.adjacent(1), (std::vector<int>{2}));
    PULSE_EQ(graph.adjacent(2), (std::vector<int>{2, 3}));
    PULSE_EQ(graph.adjacent(4), (std::vector<int>{5, 2, 3}));
    PULSE_EQ(graph.dependencies(3), (std::vector<int>{2, 4}));
    PULSE_EQ(graph.dependencies(1), (std::vector<int>{}));
    PULSE_EQ(graph.edgeCount(), std::size_t{6});
    // Cycle because 2 belongs to group 10 and targets group 10.
    PULSE_CHECK(graph.hasCycle());
    PULSE_CHECK(graph.topologicalOrder().empty());
    const auto cycle = graph.findCycle();
    PULSE_EQ(cycle.size(), std::size_t{1}); // 2 targets group 10 and belongs to group 10 -> self-loop
    PULSE_EQ(cycle[0], 2);
    // Everything in the 2/3/4 cluster is reachable only from in-degree zero node 1
    // (which reaches 2, 3) but 4 has in-degree 1 from... 4 targets 2/3/5, no one targets 4,
    // so 4 and 5 are roots too. All nodes reachable from {1,4}: unused empty.
    PULSE_CHECK(graph.unusedTriggers().empty());
    PULSE_CHECK(graph.isolatedTriggers().empty());

    // DAG with deterministic Kahn order (input-order tie break by node index).
    TriggerDescriptor r1{10, "start", 0, 20, 0};
    TriggerDescriptor r2{20, "mid", 0, 30, 0};
    TriggerDescriptor r3{30, "end", 0, 0, 0};
    TriggerDescriptor r4{40, "lonely", 0, 0, 0};
    TriggerGraph dag;
    PULSE_CHECK(TriggerGraph::build({r1, r2, r3, r4}, dag).ok);
    PULSE_CHECK(!dag.hasCycle());
    PULSE_CHECK(dag.findCycle().empty());
    PULSE_EQ(dag.topologicalOrder(), (std::vector<int>{10, 20, 30, 40}));
    PULSE_EQ(dag.isolatedTriggers(), (std::vector<int>{40}));
    // Lonely has in-degree zero -> a root; unused catches only unreachable nodes.
    PULSE_CHECK(dag.unusedTriggers().empty());

    // Group edges activation semantics with unknown targets ignored.
    TriggerDescriptor g1{1, "open", 10, 0, 0};
    TriggerDescriptor g2{2, "doorA", 0, 0, 10};
    TriggerDescriptor g3{3, "doorB", 0, 0, 10};
    TriggerDescriptor g4{4, "dangling", 0, 77, 0};
    TriggerDescriptor g5{5, "danglingGroup", 88, 0, 0};
    TriggerGraph groups;
    PULSE_CHECK(TriggerGraph::build({g1, g2, g3, g4, g5}, groups).ok);
    PULSE_EQ(groups.adjacent(1), (std::vector<int>{2, 3}));
    PULSE_CHECK(groups.adjacent(4).empty());
    PULSE_CHECK(groups.adjacent(5).empty());
    PULSE_EQ(groups.edgeCount(), std::size_t{2});
    PULSE_CHECK(!groups.hasCycle());
    // 4 and 5 have zero in-degree, so they count as roots; unreachable nodes
    // are only those trapped behind edges with no root (covered by cycle tests).
    PULSE_CHECK(groups.unusedTriggers().empty());
    PULSE_EQ(groups.dependencies(2), (std::vector<int>{1}));
}

PULSE_TEST(editor_trigger_graph_cycles_unused_and_errors) {
    // Pure cycle with no root: 1 -> 2 -> 3 -> 1.
    const std::vector<TriggerDescriptor> ring = {
        {1, "a", 0, 2, 0}, {2, "b", 0, 3, 0}, {3, "c", 0, 1, 0},
    };
    TriggerGraph cyclic;
    PULSE_CHECK(TriggerGraph::build(ring, cyclic).ok);
    PULSE_CHECK(cyclic.hasCycle());
    PULSE_CHECK(cyclic.topologicalOrder().empty());
    const auto cycle = cyclic.findCycle();
    PULSE_EQ(cycle.size(), std::size_t{3});
    // Cycle is returned as a list of distinct nodes; verify membership.
    std::set<int> cycleSet(cycle.begin(), cycle.end());
    PULSE_CHECK(cycleSet.count(1) == 1 && cycleSet.count(2) == 1 && cycleSet.count(3) == 1);
    PULSE_EQ(cyclic.unusedTriggers(), (std::vector<int>{1, 2, 3}));
    PULSE_CHECK(cyclic.isolatedTriggers().empty());

    // Self-loop.
    TriggerGraph self;
    PULSE_CHECK(self.addTrigger({7, "self", 0, 7, 0}).ok);
    PULSE_CHECK(self.hasCycle());
    PULSE_EQ(self.adjacent(7), (std::vector<int>{7}));
    PULSE_EQ(self.findCycle(), (std::vector<int>{7}));
    PULSE_EQ(self.unusedTriggers(), (std::vector<int>{7}));

    // Cycle reachable from a root is used, not reported unused.
    TriggerGraph mixed;
    PULSE_CHECK(mixed.addTrigger({1, "root", 0, 2, 0}).ok);
    PULSE_CHECK(mixed.addTrigger({2, "x", 0, 3, 0}).ok);
    PULSE_CHECK(mixed.addTrigger({3, "y", 0, 2, 0}).ok);
    PULSE_CHECK(mixed.addTrigger({4, "orphan", 0, 0, 0}).ok);
    PULSE_CHECK(mixed.hasCycle());
    PULSE_EQ(mixed.unusedTriggers(), (std::vector<int>{}));
    PULSE_EQ(mixed.isolatedTriggers(), (std::vector<int>{4}));
    PULSE_EQ(mixed.dependencies(2), (std::vector<int>{1, 3}));

    // Empty graph.
    TriggerGraph empty;
    PULSE_CHECK(!empty.hasCycle());
    PULSE_CHECK(empty.topologicalOrder().empty());
    PULSE_CHECK(empty.unusedTriggers().empty());
    PULSE_CHECK(empty.isolatedTriggers().empty());

    // addTrigger validation.
    TriggerGraph guard;
    PULSE_CHECK(!guard.addTrigger({0, "zero", 0, 0, 0}).ok);
    PULSE_CHECK(!guard.addTrigger({-1, "neg", 0, 0, 0}).ok);
    PULSE_CHECK(!guard.addTrigger({1, "badTarget", -5, 0, 0}).ok);
    PULSE_CHECK(!guard.addTrigger({1, "badTargetId", 0, -1, 0}).ok);
    PULSE_CHECK(!guard.addTrigger({1, "badGroup", 0, 0, -1}).ok);
    PULSE_CHECK(!guard.addTrigger({1, std::string(65, 'k'), 0, 0, 0}).ok);
    PULSE_CHECK(guard.addTrigger({1, std::string(64, 'k'), 0, 0, 0}).ok);
    PULSE_CHECK(!guard.addTrigger({1, "dupe", 0, 0, 0}).ok);
    PULSE_EQ(guard.nodeCount(), std::size_t{1});
    PULSE_EQ(guard.nodeCount(), guard.nodes().size());

    // build rejects duplicates and invalid entries atomically.
    TriggerGraph built;
    PULSE_CHECK(built.addTrigger({9, "ok", 0, 0, 0}).ok);
    PULSE_CHECK(!TriggerGraph::build({{1, "a", 0, 0, 0}, {1, "b", 0, 0, 0}}, built).ok);
    PULSE_CHECK(!TriggerGraph::build({{0, "a", 0, 0, 0}}, built).ok);
    PULSE_CHECK(!TriggerGraph::build({{1, "a", 0, 0, -2}}, built).ok);
    PULSE_EQ(built.nodeCount(), std::size_t{1}); // unchanged on failure
    PULSE_EQ(built.nodes()[0].id, 9);

    // Multiple edge sources do not duplicate the same pair: direct + group overlap.
    TriggerDescriptor overlapA{1, "a", 5, 2, 0};
    TriggerDescriptor overlapB{2, "b", 0, 0, 5};
    TriggerGraph overlap;
    PULSE_CHECK(TriggerGraph::build({overlapA, overlapB}, overlap).ok);
    PULSE_EQ(overlap.adjacent(1), (std::vector<int>{2}));
    PULSE_EQ(overlap.edgeCount(), std::size_t{1});
}

// ===========================================================================
// BackupManager
// ===========================================================================

PULSE_TEST(editor_backup_hash_and_compare) {
    PULSE_EQ(BackupManager::sha256Hex(""), std::string("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    PULSE_EQ(BackupManager::sha256Hex("abc"), std::string("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    PULSE_EQ(BackupManager::sha256Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
             std::string("248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
    const std::string longInput(1000, 'a');
    PULSE_EQ(BackupManager::sha256Hex(longInput).size(), std::size_t{64});

    PULSE_EQ(BackupManager::countLines(""), std::size_t{0});
    PULSE_EQ(BackupManager::countLines("a"), std::size_t{1});
    PULSE_EQ(BackupManager::countLines("a\n"), std::size_t{1});
    PULSE_EQ(BackupManager::countLines("a\nb\n"), std::size_t{2});
    PULSE_EQ(BackupManager::countLines("a\nb"), std::size_t{2});
    PULSE_EQ(BackupManager::countLines("\n\n\n"), std::size_t{3});

    const BackupComparison same = BackupManager::compare("alpha\nbeta\n", "alpha\nbeta\n");
    PULSE_EQ(same.identical, true);
    PULSE_EQ(same.hashEqual, true);
    PULSE_EQ(same.lineDelta, 0);
    const BackupComparison diff = BackupManager::compare("one\ntwo\n", "one\ntwo\nthree\nfour\n");
    PULSE_EQ(diff.identical, false);
    PULSE_EQ(diff.hashEqual, false);
    PULSE_EQ(diff.sizeBefore, std::size_t{8});
    PULSE_EQ(diff.sizeAfter, std::size_t{19});
    PULSE_EQ(diff.linesBefore, std::size_t{2});
    PULSE_EQ(diff.linesAfter, std::size_t{4});
    PULSE_EQ(diff.lineDelta, 2LL);
    PULSE_CHECK(diff.hashBefore != diff.hashAfter);
    const BackupComparison shrink = BackupManager::compare("a\nb\nc", "a\n");
    PULSE_EQ(shrink.lineDelta, -2LL);
}

PULSE_TEST(editor_backup_create_list_restore) {
    TempDir dir("backup");
    const std::filesystem::path root = dir.path / "snapshots";
    BackupManager manager(root);
    PULSE_EQ(manager.root(), root);

    std::vector<BackupEntry> emptyList;
    PULSE_CHECK(manager.listBackups(emptyList).ok);
    PULSE_CHECK(emptyList.empty());

    BackupEntry first;
    PULSE_CHECK(manager.createBackup("initial draft", "line1\nline2\n", &first).ok);
    PULSE_CHECK(!first.id.empty());
    PULSE_CHECK(first.id.find("initial-draft") != std::string::npos);
    PULSE_EQ(first.label, std::string("initial draft"));
    PULSE_EQ(first.sizeBytes, std::uint64_t{12});
    PULSE_EQ(first.lineCount, std::size_t{2});
    PULSE_EQ(first.sha256, BackupManager::sha256Hex("line1\nline2\n"));
    PULSE_CHECK(first.createdUtc.find('T') != std::string::npos);
    PULSE_CHECK(first.createdUtc.find('Z') != std::string::npos);
    PULSE_CHECK(std::filesystem::exists(root / first.id / "manifest.json"));
    PULSE_CHECK(std::filesystem::exists(root / first.id / "content.bin"));

    BackupEntry second;
    const std::vector<std::uint8_t> bytes = {'b', 'y', 't', 'e', '\n'};
    PULSE_CHECK(manager.createBackup("second", bytes, &second).ok);
    PULSE_CHECK(first.id != second.id);
    PULSE_EQ(second.sizeBytes, std::uint64_t{5});
    PULSE_EQ(second.lineCount, std::size_t{1});

    BackupEntry third;
    PULSE_CHECK(manager.createBackup("", "empty label\n", &third).ok);
    PULSE_CHECK(third.id.find("backup") != std::string::npos);
    BackupEntry sameLabel;
    PULSE_CHECK(manager.createBackup("initial draft", "another", &sameLabel).ok);
    PULSE_CHECK(sameLabel.id != first.id);

    std::vector<BackupEntry> listed;
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{4});
    std::set<std::string> ids;
    for (const auto& entry : listed) ids.insert(entry.id);
    PULSE_CHECK(ids.count(first.id) == 1 && ids.count(second.id) == 1 && ids.count(third.id) == 1
                && ids.count(sameLabel.id) == 1);
    for (std::size_t i = 1; i < listed.size(); ++i) PULSE_CHECK(listed[i - 1].id < listed[i].id);

    std::string content;
    PULSE_CHECK(manager.readBackup(first.id, content).ok);
    PULSE_EQ(content, std::string("line1\nline2\n"));
    PULSE_CHECK(manager.readBackup(second.id, content).ok);
    PULSE_EQ(content, std::string("byte\n"));
    PULSE_CHECK(!manager.readBackup("does-not-exist", content).ok);
    PULSE_CHECK(!manager.readBackup("../escape", content).ok);
    PULSE_CHECK(!manager.readBackup("", content).ok);
    PULSE_CHECK(!manager.readBackup("a/b", content).ok);

    // Restore onto existing target: safety backup first, kind "pre-restore".
    const std::filesystem::path target = dir.path / "work" / "level.txt";
    writeRawFile(target, "current unsaved\n");
    std::string safetyId;
    PULSE_CHECK(manager.restoreBackup(first.id, target, &safetyId).ok);
    PULSE_EQ(readRawFile(target), std::string("line1\nline2\n"));
    PULSE_CHECK(!safetyId.empty());
    PULSE_CHECK(safetyId != first.id);
    std::string safetyContent;
    PULSE_CHECK(manager.readBackup(safetyId, safetyContent).ok);
    PULSE_EQ(safetyContent, std::string("current unsaved\n"));
    std::vector<BackupEntry> afterRestore;
    PULSE_CHECK(manager.listBackups(afterRestore).ok);
    PULSE_EQ(afterRestore.size(), std::size_t{5});
    bool foundSafety = false;
    for (const auto& entry : afterRestore) {
        if (entry.id == safetyId) {
            foundSafety = true;
            PULSE_EQ(entry.label, std::string("pre-restore"));
        }
    }
    PULSE_CHECK(foundSafety);
    // Original snapshot content is untouched (immutable).
    PULSE_CHECK(manager.readBackup(first.id, content).ok);
    PULSE_EQ(content, std::string("line1\nline2\n"));

    // Restore onto missing target creates it with no safety backup.
    const std::filesystem::path fresh = dir.path / "fresh" / "new.txt";
    std::string noSafety = "sentinel";
    PULSE_CHECK(manager.restoreBackup(second.id, fresh, &noSafety).ok);
    PULSE_EQ(readRawFile(fresh), std::string("byte\n"));
    PULSE_CHECK(noSafety.empty());
    // Null safety pointer is fine.
    PULSE_CHECK(manager.restoreBackup(second.id, fresh, nullptr).ok);
    // Missing snapshot fails without touching target.
    PULSE_CHECK(!manager.restoreBackup("nope", target, nullptr).ok);
    PULSE_EQ(readRawFile(target), std::string("line1\nline2\n"));
    // Empty target path rejected.
    PULSE_CHECK(!manager.restoreBackup(first.id, std::filesystem::path{}, nullptr).ok);

    // Corrupt content is caught by integrity verification.
    const std::filesystem::path victimDir = root / second.id;
    writeRawFile(victimDir / "content.bin", "bytE\n");
    PULSE_CHECK(!manager.readBackup(second.id, content).ok);
    PULSE_CHECK(!manager.restoreBackup(second.id, fresh, nullptr).ok);
    writeRawFile(victimDir / "content.bin", "byte\n"); // restore integrity
    PULSE_CHECK(manager.readBackup(second.id, content).ok);
    // Corrupt manifest rejected and hidden from listing. (Restoring onto the
    // now-existing `fresh` target above also created a second safety snapshot,
    // so the store holds six entries at this point.)
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{6});
    const std::filesystem::path manifestPath = root / third.id / "manifest.json";
    const std::string manifestText = readRawFile(manifestPath);
    writeRawFile(manifestPath, "{broken");
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{5});
    PULSE_CHECK(!manager.readBackup(third.id, content).ok);
    writeRawFile(manifestPath, manifestText);
    PULSE_CHECK(manager.readBackup(third.id, content).ok);

    // compareBackups across snapshots.
    BackupComparison comparison;
    PULSE_CHECK(manager.compareBackups(first.id, second.id, comparison).ok);
    PULSE_EQ(comparison.identical, false);
    PULSE_EQ(comparison.sizeBefore, std::uint64_t{12});
    PULSE_EQ(comparison.sizeAfter, std::uint64_t{5});
    PULSE_EQ(comparison.lineDelta, -1LL);
    PULSE_CHECK(manager.compareBackups(first.id, first.id, comparison).ok);
    PULSE_EQ(comparison.identical, true);
    PULSE_CHECK(!manager.compareBackups(first.id, "missing", comparison).ok);
    // compareBackups reports a successful comparison with identical=false for
    // different content (first lines vs pre-restore safety snapshot).
    PULSE_CHECK(manager.compareBackups(first.id, safetyId, comparison).ok);
    PULSE_EQ(comparison.identical, false);
    PULSE_EQ(comparison.linesBefore, std::size_t{2});
    PULSE_EQ(comparison.linesAfter, std::size_t{1});
    PULSE_EQ(comparison.lineDelta, -1LL);
    PULSE_CHECK(manager.readBackup(safetyId, content).ok);
    PULSE_CHECK(BackupManager::compare("line1\nline2\n", content).identical == false);

    // Failure modes: root is a file; oversized content; empty manager.
    writeRawFile(dir.path / "notadir", "x");
    BackupManager badRoot(dir.path / "notadir");
    PULSE_CHECK(!badRoot.createBackup("x", "y").ok);
    PULSE_CHECK(!badRoot.listBackups(listed).ok);
    BackupManager emptyRoot(std::filesystem::path{});
    PULSE_CHECK(!emptyRoot.createBackup("x", "y").ok);
    BackupManager goodRoot(dir.path / "more");
    BackupEntry emptyContent;
    PULSE_CHECK(goodRoot.createBackup("empty", std::string_view{}, &emptyContent).ok);
    PULSE_EQ(emptyContent.sizeBytes, std::uint64_t{0});
    PULSE_EQ(emptyContent.lineCount, std::size_t{0});
    PULSE_CHECK(goodRoot.readBackup(emptyContent.id, content).ok);
    PULSE_CHECK(content.empty());

    // Restoring onto a directory target is refused.
    const std::filesystem::path dirTarget = dir.path / "targetdir";
    std::filesystem::create_directories(dirTarget);
    PULSE_CHECK(!manager.restoreBackup(first.id, dirTarget, nullptr).ok);
}

PULSE_TEST(editor_backup_prune) {
    TempDir dir("prune");
    BackupManager manager(dir.path / "store");
    std::vector<std::string> createdIds;
    for (int i = 0; i < 5; ++i) {
        BackupEntry entry;
        PULSE_CHECK(manager.createBackup("snap-" + std::to_string(i), "content " + std::to_string(i) + "\n", &entry).ok);
        createdIds.push_back(entry.id);
    }
    std::vector<BackupEntry> listed;
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{5});
    // Creation order equals ascending id order for fast sequential backups.
    for (std::size_t i = 0; i < 5; ++i) PULSE_EQ(listed[i].id, createdIds[i]);

    std::vector<std::string> removed;
    PULSE_CHECK(manager.pruneOlderThan(3, &removed).ok);
    PULSE_EQ(removed.size(), std::size_t{2});
    PULSE_EQ(removed[0], createdIds[0]);
    PULSE_EQ(removed[1], createdIds[1]);
    PULSE_CHECK(!std::filesystem::exists(dir.path / "store" / createdIds[0]));
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{3});
    for (std::size_t i = 0; i < 3; ++i) PULSE_EQ(listed[i].id, createdIds[i + 2]);
    // Kept snapshots still readable.
    std::string content;
    PULSE_CHECK(manager.readBackup(createdIds[4], content).ok);
    PULSE_EQ(content, std::string("content 4\n"));

    // Pruning below current count is a no-op.
    removed = {"stale"};
    PULSE_CHECK(manager.pruneOlderThan(10, &removed).ok);
    PULSE_CHECK(removed.empty());
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{3});

    // keepNewest = 0 removes everything; stale *.tmp directories are ignored by listing.
    std::filesystem::create_directories(dir.path / "store" / "stale.tmp");
    PULSE_CHECK(manager.pruneOlderThan(0, &removed).ok);
    PULSE_EQ(removed.size(), std::size_t{3});
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_CHECK(listed.empty());
    PULSE_CHECK(manager.pruneOlderThan(2, nullptr).ok);
    PULSE_CHECK(std::filesystem::exists(dir.path / "store" / "stale.tmp"));

    // Fresh backup after prune starts clean again.
    BackupEntry fresh;
    PULSE_CHECK(manager.createBackup("fresh", "done\n", &fresh).ok);
    PULSE_CHECK(manager.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{1});
    PULSE_EQ(listed[0].id, fresh.id);
    // Root missing: list is empty (not an error).
    BackupManager absent(dir.path / "absent-root");
    PULSE_CHECK(absent.listBackups(listed).ok);
    PULSE_CHECK(listed.empty());

    // Rapid snapshots with labels whose alphabetical order opposes creation
    // order still list in creation order (timestamp prefix is bumped).
    BackupManager rapid(dir.path / "rapid");
    const std::vector<std::string> labels = {"zeta", "alpha", "mu", "beta"};
    std::vector<std::string> rapidIds;
    for (const auto& label : labels) {
        BackupEntry entry;
        PULSE_CHECK(rapid.createBackup(label, label + "\n", &entry).ok);
        rapidIds.push_back(entry.id);
    }
    for (std::size_t i = 1; i < rapidIds.size(); ++i) PULSE_CHECK(rapidIds[i - 1] < rapidIds[i]);
    PULSE_CHECK(rapid.listBackups(listed).ok);
    PULSE_EQ(listed.size(), std::size_t{4});
    for (std::size_t i = 0; i < rapidIds.size(); ++i) PULSE_EQ(listed[i].id, rapidIds[i]);
    std::vector<std::string> rapidRemoved;
    PULSE_CHECK(rapid.pruneOlderThan(2, &rapidRemoved).ok);
    PULSE_EQ(rapidRemoved.size(), std::size_t{2});
    PULSE_EQ(rapidRemoved[0], rapidIds[0]);
    PULSE_EQ(rapidRemoved[1], rapidIds[1]);
    PULSE_CHECK(rapid.listBackups(listed).ok);
    PULSE_EQ(listed[0].id, rapidIds[2]);
    PULSE_EQ(listed[1].id, rapidIds[3]);
    std::string newestContent;
    PULSE_CHECK(rapid.readBackup(rapidIds[3], newestContent).ok);
    PULSE_EQ(newestContent, std::string("beta\n"));
}
