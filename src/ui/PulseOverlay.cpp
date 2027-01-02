#include "ui/PulseOverlay.hpp"

#include "app/PulseClient.hpp"
#include "systems/Theme.hpp"
#include "ui/design/FontData.hpp"

#include <Geode/loader/Mod.hpp>
#include <Geode/utils/cocos.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <vector>

using cocos2d::CCDirector;
using cocos2d::CCLabelBMFont;
using cocos2d::CCLayerColor;
using cocos2d::CCNode;
using cocos2d::CCPoint;
using cocos2d::CCSize;
using cocos2d::ccColor3B;
using cocos2d::ccColor4B;
using cocos2d::ccColor4F;

namespace pulse {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr const char* kFontRegular = "pulse.client/pulse_regular.fnt";
constexpr const char* kFontMedium = "pulse.client/pulse_medium.fnt";

std::string toLower(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        if (c >= 'A' && c <= 'Z') out.push_back(static_cast<char>(c - 'A' + 'a'));
        else out.push_back(static_cast<char>(c));
    }
    return out;
}

// Modules the runtime treats as one-shot actions: toggling them fires once and
// auto-disables on the next frame. The overlay renders a play button instead
// of a checkbox so they never look like a toggle that refuses to stay on.
bool isOneShotAction(std::string_view id) {
    static constexpr std::string_view kActions[] = {
        "replay.pause", "replay.resume", "replay.stop", "replay.restart-playback",
        "replay.frame-step", "replay.metadata", "replay.duration", "replay.event-count",
        "replay.save", "replay.save-as", "replay.load", "replay.delete", "replay.duplicate",
        "replay.library", "replay.search", "replay.recovery", "replay.import",
        "replay.export", "replay.open-folder",
        "macro.insert-click", "macro.delete-click", "macro.move-click", "macro.adjust-hold",
        "macro.adjust-release", "macro.exact-timestamp", "macro.insert-ticks",
        "macro.remove-ticks", "macro.shift-inputs", "macro.copy", "macro.cut", "macro.paste",
        "macro.duplicate", "macro.undo", "macro.redo", "macro.merge", "macro.split",
        "macro.trim", "macro.swap-players", "macro.input-snapping",
        "macro.section-simulation", "macro.validation", "macro.original-comparison",
        "correction.frame-correction", "correction.reference-matching",
        "correction.automatic-replay-alignment", "correction.manual-alignment",
        "correction.early-input-correction", "correction.late-input-correction",
        "correction.replay-input-snapping", "correction.corrected-replay-comparison",
    };
    for (const auto action : kActions) {
        if (action == id) return true;
    }
    return false;
}

std::vector<std::string> tokenizeLower(std::string_view text) {
    std::vector<std::string> out;
    std::string cur;
    for (unsigned char c : text) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (!cur.empty()) { out.push_back(cur); cur.clear(); }
        } else {
            if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
            cur.push_back(static_cast<char>(c));
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

int editDistanceAtMostOne(const std::string& a, const std::string& b) {
    const int la = static_cast<int>(a.size());
    const int lb = static_cast<int>(b.size());
    if (std::abs(la - lb) > 1) return 2;
    int i = 0, j = 0, edits = 0;
    while (i < la && j < lb) {
        if (a[static_cast<std::size_t>(i)] == b[static_cast<std::size_t>(j)]) { ++i; ++j; continue; }
        if (++edits > 1) return 2;
        if (la > lb) { ++i; }
        else if (lb > la) { ++j; }
        else { ++i; ++j; }
    }
    if (i < la || j < lb) ++edits;
    return edits;
}

std::vector<std::string> splitWords(const std::string& lower) {
    std::vector<std::string> out;
    std::string cur;
    for (unsigned char c : lower) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            cur.push_back(static_cast<char>(c));
        } else if (!cur.empty()) {
            out.push_back(cur);
            cur.clear();
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

bool tokenMatchesField(const std::string& token, const std::string& fieldLower) {
    if (fieldLower.empty()) return false;
    if (fieldLower.find(token) != std::string::npos) return true;
    if (token.size() < 4) return false;
    for (const auto& word : splitWords(fieldLower)) {
        if (editDistanceAtMostOne(token, word) <= 1) return true;
    }
    return false;
}

bool ctrlDown() {
    return (GetKeyState(VK_CONTROL) & 0x8000) != 0;
}

// Decode one UTF-8 codepoint from text at index i; advances i.
std::uint32_t nextCodepoint(const std::string& text, std::size_t& i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x80) { ++i; return c; }
    if ((c & 0xE0) == 0xC0 && i + 1 < text.size()) {
        const std::uint32_t cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F);
        i += 2;
        return cp;
    }
    if ((c & 0xF0) == 0xE0 && i + 2 < text.size()) {
        const std::uint32_t cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6)
            | (static_cast<unsigned char>(text[i + 2]) & 0x3F);
        i += 3;
        return cp;
    }
    if ((c & 0xF8) == 0xF0 && i + 3 < text.size()) {
        const std::uint32_t cp = ((c & 0x07) << 18) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 12)
            | ((static_cast<unsigned char>(text[i + 2]) & 0x3F) << 6)
            | (static_cast<unsigned char>(text[i + 3]) & 0x3F);
        i += 4;
        return cp;
    }
    ++i;
    return c;
}

int glyphAdvance(bool medium, std::uint32_t codepoint) {
    if (medium) {
        for (int i = 0; i < fontdata::kMediumGlyphCount; ++i) {
            if (fontdata::kMediumGlyphs[i].codepoint == codepoint) return fontdata::kMediumGlyphs[i].advance;
        }
        return 15;
    }
    for (int i = 0; i < fontdata::kRegularGlyphCount; ++i) {
        if (fontdata::kRegularGlyphs[i].codepoint == codepoint) return fontdata::kRegularGlyphs[i].advance;
    }
    return 15;
}

std::string lowerCategoryKey(std::string key) {
    return toLower(key);
}

GLubyte byteOf(float v) {
    return static_cast<GLubyte>(std::clamp(v, 0.f, 1.f) * 255.f + 0.5f);
}

ccColor3B color3(const design::Color& c) {
    return ccColor3B{byteOf(c.r), byteOf(c.g), byteOf(c.b)};
}

std::string trimNumber(double value, int decimals) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), "%.*f", decimals, value);
    std::string out(buffer);
    if (out.find('.') != std::string::npos) {
        while (!out.empty() && out.back() == '0') out.pop_back();
        if (!out.empty() && out.back() == '.') out.pop_back();
    }
    if (out == "-0") out = "0";
    return out;
}

} // namespace

PulseOverlay::PulseOverlay() : m_client(&PulseClient::get()) {}

PulseOverlay::~PulseOverlay() = default;

PulseOverlay* PulseOverlay::shared() {
    static PulseOverlay* instance = nullptr;
    if (!instance) {
        instance = new PulseOverlay();
        if (!instance->init()) {
            delete instance;
            return nullptr;
        }
        instance->setID("pulse-overlay");
        instance->retain();
    }
    return instance;
}

// ---------------------------------------------------------------------------
// Lifecycle and environment
// ---------------------------------------------------------------------------

bool PulseOverlay::init() {
    if (!cocos2d::CCLayer::init()) return false;
    setTouchEnabled(true);
    setTouchMode(cocos2d::kCCTouchesOneByOne);
    setTouchPriority(cocos2d::kCCMenuHandlerPriority + 1);

    m_dim = CCLayerColor::create({0, 0, 0, 0}, 10.f, 10.f);
    m_dim->setAnchorPoint({0.f, 0.f});
    m_dim->setPosition({0.f, 0.f});
    m_dim->setVisible(false);
    addChild(m_dim, 0);

    m_baseDraw = cocos2d::CCDrawNode::create();
    addChild(m_baseDraw, 1);
    m_hoverDraw = cocos2d::CCDrawNode::create();
    addChild(m_hoverDraw, 2);
    m_baseLabels = CCNode::create();
    m_baseLabels->setAnchorPoint({0.f, 0.f});
    addChild(m_baseLabels, 3);
    m_dragDraw = cocos2d::CCDrawNode::create();
    addChild(m_dragDraw, 4);
    m_overDraw = cocos2d::CCDrawNode::create();
    addChild(m_overDraw, 5);
    m_overLabels = CCNode::create();
    m_overLabels->setAnchorPoint({0.f, 0.f});
    addChild(m_overLabels, 6);
    m_toastDraw = cocos2d::CCDrawNode::create();
    addChild(m_toastDraw, 7);
    m_toastLabel = CCLabelBMFont::create("", kFontRegular);
    if (m_toastLabel) {
        m_toastLabel->setAnchorPoint({0.f, 0.5f});
        m_toastLabel->setVisible(false);
        addChild(m_toastLabel, 8);
    }

    if (m_baseDraw) m_baseDraw->setVisible(false);
    if (m_baseLabels) m_baseLabels->setVisible(false);
    if (m_hoverDraw) m_hoverDraw->setVisible(false);
    if (m_dragDraw) m_dragDraw->setVisible(false);
    if (m_overDraw) m_overDraw->setVisible(false);
    if (m_overLabels) m_overLabels->setVisible(false);

    scheduleUpdate();
    return true;
}

void PulseOverlay::onAttachedToScene() {
    refreshEnvironment();
    loadUiState();
    calibrateFonts();
    refreshEnvironment();
    m_lastWinW = m_metrics.winW;
    m_lastWinH = m_metrics.winH;
    m_lastPpp = m_metrics.ppp;
    m_lastUiScale = m_uiScale;
    m_baseDirty = true;
    m_overDirty = true;
    m_overDirty = true;
    if (m_dim) {
        m_dim->setContentSize({m_metrics.winW, m_metrics.winH});
    }
}

void PulseOverlay::refreshEnvironment() {
    auto* director = CCDirector::sharedDirector();
    if (!director) return;
    const CCSize win = director->getWinSize();
    if (win.width > 1.f && win.height > 1.f) {
        m_metrics.winW = win.width;
        m_metrics.winH = win.height;
    }
    float ppp = 2.25f;
    if (auto* view = director->getOpenGLView()) {
        const CCSize frame = view->getFrameSize();
        if (frame.width > 1.f && m_metrics.winW > 1.f) {
            ppp = frame.width / m_metrics.winW;
        }
    }
    if (ppp < 0.25f || ppp > 16.f) ppp = 2.25f;
    m_metrics.ppp = ppp;
    m_metrics.uiScale = m_uiScale;
    m_pal = design::paletteFor(m_client ? m_client->activeTheme() : nullptr);
}

void PulseOverlay::calibrateFonts() {
    if (m_fontsCalibrated) return;
    auto measure = [](const char* fnt, float& outK) {
        auto* probe = CCLabelBMFont::create("M", fnt);
        if (!probe) { outK = 1.f; return; }
        const float width = probe->getContentSize().width;
        outK = width > 1.f ? (width / 23.f) : 1.f;
    };
    float kRegular = 1.f;
    float kMedium = 1.f;
    measure(kFontRegular, kRegular);
    measure(kFontMedium, kMedium);
    m_ptPerNativeRegular = std::max(kRegular, 0.05f);
    m_ptPerNativeMedium = std::max(kMedium, 0.05f);
    m_fontsCalibrated = true;
}

void PulseOverlay::applyTheme() {
    refreshEnvironment();
    markDirty();
}

void PulseOverlay::markDirty() {
    m_baseDirty = true;
    m_overDirty = true;
}

bool PulseOverlay::isOpen() const {
    return m_open;
}

void PulseOverlay::openPalette() {
    if (m_client) {
        if (!m_open) m_client->setPanelOpen(true);
    }
    setPanelVisible(true);
    m_searchFocused = true;
    markDirty();
}

void PulseOverlay::setPanelVisible(bool open) {
    if (m_open == open) {
        if (open) markDirty();
        return;
    }
    m_open = open;
    if (open) {
        refreshEnvironment();
        loadUiState();
        calibrateFonts();
        m_baseDirty = true;
        m_overDirty = true;
        m_hoverBase = -1;
        m_hoverOver = -1;
    } else {
        closePopover();
        m_dragMode = DragMode::None;
        m_touchActive = false;
        m_searchFocused = false;
        m_searchQuery.clear();
        m_favFilter = false;
        m_activeFilter = false;
        m_editActive = false;
        m_captureModule.clear();
        m_captureKey.clear();
        m_previewActive = false;
        m_hoverBase = -1;
        m_hoverOver = -1;
        if (m_dragDraw) m_dragDraw->clear();
        if (m_hoverDraw) m_hoverDraw->clear();
    }
    if (m_dim) m_dim->setVisible(open);
    if (m_baseDraw) m_baseDraw->setVisible(open);
    if (m_baseLabels) m_baseLabels->setVisible(open);
    if (m_hoverDraw) m_hoverDraw->setVisible(open);
    if (m_dragDraw) m_dragDraw->setVisible(open);
    if (m_overDraw) m_overDraw->setVisible(open);
    if (m_overLabels) m_overLabels->setVisible(open);
}

// ---------------------------------------------------------------------------
// Persistent UI state (config ui.v3)
// ---------------------------------------------------------------------------

void PulseOverlay::loadUiState() {
    if (m_uiLoaded || !m_client) return;
    m_uiLoaded = true;
    const auto& root = m_client->config().root();
    const auto& v3 = root.at("ui").at("v3");
    if (!v3.isObject()) return;

    if (v3.contains("scale")) {
        m_uiScale = std::clamp(static_cast<float>(v3.at("scale").asNumber(1.0)), 0.6f, 2.5f);
    }
    if (v3.contains("dim")) {
        m_dimPercent = std::clamp(static_cast<float>(v3.at("dim").asNumber(8.0)), 0.f, 70.f);
    }
    const auto& placements = v3.at("placements");
    if (placements.isObject()) {
        for (const auto& [key, value] : placements.asObject()) {
            Placement placement;
            placement.col = std::max(0, value.at("col").asInt(0));
            placement.order = std::max(0, value.at("order").asInt(0));
            m_placements[key] = placement;
        }
    }
    const auto& collapsed = v3.at("collapsed");
    if (collapsed.isObject()) {
        for (const auto& [key, value] : collapsed.asObject()) {
            m_collapsed[key] = value.asBool(false);
        }
    }
    const auto& keys = v3.at("keybinds");
    if (keys.isObject()) {
        for (const auto& [key, value] : keys.asObject()) {
            if (value.isString() && !value.asString().empty()) m_moduleKeys[key] = value.asString();
        }
    }
    const auto& menu = v3.at("menu");
    m_openMenu = menu.isString() ? menu.asString() : "";
}

void PulseOverlay::saveUiState() {
    if (!m_client) return;
    json::Value v3 = json::Value::object();
    v3["scale"] = static_cast<double>(m_uiScale);
    v3["dim"] = static_cast<double>(m_dimPercent);

    json::Value placements = json::Value::object();
    for (const auto& [key, placement] : m_placements) {
        json::Value entry = json::Value::object();
        entry["col"] = placement.col;
        entry["order"] = placement.order;
        placements[key] = entry;
    }
    v3["placements"] = placements;

    json::Value collapsed = json::Value::object();
    for (const auto& [key, value] : m_collapsed) collapsed[key] = value;
    v3["collapsed"] = collapsed;

    json::Value keys = json::Value::object();
    for (const auto& [key, value] : m_moduleKeys) keys[key] = value;
    v3["keybinds"] = keys;
    v3["menu"] = m_openMenu;

    auto& root = m_client->config().root();
    root["ui"]["v3"] = v3;
    m_client->save();
    m_placementsDirty = false;
}

