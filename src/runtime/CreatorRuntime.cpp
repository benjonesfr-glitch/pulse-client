#include "runtime/CreatorRuntime.hpp"
#include "runtime/EditorRuntime.hpp"
#include "runtime/RuntimeSupport.hpp"

#include <Geode/modify/EditorUI.hpp>
#include <Geode/utils/Keyboard.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace geode::prelude;
using namespace pulse::runtime;
using pulse::editor::CircleParams;
using pulse::editor::CubicBezierParams;
using pulse::editor::DecorationParams;
using pulse::editor::EditorObject;
using pulse::editor::GradientStripParams;
using pulse::editor::LineParams;
using pulse::editor::QuadraticBezierParams;
using pulse::editor::RectangleParams;
using pulse::editor::Rgb;
using pulse::editor::SpiralParams;
using pulse::editor::StructureGenerator;
using pulse::editor::WaveformParams;

namespace pulse::runtime::creatorrt {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSpawnSpacing = 30.0;

geode::ListenerHandle gCreatorKeyListener;
bool gCreatorListenerInstalled = false;

void recenter(std::vector<EditorObject>& objects) {
    if (objects.empty()) return;
    double minX = objects.front().x, maxX = objects.front().x;
    double minY = objects.front().y, maxY = objects.front().y;
    for (const EditorObject& object : objects) {
        minX = std::min(minX, object.x);
        maxX = std::max(maxX, object.x);
        minY = std::min(minY, object.y);
        maxY = std::max(maxY, object.y);
    }
    const double cx = (minX + maxX) * 0.5;
    const double cy = (minY + maxY) * 0.5;
    for (EditorObject& object : objects) {
        object.x -= cx;
        object.y -= cy;
    }
}

int settingInt(std::string_view module, std::string_view key, int fallback, int lo, int hi) {
    return std::clamp(iSetting(module, key, fallback), lo, hi);
}

double settingDouble(std::string_view module, std::string_view key, double fallback, double lo, double hi) {
    return std::clamp(fSetting(module, key, fallback), lo, hi);
}

Rgb mixColor(Rgb a, Rgb b, double t) {
    const double clamped = std::clamp(t, 0.0, 1.0);
    auto mix = [&](std::uint8_t x, std::uint8_t y) {
        return static_cast<std::uint8_t>(std::lround(static_cast<double>(x) + (static_cast<double>(y) - static_cast<double>(x)) * clamped));
    };
    return Rgb{mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

Rgb paletteColor(std::string_view palette, double t) {
    const double clamped = std::clamp(t, 0.0, 1.0);
    if (palette == "Sunset") {
        const Rgb stops[] = {Rgb{255, 94, 77}, Rgb{255, 158, 64}, Rgb{186, 73, 148}, Rgb{68, 42, 122}};
        const double scaled = clamped * 3.0;
        const int index = std::min(2, static_cast<int>(scaled));
        return mixColor(stops[index], stops[index + 1], scaled - static_cast<double>(index));
    }
    if (palette == "Ocean") {
        const Rgb stops[] = {Rgb{0, 180, 216}, Rgb{0, 119, 182}, Rgb{3, 4, 94}};
        const double scaled = clamped * 2.0;
        const int index = std::min(1, static_cast<int>(scaled));
        return mixColor(stops[index], stops[index + 1], scaled - static_cast<double>(index));
    }
    if (palette == "Monochrome") {
        const std::uint8_t v = static_cast<std::uint8_t>(std::lround(255.0 * (1.0 - clamped)));
        return Rgb{v, v, v};
    }
    if (palette == "Custom") {
        return mixColor(Rgb{255, 255, 255}, Rgb{0, 0, 0}, clamped);
    }
    // Rainbow: HSV sweep at full saturation/value.
    const double hue = clamped * 360.0;
    const double c = 1.0;
    const double x = 1.0 - std::fabs(std::fmod(hue / 60.0, 2.0) - 1.0);
    double r = 0.0, g = 0.0, b = 0.0;
    if (hue < 60.0) { r = c; g = x; }
    else if (hue < 120.0) { r = x; g = c; }
    else if (hue < 180.0) { g = c; b = x; }
    else if (hue < 240.0) { g = x; b = c; }
    else if (hue < 300.0) { r = x; b = c; }
    else { r = c; b = x; }
    return Rgb{static_cast<std::uint8_t>(std::lround(r * 255.0)),
               static_cast<std::uint8_t>(std::lround(g * 255.0)),
               static_cast<std::uint8_t>(std::lround(b * 255.0))};
}

void runStructureGenerator() {
    const std::string shape = sSetting("creator.structure-generator", "shape", "Rectangle");
    const int count = settingInt("creator.structure-generator", "count", 64, 1, 4096);
    const double spacing = settingDouble("creator.structure-generator", "spacing", 30.0, 1.0, 480.0);
    const int seed = settingInt("creator.structure-generator", "seed", 1337, 0, 1000000);
    const int maxObjects = settingInt("creator.structure-generator", "max-objects", 1024, 1, 8192);
    const bool symmetry = bSetting("creator.structure-generator", "symmetry", false);

    std::vector<EditorObject> objects;
    if (shape == "Line") {
        LineParams params;
        params.start = {0.0, 0.0};
        params.end = {spacing * static_cast<double>(count), 0.0};
        params.segments = std::max(1, count - 1);
        params.maxObjects = maxObjects;
        objects = StructureGenerator::line(params);
    } else if (shape == "Circle") {
        CircleParams params;
        params.radius = std::max(1.0, spacing * static_cast<double>(count) / (2.0 * kPi));
        params.segments = std::clamp(count, 3, 1024);
        params.maxObjects = maxObjects;
        objects = StructureGenerator::circle(params);
    } else if (shape == "Bezier") {
        CubicBezierParams params;
        const double s = spacing;
        params.start = {-2.0 * s, 0.0};
        params.control1 = {-0.7 * s, 1.5 * s};
        params.control2 = {0.7 * s, -1.5 * s};
        params.end = {2.0 * s, 0.0};
        params.segments = std::max(2, std::min(count - 1, 2048));
        params.maxObjects = maxObjects;
        objects = StructureGenerator::cubicBezier(params);
    } else if (shape == "Spiral") {
        SpiralParams params;
        const double turns = std::max(1.0, static_cast<double>(count) / 24.0);
        params.startRadius = spacing * 0.05;
        params.endRadius = spacing * turns;
        params.turns = turns;
        params.segments = std::max(1, count - 1);
        params.maxObjects = maxObjects;
        objects = StructureGenerator::spiral(params);
    } else if (shape == "Waveform") {
        WaveformParams params;
        params.startX = -spacing * static_cast<double>(count) * 0.5;
        params.length = spacing * static_cast<double>(count);
        params.amplitude = spacing;
        params.frequency = std::max(1.0, static_cast<double>(count) / 32.0);
        params.samples = std::max(1, count - 1);
        params.maxObjects = maxObjects;
        objects = StructureGenerator::waveform(params);
    } else if (shape == "Gradient Strip") {
        GradientStripParams params;
        params.width = spacing * static_cast<double>(count);
        params.height = spacing;
        params.steps = count;
        params.maxObjects = maxObjects;
        objects = StructureGenerator::gradientStrip(params);
        for (EditorObject& object : objects) {
            object.scaleX = 1.0;
            object.scaleY = 1.0;
        }
    } else if (shape == "Random Decoration") {
        DecorationParams params;
        const double half = spacing * static_cast<double>(count) * 0.25;
        params.count = count;
        params.seed = static_cast<std::uint32_t>(seed);
        params.minX = -half;
        params.maxX = half;
        params.minY = -half;
        params.maxY = half;
        params.maxObjects = maxObjects;
        objects = StructureGenerator::randomDecoration(params);
    } else {
        RectangleParams params;
        const int side = std::max(1, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(count)))));
        params.width = spacing * static_cast<double>(side);
        params.height = spacing * static_cast<double>(side);
        params.x = -params.width * 0.5;
        params.y = -params.height * 0.5;
        params.filled = true;
        params.spacing = spacing;
        params.maxObjects = maxObjects;
        objects = StructureGenerator::rectangle(params);
    }

