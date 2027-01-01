#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/Types.hpp"
#include "editor/Creator.hpp"

namespace pulse::editor {

struct SvgImportSettings {
    // Hard cap on emitted point objects. Elements beyond the cap are counted
    // in SvgImportResult::truncatedObjects and dropped deterministically.
    int maxObjects = 2048;
    // Samples around a full circle/ellipse. Clamped to [3, 1024].
    int curveSegments = 24;
    // Viewport used when the root <svg> omits width/height.
    double defaultWidth = 300.0;
    double defaultHeight = 150.0;
    // Apply element/group `transform` attributes. ViewBox mapping still runs.
    bool applyTransforms = true;
    int layer = 0;
    int startId = 1;
    // When > 0 every imported object receives this group; 0 emits no groups.
    int startGroup = 0;
};

struct SvgImportResult {
    std::vector<EditorObject> objects;
    double viewportWidth = 0.0;
    double viewportHeight = 0.0;
    double viewBoxX = 0.0;
    double viewBoxY = 0.0;
    double viewBoxWidth = 0.0;
    double viewBoxHeight = 0.0;
    bool truncated = false;
    int truncatedObjects = 0;
    int skippedElements = 0; // unsupported elements (defs, script, text, ...)
};

// Minimal, safe XML surface for shapes. Supported elements: svg, g, rect,
// circle, ellipse, line, polyline, polygon, path (M/L/H/V/Z, absolute and
// relative). Transforms: translate, scale, rotate, matrix, skewX, skewY.
// DOCTYPE/ENTITY declarations are rejected and no external data is resolved.
// Every emitted EditorObject is one transformed vertex (rotation 0, scale 1)
// with props["svgShape"] holding the numeric shape kind (1..7).
struct SvgImport {
    static constexpr int kShapeRect = 1;
    static constexpr int kShapeCircle = 2;
    static constexpr int kShapeEllipse = 3;
    static constexpr int kShapeLine = 4;
    static constexpr int kShapePolyline = 5;
    static constexpr int kShapePolygon = 6;
    static constexpr int kShapePath = 7;

    static OperationResult parse(std::string_view svg, const SvgImportSettings& settings, SvgImportResult& out);
    static OperationResult parse(std::string_view svg, SvgImportResult& out);
    // Returns objects only; malformed input yields an empty vector.
    static std::vector<EditorObject> import(std::string_view svg, const SvgImportSettings& settings = {});
};

using SvgImporter = SvgImport;

} // namespace pulse::editor
