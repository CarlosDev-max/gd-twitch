#include "App.hpp"
#include "core/LevelCommands.hpp"
#include "core/Text.hpp"
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/ui/Notification.hpp>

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
    this->loadFilters();
    listenForAllSettingChanges([](std::string_view key, std::shared_ptr<SettingV3>) {
        auto& app = App::get();
        app.loadFilters();
        app.chat.markDirty();
        if (key.starts_with("module-") || key.starts_with("app-") || key == "channel") {
            // en el próximo frame, cuando el valor nuevo ya está guardado
            queueInMainThread([] { App::get().reconcile(); });
        }
    });
    this->reconcile();
}

void App::watchConnection() {
    auto state = m_client.state();
    if (state == m_shownState) return;
    m_shownState = state;
    if (m_channel.empty()) {
        m_wasConnected = false;
        return;
    }
    bool connected = state == ConnState::Connected;
    bool lost = state == ConnState::Retrying && m_wasConnected;
    if (!connected && !lost) return;
    m_wasConnected = connected;
    if (PlayLayer::get()) return;  // nunca tapar el nivel
    Notification::create(connected ? "Chat conectado a #" + m_channel : std::string("Se corto el chat, reintentando"),
        connected ? NotificationIcon::Success : NotificationIcon::Warning, 1.5f)->show();
}

void App::loadFilters() {
    m_filters.hiddenUsers = moderation::parseList(settingString("chat-hidden-users"));
    m_filters.blockedUsers = moderation::parseList(settingString("blocked-users"));
    m_filters.words = moderation::parseList(settingString("blocked-words"));
    m_filters.highlights = moderation::parseList(settingString("chat-highlight-words"));
    m_filters.hideLinks = settingBool("hide-links");
}

void App::reconcile() {
    bool needed = false;
    for (auto module : this->modules()) {
        module->sync();
        needed |= module->enabled();
    }
    auto channel = needed ? text::normalizeChannel(settingString("channel")) : "";
    if (channel != m_channel) {
        if (!m_channel.empty()) chat.onClearAll();
        m_channel = channel;
        channel.empty() ? m_client.stop() : m_client.start(channel);
    }

    auto token = settingString("app-token");
    auto port = std::to_string(settingInt("app-port"));
    std::string key;
    if (settingBool("app-enabled") && !token.empty() && !channel.empty()) key = port + '\n' + token + '\n' + channel;
    if (key == m_bridgeKey) return;
    m_bridgeKey = key;
    if (key.empty()) return m_bridge.stop();
    bridge::Options options;
    options.port = port;
    options.token = token;
    options.channel = channel;
    m_bridge.start(options);
}

void App::dispatchChat(ChatMessage const& msg) {
    if (!msg.broadcaster && moderation::isListedUser(m_filters.blockedUsers, msg.login)) return;
    this->levelCommand(msg);
    this->helpCommand(msg);
    for (auto module : this->modules())
        if (module->enabled()) module->onChat(msg);
}

void App::levelCommand(ChatMessage const& msg) {
    if (!msg.text.starts_with('!') || !this->appConnected() || !settingBool("app-level-commands")) return;
    auto words = text::words(msg.text);
    if (words.empty()) return;

    PlayingLevel playing;
    auto layer = PlayLayer::get();
    auto level = layer ? layer->m_level : nullptr;
    if (level) {
        playing.id = level->m_levelID.value();
        playing.name = text::toAscii(std::string(level->m_levelName));
        playing.creator = text::toAscii(std::string(level->m_creatorName));
        playing.attempts = level->m_attempts.value();
        playing.best = level->m_normalPercent.value();
        playing.platformer = level->isPlatformer();
        playing.requester = requests.queue().requesterOf(playing.id);
    }
    auto answer = levelCommandAnswer(words[0], level ? &playing : nullptr);
    if (!answer) return;
    auto now = std::chrono::steady_clock::now();
    if (now - m_lastLevelAnswer < std::chrono::seconds(8)) return;
    m_lastLevelAnswer = now;
    this->reply("@" + msg.login + " " + *answer, msg.id);
}

void App::helpCommand(ChatMessage const& msg) {
    if (!msg.text.starts_with('!') || !this->appConnected() || !settingBool("app-help-command")) return;
    auto words = text::words(msg.text);
    if (words.empty() || text::lower(words[0]) != "!gd") return;
    auto now = std::chrono::steady_clock::now();
    if (now - m_lastHelp < std::chrono::seconds(15)) return;
    m_lastHelp = now;
    HelpInfo info;
    info.effects = effects.enabled() && !effects.paused() && settingBool("effects-chat-commands");
    info.requests = requests.enabled() && requests.queue().open;
    info.queueInfo = requests.enabled() && settingBool("requests-chat-info");
    info.levelInfo = settingBool("app-level-commands");
    this->reply("@" + msg.login + " " + helpAnswer(info), msg.id);
}

void App::handleRedeem(bridge::Redeem const& redeem) {
    if (moderation::isListedUser(m_filters.blockedUsers, redeem.login)) return;
    auto name = text::toAscii(redeem.displayName);
    if (name.empty()) name = redeem.login;
    auto fail = [&](char const* why) {
        this->reply("@" + redeem.login + " " + why + ", pedile al streamer que te devuelva los puntos", "");
    };

    if (redeem.action == "request") {
        if (!requests.enabled()) return fail("los pedidos estan apagados");
        if (!requests.submit(redeem.login, name, redeem.input, "", true)) fail("el pedido no entro");
        return;
    }
    if (!redeem.action.starts_with("effect:")) return;
    auto wanted = redeem.action.substr(7);
    std::optional<Effect> effect = parseEffect(wanted);
    if (wanted == "viewer") {  // el espectador escribe cuál quiere
        for (auto& word : text::words(redeem.input)) {
            effect = isRandomWord(word) ? effects.randomAllowed() : parseEffect(word);
            if (effect) break;
        }
    }
    if (!effect || !effects.redeem({*effect, redeem.login, name, true})) fail("ese efecto no esta disponible");
}

void App::tick() {
    if (!m_ready) return;
#ifdef GEODE_IS_ANDROID
    // Al volver de segundo plano la conexión suele haber quedado muerta: se reabre en el acto
    auto now = std::chrono::system_clock::now();
    if (m_lastTick.time_since_epoch().count() && now - m_lastTick > std::chrono::seconds(10) && !m_channel.empty())
        m_client.start(m_channel);
    m_lastTick = now;
#endif
    for (auto& event : m_client.poll()) {
        if (event.type == TwitchEvent::Type::Chat) {
            this->dispatchChat(event.chat);
            continue;
        }
        for (auto module : this->modules()) {
            if (!module->enabled()) continue;
            switch (event.type) {
                case TwitchEvent::Type::ClearUser: module->onClearUser(event.target); break;
                case TwitchEvent::Type::ClearAll: module->onClearAll(); break;
                case TwitchEvent::Type::ClearMessage: module->onClearMessage(event.target); break;
                case TwitchEvent::Type::Chat: break;
            }
        }
    }
    this->watchConnection();
    for (auto& redeem : m_bridge.poll()) this->handleRedeem(redeem);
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

std::string App::appStatusText() const {
    if (!settingBool("app-enabled")) return "Apagada";
    if (settingString("app-token").empty()) return "Falta el codigo de vinculacion";
    switch (m_bridge.state()) {
        case bridge::State::Connected: return "Conectada";
        case bridge::State::Connecting: return "Buscando la app... (esta abierta?)";
        case bridge::State::Denied: return "La app rechazo el codigo o el canal";
        default: return "Desconectada";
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
