#include "ui/PulseOverlay.hpp"

#include "app/PulseClient.hpp"

#include <Geode/loader/Mod.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace pulse {

namespace {

using cocos2d::CCLabelBMFont;
using cocos2d::CCLayerColor;
using ::CCMenuItemSpriteExtra;
using cocos2d::CCMenu;
using cocos2d::CCNode;
using cocos2d::CCPoint;
using cocos2d::CCSize;
using cocos2d::ccColor3B;

constexpr ccColor3B kSoft{224, 230, 244};
constexpr ccColor3B kDim{148, 156, 178};
constexpr ccColor3B kGold{255, 220, 110};
constexpr ccColor3B kGreen{120, 236, 150};
constexpr ccColor3B kOff{232, 122, 130};

ccColor3B accentOf(const PulseClient& client) {
    int r = 98, g = 138, b = 255;
    client.accentColor(r, g, b);
    return ccColor3B{static_cast<GLubyte>(r), static_cast<GLubyte>(g), static_cast<GLubyte>(b)};
}

ccColor3B classColor(Classification c) {
    switch (c) {
        case Classification::Yellow: return {246, 214, 90};
        case Classification::Orange: return {246, 150, 72};
        case Classification::Purple: return {190, 140, 255};
        default: return {120, 230, 150};
    }
}

std::string truncate(std::string text, std::size_t maxLen) {
    if (text.size() <= maxLen) return text;
    if (maxLen <= 3) return text.substr(0, maxLen);
    text.resize(maxLen - 3);
    text += "...";
    return text;
}

std::string formatClock(double seconds) {
    if (seconds < 0.0) seconds = 0.0;
    const int minutes = static_cast<int>(seconds) / 60;
    const double rest = seconds - minutes * 60.0;
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%02d:%05.2f", minutes, rest);
    return buffer;
}

std::string wrapText(const std::string& text, std::size_t maxChars) {
    if (maxChars < 8) maxChars = 8;
    std::string out;
    std::size_t lineLen = 0;
    std::string word;
    auto flushWord = [&]() {
        if (word.empty()) return;
        if (lineLen > 0 && lineLen + 1 + word.size() > maxChars) {
            out.push_back('\n');
            lineLen = 0;
        }
        if (lineLen > 0) {
            out.push_back(' ');
            ++lineLen;
        }
        out += word;
        lineLen += word.size();
        word.clear();
    };
    for (char ch : text) {
        if (ch == ' ' || ch == '\n') {
            flushWord();
            if (ch == '\n') {
                out.push_back('\n');
                lineLen = 0;
            }
        } else {
            word.push_back(ch);
        }
    }
    flushWord();
    return out;
}

bool readBool(const ModuleState* state, const char* key, bool fallback) {
    if (!state) return fallback;
    auto it = state->values.find(key);
    return it != state->values.end() ? it->second.asBool(fallback) : fallback;
}

int readInt(const ModuleState* state, const char* key, int fallback) {
    if (!state) return fallback;
    auto it = state->values.find(key);
    return it != state->values.end() ? it->second.asInt(fallback) : fallback;
}

double readDouble(const ModuleState* state, const char* key, double fallback) {
    if (!state) return fallback;
    auto it = state->values.find(key);
    if (it == state->values.end()) return fallback;
    return it->second.isString() ? fallback : it->second.asDouble(fallback);
}

std::string readString(const ModuleState* state, const char* key, const std::string& fallback) {
    if (!state) return fallback;
    auto it = state->values.find(key);
    if (it == state->values.end() || !it->second.isString()) return fallback;
    return it->second.asString();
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
        instance->retain(); // process-lifetime singleton; survives scene detach
    }
    return instance;
}

bool PulseOverlay::init() {
    if (!cocos2d::CCLayer::init()) return false;

    cocos2d::CCLayer::setTouchEnabled(true);
    cocos2d::CCLayer::setTouchMode(cocos2d::kCCTouchesOneByOne);
    this->setTouchPriority(cocos2d::kCCMenuHandlerPriority + 1);

    // HUD container
    m_hudRoot = CCNode::create();
    m_hudRoot->setAnchorPoint({0.f, 0.f});
    m_hudRoot->setContentSize({0.f, 0.f});
    addChild(m_hudRoot, 5);

    m_hudBg = CCLayerColor::create({10, 14, 26, 120}, 10.f, 10.f);
    m_hudBg->setAnchorPoint({0.f, 0.f});
    m_hudBg->ignoreAnchorPointForPosition(true);
    m_hudBg->setVisible(false);
    m_hudRoot->addChild(m_hudBg, 0);

    m_hudLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_hudLabel->setAnchorPoint({0.f, 1.f});
    m_hudLabel->setColor({255, 255, 255});
    m_hudLabel->setVisible(false);
    m_hudRoot->addChild(m_hudLabel, 1);

    m_toastLabel = CCLabelBMFont::create("", "chatFont.fnt");
    m_toastLabel->setScale(0.5f);
    m_toastLabel->setColor(kGold);
    m_toastLabel->setVisible(false);
    addChild(m_toastLabel, 6);

    // Panel
    m_panelRoot = CCNode::create();
    m_panelRoot->setAnchorPoint({0.f, 0.f});
    addChild(m_panelRoot, 20);

    m_dim = CCLayerColor::create({2, 4, 10, 168}, 10.f, 10.f);
    m_dim->setAnchorPoint({0.f, 0.f});
    m_dim->ignoreAnchorPointForPosition(true);
    m_panelRoot->addChild(m_dim, 0);

    m_panelBg = CCLayerColor::create({18, 22, 38, 246}, 10.f, 10.f);
    m_panelBg->setAnchorPoint({0.f, 0.f});
    m_panelBg->ignoreAnchorPointForPosition(true);
    m_panelRoot->addChild(m_panelBg, 1);

    m_chrome = CCNode::create();
    m_chrome->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_chrome, 2);

    m_content = CCNode::create();
    m_content->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_content, 3);

    m_panelRoot->setVisible(false);

    scheduleUpdate();
    return true;
}

