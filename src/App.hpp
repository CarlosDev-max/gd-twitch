#pragma once
#include "core/TwitchClient.hpp"
#include "modules/ChatOverlay.hpp"
#include "modules/Effects.hpp"
#include "modules/Requests.hpp"
#include <array>

namespace gdt {
    // Une la conexión con Twitch y los módulos.
    class App {
    public:
        static App& get();
        void init();
        void tick();
        void shutdown() { m_client.stop(); }
        // Prende o apaga módulos según los ajustes y conecta solo si alguno lo necesita
        void reconcile();
        std::string statusText() const;

        ChatOverlay chat;
        Effects effects;
        Requests requests;
        std::array<Module*, 3> modules() { return {&chat, &effects, &requests}; }
    private:
        TwitchClient m_client;
        std::string m_channel;
        bool m_ready = false;
    };
}
