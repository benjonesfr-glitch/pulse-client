#include "ui/PulseOverlay.hpp"

#include "app/PulseClient.hpp"
#include "systems/Theme.hpp"

#include <Geode/loader/Mod.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace pulse {

namespace {

using cocos2d::CCLabelBMFont;
using cocos2d::CCLayerColor;
using cocos2d::CCNode;
using cocos2d::CCPoint;
using cocos2d::ccColor3B;
using cocos2d::ccColor4B;

ccColor4B rgba(ccColor3B color, GLubyte alpha) {
    return ccColor4B{color.r, color.g, color.b, alpha};
}

GLubyte lerpByte(GLubyte a, GLubyte b, float t) {
    return static_cast<GLubyte>(a + (b - a) * t);
}

void setLayer(CCLayerColor* layer, ccColor3B color, GLubyte alpha) {
    if (!layer) return;
    layer->setColor(color);
    layer->setOpacity(alpha);
}

ccColor3B mix(ccColor3B a, ccColor3B b, float t) {
    return ccColor3B{lerpByte(a.r, b.r, t), lerpByte(a.g, b.g, t), lerpByte(a.b, b.b, t)};
}

std::string truncate(std::string text, std::size_t maxLen) {
    if (text.size() <= maxLen) return text;
    if (maxLen <= 3) return text.substr(0, maxLen);
    text.resize(maxLen - 3);
    text += "...";
    return text;
}

std::string formatValue(const SettingDef& def, const SettingValue& value) {
    switch (def.type) {
        case SettingType::Bool: return value.asBool() ? "ON" : "OFF";
        case SettingType::Int: {
            std::string out = std::to_string(value.asInt());
            if (!def.unit.empty()) out += def.unit;
            return out;
        }
        case SettingType::Float: {
            char buffer[32];
            std::snprintf(buffer, sizeof(buffer), "%.2f", value.asDouble());
            std::string out = buffer;
            if (!def.unit.empty()) out += def.unit;
            return out;
        }
        case SettingType::Choice:
        case SettingType::Keybind:
            return value.asString();
    }
    return "-";
}

} // namespace

PulseOverlay::PulseOverlay() : m_client(&PulseClient::get()) {}

PulseOverlay::~PulseOverlay() {
    if (m_searchInput) m_searchInput->setDelegate(nullptr);
}

PulseOverlay* PulseOverlay::shared() {
    static PulseOverlay* instance = nullptr;
    if (!instance) {
        instance = new PulseOverlay();
        if (!instance->init()) {
            delete instance;
            return nullptr;
        }
        instance->setID("pulse-overlay");
        instance->retain(); // process-lifetime singleton; survives scene detach
    }
    return instance;
}

bool PulseOverlay::init() {
    if (!cocos2d::CCLayer::init()) return false;
    cocos2d::CCLayer::setTouchEnabled(true);
    cocos2d::CCLayer::setTouchMode(cocos2d::kCCTouchesOneByOne);
    this->setTouchPriority(cocos2d::kCCMenuHandlerPriority + 1);

    refreshPalette();

    m_hudRoot = CCNode::create();
    m_hudRoot->setAnchorPoint({0.f, 0.f});
    m_hudRoot->setPosition({0.f, 0.f});
    addChild(m_hudRoot, 5);

    m_hudBg = CCLayerColor::create({10, 12, 18, 140}, 10.f, 10.f);
    m_hudBg->setAnchorPoint({0.f, 1.f});
    m_hudBg->ignoreAnchorPointForPosition(false);
    m_hudBg->setVisible(false);
    m_hudRoot->addChild(m_hudBg, 0);

    m_hudLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_hudLabel->setAnchorPoint({0.f, 1.f});
    m_hudLabel->setColor({238, 238, 242});
    m_hudLabel->setVisible(false);
    m_hudRoot->addChild(m_hudLabel, 1);

    m_toastLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_toastLabel->setScale(0.4f);
    m_toastLabel->setColor(m_pal.warning);
    m_toastLabel->setAnchorPoint({0.5f, 0.5f});
    m_toastLabel->setVisible(false);
    addChild(m_toastLabel, 30);

    // Panel (dropdown anchored below the dock pill)
    m_panelRoot = CCNode::create();
    m_panelRoot->setAnchorPoint({0.f, 0.f});
    m_panelRoot->setPosition({0.f, 0.f});
    addChild(m_panelRoot, 20);

    m_dim = CCLayerColor::create({5, 5, 8, 0}, 10.f, 10.f);
    m_dim->setAnchorPoint({0.f, 0.f});
    m_dim->setPosition({0.f, 0.f});
    m_panelRoot->addChild(m_dim, 0);

    m_panelBorder = CCLayerColor::create({48, 48, 55, 255}, 10.f, 10.f);
    m_panelBorder->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_panelBorder, 1);

    m_panelBg = CCLayerColor::create({23, 23, 27, 250}, 10.f, 10.f);
    m_panelBg->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_panelBg, 2);

    m_panelLine = CCLayerColor::create({153, 111, 255, 255}, 10.f, 1.f);
    m_panelLine->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_panelLine, 3);

    m_footerBg = CCLayerColor::create({18, 18, 22, 255}, 10.f, 18.f);
    m_footerBg->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_footerBg, 3);

    m_chromeRoot = CCNode::create();
    m_chromeRoot->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_chromeRoot, 4);

    m_columnsRoot = CCNode::create();
    m_columnsRoot->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_columnsRoot, 5);

    m_popoverRoot = CCNode::create();
    m_popoverRoot->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_popoverRoot, 8);

    m_panelRoot->setVisible(false);

    // Persistent dock (closed = single pill; open = pill + search + filters)
    m_barRoot = CCNode::create();
    m_barRoot->setAnchorPoint({0.f, 0.f});
    m_barRoot->setPosition({0.f, 0.f});
    addChild(m_barRoot, 25);

    m_barBg = CCLayerColor::create({23, 23, 27, 250}, 10.f, 10.f);
    m_barBg->setAnchorPoint({0.f, 0.f});
    m_barBg->setVisible(false);
    m_barRoot->addChild(m_barBg, 0);

    m_barLine = CCLayerColor::create({48, 48, 55, 255}, 10.f, 10.f);
    m_barLine->setAnchorPoint({0.f, 0.f});
    m_barLine->setVisible(false);
    m_barRoot->addChild(m_barLine, 1);

    m_searchBg = CCLayerColor::create({13, 13, 17, 255}, 10.f, 10.f);
    m_searchBg->setAnchorPoint({0.f, 0.f});
    m_searchBg->setVisible(false);
    m_barRoot->addChild(m_searchBg, 1);

    // Rebuilt dock content lives under its own node; the background, search
    // field and input above are persistent children that must never be
    // detached (removeAllChildren would drop the only retain on them).
    m_barContent = CCNode::create();
    m_barContent->setAnchorPoint({0.f, 0.f});
    m_barContent->setPosition({0.f, 0.f});
    m_barRoot->addChild(m_barContent, 2);

    m_searchInput = CCTextInputNode::create(140.f, 16.f, "Search modules...", "chatFont.fnt");
    if (m_searchInput) {
        m_searchInput->setDelegate(this);
        m_searchInput->setMaxLabelLength(40);
        m_searchInput->setMaxLabelScale(0.32f);
        m_searchInput->setMaxLabelWidth(132.f);
        m_searchInput->setLabelPlaceholderScale(0.32f);
        m_searchInput->setLabelNormalColor(m_pal.textPrimary);
        m_searchInput->setLabelPlaceholderColor(m_pal.textMuted);
        m_searchInput->setVisible(false);
        m_barRoot->addChild(m_searchInput, 4);
    }

    scheduleUpdate();
    geode::log::info("PULSE overlay init complete");
    return true;
}

