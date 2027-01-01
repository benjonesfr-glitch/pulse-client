#include "runtime/EditorRuntime.hpp"
#include "runtime/RuntimeSupport.hpp"

#include "editor/Creator.hpp"
#include "editor/EditorAnalysis.hpp"

#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace pulse::runtime::editorrt {

LevelEditorLayer* activeLayer() {
    return LevelEditorLayer::get();
}

EditorUI* activeUI() {
    if (LevelEditorLayer* layer = activeLayer()) {
        if (layer->m_editorUI) return layer->m_editorUI;
    }
    return EditorUI::get();
}

bool editorActive() {
    return activeLayer() != nullptr && activeUI() != nullptr && !PulseClient::get().panelOpen();
}

cocos2d::CCPoint viewCenterWorld(LevelEditorLayer* layer) {
    if (!layer) return {0.f, 0.f};
    cocos2d::CCNode* objectLayer = layer->m_objectLayer;
    if (!objectLayer) return {0.f, 0.f};
    const cocos2d::CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    const cocos2d::CCPoint origin = objectLayer->getPosition();
    float scale = objectLayer->getScale();
    if (!(scale > 0.01f) || scale > 100.f) scale = 1.f;
    return {(win.width * 0.5f - origin.x) / scale, (win.height * 0.5f - origin.y) / scale};
}

std::string levelNameFor(LevelEditorLayer* layer) {
    if (!layer) return "editor";
    if (layer->m_level && !layer->m_level->m_levelName.empty()) return layer->m_level->m_levelName;
    return "editor";
}

void showStatus(std::string text) {
    status(std::move(text));
}

namespace {

using Clock = std::chrono::steady_clock;

geode::ListenerHandle gKeyListener;
bool gListenerInstalled = false;
Clock::time_point gLastTimedBackup{};

// Grid state tracked per live EditorUI so disabling a grid module restores the
// values the editor had before we touched them.
EditorUI* gGridUI = nullptr;
bool gGridOrigCustomEnabled = false;
float gGridOrigCustomSize = 15.f;
bool gGridApplied = false;

std::vector<GameObject*> allObjects(LevelEditorLayer* layer) {
    std::vector<GameObject*> result;
    if (!layer) return result;
    result.reserve(layer->m_objectVector.size());
    for (GameObject* object : layer->m_objectVector) {
        if (object) result.push_back(object);
    }
    return result;
}

std::vector<GameObject*> selectedObjects(EditorUI* ui) {
    std::vector<GameObject*> result;
    if (!ui) return result;
    cocos2d::CCArray* arr = ui->getSelectedObjects();
    if (!arr) return result;
    const unsigned int count = arr->count();
    result.reserve(count);
    for (unsigned int i = 0; i < count; ++i) {
        if (auto* object = static_cast<GameObject*>(arr->objectAtIndex(i))) result.push_back(object);
    }
    return result;
}

std::vector<GameObject*> dedupe(std::vector<GameObject*> objects) {
    std::vector<GameObject*> out;
    out.reserve(objects.size());
    for (GameObject* object : objects) {
        if (!object) continue;
        if (std::find(out.begin(), out.end(), object) == out.end()) out.push_back(object);
    }
    return out;
}

void setSelection(EditorUI* ui, std::vector<GameObject*> const& objects, bool additive) {
    if (!ui) return;
    std::vector<GameObject*> merged;
    if (additive) merged = selectedObjects(ui);
    merged.insert(merged.end(), objects.begin(), objects.end());
    merged = dedupe(std::move(merged));

    cocos2d::CCArray* arr = cocos2d::CCArray::create();
    if (!arr) return;
    for (GameObject* object : merged) arr->addObject(object);
    ui->deselectAll();
    if (arr->count() > 0) ui->selectObjects(arr, true);
}

bool hasGroup(GameObject* object, int group) {
    if (!object || !object->m_groups) return false;
    const int count = std::clamp(static_cast<int>(object->m_groupCount), 0, 10);
    for (int i = 0; i < count; ++i) {
        if (static_cast<int>((*object->m_groups)[static_cast<std::size_t>(i)]) == group) return true;
    }
    return false;
}

void moveObjectBy(LevelEditorLayer* layer, GameObject* object, float dx, float dy) {
    if (!layer || !object) return;
    // LevelEditorLayer::objectMoved has no Windows binding address in 2.2091.
    // EditorUI::moveObject is the Windows-bound editor move path (win 0x1fee70).
    EditorUI* ui = layer->m_editorUI ? layer->m_editorUI : EditorUI::get();
    if (ui) {
        ui->moveObject(object, {dx, dy});
        return;
    }
    const cocos2d::CCPoint pos = object->getPosition();
    object->setPosition({pos.x + dx, pos.y + dy});
}

std::string fmtFloat(float value, int decimals = 1) {
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, value);
    return buf;
}