void PulseOverlay::ensurePlacements() {
    const int cols = std::max(1, m_metrics.columns());
    if (!m_placements.count("pulse")) {
        m_placements["pulse"] = Placement{0, 0};
        m_placementsDirty = true;
    }

    const float headerH = m_metrics.headerHpx();
    const float rowH = m_metrics.rowHpx();
    const float padY = m_metrics.padYpx();

    auto panelKeyFor = [](Category category) {
        return std::string("cat:") + std::string(categorySlug(category));
    };
    auto estimateHeight = [&](const std::string& key) -> float {
        if (key == "pulse") return pulsePanelHeight();
        std::string slug = key.rfind("cat:", 0) == 0 ? key.substr(4) : key;
        if (auto category = categoryFromSlug(slug)) {
            const std::size_t rows = m_client ? m_client->modules().byCategory(*category).size() : 0;
            return headerH + 2.f * padY + static_cast<float>(rows) * rowH;
        }
        return headerH + 6.f * rowH;
    };

    bool changed = false;
    for (std::size_t i = 0; i < kCategoryCount; ++i) {
        const auto category = static_cast<Category>(i);
        if (category == Category::Favorites) continue;
        const std::string key = panelKeyFor(category);
        if (m_placements.count(key)) continue;

        std::vector<float> loads(static_cast<std::size_t>(cols), 0.f);
        std::vector<int> maxOrder(static_cast<std::size_t>(cols), -1);
        float pinnedH = pulsePanelHeight();
        for (const auto& [existingKey, placement] : m_placements) {
            const int col = std::clamp(placement.col, 0, cols - 1);
            loads[static_cast<std::size_t>(col)] += estimateHeight(existingKey) + m_metrics.gapYpx();
            maxOrder[static_cast<std::size_t>(col)] = std::max(maxOrder[static_cast<std::size_t>(col)], placement.order);
            if (existingKey == "pulse") pinnedH = pulsePanelHeight();
        }
        // Column 0 carries the pinned PULSE panel above its stack.
        loads[0] += pinnedH + m_metrics.gapYpx();

        int bestCol = 0;
        for (int c = 1; c < cols; ++c) {
            if (loads[static_cast<std::size_t>(c)] < loads[static_cast<std::size_t>(bestCol)] - 0.5f) bestCol = c;
        }
        Placement placement;
        placement.col = bestCol;
        placement.order = maxOrder[static_cast<std::size_t>(bestCol)] + 1;
        m_placements[key] = placement;
        changed = true;
    }

    if (changed) {
        m_placementsDirty = true;
        if (m_uiLoaded) saveUiState();
    }
}

void PulseOverlay::resetLayoutToDefault() {
    m_placements.clear();
    m_collapsed.clear();
    m_colScroll.clear();
    m_colMaxScroll.clear();
    m_menuScroll = 0.f;
    m_searchQuery.clear();
    m_favFilter = false;
    m_activeFilter = false;
    m_placements["pulse"] = Placement{0, 0};
    ensurePlacements();
    saveUiState();
    markDirty();
    if (m_client) m_client->setStatus("Layout reset to defaults");
}

float PulseOverlay::pulsePanelHeight() const {
    return 2.f * m_metrics.padYpx() + 138.f * m_metrics.uiScale;
}

// ---------------------------------------------------------------------------
// Rendering helpers (physical pixels, origin top-left)
// ---------------------------------------------------------------------------

cocos2d::ccColor4F PulseOverlay::cc(const design::Color& c) const {
    return ccColor4F{c.r, c.g, c.b, c.a};
}

cocos2d::CCPoint PulseOverlay::pt(float xPx, float yPx) const {
    const float ppp = std::max(m_metrics.ppp, 0.01f);
    return CCPoint{xPx / ppp, m_metrics.winH - yPx / ppp};
}

void PulseOverlay::drawRoundRectPx(cocos2d::CCDrawNode* node, float x, float y, float w, float hPx, float radiusPx,
                                   const design::Color& fill, float borderPx, const design::Color* border) {
    if (!node || w <= 0.f || hPx <= 0.f) return;
    auto drawPoly = [&](float rx, float ry, float rw, float rh, float r, const design::Color& color) {
        const float cut = std::clamp(r, 0.f, std::min(rw, rh) * 0.5f);
        const CCPoint verts[8] = {
            pt(rx + cut, ry), pt(rx + rw - cut, ry), pt(rx + rw, ry + cut), pt(rx + rw, ry + rh - cut),
            pt(rx + rw - cut, ry + rh), pt(rx + cut, ry + rh), pt(rx, ry + rh - cut), pt(rx, ry + cut),
        };
        const ccColor4F c = cc(color);
        node->drawPolygon(const_cast<CCPoint*>(verts), 8, c, 0.f, c);
    };
    if (border && borderPx > 0.f) {
        drawPoly(x - borderPx, y - borderPx, w + 2.f * borderPx, hPx + 2.f * borderPx, radiusPx + borderPx, *border);
    }
    drawPoly(x, y, w, hPx, radiusPx, fill);
}

void PulseOverlay::drawLinePx(cocos2d::CCDrawNode* node, float x1, float y1, float x2, float y2, float thickPx,
                              const design::Color& color) {
    if (!node) return;
    const float dx = x2 - x1;
    const float dy = y2 - y1;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.0001f) return;
    const float half = std::max(thickPx, 0.5f) * 0.5f;
    const float nx = -dy / len * half;
    const float ny = dx / len * half;
    const CCPoint verts[4] = {
        pt(x1 + nx, y1 + ny), pt(x2 + nx, y2 + ny), pt(x2 - nx, y2 - ny), pt(x1 - nx, y1 - ny),
    };
    const ccColor4F c = cc(color);
    node->drawPolygon(const_cast<CCPoint*>(verts), 4, c, 0.f, c);
}

void PulseOverlay::drawTriPx(cocos2d::CCDrawNode* node, float cx, float cy, float sizePx, int dir,
                             const design::Color& color) {
    if (!node) return;
    const float s = sizePx;
    CCPoint verts[3];
    if (dir == 0) { // right
        verts[0] = pt(cx - s * 0.42f, cy - s * 0.64f);
        verts[1] = pt(cx + s * 0.58f, cy);
        verts[2] = pt(cx - s * 0.42f, cy + s * 0.64f);
    } else if (dir == 1) { // down
        verts[0] = pt(cx - s * 0.64f, cy - s * 0.42f);
        verts[1] = pt(cx + s * 0.64f, cy - s * 0.42f);
        verts[2] = pt(cx, cy + s * 0.58f);
    } else if (dir == 2) { // left
        verts[0] = pt(cx + s * 0.42f, cy - s * 0.64f);
        verts[1] = pt(cx - s * 0.58f, cy);
        verts[2] = pt(cx + s * 0.42f, cy + s * 0.64f);
    } else { // up
        verts[0] = pt(cx - s * 0.64f, cy + s * 0.42f);
        verts[1] = pt(cx + s * 0.64f, cy + s * 0.42f);
        verts[2] = pt(cx, cy - s * 0.58f);
    }
    const ccColor4F c = cc(color);
    node->drawPolygon(verts, 3, c, 0.f, c);
}

void PulseOverlay::drawStarPx(cocos2d::CCDrawNode* node, float cx, float cy, float radiusPx, const design::Color& color) {
    if (!node || radiusPx <= 0.f) return;
    CCPoint verts[10];
    for (int i = 0; i < 10; ++i) {
        const float r = (i % 2 == 0) ? radiusPx : radiusPx * 0.45f;
        const float angle = -kPi * 0.5f + static_cast<float>(i) * kPi / 5.f;
        verts[i] = pt(cx + std::cos(angle) * r, cy + std::sin(angle) * r);
    }
    const ccColor4F c = cc(color);
    node->drawPolygon(verts, 10, c, 0.f, c);
}

void PulseOverlay::drawCheckbox(cocos2d::CCDrawNode* node, float x, float y, float sizePx, bool checked) {
    if (!node || sizePx <= 0.f) return;
    const float u = m_uiScale;
    const float radius = sizePx * 0.20f;
    const float borderW = std::max(1.f * u, sizePx * 0.075f);
    if (checked) {
        const design::Color fill = m_pal.success;
        const design::Color border = design::mix(m_pal.success, m_pal.white, 0.35f);
        drawRoundRectPx(node, x, y, sizePx, sizePx, radius, fill, borderW, &border);
        const design::Color mark = design::rgb(0x0B, 0x1A, 0x11);
        const float thick = std::max(1.4f * u, sizePx * 0.15f);
        const float ax = x + sizePx * 0.20f, ay = y + sizePx * 0.54f;
        const float bx = x + sizePx * 0.42f, by = y + sizePx * 0.76f;
        const float cx = x + sizePx * 0.81f, cy = y + sizePx * 0.25f;
        drawLinePx(node, ax, ay, bx, by, thick, mark);
        drawLinePx(node, bx, by, cx, cy, thick, mark);
    } else {
        // Off: dark box with a thin, crisp red X. Thick strokes at 14 px read
        // as a white blob, so the X stays about 1 px per 10 px of box.
        const design::Color fill = design::rgb(0x24, 0x24, 0x28);
        const design::Color border = design::rgb(0x5E, 0x5E, 0x66);
        drawRoundRectPx(node, x, y, sizePx, sizePx, radius, fill, borderW, &border);
        const design::Color mark = design::rgb(0xFF, 0x63, 0x63);
        const float thick = std::max(1.1f * u, sizePx * 0.105f);
        const float lo = 0.27f, hi = 0.73f;
        drawLinePx(node, x + sizePx * lo, y + sizePx * lo, x + sizePx * hi, y + sizePx * hi, thick, mark);
        drawLinePx(node, x + sizePx * hi, y + sizePx * lo, x + sizePx * lo, y + sizePx * hi, thick, mark);
    }
}

void PulseOverlay::drawSlider(cocos2d::CCDrawNode* node, float x, float y, float w, float hPx, float fraction) {
    if (!node || w <= 0.f || hPx <= 0.f) return;
    const float u = m_uiScale;
    const float f = std::clamp(fraction, 0.f, 1.f);
    const float radius = hPx * 0.5f;
    drawRoundRectPx(node, x, y, w, hPx, radius, m_pal.track);
    const float fillW = std::max(hPx, w * f);
    if (f > 0.001f) drawRoundRectPx(node, x, y, std::min(fillW, w), hPx, radius, m_pal.fill);
    const float knobR = hPx * 0.95f;
    const float knobX = std::clamp(x + w * f, x + radius, x + w - radius);
    node->drawDot(pt(knobX, y + hPx * 0.5f), knobR / std::max(m_metrics.ppp, 0.01f), cc(m_pal.white));
    (void)u;
}
void PulseOverlay::addLabel(cocos2d::CCNode* root, const std::string& text, bool medium, float fontPx,
                            const design::Color& color, float xPx, float centerYPx, float anchorX) {
    if (!root || text.empty()) return;
    auto* label = CCLabelBMFont::create(text.c_str(), medium ? kFontMedium : kFontRegular);
    if (!label) return;
    const float k = medium ? m_ptPerNativeMedium : m_ptPerNativeRegular;
    const float ppp = std::max(m_metrics.ppp, 0.01f);
    const float scale = (fontPx / fontdata::kRegularNativePx) / (std::max(k, 0.001f) * ppp);
    label->setScale(scale);
    label->setAnchorPoint({anchorX, 0.5f});
    label->setColor(color3(color));
    label->setOpacity(static_cast<GLubyte>(std::clamp(color.a, 0.f, 1.f) * 255.f + 0.5f));
    label->setPosition(pt(xPx, centerYPx));
    root->addChild(label);
}

float PulseOverlay::textWidthPx(const std::string& text, bool medium, float fontPx) const {
    float units = 0.f;
    std::size_t i = 0;
    while (i < text.size()) {
        const std::uint32_t cp = nextCodepoint(text, i);
        units += static_cast<float>(glyphAdvance(medium, cp));
    }
    return units * fontPx / static_cast<float>(fontdata::kRegularNativePx);
}

std::string PulseOverlay::fitText(const std::string& text, bool medium, float fontPx, float maxWidthPx) const {
    if (text.empty() || maxWidthPx <= 0.f) return "";
    if (textWidthPx(text, medium, fontPx) <= maxWidthPx) return text;
    static const std::string kEllipsis = "\xE2\x80\xA6";
    const float ellipsisW = textWidthPx(kEllipsis, medium, fontPx);
    std::vector<std::string> glyphs;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t start = i;
        nextCodepoint(text, i);
        glyphs.push_back(text.substr(start, i - start));
    }
    while (!glyphs.empty()) {
        glyphs.pop_back();
        std::string candidate;
        for (const auto& g : glyphs) candidate += g;
        candidate += kEllipsis;
        if (textWidthPx(candidate, medium, fontPx) <= maxWidthPx) return candidate;
    }
    return ellipsisW <= maxWidthPx ? kEllipsis : std::string();
}

float PulseOverlay::pulseRowText(const std::string& text, bool medium, float fontPx, const design::Color& color,
                                 float xPx, float centerYPx, float maxW, float anchorX) {
    const std::string fitted = fitText(text, medium, fontPx, maxW);
    if (fitted.empty()) return 0.f;
    addLabel(m_baseLabels, fitted, medium, fontPx, color, xPx, centerYPx, anchorX);
    return textWidthPx(fitted, medium, fontPx);
}

// ---------------------------------------------------------------------------
// Module data helpers
// ---------------------------------------------------------------------------

std::vector<const ModuleState*> PulseOverlay::childrenOf(const std::string& parentId) const {
    auto it = m_children.find(parentId);
    if (it == m_children.end()) return {};
    return it->second;
}

bool PulseOverlay::moduleMatches(const ModuleState* state, const std::vector<std::string>& tokens) const {
    if (!state) return false;
    if (tokens.empty()) return true;
    std::vector<std::string> fields;
    fields.push_back(toLower(state->def.id));
    fields.push_back(toLower(state->def.name));
    fields.push_back(toLower(state->def.description));
    fields.push_back(toLower(categoryName(state->def.category)));
    for (const auto& tag : state->def.tags) fields.push_back(toLower(tag));
    auto childList = childrenOf(state->def.id);
    for (const auto* child : childList) {
        fields.push_back(toLower(child->def.name));
        fields.push_back(toLower(child->def.id));
        fields.push_back(toLower(child->def.description));
    }
    for (const auto& token : tokens) {
        bool ok = false;
        for (const auto& field : fields) {
            if (tokenMatchesField(token, field)) { ok = true; break; }
        }
        if (!ok) return false;
    }
    return true;
}