void PulseOverlay::refreshPalette() {
    Palette p;
    if (m_client) {
        int r = 130, g = 86, b = 237;
        m_client->accentColor(r, g, b);
        const ccColor3B accent{static_cast<GLubyte>(r), static_cast<GLubyte>(g), static_cast<GLubyte>(b)};
        const Theme* theme = m_client->activeTheme();
        if (theme) {
            p.panel = {theme->background.r, theme->background.g, theme->background.b};
            p.panelAlt = {lerpByte(theme->background.r, 255, 0.03f), lerpByte(theme->background.g, 255, 0.03f),
                          lerpByte(theme->background.b, 255, 0.03f)};
            p.textPrimary = {theme->text.r, theme->text.g, theme->text.b};
            p.textSecondary = mix(p.textPrimary, p.panel, 0.35f);
            p.textMuted = mix(p.textPrimary, p.panel, 0.55f);
            const bool lightPanel = static_cast<int>(p.panel.r) + p.panel.g + p.panel.b > 420;
            p.border = lightPanel ? mix(p.panel, {0, 0, 0}, 0.18f) : mix(p.panel, {255, 255, 255}, 0.14f);
            p.track = lightPanel ? mix(p.panel, {0, 0, 0}, 0.10f) : mix(p.panel, {255, 255, 255}, 0.08f);
            p.rowHover = lightPanel ? mix(p.panel, {0, 0, 0}, 0.07f) : mix(p.panel, {255, 255, 255}, 0.07f);
            p.rowEnabled = mix(p.panel, accent, 0.22f);
        }
        p.accent = accent;
        p.header = accent;
        p.headerHover = mix(accent, {255, 255, 255}, 0.15f);
    }
    m_pal = p;
}

void PulseOverlay::applyTheme() {
    refreshPalette();
    m_chromeDirty = true;
    m_contentDirty = true;
    if (m_panelOpen) {
        rebuildChrome();
        rebuildColumns();
        if (m_popoverOpen) rebuildPopover();
    }
}

void PulseOverlay::markDirty() {
    m_layoutDirty = true;
    m_chromeDirty = true;
    m_contentDirty = true;
}

void PulseOverlay::onAttachedToScene() {
    scheduleUpdate();
    m_layoutDirty = true;
    m_chromeDirty = true;
    m_contentDirty = true;
    geode::log::info("PULSE overlay attached-to-scene state");
}

void PulseOverlay::setPanelVisible(bool open) {
    if (open == m_panelOpen && open != m_closing) return;
    if (open) {
        m_panelOpen = true;
        m_closing = false;
        m_anim = 0.f;
        m_panelRoot->setVisible(true);
        m_layoutDirty = true;
        m_chromeDirty = true;
        m_contentDirty = true;
        if (m_searchBg) m_searchBg->setVisible(true);
        if (m_searchInput) {
            // The delegate is dropped on close so a hidden field never takes
            // text; reattach it before the field becomes visible again.
            m_searchInput->setDelegate(this);
            m_searchInput->setVisible(true);
        }
        geode::log::info("PULSE panel opening: state applied");
    } else if (m_panelOpen) {
        m_panelOpen = false;
        m_closing = true;
        closePopover();
        if (m_searchInput) {
            m_searchInput->onClickTrackNode(false);
            m_searchInput->setDelegate(nullptr);
            m_searchInput->setVisible(false);
        }
        if (m_searchBg) m_searchBg->setVisible(false);
    }
}

void PulseOverlay::layoutForWindow() {
    auto* director = cocos2d::CCDirector::sharedDirector();
    if (!director) return;
    const cocos2d::CCSize win = director->getWinSize();
    m_winW = std::max(240.f, win.width);
    m_winH = std::max(160.f, win.height);
    setContentSize({m_winW, m_winH});

    m_topBarH = 28.f;
    m_bottomBarH = 20.f;
    m_barH = 22.f;
    m_barX = 6.f;
    m_barW = m_winW - 12.f;
    m_barY = m_winH - m_barH - 3.f;

    m_panelX = 6.f;
    m_panelW = m_winW - 12.f;
    m_panelY = m_bottomBarH + 2.f;
    const float panelTop = m_barY - 3.f;
    m_panelH = panelTop - m_panelY;

    const float usableW = m_panelW - 10.f;
    m_colGap = 4.f;
    int cols = static_cast<int>(std::floor((usableW + m_colGap) / (104.f + m_colGap)));
    cols = std::clamp(cols, 1, 6);
    m_colW = std::floor((usableW - m_colGap * static_cast<float>(cols - 1)) / static_cast<float>(cols));
    if (m_colW < 72.f) m_colW = 72.f;

    // Reserve the footer strip (17pt) plus margins below the last row so
    // column rows never bleed over the footer text.
    const float colAreaH = m_panelH - 26.f;
    m_rowsPerCol = std::floor((colAreaH - m_pal.headerH) / m_pal.rowH);
    if (m_rowsPerCol < 1.f) m_rowsPerCol = 1.f;
    m_maxCols = cols;
}

// ---------------------------------------------------------------------------
// Workspace building