void PulseOverlay::onAttachedToScene() {
    scheduleUpdate();
    if (m_panelOpen) {
        m_chromeDirty = true;
        m_contentDirty = true;
    }
}

void PulseOverlay::registerWithTouchDispatcher() {
    cocos2d::CCTouchDispatcher::get()->addTargetedDelegate(this, cocos2d::kCCMenuHandlerPriority + 1, true);
}

bool PulseOverlay::ccTouchBegan(cocos2d::CCTouch*, cocos2d::CCEvent*) {
    // Returning false lets gameplay/cocos menus behind receive the touch; the
    // panel's own menu items are registered at a higher priority than this layer.
    return false;
}

void PulseOverlay::ccTouchMoved(cocos2d::CCTouch*, cocos2d::CCEvent*) {}
void PulseOverlay::ccTouchEnded(cocos2d::CCTouch*, cocos2d::CCEvent*) {}
void PulseOverlay::ccTouchCancelled(cocos2d::CCTouch*, cocos2d::CCEvent*) {}

// ---------------------------------------------------------------------------
// Labels and buttons
// ---------------------------------------------------------------------------

CCLabelBMFont* PulseOverlay::makeLabel(const char* text, const char* font, float scale) {
    auto* label = CCLabelBMFont::create(text ? text : "", font);
    if (!label) label = CCLabelBMFont::create("", "chatFont.fnt");
    label->setScale(scale);
    return label;
}

CCMenuItemSpriteExtra* PulseOverlay::makeTextButton(CCMenu* menu, const std::string& text,
                                                    cocos2d::SEL_MenuHandler handler, int tag,
                                                    CCPoint position, float scale, ccColor3B color) {
    auto* label = CCLabelBMFont::create(text.c_str(), "chatFont.fnt");
    label->setScale(scale);
    label->setColor(color);
    auto* item = CCMenuItemSpriteExtra::create(label, this, handler);
    item->setTag(tag);
    item->setPosition(position);
    menu->addChild(item);
    return item;
}

CCMenuItemSpriteExtra* PulseOverlay::makeSmallButton(CCMenu* menu, const std::string& text,
                                                     cocos2d::SEL_MenuHandler handler, int tag,
                                                     CCPoint position, float scale, ccColor3B color) {
    return makeTextButton(menu, text, handler, tag, position, scale, color);
}

// ---------------------------------------------------------------------------
// Layout and panel state
// ---------------------------------------------------------------------------

void PulseOverlay::setPanelVisible(bool open) {
    if (m_panelOpen == open && m_panelRoot) {
        if (m_panelRoot->isVisible() == open) return;
    }
    m_panelOpen = open;
    if (!m_panelRoot) return;
    m_panelRoot->setVisible(open);

    if (open && m_client) {
        auto win = cocos2d::CCDirector::sharedDirector()->getWinSize();
        m_winWidth = win.width;
        m_winHeight = win.height;
        m_panelWidth = std::clamp(win.width - 16.f, 360.f, 620.f);
        m_panelHeight = std::clamp(win.height - 16.f, 250.f, 340.f);
        m_panelWidth = std::min(m_panelWidth, win.width - 4.f);
        m_panelHeight = std::min(m_panelHeight, win.height - 4.f);
        m_panelOrigin = CCPoint{(win.width - m_panelWidth) * 0.5f, (win.height - m_panelHeight) * 0.5f};

        m_panelRoot->setPosition(m_panelOrigin);
        m_dim->setContentSize({win.width, win.height});
        m_dim->setPosition({-m_panelOrigin.x, -m_panelOrigin.y});
        m_panelBg->setContentSize({m_panelWidth, m_panelHeight});
        m_panelBg->setPosition({0.f, 0.f});

        m_view = View::Modules;
        m_page = 0;
        m_searchQuery.clear();
        m_settingsModule.clear();

        // Categories that actually own at least one registered module.
        m_categories.clear();
        m_categories.push_back(-1);
        std::vector<int> seen;
        for (const auto& id : m_client->modules().order()) {
            const auto* state = m_client->modules().find(id);
            if (!state) continue;
            const int cat = static_cast<int>(state->def.category);
            if (std::find(m_categories.begin(), m_categories.end(), cat) == m_categories.end()) {
                m_categories.push_back(cat);
            }
        }
        std::sort(m_categories.begin() + 1, m_categories.end());
        (void)seen;
        m_categoryIndex = 0;
    } else if (!open) {
        if (m_searchInput) {
            // CCTextInputNode::closeActiveInput is declared inline-only in the
            // 2.2091 bindings (no exported symbol), so deactivate via the
            // virtual click handler instead.
            m_searchInput->onClickTrackNode(false);
            m_searchInput->setDelegate(nullptr);
            m_searchInput = nullptr;
        }
    }

    m_chromeDirty = true;
    m_contentDirty = true;
    m_hudTimer = 1.0;
}