    recenter(objects);
    if (symmetry && !objects.empty()) {
        objects = StructureGenerator::mirrorHorizontal(objects, 0.0, maxObjects);
    }
    spawnGenerated(objects, maxObjects);
}

void runGradientGenerator() {
    const std::string direction = sSetting("creator.gradient-generator", "direction", "Horizontal");
    const int steps = settingInt("creator.gradient-generator", "steps", 16, 2, 512);
    const std::string palette = sSetting("creator.gradient-generator", "palette", "Rainbow");
    const bool dither = bSetting("creator.gradient-generator", "dither", false);

    std::vector<EditorObject> objects;
    objects.reserve(static_cast<std::size_t>(steps));
    for (int i = 0; i < steps; ++i) {
        double t = steps > 1 ? static_cast<double>(i) / static_cast<double>(steps - 1) : 0.0;
        if (dither) {
            t += ((i % 2) ? 0.5 : -0.5) / static_cast<double>(steps);
            t = std::clamp(t, 0.0, 1.0);
        }
        const Rgb color = paletteColor(palette, t);
        EditorObject object;
        object.id = i + 1;
        object.scaleX = 1.0;
        object.scaleY = 1.0;
        const double offset = (static_cast<double>(i) - static_cast<double>(steps - 1) * 0.5) * kSpawnSpacing;
        if (direction == "Vertical") {
            object.x = 0.0;
            object.y = offset;
        } else if (direction == "Diagonal") {
            object.x = offset;
            object.y = offset;
        } else if (direction == "Radial") {
            const double angle = 2.0 * kPi * static_cast<double>(i) / static_cast<double>(steps);
            const double radius = kSpawnSpacing * std::sqrt(static_cast<double>(steps)) * 0.5;
            object.x = std::cos(angle) * radius;
            object.y = std::sin(angle) * radius;
        } else {
            object.x = offset;
            object.y = 0.0;
        }
        object.props["gradientT"] = t;
        object.props["red"] = static_cast<double>(color.r);
        object.props["green"] = static_cast<double>(color.g);
        object.props["blue"] = static_cast<double>(color.b);
        object.props["colorIndex"] = static_cast<double>(i);
        objects.push_back(std::move(object));
    }
    spawnGenerated(objects, steps);
}