void PulseOverlay::buildWorkspaces() {
    m_workspaces.clear();
    auto& modules = m_client->modules();

    std::vector<const ModuleState*> visible;
    const bool searching = !m_searchQuery.empty();
    if (searching) {
        for (const auto& id : modules.search(m_searchQuery, 256)) {
            const ModuleState* state = modules.find(id);
            if (!state) continue;
            visible.push_back(state);
        }
    } else {
        visible = modules.all();
    }

    std::vector<Category> order;
    std::map<Category, std::vector<const ModuleState*>> grouped;
    for (const ModuleState* state : visible) {
        if (!state) continue;
        if (m_favFilter && !state->favorite) continue;
        if (m_activeFilter && !state->enabled) continue;
        const Category cat = state->def.category;
        if (grouped.find(cat) == grouped.end()) order.push_back(cat);
        grouped[cat].push_back(state);
    }

    // Search results keep relevance order for the category list itself.
    if (!searching) {
        std::sort(order.begin(), order.end(), [](Category a, Category b) {
            return static_cast<int>(a) < static_cast<int>(b);
        });
    }

    const int cols = std::max(1, m_maxCols);
    std::vector<Category> current;
    for (Category cat : order) {
        current.push_back(cat);
        if (static_cast<int>(current.size()) >= cols) {
            m_workspaces.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) m_workspaces.push_back(current);
    m_workspaceCount = std::max(1, static_cast<int>(m_workspaces.size()));
    if (m_workspace >= m_workspaceCount) m_workspace = m_workspaceCount - 1;
    if (m_workspace < 0) m_workspace = 0;
}

void PulseOverlay::addLabel(CCNode* parent, const std::string& text, float x, float y, float scale,
                            ccColor3B color, float anchorX, float anchorY) {
    auto* label = CCLabelBMFont::create(text.c_str(), "chatFont.fnt");
    if (!label) return;
    label->setScale(scale);
    label->setColor(color);
    label->setAnchorPoint({anchorX, anchorY});
    label->setPosition({x, y});
    parent->addChild(label, 5);
}

void PulseOverlay::addRect(CCNode* parent, float x, float y, float w, float h, ccColor4B color) {
    auto* rect = CCLayerColor::create(color, w, h);
    if (!rect) return;
    rect->setAnchorPoint({0.f, 0.f});
    rect->setPosition({x, y});
    parent->addChild(rect, 1);
}

void PulseOverlay::addChromeButton(CCNode* parent, int action, int aux, float x, float y, float w, float h,
                                   const std::string& text, ccColor4B bg, ccColor3B fg, float scale) {
    if (!parent) return;
    addRect(parent, x, y, w, h, bg);
    addLabel(parent, text, x + w * 0.5f, y + h * 0.5f + 0.5f, scale, fg, 0.5f, 0.5f);
    ButtonHit hit;
    hit.action = action;
    hit.aux = aux;
    hit.x = x;
    hit.y = y;
    hit.w = w;
    hit.h = h;
    m_buttons.push_back(hit);
}

// ---------------------------------------------------------------------------
// Chrome (dock bar, footer)

void PulseOverlay::rebuildChrome() {
    if (!m_chromeRoot || !m_barRoot) return;
    m_chromeRoot->removeAllChildren();
    if (m_barContent) m_barContent->removeAllChildren();

    m_buttons.clear();
    m_chromeDirty = false;

    // ---- panel background ----
    m_dim->setPosition({0.f, 0.f});
    m_dim->setContentSize({m_winW, m_winH});
    setLayer(m_dim, m_pal.dim, static_cast<GLubyte>(m_pal.dimOpacity));

    const float border = 1.f;
    m_panelBorder->setPosition({m_panelX - border, m_panelY - border});
    m_panelBorder->setContentSize({m_panelW + border * 2.f, m_panelH + border * 2.f});
    setLayer(m_panelBorder, m_pal.border, 255);
    m_panelBg->setPosition({m_panelX, m_panelY});
    m_panelBg->setContentSize({m_panelW, m_panelH});
    setLayer(m_panelBg, m_pal.panel, static_cast<GLubyte>(m_pal.panelOpacity));
    m_panelLine->setPosition({m_panelX, m_panelY + m_panelH - 1.f});
    m_panelLine->setContentSize({m_panelW, 1.f});
    setLayer(m_panelLine, m_pal.accent, 255);

    m_footerBg->setPosition({m_panelX + 1.f, m_panelY + 1.f});
    m_footerBg->setContentSize({m_panelW - 2.f, 17.f});
    setLayer(m_footerBg, m_pal.panelAlt, 255);

    // ---- dock bar ----
    m_barBg->setVisible(m_panelOpen);
    m_barBg->setPosition({m_barX, m_barY});
    m_barBg->setContentSize({m_barW, m_barH});
    setLayer(m_barBg, m_pal.panel, static_cast<GLubyte>(m_pal.panelOpacity));
    m_barLine->setVisible(m_panelOpen);
    m_barLine->setPosition({m_barX, m_barY});
    m_barLine->setContentSize({m_barW, 1.f});
    setLayer(m_barLine, m_pal.border, 255);

    const float btnH = 16.f;
    const float btnY = m_barY + (m_barH - btnH) * 0.5f;

    // Brand pill (always visible, toggles the panel)
    const float brandW = 50.f;
    addRect(m_barContent, m_barX, m_barY + 2.f, brandW, 18.f, rgba(m_pal.header, 255));
    addLabel(m_barContent, "PULSE", m_barX + brandW * 0.5f, m_barY + 11.5f, 0.36f, {255, 255, 255}, 0.5f, 0.5f);
    {
        ButtonHit hit;
        hit.action = ActBrand;
        hit.x = m_barX;
        hit.y = m_barY;
        hit.w = brandW;
        hit.h = m_barH;
        m_buttons.push_back(hit);
    }

    if (!m_panelOpen) return;

    float cursor = m_barX + brandW + 4.f;
    const float searchW = std::clamp(m_barW * 0.30f, 96.f, 190.f);
    m_searchBg->setPosition({cursor, btnY});
    m_searchBg->setContentSize({searchW, btnH});
    setLayer(m_searchBg, m_pal.track, 255);
    if (m_searchInput) {
        m_searchInput->setPosition({cursor + searchW * 0.5f, btnY + btnH * 0.5f});
        m_searchInput->setContentSize({searchW - 8.f, btnH});
    }
    {
        ButtonHit hit;
        hit.action = ActSearchClear;
        hit.x = cursor;
        hit.y = btnY;
        hit.w = searchW;
        hit.h = btnH;
        m_buttons.push_back(hit);
    }
    cursor += searchW + 4.f;

    auto barBtn = [&](int action, int aux, const std::string& text, float w, bool active) {
        addChromeButton(m_barContent, action, aux, cursor, btnY, w, btnH, text,
                        active ? rgba(m_pal.accent, 255) : rgba(m_pal.rowHover, 255),
                        active ? ccColor3B{20, 18, 28} : m_pal.textPrimary, 0.30f);
        cursor += w + 2.f;
    };
    barBtn(ActFavFilter, 0, "Fav", 26.f, m_favFilter);
    barBtn(ActActiveFilter, 0, "On", 22.f, m_activeFilter);
    barBtn(ActTheme, 0, truncate(m_client->themeName(), 9), 62.f, false);

    // Right aligned workspace controls + close
    float right = m_barX + m_barW - 2.f;
    auto rightBtn = [&](int action, int aux, const std::string& text, float w) {
        right -= w;
        addChromeButton(m_barContent, action, aux, right, btnY, w, btnH, text, rgba(m_pal.rowHover, 255), m_pal.textPrimary, 0.30f);
        right -= 2.f;
    };
    rightBtn(ActClose, 0, "X", 16.f);
    rightBtn(ActWsNext, 0, ">", 14.f);
    const std::string wsText = "WS " + std::to_string(m_workspace + 1) + "/" + std::to_string(m_workspaceCount);
    addLabel(m_barContent, wsText, right - 14.f, btnY + btnH * 0.5f + 0.5f, 0.30f, m_pal.textSecondary, 0.5f, 0.5f);
    right -= 28.f;
    rightBtn(ActWsPrev, 0, "<", 14.f);

    // ---- footer ----
    std::string footer;
    if (!m_selectedModule.empty()) {
        if (const ModuleState* state = m_client->modules().find(m_selectedModule)) {
            footer = state->def.name + " - " + state->def.description;
        }
    }
    if (footer.empty()) {
        // Tell the player what this workspace holds and that more pages exist
        // so hidden columns never read as missing modules.
        footer = "WS " + std::to_string(m_workspace + 1) + "/" + std::to_string(m_workspaceCount);
        const int totalModules = static_cast<int>(m_client->modules().all().size());
        footer += "  (" + std::to_string(totalModules) + " modules, " + std::to_string(m_workspaceCount) +
                  " workspaces): ";
        if (m_workspace >= 0 && m_workspace < static_cast<int>(m_workspaces.size())) {
            bool first = true;
            for (Category cat : m_workspaces[static_cast<std::size_t>(m_workspace)]) {
                if (!first) footer += ", ";
                first = false;
                footer += categoryName(cat);
            }
        }
    }
    if (footer.empty()) footer = "Ready";
    addLabel(m_chromeRoot, truncate(footer, 92), m_panelX + 8.f, m_panelY + 9.5f, 0.29f, m_pal.textSecondary, 0.f, 0.5f);

    const float resetW = 58.f;
    addChromeButton(m_chromeRoot, ActResetLayout, 0, m_panelX + m_panelW - resetW - 4.f, m_panelY + 3.f, resetW,
                    13.f, "Reset Layout", rgba(m_pal.rowHover, 255), m_pal.textPrimary, 0.27f);
}

// ---------------------------------------------------------------------------
// Columns

void PulseOverlay::rebuildColumns() {
    if (!m_columnsRoot) return;
    m_columnsRoot->removeAllChildren();
    m_columns.clear();
    m_rows.clear();
    m_colNodes.clear();
    m_contentDirty = false;

    if (m_workspace < 0 || m_workspace >= static_cast<int>(m_workspaces.size())) {
        if (m_workspaces.empty()) {
            addLabel(m_columnsRoot, "No modules match the current filter.", m_panelX + m_panelW * 0.5f,
                     m_panelY + m_panelH * 0.5f, 0.36f, m_pal.textSecondary, 0.5f, 0.5f);
        }
        return;
    }

    auto& modules = m_client->modules();
    std::vector<std::string> searchHits;
    if (!m_searchQuery.empty()) searchHits = modules.search(m_searchQuery, 256);
    const float x0 = m_panelX + 5.f;
    const float top = m_panelY + m_panelH - 6.f;
    const float colH = m_panelH - 12.f;
    const int rowCap = std::max(1, static_cast<int>(m_rowsPerCol));

    int slot = 0;
    for (Category cat : m_workspaces[m_workspace]) {
        const float x = x0 + static_cast<float>(slot) * (m_colW + m_colGap);
        ++slot;

        auto* colNode = CCNode::create();
        colNode->setAnchorPoint({0.f, 0.f});
        colNode->setPosition({x, 0.f});
        m_columnsRoot->addChild(colNode, 1);
        m_colNodes.push_back(colNode);

        std::vector<const ModuleState*> list;
        for (const ModuleState* state : modules.byCategory(cat)) {
            if (!state) continue;
            if (m_favFilter && !state->favorite) continue;
            if (m_activeFilter && !state->enabled) continue;
            if (!m_searchQuery.empty()) {
                // Restrict to the current search hit list.
                if (std::find(searchHits.begin(), searchHits.end(), state->def.id) == searchHits.end()) continue;
            }
            list.push_back(state);
        }

        const int total = static_cast<int>(list.size());
        const bool collapsed = m_collapsed[cat];
        const int pageCount = std::max(1, (total + rowCap - 1) / rowCap);
        int& pageRef = m_catPage[cat];
        pageRef = std::clamp(pageRef, 0, pageCount - 1);

        // Header strip. colNode is positioned at x, so children are laid out
        // in column-local coordinates starting at 0.
        const float headerY = top - m_pal.headerH;
        addRect(colNode, 0.f, headerY, m_colW, m_pal.headerH, rgba(m_pal.rowHover, 255));
        addRect(colNode, 0.f, headerY, 2.f, m_pal.headerH, rgba(m_pal.header, 255));
        addLabel(colNode, truncate(std::string(categoryName(cat)), 15), 5.f, headerY + m_pal.headerH * 0.5f + 0.5f,
                 0.30f, m_pal.textPrimary, 0.f, 0.5f);

        ColumnHit ch;
        ch.key = static_cast<int>(cat);
        ch.category = cat;
        ch.title = std::string(categoryName(cat));
        ch.x = x;
        ch.y = m_panelY + 6.f;
        ch.w = m_colW;
        ch.h = colH;
        ch.headerY = headerY;
        ch.page = pageRef;
        ch.pageCount = pageCount;
        ch.totalRows = total;
        ch.collapsed = collapsed;
        ch.nextSize = 11.f;
        if (pageCount > 1) {
            ch.hasNext = pageRef < pageCount - 1;
            ch.nextX = x + m_colW - 12.f;
            ch.nextY = headerY + 1.f;
            if (pageRef < pageCount - 1) {
                addLabel(colNode, ">", m_colW - 7.f, headerY + m_pal.headerH * 0.5f + 0.5f, 0.30f, m_pal.accent, 0.5f, 0.5f);
            }
            ch.hasPrev = pageRef > 0;
            ch.prevX = x + m_colW - 24.f;
            ch.prevY = headerY + 1.f;
            if (pageRef > 0) {
                addLabel(colNode, "<", m_colW - 19.f, headerY + m_pal.headerH * 0.5f + 0.5f, 0.30f, m_pal.accent, 0.5f, 0.5f);
            }
            addLabel(colNode, std::to_string(pageRef + 1) + "/" + std::to_string(pageCount), m_colW - 28.f,
                     headerY + m_pal.headerH * 0.5f + 0.5f, 0.25f, m_pal.textMuted, 1.f, 0.5f);
        } else {
            addLabel(colNode, std::to_string(total), m_colW - 4.f, headerY + m_pal.headerH * 0.5f + 0.5f,
                     0.25f, m_pal.textMuted, 1.f, 0.5f);
        }
        m_columns.push_back(ch);

        if (collapsed) continue;

        const int first = pageRef * rowCap;
        const int last = std::min(total, first + rowCap);
        float y = headerY - 1.f;
        for (int i = first; i < last; ++i) {
            const ModuleState* state = list[static_cast<std::size_t>(i)];
            const ModuleDef& def = state->def;
            const float rowY = y - m_pal.rowH;
            const bool enabled = state->enabled;
            ccColor4B rowBg;
            if (enabled) rowBg = rgba(m_pal.rowEnabled, 255);
            else rowBg = rgba((i & 1) ? m_pal.panelAlt : m_pal.panel, static_cast<GLubyte>(m_pal.panelOpacity));
            addRect(colNode, 0.f, rowY, m_colW, m_pal.rowH - 1.f, rowBg);
            addRect(colNode, 0.f, rowY, 1.5f, m_pal.rowH - 1.f, rgba(classColor(def.classification), 220));

            // Checkbox
            const float cbS = 7.f;
            const float cbX = 5.f;
            const float cbY = rowY + (m_pal.rowH - 1.f - cbS) * 0.5f;
            addRect(colNode, cbX, cbY, cbS, cbS, rgba(enabled ? m_pal.accent : m_pal.track, 255));
            if (enabled) {
                addRect(colNode, cbX + 2.f, cbY + 2.f, cbS - 4.f, cbS - 4.f, rgba(m_pal.panel, 255));
            }

            // Label / value
            const bool hasSettings = !def.settings.empty();
            const float textX = cbX + cbS + 4.f;
            ccColor3B textColor = enabled ? m_pal.textPrimary : m_pal.textSecondary;
            if (state->favorite) textColor = m_pal.warning;
            const float textW = m_colW - textX - (hasSettings ? 10.f : 4.f);
            const std::size_t maxChars = static_cast<std::size_t>(std::max(6.f, textW / 5.0f));
            addLabel(colNode, truncate(def.name, maxChars), textX, rowY + (m_pal.rowH - 1.f) * 0.5f + 0.5f,
                     0.30f, textColor, 0.f, 0.5f);

            RowHit rh;
            rh.id = def.id;
            rh.x = x;
            rh.y = rowY;
            rh.w = m_colW;
            rh.h = m_pal.rowH - 1.f;
            rh.hasSettings = hasSettings;
            rh.arrowX = x + m_colW - 11.f;
            m_rows.push_back(rh);

            if (hasSettings) {
                addLabel(colNode, ">", m_colW - 6.f, rowY + (m_pal.rowH - 1.f) * 0.5f + 0.5f,
                         0.28f, m_pal.textMuted, 1.f, 0.5f);
            }
            y = rowY - 1.f;
        }
    }

    if (m_popoverOpen) rebuildPopover();
}

// ---------------------------------------------------------------------------
// Popover

std::string PulseOverlay::settingDisplay(const SettingDef& def, const SettingValue& value) const {
    return formatValue(def, value);
}

void PulseOverlay::openPopover(const std::string& id, float anchorX, float rowY) {
    m_popoverOpen = true;
    m_popoverModule = id;
    m_popSettingPage = 0;
    m_popAnchorX = anchorX;
    m_popAnchorY = rowY;
    m_selectedModule = id;
    rebuildPopover();
    m_chromeDirty = true;
}

void PulseOverlay::closePopover() {
    if (!m_popoverOpen) return;
    m_popoverOpen = false;
    m_popoverModule.clear();
    m_popSlots.clear();
    if (m_popoverRoot) m_popoverRoot->removeAllChildren();
}

void PulseOverlay::rebuildPopover() {
    if (!m_popoverRoot) return;
    m_popoverRoot->removeAllChildren();
    m_popSlots.clear();
    if (!m_popoverOpen) return;
    const ModuleState* state = m_client->modules().find(m_popoverModule);
    if (!state) {
        closePopover();
        return;
    }
    const ModuleDef& def = state->def;

    const int perPage = 7;
    const int totalSettings = static_cast<int>(def.settings.size());
    const int pageCount = std::max(1, (totalSettings + perPage - 1) / perPage);
    m_popSettingPage = std::clamp(m_popSettingPage, 0, pageCount - 1);
    const int first = m_popSettingPage * perPage;
    const int last = std::min(totalSettings, first + perPage);
    const int shown = std::max(1, last - first);

    const float titleH = 17.f;
    const float rowH = 15.f;
    const float footerH = totalSettings > perPage ? 15.f : 15.f;
    const float w = 196.f;
    const float h = 4.f + titleH + static_cast<float>(shown) * rowH + footerH + 4.f;

    // Position beside the anchor row, clamped to the panel/window.
    float x = m_popAnchorX;
    if (x + w > m_winW - 4.f) x = m_popAnchorX - w - m_colW;
    x = std::clamp(x, 4.f, std::max(4.f, m_winW - w - 4.f));
    float y = m_popAnchorY - h + rowH;
    y = std::clamp(y, 4.f, std::max(4.f, m_winH - h - 4.f));
    m_popX = x;
    m_popY = y;
    m_popW = w;
    m_popH = h;

    // Frame
    addRect(m_popoverRoot, x - 1.f, y - 1.f, w + 2.f, h + 2.f, rgba(m_pal.accent, 255));
    addRect(m_popoverRoot, x, y, w, h, rgba(m_pal.panel, 255));
    addRect(m_popoverRoot, x, y + h - titleH, w, titleH, rgba(m_pal.header, 255));
    addLabel(m_popoverRoot, truncate(def.name, 26), x + 6.f, y + h - titleH * 0.5f + 0.5f, 0.33f, {255, 255, 255}, 0.f, 0.5f);

    auto slot = [&](int action, int index, float sx, float sy, float sw, float sh, const std::string& text,
                    ccColor4B bg, ccColor3B fg, float scale) {
        addRect(m_popoverRoot, sx, sy, sw, sh, bg);
        if (!text.empty()) addLabel(m_popoverRoot, text, sx + sw * 0.5f, sy + sh * 0.5f + 0.5f, scale, fg, 0.5f, 0.5f);
        PopSlot s;
        s.action = action;
        s.settingIndex = index;
        s.x = sx;
        s.y = sy;
        s.w = sw;
        s.h = sh;
        m_popSlots.push_back(s);
    };

    // Title buttons: favorite + close
    slot(ActPopFavorite, -1, x + w - 42.f, y + h - titleH + 2.f, 24.f, titleH - 4.f,
         state->favorite ? "FAV" : "+FAV", state->favorite ? rgba(m_pal.warning, 255) : rgba({0, 0, 0}, 90),
         state->favorite ? ccColor3B{20, 20, 24} : ccColor3B{255, 255, 255}, 0.25f);
    slot(ActPopClose, -1, x + w - 16.f, y + h - titleH + 2.f, 13.f, titleH - 4.f, "X", rgba({0, 0, 0}, 90),
         {255, 255, 255}, 0.28f);

    // Settings rows
    float ry = y + h - titleH - rowH - 2.f;
    for (int i = first; i < last; ++i) {
        const SettingDef& sd = def.settings[static_cast<std::size_t>(i)];
        const SettingValue value = m_client->modules().getSetting(def.id, sd.key);
        addLabel(m_popoverRoot, truncate(sd.label.empty() ? sd.key : sd.label, 22), x + 6.f, ry + rowH * 0.5f + 0.5f,
                 0.28f, m_pal.textPrimary, 0.f, 0.5f);
        if (sd.type == SettingType::Bool) {
            const bool on = value.asBool();
            slot(ActPopToggle, i, x + w - 34.f, ry + 1.f, 28.f, rowH - 2.f, on ? "ON" : "OFF",
                 on ? rgba(m_pal.accent, 255) : rgba(m_pal.track, 255),
                 on ? ccColor3B{20, 18, 28} : m_pal.textSecondary, 0.26f);
        } else {
            const float btnW = 12.f;
            const float incX = x + w - btnW - 4.f;
            const float decX = incX - 56.f - btnW;
            const std::string valText = truncate(settingDisplay(sd, value), 11);
            addLabel(m_popoverRoot, valText, decX + btnW + 28.f, ry + rowH * 0.5f + 0.5f, 0.27f, m_pal.textSecondary, 0.5f, 0.5f);
            slot(ActPopSettingDec, i, decX, ry + 1.f, btnW, rowH - 2.f, "<", rgba(m_pal.track, 255), m_pal.textPrimary, 0.26f);
            slot(ActPopSettingInc, i, incX, ry + 1.f, btnW, rowH - 2.f, ">", rgba(m_pal.track, 255), m_pal.textPrimary, 0.26f);
        }
        ry -= rowH;
    }
    if (totalSettings == 0) {
        addLabel(m_popoverRoot, "No adjustable settings", x + w * 0.5f, ry + rowH * 0.5f, 0.27f, m_pal.textMuted, 0.5f, 0.5f);
    }

    // Footer: reset defaults (+ paging)
    const float fy = y + 3.f;
    slot(ActPopReset, -1, x + 5.f, fy, 44.f, 12.f, "Defaults", rgba(m_pal.rowHover, 255), m_pal.textSecondary, 0.25f);
    if (pageCount > 1) {
        slot(ActPopPagePrev, -1, x + w - 74.f, fy, 13.f, 12.f, "<", rgba(m_pal.rowHover, 255), m_pal.textPrimary, 0.25f);
        addLabel(m_popoverRoot, std::to_string(m_popSettingPage + 1) + "/" + std::to_string(pageCount),
                 x + w - 48.f, fy + 6.5f, 0.24f, m_pal.textSecondary, 0.5f, 0.5f);
        slot(ActPopPageNext, -1, x + w - 24.f, fy, 13.f, 12.f, ">", rgba(m_pal.rowHover, 255), m_pal.textPrimary, 0.25f);
    }
    m_popoverDirty = false;
}

// ---------------------------------------------------------------------------
// Actions

void PulseOverlay::toggleModule(const std::string& id) {
    m_client->modules().toggle(id);
    m_client->modules().touchRecent(id);
    if (const ModuleState* state = m_client->modules().find(id)) {
        m_client->setStatus(std::string(state->def.name) + (state->enabled ? " enabled" : " disabled"));
    }
    m_contentDirty = true;
    m_chromeDirty = true;
    if (m_popoverOpen && m_popoverModule == id) m_popoverDirty = true;
}

void PulseOverlay::selectModule(const std::string& id) {
    if (m_selectedModule == id) return;
    m_selectedModule = id;
    m_chromeDirty = true;
}

void PulseOverlay::adjustSetting(const std::string& id, int settingIndex, int direction) {
    const ModuleState* state = m_client->modules().find(id);
    if (!state) return;
    if (settingIndex < 0 || settingIndex >= static_cast<int>(state->def.settings.size())) return;
    const SettingDef& def = state->def.settings[static_cast<std::size_t>(settingIndex)];
    const SettingValue current = m_client->modules().getSetting(id, def.key);

    SettingValue next = current;
    switch (def.type) {
        case SettingType::Bool:
            next = SettingValue(!current.asBool());
            break;
        case SettingType::Int: {
            int step = static_cast<int>(std::max(1.0, def.step != 0.0 ? def.step : 1.0));
            int v = current.asInt() + direction * step;
            v = std::clamp(v, static_cast<int>(def.minValue), static_cast<int>(def.maxValue));
            next = SettingValue(v);
            break;
        }
        case SettingType::Float: {
            double step = def.step != 0.0 ? def.step : 0.05;
            double v = current.asDouble() + static_cast<double>(direction) * step;
            v = std::clamp(v, def.minValue, def.maxValue);
            next = SettingValue(v);
            break;
        }
        case SettingType::Choice: {
            if (def.choices.empty()) break;
            auto it = std::find(def.choices.begin(), def.choices.end(), current.asString());
            int idx = it == def.choices.end() ? 0 : static_cast<int>(it - def.choices.begin());
            const int count = static_cast<int>(def.choices.size());
            idx = ((idx + direction) % count + count) % count;
            next = SettingValue(def.choices[static_cast<std::size_t>(idx)]);
            break;
        }
        case SettingType::Keybind:
            break;
    }
    if (next == current) return;
    std::string error;
    if (!m_client->modules().setSetting(id, def.key, next, &error)) {
        m_client->setStatus("Setting rejected: " + error);
    }
    m_popoverDirty = true;
    m_contentDirty = true;
    if (m_popoverOpen) rebuildPopover();
}

void PulseOverlay::cycleTheme(int direction) {
    (void)direction;
    m_client->cycleTheme();
    applyTheme();
}

// ---------------------------------------------------------------------------
// Hit testing

bool PulseOverlay::hitRect(float x, float y, float w, float h, const CCPoint& p) const {
    return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h;
}

bool PulseOverlay::insidePanel(const CCPoint& p) const {
    return hitRect(m_panelX, m_panelY, m_panelW, m_panelH, p);
}

const char* PulseOverlay::classGlyph(Classification c) {
    switch (c) {
        case Classification::Yellow: return "Y";
        case Classification::Orange: return "O";
        case Classification::Purple: return "P";
        default: return "G";
    }
}

ccColor3B PulseOverlay::classColor(Classification c) {
    switch (c) {
        case Classification::Yellow: return {244, 184, 96};
        case Classification::Orange: return {246, 150, 72};
        case Classification::Purple: return {184, 140, 255};
        default: return {103, 217, 155};
    }
}

// ---------------------------------------------------------------------------
// Touch

void PulseOverlay::registerWithTouchDispatcher() {
    geode::log::info("PULSE overlay registerWithTouchDispatcher prio={}", static_cast<int>(cocos2d::kCCMenuHandlerPriority + 1));
    cocos2d::CCTouchDispatcher::get()->addTargetedDelegate(this, cocos2d::kCCMenuHandlerPriority + 1, true);
}

bool PulseOverlay::ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent*) {
    if (!touch) return false;
    const CCPoint p = this->convertTouchToNodeSpace(touch);
    m_touchStart = p;
    m_touchLast = p;
    m_dragMoved = false;
    m_dragColNode = -1;
    m_touchAction = PendingAction{};

    // Buttons (dock + footer) are live even while closing.
    for (auto it = m_buttons.rbegin(); it != m_buttons.rend(); ++it) {
        if (hitRect(it->x, it->y, it->w, it->h, p)) {
            m_touchMode = TouchMode::Button;
            m_touchAction.action = it->action;
            m_touchAction.id.clear();
            m_touchAction.index = it->aux;
            return true;
        }
    }
    if (!m_panelOpen) return false;

    // Popover gets top priority inside the panel.
    if (m_popoverOpen) {
        for (auto it = m_popSlots.rbegin(); it != m_popSlots.rend(); ++it) {
            if (hitRect(it->x, it->y, it->w, it->h, p)) {
                m_touchMode = TouchMode::Popover;
                m_touchAction.action = it->action;
                m_touchAction.index = it->settingIndex;
                m_touchAction.id = m_popoverModule;
                return true;
            }
        }
        if (hitRect(m_popX, m_popY, m_popW, m_popH, p)) {
            m_touchMode = TouchMode::Popover;
            m_touchAction.action = ActNone;
            return true;
        }
        // Tapping outside an open popover dismisses it before routing the tap.
        closePopover();
        m_chromeDirty = true;
    }

    // Row settings arrows first, then rows.
    for (auto it = m_rows.rbegin(); it != m_rows.rend(); ++it) {
        if (it->hasSettings && hitRect(it->arrowX, it->y, it->x + it->w - it->arrowX, it->h, p)) {
            m_touchMode = TouchMode::Arrow;
            m_touchAction.action = ActRowArrow;
            m_touchAction.id = it->id;
            return true;
        }
        if (hitRect(it->x, it->y, it->w, it->h, p)) {
            m_touchMode = TouchMode::Row;
            m_touchAction.action = 0;
            m_touchAction.id = it->id;
            return true;
        }
    }

    // Column headers (collapse + paging) and header drag.
    for (int i = static_cast<int>(m_columns.size()) - 1; i >= 0; --i) {
        const ColumnHit& ch = m_columns[static_cast<std::size_t>(i)];
        if (!hitRect(ch.x, ch.headerY, ch.w, m_pal.headerH, p)) continue;
        if (ch.hasNext && hitRect(ch.nextX, ch.nextY, ch.nextSize, m_pal.headerH, p)) {
            m_touchMode = TouchMode::Button;
            m_touchAction.action = ActColNext;
            m_touchAction.index = ch.key;
            return true;
        }
        if (ch.hasPrev && hitRect(ch.prevX, ch.prevY, ch.nextSize, m_pal.headerH, p)) {
            m_touchMode = TouchMode::Button;
            m_touchAction.action = ActColPrev;
            m_touchAction.index = ch.key;
            return true;
        }
        m_touchMode = TouchMode::ColumnHeader;
        m_touchAction.action = ActColCollapse;
        m_touchAction.index = ch.key;
        m_dragColNode = i;
        return true;
    }

    // Search field: let the CCTextInputNode handle it.
    if (m_searchInput && m_panelOpen && hitRect(m_barX + 54.f, m_barY, 200.f, m_barH, p)) {
        m_touchMode = TouchMode::SearchArea;
        return false;
    }

    if (insidePanel(p)) {
        m_touchMode = TouchMode::PanelBg;
        return true;
    }
    if (hitRect(m_barX, m_barY, m_barW, m_barH, p)) {
        m_touchMode = TouchMode::PanelBg;
        return true;
    }
    return false;
}

