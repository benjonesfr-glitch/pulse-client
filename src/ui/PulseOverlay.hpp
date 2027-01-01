#pragma once

#include <Geode/Geode.hpp>

#include "core/Modules.hpp"
#include "core/Types.hpp"
#include "systems/Theme.hpp"
#include "ui/design/Metrics.hpp"
#include "ui/design/Palette.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace pulse {

class PulseClient;

// PULSE control surface (TAB): a compact category bar where every category is
// a stored dropdown menu. One menu opens at a time as a multi-column list under
// the bar; the PULSE menu holds search, favorites, active filter, profiles,
// themes, scale and layout controls. Visual metrics live in design::Metrics
// (physical px converted through the live framebuffer ratio).
class PulseOverlay : public cocos2d::CCLayer {
public:
    static PulseOverlay* shared();
    PulseOverlay();
    ~PulseOverlay() override;

    bool init() override;
    void update(float dt) override;
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;

    void onAttachedToScene();
    void setPanelVisible(bool open);
    void applyTheme();
    void markDirty();
    bool isOpen() const;
    void openPalette();

    // Forwarded from PulseClient global input listeners.
    bool handleKey(int keyCode, std::uint8_t modifiers);
    bool handleHotkey(int keyCode, std::uint8_t modifiers);
    void handleMouseButton(int button, bool press, std::uint8_t modifiers);
    void handleScroll(double yoff);

private:
    enum class PopKind { None, Module, Category, Themes, Profiles, Settings };

    enum class BaseKind {
        None,
        PanelHeader,
        ModuleRow,
        ModuleArrow,
        PulseSearch,
        PulseFav,
        PulseActive,
        PulseProfiles,
        PulseTheme,
        PulseScale,
        PulseSettings,
        PulseReset,
    };

    enum class OverAction {
        None,
        ToggleModule,
        OpenModule,
        SettingBool,
        SettingSlider,
        SettingValue,
        SettingChoice,
        SettingKeybind,
        ModuleKeybind,
        ResetSettings,
        CatEnableAll,
        CatDisableAll,
        CatReset,
        CollapsePanel,
        Theme,
        Profile,
        SaveProfile,
        Notifications,
        DimSlider,
    };

    struct BaseHit {
        BaseKind kind = BaseKind::None;
        std::string id;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    };

    struct OverHit {
        OverAction action = OverAction::None;
        std::string id;
        std::string key;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
        int aux = 0;
    };

    struct Placement {
        int col = 0;
        int order = 0;
    };

    struct PanelGeom {
        std::string key;
        std::string title;
        Category category = Category::General;
        bool collapsed = false;
        int col = 0;
        float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
    };

    struct PanelSpec {
        std::string key;
        std::string title;
        Category category = Category::General;
        std::vector<const ModuleState*> rows;
        float h = 0.f;
        float baseY = 0.f;
        int col = 0;
    };

    // Lifecycle / layout
    void refreshEnvironment();
    void calibrateFonts();
    void loadUiState();
    void saveUiState();
    void ensurePlacements();
    void resetLayoutToDefault();
    float pulsePanelHeight() const;
    std::vector<const ModuleState*> visibleRowsFor(Category category, const std::vector<std::string>& tokens) const;
    void rebuildBase();
    void rebuildOver();
    void redrawHover();
    void updateDragGhost();
    void placePopover(float anchorX, float anchorY, float anchorW, float anchorH, float popW, float popH);
    void closePopover();
    void openModulePopover(const std::string& id, float anchorX, float anchorY, float anchorW, float anchorH);
    void openCategoryPopover(const std::string& key, float anchorX, float anchorY, float anchorW, float anchorH);
    void openKindPopover(PopKind kind, float anchorX, float anchorY, float anchorW, float anchorH);

    // Data
    std::vector<const ModuleState*> childrenOf(const std::string& parentId) const;
    bool moduleMatches(const ModuleState* state, const std::vector<std::string>& tokens) const;
    bool hasEnabledChild(const ModuleState* parent) const;
    bool hasPopover(const ModuleState* state) const;
    std::string rowValueText(const ModuleState* state) const;
    std::string formatSetting(const SettingDef& def, const SettingValue& value) const;
    double scalarValue(const SettingDef& def, const SettingValue& value) const;
    double snapScalar(const SettingDef& def, double scalar) const;
    SettingValue valueFromScalar(const SettingDef& def, double scalar) const;
    float fractionForScalar(const SettingDef& def, double scalar) const;
    std::string moduleHotkey(const std::string& id) const;
    void setModuleHotkey(const std::string& id, const std::string& binding);
    bool bindingMatches(const std::string& binding, int keyCode, std::uint8_t modifiers) const;
    std::string bindingFromKey(int keyCode, std::uint8_t modifiers) const;
    std::string keyName(int keyCode) const;

