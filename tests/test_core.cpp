#include "../src/core/Step.hpp"
#include "../src/core/Irc.hpp"
#include "../src/core/LevelCommands.hpp"
#include "../src/core/Bridge.hpp"
#include "../src/core/EffectEngine.hpp"
#include "../src/core/Layout.hpp"
#include "../src/core/LevelData.hpp"
#include "../src/core/Moderation.hpp"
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

static void testBridge() {
    int server = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr));
    socklen_t len = sizeof(addr);
    getsockname(server, reinterpret_cast<sockaddr*>(&addr), &len);
    listen(server, 2);

    bridge::Options o;
    o.port = std::to_string(ntohs(addr.sin_port));
    o.token = "abc123"; o.channel = "canal";
    o.retryMs = 100; o.deniedRetryMs = 200;
    bridge::Client client;
    client.start(o);
    int a = accept(server, nullptr, nullptr);
    CHECK(readUntil(a, "\r\n") == "HELLO\tabc123\t1\tcanal\r\n");
    // antes del OK no se acepta ni se manda nada
    sendAll(a, "REDEEM\t0\tx\tX\trequest\t128\n");
    client.say("no debe salir");
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    CHECK(client.poll().empty());
    sendAll(a, "OK\nREDEEM\t1\tpepe\tPepe\teffect:mirror\thola\nREDEEM\tcorto\n");
    for (int i = 0; i < 50 && client.state() != bridge::State::Connected; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    auto redeems = client.poll();
    CHECK(redeems.size() == 1 && redeems[0].action == "effect:mirror" && redeems[0].login == "pepe");
    client.say("@pepe listo\nSAY\tinyectado", "id1");
    CHECK(readUntil(a, "\r\n") == "SAY\t@pepe listo SAY inyectado\tid1\r\n");
    close(a);  // la app se cierra: el mod reintenta
    int b = accept(server, nullptr, nullptr);
    CHECK(readUntil(b, "\r\n").starts_with("HELLO"));
    sendAll(b, "DENY\n");
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    CHECK(client.state() == bridge::State::Denied);
    int c = accept(server, nullptr, nullptr);
    CHECK(c >= 0);
    client.stop();
    CHECK(client.state() == bridge::State::Off);
    close(b); close(c); close(server);
}