void PulseOverlay::applyTheme() {
    if (!m_client) return;
    const ccColor3B accent = accentOf(*m_client);
    m_themeR = accent.r;
    m_themeG = accent.g;
    m_themeB = accent.b;
    if (m_statusLabel) m_statusLabel->setColor(accent);
    m_chromeDirty = true;
    m_contentDirty = true;
}

void PulseOverlay::markDirty() {
    m_chromeDirty = true;
    m_contentDirty = true;
    m_hudTimer = 1.0;
}

void PulseOverlay::update(float dt) {
    if (!m_client) return;

    auto* director = cocos2d::CCDirector::sharedDirector();
    if (director) {
        const CCSize win = director->getWinSize();
        if (win.width != m_winWidth || win.height != m_winHeight) {
            m_winWidth = win.width;
            m_winHeight = win.height;
            if (m_panelOpen && m_panelRoot) {
                // setPanelVisible(true) early-returns while the panel is already
                // visible, so cycle visibility to recompute layout for the new size.
                m_panelRoot->setVisible(false);
                setPanelVisible(true);
            }
        }
    }

    m_hudTimer += static_cast<double>(dt);
    if (m_hudTimer >= 0.1) {
        m_hudTimer = 0.0;
        updateHud();
    }

    if (m_toastLabel) {
        const bool show = m_client->toastRemaining() > 0.0 && !m_client->toastText().empty();
        if (show) {
            if (m_lastToast != m_client->toastText()) {
                m_lastToast = m_client->toastText();
                m_toastLabel->setString(truncate(m_lastToast, 74).c_str());
            }
            m_toastLabel->setVisible(true);
            const CCSize win = director ? director->getWinSize() : CCSize{480.f, 320.f};
            m_toastLabel->setPosition({win.width * 0.5f, 22.f});
        } else {
            m_toastLabel->setVisible(false);
            m_lastToast.clear();
        }
    }
    m_client->tickToast(dt);

    if (m_panelOpen) {
        if (m_contentDirty) rebuildContent();
        if (m_chromeDirty) buildChrome();
    }
}

// ---------------------------------------------------------------------------
// Chrome (header, category selector, search, footer)
// ---------------------------------------------------------------------------

