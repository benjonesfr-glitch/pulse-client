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
using cocos2d::ccColor4B;

constexpr ccColor3B kSoft{224, 230, 244};
constexpr ccColor3B kDim{148, 156, 178};
constexpr ccColor3B kFaint{96, 104, 128};
constexpr ccColor3B kGold{255, 220, 110};
constexpr ccColor3B kGreen{120, 236, 150};
constexpr ccColor3B kOff{232, 122, 130};

ccColor3B accentOf(const PulseClient& client) {
    int r = 98, g = 138, b = 255;
    client.accentColor(r, g, b);
    return ccColor3B{static_cast<GLubyte>(r), static_cast<GLubyte>(g), static_cast<GLubyte>(b)};
}

ccColor4B rgba(ccColor3B color, GLubyte alpha) {
    return ccColor4B{color.r, color.g, color.b, alpha};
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

    // Panel root (dropdown anchored under the top dock)
    m_panelRoot = CCNode::create();
    m_panelRoot->setAnchorPoint({0.f, 0.f});
    addChild(m_panelRoot, 20);

    m_dim = CCLayerColor::create({2, 4, 10, 0}, 10.f, 10.f);
    m_dim->setVisible(false);
    m_panelRoot->addChild(m_dim, 0);

    m_panelBorder = CCLayerColor::create({98, 138, 255, 96}, 10.f, 10.f);
    m_panelBorder->setAnchorPoint({0.f, 0.f});
    m_panelBorder->setPosition({-1.f, -1.f});
    m_panelRoot->addChild(m_panelBorder, 1);

    m_panelBg = CCLayerColor::create({15, 19, 34, 255}, 10.f, 10.f);
    m_panelBg->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_panelBg, 2);

    m_panelLine = CCLayerColor::create({98, 138, 255, 255}, 10.f, 1.5f);
    m_panelLine->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_panelLine, 3);

    m_chrome = CCNode::create();
    m_chrome->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_chrome, 4);

    m_content = CCNode::create();
    m_content->setAnchorPoint({0.f, 0.f});
    m_panelRoot->addChild(m_content, 5);

    m_panelRoot->setVisible(false);

    // Persistent top dock (MegaHack-style launcher + category tabs)
    m_barRoot = CCNode::create();
    m_barRoot->setAnchorPoint({0.f, 0.f});
    addChild(m_barRoot, 25);

    scheduleUpdate();
    return true;
}

