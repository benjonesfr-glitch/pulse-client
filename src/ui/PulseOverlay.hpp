#pragma once

#include <Geode/Geode.hpp>

#include "core/Modules.hpp"
#include "core/Types.hpp"

#include <map>
#include <string>
#include <vector>

namespace pulse {

class PulseClient;

// PULSE control surface (TAB): a dimmed playfield with compact floating
// category columns, live search, per-module settings popovers, favorites and
// workspace paging. One process-lifetime instance is re-parented onto each
// running scene so state survives level transitions.
class PulseOverlay : public cocos2d::CCLayer, public TextInputDelegate {
public:
    static PulseOverlay* shared();

    void onAttachedToScene();
    void setPanelVisible(bool open);
    void applyTheme();
    void markDirty();

    bool init() override;
    void update(float dt) override;
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;

    void textChanged(CCTextInputNode* node) override;
    void textInputClosed(CCTextInputNode* node) override;
    void textInputReturn(CCTextInputNode* node) override;

    PulseOverlay();
    ~PulseOverlay() override;

private:
    struct Palette {
        cocos2d::ccColor3B panel{23, 23, 27};
        cocos2d::ccColor3B panelAlt{25, 25, 30};
        cocos2d::ccColor3B border{48, 48, 55};
        cocos2d::ccColor3B header{130, 86, 237};
        cocos2d::ccColor3B headerHover{147, 106, 255};
        cocos2d::ccColor3B rowHover{41, 41, 49};
        cocos2d::ccColor3B rowEnabled{48, 38, 68};
        cocos2d::ccColor3B textPrimary{238, 238, 242};
        cocos2d::ccColor3B textSecondary{160, 160, 174};
        cocos2d::ccColor3B textMuted{112, 112, 124};
        cocos2d::ccColor3B accent{153, 111, 255};
        cocos2d::ccColor3B track{57, 57, 64};
        cocos2d::ccColor3B success{103, 217, 155};
        cocos2d::ccColor3B warning{244, 184, 96};
        cocos2d::ccColor3B error{255, 98, 125};
        cocos2d::ccColor3B dim{5, 5, 8};
        int panelOpacity = 247;
        int dimOpacity = 82;
        float rowH = 15.f;
        float headerH = 15.f;
    };

    struct ColumnHit {
        int key = 0;
        Category category = Category::General;
        std::string title;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        float headerY = 0.f;
        int page = 0, pageCount = 1, totalRows = 0;
        bool collapsed = false;
        float prevX = 0.f, prevY = 0.f, nextX = 0.f, nextY = 0.f, nextSize = 0.f;
        bool hasPrev = false, hasNext = false;
    };

    struct RowHit {
        std::string id;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        bool hasSettings = false;
        float arrowX = 0.f;
    };

    struct ButtonHit {
        int action = 0;
        int aux = 0;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    };

    struct PopSlot {
        int action = 0;
        int settingIndex = -1;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    };

    enum ActionCode : int {
        ActNone = 0,
        ActBrand,
        ActClose,
        ActTheme,
        ActWsPrev,
        ActWsNext,
        ActResetLayout,
        ActFavFilter,
        ActActiveFilter,
        ActSearchClear,
        ActColPrev,
        ActColNext,
        ActColCollapse,
        ActRowArrow,
        ActPopClose,
        ActPopFavorite,
        ActPopReset,
        ActPopSettingDec,
        ActPopSettingInc,
        ActPopToggle,
        ActPopPagePrev,
        ActPopPageNext,
    };

    struct PendingAction {
        int action = 0;
        std::string id;
        int index = -1;
    };

    void initNodes();
    void refreshPalette();
    void buildWorkspaces();
    void rebuildChrome();
    void rebuildColumns();
    void rebuildPopover();
    void layoutForWindow();

    void addLabel(cocos2d::CCNode* parent, const std::string& text, float x, float y, float scale,
                  cocos2d::ccColor3B color, float anchorX = 0.f, float anchorY = 0.5f);
    void addRect(cocos2d::CCNode* parent, float x, float y, float w, float h, cocos2d::ccColor4B color);
    void addChromeButton(cocos2d::CCNode* parent, int action, int aux, float x, float y, float w, float h,
                         const std::string& text, cocos2d::ccColor4B bg, cocos2d::ccColor3B fg, float scale);
    bool hitRect(float x, float y, float w, float h, const cocos2d::CCPoint& p) const;
    static const char* classGlyph(Classification c);
    static cocos2d::ccColor3B classColor(Classification c);
    std::string settingDisplay(const SettingDef& def, const SettingValue& value) const;

