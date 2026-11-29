#include "Bridge.hpp"
#include "Net.hpp"
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <thread>

namespace gdt::bridge {

std::string encode(std::vector<std::string> const& fields) {
    std::string out;
    for (size_t i = 0; i < fields.size(); ++i) {
        if (i) out += '\t';
        // un campo nunca puede inyectar otro campo u otra línea
        for (char c : fields[i]) out += (c == '\t' || c == '\r' || c == '\n') ? ' ' : c;
    }
    return out;
}

std::vector<std::string> decode(std::string_view line) {
    std::vector<std::string> out;
    while (true) {
        auto tab = line.find('\t');
        out.emplace_back(line.substr(0, tab));
        if (tab == std::string_view::npos) return out;
        line.remove_prefix(tab + 1);
    }
}

namespace {
    constexpr size_t kMaxQueued = 50;
}

struct Client::Session {
    Options options;
    std::atomic<bool> stop{false};
    std::atomic<State> state{State::Connecting};
    std::mutex mutex;
    std::deque<Redeem> incoming;
    std::deque<std::string> outgoing;

    // Devuelve cuánto esperar antes de reintentar
    int runOnce() {
        net::LineSocket s;
        if (!s.connect("127.0.0.1", options.port, stop)) return options.retryMs;
        if (!s.sendLine(encode({"HELLO", options.token, "1", options.channel}))) return options.retryMs;

        using Clock = std::chrono::steady_clock;
        auto lastData = Clock::now();
        auto lastPing = lastData;
        std::vector<std::string> lines;
        while (!stop) {
            lines.clear();
            auto result = s.read(lines, 100);
            if (result == net::LineSocket::Read::Closed) break;
            if (result == net::LineSocket::Read::Data) lastData = Clock::now();
            for (auto& line : lines) {
                auto f = decode(line);
                if (f[0] == "DENY") {
                    state = State::Denied;
                    return options.deniedRetryMs;
                }
                if (f[0] == "OK") state = State::Connected;
                if (f[0] == "REDEEM" && f.size() >= 6 && state == State::Connected) {
                    std::lock_guard lock(mutex);
                    if (incoming.size() < kMaxQueued) incoming.push_back({f[1], f[2], f[3], f[4], f[5]});
                }
            }
            auto now = Clock::now();
            auto ms = [&](Clock::time_point t) {
                return std::chrono::duration_cast<std::chrono::milliseconds>(now - t).count();
            };
            if (ms(lastData) > options.dropAfterMs) break;
            if (ms(lastPing) > options.pingAfterMs) {
                lastPing = now;
                if (!s.sendLine("PING")) break;
            }
            if (state == State::Connected) {
                std::deque<std::string> pending;
                {
                    std::lock_guard lock(mutex);
                    pending.swap(outgoing);
                }
                bool ok = true;
                for (auto& line : pending)
                    if (!(ok = s.sendLine(line))) break;
                if (!ok) break;
            }
        }
        return options.retryMs;
    }

    void run() {
        while (!stop) {
            int delay = this->runOnce();
            if (stop) break;
            if (state != State::Denied) state = State::Connecting;
            for (int waited = 0; waited < delay && !stop; waited += 50)
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        state = State::Off;
    }
};

Client::~Client() { stop(); }

void Client::start(Options options) {
    stop();
    m_session = std::make_shared<Session>();
    m_session->options = std::move(options);
    std::thread([session = m_session] { session->run(); }).detach();
}

void Client::stop() {
    if (m_session) m_session->stop = true;
    m_session.reset();
}

void Client::say(std::string const& text, std::string const& replyTo) {
    if (!m_session || m_session->state != State::Connected) return;
    std::lock_guard lock(m_session->mutex);
    if (m_session->outgoing.size() < kMaxQueued)
        m_session->outgoing.push_back(encode({"SAY", text, replyTo}));
}

std::vector<Redeem> Client::poll() {
    if (!m_session) return {};
    std::lock_guard lock(m_session->mutex);
    std::vector<Redeem> out(m_session->incoming.begin(), m_session->incoming.end());
    m_session->incoming.clear();
    return out;
}

State Client::state() const {
    return m_session ? m_session->state.load() : State::Off;
}

}