void PulseOverlay::onAttachedToScene() {
    scheduleUpdate();
    m_barDirty = true;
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
    // dock and panel menu items are registered at a higher priority than this layer.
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

CCMenuItemSpriteExtra* PulseOverlay::makePillButton(CCMenu* menu, const std::string& text,
                                                    cocos2d::SEL_MenuHandler handler, int tag,
                                                    CCPoint position, CCSize size,
                                                    ccColor4B background, ccColor3B color, float scale) {
    auto* node = CCNode::create();
    node->setContentSize(size);

    auto* bg = CCLayerColor::create(background, size.width, size.height);
    bg->setAnchorPoint({0.f, 0.f});
    bg->setPosition({0.f, 0.f});
    bg->ignoreAnchorPointForPosition(true);
    node->addChild(bg, 0);

    auto* label = CCLabelBMFont::create(text.c_str(), "chatFont.fnt");
    label->setScale(scale);
    label->setColor(color);
    label->setPosition({size.width * 0.5f, size.height * 0.5f});
    node->addChild(label, 1);

    auto* item = CCMenuItemSpriteExtra::create(node, this, handler);
    item->setTag(tag);
    item->setPosition(position);
    menu->addChild(item);
    return item;
}

// ---------------------------------------------------------------------------
// Categories + layout + panel state
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildCategories() {
    m_categories.clear();
    m_categories.push_back(-1);
    if (!m_client) return;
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
    m_categoryIndex = std::clamp(m_categoryIndex, 0, std::max(0, static_cast<int>(m_categories.size()) - 1));
}

void PulseOverlay::setPanelVisible(bool open) {
    m_panelOpen = open;
    if (!m_panelRoot) return;
    m_panelRoot->setVisible(open);

    const CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    m_winWidth = win.width;
    m_winHeight = win.height;

    if (open && m_client) {
        rebuildCategories();

        // Dock geometry shared with buildBar().
        m_barHeight = 30.f;
        m_barWidth = std::min(win.width - 16.f, 660.f);
        m_barOrigin = CCPoint{(win.width - m_barWidth) * 0.5f, win.height - m_barHeight - 5.f};

        m_panelWidth = std::clamp(win.width - 48.f, 420.f, 660.f);
        m_panelHeight = std::clamp(win.height * 0.62f, 320.f, 430.f);
        m_panelWidth = std::min(m_panelWidth, win.width - 8.f);
        m_panelHeight = std::min(m_panelHeight, win.height - m_barHeight - 12.f);
        float panelY = m_barOrigin.y - m_panelHeight;
        if (panelY < 4.f) panelY = 4.f;
        m_panelOrigin = CCPoint{(win.width - m_panelWidth) * 0.5f, panelY};

        m_panelRoot->setPosition(m_panelOrigin);
        m_panelBg->setContentSize({m_panelWidth, m_panelHeight});
        m_panelBg->setPosition({0.f, 0.f});
        m_panelBorder->setContentSize({m_panelWidth + 2.f, m_panelHeight + 2.f});
        m_panelBorder->setPosition({-1.f, -1.f});
        m_panelLine->setContentSize({m_panelWidth, 1.5f});
        m_panelLine->setPosition({0.f, m_panelHeight - 1.5f});

        const ccColor3B accent = accentOf(*m_client);
        m_panelBorder->setColor(accent);
        m_panelLine->setColor(accent);

        m_view = View::Modules;
        m_page = 0;
        m_searchQuery.clear();
        m_settingsModule.clear();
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
        m_barWidth = 100.f;
        m_barHeight = 30.f;
        m_barOrigin = CCPoint{(win.width - m_barWidth) * 0.5f, win.height - m_barHeight - 5.f};
    }

    m_barDirty = true;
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
    if (m_panelBorder) m_panelBorder->setColor(accent);
    if (m_panelLine) m_panelLine->setColor(accent);
    m_barDirty = true;
    m_chromeDirty = true;
    m_contentDirty = true;
}

void PulseOverlay::markDirty() {
    m_barDirty = true;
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
                // setPanelVisible(true) has no early return; recompute layout.
                m_panelRoot->setVisible(false);
                setPanelVisible(true);
            } else {
                m_barDirty = true;
            }
        }
    }
    // Content bounds: keep the overlay sized to the window so it tracks resizes.
    if (director) {
        const CCSize win = director->getWinSize();
        if (std::fabs(this->getContentSize().width - win.width) > 0.5f ||
            std::fabs(this->getContentSize().height - win.height) > 0.5f) {
            this->setContentSize(win);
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

    // Rebuilds happen here, never inside a menu callback: removing the sender
    // from its parent mid-activation would free it under CCMenu.
    if (m_barDirty) buildBar();
    if (m_panelOpen) {
        if (m_contentDirty) rebuildContent();
        if (m_chromeDirty) buildChrome();
    }
}

// ---------------------------------------------------------------------------
// Top dock (MegaHack-style launcher + category tabs)
// ---------------------------------------------------------------------------

void PulseOverlay::buildBar() {
    if (!m_barRoot || !m_client) return;
    m_barDirty = false;

    const CCSize win = cocos2d::CCDirector::sharedDirector()->getWinSize();
    m_winWidth = win.width;
    m_winHeight = win.height;

    m_barHeight = 30.f;
    m_barWidth = m_panelOpen ? std::min(win.width - 16.f, 660.f) : 100.f;
    m_barOrigin = CCPoint{(win.width - m_barWidth) * 0.5f, win.height - m_barHeight - 5.f};
    m_barRoot->setPosition(m_barOrigin);
    m_barRoot->removeAllChildren();

    const ccColor3B accent = accentOf(*m_client);
    const ccColor3B soft = kSoft;
    const ccColor3B dim = kDim;

    auto* bg = CCLayerColor::create({11, 14, 27, 255}, m_barWidth, m_barHeight);
    bg->setAnchorPoint({0.f, 0.f});
    bg->setPosition({0.f, 0.f});
    bg->ignoreAnchorPointForPosition(true);
    m_barRoot->addChild(bg, 0);

    auto* accentLine = CCLayerColor::create({accent.r, accent.g, accent.b, 235}, m_barWidth, 1.5f);
    accentLine->setAnchorPoint({0.f, 0.f});
    accentLine->setPosition({0.f, 0.f});
    accentLine->ignoreAnchorPointForPosition(true);
    m_barRoot->addChild(accentLine, 1);

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_barRoot->addChild(menu, 2);

    const float midY = m_barHeight * 0.5f;
    const std::string brandText = m_panelOpen ? "PULSE  ^" : "PULSE  v";
    if (!m_panelOpen) {
        makePillButton(menu, brandText, menu_selector(PulseOverlay::onBarBrand), 0,
                       {m_barWidth * 0.5f, midY}, {m_barWidth - 6.f, 23.f},
                       ccColor4B{accent.r, accent.g, accent.b, 42}, kGold, 0.44f);
    } else {
        makePillButton(menu, brandText, menu_selector(PulseOverlay::onBarBrand), 0,
                       {48.f, midY}, {88.f, 23.f},
                       ccColor4B{accent.r, accent.g, accent.b, 58}, kGold, 0.42f);

        float x = 100.f;
        for (int i = 0; i < static_cast<int>(m_categories.size()); ++i) {
            const int cat = m_categories[static_cast<std::size_t>(i)];
            const std::string label = cat < 0 ? std::string("All") : std::string(categoryName(static_cast<Category>(cat)));
            auto* probe = makeLabel(label.c_str(), "chatFont.fnt", 0.36f);
            const float pillW = probe->getContentSize().width * 0.36f + 15.f;
            if (x + pillW > m_barWidth - 4.f) break;

            const bool active = (i == m_categoryIndex);
            makePillButton(menu, label, menu_selector(PulseOverlay::onCategoryTab), i,
                           {x + pillW * 0.5f, midY}, {pillW, 22.f},
                           active ? ccColor4B{accent.r, accent.g, accent.b, 74} : ccColor4B{0, 0, 0, 0},
                           active ? ccColor3B{255, 255, 255} : dim, 0.36f);
            x += pillW + 3.f;
        }
    }
    (void)soft;
}

// ---------------------------------------------------------------------------
// Chrome (header, search, footer)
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
    m_pageLabel = nullptr;
    m_subLabel = nullptr;

    const ccColor3B accent = accentOf(*m_client);
    const ccColor3B soft = kSoft;
    const ccColor3B dim = kDim;

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_chrome->addChild(menu, 2);

    // Header title + context line -------------------------------------------
    const float headerY = m_panelHeight - 25.f;
    std::string headerTitle;
    std::string headerSub;
    if (m_view == View::Modules) {
        const int cat = m_categories.empty() ? -1 : m_categories[static_cast<std::size_t>(std::clamp(m_categoryIndex, 0, static_cast<int>(m_categories.size()) - 1))];
        headerTitle = cat < 0 ? std::string("All Modules") : std::string(categoryName(static_cast<Category>(cat)));
    } else if (m_view == View::Settings) {
        headerTitle = "Module Settings";
        if (auto* s = m_client->modules().find(m_settingsModule)) headerSub = s->def.name;
    } else {
        headerTitle = "Session Statistics";
        headerSub = "Live data for this session";
    }

    auto* title = makeLabel(headerTitle.c_str(), "chatFont.fnt", 0.74f);
    title->setAnchorPoint({0.f, 0.5f});
    title->setColor(accent);
    title->setPosition({16.f, headerY});
    m_chrome->addChild(title, 1);
    const float titleW = title->getContentSize().width * 0.74f;

    if (m_view == View::Modules) {
        headerSub = std::to_string(m_filtered.size()) + (m_filtered.size() == 1 ? " module" : " modules");
    }
    if (!headerSub.empty()) {
        m_subLabel = makeLabel(truncate(headerSub, 34).c_str(), "chatFont.fnt", 0.36f);
        m_subLabel->setAnchorPoint({0.f, 0.5f});
        m_subLabel->setColor(dim);
        m_subLabel->setPosition({26.f + titleW, headerY - 1.f});
        m_chrome->addChild(m_subLabel, 1);
    }

    auto* divider = CCLayerColor::create({255, 255, 255, 22}, m_panelWidth - 32.f, 1.f);
    divider->setAnchorPoint({0.f, 0.f});
    divider->setPosition({16.f, m_panelHeight - 44.f});
    divider->ignoreAnchorPointForPosition(true);
    m_chrome->addChild(divider, 1);

    // Search box ------------------------------------------------------------
    if (m_view == View::Modules) {
        const float searchW = std::min(200.f, m_panelWidth * 0.32f);
        const float searchH = 24.f;
        const float searchX = m_panelWidth - 16.f - searchW;
        const float searchY = headerY;

        auto* searchBg = CCLayerColor::create({7, 9, 18, 235}, searchW, searchH);
        searchBg->setAnchorPoint({0.f, 0.f});
        searchBg->setPosition({searchX, searchY - searchH * 0.5f});
        searchBg->ignoreAnchorPointForPosition(true);
        m_chrome->addChild(searchBg, 0);

        auto* searchUnderline = CCLayerColor::create({accent.r, accent.g, accent.b, 140}, searchW, 1.f);
        searchUnderline->setAnchorPoint({0.f, 0.f});
        searchUnderline->setPosition({searchX, searchY - searchH * 0.5f});
        searchUnderline->ignoreAnchorPointForPosition(true);
        m_chrome->addChild(searchUnderline, 1);

        m_searchInput = CCTextInputNode::create(searchW, searchH, "Search...", "chatFont.fnt");
        if (m_searchInput) {
            m_searchInput->setDelegate(this);
            m_searchInput->setMaxLabelLength(40);
            m_searchInput->setMaxLabelScale(0.46f);
            m_searchInput->setMaxLabelWidth(searchW - 12.f);
            m_searchInput->setLabelPlaceholderScale(0.46f);
            m_searchInput->setLabelNormalColor(kSoft);
            m_searchInput->setLabelPlaceholderColor(kDim);
            if (!m_searchQuery.empty()) m_searchInput->setString(m_searchQuery);
            m_searchInput->setPosition({searchX + searchW * 0.5f, searchY - 2.f});
            m_chrome->addChild(m_searchInput, 4);
        }
    }

    // Footer ----------------------------------------------------------------
    const float footerY = 19.f;
    auto* footerDivider = CCLayerColor::create({255, 255, 255, 16}, m_panelWidth - 32.f, 1.f);
    footerDivider->setAnchorPoint({0.f, 0.f});
    footerDivider->setPosition({16.f, 36.f});
    footerDivider->ignoreAnchorPointForPosition(true);
    m_chrome->addChild(footerDivider, 1);

    if (m_view == View::Modules) {
        makeTextButton(menu, "<", menu_selector(PulseOverlay::onPagePrev), 0, {24.f, footerY}, 0.5f, soft);
        std::string pageText = std::to_string(m_page + 1) + " / " + std::to_string(std::max(1, m_pageCount));
        m_pageLabel = makeLabel(pageText.c_str(), "chatFont.fnt", 0.4f);
        m_pageLabel->setColor(dim);
        m_pageLabel->setPosition({58.f, footerY});
        m_chrome->addChild(m_pageLabel, 1);
        makeTextButton(menu, ">", menu_selector(PulseOverlay::onPageNext), 0, {92.f, footerY}, 0.5f, soft);

        makePillButton(menu, "Stats", menu_selector(PulseOverlay::onStats), 0,
                       {148.f, footerY}, {62.f, 22.f},
                       ccColor4B{accent.r, accent.g, accent.b, 46}, accent, 0.4f);
    } else {
        makeTextButton(menu, "< Back", menu_selector(PulseOverlay::onSettingsBack), 0, {40.f, footerY}, 0.44f, accent);
        if (m_view == View::Settings && !m_settingsModule.empty()) {
            makeTextButton(menu, "Reset Defaults", menu_selector(PulseOverlay::onResetDefaults), 0, {132.f, footerY}, 0.4f, soft);
        }
    }

    {
        auto* closeLabel = makeLabel("Close", "chatFont.fnt", 0.4f);
        const float closeW = closeLabel->getContentSize().width * 0.4f + 14.f;
        const float closeX = m_panelWidth - 12.f - closeW * 0.5f;
        makePillButton(menu, "Close", menu_selector(PulseOverlay::onClose), 0,
                       {closeX, footerY}, {closeW, 22.f},
                       ccColor4B{232, 122, 130, 40}, kOff, 0.4f);

        std::string themeText = "Theme: " + m_client->themeName();
        auto* themeProbe = makeLabel(themeText.c_str(), "chatFont.fnt", 0.38f);
        const float themeW = themeProbe->getContentSize().width * 0.38f + 16.f;
        const float themeX = closeX - closeW * 0.5f - 6.f - themeW * 0.5f;
        makePillButton(menu, themeText, menu_selector(PulseOverlay::onTheme), 0,
                       {themeX, footerY}, {themeW, 22.f},
                       ccColor4B{255, 255, 255, 16}, soft, 0.38f);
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
    if (m_categories.empty()) rebuildCategories();
    const int cat = m_categories.empty() ? -1 : m_categories[static_cast<std::size_t>(std::clamp(m_categoryIndex, 0, static_cast<int>(m_categories.size()) - 1))];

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
    if (m_view == View::Modules && m_subLabel) {
        std::string countText = std::to_string(total) + (total == 1 ? " module" : " modules");
        m_subLabel->setString(truncate(countText, 34).c_str());
    }
    m_pageCount = std::max(1, (total + kRowsPerPage - 1) / kRowsPerPage);
    m_page = std::clamp(m_page, 0, m_pageCount - 1);
    if (m_pageLabel) {
        std::string pageText = std::to_string(m_page + 1) + " / " + std::to_string(std::max(1, m_pageCount));
        m_pageLabel->setString(pageText.c_str());
    }

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 2);

    const float contentTop = m_panelHeight - 54.f;
    const float rowStep = 32.f;

    if (total == 0) {
        auto* empty = makeLabel("No modules match this filter.", "chatFont.fnt", 0.46f);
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
        const float y = contentTop - 16.f - static_cast<float>(row) * rowStep;

        // Enabled state marker on the left edge.
        auto* marker = CCLayerColor::create(
            state->enabled ? ccColor4B{accent.r, accent.g, accent.b, 235} : ccColor4B{64, 70, 92, 200},
            3.f, 20.f);
        marker->setAnchorPoint({0.f, 0.f});
        marker->setPosition({10.f, y - 10.f});
        marker->ignoreAnchorPointForPosition(true);
        m_content->addChild(marker, 1);

        auto* name = makeLabel(truncate(state->def.name, 30).c_str(), "chatFont.fnt", 0.56f);
        name->setAnchorPoint({0.f, 0.5f});
        name->setColor(state->enabled ? ccColor3B{255, 255, 255} : ccColor3B{196, 202, 220});
        name->setPosition({22.f, y + 7.f});
        m_content->addChild(name, 1);

        auto* desc = makeLabel(truncate(state->def.description, 56).c_str(), "chatFont.fnt", 0.33f);
        desc->setAnchorPoint({0.f, 0.5f});
        desc->setColor(kFaint);
        desc->setPosition({22.f, y - 8.f});
        m_content->addChild(desc, 1);

        // Classification chip.
        const ccColor3B clsColor = classColor(state->def.classification);
        const std::string clsText(classificationName(state->def.classification));
        auto* clsProbe = makeLabel(clsText.c_str(), "chatFont.fnt", 0.36f);
        const float clsW = clsProbe->getContentSize().width * 0.36f + 16.f;
        const float clsRight = m_panelWidth - 134.f;
        const float clsX = clsRight - clsW * 0.5f;
        auto* clsChip = CCLayerColor::create(rgba(clsColor, 40), clsW, 19.f);
        clsChip->setAnchorPoint({0.f, 0.f});
        clsChip->setPosition({clsX - clsW * 0.5f, y - 9.5f});
        clsChip->ignoreAnchorPointForPosition(true);
        m_content->addChild(clsChip, 1);
        auto* badge = makeLabel(clsText.c_str(), "chatFont.fnt", 0.36f);
        badge->setAnchorPoint({0.5f, 0.5f});
        badge->setColor(clsColor);
        badge->setPosition({clsX, y});
        m_content->addChild(badge, 2);

        if (!state->def.settings.empty()) {
            makePillButton(menu, "CFG", menu_selector(PulseOverlay::onRowSettings), row,
                           {m_panelWidth - 100.f, y}, {44.f, 22.f},
                           ccColor4B{accent.r, accent.g, accent.b, 42}, accent, 0.38f);
        }

        makePillButton(menu, state->enabled ? "ON" : "OFF", menu_selector(PulseOverlay::onRowToggle), row,
                       {m_panelWidth - 48.f, y}, {52.f, 22.f},
                       state->enabled ? ccColor4B{64, 200, 124, 82} : ccColor4B{86, 92, 116, 86},
                       state->enabled ? kGreen : ccColor3B{210, 216, 232}, 0.38f);
    }
}

