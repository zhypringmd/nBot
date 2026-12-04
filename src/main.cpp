
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <imgui-cocos.hpp>
#include "nbot_ui.hpp"

using namespace geode::prelude;

static nbot::State g_state;
static bool g_panelVisible = false;

static void openNBot() {
    g_state.open = true;
    g_panelVisible = true;
    ImGuiCocos::get().setVisible(true);
}

static void closeNBot() {
    g_state.open = true;
    g_panelVisible = false;
    ImGuiCocos::get().setVisible(false);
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

// Windows: TAB toggles the nBot panel.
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

// Android: floating button during gameplay.
#ifdef GEODE_IS_MOBILE
class $modify(NBotPlayLayer, PlayLayer) {
    void onEnter() {
        PlayLayer::onEnter();

        auto sprite = ButtonSprite::create("nB");

        auto button = CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(NBotPlayLayer::onNBot)
        );

        auto menu = CCMenu::create(button, nullptr);
        if (!menu) return;

        auto winSize = CCDirector::get()->getWinSize();

        menu->setPosition(CCPointZero);
        button->setPosition(
            winSize.width - 38.f,
            winSize.height * 0.55f
        );
        button->setScale(0.8f);

        this->addChild(menu, 9999);
    }

    void onNBot(CCObject*) {
        toggleNBot();
    }
};
#endif
