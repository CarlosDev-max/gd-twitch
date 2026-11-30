#pragma once
#include "core/Bridge.hpp"
#include "core/Moderation.hpp"
#include "core/TwitchClient.hpp"
#include "modules/ChatOverlay.hpp"
#include "modules/Effects.hpp"
#include "modules/Requests.hpp"
#include <array>
#include <chrono>

namespace gdt {
    struct Filters {
        std::vector<std::string> hiddenUsers;   // no se muestran en pantalla (bots)
        std::vector<std::string> blockedUsers;  // ignorados por todos los módulos
        std::vector<std::string> words;
        std::vector<std::string> highlights;    // mensajes que se destacan en pantalla
        bool hideLinks = true;
    };

    // Une las conexiones (Twitch y la app opcional) con los módulos.
    class App {
    public:
        static App& get();
        void init();
        void tick();
        void shutdown() { m_client.stop(); m_bridge.stop(); }
        // Prende o apaga módulos según los ajustes y conecta solo lo que haga falta
        void reconcile();
        std::string statusText() const;
        std::string appStatusText() const;
        bool appConnected() const { return m_bridge.state() == bridge::State::Connected; }
        // Responde en el chat a través de la app. Sin app no hace nada.
        void reply(std::string const& text, std::string const& replyTo) { m_bridge.say(text, replyTo); }
        // Mensaje falso para el panel de pruebas
        void simulate(ChatMessage const& msg) { this->dispatchChat(msg); }
        Filters const& filters() const { return m_filters; }
        // Canal al que está conectado; vacío si no hay conexión
        std::string const& channel() const { return m_channel; }

        ChatOverlay chat;
        Effects effects;
        Requests requests;
        std::array<Module*, 3> modules() { return {&chat, &effects, &requests}; }
    private:
        void loadFilters();
        void dispatchChat(ChatMessage const& msg);
        void levelCommand(ChatMessage const& msg);
        void helpCommand(ChatMessage const& msg);
        std::chrono::steady_clock::time_point m_lastHelp{};
        // Avisa cuando se conecta o se corta, siempre fuera de los niveles
        void watchConnection();
        ConnState m_shownState = ConnState::Off;
        bool m_wasConnected = false;
        void handleRedeem(bridge::Redeem const& redeem);
        TwitchClient m_client;
        bridge::Client m_bridge;
        Filters m_filters;
        std::string m_channel;
        std::string m_bridgeKey;
        std::chrono::system_clock::time_point m_lastTick{};
        std::chrono::steady_clock::time_point m_lastLevelAnswer{};
        bool m_ready = false;
    };
}