void PulseOverlay::buildChrome() {
    if (!m_chrome || !m_client) return;
    m_chromeDirty = false;

    if (m_searchInput) {
        m_searchInput->onClickTrackNode(false);
        m_searchInput->setDelegate(nullptr);
        m_searchInput = nullptr;
    }
    m_chrome->removeAllChildren();
    m_categoryLabel = nullptr;
    m_pageLabel = nullptr;
    m_statusLabel = nullptr;

    const ccColor3B accent = accentOf(*m_client);
    const ccColor3B soft = kSoft;
    const ccColor3B dim = kDim;

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_chrome->addChild(menu, 0);

    auto* title = makeLabel("PULSE", "goldFont.fnt", 0.62f);
    title->setAnchorPoint({0.f, 0.5f});
    title->setPosition({12.f, m_panelHeight - 16.f});
    m_chrome->addChild(title, 1);

    auto* ver = makeLabel("v0.1.0", "chatFont.fnt", 0.32f);
    ver->setColor(dim);
    ver->setAnchorPoint({0.f, 0.5f});
    ver->setPosition({12.f + title->getContentSize().width * 0.62f + 6.f, m_panelHeight - 18.f});
    m_chrome->addChild(ver, 1);

    m_statusLabel = makeLabel(truncate(m_client->lastStatus(), 44).c_str(), "chatFont.fnt", 0.34f);
    m_statusLabel->setAnchorPoint({1.f, 0.5f});
    m_statusLabel->setColor(accent);
    m_statusLabel->setPosition({m_panelWidth - 12.f, m_panelHeight - 16.f});
    m_chrome->addChild(m_statusLabel, 1);

    const float rowTwoY = m_panelHeight - 38.f;

    if (m_view == View::Modules) {
        makeTextButton(menu, "<", menu_selector(PulseOverlay::onCategoryPrev), 0, {14.f, rowTwoY}, 0.46f, soft);

        const int cat = m_categories.empty() ? -1 : m_categories[m_categoryIndex];
        std::string catText = "Category: ";
        catText += (cat < 0) ? "All" : std::string(categoryName(static_cast<Category>(cat)));
        if (m_categoryIndex < 0 || m_categoryIndex >= static_cast<int>(m_categories.size())) m_categoryIndex = 0;
        m_categoryLabel = makeLabel(catText.c_str(), "chatFont.fnt", 0.4f);
        m_categoryLabel->setAnchorPoint({0.f, 0.5f});
        m_categoryLabel->setColor(soft);
        const float catWidth = m_categoryLabel->getContentSize().width * 0.4f;
        m_categoryLabel->setPosition({32.f, rowTwoY});
        m_chrome->addChild(m_categoryLabel, 1);

        makeTextButton(menu, ">", menu_selector(PulseOverlay::onCategoryNext), 0, {32.f + catWidth + 14.f, rowTwoY}, 0.46f, soft);

        const float searchW = std::min(160.f, m_panelWidth * 0.34f);
        const float searchX = m_panelWidth - 12.f - searchW;
        m_searchInput = CCTextInputNode::create(searchW, 22.f, "Search modules...", "chatFont.fnt");
        if (m_searchInput) {
            m_searchInput->setDelegate(this);
            m_searchInput->setMaxLabelLength(40);
            if (!m_searchQuery.empty()) m_searchInput->setString(m_searchQuery);
            m_searchInput->setPosition({searchX + searchW * 0.5f, rowTwoY});
            m_chrome->addChild(m_searchInput, 4);
        }
    } else {
        std::string crumb = m_view == View::Settings ? "Module settings" : "Session statistics";
        auto* crumbLabel = makeLabel(crumb.c_str(), "chatFont.fnt", 0.42f);
        crumbLabel->setAnchorPoint({0.f, 0.5f});
        crumbLabel->setColor(soft);
        crumbLabel->setPosition({16.f, rowTwoY});
        m_chrome->addChild(crumbLabel, 1);
    }

    // Footer
    const float footerY = 16.f;
    if (m_view == View::Modules) {
        makeTextButton(menu, "< Prev", menu_selector(PulseOverlay::onPagePrev), 0, {30.f, footerY}, 0.4f, soft);
        std::string pageText = std::to_string(m_page + 1) + "/" + std::to_string(std::max(1, m_pageCount));
        m_pageLabel = makeLabel(pageText.c_str(), "chatFont.fnt", 0.4f);
        m_pageLabel->setColor(soft);
        m_pageLabel->setPosition({84.f, footerY});
        m_chrome->addChild(m_pageLabel, 1);
        makeTextButton(menu, "Next >", menu_selector(PulseOverlay::onPageNext), 0, {142.f, footerY}, 0.4f, soft);
        makeTextButton(menu, "Stats", menu_selector(PulseOverlay::onStats), 0, {200.f, footerY}, 0.4f, accent);
    } else {
        makeTextButton(menu, "< Back", menu_selector(PulseOverlay::onSettingsBack), 0, {34.f, footerY}, 0.4f, accent);
        if (m_view == View::Settings && !m_settingsModule.empty()) {
            makeTextButton(menu, "Reset Defaults", menu_selector(PulseOverlay::onResetDefaults), 0, {118.f, footerY}, 0.38f, soft);
        }
    }

    // Right side: Close + Theme
    {
        auto* closeLabel = makeLabel("Close", "chatFont.fnt", 0.4f);
        const float closeW = closeLabel->getContentSize().width * 0.4f;
        makeTextButton(menu, "Close", menu_selector(PulseOverlay::onClose), 0, {m_panelWidth - 12.f - closeW * 0.5f, footerY}, 0.4f, kOff);

        std::string themeText = "Theme: " + m_client->themeName();
        auto* themeProbe = makeLabel(themeText.c_str(), "chatFont.fnt", 0.38f);
        const float themeW = themeProbe->getContentSize().width * 0.38f;
        makeTextButton(menu, themeText, menu_selector(PulseOverlay::onTheme), 0,
                       {m_panelWidth - 12.f - closeW - 10.f - themeW * 0.5f, footerY}, 0.38f, soft);
    }
}

// ---------------------------------------------------------------------------
// Content: module list
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildContent() {
    if (!m_content || !m_client) return;
    m_contentDirty = false;
    m_content->removeAllChildren();

    switch (m_view) {
        case View::Modules: rebuildModuleRows(); break;
        case View::Settings: rebuildSettings(); break;
        case View::Stats: rebuildStats(); break;
    }
}