void PulseOverlay::ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent*) {
    if (!touch) return;
    const CCPoint p = this->convertTouchToNodeSpace(touch);
    if (m_touchMode == TouchMode::ColumnHeader && m_dragColNode >= 0) {
        const float dx = p.x - m_touchStart.x;
        if (std::fabs(dx) > 4.f) m_dragMoved = true;
        if (m_dragMoved && m_dragColNode >= 0 && m_dragColNode < static_cast<int>(m_colNodes.size())) {
            m_colDragOffsetX = dx;
            m_colNodes[static_cast<std::size_t>(m_dragColNode)]->setPositionX(m_panelX + 5.f +
                static_cast<float>(m_dragColNode) * (m_colW + m_colGap) + dx);
        }
    }
    m_touchLast = p;
}

void PulseOverlay::ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent*) {
    if (!touch) return;
    const CCPoint p = this->convertTouchToNodeSpace(touch);

    switch (m_touchMode) {
        case TouchMode::ColumnHeader: {
            if (m_dragMoved) {
                // Reorder the visible workspace: moving a column swaps it into
                // the slot the pointer ended over.
                const float targetX = (m_panelX + 5.f) + static_cast<float>(m_dragColNode) * (m_colW + m_colGap) + m_colDragOffsetX;
                int targetSlot = static_cast<int>(std::lround((targetX - (m_panelX + 5.f)) / (m_colW + m_colGap)));
                auto& ws = m_workspaces[m_workspace];
                targetSlot = std::clamp(targetSlot, 0, static_cast<int>(ws.size()) - 1);
                if (targetSlot != m_dragColNode) {
                    Category moved = ws[static_cast<std::size_t>(m_dragColNode)];
                    ws.erase(ws.begin() + m_dragColNode);
                    ws.insert(ws.begin() + targetSlot, moved);
                }
                m_contentDirty = true;
            } else if (m_touchAction.action == ActColCollapse) {
                const Category cat = static_cast<Category>(m_touchAction.index);
                m_collapsed[cat] = !m_collapsed[cat];
                m_contentDirty = true;
            }
            break;
        }
        case TouchMode::Row: {
            if (std::fabs(p.x - m_touchStart.x) < 10.f && std::fabs(p.y - m_touchStart.y) < 10.f) {
                selectModule(m_touchAction.id);
                toggleModule(m_touchAction.id);
            }
            break;
        }
        case TouchMode::Arrow:
            for (const RowHit& row : m_rows) {
                if (row.id == m_touchAction.id) {
                    openPopover(row.id, row.x + row.w + 2.f, row.y + row.h);
                    break;
                }
            }
            break;
        case TouchMode::Button: {
            const int action = m_touchAction.action;
            if (action == ActBrand) {
                m_client->togglePanel();
            } else if (action == ActClose) {
                m_client->setPanelOpen(false);
            } else if (action == ActTheme) {
                cycleTheme(1);
            } else if (action == ActWsPrev) {
                m_workspace = (m_workspace - 1 + m_workspaceCount) % std::max(1, m_workspaceCount);
                m_contentDirty = true;
                m_chromeDirty = true;
            } else if (action == ActWsNext) {
                m_workspace = (m_workspace + 1) % std::max(1, m_workspaceCount);
                m_contentDirty = true;
                m_chromeDirty = true;
            } else if (action == ActResetLayout) {
                m_collapsed.clear();
                m_catPage.clear();
                m_workspace = 0;
                m_searchQuery.clear();
                if (m_searchInput) m_searchInput->setString("");
                m_client->setStatus("Layout reset");
                m_layoutDirty = true;
                m_chromeDirty = true;
                m_contentDirty = true;
            } else if (action == ActFavFilter) {
                m_favFilter = !m_favFilter;
                m_workspace = 0;
                m_chromeDirty = true;
                m_contentDirty = true;
            } else if (action == ActActiveFilter) {
                m_activeFilter = !m_activeFilter;
                m_workspace = 0;
                m_chromeDirty = true;
                m_contentDirty = true;
            } else if (action == ActSearchClear) {
                // Clicking the search area not on text is handled by the input.
            } else if (action == ActColPrev || action == ActColNext) {
                const Category cat = static_cast<Category>(m_touchAction.index);
                const int page = m_catPage[cat];
                if (action == ActColNext) m_catPage[cat] = page + 1;
                else m_catPage[cat] = std::max(0, page - 1);
                m_contentDirty = true;
            }
            break;
        }
        case TouchMode::Popover: {
            const int action = m_touchAction.action;
            const std::string id = m_touchAction.id;
            if (action == ActPopClose) {
                closePopover();
                m_chromeDirty = true;
            } else if (action == ActPopFavorite) {
                m_client->modules().toggleFavorite(id);
                rebuildPopover();
                m_contentDirty = true;
            } else if (action == ActPopReset) {
                m_client->modules().resetSettings(id);
                m_client->setStatus("Defaults restored");
                rebuildPopover();
                m_contentDirty = true;
            } else if (action == ActPopToggle) {
                adjustSetting(id, m_touchAction.index, 1);
            } else if (action == ActPopSettingDec) {
                adjustSetting(id, m_touchAction.index, -1);
            } else if (action == ActPopSettingInc) {
                adjustSetting(id, m_touchAction.index, 1);
            } else if (action == ActPopPagePrev) {
                m_popSettingPage = std::max(0, m_popSettingPage - 1);
                rebuildPopover();
            } else if (action == ActPopPageNext) {
                m_popSettingPage += 1;
                rebuildPopover();
            }
            break;
        }
        case TouchMode::SearchArea:
            break;
        case TouchMode::PanelBg:
            // Clicking empty panel space closes an open popover only.
            if (m_popoverOpen) {
                closePopover();
                m_chromeDirty = true;
            }
            break;
        default:
            break;
    }

    m_touchMode = TouchMode::None;
}

