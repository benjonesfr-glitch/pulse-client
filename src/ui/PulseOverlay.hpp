#pragma once

#include <Geode/Geode.hpp>

#include <string>
#include <vector>

namespace pulse {

class PulseClient;

// Single in-game overlay: HUD labels, toast notifications, and the paged PULSE
// control panel (module list, per-module settings, session statistics).
// One instance lives for the process lifetime and is re-parented onto each new
// running scene so state survives level transitions.
class PulseOverlay : public cocos2d::CCLayer, public cocos2d::TextInputDelegate {
public:
    static PulseOverlay* shared();

    void onAttachedToScene();
    void setPanelVisible(bool open);
    void applyTheme();
    void markDirty();

    // CCLayer / CCNode
    bool init() override;
    void update(float dt) override;
    void registerWithTouchDispatcher() override;
    bool ccTouchBegan(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchMoved(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchEnded(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;
    void ccTouchCancelled(cocos2d::CCTouch* touch, cocos2d::CCEvent* event) override;

    // TextInputDelegate
    void textChanged(cocos2d::CCTextInputNode* node) override;
    void textInputClosed(cocos2d::CCTextInputNode* node) override;
    void textInputReturn(cocos2d::CCTextInputNode* node) override;

    PulseOverlay();
    ~PulseOverlay() override;

private:
    enum class View : std::uint8_t { Modules, Settings, Stats };

    void buildChrome();
    void rebuildContent();
    void rebuildModuleRows();
    void rebuildSettings();
    void rebuildStats();
    void updateHud();
    void updateToast(float dt);
    void cycleCategory(int direction);
    void cyclePage(int direction);
    void openSettings(const std::string& moduleId);
    void closeSettings();

    cocos2d::CCLabelBMFont* makeLabel(const char* text, const char* font, float scale);
    cocos2d::CCMenuItemSpriteExtra* makeTextButton(cocos2d::CCMenu* menu, const std::string& text,
                                                   cocos2d::SEL_MenuHandler handler, int tag,
                                                   cocos2d::CCPoint position, float scale,
                                                   cocos2d::ccColor3B color);
    cocos2d::CCMenuItemSpriteExtra* makeSmallButton(cocos2d::CCMenu* menu, const std::string& text,
                                                    cocos2d::SEL_MenuHandler handler, int tag,
                                                    cocos2d::CCPoint position, float scale,
                                                    cocos2d::ccColor3B color);

    // Menu callbacks
    void onClose(cocos2d::CCObject* sender);
    void onCategoryPrev(cocos2d::CCObject* sender);
    void onCategoryNext(cocos2d::CCObject* sender);
    void onPagePrev(cocos2d::CCObject* sender);
    void onPageNext(cocos2d::CCObject* sender);
    void onRowToggle(cocos2d::CCObject* sender);
    void onRowSettings(cocos2d::CCObject* sender);
    void onSettingsBack(cocos2d::CCObject* sender);
    void onSettingAdjust(cocos2d::CCObject* sender); // tag = index*2 + direction
    void onTheme(cocos2d::CCObject* sender);
    void onStats(cocos2d::CCObject* sender);
    void onResetDefaults(cocos2d::CCObject* sender);

    PulseClient* m_client = nullptr;

    // Root nodes
    cocos2d::CCNode* m_hudRoot = nullptr;
    cocos2d::CCLabelBMFont* m_hudLabel = nullptr;
    cocos2d::CCLayerColor* m_hudBg = nullptr;
    cocos2d::CCLabelBMFont* m_toastLabel = nullptr;

    cocos2d::CCNode* m_panelRoot = nullptr;
    cocos2d::CCLayerColor* m_dim = nullptr;
    cocos2d::CCLayerColor* m_panelBg = nullptr;
    cocos2d::CCNode* m_chrome = nullptr;
    cocos2d::CCNode* m_content = nullptr;
    cocos2d::CCLabelBMFont* m_categoryLabel = nullptr;
    cocos2d::CCLabelBMFont* m_statusLabel = nullptr;
    cocos2d::CCLabelBMFont* m_pageLabel = nullptr;
    cocos2d::CCTextInputNode* m_searchInput = nullptr;

    // Layout
    cocos2d::CCPoint m_panelOrigin{0.f, 0.f};
    float m_panelWidth = 460.f;
    float m_panelHeight = 300.f;
    float m_winWidth = 480.f;
    float m_winHeight = 320.f;

    // State
    bool m_panelOpen = false;
    View m_view = View::Modules;
    int m_categoryIndex = 0; // index into m_categories (0 = All)
    std::vector<int> m_categories;
    std::string m_searchQuery;
    std::vector<std::string> m_filtered;
    int m_page = 0;
    int m_pageCount = 1;
    std::string m_settingsModule;
    bool m_contentDirty = true;
    bool m_chromeDirty = true;

    // HUD cache
    double m_hudTimer = 0.0;
    float m_lastHudScale = -1.f;
    std::string m_lastHudPosition;
    std::string m_lastToast;
    std::uint8_t m_themeR = 98, m_themeG = 138, m_themeB = 255;
    float m_autoCloseKeyboardGuard = 0.f;

    static constexpr int kRowsPerPage = 6;
};

} // namespace pulse