void PulseOverlay::rebuildModuleRows() {
    auto& modules = m_client->modules();
    const int cat = m_categories.empty() ? -1 : m_categories[std::clamp(m_categoryIndex, 0, static_cast<int>(m_categories.size()) - 1)];

    std::vector<std::string> ids;
    if (!m_searchQuery.empty()) {
        ids = modules.search(m_searchQuery, 128);
    } else {
        ids = modules.order();
    }

    m_filtered.clear();
    for (const auto& id : ids) {
        const auto* state = modules.find(id);
        if (!state) continue;
        if (cat >= 0 && static_cast<int>(state->def.category) != cat) continue;
        m_filtered.push_back(id);
    }

    const int total = static_cast<int>(m_filtered.size());
    m_pageCount = std::max(1, (total + kRowsPerPage - 1) / kRowsPerPage);
    m_page = std::clamp(m_page, 0, m_pageCount - 1);

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 0);

    const float contentTop = m_panelHeight - 56.f;
    const float rowStep = 26.f;

    if (total == 0) {
        auto* empty = makeLabel("No modules match this filter.", "chatFont.fnt", 0.42f);
        empty->setColor(kDim);
        empty->setPosition({m_panelWidth * 0.5f, contentTop - 70.f});
        m_content->addChild(empty, 1);
        return;
    }

    const ccColor3B accent = accentOf(*m_client);
    const int first = m_page * kRowsPerPage;
    const int last = std::min(total, first + kRowsPerPage);

    for (int i = first; i < last; ++i) {
        const std::string& id = m_filtered[static_cast<std::size_t>(i)];
        const auto* state = modules.find(id);
        if (!state) continue;
        const int row = i - first;
        const float y = contentTop - 12.f - static_cast<float>(row) * rowStep;

        auto* name = makeLabel(truncate(state->def.name, 26).c_str(), "chatFont.fnt", 0.5f);
        name->setAnchorPoint({0.f, 0.5f});
        name->setColor(state->enabled ? ccColor3B{255, 255, 255} : ccColor3B{184, 190, 206});
        name->setPosition({14.f, y});
        m_content->addChild(name, 1);

        // Right-aligned classification badge.
        auto* badge = makeLabel(std::string(classificationName(state->def.classification)).c_str(), "chatFont.fnt", 0.3f);
        badge->setAnchorPoint({1.f, 0.5f});
        badge->setColor(classColor(state->def.classification));
        badge->setPosition({m_panelWidth - 112.f, y});
        m_content->addChild(badge, 1);

        if (!state->def.settings.empty()) {
            makeTextButton(menu, "CFG", menu_selector(PulseOverlay::onRowSettings), row, {m_panelWidth - 82.f, y}, 0.36f, accent);
        }

        makeTextButton(menu, state->enabled ? "ON" : "OFF", menu_selector(PulseOverlay::onRowToggle), row,
                       {m_panelWidth - 38.f, y}, 0.44f, state->enabled ? kGreen : kOff);
    }
}

// ---------------------------------------------------------------------------
// Content: settings editor
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildSettings() {
    auto& modules = m_client->modules();
    auto* state = modules.find(m_settingsModule);
    if (!state) {
        auto* missing = makeLabel("Module not found.", "chatFont.fnt", 0.42f);
        missing->setColor(kOff);
        missing->setPosition({m_panelWidth * 0.5f, m_panelHeight * 0.5f});
        m_content->addChild(missing, 1);
        return;
    }

    const ccColor3B accent = accentOf(*m_client);
    const float contentTop = m_panelHeight - 54.f;

    auto* title = makeLabel(state->def.name.c_str(), "chatFont.fnt", 0.55f);
    title->setAnchorPoint({0.f, 0.5f});
    title->setColor(accent);
    title->setPosition({14.f, contentTop - 8.f});
    m_content->addChild(title, 1);

    const std::size_t wrapWidth = static_cast<std::size_t>(std::max(28.f, (m_panelWidth - 28.f) / 7.2f));
    const std::string wrapped = wrapText(state->def.description, wrapWidth);
    auto* desc = makeLabel(wrapped.c_str(), "chatFont.fnt", 0.32f);
    desc->setAnchorPoint({0.f, 1.f});
    desc->setColor(kDim);
    desc->setPosition({14.f, contentTop - 20.f});
    m_content->addChild(desc, 1);

    const int descLines = 1 + static_cast<int>(std::count(wrapped.begin(), wrapped.end(), '\n'));
    float y = contentTop - 20.f - static_cast<float>(descLines) * 11.f - 14.f;

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 2);

    if (state->def.settings.empty()) {
        auto* none = makeLabel("No adjustable settings.", "chatFont.fnt", 0.4f);
        none->setColor(kDim);
        none->setAnchorPoint({0.f, 0.5f});
        none->setPosition({14.f, y});
        m_content->addChild(none, 1);
        return;
    }

    const float rowStep = 24.f;
    for (std::size_t i = 0; i < state->def.settings.size() && i < 6; ++i) {
        const SettingDef& def = state->def.settings[i];
        auto valueIt = state->values.find(def.key);
        const SettingValue value = valueIt != state->values.end() ? valueIt->second : def.defaultValue;

        auto* label = makeLabel(truncate(def.label.empty() ? def.key : def.label, 22).c_str(), "chatFont.fnt", 0.44f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setColor(kSoft);
        label->setPosition({16.f, y});
        m_content->addChild(label, 1);

        const int baseTag = static_cast<int>(i) * 2;
        if (def.type == SettingType::Bool) {
            const bool on = value.asBool(def.defaultValue.asBool(false));
            makeTextButton(menu, on ? "ON" : "OFF", menu_selector(PulseOverlay::onSettingAdjust), baseTag + 1,
                           {m_panelWidth - 34.f, y}, 0.44f, on ? kGreen : kOff);
        } else {
            std::string display;
            if (def.type == SettingType::Int) {
                display = std::to_string(value.asInt(def.defaultValue.asInt(0)));
            } else if (def.type == SettingType::Float) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.2f", value.isString() ? def.defaultValue.asDouble(0.0) : value.asDouble(0.0));
                display = buf;
            } else {
                display = value.isString() ? value.asString() : def.defaultValue.asString();
            }
            if (!def.unit.empty()) display += " " + def.unit;

            makeSmallButton(menu, "<", menu_selector(PulseOverlay::onSettingAdjust), baseTag,
                            {m_panelWidth - 132.f, y}, 0.46f, kSoft);
            auto* valueLabel = makeLabel(truncate(display, 14).c_str(), "chatFont.fnt", 0.4f);
            valueLabel->setColor(kGold);
            valueLabel->setPosition({m_panelWidth - 82.f, y - 1.f});
            m_content->addChild(valueLabel, 1);
            makeSmallButton(menu, ">", menu_selector(PulseOverlay::onSettingAdjust), baseTag + 1,
                            {m_panelWidth - 32.f, y}, 0.46f, kSoft);
        }

        y -= rowStep;
    }

    if (state->def.settings.size() > 6) {
        auto* more = makeLabel("More settings available in config.json.", "chatFont.fnt", 0.3f);
        more->setColor(kDim);
        more->setAnchorPoint({0.f, 0.5f});
        more->setPosition({16.f, std::max(28.f, y)});
        m_content->addChild(more, 1);
    }
}