bool PulseOverlay::hasEnabledChild(const ModuleState* parent) const {
    if (!parent) return false;
    for (const auto* child : childrenOf(parent->def.id)) {
        if (child->enabled) return true;
    }
    return false;
}

bool PulseOverlay::hasPopover(const ModuleState* state) const {
    if (!state) return false;
    if (!childrenOf(state->def.id).empty()) return true;
    return !state->def.settings.empty();
}

std::string PulseOverlay::formatSetting(const SettingDef& def, const SettingValue& value) const {
    switch (def.type) {
        case SettingType::Bool: return value.asBool() ? "On" : "Off";
        case SettingType::Int: return std::to_string(value.asInt()) + def.unit;
        case SettingType::Float: return trimNumber(value.asDouble(), 2) + def.unit;
        case SettingType::Choice:
        case SettingType::Keybind: return value.asString();
    }
    return "";
}

std::string PulseOverlay::rowValueText(const ModuleState* state) const {
    if (!state) return "";
    auto valueText = [&](const SettingDef& def) -> std::string {
        if (m_previewActive && m_previewModule == state->def.id && m_previewKey == def.key) {
            return formatSetting(def, valueFromScalar(def, m_previewScalar));
        }
        auto it = state->values.find(def.key);
        const SettingValue value = it != state->values.end() ? it->second : def.defaultValue;
        return formatSetting(def, value);
    };
    if (!state->def.valueKey.empty()) {
        for (const auto& def : state->def.settings) {
            if (def.key == state->def.valueKey) return valueText(def);
        }
    }
    if (state->def.settings.size() == 1) {
        const auto& def = state->def.settings.front();
        if (def.type == SettingType::Int || def.type == SettingType::Float || def.type == SettingType::Choice) {
            return valueText(def);
        }
    }
    return "";
}

double PulseOverlay::scalarValue(const SettingDef& def, const SettingValue& value) const {
    switch (def.type) {
        case SettingType::Int: return static_cast<double>(value.asInt());
        case SettingType::Float: return value.asDouble();
        case SettingType::Bool: return value.asBool() ? 1.0 : 0.0;
        case SettingType::Choice:
        case SettingType::Keybind: return 0.0;
    }
    return 0.0;
}

double PulseOverlay::snapScalar(const SettingDef& def, double scalar) const {
    double lo = def.minValue;
    double hi = def.maxValue;
    if (hi < lo) std::swap(lo, hi);
    double s = std::clamp(scalar, lo, hi);
    if (def.step > 0.0) s = lo + std::round((s - lo) / def.step) * def.step;
    s = std::clamp(s, lo, hi);
    if (def.type == SettingType::Int) s = std::round(s);
    return s;
}

SettingValue PulseOverlay::valueFromScalar(const SettingDef& def, double scalar) const {
    const double snapped = snapScalar(def, scalar);
    switch (def.type) {
        case SettingType::Int: return SettingValue(static_cast<int>(std::llround(snapped)));
        case SettingType::Float: return SettingValue(snapped);
        case SettingType::Bool: return SettingValue(snapped >= 0.5);
        case SettingType::Choice:
        case SettingType::Keybind: return SettingValue(std::string());
    }
    return SettingValue(false);
}

float PulseOverlay::fractionForScalar(const SettingDef& def, double scalar) const {
    if (def.maxValue <= def.minValue) return 0.f;
    const double f = (scalar - def.minValue) / (def.maxValue - def.minValue);
    return static_cast<float>(std::clamp(f, 0.0, 1.0));
}

std::string PulseOverlay::moduleHotkey(const std::string& id) const {
    auto it = m_moduleKeys.find(id);
    return it != m_moduleKeys.end() ? it->second : std::string();
}

void PulseOverlay::setModuleHotkey(const std::string& id, const std::string& binding) {
    if (binding.empty()) m_moduleKeys.erase(id);
    else m_moduleKeys[id] = binding;
    saveUiState();
}

std::string PulseOverlay::keyName(int keyCode) const {
    if (keyCode >= 0x41 && keyCode <= 0x5A) return std::string(1, static_cast<char>(keyCode));
    if (keyCode >= 0x30 && keyCode <= 0x39) return std::string(1, static_cast<char>(keyCode));
    if (keyCode >= 0x70 && keyCode <= 0x87) return "F" + std::to_string(keyCode - 0x70 + 1);
    switch (keyCode) {
        case 0x09: return "TAB";
        case 0x1B: return "ESCAPE";
        case 0x20: return "SPACE";
        case 0x0D: return "ENTER";
        case 0x08: return "BACKSPACE";
        case 0x2E: return "DELETE";
        case 0x2D: return "INSERT";
        case 0x24: return "HOME";
        case 0x23: return "END";
        case 0x21: return "PAGEUP";
        case 0x22: return "PAGEDOWN";
        case 0x26: return "UP";
        case 0x28: return "DOWN";
        case 0x25: return "LEFT";
        case 0x27: return "RIGHT";
        case 0x10: return "SHIFT";
        case 0x11: return "CTRL";
        case 0x12: return "ALT";
        case 0x13: return "PAUSE";
        case 0x2C: return "PRINTSCREEN";
        default: return "KEY" + std::to_string(keyCode);
    }
}

std::string PulseOverlay::bindingFromKey(int keyCode, std::uint8_t modifiers) const {
    if (keyCode == 0x10 || keyCode == 0x11 || keyCode == 0x12 || keyCode == 0x5B || keyCode == 0x5C) return "";
    std::string text;
    if (modifiers & 8) text += "SUPER+";
    if (modifiers & 2) text += "CTRL+";
    if (modifiers & 4) text += "ALT+";
    if (modifiers & 1) text += "SHIFT+";
    text += keyName(keyCode);
    return text;
}

bool PulseOverlay::bindingMatches(const std::string& binding, int keyCode, std::uint8_t modifiers) const {
    if (binding.empty()) return false;
    auto chord = KeyChord::parse(binding);
    if (!chord) return false;
    return chord->key == keyName(keyCode) && (chord->modifiers & 0x0F) == (modifiers & 0x0F);
}

std::vector<const ModuleState*> PulseOverlay::visibleRowsFor(Category category,
                                                             const std::vector<std::string>& tokens) const {
    std::vector<const ModuleState*> rows;
    if (!m_client) return rows;
    for (const auto* state : m_client->modules().byCategory(category)) {
        if (!state) continue;
        if (!state->def.parentId.empty()) continue;
        if (m_favFilter && !state->favorite) continue;
        if (m_activeFilter && !(state->enabled || hasEnabledChild(state))) continue;
        if (!tokens.empty() && !moduleMatches(state, tokens)) continue;
        rows.push_back(state);
    }
    return rows;
}

// ---------------------------------------------------------------------------
// Hit vectors, popover geometry and heights
// ---------------------------------------------------------------------------

void PulseOverlay::addBaseHit(BaseKind kind, const std::string& id, float x, float y, float w, float h) {
    BaseHit hit;
    hit.kind = kind;
    hit.id = id;
    hit.x = x;
    hit.y = y;
    hit.w = w;
    hit.h = h;
    m_baseHits.push_back(std::move(hit));
}

void PulseOverlay::addOverHit(OverAction action, const std::string& id, const std::string& key, float x, float y,
                              float w, float hPx, int aux) {
    OverHit hit;
    hit.action = action;
    hit.id = id;
    hit.key = key;
    hit.x = x;
    hit.y = y;
    hit.w = w;
    hit.h = hPx;
    hit.aux = aux;
    m_overHits.push_back(std::move(hit));
}

const PulseOverlay::BaseHit* PulseOverlay::findBaseHit(float xPx, float yPx) const {
    const float arrowZone = 16.f * m_uiScale;
    for (auto it = m_baseHits.rbegin(); it != m_baseHits.rend(); ++it) {
        if (xPx < it->x || xPx > it->x + it->w || yPx < it->y || yPx > it->y + it->h) continue;
        if (it->kind == BaseKind::ModuleArrow && xPx < it->x + it->w - arrowZone) continue;
        return &(*it);
    }
    return nullptr;
}

const PulseOverlay::OverHit* PulseOverlay::findOverHit(float xPx, float yPx) const {
    for (auto it = m_overHits.rbegin(); it != m_overHits.rend(); ++it) {
        if (xPx < it->x || xPx > it->x + it->w || yPx < it->y || yPx > it->y + it->h) continue;
        return &(*it);
    }
    return nullptr;
}

float PulseOverlay::modulePopoverHeight(const ModuleState* state) const {
    if (!state) return 0.f;
    const float u = m_uiScale;
    const float pad = 8.f * u;
    float h = pad + 21.f * u + 4.f * u;
    if (!state->def.description.empty()) {
        const int lines = std::min(2, std::max(1, static_cast<int>(std::ceil(
            textWidthPx(state->def.description, false, 10.f * u) / std::max(1.f, m_metrics.popWpx() - 2.f * pad)))));
        h += static_cast<float>(lines) * 12.f * u + 4.f * u;
    }
    if (isOneShotAction(state->def.id)) h += 12.f * u + 4.f * u;
    h += 21.f * u + 3.f * u; // keybind row
    for (const auto& def : state->def.settings) {
        const bool numeric = def.type == SettingType::Int || def.type == SettingType::Float;
        h += (numeric ? 27.f : 21.f) * u + 2.f * u;
    }
    const auto kids = childrenOf(state->def.id);
    if (!kids.empty()) {
        h += 11.f * u + static_cast<float>(kids.size()) * 21.f * u;
    }
    if (!state->def.settings.empty()) h += 21.f * u;
    h += pad;
    return h;
}

float PulseOverlay::themesPopoverHeight() const {
    const float u = m_uiScale;
    const std::size_t count = ThemeLibrary::presets().size();
    return 8.f * u + 22.f * u + static_cast<float>(count) * 21.f * u + 8.f * u;
}

float PulseOverlay::profilesPopoverHeight() const {
    const float u = m_uiScale;
    const std::size_t count = m_client ? m_client->profiles().profiles().size() : 0;
    return 8.f * u + 22.f * u + static_cast<float>(count + 1) * 21.f * u + 8.f * u;
}

float PulseOverlay::settingsPopoverHeight() const {
    const float u = m_uiScale;
    return 8.f * u + 22.f * u + 21.f * u + 4.f * u + 27.f * u + 8.f * u;
}

float PulseOverlay::categoryPopoverHeight() const {
    const float u = m_uiScale;
    return 8.f * u + 22.f * u + 3.f * 21.f * u + 8.f * u;
}

void PulseOverlay::placePopover(float anchorX, float anchorY, float anchorW, float anchorH, float popW, float popH) {
    const float u = m_uiScale;
    const float margin = m_metrics.marginPx();
    const float screenW = m_metrics.screenW();
    const float screenH = m_metrics.screenH();
    const float gap = 2.f * u;
    m_anchorX = anchorX;
    m_anchorY = anchorY;
    m_anchorW = anchorW;
    m_anchorH = anchorH;
    m_popW = std::min(popW, std::max(40.f, screenW - 2.f * margin));
    m_popH = popH;

    float px = anchorX;
    if (px + m_popW > screenW - margin) px = anchorX + anchorW - m_popW;
    px = std::clamp(px, margin, std::max(margin, screenW - margin - m_popW));

    float py = anchorY + anchorH + gap;
    if (py + m_popH > screenH - margin) {
        const float flipped = anchorY - m_popH - gap;
        if (flipped >= margin) py = flipped;
        else py = screenH - margin - m_popH;
    }
    py = std::clamp(py, margin, std::max(margin, screenH - margin - m_popH));
    m_popX = px;
    m_popY = py;
}

void PulseOverlay::openModulePopover(const std::string& id, float anchorX, float anchorY, float anchorW,
                                     float anchorH) {
    if (!m_client) return;
    const auto* state = m_client->modules().find(id);
    if (!state) return;
    m_popKind = PopKind::Module;
    m_popId = id;
    m_popTitle = state->def.name;
    m_editActive = false;
    m_captureModule.clear();
    m_captureKey.clear();
    m_hoverOver = -1;
    placePopover(anchorX, anchorY, anchorW, anchorH, m_metrics.popWpx(), modulePopoverHeight(state));
    m_overDirty = true;
}

void PulseOverlay::openCategoryPopover(const std::string& key, float anchorX, float anchorY, float anchorW,
                                       float anchorH) {
    std::string slug = key.rfind("cat:", 0) == 0 ? key.substr(4) : key;
    std::string title = "Category";
    if (auto category = categoryFromSlug(slug)) title = std::string(categoryName(*category));
    m_popKind = PopKind::Category;
    m_popId = key;
    m_popTitle = title;
    m_editActive = false;
    m_captureModule.clear();
    m_captureKey.clear();
    m_hoverOver = -1;
    placePopover(anchorX, anchorY, anchorW, anchorH, m_metrics.popWpx(), categoryPopoverHeight());
    m_overDirty = true;
}

void PulseOverlay::openKindPopover(PopKind kind, float anchorX, float anchorY, float anchorW, float anchorH) {
    m_popKind = kind;
    m_popId.clear();
    m_editActive = false;
    m_captureModule.clear();
    m_captureKey.clear();
    m_hoverOver = -1;
    float height = 100.f * m_uiScale;
    switch (kind) {
        case PopKind::Themes:
            m_popTitle = "Theme";
            height = themesPopoverHeight();
            break;
        case PopKind::Profiles:
            m_popTitle = "Profiles";
            height = profilesPopoverHeight();
            break;
        case PopKind::Settings:
            m_popTitle = "Settings";
            height = settingsPopoverHeight();
            break;
        default:
            m_popTitle = "";
            break;
    }
    placePopover(anchorX, anchorY, anchorW, anchorH, m_metrics.popWpx(), height);
    m_overDirty = true;
}

void PulseOverlay::closePopover() {
    m_popKind = PopKind::None;
    m_popId.clear();
    m_popTitle.clear();
    m_popX = m_popY = m_popW = m_popH = 0.f;
    m_editActive = false;
    m_captureModule.clear();
    m_captureKey.clear();
    m_hoverOver = -1;
    m_overHits.clear();
    if (m_overDraw) m_overDraw->clear();
    if (m_overLabels) m_overLabels->removeAllChildren();
    m_overDirty = false;
}

bool PulseOverlay::toPxCoords(const cocos2d::CCPoint& local, float& outX, float& outY) const {
    if (m_metrics.ppp <= 0.01f) return false;
    outX = local.x * m_metrics.ppp;
    outY = (m_metrics.winH - local.y) * m_metrics.ppp;
    return true;
}

