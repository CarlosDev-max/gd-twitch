#include "Popups.hpp"
#include "Common.hpp"
#include "../App.hpp"
#include "../core/Text.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/TextInput.hpp>

using namespace geode::prelude;

namespace gdt {
namespace {

class HubPopup : public Popup {
    CCLabelBMFont* m_status = nullptr;
    TextInput* m_channel = nullptr;

public:
    bool init() override {
        if (!Popup::init(380.f, 280.f)) return false;
        this->setTitle("GD Twitch");
        auto& app = App::get();
        auto menu = ui::menu(m_mainLayer);

        m_channel = TextInput::create(220.f, "tu canal de Twitch", "chatFont.fnt");
        // permite pegar el link completo del canal
        m_channel->setFilter("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./:#@-");
        m_channel->setMaxCharCount(60);
        m_channel->setString(settingString("channel"));
        m_channel->setPosition({140.f, 228.f});
        m_mainLayer->addChild(m_channel);
        ui::button(menu, "Guardar", {315.f, 228.f}, .6f, [this](auto) {
            auto channel = text::normalizeChannel(m_channel->getString());
            if (channel.empty()) {
                Notification::create("Ese canal no es valido", NotificationIcon::Warning)->show();
                return;
            }
            m_channel->setString(channel);
            Mod::get()->setSettingValue<std::string>("channel", channel);
        });

        m_status = ui::label(m_mainLayer, "", {190.f, 202.f}, .35f, 340.f);
        this->refresh(0.f);
        this->schedule(schedule_selector(HubPopup::refresh), .5f);

        float y = 175.f;
        for (auto module : app.modules()) {
            auto key = module->settingKey();
            // isToggled() todavía tiene el valor anterior cuando corre el callback
            auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.75f, [key](CCMenuItemToggler* t) {
                Mod::get()->setSettingValue<bool>(key, !t->isToggled());
            });
            toggle->toggle(settingBool(key));
            toggle->setPosition({95.f, y});
            menu->addChild(toggle);
            ui::label(m_mainLayer, module->title(), {122.f, y}, .48f, 200.f, "bigFont.fnt", 0.f);
            y -= 31.f;
        }

        ui::button(menu, "Cola", {70.f, 72.f}, .7f, [](auto) { showQueue(); });
        ui::button(menu, "Probar", {190.f, 72.f}, .7f, [](auto) { showTests(); });
        ui::button(menu, "Mover chat", {305.f, 72.f}, .6f, [this](auto) {
            this->onClose(nullptr);
            showMoveChat();
        });
        ui::button(menu, "Frenar efectos", {85.f, 30.f}, .55f, [](auto) {
            auto& effects = App::get().effects;
            effects.setPaused(!effects.paused());
        });
#ifdef GEODE_IS_WINDOWS
        ui::button(menu, "App", {215.f, 30.f}, .6f, [](auto) { showAppLink(); });
#else
        // sin app en el celular: el ID de canje se copia desde acá
        ui::button(menu, "ID canje", {215.f, 30.f}, .55f, [](auto) { copyRewardId(); });
#endif
        ui::button(menu, "Ajustes", {310.f, 30.f}, .6f, [](auto) { openSettingsPopup(Mod::get()); });
        return true;
    }

protected:
    void refresh(float) {
        auto status = App::get().statusText();
        if (App::get().appConnected()) status += " + app";
        if (App::get().effects.paused()) status += " - efectos frenados";
        m_status->setString(status.c_str());
        m_status->limitLabelWidth(340.f, .35f, .1f);
    }
};

}

void showHub() {
    if (auto popup = ui::createPopup<HubPopup>()) popup->show();
}

}
