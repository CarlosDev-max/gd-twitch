#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
#else
    #include <cerrno>
    #include <fcntl.h>
    #include <netdb.h>
    #include <sys/select.h>
    #include <sys/socket.h>
    #include <unistd.h>
#endif

#include "TwitchClient.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <random>
#include <thread>

namespace gdt {
namespace {
#ifdef _WIN32
    using Socket = SOCKET;
    constexpr Socket kBadSocket = INVALID_SOCKET;
    void closeSocket(Socket s) { closesocket(s); }
    bool connectPending() { return WSAGetLastError() == WSAEWOULDBLOCK; }
    bool setNonBlocking(Socket s) { u_long on = 1; return ioctlsocket(s, FIONBIO, &on) == 0; }
    bool netInit() { static bool ok = [] { WSADATA d; return WSAStartup(MAKEWORD(2, 2), &d) == 0; }(); return ok; }
#else
    using Socket = int;
    constexpr Socket kBadSocket = -1;
    void closeSocket(Socket s) { close(s); }
    bool connectPending() { return errno == EINPROGRESS; }
    bool setNonBlocking(Socket s) { return fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK) == 0; }
    bool netInit() { return true; }
#endif
#ifdef MSG_NOSIGNAL
    constexpr int kSendFlags = MSG_NOSIGNAL;
#else
    constexpr int kSendFlags = 0;
#endif

    using Clock = std::chrono::steady_clock;
    int64_t msSince(Clock::time_point t) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
    }

    // 1 = listo, 0 = timeout, -1 = error
    int waitSocket(Socket s, bool forWrite, int timeoutMs) {
        fd_set set, errs;
        FD_ZERO(&set); FD_SET(s, &set);
        FD_ZERO(&errs); FD_SET(s, &errs);
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        int r = select(static_cast<int>(s) + 1, forWrite ? nullptr : &set, forWrite ? &set : nullptr, &errs, &tv);
        return r > 0 ? 1 : r;
    }

    constexpr size_t kMaxEvents = 500;
    constexpr size_t kMaxBuffer = 64 * 1024;
}

struct TwitchClient::Session {
    ClientOptions options;
    std::string channel;
    std::atomic<bool> stop{false};
    std::atomic<ConnState> state{ConnState::Connecting};
    std::mutex mutex;
    std::deque<TwitchEvent> events;

    void push(TwitchEvent e) {
        std::lock_guard lock(mutex);
        if (events.size() >= kMaxEvents) events.pop_front();
        events.push_back(std::move(e));
    }