    void toggleModule(const std::string& id);
    void openPopover(const std::string& id, float anchorX, float rowY);
    void closePopover();
    void adjustSetting(const std::string& id, int settingIndex, int direction);
    void cycleTheme(int direction);
    void selectModule(const std::string& id);
    void updateHud();
    bool insidePanel(const cocos2d::CCPoint& p) const;

    PulseClient* m_client = nullptr;
    Palette m_pal;

    cocos2d::CCNode* m_hudRoot = nullptr;
    cocos2d::CCLabelBMFont* m_hudLabel = nullptr;
    cocos2d::CCLayerColor* m_hudBg = nullptr;
    cocos2d::CCLabelBMFont* m_toastLabel = nullptr;

    cocos2d::CCNode* m_panelRoot = nullptr;
    cocos2d::CCLayerColor* m_dim = nullptr;
    cocos2d::CCLayerColor* m_panelBorder = nullptr;
    cocos2d::CCLayerColor* m_panelBg = nullptr;
    cocos2d::CCLayerColor* m_panelLine = nullptr;
    cocos2d::CCNode* m_chromeRoot = nullptr;
    cocos2d::CCNode* m_columnsRoot = nullptr;
    cocos2d::CCNode* m_popoverRoot = nullptr;
    cocos2d::CCNode* m_barRoot = nullptr;
    cocos2d::CCNode* m_barContent = nullptr;
    cocos2d::CCLayerColor* m_barBg = nullptr;
    cocos2d::CCLayerColor* m_barLine = nullptr;
    cocos2d::CCLayerColor* m_searchBg = nullptr;
    cocos2d::CCLayerColor* m_footerBg = nullptr;
    CCTextInputNode* m_searchInput = nullptr;

    // Geometry (points)
    float m_winW = 569.f;
    float m_winH = 320.f;
    float m_colW = 104.f;
    float m_colGap = 4.f;
    int m_maxCols = 5;
    float m_topBarH = 28.f;
    float m_bottomBarH = 20.f;
    float m_panelX = 6.f, m_panelY = 22.f, m_panelW = 557.f, m_panelH = 264.f;
    float m_barX = 6.f, m_barY = 292.f, m_barW = 557.f, m_barH = 22.f;
    float m_rowsPerCol = 15.f;

    // State
    bool m_panelOpen = false;
    bool m_closing = false;
    bool m_layoutDirty = true;
    bool m_chromeDirty = true;
    bool m_contentDirty = true;
    bool m_popoverDirty = false;
    bool m_favFilter = false;
    bool m_activeFilter = false;
    int m_workspace = 0;
    int m_workspaceCount = 1;
    std::string m_searchQuery;
    std::string m_selectedModule;
    std::map<Category, bool> m_collapsed;
    std::map<Category, int> m_catPage;

    std::vector<std::vector<Category>> m_workspaces;
    std::vector<ColumnHit> m_columns;
    std::vector<RowHit> m_rows;
    std::vector<ButtonHit> m_buttons;
    std::vector<cocos2d::CCNode*> m_colNodes;

    // Popover
    bool m_popoverOpen = false;
    std::string m_popoverModule;
    int m_popSettingPage = 0;
    float m_popX = 0.f, m_popY = 0.f, m_popW = 190.f, m_popH = 60.f;
    std::vector<PopSlot> m_popSlots;

    // Touch routing
    enum class TouchMode { None, ColumnHeader, Row, Arrow, Button, Popover, SearchArea, PanelBg };
    TouchMode m_touchMode = TouchMode::None;
    PendingAction m_touchAction;
    Category m_dragCategory = Category::General;
    cocos2d::CCPoint m_touchStart{0.f, 0.f};
    cocos2d::CCPoint m_touchLast{0.f, 0.f};
    float m_colDragOffsetX = 0.f;
    int m_dragColNode = -1;
    bool m_dragMoved = false;
    float m_popAnchorX = 0.f, m_popAnchorY = 0.f;

    // Animation
    float m_anim = 1.f; // 0 closed, 1 open
    float m_animSpeed = 1.f;

    // Misc
    double m_hudTimer = 0.0;
    std::string m_lastToast;
    float m_lastWinW = 0.f, m_lastWinH = 0.f;
};

} // namespace pulse