static void testNewCore() {
    using namespace moderation;
    auto words = parseList(" Ano, dos PALABRAS ,, ñoqui");
    CHECK(words.size() == 3 && words[1] == "dos palabras" && words[2] == "noqui");
    CHECK(containsBlocked(words, "¡ANO!") && !containsBlocked(words, "mano anotar"));
    CHECK(containsBlocked(words, "son dos, palabras") && containsBlocked(words, "Ñoqui"));
    CHECK(isListedUser(parseList("Bot_1,otro"), "bot_1") && !isListedUser(parseList("bot_1"), "bot"));
    CHECK(containsLink("mira https://x.y") && containsLink("entra a discord.gg/abc") && containsLink("pagina.com.ar!"));
    CHECK(!containsLink("hola... que tal") && !containsLink("version 2.2091") && !containsLink("fin.Bueno"));

    // 10 caracteres por línea
    auto fits = [](size_t, std::string const& s) { return s.size() <= 10; };
    CHECK((layout::wrap("hola que tal todo bien", 3, fits) == std::vector<std::string>{"hola que", "tal todo", "bien"}));
    CHECK((layout::wrap("hola que tal todo bien", 2, fits) == std::vector<std::string>{"hola que", "tal tod..."}));
    CHECK((layout::wrap("abcdefghijklmno", 3, fits) == std::vector<std::string>{"abcdefghij", "klmno"}));
    CHECK(layout::wrap("   ", 3, fits).empty() && layout::wrap("hola", 0, fits).empty());
    CHECK(layout::wrap("xx", 2, [](size_t, std::string const&) { return false; }).size() == 2);  // no se cuelga
    auto p = layout::place(500, 300, 100, 50, 10, 1, 1);
    CHECK(p.x == 390 && p.y == 240);
    auto f = layout::fraction(500, 300, 100, 50, 10, {200, 125});
    auto back = layout::place(500, 300, 100, 50, 10, f.x, f.y);
    CHECK(back.x > 199.9f && back.x < 200.1f && back.y > 124.9f && back.y < 125.1f);
    CHECK(layout::place(50, 50, 100, 100, 5, 1, 1).x == 5);

    std::string body = "1:10565740:2:Bloodbath:6:503085:8:10:9:50:17:1:43:6:18:10|1:128:2:Level:6:1:8:10:9:20:17::25::43::18:2"
                       "#503085:Riot:37415|1:Otro:2#songs#2:0:10#hash";
    auto bb = parseLevelSearch(body, 10565740);
    CHECK(bb && bb->name == "Bloodbath" && bb->creator == "Riot" && bb->difficulty == "Extreme Demon" && bb->extreme && bb->stars == 10);
    auto small = parseLevelSearch(body, 128);
    CHECK(small && small->difficulty == "Normal" && !small->demon && small->creator == "Otro");
    CHECK(!parseLevelSearch(body, 999) && !parseLevelSearch("-1", 128) && !parseLevelSearch("", 128));

    // AREDL y EDEL en los extremes: cada dato puede faltar
    CHECK(extremeRank(873, 61.0, false) == "AREDL #873 - EDEL 61");
    CHECK(extremeRank(4, 28.63636364, false) == "AREDL #4 - EDEL 29");
    CHECK(extremeRank(1, 80.0, true) == "AREDL #1 - EDEL 80 (pendiente)");
    CHECK(extremeRank(15, std::nullopt, true) == "AREDL #15");
    CHECK(extremeRank(std::nullopt, 94.55, false) == "EDEL 95");
    CHECK(extremeRank(std::nullopt, std::nullopt, false).empty());
    CHECK(extremeRank(0, -1.0, false).empty() && extremeRank(7, 500.0, false) == "AREDL #7");

    // resumen de un nivel
    LevelData summary;
    summary.difficulty = "Hard Demon";
    CHECK(levelSummary(summary) == "Hard Demon (sin rate)");
    summary.stars = 10;
    summary.length = "XL";
    summary.rating = "Epic";
    CHECK(levelSummary(summary) == "Hard Demon 10* - XL - Epic");

    // filtros por datos del nivel
    LevelRequest filtered{128, "a", "A"};
    filtered.unrated = filtered.platformer = true;
    CHECK(!filterReason(filtered, {true, false}));  // sin datos todavía no se decide
    filtered.info = InfoState::Ready;
    CHECK(filterReason(filtered, {true, true}) && filterReason(filtered, {false, false}));
    CHECK(!filterReason(filtered, {false, true}));

    // niveles ya jugados
    RequestQueue played;
    played.markPlayed(128);
    CHECK(played.add({128, "a", "A"}, {50, 2, true}) == AddResult::Played);
    CHECK(played.add({128, "a", "A"}, {50, 2, false}) == AddResult::Added);

    // los canjes pasan delante
    RequestQueue priority;
    RequestRules paidRules{50, 0, false, true};
    LevelRequest paidOne{300, "p", "P"}, paidTwo{400, "q", "Q"};
    paidOne.paid = paidTwo.paid = true;
    priority.add({100, "a", "A"}, paidRules);
    priority.add(paidOne, paidRules);
    priority.add({200, "b", "B"}, paidRules);
    priority.add(paidTwo, paidRules);
    CHECK(priority.position(300) == 1 && priority.position(400) == 2 && priority.position(100) == 3);
    CHECK(priority.position(999) == 0);
    RequestQueue reloaded;
    reloaded.deserialize(priority.serialize());
    CHECK(reloaded.items().size() == 4 && reloaded.items()[0].paid && !reloaded.items()[3].paid);

    CHECK(reloaded.moveToBack(300) && reloaded.position(300) == 4 && !reloaded.moveToBack(999));

    RequestQueue exported;
    exported.add({128, "a", "Ana"}, {});
    CHECK(exported.exportText() == "1. 128 (pidio Ana)\n");

    CHECK(exported.summary(3) == "cola abierta con 1. Siguen: 128");
    CHECK(exported.positionsOf("a") == "tus pedidos: 128 en el lugar 1");
    CHECK(exported.positionsOf("z") == "no tenes pedidos en la cola");

    // !nivel e !intentos
    PlayingLevel playing{128, "Stereo Madness", "RobTop", 42, 87, false};
    CHECK(levelCommandAnswer("!NIVEL", &playing) == "es Stereo Madness de RobTop (ID 128)");
    CHECK(levelCommandAnswer("!intentos", &playing) == "van 42 intentos en Stereo Madness, el mejor llego a 87%");
    CHECK(!levelCommandAnswer("!req", &playing) && levelCommandAnswer("!level", nullptr));
    playing.id = 0;
    CHECK(levelCommandAnswer("!nivel", &playing) == "es un nivel propio");

    CHECK(text::squeeze("siiiiiiIIIii!!!!!!!!", 4) == "siiii!!!!");
    CHECK(text::squeeze("1000000000", 4) == "1000000000" && text::squeeze("", 4).empty());

    CHECK(text::mentions("hola @CarlosDev!", "carlosdev") && text::mentions("@carlosdev", "CarlosDev"));
    CHECK(!text::mentions("@carlosdev_2 hola", "carlosdev") && !text::mentions("carlosdev", "carlosdev"));
    CHECK(!text::mentions("@alguien", ""));

    auto first = toChatMessage(*parseIrc("@first-msg=1 :nuevo!nuevo@x PRIVMSG #canal :hola"));
    CHECK(first && first->firstMessage);

    auto wild = moderation::parseList("spam*, ano ,*");
    CHECK(wild.size() == 2 && moderation::containsBlocked(wild, "que spammer"));
    CHECK(!moderation::containsBlocked(wild, "antispam") && !moderation::containsBlocked(wild, "mano"));

    EffectEngine crowded;
    EffectRules one;
    one.maxActive = 1;
    one.globalCooldown = one.userCooldown = 0;
    CHECK(crowded.submit({Effect::Flip, "a", "A", false}, one, 0, true));
    CHECK(!crowded.submit({Effect::Zoom, "b", "B", false}, one, 1, true));  // cupo lleno
    CHECK(!crowded.submit({Effect::Zoom, "p", "P", true}, one, 2, true) && crowded.pending() == 1);
    CHECK(!crowded.tick(1, one) && crowded.tick(20, one) && crowded.activeCount() == 1);

    CHECK(crowded.activatedBy(Effect::Zoom) == "P");

    EffectRules lottery;
    lottery.allowed = {};
    CHECK(!pickAllowed(lottery, 3));
    lottery.allowed[static_cast<size_t>(Effect::Zoom)] = true;
    CHECK(pickAllowed(lottery, 12345) == Effect::Zoom && isRandomWord("AZAR") && !isRandomWord("zoom"));

    CHECK(allowedNames(lottery) == "zoom");

    CHECK(parseEffect("mareo") == Effect::Wave && parseEffect("!wave") == Effect::Wave);

    CHECK(RequestQueue::findLevelId("#128") == 128 && RequestQueue::findLevelId("juga el 128, porfa") == 128);
    CHECK(!RequestQueue::findLevelId("128 o 129") && !RequestQueue::findLevelId("hola") && !RequestQueue::findLevelId(""));

    // !reqtop
    {
        RequestQueue q;
        q.add({111, "a", "A"}, {});
        q.add({222, "b", "B"}, {});
        CHECK(q.moveToFront(222));
        CHECK(q.position(222) == 1 && q.position(111) == 2);
        CHECK(!q.moveToFront(999));
    }

    // !cambiar
    {
        RequestQueue q;
        q.add({111, "a", "A"}, {});
        q.add({222, "b", "B"}, {});
        CHECK(!q.swapLast("c", 333, {}));
        CHECK(q.swapLast("a", 222, {}) == AddResult::Duplicate);
        CHECK(q.swapLast("a", 333, {}) == AddResult::Added);
        CHECK(q.position(333) == 1 && q.items().size() == 2);
        CHECK(q.position(111) == 0);
    }

    // filtro de largo
    {
        LevelRequest r{111, "a", "A"};
        r.info = InfoState::Ready;
        r.lengthIndex = 4;
        LevelFilter filter;
        CHECK(!filterReason(r, filter));
        filter.maxLength = 3;
        CHECK(filterReason(r, filter));
        r.lengthIndex = 5;
        r.platformer = true;
        CHECK(!filterReason(r, filter));
    }

    // gritos
    CHECK(text::calmCaps("ESTO ES UN GRITO") == "esto es un grito");
    CHECK(text::calmCaps("GG EZ") == "GG EZ");
    CHECK(text::calmCaps("Hola Gente Linda de GD") == "Hola Gente Linda de GD");

    // quién pidió el nivel que se está jugando
    {
        RequestQueue q;
        q.markPlayed(128, "Fulano");
        CHECK(q.requesterOf(128) == "Fulano" && q.requesterOf(129).empty());
        PlayingLevel mine{128, "Stereo Madness", "RobTop", 1, 0, false, "Fulano"};
        CHECK(levelCommandAnswer("!nivel", &mine) == "es Stereo Madness de RobTop (ID 128), lo pidio Fulano");
    }

    // !gd
    CHECK(helpAnswer({}) == "ahora no hay comandos disponibles");
    CHECK(helpAnswer({true, true, false, false}) == "efectos: !fx lista | pedir un nivel: !req ID");

    // flechas de la configuración
    CHECK(stepValue(1, 5, 1, 200, 1) == 5 && stepValue(5, 5, 1, 200, 1) == 10);
    CHECK(stepValue(5, 5, 1, 200, -1) == 1 && stepValue(200, 5, 1, 200, 1) == 200);
    CHECK(stepValue(7, 5, 0, 60, -1) == 5 && stepValue(0, 5, 0, 60, -1) == 0);
    double scale = 1.0;
    for (int i = 0; i < 10; ++i) scale = stepValue(scale, .1, .5, 2.0, 1);
    CHECK(scale > 1.999 && scale <= 2.0);
    for (int i = 0; i < 15; ++i) scale = stepValue(scale, .1, .5, 2.0, -1);
    CHECK(scale > .499 && scale < .501);

    RequestQueue q;
    q.add({128, "a", "A"}, {});
    q.find(128)->info = InfoState::Ready;
    q.find(128)->name = "Con\ttab";
    q.find(128)->rank = "GDDL 20";
    RequestQueue r;
    r.deserialize(q.serialize() + "129\tb\tB\n");  // la segunda línea es formato v0.1
    CHECK(r.items().size() == 2 && r.items()[0].name == "Con tab" && r.items()[0].rank == "GDDL 20");
    CHECK(r.items()[0].info == InfoState::Ready && r.items()[1].info == InfoState::Pending);
    r.block(128);
    CHECK(r.items().size() == 1 && r.add({128, "c", "C"}, {}) == AddResult::Blocked);
    RequestQueue s2;
    s2.deserializeBlocked(r.serializeBlocked() + "x,12,");
    CHECK(s2.blocked().size() == 1 && s2.blocked().contains(128));
    RequestRules unlimited{50, 0};
    CHECK(s2.add({500, "a", "A"}, unlimited) == AddResult::Added && s2.add({501, "a", "A"}, unlimited) == AddResult::Added);

    EffectEngine e;
    EffectRules t;
    CHECK(e.force(Effect::Dark, 5) && e.remaining(Effect::Dark) == 5);
    e.setPaused(true);
    CHECK(!e.active(Effect::Dark) && !e.force(Effect::Dark, 5));
    CHECK(!e.submit({Effect::Flip, "a", "A", false}, t, 100, true));
    CHECK(!e.submit({Effect::Flip, "a", "A", true}, t, 100, true) && e.pending() == 1);
    CHECK(!e.tick(1, t) && e.pending() == 1);
    e.reset();
    CHECK(e.paused());
    e.setPaused(false);
    CHECK(e.submit({Effect::Flip, "a", "A", true}, t, 101, true));

    auto vip = toChatMessage(*parseIrc("@badges=vip/1 :v!v@v PRIVMSG #c :hola"));
    CHECK(vip && vip->vip && !vip->moderator);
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

    testNewCore();
    testClient();
    testIdleDrop();
    testBridge();
    std::printf("%d comprobaciones, %d fallas\n", checks, fails);
    return fails ? 1 : 0;
}
