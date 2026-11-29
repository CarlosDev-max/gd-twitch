#include "Popups.hpp"
#include "Common.hpp"
#include "../App.hpp"
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

namespace gdt {
namespace {

// Se arrastra en cualquier parte de la pantalla (dedo o mouse) y el chat acompaña
class MoveChatPopup : public Popup {
public:
    bool init() override {
        if (!Popup::init(260.f, 110.f)) return false;
        this->setTitle("Mover el chat");
        this->setOpacity(40);
        ui::label(m_mainLayer, "Arrastra en cualquier parte", {130.f, 62.f}, .6f, 230.f, "chatFont.fnt");
        auto menu = ui::menu(m_mainLayer);
        ui::button(menu, "Listo", {130.f, 28.f}, .65f, [this](auto) { this->onClose(nullptr); });
        // el cartel va abajo para no tapar el centro
        m_mainLayer->setPositionY(m_mainLayer->getPositionY() - 70.f);
        App::get().chat.setMoving(true);
        return true;
    }

    // al terminar se vuelve a la configuración, donde estaba
    void onClose(CCObject* sender) override {
        App::get().chat.setMoving(false);
        Popup::onClose(sender);
        showHub();
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        App::get().chat.dragBy(touch->getDelta());
    }
};

}

void showMoveChat() {
    if (auto popup = ui::createPopup<MoveChatPopup>()) popup->show();
}

}
