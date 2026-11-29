#pragma once
#include <Geode/Geode.hpp>
#include <Geode/ui/Popup.hpp>

namespace gdt::ui {
    // Botones grandes a propósito: en el celular se tocan con el dedo
    inline CCMenuItemSpriteExtra* button(cocos2d::CCNode* menu, char const* text, cocos2d::CCPoint position,
            float scale, geode::Function<void(CCMenuItemSpriteExtra*)> callback) {
        auto item = geode::cocos::CCMenuItemExt::createSpriteExtra(
            ButtonSprite::create(text, scale), std::move(callback));
        item->setPosition(position);
        menu->addChild(item);
        return item;
    }

    inline cocos2d::CCLabelBMFont* label(cocos2d::CCNode* parent, std::string const& text,
            cocos2d::CCPoint position, float scale, float maxWidth,
            char const* font = "bigFont.fnt", float anchorX = .5f) {
        auto node = cocos2d::CCLabelBMFont::create(text.c_str(), font);
        node->setAnchorPoint({anchorX, .5f});
        node->setPosition(position);
        node->limitLabelWidth(maxWidth, scale, .1f);
        parent->addChild(node);
        return node;
    }

    // Menú propio con el origen en la esquina de la ventana
    inline cocos2d::CCMenu* menu(cocos2d::CCNode* parent) {
        auto node = cocos2d::CCMenu::create();
        node->setPosition({0.f, 0.f});
        parent->addChild(node);
        return node;
    }

    template <class T>
    T* createPopup() {
        auto popup = new T();
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
}