std::string inspectorLine(GameObject* object) {
    std::string out;
    out += "ID " + std::to_string(object->m_objectID);
    if (bSetting("editor.object-inspector", "show-transform", true)) {
        const cocos2d::CCPoint pos = object->getPosition();
        out += " | pos " + fmtFloat(pos.x) + "," + fmtFloat(pos.y);
        out += " rot " + fmtFloat(object->getRotation());
        out += " scale " + fmtFloat(object->getScaleX(), 2) + "x" + fmtFloat(object->getScaleY(), 2);
    }
    if (bSetting("editor.object-inspector", "show-groups", true)) {
        out += " | groups [";
        bool first = true;
        if (object->m_groups) {
            const int count = std::clamp(static_cast<int>(object->m_groupCount), 0, 10);
            for (int i = 0; i < count; ++i) {
                if (!first) out += ",";
                out += std::to_string(static_cast<int>((*object->m_groups)[static_cast<std::size_t>(i)]));
                first = false;
            }
        }
        out += "]";
    }
    if (bSetting("editor.object-inspector", "show-color", true)) {
        int baseColor = object->m_baseColor ? object->m_baseColor->m_colorID : 0;
        int detailColor = object->m_detailColor ? object->m_detailColor->m_colorID : 0;
        out += " | color " + std::to_string(baseColor) + "/" + std::to_string(detailColor);
    }
    return out;
}

void reportSelection(GameObject* object) {
    if (!enabled("editor.object-inspector") || !object) return;
    showStatus(inspectorLine(object));
}

void applyInspectorForSelection(EditorUI* ui) {
    if (!enabled("editor.object-inspector")) return;
    const auto selected = selectedObjects(ui);
    if (selected.empty()) return;
    if (selected.size() == 1) {
        showStatus(inspectorLine(selected.front()));
    } else {
        showStatus(std::to_string(selected.size()) + " objects selected (last ID " +
                   std::to_string(selected.back()->m_objectID) + ")");
    }
}

void refreshGrid(EditorUI* ui) {
    if (!ui) return;
    if (gGridUI != ui) {
        gGridUI = ui;
        gGridOrigCustomEnabled = ui->m_customGridEnabled;
        gGridOrigCustomSize = ui->m_customGridSize;
        gGridApplied = false;
    }
    const bool custom = enabled("editor.custom-grid") && bSetting("editor.custom-grid", "enabled", true);
    const bool sized = enabled("editor.grid-size");
    if (!custom && !sized) {
        if (gGridApplied) {
            ui->setCustomGridEnabled(gGridOrigCustomEnabled);
            ui->setCustomGridNodeSize(gGridOrigCustomSize);
            gGridApplied = false;
        }
        return;
    }
    if (!ui->m_customGridEnabled) ui->setCustomGridEnabled(true);
    if (sized) {
        float width = static_cast<float>(std::clamp(iSetting("editor.grid-size", "width", 30), 4, 480));
        // GD's custom grid is square: one scalar node size for both axes.
        if (!(std::fabs(ui->m_customGridSize - width) < 0.01f)) ui->setCustomGridNodeSize(width);
    }
    gGridApplied = true;
}