// ---------------------------------------------------------------------------
// Content: statistics
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildStats() {
    const SessionStats& stats = m_client->stats();
    const SessionIntegrity& session = m_client->session();

    std::vector<std::string> lines;
    lines.push_back("Level: " + (m_client->levelName().empty() ? std::string("(none)") : m_client->levelName()));

    std::string state = "Idle";
    if (m_client->recording()) state = "Recording (" + std::to_string(stats.replayEvents) + " events)";
    else if (m_client->playbackActive()) state = "Playback";
    else if (m_client->attemptActive()) state = "Attempt in progress";
    lines.push_back("State: " + state);

    lines.push_back("Attempts: " + std::to_string(stats.attempts) + "   Deaths: " + std::to_string(stats.deaths));
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "Best: %.1f%%   Last: %.1f%%", stats.bestPercent, stats.lastPercent);
        lines.push_back(buf);
    }
    lines.push_back("Clean completions: " + std::to_string(stats.cleanCompletions) +
                    "   Assisted: " + std::to_string(stats.assistedCompletions));
    lines.push_back("Session time: " + formatClock(stats.sessionSeconds) +
                    "   Level time: " + formatClock(stats.levelSeconds));
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "FPS: %.1f   Frame: %.2f ms   CPS: %.1f",
                      static_cast<double>(stats.fps), static_cast<double>(stats.frameMs), static_cast<double>(m_client->cps()));
        lines.push_back(buf);
    }
    lines.push_back(std::string("Assist latch: ") +
                    (stats.assistLatched ? std::string(classificationName(session.activeAttempt().highest)) : std::string("CLEAN")) +
                    "   Session touched: " + (session.sessionTouchedByAssistance() ? "yes" : "no"));

    std::size_t stored = 0;
    {
        auto entries = m_client->library().list();
        stored = entries.size();
    }
    lines.push_back("Replays stored: " + std::to_string(stored));

    const float contentTop = m_panelHeight - 58.f;
    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 2);

    float y = contentTop - 8.f;
    for (const auto& line : lines) {
        if (y < 32.f) break;
        auto* label = makeLabel(truncate(line, 70).c_str(), "chatFont.fnt", 0.4f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setColor(kSoft);
        label->setPosition({16.f, y});
        m_content->addChild(label, 1);
        y -= 19.f;
    }

    const std::string replayState = m_client->modules().isEnabled("replay.playback") ? "Disable Playback" : "Arm Playback";
    makeTextButton(menu, replayState, menu_selector(PulseOverlay::onSettingAdjust), 0, {m_panelWidth - 86.f, 30.f}, 0.38f, kGold);
}

// ---------------------------------------------------------------------------
// HUD + toast
// ---------------------------------------------------------------------------