    // Rendering helpers (physical pixels, origin top-left)
    cocos2d::ccColor4F cc(const design::Color& c) const;
    cocos2d::CCPoint pt(float xPx, float yPx) const;
    void drawRoundRectPx(cocos2d::CCDrawNode* node, float x, float y, float w, float hPx, float radiusPx,
                         const design::Color& fill, float borderPx = 0.f, const design::Color* border = nullptr);
    void drawLinePx(cocos2d::CCDrawNode* node, float x1, float y1, float x2, float y2, float thickPx,
                    const design::Color& color);
    void drawTriPx(cocos2d::CCDrawNode* node, float cx, float cy, float sizePx, int dir,
                   const design::Color& color);
    void drawStarPx(cocos2d::CCDrawNode* node, float cx, float cy, float radiusPx, const design::Color& color);
    void drawCheckbox(cocos2d::CCDrawNode* node, float x, float y, float sizePx, bool checked);
    void drawSlider(cocos2d::CCDrawNode* node, float x, float y, float w, float hPx, float fraction);
    void addLabel(cocos2d::CCNode* root, const std::string& text, bool medium, float fontPx, const design::Color& color,
                  float xPx, float centerYPx, float anchorX = 0.f);
    float textWidthPx(const std::string& text, bool medium, float fontPx) const;
    std::string fitText(const std::string& text, bool medium, float fontPx, float maxWidthPx) const;
    std::vector<std::string> wrapLines(const std::string& text, bool medium, float fontPx, float maxWidthPx,
                                       int maxLines) const;
    float pulseRowText(const std::string& text, bool medium, float fontPx, const design::Color& color, float xPx,
                       float centerYPx, float maxW, float anchorX = 0.f);

    // Panel / popover builders
    float buildPulsePanel(float x, float y, float w);
    float buildMenuBar(float x, float y, float w);
    void buildCategoryDropdown(const std::string& slug, float yTop);
    void buildResultsDropdown(float yTop);
    void buildMenuList(const std::vector<const ModuleState*>& rows, const std::string& title, float yTop, float& outX,
                       float& outY, float& outW, float& outH);
    void buildModuleRow(cocos2d::CCDrawNode* draw, cocos2d::CCNode* labels, float rowX, float rowY, float rowW,
                        float rowHpx, const ModuleState* state);
    void buildModulePopover(const std::string& id);
    void buildCategoryPopover(const std::string& key, const std::string& title);
    void buildThemesPopover();
    void buildProfilesPopover();
    void buildSettingsPopover();
    void buildCaptureOverlay();
    float modulePopoverHeight(const ModuleState* state) const;
    float themesPopoverHeight() const;
    float profilesPopoverHeight() const;
    float settingsPopoverHeight() const;
    float categoryPopoverHeight() const;
    void addBaseHit(BaseKind kind, const std::string& id, float x, float y, float w, float h);
    void addOverHit(OverAction action, const std::string& id, const std::string& key, float x, float y, float w,
                    float hPx, int aux = 0);

    // Input actions
    const BaseHit* findBaseHit(float xPx, float yPx) const;
    const OverHit* findOverHit(float xPx, float yPx) const;
    void onBasePress(const BaseHit& hit);
    void onOverPress(const OverHit& hit, bool rightButton);
    void toggleModule(const std::string& id);
    const SettingDef* findSetting(const std::string& id, const std::string& key) const;
    void beginSliderDrag(const OverAction action, const std::string& id, const std::string& key, float trackX,
                         float trackW);
    void applySliderDrag(float xPx);
    void finishSliderDrag();
    void cycleChoice(const std::string& id, const std::string& key, int direction);
    void commitNumericEdit();
    void cycleTheme(int direction);
    void dragPlacePanel(float xPx, float yPx);
    bool toPxCoords(const cocos2d::CCPoint& local, float& outX, float& outY) const;
    bool mousePx(float& outX, float& outY) const;
    bool typeSearchChar(int keyCode);

    PulseClient* m_client = nullptr;
    design::Palette m_pal;
    design::Metrics m_metrics;