void runBezierGenerator() {
    const std::string degree = sSetting("creator.bezier-generator", "degree", "Cubic");
    const int segments = settingInt("creator.bezier-generator", "segments", 32, 2, 2048);
    const bool handles = bSetting("creator.bezier-generator", "handles", true);
    const bool closed = bSetting("creator.bezier-generator", "closed", false);

    std::vector<EditorObject> objects;
    std::vector<pulse::editor::Vec2> controlPoints;
    if (degree == "Quadratic") {
        QuadraticBezierParams params;
        params.start = {-120.0, 0.0};
        params.control = {0.0, 160.0};
        params.end = {120.0, 0.0};
        params.segments = segments;
        params.maxObjects = 4096;
        objects = StructureGenerator::quadraticBezier(params);
        controlPoints = {params.start, params.control, params.end};
    } else {
        CubicBezierParams params;
        params.start = {-180.0, 0.0};
        params.control1 = {-60.0, 140.0};
        params.control2 = {60.0, -140.0};
        params.end = {180.0, 0.0};
        params.segments = segments;
        params.maxObjects = 4096;
        objects = StructureGenerator::cubicBezier(params);
        controlPoints = {params.start, params.control1, params.control2, params.end};
    }

    int nextId = 1;
    for (const EditorObject& object : objects) nextId = std::max(nextId, object.id + 1);
    if (handles) {
        for (const pulse::editor::Vec2& point : controlPoints) {
            if (objects.size() >= 8192) break;
            EditorObject handle;
            handle.id = nextId++;
            handle.x = point.x;
            handle.y = point.y;
            handle.scaleX = 0.5;
            handle.scaleY = 0.5;
            handle.props["handle"] = 1.0;
            objects.push_back(std::move(handle));
        }
    }
    if (closed && !objects.empty() && objects.size() < 8192) {
        EditorObject closing = objects.front();
        closing.id = nextId++;
        closing.props["closing"] = 1.0;
        objects.push_back(std::move(closing));
    }
    recenter(objects);
    spawnGenerated(objects, 8192);
}

void runCircleGenerator() {
    const int points = settingInt("creator.circle-generator", "points", 24, 3, 1024);
    const bool filled = bSetting("creator.circle-generator", "filled", false);
    const double radius = settingDouble("creator.circle-generator", "radius", 60.0, 1.0, 5000.0);
    const double startAngle = settingDouble("creator.circle-generator", "start-angle", 0.0, -360.0, 360.0);

    std::vector<EditorObject> objects;
    if (!filled) {
        CircleParams params;
        params.radius = radius;
        params.segments = points;
        params.startAngle = startAngle;
        params.closed = true;
        params.maxObjects = points + 4;
        objects = StructureGenerator::circle(params);
    } else {
        // Filled circle: deterministic lattice fill bounded by the point grid.
        const int grid = std::max(3, static_cast<int>(std::ceil(std::sqrt(static_cast<double>(points)))));
        const double step = (2.0 * radius) / static_cast<double>(grid);
        int id = 1;
        for (int iy = 0; iy <= grid && objects.size() < 8192; ++iy) {
            for (int ix = 0; ix <= grid && objects.size() < 8192; ++ix) {
                const double x = -radius + step * static_cast<double>(ix);
                const double y = -radius + step * static_cast<double>(iy);
                if (x * x + y * y > radius * radius + 1e-6) continue;
                EditorObject object;
                object.id = id++;
                object.x = x;
                object.y = y;
                object.scaleX = 1.0;
                object.scaleY = 1.0;
                objects.push_back(std::move(object));
            }
        }
    }
    spawnGenerated(objects, 8192);
}

