#include "../src/core/EffectEngine.hpp"
#include "../src/core/RequestQueue.hpp"
#include "../src/core/Text.hpp"
#include "../src/core/TwitchClient.hpp"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace gdt;
static int fails = 0, checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { ++fails; std::printf("FALLA linea %d: %s\n", __LINE__, #x); } } while (0)

static std::string readUntil(int fd, std::string const& needle) {
    std::string got;
    char c;
    while (got.find(needle) == std::string::npos) {
        if (recv(fd, &c, 1, 0) <= 0) break;
        got += c;
    }
    return got;
}
static void sendAll(int fd, std::string const& s) { send(fd, s.data(), s.size(), 0); }

// Servidor IRC falso en localhost: prueba handshake, PING, mensajes partidos y reconexión
static void testClient() {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    socklen_t len = sizeof(addr);
    getsockname(server, reinterpret_cast<sockaddr*>(&addr), &len);
    listen(server, 2);

    ClientOptions o;
    o.host = "127.0.0.1";
    o.port = std::to_string(ntohs(addr.sin_port));
    o.firstRetryMs = 100;
    TwitchClient client(o);
    client.start("canal");

    int a = accept(server, nullptr, nullptr);
    auto hello = readUntil(a, "JOIN #canal\r\n");
    CHECK(hello.find("CAP REQ :twitch.tv/tags twitch.tv/commands\r\n") != std::string::npos);
    CHECK(hello.find("NICK justinfan") != std::string::npos);
    CHECK(hello.find("PASS") == std::string::npos);

    sendAll(a, ":tmi.twitch.tv 366 justinfan1 #canal :End of /NAMES list\r\nPING :tmi.twitch.tv\r\n");
    CHECK(readUntil(a, "PONG :tmi.twitch.tv\r\n").find("PONG") != std::string::npos);
    CHECK(client.state() == ConnState::Connected);

    sendAll(a, "@id=1;display-name=Pepe :pepe!pepe@pepe PRIVMSG #canal :ho");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    sendAll(a, "la\r\n:tmi.twitch.tv CLEARCHAT #canal :pepe\r\n@target-msg-id=1 :tmi.twitch.tv CLEARMSG #canal :hola\r\n:tmi.twitch.tv CLEARCHAT #canal\r\nRECONNECT\r\n");

    int b = accept(server, nullptr, nullptr);  // tiene que volver solo
    CHECK(readUntil(b, "JOIN #canal\r\n").find("JOIN") != std::string::npos);
    auto events = client.poll();
    CHECK(events.size() == 4);
    if (events.size() == 4) {
        CHECK(events[0].chat.text == "hola" && events[0].chat.displayName == "Pepe");
        CHECK(events[1].type == TwitchEvent::Type::ClearUser && events[1].target == "pepe");
        CHECK(events[2].type == TwitchEvent::Type::ClearMessage && events[2].target == "1");
        CHECK(events[3].type == TwitchEvent::Type::ClearAll);
    }

    auto t0 = std::chrono::steady_clock::now();
    client.stop();
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(50));
    CHECK(client.state() == ConnState::Off);
    char c;
    CHECK(recv(b, &c, 1, 0) == 0);  // el hilo cierra el socket
    close(a); close(b); close(server);
}

static void testIdleDrop() {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    socklen_t len = sizeof(addr);
    getsockname(server, reinterpret_cast<sockaddr*>(&addr), &len);
    listen(server, 2);
    ClientOptions o;
    o.host = "127.0.0.1";
    o.port = std::to_string(ntohs(addr.sin_port));
    o.pingAfterMs = 300; o.dropAfterMs = 800; o.firstRetryMs = 100;
    TwitchClient client(o);
    client.start("canal");
    int a = accept(server, nullptr, nullptr);
    CHECK(readUntil(a, "PING :gdtwitch\r\n").find("PING") != std::string::npos);
    int b = accept(server, nullptr, nullptr);  // sin respuesta: reconecta
    CHECK(b >= 0);
    client.stop();
    close(a); close(b); close(server);
}

int main() {
    // Texto
    CHECK(text::toAscii("¡Qué niño! 😀 ¿sí?") == "!Que nino!  ?si?");
    CHECK(text::toAscii("\xF0\x9F") == "");  // UTF-8 cortado
    CHECK(text::normalizeChannel("https://www.twitch.tv/Carlos_1/") == "carlos_1");
    CHECK(text::normalizeChannel(" #Canal ") == "canal");
    CHECK(text::normalizeChannel("a b") == "");
    CHECK(text::normalizeChannel("x\r\nJOIN #otro") == "");

    // IRC
    auto raw = parseIrc("@badges=broadcaster/1;bits=100;color=#FF0000;display-name=A\\sB;id=z;mod=0;subscriber=1;custom-reward-id=abc :ab!ab@ab.tmi.twitch.tv PRIVMSG #c :Cheer100 espejo :)\r\n");
    CHECK(raw.has_value());
    auto chat = toChatMessage(*raw);
    CHECK(chat && chat->login == "ab" && chat->displayName == "A B" && chat->bits == 100);
    CHECK(chat && chat->broadcaster && chat->subscriber && !chat->moderator);
    CHECK(chat && chat->text == "Cheer100 espejo :)" && chat->rewardId == "abc");
    auto me = toChatMessage(*parseIrc(":a!a@a PRIVMSG #c :\x01" "ACTION saluda\x01"));
    CHECK(me && me->text == "saluda");
    CHECK(!parseIrc(""));
    CHECK(!parseIrc("@solo=tags"));

    // Cola
    RequestQueue q;
    RequestRules rules{3, 2};
    CHECK(q.add({128, "a", "A"}, rules) == AddResult::Added);
    CHECK(q.add({128, "b", "B"}, rules) == AddResult::Duplicate);
    CHECK(q.add({129, "a", "A"}, rules) == AddResult::Added);
    CHECK(q.add({130, "a", "A"}, rules) == AddResult::UserLimit);
    CHECK(q.add({131, "b", "B"}, rules) == AddResult::Added);
    CHECK(q.add({132, "c", "C"}, rules) == AddResult::QueueFull);
    q.open = false;
    CHECK(q.add({133, "c", "C"}, rules) == AddResult::Closed);
    RequestQueue copy;
    copy.deserialize(q.serialize() + "basura\nx\ty\tz\n");
    CHECK(copy.items().size() == 3 && copy.items()[2].levelId == 131);
    CHECK(q.removeLastOf("a") && q.items().size() == 2 && q.items()[0].levelId == 128);
    CHECK(q.removeAllOf("b") == 1);
    CHECK(q.take(128) && !q.take(128));
    CHECK(RequestQueue::parseLevelId("10565740") == 10565740);
    CHECK(!RequestQueue::parseLevelId("12") && !RequestQueue::parseLevelId("12a4"));
    CHECK(!RequestQueue::parseLevelId("9999999999") && !RequestQueue::parseLevelId("-123"));

    // Efectos
    EffectRules er;
    er.minBits = 100; er.rewardId = "abc";
    CHECK(readEffectRequest(*chat, er)->effect == Effect::Mirror);
    ChatMessage m; m.login = "u"; m.text = "!fx Voltear";
    auto free = readEffectRequest(m, er);
    CHECK(free && !free->paid && free->effect == Effect::Flip);
    m.text = "hola espejo";
    CHECK(!readEffectRequest(m, er));
    m.bits = 99;
    CHECK(!readEffectRequest(m, er));
    er.allowed[static_cast<size_t>(Effect::Flip)] = false;
    m.text = "!fx flip";
    CHECK(!readEffectRequest(m, er));

    EffectEngine e;
    EffectRules t;  // duración 8, cooldown global 15, por usuario 60
    CHECK(!e.submit({Effect::Flip, "a", "A", false}, t, 0, false));
    CHECK(e.submit({Effect::Flip, "a", "A", false}, t, 0, true));  // t=0 no cuenta como cooldown
    CHECK(!e.submit({Effect::Zoom, "b", "B", false}, t, 5, true));  // global
    CHECK(e.submit({Effect::Zoom, "b", "B", false}, t, 16, true));
    CHECK(!e.submit({Effect::Dark, "a", "A", false}, t, 40, true));  // usuario
    CHECK(!e.submit({Effect::Flip, "p", "P", true}, t, 41, true));   // pago con efecto activo: espera
    CHECK(e.pending() == 1);
    CHECK(!e.tick(4, t));
    auto started = e.tick(5, t);
    CHECK(started && started->login == "p" && e.active(Effect::Flip) && e.pending() == 0);
    e.clearActive();
    CHECK(!e.submit({Effect::Shake, "p", "P", true}, t, 50, false) && e.pending() == 1);
    e.clearActive();
    CHECK(e.pending() == 1);  // terminar un nivel no pierde los pagos
    for (int i = 0; i < 40; ++i) e.submit({Effect::Shake, "p", "P", true}, t, 51, false);
    CHECK(e.pending() == EffectEngine::kMaxPending);
    e.reset();
    CHECK(e.pending() == 0);

    testClient();
    testIdleDrop();
    std::printf("%d comprobaciones, %d fallas\n", checks, fails);
    return fails ? 1 : 0;
}