bool PulseOverlay::mousePx(float& outX, float& outY) const {
    const CCPoint mouse = geode::cocos::getMousePos();
    const CCPoint local = const_cast<PulseOverlay*>(this)->convertToNodeSpace(mouse);
    return toPxCoords(local, outX, outY);
}
std::vector<std::string> PulseOverlay::wrapLines(const std::string& text, bool medium, float fontPx, float maxWidthPx,
                                                int maxLines) const {
    std::vector<std::string> lines;
    if (text.empty() || maxLines <= 0) return lines;
    std::vector<std::string> words;
    std::string cur;
    for (char ch : text) {
        if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') {
            if (!cur.empty()) { words.push_back(cur); cur.clear(); }
        } else {
            cur.push_back(ch);
        }
    }
    if (!cur.empty()) words.push_back(cur);

    std::string line;
    std::size_t index = 0;
    while (index < words.size() && static_cast<int>(lines.size()) < maxLines) {
        const std::string candidate = line.empty() ? words[index] : line + " " + words[index];
        if (textWidthPx(candidate, medium, fontPx) <= maxWidthPx || line.empty()) {
            line = candidate;
            ++index;
        } else {
            lines.push_back(line);
            line.clear();
        }
    }
    if (!line.empty()) {
        if (index < words.size() && static_cast<int>(lines.size()) + 1 == maxLines) {
            std::string rest = line;
            while (index < words.size()) rest += " " + words[index++];
            line = fitText(rest, medium, fontPx, maxWidthPx);
        }
        lines.push_back(line);
    }
    return lines;
}

namespace {

design::Color classColorFor(Classification c) {
    switch (c) {
        case Classification::Yellow: return design::rgb(244, 184, 96);
        case Classification::Orange: return design::rgb(246, 150, 72);
        case Classification::Purple: return design::rgb(184, 140, 255);
        default: return design::rgb(103, 217, 155);
    }
}

const std::vector<Category>& menuCategories() {
    static const std::vector<Category> order = {
        Category::Gameplay,       Category::Practice,      Category::Speedhack,    Category::Input,
        Category::FrameCorrection, Category::Replay,       Category::MacroStudio, Category::Physics,
        Category::Hitboxes,       Category::StartPositions, Category::Universal,   Category::Visual,
        Category::Cosmetic,       Category::Effects,       Category::Player,      Category::Performance,
        Category::Display,        Category::Audio,         Category::ClickSounds, Category::Status,
        Category::Statistics,     Category::Labels,        Category::Creator,     Category::CreatorTools,
        Category::LevelEditor,    Category::Renderer,      Category::General,     Category::SessionIntegrity,
        Category::Accessibility,  Category::Plugins,       Category::Utilities,   Category::Keybinds,
        Category::Profiles,       Category::Appearance,    Category::Settings,    Category::Diagnostics,
        Category::Icons,          Category::PulseClient,
    };
    return order;
}

} // namespace

// ---------------------------------------------------------------------------
// Base interface rebuild (masonry panels, pinned PULSE panel, rows)
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildBase() {
    if (!m_client || !m_baseDraw || !m_baseLabels) return;
    refreshEnvironment();
    loadUiState();
    calibrateFonts();

    m_baseDraw->clear();
    m_baseLabels->removeAllChildren();
    m_baseHits.clear();
    m_panelGeoms.clear();
    m_resultsVisible = false;
    m_resultsX = m_resultsY = m_resultsW = m_resultsH = 0.f;
    m_menuX = m_menuY = m_menuW = m_menuH = 0.f;
    m_menuMaxScroll = 0.f;

    m_children.clear();
    for (const auto* state : m_client->modules().all()) {
        if (state && !state->def.parentId.empty()) m_children[state->def.parentId].push_back(state);
    }

    const float margin = m_metrics.marginPx();
    const float screenW = m_metrics.screenW();
    const float gap = 4.f * m_uiScale;

    m_barBottom = buildMenuBar(margin, margin, screenW - 2.f * margin);
    const float top = m_barBottom + gap;

    if (m_openMenu == "pulse") {
        const float pw = 280.f * m_uiScale;
        m_menuX = margin;
        m_menuY = top;
        m_menuW = std::min(pw, std::max(60.f, screenW - 2.f * margin));
        m_menuH = pulsePanelHeight();
        buildPulsePanel(m_menuX, m_menuY, m_menuW);
        if (!m_searchQuery.empty() || m_favFilter || m_activeFilter) {
            buildResultsDropdown(m_menuY + m_menuH + gap);
        }
    } else if (m_openMenu.rfind("cat:", 0) == 0) {
        buildCategoryDropdown(m_openMenu.substr(4), top);
    } else {
        m_openMenu.clear();
    }

    if (m_placementsDirty) saveUiState();
    m_hoverBase = -1;
    if (m_hoverDraw) m_hoverDraw->clear();
    m_baseDirty = false;
}

float PulseOverlay::buildMenuBar(float x, float y, float w) {
    if (!m_client || !m_baseDraw || !m_baseLabels) return 0.f;
    const float u = m_uiScale;
    const float chipH = m_metrics.headerHpx();
    const float chipGap = 3.f * u;
    const float rowGap = 3.f * u;
    const float chipPad = 6.f * u;
    const float fontPx = 12.f * u;

    struct Chip {
        std::string key;
        std::string label;
        bool activeDot = false;
    };
    std::vector<Chip> chips;
    chips.push_back({"pulse", "PULSE", false});
    for (Category category : menuCategories()) {
        const auto& list = m_client->modules().byCategory(category);
        bool hasTopLevel = false;
        bool anyEnabled = false;
        for (const auto* state : list) {
            if (!state || !state->def.parentId.empty()) continue;
            hasTopLevel = true;
            if (state->enabled) anyEnabled = true;
        }
        if (!hasTopLevel) continue;
        const std::string label = category == Category::PulseClient ? "Client" : std::string(categoryName(category));
        chips.push_back({std::string("cat:") + std::string(categorySlug(category)), label, anyEnabled});
    }

    struct Pos {
        float x = 0.f, y = 0.f, w = 0.f;
    };
    std::vector<Pos> positions;
    positions.reserve(chips.size());
    const float left = x + 4.f * u;
    const float right = x + w - 4.f * u;
    float curX = left;
    float curY = y + 4.f * u;
    for (const auto& chip : chips) {
        float cw = textWidthPx(chip.label, true, fontPx) + 2.f * chipPad;
        if (chip.activeDot) cw += 6.f * u;
        if (curX + cw > right && curX > left + 0.5f) {
            curX = left;
            curY += chipH + rowGap;
        }
        positions.push_back({curX, curY, cw});
        curX += cw + chipGap;
    }
    const float barH = (curY + chipH + 4.f * u) - y;
    drawRoundRectPx(m_baseDraw, x, y, w, barH, 3.f * u, design::withAlpha(m_pal.panel, 0.97f), 1.f * u,
                    &m_pal.border);
    drawRoundRectPx(m_baseDraw, x + 1.f * u, y + 1.f * u, w - 2.f * u, 2.f * u, 1.4f * u,
                    design::withAlpha(m_pal.header, 0.85f));

    for (std::size_t i = 0; i < chips.size(); ++i) {
        const auto& chip = chips[i];
        const auto& pos = positions[i];
        const bool isOpen = m_openMenu == chip.key;
        const design::Color fill = isOpen ? m_pal.header : design::withAlpha(m_pal.track, 0.82f);
        const design::Color textColor = isOpen ? design::rgb(0x15, 0x11, 0x1D) : m_pal.text;
        drawRoundRectPx(m_baseDraw, pos.x, pos.y, pos.w, chipH, 2.5f * u, fill);
        const float labelW = textWidthPx(chip.label, true, fontPx);
        const float contentW = labelW + (chip.activeDot ? 6.f * u : 0.f);
        const float startX = pos.x + (pos.w - contentW) * 0.5f;
        addLabel(m_baseLabels, chip.label, true, fontPx, textColor, startX, pos.y + chipH * 0.5f);
        if (chip.activeDot) {
            const float dotX = startX + labelW + 3.5f * u;
            const float r = 2.f * u;
            m_baseDraw->drawDot(pt(dotX, pos.y + chipH * 0.5f), r / std::max(m_metrics.ppp, 0.01f),
                                cc(isOpen ? m_pal.white : m_pal.accent));
        }
        addBaseHit(BaseKind::PanelHeader, chip.key, pos.x, pos.y, pos.w, chipH);
    }
    return y + barH;
}

void PulseOverlay::buildCategoryDropdown(const std::string& slug, float yTop) {
    auto category = categoryFromSlug(slug);
    if (!category || !m_client) {
        m_openMenu.clear();
        return;
    }
    const auto tokens = tokenizeLower(m_searchQuery);
    auto rows = visibleRowsFor(*category, tokens);
    const std::string title = *category == Category::PulseClient ? "Client" : std::string(categoryName(*category));
    buildMenuList(rows, title, yTop, m_menuX, m_menuY, m_menuW, m_menuH);
}

void PulseOverlay::buildResultsDropdown(float yTop) {
    if (!m_client || !m_baseDraw || !m_baseLabels) return;
    const auto tokens = tokenizeLower(m_searchQuery);
    std::vector<const ModuleState*> rows;
    for (Category category : menuCategories()) {
        auto list = visibleRowsFor(category, tokens);
        rows.insert(rows.end(), list.begin(), list.end());
    }
    std::string title = "Results";
    if (!m_searchQuery.empty()) title = "Search: " + m_searchQuery;
    else if (m_favFilter) title = "Favorites";
    else if (m_activeFilter) title = "Active Modules";
    buildMenuList(rows, title, yTop, m_resultsX, m_resultsY, m_resultsW, m_resultsH);
    m_resultsVisible = true;
}

void PulseOverlay::buildMenuList(const std::vector<const ModuleState*>& rows, const std::string& title, float yTop,
                                 float& outX, float& outY, float& outW, float& outH) {
    if (!m_baseDraw || !m_baseLabels) return;
    const float u = m_uiScale;
    const float margin = m_metrics.marginPx();
    const float screenW = m_metrics.screenW();
    const float screenH = m_metrics.screenH();
    const float rowH = m_metrics.rowHpx();
    const float padY = m_metrics.padYpx();
    const float padX = m_metrics.padXpx();
    const float panelW = m_metrics.panelWpx();
    const float gap = m_metrics.gapXpx();
    const float stripH = 22.f * u;
    const float availH = std::max(rowH, screenH - yTop - margin - stripH - 2.f * padY);

    int fitRows = static_cast<int>(std::floor(availH / std::max(rowH, 1.f)));
    const int maxRowsPerCol = std::clamp(std::min(fitRows, 28), 1, 64);

    const int total = static_cast<int>(rows.size());
    int colsNeeded = total > 0 ? (total + maxRowsPerCol - 1) / maxRowsPerCol : 1;
    const int maxCols = std::max(1, static_cast<int>(std::floor((screenW - 2.f * margin + gap) / (panelW + gap))));
    const int cols = std::min(std::max(1, colsNeeded), maxCols);

    int capacity = cols * maxRowsPerCol;
    const bool scrollMode = total > capacity;
    int rowsPerCol = 0;
    int gridRows = 0;
    float maxScroll = 0.f;
    if (total == 0) {
        rowsPerCol = 1;
    } else if (scrollMode) {
        rowsPerCol = maxRowsPerCol;
        gridRows = (total + cols - 1) / cols;
        maxScroll = static_cast<float>(std::max(0, gridRows - maxRowsPerCol)) * rowH;
    } else {
        rowsPerCol = (total + cols - 1) / cols;
    }

    const float panelWpx = static_cast<float>(cols) * panelW + static_cast<float>(cols - 1) * gap + 2.f * padX;
    const float bodyH = static_cast<float>(std::max(1, rowsPerCol)) * rowH;
    const float panelHpx = stripH + 2.f * padY + bodyH;
    const float px = std::clamp((screenW - panelWpx) * 0.5f, margin, std::max(margin, screenW - margin - panelWpx));
    const float py = yTop;

    outX = px;
    outY = py;
    outW = panelWpx;
    outH = panelHpx;
    m_menuMaxScroll = maxScroll;
    m_menuScroll = std::clamp(m_menuScroll, 0.f, maxScroll);

    int scrollRow = 0;
    if (scrollMode) {
        scrollRow = std::clamp(static_cast<int>(std::lround(m_menuScroll / std::max(rowH, 1.f))), 0,
                               std::max(0, gridRows - maxRowsPerCol));
        m_menuScroll = static_cast<float>(scrollRow) * rowH;
    }

    drawRoundRectPx(m_baseDraw, px, py, panelWpx, panelHpx, 3.f * u, design::withAlpha(m_pal.panel, 0.985f),
                    1.f * u, &m_pal.border);
    drawRoundRectPx(m_baseDraw, px + 1.f * u, py + 1.f * u, panelWpx - 2.f * u, stripH - 1.f * u, 2.4f * u,
                    m_pal.header);
    addLabel(m_baseLabels, fitText(title, true, 12.f * u, panelWpx - 2.f * padX - 74.f * u), true, 12.f * u,
             m_pal.white, px + padX, py + stripH * 0.5f);
    const std::string countText = std::to_string(total) + (total == 1 ? " module" : " modules");
    addLabel(m_baseLabels, countText, false, 10.5f * u, design::withAlpha(m_pal.white, 0.85f), px + panelWpx - padX,
             py + stripH * 0.5f, 1.f);

    const float bodyTop = py + stripH + padY;
    if (total == 0) {
        const std::string emptyText = m_searchQuery.empty()
            ? (m_favFilter ? "No favorites yet (Ctrl+click a module)" : "No active modules")
            : "No modules match \"" + m_searchQuery + "\"";
        addLabel(m_baseLabels, fitText(emptyText, false, 11.5f * u, panelWpx - 2.f * padX), false, 11.5f * u,
                 m_pal.textDim, px + padX, bodyTop + rowH * 0.5f);
        return;
    }

    for (int r = 0; r < rowsPerCol; ++r) {
        for (int c = 0; c < cols; ++c) {
            int index = -1;
            if (scrollMode) {
                const int gridRow = scrollRow + r;
                if (gridRow < gridRows) index = gridRow * cols + c;
            } else {
                index = c * rowsPerCol + r;
            }
            if (index < 0 || index >= total) continue;
            const ModuleState* state = rows[static_cast<std::size_t>(index)];
            if (!state) continue;
            const float colX = px + padX + static_cast<float>(c) * (panelW + gap);
            const float ry = bodyTop + static_cast<float>(r) * rowH;
            const float rowX = colX + 3.f * u;
            const float rowW = panelW - 6.f * u;
            buildModuleRow(m_baseDraw, m_baseLabels, rowX, ry, rowW, rowH, state);
            // Whole row is the toggle target; settings open on right-click.
            addBaseHit(BaseKind::ModuleRow, state->def.id, rowX, ry - 1.f * u, rowW, rowH + 2.f * u);
        }
    }
}

