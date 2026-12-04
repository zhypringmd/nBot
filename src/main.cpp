
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/ui/OverlayManager.hpp>
#include <imgui-cocos.hpp>
#include "nbot_ui.hpp"
#include <algorithm>

using namespace geode::prelude;

static nbot::State g_state;
static bool g_panelVisible = false;

#ifdef GEODE_IS_MOBILE
static CCNode* g_floatingButton = nullptr;
#endif

static void openNBot() {
    g_state.open = true;
    g_panelVisible = true;
    ImGuiCocos::get().setVisible(true);

#ifdef GEODE_IS_MOBILE
    if (g_floatingButton) g_floatingButton->setVisible(false);
#endif
#ifdef GEODE_IS_WINDOWS
    // GD hides the cursor during gameplay, so show it while the panel is open.
    PlatformToolbox::showCursor();
#endif
}

static void closeNBot() {
    g_state.open = true;
    g_panelVisible = false;
    ImGuiCocos::get().setVisible(false);

#ifdef GEODE_IS_MOBILE
    if (g_floatingButton) g_floatingButton->setVisible(true);
#endif
#ifdef GEODE_IS_WINDOWS
    // Hide the cursor again only if we're in active gameplay and the
    // "Show Cursor" game option (0024) is off.
    auto play = PlayLayer::get();
    if (play && !play->m_isPaused && !play->m_hasCompletedLevel &&
        !GameManager::get()->getGameVariable("0024")) {
        PlatformToolbox::hideCursor();
    }
#endif
}

static void toggleNBot() {
    if (g_panelVisible) {
        closeNBot();
    } else {
        openNBot();
    }
}

$on_mod(Loaded) {
    ImGuiCocos::get()
        .setup([] {})
        .draw([] {
            nbot::Draw(g_state);

            if (!g_state.open) {
                closeNBot();
            }
        });

    ImGuiCocos::get().setVisible(false);
}

// Android: draggable floating button that stays on top of every screen.
#ifdef GEODE_IS_MOBILE
class FloatingButton : public CCLayer {
protected:
    CCPoint m_touchStart;
    CCPoint m_nodeStart;
    CCNode* m_icon = nullptr;
    bool m_dragged = false;

    bool init() override {
        if (!CCLayer::init()) return false;

        auto sprite = ButtonSprite::create("nB");
        sprite->setScale(0.8f);

        // A small node (not a full-screen layer), positioned by its centre.
        auto size = sprite->getScaledContentSize();
        this->ignoreAnchorPointForPosition(false);
        this->setAnchorPoint({ 0.5f, 0.5f });
        this->setContentSize(size);

        sprite->setPosition({ size.width / 2.f, size.height / 2.f });
        this->addChild(sprite);
        m_icon = sprite;

        auto win = CCDirector::get()->getWinSize();
        auto x = Mod::get()->getSavedValue<double>("button-x", win.width - 38.f);
        auto y = Mod::get()->getSavedValue<double>("button-y", win.height * 0.55f);
        this->moveClamped({ static_cast<float>(x), static_cast<float>(y) });

        this->setTouchEnabled(true);
        return true;
    }

    // Priority below normal menus' so the button gets the touch first and
    // swallows it (tapping it during a level won't make you jump).
    void registerWithTouchDispatcher() override {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -500, true);
    }

    void moveClamped(CCPoint pos) {
        auto win = CCDirector::get()->getWinSize();
        auto half = this->getContentSize() / 2.f;
        pos.x = std::clamp(pos.x, half.width, win.width - half.width);
        pos.y = std::clamp(pos.y, half.height, win.height - half.height);
        this->setPosition(pos);
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (!this->isVisible()) return false;

        auto local = this->convertToNodeSpace(touch->getLocation());
        auto size = this->getContentSize();
        if (!CCRect(0.f, 0.f, size.width, size.height).containsPoint(local)) {
            return false;
        }

        m_touchStart = touch->getLocation();
        m_nodeStart = this->getPosition();
        m_dragged = false;
        m_icon->setScale(0.7f);
        return true;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        auto delta = touch->getLocation() - m_touchStart;
        // Ignore tiny finger wobble so a tap still counts as a tap.
        if (!m_dragged && delta.getLength() < 6.f) return;
        m_dragged = true;
        this->moveClamped(m_nodeStart + delta);
    }

    void ccTouchEnded(CCTouch*, CCEvent*) override {
        m_icon->setScale(0.8f);
        if (m_dragged) {
            Mod::get()->setSavedValue<double>("button-x", this->getPositionX());
            Mod::get()->setSavedValue<double>("button-y", this->getPositionY());
        } else {
            openNBot();
        }
    }

    void ccTouchCancelled(CCTouch*, CCEvent*) override {
        m_icon->setScale(0.8f);
    }

public:
    static FloatingButton* create() {
        auto ret = new FloatingButton();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

$on_game(Loaded) {
    if (auto button = FloatingButton::create()) {
        OverlayManager::get()->addChild(button, 100);
        g_floatingButton = button;
    }
}
#endif

// Windows: TAB (rebindable in the mod settings) toggles the nBot panel.
#ifdef GEODE_IS_WINDOWS
$on_game(Loaded) {
    listenForKeybindSettingPresses(
        "toggle-nbot",
        [](Keybind const&, bool down, bool repeat, double) {
            if (down && !repeat) {
                toggleNBot();
            }
        }
    );
}
#endif

// Main-menu button on both platforms.
class $modify(NBotMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;

        auto btn = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("nBot"),
            this,
            menu_selector(NBotMenuLayer::onNBot)
        );

        if (auto menu = this->getChildByID("bottom-menu")) {
            menu->addChild(btn);
            menu->updateLayout();
        }

        return true;
    }

    void onNBot(CCObject*) {
        openNBot();
    }
};