void PulseOverlay::ccTouchCancelled(cocos2d::CCTouch*, cocos2d::CCEvent*) {
    if (m_dragColNode >= 0) m_contentDirty = true;
    m_touchMode = TouchMode::None;
    m_dragMoved = false;
    m_dragColNode = -1;
}

// ---------------------------------------------------------------------------
// Text input

void PulseOverlay::textChanged(CCTextInputNode* node) {
    if (!node) return;
    m_searchQuery = node->getString();
    if (m_searchQuery == "Search modules...") m_searchQuery.clear();
    m_workspace = 0;
    m_contentDirty = true;
    m_chromeDirty = true;
}

void PulseOverlay::textInputClosed(CCTextInputNode*) {}

void PulseOverlay::textInputReturn(CCTextInputNode* node) {
    if (node) node->onClickTrackNode(false);
}

// ---------------------------------------------------------------------------
// Frame update

void PulseOverlay::updateHud() {
    if (!m_hudRoot) return;
    const bool show = !m_panelOpen && m_client->modules().isEnabled("labels.hud");
    m_hudRoot->setVisible(show);
    if (!show) return;

    const SessionStats& st = m_client->stats();
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "FPS %.0f  %.1f%%  Att %d  CPS %.0f", st.fps, st.bestPercent, st.attempts, m_client->cps());
    m_hudLabel->setString(buffer);
    m_hudLabel->setScale(0.32f);
    m_hudLabel->setPosition({6.f, m_winH - 4.f});
    const cocos2d::CCSize size = m_hudLabel->getContentSize();
    m_hudBg->setPosition({3.f, m_winH});
    m_hudBg->setContentSize({size.width * 0.32f + 6.f, size.height * 0.32f + 4.f});
    m_hudLabel->setVisible(true);
    m_hudBg->setVisible(true);
}