void PulseOverlay::updateHud() {
    if (!m_hudLabel || !m_client) return;
    auto& modules = m_client->modules();
    const ModuleState* hud = modules.find("labels.hud");
    if (!modules.isEnabled("labels.hud") || !hud) {
        m_hudLabel->setVisible(false);
        if (m_hudBg) m_hudBg->setVisible(false);
        return;
    }

    const bool showFps = readBool(hud, "show-fps", true);
    const bool showCps = readBool(hud, "show-cps", true);
    const bool showAttempts = readBool(hud, "show-attempts", true);
    const bool showTimer = readBool(hud, "show-timer", true);
    const bool showStatus = readBool(hud, "show-status", true);
    const bool showBackground = readBool(hud, "background", true);
    const float scale = static_cast<float>(std::clamp(readDouble(hud, "scale", 0.7), 0.5, 1.3));
    const std::string pos = readString(hud, "position", "Top Left");

    const SessionStats& stats = m_client->stats();
    std::string text;

    if (showFps) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "FPS: %.0f\n", static_cast<double>(stats.fps));
        text += buf;
    }
    if (modules.isEnabled("performance.stats-overlay")) {
        const auto* perf = modules.find("performance.stats-overlay");
        if (readBool(perf, "frame-time", true)) {
            char buf[48];
            std::snprintf(buf, sizeof(buf), "Frame: %.1f ms\n", static_cast<double>(stats.frameMs));
            text += buf;
        }
    }
    if (showCps) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), "CPS: %.0f\n", static_cast<double>(m_client->cps()));
        text += buf;
    }
    if (showAttempts) {
        text += "Attempt: " + std::to_string(stats.attempts) + "\n";
    }
    if (showTimer) {
        text += "Time: " + formatClock(m_client->attemptActive() ? stats.levelSeconds : 0.0) + "\n";
    }
    if (showStatus) {
        if (m_client->attemptActive() || stats.assistLatched) {
            const Classification highest = m_client->session().activeAttempt().highest;
            text += stats.assistLatched
                        ? std::string("Status: ASSISTED ") + std::string(classificationName(highest))
                        : std::string("Status: CLEAN");
        } else {
            text += "Status: READY";
        }
    }

    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    if (text.empty()) {
        m_hudLabel->setVisible(false);
        if (m_hudBg) m_hudBg->setVisible(false);
        return;
    }

    m_hudLabel->setString(text.c_str());
    m_hudLabel->setScale(scale);
    m_hudLabel->setVisible(true);

    const CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    const CCSize content = m_hudLabel->getContentSize();
    const float w = content.width * scale;
    const float h = content.height * scale;

    const bool right = pos == "Top Right" || pos == "Bottom Right";
    const bool top = pos == "Top Left" || pos == "Top Right";
    const ccColor3B accent = accentOf(*m_client);
    m_hudLabel->setColor(accent);

    CCPoint anchorPos;
    if (top) anchorPos = right ? CCPoint{win.width - 12.f, win.height - 10.f} : CCPoint{12.f, win.height - 10.f};
    else anchorPos = right ? CCPoint{win.width - 12.f, 12.f} : CCPoint{12.f, 12.f};

    m_hudLabel->setAnchorPoint({right ? 1.f : 0.f, top ? 1.f : 0.f});
    m_hudLabel->setAlignment(right ? cocos2d::kCCTextAlignmentRight : cocos2d::kCCTextAlignmentLeft);
    m_hudLabel->setPosition(anchorPos);

    if (m_hudBg) {
        m_hudBg->setVisible(showBackground);
        if (showBackground) {
            const float pad = 6.f;
            m_hudBg->setContentSize({w + pad * 2.f, h + pad * 2.f});
            const float bgX = right ? (anchorPos.x - w - pad) : (anchorPos.x - pad);
            const float bgY = top ? (anchorPos.y - h - pad) : (anchorPos.y - pad);
            m_hudBg->setPosition({bgX, bgY});
        }
    }
}

// ---------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------

void PulseOverlay::cycleCategory(int direction) {
    if (m_categories.empty()) return;
    const int count = static_cast<int>(m_categories.size());
    m_categoryIndex = ((m_categoryIndex + direction) % count + count) % count;
    m_page = 0;
    markDirty();
}

void PulseOverlay::cyclePage(int direction) {
    m_page = std::clamp(m_page + direction, 0, std::max(0, m_pageCount - 1));
    markDirty();
}

void PulseOverlay::openSettings(const std::string& moduleId) {
    m_settingsModule = moduleId;
    m_view = View::Settings;
    markDirty();
}

void PulseOverlay::closeSettings() {
    m_view = View::Modules;
    markDirty();
}

void PulseOverlay::onClose(cocos2d::CCObject*) {
    if (m_client) m_client->setPanelOpen(false);
}

void PulseOverlay::onCategoryPrev(cocos2d::CCObject*) { cycleCategory(-1); }
void PulseOverlay::onCategoryNext(cocos2d::CCObject*) { cycleCategory(1); }
void PulseOverlay::onPagePrev(cocos2d::CCObject*) { cyclePage(-1); }
void PulseOverlay::onPageNext(cocos2d::CCObject*) { cyclePage(1); }