float clampZoomValue(float zoom) {
    if (!enabled("editor.extended-zoom")) return zoom;
    float minZoom = static_cast<float>(fSetting("editor.extended-zoom", "min-zoom", 0.10));
    float maxZoom = static_cast<float>(fSetting("editor.extended-zoom", "max-zoom", 8.0));
    minZoom = std::clamp(minZoom, 0.01f, 2.0f);
    maxZoom = std::clamp(maxZoom, 0.05f, 64.0f);
    if (minZoom > maxZoom) std::swap(minZoom, maxZoom);
    return std::clamp(zoom, minZoom, maxZoom);
}

void applyZoomStep(EditorUI* ui, bool zoomIn) {
    if (!ui) return;
    const float step = static_cast<float>(std::clamp(fSetting("editor.zoom-increment", "step", 0.10), 0.01, 1.0));
    const bool snap = bSetting("editor.zoom-increment", "snap-presets", true);
    float current = ui->m_editorZoom;
    if (!(current > 0.f)) current = 1.f;
    float target = current;
    if (snap) {
        static constexpr float presets[] = {0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f};
        target = -1.f;
        if (zoomIn) {
            for (float preset : presets) {
                if (preset > current + 1e-4f) {
                    target = preset;
                    break;
                }
            }
        } else {
            for (auto it = std::rbegin(presets); it != std::rend(presets); ++it) {
                if (*it < current - 1e-4f) {
                    target = *it;
                    break;
                }
            }
        }
        if (target < 0.f) target = current + (zoomIn ? step : -step);
    } else {
        target = current + (zoomIn ? step : -step);
    }
    target = clampZoomValue(std::clamp(target, 0.01f, 64.f));
    if (std::fabs(target - current) < 1e-4f) return;
    ui->updateZoom(target);
}

std::filesystem::path backupRoot() {
    const std::filesystem::path root = PulseClient::get().dataDir() / "editor-backups";
    std::error_code ec;
    std::filesystem::create_directories(root, ec);
    return root;
}

bool createSnapshot(LevelEditorLayer* layer, std::string_view label, std::string_view content, bool announce) {
    if (!layer || content.empty()) return false;
    const int keep = std::clamp(iSetting("editor.auto-backups", "keep", 10), 1, 100);
    editor::BackupManager manager(backupRoot());
    editor::BackupEntry entry;
    OperationResult result = manager.createBackup(label, content, &entry);
    if (!result) {
        geode::log::warn("PULSE editor backup failed: {}", result.message);
        return false;
    }
    (void)manager.pruneOlderThan(static_cast<std::size_t>(keep));
    if (announce) {
        showStatus("Backup saved (" + std::to_string(entry.sizeBytes) + " B, keeping " + std::to_string(keep) + ")");
    }
    return true;
}

