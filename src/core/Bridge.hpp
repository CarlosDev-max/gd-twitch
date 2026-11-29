#pragma once
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// Puente con la app opcional, por TCP en 127.0.0.1. El mod es el cliente.
// Una línea por mensaje, campos separados por tabulador:
//   mod -> app:  HELLO <código> 1 <canal>
//                SAY <texto> <id del mensaje al que responde, o vacío>
//                PING
//   app -> mod:  OK | DENY | PONG
//                REDEEM <id> <login> <nombre> <acción> <texto>
//                  acción: "request" o "effect:<nombre>"
namespace gdt::bridge {
    std::string encode(std::vector<std::string> const& fields);
    std::vector<std::string> decode(std::string_view line);

    struct Redeem {
        std::string id, login, displayName, action, input;
    };

    enum class State { Off, Connecting, Connected, Denied };

    struct Options {
        std::string port = "47832";
        std::string token;
        std::string channel;
        int retryMs = 3000;
        int deniedRetryMs = 30000;
        int pingAfterMs = 10000;
        int dropAfterMs = 25000;
    };

    class Client {
    public:
        ~Client();
        void start(Options options);
        void stop();  // no bloquea
        // Solo sale si la app aceptó el código; si no, se descarta
        void say(std::string const& text, std::string const& replyTo = "");
        std::vector<Redeem> poll();
        State state() const;
    private:
        struct Session;
        std::shared_ptr<Session> m_session;
    };
}