float PulseOverlay::buildPulsePanel(float x, float y, float w) {
    if (!m_client || !m_baseDraw || !m_baseLabels) return 0.f;
    const float u = m_uiScale;
    const float padX = m_metrics.padXpx();
    const float padY = m_metrics.padYpx();
    const float h = pulsePanelHeight();

    drawRoundRectPx(m_baseDraw, x, y, w, h, 3.f * u, design::withAlpha(m_pal.panel, 0.985f), 1.f * u,
                    &m_pal.border);

    float cy = y + padY;
    const float ix = x + padX;
    const float iw = w - 2.f * padX;

    // Search field
    const float searchH = 24.f * u;
    const design::Color searchBg = design::rgb(0x18, 0x18, 0x1B);
    drawRoundRectPx(m_baseDraw, ix, cy, iw, searchH, 2.5f * u, searchBg, 1.f * u,
                    m_searchFocused ? &m_pal.accent : &m_pal.border);
    std::string shown = m_searchQuery;
    bool placeholder = shown.empty();
    if (placeholder) shown = "Search modules...";
    if (m_searchFocused) shown += "|";
    addLabel(m_baseLabels, fitText(shown, false, 12.5f * u, iw - 12.f * u), false, 12.5f * u,
             placeholder && !m_searchFocused ? m_pal.textDim : m_pal.text, ix + 6.f * u, cy + searchH * 0.5f);
    addBaseHit(BaseKind::PulseSearch, "", ix, cy, iw, searchH);
    cy += searchH + 4.f * u;

    // Favorites / Active filter pills
    const float halfW = (iw - 3.f * u) * 0.5f;
    const float togH = 20.f * u;
    auto pill = [&](float bx, const char* label, bool on, BaseKind kind) {
        drawRoundRectPx(m_baseDraw, bx, cy, halfW, togH, 2.5f * u, on ? m_pal.header : m_pal.track, 0.f, nullptr);
        const float tw = textWidthPx(label, true, 11.5f * u);
        addLabel(m_baseLabels, label, true, 11.5f * u, on ? design::rgb(0x15, 0x11, 0x1D) : m_pal.text,
                 bx + std::max(2.f, (halfW - tw) * 0.5f), cy + togH * 0.5f);
        addBaseHit(kind, "", bx, cy, halfW, togH);
    };
    pill(ix, "Favorites", m_favFilter, BaseKind::PulseFav);
    pill(ix + halfW + 3.f * u, "Active", m_activeFilter, BaseKind::PulseActive);
    cy += togH + 3.f * u;

    // Profiles / Theme buttons
    auto button2 = [&](float bx, const char* label, BaseKind kind, const std::string& id) {
        drawRoundRectPx(m_baseDraw, bx, cy, halfW, togH, 2.5f * u, m_pal.track, 1.f * u, &m_pal.border);
        const std::string fitted = fitText(label, true, 11.5f * u, halfW - 8.f * u);
        const float fw = textWidthPx(fitted, true, 11.5f * u);
        addLabel(m_baseLabels, fitted, true, 11.5f * u, m_pal.text, bx + std::max(2.f, (halfW - fw) * 0.5f),
                 cy + togH * 0.5f);
        addBaseHit(kind, id, bx, cy, halfW, togH);
    };
    button2(ix, "Profiles", BaseKind::PulseProfiles, "");
    button2(ix + halfW + 3.f * u, "Theme", BaseKind::PulseTheme, "");
    cy += togH + 3.f * u;

    // Interface scale slider
    const float scaleH = 18.f * u;
    addLabel(m_baseLabels, "Scale", false, 11.5f * u, m_pal.textDim, ix, cy + scaleH * 0.5f);
    const float trackX = ix + 42.f * u;
    const float valW = 38.f * u;
    const float trackW = std::max(10.f * u, iw - 42.f * u - valW);
    const float trackY = cy + scaleH * 0.5f - 3.f * u;
    const float frac = (std::clamp(m_uiScale, 0.6f, 2.5f) - 0.6f) / (2.5f - 0.6f);
    drawSlider(m_baseDraw, trackX, trackY, trackW, 6.f * u, frac);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%d%%", static_cast<int>(std::lround(m_uiScale * 100.f)));
    addLabel(m_baseLabels, buffer, false, 11.f * u, m_pal.text, ix + iw, cy + scaleH * 0.5f, 1.f);
    addBaseHit(BaseKind::PulseScale, "__scale", trackX, cy, trackW, scaleH);
    cy += scaleH + 3.f * u;

    // Settings button
    drawRoundRectPx(m_baseDraw, ix, cy, iw, togH, 2.5f * u, m_pal.track, 1.f * u, &m_pal.border);
    {
        const float tw = textWidthPx("Settings", true, 11.5f * u);
        addLabel(m_baseLabels, "Settings", true, 11.5f * u, m_pal.text, ix + std::max(2.f, (iw - tw) * 0.5f),
                 cy + togH * 0.5f);
        addBaseHit(BaseKind::PulseSettings, "", ix, cy, iw, togH);
    }
    cy += togH + 3.f * u;

    // Reset Layout button
    drawRoundRectPx(m_baseDraw, ix, cy, iw, togH, 2.5f * u, m_pal.track, 1.f * u, &m_pal.border);
    {
        const float tw = textWidthPx("Reset Layout", true, 11.5f * u);
        addLabel(m_baseLabels, "Reset Layout", true, 11.5f * u, m_pal.textDim, ix + std::max(2.f, (iw - tw) * 0.5f),
                 cy + togH * 0.5f);
        addBaseHit(BaseKind::PulseReset, "", ix, cy, iw, togH);
    }
    return h;
}

void PulseOverlay::buildModuleRow(cocos2d::CCDrawNode* draw, cocos2d::CCNode* labels, float rowX, float rowY,
                                  float rowW, float rowHpx, const ModuleState* state) {
    if (!draw || !labels || !state) return;
    const float u = m_uiScale;
    const float cbSize = m_metrics.checkboxPx();
    const float cbX = rowX + 4.f * u;
    const float cbY = rowY + (rowHpx - cbSize) * 0.5f;
    const bool action = isOneShotAction(state->def.id);
    if (action) {
        drawRoundRectPx(draw, cbX, cbY, cbSize, cbSize, 3.0f * u, m_pal.accent, 1.f * u, &m_pal.accentBright);
        drawTriPx(draw, cbX + cbSize * 0.55f, cbY + cbSize * 0.5f, cbSize * 0.62f, 0, design::rgb(0x15, 0x11, 0x1D));
    } else {
        drawCheckbox(draw, cbX, cbY, cbSize, state->enabled);
    }

    const bool pop = hasPopover(state);
    const float arrowZone = pop ? 14.f * u : 0.f;
    const float favZone = state->favorite ? 12.f * u : 0.f;
    const float rightEdge = rowX + rowW - arrowZone - favZone - 2.f * u;

    const std::string value = rowValueText(state);
    float valW = 0.f;
    if (!value.empty()) {
        const float valFont = 12.f * u;
        const std::string fittedValue = fitText(value, false, valFont, std::max(12.f * u, rowW * 0.42f));
        addLabel(labels, fittedValue, false, valFont,
                 state->enabled || action ? m_pal.accent : m_pal.textDim, rightEdge,
                 rowY + rowHpx * 0.5f, 1.f);
        valW = textWidthPx(fittedValue, false, valFont);
    }

    const float nameX = cbX + cbSize + 6.f * u;
    const float nameMax = std::max(16.f * u, rightEdge - valW - 6.f * u - nameX);
    const std::string fittedName = fitText(state->def.name, false, 13.f * u, nameMax);
    addLabel(labels, fittedName, false, 13.f * u,
             state->enabled || action ? m_pal.text : m_pal.textDim, nameX,
             rowY + rowHpx * 0.5f);

    if (state->favorite) {
        drawStarPx(draw, rowX + rowW - arrowZone - 6.f * u, rowY + rowHpx * 0.5f, 4.2f * u, m_pal.star);
    }
    if (pop) {
        drawTriPx(draw, rowX + rowW - 6.f * u, rowY + rowHpx * 0.5f, 6.f * u, 0, m_pal.textDim);
    }
}

void PulseOverlay::redrawHover() {
    if (!m_hoverDraw) return;
    m_hoverDraw->clear();
    if (m_hoverBase < 0 || m_hoverBase >= static_cast<int>(m_baseHits.size())) return;
    const BaseHit& hit = m_baseHits[static_cast<std::size_t>(m_hoverBase)];
    auto outline = [&](float x, float y, float w, float h, const design::Color& c) {
        const float t = 1.4f * m_uiScale;
        drawLinePx(m_hoverDraw, x + t, y + t, x + w - t, y + t, t, c);
        drawLinePx(m_hoverDraw, x + w - t, y + t, x + w - t, y + h - t, t, c);
        drawLinePx(m_hoverDraw, x + w - t, y + h - t, x + t, y + h - t, t, c);
        drawLinePx(m_hoverDraw, x + t, y + h - t, x + t, y + t, t, c);
    };
    switch (hit.kind) {
        case BaseKind::ModuleRow:
        case BaseKind::ModuleArrow:
        case BaseKind::PanelHeader:
        case BaseKind::PulseFav:
        case BaseKind::PulseActive:
        case BaseKind::PulseProfiles:
        case BaseKind::PulseTheme:
        case BaseKind::PulseSettings:
        case BaseKind::PulseReset:
            outline(hit.x + 0.5f, hit.y + 0.5f, hit.w - 1.f, hit.h - 1.f, m_pal.accent);
            break;
        default:
            break;
    }
}

void PulseOverlay::updateDragGhost() {
    if (!m_dragDraw) return;
    m_dragDraw->clear();
    if (m_dragMode != DragMode::PanelHeader || !m_dragMoved) return;
    const float u = m_uiScale;
    const float headerH = m_metrics.headerHpx();
    const int col = m_metrics.columnAt(m_dragMouseX);
    const float x = m_metrics.columnX(col);
    const float y = std::clamp(m_dragMouseY - headerH * 0.5f, m_metrics.marginPx(),
                               std::max(m_metrics.marginPx(), m_metrics.screenH() - m_metrics.marginPx() - m_dragPanelH));
    const float w = m_metrics.panelWpx();
    drawRoundRectPx(m_dragDraw, x, y, w, m_dragPanelH, 3.f * u, design::withAlpha(m_pal.panel, 0.82f), 1.5f * u,
                    &m_pal.accent);
    drawRoundRectPx(m_dragDraw, x + 1.f * u, y + 1.f * u, w - 2.f * u, headerH - 1.f * u, 2.4f * u,
                    design::withAlpha(m_pal.header, 0.92f));
}
// ---------------------------------------------------------------------------
// Popovers (drawn above the base layer)
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildOver() {
    if (!m_overDraw || !m_overLabels) return;
    m_overDraw->clear();
    m_overLabels->removeAllChildren();
    m_overHits.clear();
    m_overDirty = false;
    if (!m_client) return;

    switch (m_popKind) {
        case PopKind::Module: buildModulePopover(m_popId); break;
        case PopKind::Category: buildCategoryPopover(m_popId, m_popTitle); break;
        case PopKind::Themes: buildThemesPopover(); break;
        case PopKind::Profiles: buildProfilesPopover(); break;
        case PopKind::Settings: buildSettingsPopover(); break;
        default: break;
    }
    if (!m_captureModule.empty()) buildCaptureOverlay();
}

