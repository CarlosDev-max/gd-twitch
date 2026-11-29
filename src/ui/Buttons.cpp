#include "Popups.hpp"
#include <Geode/Geode.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

// `scale` ajusta el ícono al tamaño de los botones de cada menú
static CCMenuItemSpriteExtra* hubButton(float scale) {
    CCNode* sprite = CCSprite::create("hub-button.png"_spr);
    if (sprite) sprite->setScale(scale);
    else sprite = ButtonSprite::create("TTV", .6f);
    auto button = CCMenuItemExt::createSpriteExtra(sprite, [](auto) { gdt::showHub(); });
    button->setID("hub-button"_spr);
    return button;
}

static void addHubButton(CCNode* layer, char const* menuId, float scale) {
    // Recursivo a propósito: en la pausa, node-ids deja los menús dentro de "main-layer",
    // así que no son hijos directos de la capa
    if (auto menu = layer->getChildByIDRecursive(menuId)) {
        menu->addChild(hubButton(scale));
        menu->updateLayout();
        return;
    }
    // Si el menú no está (otra versión u otro mod), el botón va en uno propio:
    // sin él no hay forma de abrir el panel desde acá
    log::warn("No se encontro el menu {}, se usa uno propio", menuId);
    auto menu = CCMenu::create();
    menu->setID("hub-menu"_spr);
    auto win = CCDirector::get()->getWinSize();
    menu->setPosition({win.width - 30.f, win.height - 30.f});
    menu->addChild(hubButton(scale));
    layer->addChild(menu, 20);
}

class $modify(GDTwitchMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) return false;
        addHubButton(this, "bottom-menu", .95f);
        return true;
    }
};

class $modify(GDTwitchPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        addHubButton(this, "right-button-menu", .75f);
    }
};
