#pragma once
#include "Irc.hpp"
#include <memory>
#include <string>
#include <vector>

namespace gdt {
    enum class ConnState { Off, Connecting, Joining, Connected, Retrying };

    struct TwitchEvent {
        enum class Type { Chat, ClearUser, ClearAll, ClearMessage };
        Type type = Type::Chat;
        ChatMessage chat;    // Type::Chat
        std::string target;  // login (ClearUser) o id del mensaje (ClearMessage)
    };

    struct ClientOptions {
        std::string host = "irc.chat.twitch.tv";
        std::string port = "6667";
        int pingAfterMs = 60000;     // silencio antes de mandar PING
        int dropAfterMs = 90000;     // silencio antes de reconectar
        int firstRetryMs = 1000;
    };

    // Lector anónimo (solo lectura) del chat de Twitch. No usa token ni contraseña.
    // La red corre en un hilo aparte; el juego retira los eventos con poll().
    class TwitchClient {
    public:
        explicit TwitchClient(ClientOptions options = {});
        ~TwitchClient();
        void start(std::string channel);  // el canal ya normalizado
        void stop();                      // no bloquea
        std::vector<TwitchEvent> poll();
        ConnState state() const;
    private:
        struct Session;
        ClientOptions m_options;
        std::shared_ptr<Session> m_session;
    };
}
