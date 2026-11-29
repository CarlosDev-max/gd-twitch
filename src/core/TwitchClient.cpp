#include "TwitchClient.hpp"
#include "Net.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <random>
#include <thread>

namespace gdt {
namespace {
    using Clock = std::chrono::steady_clock;
    int64_t msSince(Clock::time_point t) {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
    }
    constexpr size_t kMaxEvents = 500;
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

    // Devuelve false cuando hay que cortar y reconectar.
    bool handle(net::LineSocket& s, std::string const& line, bool& joined) {
        auto msg = parseIrc(line);
        if (!msg) return true;
        if (msg->command == "PING") {
            return s.sendLine("PONG :" + (msg->params.empty() ? std::string("tmi.twitch.tv") : msg->params.back()));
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
        net::LineSocket s;
        if (!s.connect(options.host, options.port, stop)) return false;
        state = ConnState::Joining;

        std::random_device rd;
        bool joined = false;
        bool alive = s.sendLine("CAP REQ :twitch.tv/tags twitch.tv/commands")
            && s.sendLine("NICK justinfan" + std::to_string(10000 + rd() % 80000))
            && s.sendLine("JOIN #" + channel);

        std::vector<std::string> lines;
        auto lastData = Clock::now();
        bool pinged = false;
        while (alive && !stop) {
            lines.clear();
            auto result = s.read(lines, 200);
            if (result == net::LineSocket::Read::Timeout) {
                auto idle = msSince(lastData);
                if (idle > options.dropAfterMs) break;
                if (!pinged && idle > options.pingAfterMs) {
                    pinged = true;
                    alive = s.sendLine("PING :gdtwitch");
                }
                continue;
            }
            if (result == net::LineSocket::Read::Closed) break;
            lastData = Clock::now();
            pinged = false;
            for (auto& line : lines)
                if (!(alive = this->handle(s, line, joined))) break;
        }
        return joined;
    }

    void run() {
        int delay = options.firstRetryMs;
        while (!stop) {
            if (this->runOnce()) delay = options.firstRetryMs;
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