void runSpiralGenerator() {
    const int points = settingInt("creator.spiral-generator", "points", 96, 8, 4096);
    const double turns = settingDouble("creator.spiral-generator", "turns", 3.0, 0.5, 32.0);
    const double spacing = settingDouble("creator.spiral-generator", "spacing", 20.0, 1.0, 480.0);
    const std::string direction = sSetting("creator.spiral-generator", "direction", "Clockwise");

    SpiralParams params;
    params.startRadius = std::max(0.5, spacing * 0.05);
    params.endRadius = std::max(params.startRadius + 1.0, spacing * turns);
    params.turns = direction == "Counter Clockwise" ? -turns : turns;
    params.segments = std::max(1, points - 1);
    params.maxObjects = points + 4;
    const std::vector<EditorObject> objects = StructureGenerator::spiral(params);
    spawnGenerated(objects, 8192);
}

void onCreatorKey(geode::KeyboardInputData& data) {
    if (data.action != geode::KeyboardInputData::Action::Press) return;
    if (!editorrt::editorActive()) return;
    const std::uint8_t mods = editorrt::modifierBits(data);
    const bool ctrl = (mods & 2u) != 0;
    const bool alt = (mods & 4u) != 0;
    if (!ctrl || !alt) return;

    if (editorrt::keyMatches(data, 0x31)) {
        if (enabled("creator.structure-generator")) runStructureGenerator();
    } else if (editorrt::keyMatches(data, 0x32)) {
        if (enabled("creator.gradient-generator")) runGradientGenerator();
    } else if (editorrt::keyMatches(data, 0x33)) {
        if (enabled("creator.bezier-generator")) runBezierGenerator();
    } else if (editorrt::keyMatches(data, 0x34)) {
        if (enabled("creator.circle-generator")) runCircleGenerator();
    } else if (editorrt::keyMatches(data, 0x35)) {
        if (enabled("creator.spiral-generator")) runSpiralGenerator();
    }
}

void ensureCreatorKeyListener() {
    if (gCreatorListenerInstalled) return;
    gCreatorListenerInstalled = true;
    gCreatorKeyListener = geode::KeyboardInputEvent().listen([](geode::KeyboardInputData& data) {
        onCreatorKey(data);
    });
}

} // namespace

void installCreatorKeyListener() {
    ensureCreatorKeyListener();
}

bool spawnGenerated(const std::vector<EditorObject>& objects, int maxObjects) {
    if (!editorrt::editorActive()) {
        editorrt::showStatus("Open the level editor to generate objects");
        return false;
    }
    LevelEditorLayer* layer = editorrt::activeLayer();
    if (!layer) return false;
    const cocos2d::CCPoint center = editorrt::viewCenterWorld(layer);
    const int cap = std::clamp(maxObjects, 1, 8192);
    int spawned = 0;
    for (const EditorObject& object : objects) {
        if (spawned >= cap) break;
        if (!std::isfinite(object.x) || !std::isfinite(object.y)) continue;
        const cocos2d::CCPoint position{center.x + static_cast<float>(object.x), center.y + static_cast<float>(object.y)};
        GameObject* created = layer->createObject(1, position, false);
        if (!created) continue;
        created->setRotation(static_cast<float>(object.rotation));
        created->setScaleX(static_cast<float>(std::clamp(object.scaleX, 0.05, 64.0)));
        created->setScaleY(static_cast<float>(std::clamp(object.scaleY, 0.05, 64.0)));
        layer->objectMoved(created);
        ++spawned;
    }
    if (spawned > 0) {
        editorrt::showStatus("Generator: created " + std::to_string(spawned) + " object(s)");
        geode::log::info("PULSE creator generator spawned {} objects", spawned);
        return true;
    }
    editorrt::showStatus("Generator produced no objects");
    return false;
}

} // namespace pulse::runtime::creatorrt

class $modify(PulseCreatorRuntimeUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        pulse::runtime::creatorrt::installCreatorKeyListener();
        return true;
    }
};