std::string timestampText() {
    const std::string mode = sSetting("editor.save-info", "time-format", "Local");
    const bool utc = mode == "UTC" || mode == "ISO 8601";
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    if (utc) gmtime_s(&tm, &now);
    else localtime_s(&tm, &now);
#else
    if (utc) gmtime_r(&now, &tm);
    else localtime_r(&now, &tm);
#endif
    char buf[64];
    std::strftime(buf, sizeof(buf), utc ? "%Y-%m-%dT%H:%M:%SZ" : "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}

void announceSaveInfo(LevelEditorLayer* layer) {
    if (!layer || !enabled("editor.save-info")) return;
    std::string text = "Saved";
    if (bSetting("editor.save-info", "object-count", true)) {
        const std::size_t objects = layer->m_objectVector.size();
        text += " | objects " + std::to_string(objects);
    }
    if (bSetting("editor.save-info", "group-count", true)) {
        std::unordered_set<int> groups;
        for (GameObject* object : layer->m_objectVector) {
            if (!object || !object->m_groups) continue;
            const int count = std::clamp(static_cast<int>(object->m_groupCount), 0, 10);
            for (int i = 0; i < count; ++i) {
                const int g = static_cast<int>((*object->m_groups)[static_cast<std::size_t>(i)]);
                if (g > 0) groups.insert(g);
            }
        }
        text += " | groups " + std::to_string(groups.size());
    }
    if (bSetting("editor.save-info", "timestamp", true)) {
        text += " | " + timestampText();
    }
    showStatus(text);
    geode::log::info("PULSE editor save: {}", text);
}

void nudgeSelection(LevelEditorLayer* layer, EditorUI* ui, float dx, float dy) {
    if (!layer || !ui) return;
    const auto selected = selectedObjects(ui);
    if (selected.empty()) {
        showStatus("Nudge: no objects selected");
        return;
    }
    for (GameObject* object : selected) moveObjectBy(layer, object, dx, dy);
    showStatus("Moved " + std::to_string(selected.size()) + " object(s) by " + fmtFloat(dx, 2) + "," + fmtFloat(dy, 2));
}

void selectById(LevelEditorLayer* layer, EditorUI* ui) {
    const std::string mode = sSetting("editor.select-id", "mode", "Exact");
    if (mode == "List") {
        showStatus("Select by ID: List mode has no runtime id list; use Exact or Range");
        return;
    }
    int target = iSetting("editor.select-id", "object-id", 1);
    int rangeEnd = iSetting("editor.select-id", "range-end", target);
    if (mode == "Range" && rangeEnd < target) std::swap(rangeEnd, target);
    const bool additive = bSetting("editor.select-id", "additive", false);
    std::vector<GameObject*> matches;
    for (GameObject* object : allObjects(layer)) {
        const int id = object->m_objectID;
        if ((mode == "Range" && id >= target && id <= rangeEnd) || (mode != "Range" && id == target)) {
            matches.push_back(object);
        }
    }
    setSelection(ui, matches, additive);
    showStatus("Selected " + std::to_string(matches.size()) + " object(s) by ID");
}

void selectByGroup(LevelEditorLayer* layer, EditorUI* ui) {
    const int group = iSetting("editor.select-group", "group", 1);
    const bool additive = bSetting("editor.select-group", "additive", false);
    std::vector<GameObject*> matches;
    for (GameObject* object : allObjects(layer)) {
        if (hasGroup(object, group)) matches.push_back(object);
    }
    setSelection(ui, matches, additive);
    showStatus("Selected " + std::to_string(matches.size()) + " object(s) in group " + std::to_string(group));
}

void selectByColor(LevelEditorLayer* layer, EditorUI* ui) {
    const std::string channel = sSetting("editor.select-color", "channel", "All");
    if (channel == "Background") {
        showStatus("Select by Color: background channel selection is not exposed by EditorUI");
        return;
    }
    const auto current = selectedObjects(ui);
    if (current.empty()) {
        showStatus("Select by Color: select an object first to sample its colour");
        return;
    }
    GameObject* sample = current.front();
    const int baseTarget = sample->m_baseColor ? sample->m_baseColor->m_colorID : 0;
    const int detailTarget = sample->m_detailColor ? sample->m_detailColor->m_colorID : 0;
    const bool checkBase = channel != "Detail";
    const bool checkDetail = channel != "Base";
    const bool additive = bSetting("editor.select-color", "additive", false);
    std::vector<GameObject*> matches;
    for (GameObject* object : allObjects(layer)) {
        bool match = false;
        if (checkBase && object->m_baseColor && object->m_baseColor->m_colorID == baseTarget) match = true;
        if (checkDetail && object->m_detailColor && object->m_detailColor->m_colorID == detailTarget) match = true;
        if (match) matches.push_back(object);
    }
    setSelection(ui, matches, additive);
    showStatus("Selected " + std::to_string(matches.size()) + " object(s) by colour");
}

void selectByLayer(LevelEditorLayer* layer, EditorUI* ui) {
    int minLayer = std::clamp(iSetting("editor.select-layer", "layer-min", 0), 0, 64);
    int maxLayer = std::clamp(iSetting("editor.select-layer", "layer-max", 0), 0, 64);
    if (maxLayer < minLayer) std::swap(minLayer, maxLayer);
    const bool additive = bSetting("editor.select-layer", "additive", false);
    std::vector<GameObject*> matches;
    for (GameObject* object : allObjects(layer)) {
        const int layerIndex = static_cast<int>(object->m_editorLayer);
        if (layerIndex >= minLayer && layerIndex <= maxLayer) matches.push_back(object);
    }
    setSelection(ui, matches, additive);
    showStatus("Selected " + std::to_string(matches.size()) + " object(s) in layers " + std::to_string(minLayer) + "-" +
               std::to_string(maxLayer));
}

void selectByZOrder(LevelEditorLayer* layer, EditorUI* ui) {
    const std::string mode = sSetting("editor.select-z-order", "mode", "Exact");
    const int zMin = iSetting("editor.select-z-order", "z-min", 0);
    const int zMax = iSetting("editor.select-z-order", "z-max", 0);
    const int lo = std::min(zMin, zMax);
    const int hi = std::max(zMin, zMax);
    const bool additive = false;
    std::vector<GameObject*> matches;
    for (GameObject* object : allObjects(layer)) {
        const int z = object->getZOrder();
        bool match = false;
        if (mode == "Range") match = z >= lo && z <= hi;
        else if (mode == "In Front Of") match = z > zMin;
        else if (mode == "Behind") match = z < zMin;
        else match = z == zMin;
        if (match) matches.push_back(object);
    }
    setSelection(ui, matches, additive);
    showStatus("Selected " + std::to_string(matches.size()) + " object(s) by Z order");
}

void invertSelection(LevelEditorLayer* layer, EditorUI* ui) {
    const std::vector<GameObject*> current = selectedObjects(ui);
    const bool visibleOnly = bSetting("editor.invert-selection", "visible-only", true);
    const bool keepLocked = bSetting("editor.invert-selection", "keep-locked-excluded", true);
    std::vector<GameObject*> matches;
    for (GameObject* object : allObjects(layer)) {
        if (std::find(current.begin(), current.end(), object) != current.end()) continue;
        if (visibleOnly && !object->isVisible()) continue;
        if (keepLocked && !ui->canSelectObject(object)) continue;
        matches.push_back(object);
    }
    setSelection(ui, matches, false);
    showStatus("Inverted selection: " + std::to_string(matches.size()) + " object(s)");
}

void alignSelection(LevelEditorLayer* layer, EditorUI* ui) {
    auto selected = selectedObjects(ui);
    if (selected.size() < 2) {
        showStatus("Align: select at least two objects");
        return;
    }
    const std::string axis = sSetting("editor.alignment", "axis", "Vertical");
    const std::string anchor = sSetting("editor.alignment", "anchor", "Center");
    const bool toSelection = bSetting("editor.alignment", "to-selection", true);
    float minX = selected.front()->getPosition().x, maxX = minX;
    float minY = selected.front()->getPosition().y, maxY = minY;
    for (GameObject* object : selected) {
        const cocos2d::CCPoint p = object->getPosition();
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    auto anchorValue = [&](float lo, float hi) {
        if (!toSelection) return 0.f;
        if (anchor == "Left/Top") return lo;
        if (anchor == "Right/Bottom") return hi;
        return (lo + hi) * 0.5f;
    };
    const float targetX = anchorValue(minX, maxX);
    const float targetY = anchorValue(minY, maxY);
    const bool alignX = axis == "Vertical" || axis == "Both";
    const bool alignY = axis == "Horizontal" || axis == "Both";
    for (GameObject* object : selected) {
        const cocos2d::CCPoint p = object->getPosition();
        const float dx = alignX ? targetX - p.x : 0.f;
        const float dy = alignY ? targetY - p.y : 0.f;
        if (dx != 0.f || dy != 0.f) moveObjectBy(layer, object, dx, dy);
    }
    showStatus("Aligned " + std::to_string(selected.size()) + " object(s) on " + axis);
}

void distributeSelection(LevelEditorLayer* layer, EditorUI* ui) {
    auto selected = selectedObjects(ui);
    if (selected.size() < 3) {
        showStatus("Distribute: select at least three objects");
        return;
    }
    const std::string axis = sSetting("editor.distribution", "axis", "Horizontal");
    const bool horizontal = axis != "Vertical";
    std::sort(selected.begin(), selected.end(), [&](GameObject* a, GameObject* b) {
        const cocos2d::CCPoint pa = a->getPosition();
        const cocos2d::CCPoint pb = b->getPosition();
        return horizontal ? pa.x < pb.x : pa.y < pb.y;
    });
    const float first = horizontal ? selected.front()->getPosition().x : selected.front()->getPosition().y;
    const float last = horizontal ? selected.back()->getPosition().x : selected.back()->getPosition().y;
    const float step = (last - first) / static_cast<float>(selected.size() - 1);
    for (std::size_t i = 1; i + 1 < selected.size(); ++i) {
        const cocos2d::CCPoint p = selected[i]->getPosition();
        const float target = first + step * static_cast<float>(i);
        const float dx = horizontal ? target - p.x : 0.f;
        const float dy = horizontal ? 0.f : target - p.y;
        if (dx != 0.f || dy != 0.f) moveObjectBy(layer, selected[i], dx, dy);
    }
    const bool equalSpacing = bSetting("editor.distribution", "equal-spacing", true);
    (void)equalSpacing; // Spacing is always equal between origins; outer-edge mode needs bounds.
    showStatus("Distributed " + std::to_string(selected.size()) + " object(s) on " + axis);
}

void editorNudgeStep(float& step) {
    if (enabled("editor.fine-move")) {
        step = static_cast<float>(std::clamp(fSetting("editor.fine-move", "step", 1.0), 0.05, 480.0));
        return;
    }
    if (enabled("editor.precise-move")) {
        step = static_cast<float>(std::clamp(fSetting("editor.precise-move", "step", 0.10), 0.01, 480.0));
        return;
    }
    step = 0.f;
}

void onEditorKey(geode::KeyboardInputData& data) {
    if (data.action == geode::KeyboardInputData::Action::Release) return;
    if (!editorActive()) return;
    const std::uint8_t mods = modifierBits(data);
    const bool alt = (mods & 4u) != 0;
    const bool ctrl = (mods & 2u) != 0;
    if (!alt || ctrl) return;

    LevelEditorLayer* layer = activeLayer();
    EditorUI* ui = activeUI();
    if (!layer || !ui) return;

    const bool press = data.action == geode::KeyboardInputData::Action::Press;

    if (keyMatches(data, 0x25) || keyMatches(data, 0x26) || keyMatches(data, 0x27) || keyMatches(data, 0x28)) {
        float step = 0.f;
        editorNudgeStep(step);
        if (step <= 0.f) return;
        float dx = 0.f, dy = 0.f;
        if (keyMatches(data, 0x25)) dx = -step;
        else if (keyMatches(data, 0x27)) dx = step;
        else if (keyMatches(data, 0x26)) dy = step;
        else if (keyMatches(data, 0x28)) dy = -step;
        nudgeSelection(layer, ui, dx, dy);
        return;
    }
    if (!press) return;

    if (keyMatches(data, 0x31) && enabled("editor.select-id")) selectById(layer, ui);
    else if (keyMatches(data, 0x32) && enabled("editor.select-group")) selectByGroup(layer, ui);
    else if (keyMatches(data, 0x33) && enabled("editor.select-color")) selectByColor(layer, ui);
    else if (keyMatches(data, 0x34) && enabled("editor.select-layer")) selectByLayer(layer, ui);
    else if (keyMatches(data, 0x35) && enabled("editor.select-z-order")) selectByZOrder(layer, ui);
    else if (keyMatches(data, 'I') && enabled("editor.invert-selection")) invertSelection(layer, ui);
    else if (keyMatches(data, 'A') && enabled("editor.alignment")) alignSelection(layer, ui);
    else if (keyMatches(data, 'D') && enabled("editor.distribution")) distributeSelection(layer, ui);
}

void ensureKeyListener() {
    if (gListenerInstalled) return;
    gListenerInstalled = true;
    gKeyListener = geode::KeyboardInputEvent().listen([](geode::KeyboardInputData& data) {
        onEditorKey(data);
    });
}

} // namespace
} // namespace pulse::runtime::editorrt

using namespace pulse::runtime;
using namespace pulse::runtime::editorrt;

class $modify(PulseEditorRuntimeUI, EditorUI) {
    bool init(LevelEditorLayer* layer) {
        if (!EditorUI::init(layer)) return false;
        ensureKeyListener();
        if (gGridUI != this) {
            gGridUI = this;
            gGridOrigCustomEnabled = m_customGridEnabled;
            gGridOrigCustomSize = m_customGridSize;
            gGridApplied = false;
        }
        refreshGrid(this);
        return true;
    }

    void draw() {
        refreshGrid(this);
        EditorUI::draw();
    }

    void updateZoom(float zoom) {
        EditorUI::updateZoom(clampZoomValue(zoom));
    }

    void updateZoom(float zoom, cocos2d::CCPoint point) {
        EditorUI::updateZoom(clampZoomValue(zoom), point);
    }

    void zoomIn(cocos2d::CCObject* sender) {
        if (!enabled("editor.zoom-increment")) {
            EditorUI::zoomIn(sender);
            return;
        }
        applyZoomStep(this, true);
    }

    void zoomOut(cocos2d::CCObject* sender) {
        if (!enabled("editor.zoom-increment")) {
            EditorUI::zoomOut(sender);
            return;
        }
        applyZoomStep(this, false);
    }

    bool findPassesFilters(GameObject* object) {
        if (!EditorUI::findPassesFilters(object)) return false;
        if (!enabled("editor.selection-filters") || !object) return true;
        if (!bSetting("editor.selection-filters", "triggers", true) && object->m_isTrigger) return false;
        if (!bSetting("editor.selection-filters", "decorative", true) && object->m_isDecoration) return false;
        return true;
    }

    void selectObject(GameObject* object, bool ignoreFilter) {
        EditorUI::selectObject(object, ignoreFilter);
        reportSelection(object);
    }

    void selectObjects(cocos2d::CCArray* objects, bool ignoreFilter) {
        EditorUI::selectObjects(objects, ignoreFilter);
        if (enabled("editor.object-inspector")) {
            if (objects && objects->count() == 1) {
                reportSelection(static_cast<GameObject*>(objects->objectAtIndex(0)));
            } else {
                applyInspectorForSelection(this);
            }
        }
    }
};

class $modify(PulseEditorRuntimeLayer, LevelEditorLayer) {
    bool init(GJGameLevel* level, bool noUI) {
        if (!LevelEditorLayer::init(level, noUI)) return false;
        gLastTimedBackup = Clock::now();
        return true;
    }

    void updateEditor(float dt) {
        LevelEditorLayer::updateEditor(dt);
        if (!enabled("editor.auto-backups")) return;
        const auto now = Clock::now();
        if (gLastTimedBackup.time_since_epoch().count() == 0) gLastTimedBackup = now;
        const int intervalMinutes = std::clamp(iSetting("editor.auto-backups", "interval", 5), 1, 120);
        if (now - gLastTimedBackup < std::chrono::seconds(intervalMinutes * 60)) return;
        gLastTimedBackup = now;
        const std::string content = getLevelString();
        if (content.empty()) return;
        createSnapshot(this, "auto-" + levelNameFor(this), content, true);
    }

    bool saveLevel() {
        const bool backup = enabled("editor.auto-backups") && bSetting("editor.auto-backups", "on-save", true);
        std::string before;
        if (backup) before = getLevelString();
        const bool ok = LevelEditorLayer::saveLevel();
        if (backup && !before.empty()) {
            createSnapshot(this, "before-save-" + levelNameFor(this), before, false);
            gLastTimedBackup = Clock::now();
        }
        if (ok) announceSaveInfo(this);
        return ok;
    }
};