void PulseOverlay::update(float dt) {
    if (!m_client) return;
    if (dt < 0.f) dt = 0.f;
    static bool loggedFirst = false;
    if (!loggedFirst) {
        loggedFirst = true;
        geode::log::info("PULSE overlay first update dt={:.3f}", dt);
    }

    auto* director = cocos2d::CCDirector::sharedDirector();
    if (director) {
        const cocos2d::CCSize win = director->getWinSize();
        if (win.width != m_lastWinW || win.height != m_lastWinH) {
            m_lastWinW = win.width;
            m_lastWinH = win.height;
            m_layoutDirty = true;
            m_chromeDirty = true;
            m_contentDirty = true;
        }
    }

    if (m_layoutDirty) {
        layoutForWindow();
        geode::log::info("PULSE overlay layout win={:.0f}x{:.0f} cols={} colW={:.0f} rows={:.0f}", m_winW, m_winH,
                  m_maxCols, m_colW, m_rowsPerCol);
        buildWorkspaces();
        geode::log::info("PULSE overlay workspaces={}", m_workspaceCount);
        m_layoutDirty = false;
        m_chromeDirty = true;
        m_contentDirty = true;
    }

    const float step = dt / 0.10f * std::max(0.05f, m_animSpeed);
    if (m_panelOpen) {
        if (m_anim < 1.f) m_anim = std::min(1.f, m_anim + step);
    } else if (m_closing) {
        m_anim -= dt / 0.08f * std::max(0.05f, m_animSpeed);
        if (m_anim <= 0.f) {
            m_anim = 0.f;
            m_closing = false;
            m_panelRoot->setVisible(false);
        }
    }

    if (m_panelRoot && m_panelRoot->isVisible()) {
        const float ease = 1.f - (1.f - m_anim) * (1.f - m_anim);
        m_panelRoot->setPositionY(-(1.f - ease) * 5.f);
        if (m_dim) {
            setLayer(m_dim, m_pal.dim, static_cast<GLubyte>(std::lround(m_pal.dimOpacity * ease)));
        }
    }

    if (m_panelOpen) {
        if (m_chromeDirty) {
            rebuildChrome();
            geode::log::info("PULSE overlay chrome rebuilt");
        }
        if (m_contentDirty) {
            rebuildColumns();
            geode::log::info("PULSE overlay columns rebuilt rows={} cols={}", m_rows.size(), m_columns.size());
        }
    }

    if (m_toastLabel) {
        const std::string& toast = m_client->toastText();
        if (m_client->toastRemaining() > 0.0 && !toast.empty() && !m_panelOpen) {
            m_toastLabel->setString(toast.c_str());
            m_toastLabel->setPosition({m_winW * 0.5f, m_winH - 46.f});
            m_toastLabel->setVisible(true);
        } else {
            m_toastLabel->setVisible(false);
        }
    }

    m_hudTimer += dt;
    if (m_hudTimer >= 0.2) {
        m_hudTimer = 0.0;
        updateHud();
    }
    static bool loggedFrames = false;
    if (!loggedFrames && m_hudTimer > 0.0) {
        loggedFrames = true;
        geode::log::info("PULSE overlay update path OK");
    }
}

} // namespace pulse