void PulseOverlay::onRowToggle(cocos2d::CCObject* sender) {
    auto* item = static_cast<CCNode*>(sender);
    if (!item || !m_client) return;
    const int row = item->getTag();
    const int index = m_page * kRowsPerPage + row;
    if (index < 0 || index >= static_cast<int>(m_filtered.size())) return;
    m_client->modules().touchRecent(m_filtered[static_cast<std::size_t>(index)]);
    m_client->modules().toggle(m_filtered[static_cast<std::size_t>(index)]);
    markDirty();
}

void PulseOverlay::onRowSettings(cocos2d::CCObject* sender) {
    auto* item = static_cast<CCNode*>(sender);
    if (!item) return;
    const int row = item->getTag();
    const int index = m_page * kRowsPerPage + row;
    if (index < 0 || index >= static_cast<int>(m_filtered.size())) return;
    openSettings(m_filtered[static_cast<std::size_t>(index)]);
}

void PulseOverlay::onSettingsBack(cocos2d::CCObject*) {
    m_view = View::Modules;
    markDirty();
}

void PulseOverlay::onSettingAdjust(cocos2d::CCObject* sender) {
    auto* item = static_cast<CCNode*>(sender);
    if (!item || !m_client) return;
    const int tag = item->getTag();
    const bool statsAction = m_view == View::Stats;
    if (statsAction) {
        // Statistics view reuses this handler for the playback shortcut.
        auto* mod = m_client->modules().find("replay.playback");
        if (mod) {
            const bool enable = !m_client->modules().isEnabled("replay.playback");
            m_client->modules().setEnabled("replay.playback", enable);
        }
        markDirty();
        return;
    }

    auto* state = m_client->modules().find(m_settingsModule);
    if (!state) return;
    const std::size_t settingIndex = static_cast<std::size_t>(tag / 2);
    const int direction = (tag % 2 == 0) ? -1 : 1;
    if (settingIndex >= state->def.settings.size()) return;
    const SettingDef& def = state->def.settings[settingIndex];

    auto valueIt = state->values.find(def.key);
    const SettingValue current = valueIt != state->values.end() ? valueIt->second : def.defaultValue;

    SettingValue next = current;
    switch (def.type) {
        case SettingType::Bool: {
            const bool on = current.asBool(def.defaultValue.asBool(false));
            next = SettingValue(!on);
            break;
        }
        case SettingType::Int: {
            const double step = def.step > 0.0 ? def.step : 1.0;
            const int minV = static_cast<int>(def.minValue);
            const int maxV = static_cast<int>(def.maxValue);
            const int value = current.asInt(def.defaultValue.asInt(0)) + direction * static_cast<int>(std::lround(step));
            next = SettingValue(std::clamp(value, minV, maxV));
            break;
        }
        case SettingType::Float: {
            const double step = def.step > 0.0 ? def.step : 0.1;
            double value = current.asDouble(def.defaultValue.asDouble(0.0)) + static_cast<double>(direction) * step;
            value = std::clamp(value, def.minValue, def.maxValue);
            value = std::round(value * 1000.0) / 1000.0;
            next = SettingValue(value);
            break;
        }
        case SettingType::Choice: {
            if (def.choices.empty()) return;
            const std::string currentChoice = current.isString() ? current.asString() : def.defaultValue.asString();
            int index = 0;
            for (std::size_t i = 0; i < def.choices.size(); ++i) {
                if (def.choices[i] == currentChoice) { index = static_cast<int>(i); break; }
            }
            const int count = static_cast<int>(def.choices.size());
            index = ((index + direction) % count + count) % count;
            next = SettingValue(def.choices[static_cast<std::size_t>(index)]);
            break;
        }
        case SettingType::Keybind:
            return;
    }

    std::string error;
    if (!m_client->modules().setSetting(m_settingsModule, def.key, next, &error)) {
        if (!error.empty()) m_client->setStatus("Setting rejected: " + error);
    }
    markDirty();
}

void PulseOverlay::onTheme(cocos2d::CCObject*) {
    if (!m_client) return;
    m_client->cycleTheme();
    applyTheme();
}

void PulseOverlay::onStats(cocos2d::CCObject*) {
    m_view = View::Stats;
    markDirty();
}

void PulseOverlay::onResetDefaults(cocos2d::CCObject*) {
    if (!m_client) return;
    if (m_view == View::Settings && !m_settingsModule.empty()) {
        m_client->modules().resetSettings(m_settingsModule);
        markDirty();
    }
}

// ---------------------------------------------------------------------------
// Text input
// ---------------------------------------------------------------------------

void PulseOverlay::textChanged(CCTextInputNode* node) {
    if (!node) return;
    m_searchQuery = node->getString();
    m_page = 0;
    m_contentDirty = true;
}

void PulseOverlay::textInputClosed(CCTextInputNode*) {
    m_searchInput = nullptr;
}

void PulseOverlay::textInputReturn(CCTextInputNode*) {
    // Search applies live; Return just dismisses nothing and keeps the list.
}

} // namespace pulse