// ---------------------------------------------------------------------------
// Content: settings editor
// ---------------------------------------------------------------------------

void PulseOverlay::rebuildSettings() {
    auto& modules = m_client->modules();
    auto* state = modules.find(m_settingsModule);
    if (!state) {
        auto* missing = makeLabel("Module not found.", "chatFont.fnt", 0.4f);
        missing->setColor(kOff);
        missing->setPosition({m_panelWidth * 0.5f, m_panelHeight * 0.5f});
        m_content->addChild(missing, 1);
        return;
    }

    const ccColor3B accent = accentOf(*m_client);
    const float contentTop = m_panelHeight - 56.f;

    const std::size_t wrapWidth = static_cast<std::size_t>(std::max(28.f, (m_panelWidth - 32.f) / 7.6f));
    const std::string wrapped = wrapText(state->def.description, wrapWidth);
    auto* desc = makeLabel(wrapped.c_str(), "chatFont.fnt", 0.36f);
    desc->setAnchorPoint({0.f, 1.f});
    desc->setColor(kDim);
    desc->setPosition({18.f, contentTop});
    m_content->addChild(desc, 1);

    const int descLines = 1 + static_cast<int>(std::count(wrapped.begin(), wrapped.end(), '\n'));
    float y = contentTop - static_cast<float>(descLines) * 13.f - 18.f;

    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 2);

    if (state->def.settings.empty()) {
        auto* none = makeLabel("No adjustable settings.", "chatFont.fnt", 0.44f);
        none->setColor(kDim);
        none->setAnchorPoint({0.f, 0.5f});
        none->setPosition({18.f, y});
        m_content->addChild(none, 1);
        return;
    }

    const float rowStep = 30.f;
    for (std::size_t i = 0; i < state->def.settings.size() && i < 8; ++i) {
        const SettingDef& def = state->def.settings[i];
        auto valueIt = state->values.find(def.key);
        const SettingValue value = valueIt != state->values.end() ? valueIt->second : def.defaultValue;

        auto* label = makeLabel(truncate(def.label.empty() ? def.key : def.label, 28).c_str(), "chatFont.fnt", 0.46f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setColor(kSoft);
        label->setPosition({20.f, y});
        m_content->addChild(label, 1);

        const int baseTag = static_cast<int>(i) * 2;
        if (def.type == SettingType::Bool) {
            const bool on = value.asBool(def.defaultValue.asBool(false));
            makePillButton(menu, on ? "ON" : "OFF", menu_selector(PulseOverlay::onSettingAdjust), baseTag + 1,
                           {m_panelWidth - 48.f, y}, {52.f, 22.f},
                           on ? ccColor4B{64, 200, 124, 82} : ccColor4B{86, 92, 116, 86},
                           on ? kGreen : ccColor3B{210, 216, 232}, 0.38f);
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

            makePillButton(menu, "<", menu_selector(PulseOverlay::onSettingAdjust), baseTag,
                           {m_panelWidth - 160.f, y}, {26.f, 22.f},
                           ccColor4B{255, 255, 255, 20}, kSoft, 0.44f);
            auto* valueLabel = makeLabel(truncate(display, 16).c_str(), "chatFont.fnt", 0.42f);
            valueLabel->setColor(kGold);
            valueLabel->setPosition({m_panelWidth - 100.f, y});
            m_content->addChild(valueLabel, 1);
            makePillButton(menu, ">", menu_selector(PulseOverlay::onSettingAdjust), baseTag + 1,
                           {m_panelWidth - 42.f, y}, {26.f, 22.f},
                           ccColor4B{255, 255, 255, 20}, kSoft, 0.44f);
        }

        y -= rowStep;
    }

    if (state->def.settings.size() > 8) {
        auto* more = makeLabel("More settings available in config.json.", "chatFont.fnt", 0.34f);
        more->setColor(kDim);
        more->setAnchorPoint({0.f, 0.5f});
        more->setPosition({18.f, std::max(44.f, y)});
        m_content->addChild(more, 1);
    }
    (void)accent;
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

    const float contentTop = m_panelHeight - 60.f;
    auto* menu = CCMenu::create();
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 2);

    float y = contentTop;
    for (const auto& line : lines) {
        if (y < 62.f) break;
        auto* label = makeLabel(truncate(line, 74).c_str(), "chatFont.fnt", 0.42f);
        label->setAnchorPoint({0.f, 0.5f});
        label->setColor(kSoft);
        label->setPosition({20.f, y});
        m_content->addChild(label, 1);
        y -= 25.f;
    }

    const ccColor3B accent = accentOf(*m_client);
    const std::string replayState = m_client->modules().isEnabled("replay.playback") ? "Disable Playback" : "Arm Playback";
    makePillButton(menu, replayState, menu_selector(PulseOverlay::onSettingAdjust), 0,
                   {m_panelWidth - 88.f, 46.f}, {132.f, 24.f},
                   ccColor4B{accent.r, accent.g, accent.b, 46}, accent, 0.38f);
}

// ---------------------------------------------------------------------------
// HUD + toast
// ---------------------------------------------------------------------------

void PulseOverlay::updateHud() {
    if (!m_hudLabel || !m_client) return;
    if (m_panelOpen) {
        // Keep the playfield readout clear of the dropdown while it is open.
        m_hudLabel->setVisible(false);
        if (m_hudBg) m_hudBg->setVisible(false);
        return;
    }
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

void PulseOverlay::onBarBrand(cocos2d::CCObject*) {
    if (m_client) m_client->togglePanel();
}

void PulseOverlay::onCategoryTab(cocos2d::CCObject* sender) {
    auto* item = static_cast<CCNode*>(sender);
    if (!item) return;
    const int index = item->getTag();
    if (index < 0 || index >= static_cast<int>(m_categories.size())) return;
    m_categoryIndex = index;
    m_page = 0;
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
    // Only the list rebuilds; the live input node must survive typing.
    m_contentDirty = true;
}

void PulseOverlay::textInputClosed(CCTextInputNode*) {
    m_searchInput = nullptr;
}

void PulseOverlay::textInputReturn(CCTextInputNode*) {
    // Search applies live; Return just dismisses nothing and keeps the list.
}

} // namespace pulse
