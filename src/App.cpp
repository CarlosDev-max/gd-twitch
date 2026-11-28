#include "App.hpp"
#include "core/Text.hpp"
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/CCScheduler.hpp>

using namespace geode::prelude;

namespace gdt {

App& App::get() {
    // a propósito sin destructor: tiene nodos de cocos que no se pueden liberar al cerrar
    static auto* instance = new App();
    return *instance;
}

void App::init() {
    if (m_ready) return;
    m_ready = true;
    requests.load();
    for (auto module : this->modules()) {
        listenForSettingChanges<bool>(module->settingKey(), [](bool) { App::get().reconcile(); });
    }
    listenForSettingChanges<std::string>("channel", [](std::string) { App::get().reconcile(); });
    listenForAllSettingChanges([](std::string_view key, std::shared_ptr<SettingV3>) {
        if (key.starts_with("chat-")) App::get().chat.markDirty();
    });
    this->reconcile();
}

void App::reconcile() {
    bool needed = false;
    for (auto module : this->modules()) {
        module->sync();
        needed |= module->enabled();
    }
    auto channel = needed ? text::normalizeChannel(settingString("channel")) : "";
    if (channel == m_channel) return;
    if (!m_channel.empty()) chat.onClearAll();
    m_channel = channel;
    channel.empty() ? m_client.stop() : m_client.start(channel);
}

void App::tick() {
    if (!m_ready) return;
    for (auto& event : m_client.poll()) {
        for (auto module : this->modules()) {
            if (!module->enabled()) continue;
            switch (event.type) {
                case TwitchEvent::Type::Chat: module->onChat(event.chat); break;
                case TwitchEvent::Type::ClearUser: module->onClearUser(event.target); break;
                case TwitchEvent::Type::ClearAll: module->onClearAll(); break;
                case TwitchEvent::Type::ClearMessage: module->onClearMessage(event.target); break;
            }
        }
    }
    for (auto module : this->modules())
        if (module->enabled()) module->onTick();
}

std::string App::statusText() const {
    if (text::normalizeChannel(settingString("channel")).empty()) return "Falta configurar el canal";
    switch (m_client.state()) {
        case ConnState::Connecting: return "Conectando...";
        case ConnState::Joining: return "Entrando a #" + m_channel + "...";
        case ConnState::Connected: return "Conectado a #" + m_channel;
        case ConnState::Retrying: return "Sin conexion, reintentando...";
        default: return "Desconectado";
    }
}

}

$on_game(Loaded) {
    gdt::App::get().init();
}

$on_game(Exiting) {
    gdt::App::get().shutdown();
}

class $modify(GDTwitchScheduler, CCScheduler) {
    void update(float dt) {
        CCScheduler::update(dt);
        gdt::App::get().tick();
    }
};