void PulseOverlay::buildModulePopover(const std::string& id) {
    if (!m_client || !m_overDraw || !m_overLabels) return;
    const auto* state = m_client->modules().find(id);
    if (!state) return;
    const float u = m_uiScale;
    const float pad = 8.f * u;
    const float x = m_popX, y = m_popY, w = m_popW;
    const float rowX = x + 4.f * u;
    const float rowW = w - 8.f * u;
    const float mid = rowX + rowW * 0.5f;
    auto hovered = [&](float ry, float rh) {
        return m_mouseValid && m_mouseX >= rowX && m_mouseX <= rowX + rowW && m_mouseY >= ry && m_mouseY <= ry + rh;
    };

    drawRoundRectPx(m_overDraw, x, y, w, m_popH, 3.f * u, m_pal.panel, 1.f * u, &m_pal.border);
    float cy = y + pad;

    const std::string cls = std::string(classificationName(state->def.classification));
    const float clsW = textWidthPx(cls, true, 9.f * u);
    addLabel(m_overLabels, cls, true, 9.f * u, classColorFor(state->def.classification), x + w - pad,
             cy + 10.5f * u, 1.f);
    addLabel(m_overLabels, fitText(state->def.name, true, 13.f * u, w - 2.f * pad - clsW - 8.f * u), true, 13.f * u,
             m_pal.text, x + pad, cy + 10.5f * u);
    cy += 21.f * u + 4.f * u;

    if (!state->def.description.empty()) {
        const auto lines = wrapLines(state->def.description, false, 10.f * u, w - 2.f * pad, 2);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            addLabel(m_overLabels, lines[i], false, 10.f * u, m_pal.textDim, x + pad,
                     cy + 6.f * u + static_cast<float>(i) * 12.f * u);
        }
        cy += static_cast<float>(lines.size()) * 12.f * u + 4.f * u;
    }

    if (isOneShotAction(id)) {
        addLabel(m_overLabels, "One-shot action - press the play button to run", false, 10.f * u, m_pal.accent,
                 x + pad, cy + 6.f * u);
        cy += 12.f * u + 4.f * u;
    }

    // Module keybind row
    {
        const float rh = 21.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        const std::string bind = moduleHotkey(id);
        addLabel(m_overLabels, "Keybind", false, 11.f * u, m_pal.text, rowX + 2.f * u, cy + rh * 0.5f);
        addLabel(m_overLabels, fitText(bind.empty() ? "Middle-click" : bind, false, 10.5f * u, rowW - 72.f * u), false,
                 10.5f * u, bind.empty() ? m_pal.textDim : m_pal.accent, rowX + rowW - 2.f * u, cy + rh * 0.5f, 1.f);
        addOverHit(OverAction::ModuleKeybind, id, "", rowX, cy, rowW, rh);
        cy += rh + 3.f * u;
    }

    for (const auto& def : state->def.settings) {
        auto itv = state->values.find(def.key);
        SettingValue value = itv != state->values.end() ? itv->second : def.defaultValue;
        const bool preview = m_previewActive && m_previewModule == id && m_previewKey == def.key;
        const bool numeric = def.type == SettingType::Int || def.type == SettingType::Float;
        if (preview && numeric) value = valueFromScalar(def, m_previewScalar);
        const float rh = (numeric ? 27.f : 21.f) * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);

        switch (def.type) {
            case SettingType::Bool: {
                addLabel(m_overLabels, fitText(def.label, false, 11.f * u, rowW - 22.f * u), false, 11.f * u, m_pal.text,
                         rowX + 2.f * u, cy + rh * 0.5f);
                const float cb = 11.f * u;
                drawCheckbox(m_overDraw, rowX + rowW - cb - 2.f * u, cy + (rh - cb) * 0.5f, cb, value.asBool());
                addOverHit(OverAction::SettingBool, id, def.key, rowX, cy, rowW, rh);
                break;
            }
            case SettingType::Int:
            case SettingType::Float: {
                addLabel(m_overLabels, fitText(def.label, false, 11.f * u, std::max(20.f * u, rowW - 86.f * u)), false,
                         11.f * u, m_pal.text, rowX + 2.f * u, cy + 7.f * u);
                const bool editing = m_editActive && m_editModule == id && m_editKey == def.key;
                if (editing) {
                    const design::Color fieldBg = design::rgb(0x18, 0x18, 0x1B);
                    drawRoundRectPx(m_overDraw, rowX + rowW - 82.f * u, cy + 0.5f * u, 80.f * u, 13.f * u, 2.f * u,
                                    fieldBg, 1.f * u, &m_pal.accent);
                    addLabel(m_overLabels, fitText(m_editBuffer + "|", false, 10.5f * u, 74.f * u), false, 10.5f * u,
                             m_pal.accent, rowX + rowW - 78.f * u, cy + 7.f * u);
                } else {
                    addLabel(m_overLabels, fitText(formatSetting(def, value), false, 10.5f * u, 70.f * u), false,
                             10.5f * u, m_pal.text, rowX + rowW - 2.f * u, cy + 7.f * u, 1.f);
                }
                const double sc = preview ? m_previewScalar : scalarValue(def, value);
                const float trackX = rowX + 2.f * u;
                const float trackW = rowW - 4.f * u;
                drawSlider(m_overDraw, trackX, cy + 18.f * u, trackW, 5.f * u, fractionForScalar(def, sc));
                addOverHit(OverAction::SettingSlider, id, def.key, trackX, cy + 14.f * u, trackW, 13.f * u);
                addOverHit(OverAction::SettingValue, id, def.key, rowX + rowW - 82.f * u, cy, 80.f * u, 14.f * u);
                break;
            }
            case SettingType::Choice: {
                addLabel(m_overLabels, fitText(def.label, false, 11.f * u, std::max(20.f * u, rowW - 98.f * u)), false,
                         11.f * u, m_pal.text, rowX + 2.f * u, cy + rh * 0.5f);
                const float axL = rowX + rowW - 88.f * u;
                const float axR = rowX + rowW - 6.f * u;
                drawTriPx(m_overDraw, axL, cy + rh * 0.5f, 6.f * u, 2, m_pal.text);
                drawTriPx(m_overDraw, axR, cy + rh * 0.5f, 6.f * u, 0, m_pal.text);
                addLabel(m_overLabels, fitText(formatSetting(def, value), false, 10.5f * u, 64.f * u), false, 10.5f * u,
                         m_pal.accent, (axL + axR) * 0.5f, cy + rh * 0.5f, 0.5f);
                addOverHit(OverAction::SettingChoice, id, def.key, axL - 8.f * u, cy, 20.f * u, rh, -1);
                addOverHit(OverAction::SettingChoice, id, def.key, axL + 12.f * u, cy, axR - axL - 30.f * u, rh, 1);
                addOverHit(OverAction::SettingChoice, id, def.key, axR - 8.f * u, cy, 16.f * u, rh, 1);
                break;
            }
            case SettingType::Keybind: {
                const bool capturing = m_captureModule == id && m_captureKey == def.key;
                addLabel(m_overLabels, fitText(def.label, false, 11.f * u, rowW - 86.f * u), false, 11.f * u, m_pal.text,
                         rowX + 2.f * u, cy + rh * 0.5f);
                const std::string bind = value.asString();
                addLabel(m_overLabels, fitText(capturing ? "Press a key..." : (bind.empty() ? "Unbound" : bind), false,
                                              10.5f * u, 76.f * u), false, 10.5f * u,
                         capturing || !bind.empty() ? m_pal.accent : m_pal.textDim, rowX + rowW - 2.f * u,
                         cy + rh * 0.5f, 1.f);
                addOverHit(OverAction::SettingKeybind, id, def.key, rowX, cy, rowW, rh);
                break;
            }
        }
        cy += rh + 2.f * u;
    }

    const auto kids = childrenOf(id);
    if (!kids.empty()) {
        cy += 2.f * u;
        drawLinePx(m_overDraw, x + pad, cy, x + w - pad, cy, 1.f * u, m_pal.border);
        cy += 6.f * u;
        for (const auto* child : kids) {
            const float rh = 21.f * u;
            if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
            if (isOneShotAction(child->def.id)) {
                const float icon = 10.f * u;
                const float ix = rowX + 2.f * u;
                const float iy = cy + (rh - icon) * 0.5f;
                drawRoundRectPx(m_overDraw, ix, iy, icon, icon, 2.2f * u, m_pal.accent, 1.f * u, &m_pal.accentBright);
                drawTriPx(m_overDraw, ix + icon * 0.55f, iy + icon * 0.5f, icon * 0.62f, 0,
                          design::rgb(0x15, 0x11, 0x1D));
            } else {
                drawCheckbox(m_overDraw, rowX + 2.f * u, cy + (rh - 10.f * u) * 0.5f, 10.f * u, child->enabled);
            }
            const bool childPop = hasPopover(child);
            const float rightEdge = rowX + rowW - (childPop ? 14.f * u : 2.f * u);
            const std::string val = rowValueText(child);
            float valW = 0.f;
            if (!val.empty()) {
                const std::string fv = fitText(val, false, 10.5f * u, rowW * 0.4f);
                addLabel(m_overLabels, fv, false, 10.5f * u, child->enabled ? m_pal.accent : m_pal.textDim, rightEdge,
                         cy + rh * 0.5f, 1.f);
                valW = textWidthPx(fv, false, 10.5f * u);
            }
            const float nameX = rowX + 17.f * u;
            const float nameMax = std::max(12.f * u, rightEdge - valW - 4.f * u - nameX);
            addLabel(m_overLabels, fitText(child->def.name, false, 12.f * u, nameMax), false, 12.f * u,
                     child->enabled || isOneShotAction(child->def.id) ? m_pal.text : m_pal.textDim, nameX,
                     cy + rh * 0.5f);
            if (child->favorite) {
                drawStarPx(m_overDraw, rowX + rowW - (childPop ? 20.f * u : 7.f * u), cy + rh * 0.5f, 4.f * u,
                           m_pal.star);
            }
            if (childPop) drawTriPx(m_overDraw, rowX + rowW - 6.f * u, cy + rh * 0.5f, 6.f * u, 0, m_pal.textDim);
            if (childPop) {
                addOverHit(OverAction::ToggleModule, child->def.id, "", rowX, cy, rowW - 14.f * u, rh);
                addOverHit(OverAction::OpenModule, child->def.id, "", rowX + rowW - 14.f * u, cy, 14.f * u, rh);
            } else {
                addOverHit(OverAction::ToggleModule, child->def.id, "", rowX, cy, rowW, rh);
            }
            cy += rh;
        }
        cy += 3.f * u;
    }

    if (!state->def.settings.empty()) {
        const float rh = 21.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        addLabel(m_overLabels, "Reset Settings", true, 10.5f * u, m_pal.textDim, mid, cy + rh * 0.5f, 0.5f);
        addOverHit(OverAction::ResetSettings, id, "", rowX, cy, rowW, rh);
    }
}

void PulseOverlay::buildCategoryPopover(const std::string& key, const std::string& title) {
    const float u = m_uiScale;
    const float pad = 8.f * u;
    const float x = m_popX, y = m_popY, w = m_popW;
    const float rowX = x + 4.f * u;
    const float rowW = w - 8.f * u;
    auto hovered = [&](float ry, float rh) {
        return m_mouseValid && m_mouseX >= rowX && m_mouseX <= rowX + rowW && m_mouseY >= ry && m_mouseY <= ry + rh;
    };
    drawRoundRectPx(m_overDraw, x, y, w, m_popH, 3.f * u, m_pal.panel, 1.f * u, &m_pal.border);
    float cy = y + pad;
    addLabel(m_overLabels, fitText(title, true, 13.f * u, w - 2.f * pad), true, 13.f * u, m_pal.text, x + pad,
             cy + 11.f * u);
    cy += 22.f * u;

    struct Item {
        const char* label;
        OverAction action;
    };
    const Item items[3] = {
        {"Enable All", OverAction::CatEnableAll},
        {"Disable All", OverAction::CatDisableAll},
        {"Reset Settings", OverAction::CatReset},
    };
    for (const auto& item : items) {
        const float rh = 21.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        addLabel(m_overLabels, item.label, false, 11.f * u, m_pal.text, rowX + 4.f * u, cy + rh * 0.5f);
        addOverHit(item.action, key, key, rowX, cy, rowW, rh);
        cy += rh;
    }
}

void PulseOverlay::buildThemesPopover() {
    if (!m_client) return;
    const float u = m_uiScale;
    const float pad = 8.f * u;
    const float x = m_popX, y = m_popY, w = m_popW;
    const float rowX = x + 4.f * u;
    const float rowW = w - 8.f * u;
    auto hovered = [&](float ry, float rh) {
        return m_mouseValid && m_mouseX >= rowX && m_mouseX <= rowX + rowW && m_mouseY >= ry && m_mouseY <= ry + rh;
    };
    drawRoundRectPx(m_overDraw, x, y, w, m_popH, 3.f * u, m_pal.panel, 1.f * u, &m_pal.border);
    float cy = y + pad;
    addLabel(m_overLabels, "Theme", true, 13.f * u, m_pal.text, x + pad, cy + 11.f * u);
    cy += 22.f * u;

    const Theme* active = m_client->activeTheme();
    for (const auto& theme : ThemeLibrary::presets()) {
        const float rh = 21.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        const bool isActive = active && active->id == theme.id;
        const design::Color swatch = design::rgb(theme.accent.r, theme.accent.g, theme.accent.b);
        m_overDraw->drawDot(pt(rowX + 10.f * u, cy + rh * 0.5f), (4.5f * u) / std::max(m_metrics.ppp, 0.01f), cc(swatch));
        addLabel(m_overLabels, fitText(theme.name, false, 11.f * u, rowW - 40.f * u), false, 11.f * u,
                 isActive ? m_pal.accent : m_pal.text, rowX + 20.f * u, cy + rh * 0.5f);
        if (isActive) {
            const float ck = 9.f * u;
            const float cx = rowX + rowW - 12.f * u;
            const float midY = cy + rh * 0.5f;
            drawLinePx(m_overDraw, cx - ck * 0.5f, midY, cx - ck * 0.1f, midY + ck * 0.4f, 1.6f * u, m_pal.accent);
            drawLinePx(m_overDraw, cx - ck * 0.1f, midY + ck * 0.4f, cx + ck * 0.55f, midY - ck * 0.4f, 1.6f * u,
                       m_pal.accent);
        }
        addOverHit(OverAction::Theme, theme.id, "", rowX, cy, rowW, rh);
        cy += rh;
    }
}

void PulseOverlay::buildProfilesPopover() {
    if (!m_client) return;
    const float u = m_uiScale;
    const float pad = 8.f * u;
    const float x = m_popX, y = m_popY, w = m_popW;
    const float rowX = x + 4.f * u;
    const float rowW = w - 8.f * u;
    auto hovered = [&](float ry, float rh) {
        return m_mouseValid && m_mouseX >= rowX && m_mouseX <= rowX + rowW && m_mouseY >= ry && m_mouseY <= ry + rh;
    };
    drawRoundRectPx(m_overDraw, x, y, w, m_popH, 3.f * u, m_pal.panel, 1.f * u, &m_pal.border);
    float cy = y + pad;
    addLabel(m_overLabels, "Profiles", true, 13.f * u, m_pal.text, x + pad, cy + 11.f * u);
    cy += 22.f * u;

    for (const auto& profile : m_client->profiles().profiles()) {
        const float rh = 21.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        addLabel(m_overLabels, fitText(profile.name, false, 11.f * u, rowW - 12.f * u), false, 11.f * u, m_pal.text,
                 rowX + 4.f * u, cy + rh * 0.5f);
        addOverHit(OverAction::Profile, profile.id, "", rowX, cy, rowW, rh);
        cy += rh;
    }
    const float rh = 21.f * u;
    if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
    drawLinePx(m_overDraw, x + pad, cy, x + w - pad, cy, 1.f * u, m_pal.border);
    addLabel(m_overLabels, "Save Current", true, 10.5f * u, m_pal.accent, x + w * 0.5f, cy + rh * 0.5f, 0.5f);
    addOverHit(OverAction::SaveProfile, "", "", rowX, cy, rowW, rh);
}

void PulseOverlay::buildSettingsPopover() {
    if (!m_client) return;
    const float u = m_uiScale;
    const float pad = 8.f * u;
    const float x = m_popX, y = m_popY, w = m_popW;
    const float rowX = x + 4.f * u;
    const float rowW = w - 8.f * u;
    auto hovered = [&](float ry, float rh) {
        return m_mouseValid && m_mouseX >= rowX && m_mouseX <= rowX + rowW && m_mouseY >= ry && m_mouseY <= ry + rh;
    };
    drawRoundRectPx(m_overDraw, x, y, w, m_popH, 3.f * u, m_pal.panel, 1.f * u, &m_pal.border);
    float cy = y + pad;
    addLabel(m_overLabels, "Settings", true, 13.f * u, m_pal.text, x + pad, cy + 11.f * u);
    cy += 22.f * u;

    {
        const float rh = 21.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        addLabel(m_overLabels, "Notifications", false, 11.f * u, m_pal.text, rowX + 4.f * u, cy + rh * 0.5f);
        const float cb = 11.f * u;
        drawCheckbox(m_overDraw, rowX + rowW - cb - 4.f * u, cy + (rh - cb) * 0.5f, cb,
                     m_client->modules().isEnabled("general.notifications"));
        addOverHit(OverAction::Notifications, "", "", rowX, cy, rowW, rh);
        cy += rh + 4.f * u;
    }
    {
        const float rh = 27.f * u;
        if (hovered(cy, rh)) drawRoundRectPx(m_overDraw, rowX, cy, rowW, rh, 2.f * u, m_pal.rowHover);
        addLabel(m_overLabels, "Background Dim", false, 11.f * u, m_pal.text, rowX + 4.f * u, cy + 7.f * u);
        char buffer[16];
        std::snprintf(buffer, sizeof(buffer), "%d%%", static_cast<int>(std::lround(m_dimPercent)));
        addLabel(m_overLabels, buffer, false, 10.5f * u, m_pal.text, rowX + rowW - 4.f * u, cy + 7.f * u, 1.f);
        const float trackX = rowX + 4.f * u;
        const float trackW = rowW - 8.f * u;
        drawSlider(m_overDraw, trackX, cy + 18.f * u, trackW, 5.f * u, std::clamp(m_dimPercent / 70.f, 0.f, 1.f));
        addOverHit(OverAction::DimSlider, "", "__dim", trackX, cy + 14.f * u, trackW, 13.f * u);
    }
}

void PulseOverlay::buildCaptureOverlay() {
    if (!m_overDraw || !m_overLabels) return;
    const float u = m_uiScale;
    const float margin = m_metrics.marginPx();
    const float w = std::min(280.f * u, m_metrics.screenW() - 2.f * margin);
    const float h = 40.f * u;
    const float x = (m_metrics.screenW() - w) * 0.5f;
    const float y = m_metrics.screenH() - margin - h - 4.f * u;
    drawRoundRectPx(m_overDraw, x, y, w, h, 3.f * u, design::withAlpha(m_pal.panel, 0.98f), 1.2f * u, &m_pal.accent);
    const std::string text = "Press a key to bind  |  ESC cancel  |  Backspace clear";
    addLabel(m_overLabels, fitText(text, false, 11.f * u, w - 16.f * u), false, 11.f * u, m_pal.text, x + w * 0.5f,
             y + h * 0.5f, 0.5f);
}
// ---------------------------------------------------------------------------
// Frame update, hover, toast
// ---------------------------------------------------------------------------