    Socket open() {
        addrinfo hints{}, *list = nullptr;
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        if (getaddrinfo(options.host.c_str(), options.port.c_str(), &hints, &list) != 0) return kBadSocket;
        Socket result = kBadSocket;
        for (auto* a = list; a && !stop && result == kBadSocket; a = a->ai_next) {
            Socket s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (s == kBadSocket) continue;
            bool ok = setNonBlocking(s);
            if (ok && connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) != 0) {
                ok = false;
                if (connectPending()) {
                    for (int waited = 0; waited < 10000 && !stop; waited += 200) {
                        int r = waitSocket(s, true, 200);
                        if (r == 0) continue;
                        int err = 0;
                        socklen_t len = sizeof(err);
                        getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len);
                        ok = r > 0 && err == 0;
                        break;
                    }
                }
            }
            if (ok) result = s;
            else closeSocket(s);
        }
        freeaddrinfo(list);
        return result;
    }

    static bool sendLine(Socket s, std::string line) {
        line += "\r\n";
        size_t sent = 0;
        while (sent < line.size()) {
            if (waitSocket(s, true, 2000) != 1) return false;
            auto n = send(s, line.data() + sent, static_cast<int>(line.size() - sent), kSendFlags);
            if (n <= 0) return false;
            sent += static_cast<size_t>(n);
        }
        return true;
    }

    // Devuelve false cuando hay que cortar y reconectar.
    bool handle(Socket s, std::string_view line, bool& joined) {
        auto msg = parseIrc(line);
        if (!msg) return true;
        if (msg->command == "PING") {
            return sendLine(s, "PONG :" + (msg->params.empty() ? std::string("tmi.twitch.tv") : msg->params.back()));
        }
        if (msg->command == "RECONNECT") return false;
        // 366 = fin de la lista de nombres: el JOIN funcionó
        if (msg->command == "366" || msg->command == "ROOMSTATE") {
            joined = true;
            state = ConnState::Connected;
        } else if (auto chat = toChatMessage(*msg)) {
            push({TwitchEvent::Type::Chat, std::move(*chat), ""});
        } else if (msg->command == "CLEARCHAT") {
            if (msg->params.size() >= 2) push({TwitchEvent::Type::ClearUser, {}, msg->params[1]});
            else push({TwitchEvent::Type::ClearAll, {}, ""});
        } else if (msg->command == "CLEARMSG") {
            push({TwitchEvent::Type::ClearMessage, {}, msg->tag("target-msg-id")});
        }
        return true;
    }

    // Una conexión completa. Devuelve true si llegó a entrar al canal.
    bool runOnce() {
        state = ConnState::Connecting;
        Socket s = open();
        if (s == kBadSocket) return false;
        state = ConnState::Joining;

        std::random_device rd;
        bool joined = false;
        bool alive = sendLine(s, "CAP REQ :twitch.tv/tags twitch.tv/commands")
            && sendLine(s, "NICK justinfan" + std::to_string(10000 + rd() % 80000))
            && sendLine(s, "JOIN #" + channel);

        std::string buffer;
        auto lastData = Clock::now();
        bool pinged = false;
        while (alive && !stop) {
            int ready = waitSocket(s, false, 200);
            if (ready < 0) break;
            if (ready == 0) {
                auto idle = msSince(lastData);
                if (idle > options.dropAfterMs) break;
                if (!pinged && idle > options.pingAfterMs) {
                    pinged = true;
                    alive = sendLine(s, "PING :gdtwitch");
                }
                continue;
            }
            char chunk[4096];
            auto n = recv(s, chunk, static_cast<int>(sizeof(chunk)), 0);
            if (n <= 0) break;
            lastData = Clock::now();
            pinged = false;
            buffer.append(chunk, static_cast<size_t>(n));
            size_t pos;
            while (alive && (pos = buffer.find('\n')) != std::string::npos) {
                alive = handle(s, std::string_view(buffer).substr(0, pos), joined);
                buffer.erase(0, pos + 1);
            }
            if (buffer.size() > kMaxBuffer) break;
        }
        closeSocket(s);
        return joined;
    }

    void run() {
        if (!netInit()) { state = ConnState::Off; return; }
        int delay = options.firstRetryMs;
        while (!stop) {
            if (runOnce()) delay = options.firstRetryMs;
            if (stop) break;
            state = ConnState::Retrying;
            for (int waited = 0; waited < delay && !stop; waited += 50)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            delay = std::min(delay * 2, 30000);
        }
        state = ConnState::Off;
    }
};

TwitchClient::TwitchClient(ClientOptions options) : m_options(std::move(options)) {}
TwitchClient::~TwitchClient() { stop(); }

void TwitchClient::start(std::string channel) {
    stop();
    if (channel.empty()) return;
    m_session = std::make_shared<Session>();
    m_session->options = m_options;
    m_session->channel = std::move(channel);
    // El hilo es dueño de su sesión, así stop() no tiene que esperarlo (y no congela el juego).
    std::thread([session = m_session] { session->run(); }).detach();
}

void TwitchClient::stop() {
    if (m_session) m_session->stop = true;
    m_session.reset();
}

std::vector<TwitchEvent> TwitchClient::poll() {
    if (!m_session) return {};
    std::lock_guard lock(m_session->mutex);
    std::vector<TwitchEvent> out(
        std::make_move_iterator(m_session->events.begin()), std::make_move_iterator(m_session->events.end()));
    m_session->events.clear();
    return out;
}

ConnState TwitchClient::state() const {
    return m_session ? m_session->state.load() : ConnState::Off;
}

}
