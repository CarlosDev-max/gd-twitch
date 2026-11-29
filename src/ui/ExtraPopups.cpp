#include "Popups.hpp"
#include "Common.hpp"
#include "../App.hpp"
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

namespace gdt {
namespace {

void notify(char const* text, NotificationIcon icon) {
    Notification::create(text, icon)->show();
}

// Probar cada cosa sin necesitar a nadie en el chat
class TestPopup : public Popup {
public:
    bool init() override {
        if (!Popup::init(360.f, 250.f)) return false;
        this->setTitle("Probar");
        auto menu = ui::menu(m_mainLayer);
        for (size_t i = 0; i < kEffectCount; ++i) {
            auto effect = static_cast<Effect>(i);
            float x = 70.f + (i % 3) * 110.f;
            float y = 190.f - (i / 3) * 36.f;
            ui::button(menu, effectInfo(effect).alias, {x, y}, .55f,
                [effect](auto) { App::get().effects.test(effect); });
        }
        ui::button(menu, "Mensaje de prueba", {100.f, 68.f}, .55f, [](auto) {
            if (!App::get().chat.enabled()) return notify("El chat esta apagado", NotificationIcon::Warning);
            ChatMessage message;
            message.login = message.displayName = "prueba";
            message.moderator = true;
            message.text = "Hola! Este es un mensaje de prueba bastante largo para ver como queda en varias lineas";
            App::get().chat.onChat(message);
        });
        ui::button(menu, "Pedido de prueba", {265.f, 68.f}, .55f, [](auto) {
            if (!App::get().requests.enabled()) return notify("Los pedidos estan apagados", NotificationIcon::Warning);
            bool added = App::get().requests.submit("prueba", "Prueba", "128", "", true);
            notify(added ? "Agregado el nivel 128" : "No entro: ya esta, o la cola esta cerrada",
                   added ? NotificationIcon::Success : NotificationIcon::Warning);
        });
        ui::button(menu, "Frenar / reanudar efectos", {180.f, 28.f}, .55f, [](auto) {
            auto& effects = App::get().effects;
            effects.setPaused(!effects.paused());
        });
        return true;
    }
};

class AppLinkPopup : public Popup {
    CCLabelBMFont* m_status = nullptr;

public:
    bool init() override {
        if (!Popup::init(340.f, 230.f)) return false;
        this->setTitle("App opcional (PC)");
        ui::label(m_mainLayer, "Con la app: respuestas en el chat y canjes sin texto", {170.f, 188.f}, .6f, 310.f, "chatFont.fnt");
        m_status = ui::label(m_mainLayer, "", {170.f, 162.f}, .4f, 310.f);
        this->refresh(0.f);
        this->schedule(schedule_selector(AppLinkPopup::refresh), .5f);

        auto menu = ui::menu(m_mainLayer);
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.7f, [](CCMenuItemToggler* t) {
            // isToggled() todavía tiene el valor anterior cuando corre el callback
            Mod::get()->setSettingValue<bool>("app-enabled", !t->isToggled());
        });
        toggle->toggle(settingBool("app-enabled"));
        toggle->setPosition({100.f, 126.f});
        menu->addChild(toggle);
        ui::label(m_mainLayer, "Usar la app", {125.f, 126.f}, .45f, 150.f, "bigFont.fnt", 0.f);

        ui::button(menu, "Pegar codigo de la app", {170.f, 80.f}, .65f, [](auto) {
            auto code = clipboard::read();
            auto words = std::string_view(code);
            while (!words.empty() && std::isspace(static_cast<unsigned char>(words.back()))) words.remove_suffix(1);
            bool valid = words.size() == 32
                && words.find_first_not_of("0123456789abcdef") == std::string_view::npos;
            if (!valid) return notify("Primero copia el codigo desde la app", NotificationIcon::Warning);
            Mod::get()->setSettingValue<std::string>("app-token", std::string(words));
            Mod::get()->setSettingValue<bool>("app-enabled", true);
            notify("Codigo guardado", NotificationIcon::Success);
        });
        ui::button(menu, "Copiar ID de canje", {170.f, 32.f}, .55f, [](auto) { copyRewardId(); });
        return true;
    }

protected:
    void refresh(float) {
        m_status->setString(App::get().appStatusText().c_str());
        m_status->limitLabelWidth(310.f, .4f, .1f);
    }
};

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

    void onClose(CCObject* sender) override {
        App::get().chat.setMoving(false);
        Popup::onClose(sender);
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        App::get().chat.dragBy(touch->getDelta());
    }
};

}

void copyRewardId() {
    auto const& id = App::get().effects.lastRewardId();
    if (id.empty()) return notify("Sin app: prende Efectos y canjea la recompensa", NotificationIcon::Info);
    clipboard::write(id);
    notify("ID copiado", NotificationIcon::Success);
}

void showTests() {
    if (auto popup = ui::createPopup<TestPopup>()) popup->show();
}
void showAppLink() {
    if (auto popup = ui::createPopup<AppLinkPopup>()) popup->show();
}
void showMoveChat() {
    if (!App::get().chat.enabled()) return notify("Primero prende el chat", NotificationIcon::Warning);
    if (auto popup = ui::createPopup<MoveChatPopup>()) popup->show();
}

}