void PulseOverlay::update(float dt) {
    if (!m_client) return;
    if (!m_client->attemptActive()) m_client->tickToast(dt);
    refreshEnvironment();

    if (m_dim) {
        m_dim->setContentSize({m_metrics.winW, m_metrics.winH});
        m_dim->setColor({0, 0, 0});
        m_dim->setOpacity(static_cast<GLubyte>(std::clamp(m_dimPercent, 0.f, 70.f) / 100.f * 255.f + 0.5f));
        m_dim->setVisible(m_open);
    }

    if (m_metrics.winW != m_lastWinW || m_metrics.winH != m_lastWinH || m_metrics.ppp != m_lastPpp
        || m_uiScale != m_lastUiScale) {
        m_lastWinW = m_metrics.winW;
        m_lastWinH = m_metrics.winH;
        m_lastPpp = m_metrics.ppp;
        m_lastUiScale = m_uiScale;
        m_baseDirty = true;
        m_overDirty = true;
    }

    if (m_open) {
        float mx = 0.f, my = 0.f;
        if (mousePx(mx, my)) {
            m_mouseX = mx;
            m_mouseY = my;
            m_mouseValid = true;
        } else {
            m_mouseValid = false;
        }
        if (m_baseDirty) rebuildBase();
        if (m_overDirty) rebuildOver();

        if (m_dragMode == DragMode::None) {
            int hb = -1;
            int ho = -1;
            if (m_mouseValid && m_popKind != PopKind::None) {
                if (const OverHit* oh = findOverHit(m_mouseX, m_mouseY)) {
                    ho = static_cast<int>(oh - m_overHits.data());
                }
            }
            if (m_mouseValid && ho < 0) {
                if (const BaseHit* bh = findBaseHit(m_mouseX, m_mouseY)) {
                    hb = static_cast<int>(bh - m_baseHits.data());
                }
            }
            if (hb != m_hoverBase) {
                m_hoverBase = hb;
                redrawHover();
            }
            if (ho != m_hoverOver) {
                m_hoverOver = ho;
                if (m_popKind != PopKind::None || !m_captureModule.empty()) m_overDirty = true;
            }
        }
    } else {
        m_mouseValid = false;
    }

    if (!m_toastDraw || !m_toastLabel) return;
    const std::string text = m_client->toastText();
    const double remaining = m_client->toastRemaining();
    const bool show = !text.empty() && remaining > 0.0 && m_client->modules().isEnabled("general.notifications");
    if (!show) {
        if (m_toastLabel->isVisible()) m_toastLabel->setVisible(false);
        if (m_toastCachedAlpha != -1.f) {
            m_toastDraw->clear();
            m_toastCachedText.clear();
            m_toastCachedAlpha = -1.f;
        }
        return;
    }
    const float alpha = static_cast<float>(std::clamp(remaining / 0.35, 0.0, 1.0));
    if (text == m_toastCachedText && std::fabs(alpha - m_toastCachedAlpha) < 0.008f) return;
    m_toastCachedText = text;
    m_toastCachedAlpha = alpha;

    m_toastDraw->clear();
    const float u = m_uiScale;
    const float maxW = 260.f * u;
    const float fontPx = 12.f * u;
    const std::string fitted = fitText(text, false, fontPx, maxW - 20.f * u);
    const float tw = textWidthPx(fitted, false, fontPx);
    const float w = std::min(maxW, tw + 20.f * u);
    const float h = 24.f * u;
    const float x = m_metrics.screenW() - m_metrics.marginPx() - w;
    const float y = m_metrics.screenH() - m_metrics.marginPx() - h;
    const design::Color bg = design::withAlpha(m_pal.panel, 0.97f * alpha);
    const design::Color border = design::withAlpha(m_pal.border, alpha);
    drawRoundRectPx(m_toastDraw, x, y, w, h, 3.f * u, bg, 1.f * u, &border);
    drawRoundRectPx(m_toastDraw, x, y, 3.f * u, h, 1.4f * u, design::withAlpha(m_pal.accent, alpha));
    m_toastLabel->setString(fitted.c_str());
    const float k = m_ptPerNativeRegular;
    const float ppp = std::max(m_metrics.ppp, 0.01f);
    m_toastLabel->setScale((fontPx / static_cast<float>(fontdata::kRegularNativePx))
                           / (std::max(k, 0.001f) * ppp));
    m_toastLabel->setColor(color3(design::withAlpha(m_pal.text, alpha)));
    m_toastLabel->setOpacity(static_cast<GLubyte>(std::clamp(alpha, 0.f, 1.f) * 255.f + 0.5f));
    m_toastLabel->setPosition(pt(x + 10.f * u, y + h * 0.5f));
    m_toastLabel->setVisible(true);
}

// ---------------------------------------------------------------------------
// Input actions
// ---------------------------------------------------------------------------

void PulseOverlay::toggleModule(const std::string& id) {
    if (!m_client) return;
    // ModuleManager's change callback persists the config on every notification.
    m_client->modules().toggle(id);
    const auto* state = m_client->modules().find(id);
    m_client->setStatus((state && state->enabled ? "Enabled: " : "Disabled: ") + (state ? state->def.name : id));
    m_baseDirty = true;
    m_overDirty = true;
}

const SettingDef* PulseOverlay::findSetting(const std::string& id, const std::string& key) const {
    if (!m_client) return nullptr;
    const auto* state = m_client->modules().find(id);
    if (!state) return nullptr;
    for (const auto& def : state->def.settings) {
        if (def.key == key) return &def;
    }
    return nullptr;
}

void PulseOverlay::beginSliderDrag(const OverAction action, const std::string& id, const std::string& key,
                                   float trackX, float trackW) {
    m_dragMode = DragMode::Slider;
    m_sliderAction = action;
    m_sliderModule = id;
    m_sliderKey = key;
    m_sliderTrackX = trackX;
    m_sliderTrackW = std::max(1.f, trackW);
    m_sliderStep = 0.f;
    if (action == OverAction::SettingSlider) {
        const auto* def = findSetting(id, key);
        if (!def) {
            m_dragMode = DragMode::None;
            m_sliderAction = OverAction::None;
            return;
        }
        m_sliderMin = static_cast<float>(def->minValue);
        m_sliderMax = static_cast<float>(def->maxValue);
        m_sliderStep = static_cast<float>(def->step);
        SettingValue value = def->defaultValue;
        if (const auto* state = m_client ? m_client->modules().find(id) : nullptr) {
            auto it = state->values.find(key);
            if (it != state->values.end()) value = it->second;
        }
        m_previewActive = true;
        m_previewModule = id;
        m_previewKey = key;
        m_previewScalar = scalarValue(*def, value);
    } else if (key == "__dim") {
        m_sliderMin = 0.f;
        m_sliderMax = 70.f;
        m_sliderStep = 1.f;
    } else {
        m_sliderMin = 60.f;
        m_sliderMax = 250.f;
        m_sliderStep = 5.f;
    }
}

void PulseOverlay::applySliderDrag(float xPx) {
    if (m_dragMode != DragMode::Slider) return;
    const float f = std::clamp((xPx - m_sliderTrackX) / m_sliderTrackW, 0.f, 1.f);
    float raw = m_sliderMin + f * (m_sliderMax - m_sliderMin);
    if (m_sliderStep > 0.f) raw = m_sliderMin + std::round((raw - m_sliderMin) / m_sliderStep) * m_sliderStep;
    raw = std::clamp(raw, std::min(m_sliderMin, m_sliderMax), std::max(m_sliderMin, m_sliderMax));
    if (m_sliderAction == OverAction::SettingSlider) {
        m_previewScalar = static_cast<double>(raw);
        m_previewActive = true;
        m_baseDirty = true;
        m_overDirty = true;
    } else if (m_sliderKey == "__dim") {
        m_dimPercent = std::clamp(std::round(raw), 0.f, 70.f);
        m_overDirty = true;
    } else if (m_sliderKey == "__scale") {
        m_uiScale = std::clamp(raw / 100.f, 0.6f, 2.5f);
        refreshEnvironment();
        m_baseDirty = true;
        m_overDirty = true;
    }
}

void PulseOverlay::finishSliderDrag() {
    if (m_dragMode != DragMode::Slider) return;
    if (m_sliderAction == OverAction::SettingSlider) {
        if (m_previewActive && m_client) {
            if (const auto* def = findSetting(m_sliderModule, m_sliderKey)) {
                const SettingValue value = valueFromScalar(*def, m_previewScalar);
                m_client->modules().setSetting(m_sliderModule, m_sliderKey, value);
            }
        }
        m_previewActive = false;
        m_baseDirty = true;
        m_overDirty = true;
    } else {
        m_previewActive = false;
        saveUiState();
        m_baseDirty = true;
        m_overDirty = true;
    }
    m_dragMode = DragMode::None;
    m_sliderAction = OverAction::None;
    m_sliderModule.clear();
    m_sliderKey.clear();
}

void PulseOverlay::cycleChoice(const std::string& id, const std::string& key, int direction) {
    if (!m_client) return;
    const auto* def = findSetting(id, key);
    if (!def || def->choices.empty()) return;
    const auto* state = m_client->modules().find(id);
    if (!state) return;
    std::string current = def->defaultValue.asString();
    auto it = state->values.find(key);
    if (it != state->values.end()) current = it->second.asString();
    int index = 0;
    for (int i = 0; i < static_cast<int>(def->choices.size()); ++i) {
        if (def->choices[static_cast<std::size_t>(i)] == current) { index = i; break; }
    }
    const int count = static_cast<int>(def->choices.size());
    index = ((index + direction) % count + count) % count;
    m_client->modules().setSetting(id, key, SettingValue(def->choices[static_cast<std::size_t>(index)]));
    m_baseDirty = true;
    m_overDirty = true;
}

void PulseOverlay::commitNumericEdit() {
    if (!m_editActive) return;
    const std::string mod = m_editModule;
    const std::string key = m_editKey;
    const std::string buffer = m_editBuffer;
    m_editActive = false;
    m_overDirty = true;
    if (!m_client || buffer.empty()) return;
    const auto* def = findSetting(mod, key);
    if (!def) return;
    char* end = nullptr;
    const double parsed = std::strtod(buffer.c_str(), &end);
    if (end == buffer.c_str()) return;
    double lo = def->minValue;
    double hi = def->maxValue;
    if (hi < lo) std::swap(lo, hi);
    const double clamped = std::clamp(parsed, lo, hi);
    m_client->modules().setSetting(mod, key, valueFromScalar(*def, clamped));
    m_baseDirty = true;
    m_overDirty = true;
}

void PulseOverlay::cycleTheme(int direction) {
    if (m_client) m_client->cycleTheme(direction);
    m_baseDirty = true;
    m_overDirty = true;
}

void PulseOverlay::dragPlacePanel(float xPx, float yPx) {
    m_dragMouseX = xPx;
    m_dragMouseY = yPx;
    updateDragGhost();
}

void PulseOverlay::onBasePress(const BaseHit& hit) {
    if (!m_client) return;
    switch (hit.kind) {
        case BaseKind::PanelHeader:
            if (m_openMenu == hit.id) m_openMenu.clear();
            else m_openMenu = hit.id;
            m_searchFocused = false;
            m_searchQuery.clear();
            m_favFilter = false;
            m_activeFilter = false;
            m_menuScroll = 0.f;
            closePopover();
            saveUiState();
            m_baseDirty = true;
            break;
        case BaseKind::ModuleRow:
            if (ctrlDown()) {
                m_client->modules().toggleFavorite(hit.id);
                const auto* state = m_client->modules().find(hit.id);
                m_client->save();
                m_client->setStatus(std::string(state && state->favorite ? "Favorite: " : "Unfavorited: ")
                                    + (state ? state->def.name : hit.id));
            } else {
                toggleModule(hit.id);
            }
            break;
        case BaseKind::ModuleArrow:
            openModulePopover(hit.id, hit.x, hit.y, hit.w, hit.h);
            break;
        case BaseKind::PulseSearch:
            m_searchFocused = true;
            m_baseDirty = true;
            break;
        case BaseKind::PulseFav:
            m_favFilter = !m_favFilter;
            m_baseDirty = true;
            break;
        case BaseKind::PulseActive:
            m_activeFilter = !m_activeFilter;
            m_baseDirty = true;
            break;
        case BaseKind::PulseProfiles:
            openKindPopover(PopKind::Profiles, hit.x, hit.y, hit.w, hit.h);
            break;
        case BaseKind::PulseTheme:
            openKindPopover(PopKind::Themes, hit.x, hit.y, hit.w, hit.h);
            break;
        case BaseKind::PulseSettings:
            openKindPopover(PopKind::Settings, hit.x, hit.y, hit.w, hit.h);
            break;
        case BaseKind::PulseReset:
            resetLayoutToDefault();
            break;
        default:
            break;
    }
}

void PulseOverlay::onOverPress(const OverHit& hit, bool rightButton) {
    if (!m_client) return;
    switch (hit.action) {
        case OverAction::ToggleModule:
            toggleModule(hit.id);
            break;
        case OverAction::OpenModule:
            openModulePopover(hit.id, hit.x - 80.f * m_uiScale, hit.y, m_metrics.popWpx(), hit.h);
            break;
        case OverAction::SettingBool: {
            const auto* def = findSetting(hit.id, hit.key);
            if (!def) break;
            bool current = def->defaultValue.asBool();
            if (const auto* state = m_client->modules().find(hit.id)) {
                auto it = state->values.find(hit.key);
                if (it != state->values.end()) current = it->second.asBool();
            }
            m_client->modules().setSetting(hit.id, hit.key, SettingValue(!current));
            m_baseDirty = true;
            m_overDirty = true;
            break;
        }
        case OverAction::SettingValue: {
            const auto* def = findSetting(hit.id, hit.key);
            if (!def) break;
            SettingValue value = def->defaultValue;
            if (const auto* state = m_client->modules().find(hit.id)) {
                auto it = state->values.find(hit.key);
                if (it != state->values.end()) value = it->second;
            }
            m_editActive = true;
            m_editModule = hit.id;
            m_editKey = hit.key;
            m_editBuffer = def->type == SettingType::Int ? std::to_string(value.asInt()) : trimNumber(value.asDouble(), 4);
            m_overDirty = true;
            break;
        }
        case OverAction::SettingChoice:
            cycleChoice(hit.id, hit.key, hit.aux < 0 ? -1 : 1);
            break;
        case OverAction::SettingKeybind:
        case OverAction::ModuleKeybind:
            m_captureModule = hit.id;
            m_captureKey = hit.action == OverAction::SettingKeybind ? hit.key : std::string();
            m_editActive = false;
            m_overDirty = true;
            break;
        case OverAction::ResetSettings: {
            m_client->modules().resetSettings(hit.id);
            const auto* state = m_client->modules().find(hit.id);
            m_client->setStatus("Reset settings: " + (state ? state->def.name : hit.id));
            m_baseDirty = true;
            m_overDirty = true;
            break;
        }
        case OverAction::CatEnableAll:
        case OverAction::CatDisableAll:
        case OverAction::CatReset: {
            const std::string slug = hit.id.rfind("cat:", 0) == 0 ? hit.id.substr(4) : hit.id;
            auto category = categoryFromSlug(slug);
            if (!category) break;
            for (const auto* state : m_client->modules().byCategory(*category)) {
                if (!state) continue;
                if (hit.action == OverAction::CatEnableAll) m_client->modules().setEnabled(state->def.id, true);
                else if (hit.action == OverAction::CatDisableAll) m_client->modules().setEnabled(state->def.id, false);
                else m_client->modules().resetSettings(state->def.id);
            }
            m_baseDirty = true;
            m_overDirty = true;
            break;
        }
        case OverAction::CollapsePanel:
            m_collapsed[hit.key] = !m_collapsed[hit.key];
            saveUiState();
            m_baseDirty = true;
            m_overDirty = true;
            break;
        case OverAction::Theme:
            m_client->selectTheme(hit.id);
            m_baseDirty = true;
            m_overDirty = true;
            break;
        case OverAction::Profile: {
            const auto* profile = m_client->profiles().find(hit.id);
            if (profile) {
                const std::string name = profile->name;
                const bool ok = m_client->profiles().apply(hit.id, m_client->modules());
                m_client->save();
                if (ok) m_client->setStatus("Profile: " + name);
            }
            m_baseDirty = true;
            m_overDirty = true;
            break;
        }
        case OverAction::SaveProfile: {
            int n = 1;
            std::string id;
            do {
                id = "custom-" + std::to_string(n++);
            } while (m_client->profiles().find(id));
            const std::string name = "Custom " + std::to_string(n - 1);
            auto result = m_client->profiles().create(id, name, "Saved from the PULSE overlay", m_client->modules());
            m_client->save();
            if (result.ok) m_client->setStatus("Profile saved: " + name);
            m_popH = profilesPopoverHeight();
            m_overDirty = true;
            break;
        }
        case OverAction::Notifications:
            toggleModule("general.notifications");
            m_overDirty = true;
            break;
        default:
            (void)rightButton;
            break;
    }
}

