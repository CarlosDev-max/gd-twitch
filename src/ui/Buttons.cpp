#include "Popups.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

static void addHubButton(CCNode* layer, char const* menuId) {
    auto menu = layer->getChildByID(menuId);
    if (!menu) return log::warn("No se encontro el menu {}", menuId);
    auto sprite = ButtonSprite::create("TTV", .6f);
    auto button = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { gdt::showHub(); });
    button->setID("hub-button"_spr);
    menu->addChild(button);
    menu->updateLayout();
}

class $modify(GDTwitchMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        addHubButton(this, "bottom-menu");
        return true;
    }
};

class $modify(GDTwitchPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        addHubButton(this, "right-button-menu");
    }
};