    // Persistent UI state (config ui.v3)
    float m_uiScale = 1.f;
    float m_dimPercent = 8.f;
    std::map<std::string, Placement> m_placements;
    std::map<std::string, bool> m_collapsed;
    std::map<int, float> m_colScroll;
    std::map<int, float> m_colMaxScroll;
    std::map<std::string, std::string> m_moduleKeys;

    // Scene nodes
    cocos2d::CCLayerColor* m_dim = nullptr;
    cocos2d::CCDrawNode* m_baseDraw = nullptr;
    cocos2d::CCNode* m_baseLabels = nullptr;
    cocos2d::CCDrawNode* m_hoverDraw = nullptr;
    cocos2d::CCDrawNode* m_dragDraw = nullptr;
    cocos2d::CCDrawNode* m_overDraw = nullptr;
    cocos2d::CCNode* m_overLabels = nullptr;
    cocos2d::CCDrawNode* m_toastDraw = nullptr;
    cocos2d::CCLabelBMFont* m_toastLabel = nullptr;

    // Font calibration
    float m_ptPerNativeRegular = 1.f;
    float m_ptPerNativeMedium = 1.f;
    bool m_fontsCalibrated = false;
    float m_lastWinW = 0.f;
    float m_lastWinH = 0.f;
    float m_lastPpp = 0.f;
    float m_lastUiScale = 0.f;
    float m_pulseH = 0.f;

    // State flags
    bool m_open = false;
    bool m_uiLoaded = false;
    bool m_baseDirty = true;
    bool m_overDirty = true;
    bool m_placementsDirty = false;

    // Hits for current frame
    std::vector<BaseHit> m_baseHits;
    std::vector<OverHit> m_overHits;
    std::vector<PanelGeom> m_panelGeoms;
    std::map<std::string, std::vector<const ModuleState*>> m_children;

    // Hover indexes (-1 = none)
    int m_hoverBase = -1;
    int m_hoverOver = -1;
    float m_mouseX = -1.f, m_mouseY = -1.f;
    bool m_mouseValid = false;

    // Filters and search
    bool m_searchFocused = false;
    std::string m_searchQuery;
    bool m_favFilter = false;
    bool m_activeFilter = false;

    // Dropdown menu state. m_openMenu is empty, "pulse", or "cat:<slug>".
    std::string m_openMenu;
    float m_barBottom = 0.f;
    float m_menuX = 0.f, m_menuY = 0.f, m_menuW = 0.f, m_menuH = 0.f;
    float m_resultsX = 0.f, m_resultsY = 0.f, m_resultsW = 0.f, m_resultsH = 0.f;
    bool m_resultsVisible = false;
    float m_menuScroll = 0.f;
    float m_menuMaxScroll = 0.f;

    // Popovers / capture / edit
    PopKind m_popKind = PopKind::None;
    std::string m_popId;
    std::string m_popTitle;
    float m_popX = 0.f, m_popY = 0.f, m_popW = 0.f, m_popH = 0.f;
    float m_anchorX = 0.f, m_anchorY = 0.f, m_anchorW = 0.f, m_anchorH = 0.f;
    bool m_editActive = false;
    std::string m_editModule;
    std::string m_editKey;
    std::string m_editBuffer;
    std::string m_captureModule;
    std::string m_captureKey;

    // Drag state
    enum class DragMode { None, PanelHeader, Slider };
    DragMode m_dragMode = DragMode::None;
    std::string m_dragPanelKey;
    std::string m_dragPanelTitle;
    float m_dragPanelH = 0.f;
    bool m_dragMoved = false;
    float m_dragMouseX = 0.f, m_dragMouseY = 0.f;
    float m_pressX = 0.f, m_pressY = 0.f;
    // Slider drag
    OverAction m_sliderAction = OverAction::None; // SettingSlider, PulseScale (as None+dragKey "__scale"), DimSlider
    std::string m_sliderModule;
    std::string m_sliderKey;
    float m_sliderTrackX = 0.f;
    float m_sliderTrackW = 1.f;
    float m_sliderMin = 0.f;
    float m_sliderMax = 1.f;
    float m_sliderStep = 0.f;
    // Live slider preview shown in the row / popover until release.
    bool m_previewActive = false;
    std::string m_previewModule;
    std::string m_previewKey;
    double m_previewScalar = 0.0;

    // Touch bookkeeping
    bool m_touchActive = false;
    bool m_touchMoved = false;

    // Toast
    std::string m_toastCachedText;
    float m_toastCachedAlpha = -1.f;
};

} // namespace pulse