// ---------------------------------------------------------------------------
// Keyboard, mouse button, scroll and touch dispatch
// ---------------------------------------------------------------------------

bool PulseOverlay::typeSearchChar(int keyCode) {
    if (m_searchQuery.size() >= 32) return false;
    char ch = 0;
    if (keyCode >= 0x41 && keyCode <= 0x5A) ch = static_cast<char>(keyCode - 'A' + 'a');
    else if (keyCode >= 0x30 && keyCode <= 0x39) ch = static_cast<char>(keyCode);
    else if (keyCode >= 0x60 && keyCode <= 0x69) ch = static_cast<char>('0' + keyCode - 0x60);
    else if (keyCode == 0x20) ch = ' ';
    else if (keyCode == 0xBD) ch = '-';
    else if (keyCode == 0xBE) ch = '.';
    if (ch == 0) return false;
    m_searchQuery.push_back(ch);
    if (m_openMenu != "pulse") {
        m_openMenu = "pulse";
        m_menuScroll = 0.f;
        closePopover();
    }
    m_baseDirty = true;
    return true;
}

bool PulseOverlay::handleHotkey(int keyCode, std::uint8_t modifiers) {
    if (!m_client || m_open) return false;
    for (const auto& [id, binding] : m_moduleKeys) {
        if (bindingMatches(binding, keyCode, modifiers)) {
            toggleModule(id);
            return true;
        }
    }
    return false;
}

bool PulseOverlay::handleKey(int keyCode, std::uint8_t modifiers) {
    if (!m_open || !m_client) return false;

    if (!m_captureModule.empty()) {
        if (keyCode == 0x1B) {
            m_captureModule.clear();
            m_captureKey.clear();
            m_overDirty = true;
            return true;
        }
        if (keyCode == 0x10 || keyCode == 0x11 || keyCode == 0x12) return true;
        const std::string mod = m_captureModule;
        const std::string key = m_captureKey;
        const bool clear = keyCode == 0x08 || keyCode == 0x2E;
        const std::string binding = clear ? std::string() : bindingFromKey(keyCode, modifiers);
        if (!clear && binding.empty()) return true;
        if (key.empty()) {
            setModuleHotkey(mod, binding);
        } else {
            m_client->modules().setSetting(mod, key, SettingValue(binding));
            m_client->save();
        }
        m_captureModule.clear();
        m_captureKey.clear();
        m_baseDirty = true;
        m_overDirty = true;
        return true;
    }

    if (m_editActive) {
        if (keyCode == 0x0D) {
            commitNumericEdit();
            return true;
        }
        if (keyCode == 0x1B) {
            m_editActive = false;
            m_overDirty = true;
            return true;
        }
        if (keyCode == 0x08) {
            if (!m_editBuffer.empty()) m_editBuffer.pop_back();
            m_overDirty = true;
            return true;
        }
        std::string ch;
        if (keyCode >= 0x30 && keyCode <= 0x39) ch = std::string(1, static_cast<char>(keyCode));
        else if (keyCode >= 0x60 && keyCode <= 0x69) ch = std::to_string(keyCode - 0x60);
        else if (keyCode == 0xBE || keyCode == 0x6E) ch = ".";
        else if (keyCode == 0xBD || keyCode == 0x6D) ch = "-";
        if (!ch.empty() && m_editBuffer.size() < 16) {
            m_editBuffer += ch;
            m_overDirty = true;
        }
        return true;
    }

    if (keyCode == 0x1B) {
        if (m_popKind != PopKind::None) {
            closePopover();
            m_baseDirty = true;
            return true;
        }
        if (m_searchFocused) {
            m_searchFocused = false;
            m_baseDirty = true;
            return true;
        }
        if (!m_openMenu.empty()) {
            m_openMenu.clear();
            m_searchQuery.clear();
            m_favFilter = false;
            m_activeFilter = false;
            saveUiState();
            m_baseDirty = true;
            return true;
        }
        return false;
    }
    if (keyCode == 0x09) return false;
    if ((modifiers & 2) && keyCode == 0x50) {
        m_openMenu = "pulse";
        m_searchFocused = true;
        m_menuScroll = 0.f;
        saveUiState();
        m_baseDirty = true;
        return true;
    }
    if (m_searchFocused) {
        if (keyCode == 0x0D) {
            m_searchFocused = false;
            m_baseDirty = true;
            return true;
        }
        if (keyCode == 0x08) {
            if (!m_searchQuery.empty()) {
                m_searchQuery.pop_back();
                while (!m_searchQuery.empty() && (static_cast<unsigned char>(m_searchQuery.back()) & 0xC0) == 0x80) {
                    m_searchQuery.pop_back();
                }
                m_baseDirty = true;
            }
            return true;
        }
        typeSearchChar(keyCode);
        return true;
    }
    if ((modifiers & 0x0E) == 0 && typeSearchChar(keyCode)) {
        m_searchFocused = true;
        return true;
    }
    return false;
}

void PulseOverlay::handleMouseButton(int button, bool press, std::uint8_t modifiers) {
    if (!m_open || !m_client || !press) return;
    if (button == 0) return; // left button arrives through cocos touch events
    float x = 0.f, y = 0.f;
    if (!mousePx(x, y)) return;
    m_mouseX = x;
    m_mouseY = y;
    m_mouseValid = true;
    (void)modifiers;

    if (button == 2) { // middle click: bind hotkey
        if (!m_captureModule.empty()) {
            m_captureModule.clear();
            m_captureKey.clear();
            m_overDirty = true;
            return;
        }
        if (m_popKind != PopKind::None) {
            if (const OverHit* oh = findOverHit(x, y)) {
                const OverHit copy = *oh;
                if (copy.action == OverAction::SettingKeybind || copy.action == OverAction::ModuleKeybind) {
                    onOverPress(copy, false);
                    return;
                }
                if (copy.action == OverAction::ToggleModule) {
                    m_captureModule = copy.id;
                    m_captureKey.clear();
                    m_overDirty = true;
                    return;
                }
            }
        }
        if (const BaseHit* hit = findBaseHit(x, y)) {
            if (hit->kind == BaseKind::ModuleRow || hit->kind == BaseKind::ModuleArrow) {
                m_captureModule = hit->id;
                m_captureKey.clear();
                m_overDirty = true;
            }
        }
        return;
    }

    if (button == 1) { // right click: category settings / module popover
        if (m_popKind != PopKind::None) {
            if (const OverHit* oh = findOverHit(x, y)) {
                const OverHit copy = *oh;
                if (copy.action == OverAction::SettingChoice) cycleChoice(copy.id, copy.key, -1);
                return;
            }
            if (x >= m_popX && x <= m_popX + m_popW && y >= m_popY && y <= m_popY + m_popH) return;
            closePopover();
        }
        const BaseHit* hit = findBaseHit(x, y);
        if (!hit) return;
        const BaseHit copy = *hit;
        if (copy.kind == BaseKind::PanelHeader) {
            if (copy.id == "pulse") openKindPopover(PopKind::Settings, copy.x, copy.y, copy.w, copy.h);
            else openCategoryPopover(copy.id, copy.x, copy.y, copy.w, copy.h);
        } else if (copy.kind == BaseKind::ModuleRow || copy.kind == BaseKind::ModuleArrow) {
            openModulePopover(copy.id, copy.x, copy.y, copy.w, copy.h);
        }
    }
}

void PulseOverlay::handleScroll(double yoff) {
    if (!m_open) return;
    float x = 0.f, y = 0.f;
    if (m_mouseValid) {
        x = m_mouseX;
        y = m_mouseY;
    } else if (mousePx(x, y)) {
        m_mouseX = x;
        m_mouseY = y;
        m_mouseValid = true;
    } else {
        return;
    }
    if (m_popKind != PopKind::None && x >= m_popX && x <= m_popX + m_popW && y >= m_popY && y <= m_popY + m_popH) {
        return;
    }
    if (m_menuMaxScroll <= 0.f) return;
    const float delta = static_cast<float>(yoff) * 36.f * m_uiScale;
    m_menuScroll = std::clamp(m_menuScroll - delta, 0.f, m_menuMaxScroll);
    m_baseDirty = true;
}

void PulseOverlay::registerWithTouchDispatcher() {
    cocos2d::CCTouchDispatcher::get()->addTargetedDelegate(this, cocos2d::kCCMenuHandlerPriority + 1, true);
}

bool PulseOverlay::ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent*) {
    if (!touch || !m_open) return false;
    const CCPoint local = convertTouchToNodeSpace(touch);
    float x = 0.f, y = 0.f;
    if (!toPxCoords(local, x, y)) return false;
    m_touchActive = true;
    m_touchMoved = false;
    m_pressX = x;
    m_pressY = y;

    if (!m_captureModule.empty()) {
        m_captureModule.clear();
        m_captureKey.clear();
        m_overDirty = true;
        return true;
    }

    if (m_popKind != PopKind::None) {
        if (const OverHit* oh = findOverHit(x, y)) {
            const OverHit copy = *oh;
            if (copy.action == OverAction::SettingSlider || copy.action == OverAction::DimSlider) {
                const bool dim = copy.action == OverAction::DimSlider;
                beginSliderDrag(dim ? OverAction::None : OverAction::SettingSlider, copy.id, dim ? "__dim" : copy.key,
                                copy.x, copy.w);
                applySliderDrag(x);
                return true;
            }
            onOverPress(copy, false);
            return true;
        }
        if (x >= m_popX && x <= m_popX + m_popW && y >= m_popY && y <= m_popY + m_popH) return true;
        closePopover();
    }

    const BaseHit* bh = findBaseHit(x, y);
    if (bh) {
        const BaseHit copy = *bh;
        if (copy.kind == BaseKind::PulseScale) {
            beginSliderDrag(OverAction::None, "", "__scale", copy.x, copy.w);
            applySliderDrag(x);
            return true;
        }
        onBasePress(copy);
        return true;
    }

    const bool inPrimary = m_menuW > 0.f && x >= m_menuX && x <= m_menuX + m_menuW && y >= m_menuY
        && y <= m_menuY + m_menuH;
    const bool inResults = m_resultsVisible && m_resultsW > 0.f && x >= m_resultsX && x <= m_resultsX + m_resultsW
        && y >= m_resultsY && y <= m_resultsY + m_resultsH;
    if (!inPrimary && !inResults && !m_openMenu.empty()) {
        m_openMenu.clear();
        m_searchQuery.clear();
        m_favFilter = false;
        m_activeFilter = false;
        saveUiState();
        m_baseDirty = true;
    }
    if (m_searchFocused) {
        m_searchFocused = false;
        m_baseDirty = true;
    }
    return true;
}

void PulseOverlay::ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent*) {
    if (!m_touchActive || !m_open || !touch) return;
    const CCPoint local = convertTouchToNodeSpace(touch);
    float x = 0.f, y = 0.f;
    if (!toPxCoords(local, x, y)) return;
    if (m_dragMode == DragMode::PanelHeader) {
        if (!m_dragMoved && std::hypot(x - m_pressX, y - m_pressY) > 4.f * m_uiScale) m_dragMoved = true;
        if (m_dragMoved) {
            m_touchMoved = true;
            if (m_dragPanelKey != "pulse") dragPlacePanel(x, y);
        }
    } else if (m_dragMode == DragMode::Slider) {
        applySliderDrag(x);
    }
}

void PulseOverlay::ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent*) {
    if (!m_touchActive) return;
    m_touchActive = false;
    float x = m_pressX, y = m_pressY;
    if (touch) {
        const CCPoint local = convertTouchToNodeSpace(touch);
        float tx = 0.f, ty = 0.f;
        if (toPxCoords(local, tx, ty)) {
            x = tx;
            y = ty;
        }
    }

    if (m_dragMode == DragMode::PanelHeader) {
        const std::string key = m_dragPanelKey;
        if (m_dragMoved && key != "pulse") {
            const int cols = std::max(1, m_metrics.columns());
            const int targetCol = std::clamp(m_metrics.columnAt(x), 0, cols - 1);
            int order = 0;
            for (const auto& geom : m_panelGeoms) {
                if (geom.key == key) continue;
                if (geom.col != targetCol) continue;
                if (geom.y + geom.h * 0.5f < y) ++order;
            }
            for (auto& [otherKey, placement] : m_placements) {
                if (otherKey == key) continue;
                if (placement.col != targetCol) continue;
                if (placement.order >= order) ++placement.order;
            }
            m_placements[key] = Placement{targetCol, order};
            saveUiState();
        } else if (!m_dragMoved) {
            m_collapsed[key] = !m_collapsed[key];
            saveUiState();
        }
        m_dragMode = DragMode::None;
        m_dragMoved = false;
        if (m_dragDraw) m_dragDraw->clear();
        m_baseDirty = true;
        m_overDirty = true;
        return;
    }
    if (m_dragMode == DragMode::Slider) {
        finishSliderDrag();
        m_baseDirty = true;
        m_overDirty = true;
    }
}

void PulseOverlay::ccTouchCancelled(cocos2d::CCTouch*, cocos2d::CCEvent*) {
    if (m_dragMode == DragMode::Slider) {
        finishSliderDrag();
    }
    m_dragMode = DragMode::None;
    m_dragMoved = false;
    m_touchActive = false;
    if (m_dragDraw) m_dragDraw->clear();
    m_baseDirty = true;
    m_overDirty = true;
}

} // namespace pulse
