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

#include "Net.hpp"
#include <chrono>

namespace gdt::net {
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

    // 1 = listo, 0 = timeout, -1 = error
    int waitSocket(Socket s, bool forWrite, int timeoutMs) {
        fd_set set, errs;
        FD_ZERO(&set); FD_SET(s, &set);
        FD_ZERO(&errs); FD_SET(s, &errs);
        timeval tv{timeoutMs / 1000, (timeoutMs % 1000) * 1000};
        int r = select(static_cast<int>(s) + 1, forWrite ? nullptr : &set, forWrite ? &set : nullptr, &errs, &tv);
        return r > 0 ? 1 : r;
    }
    constexpr size_t kMaxBuffer = 64 * 1024;
}

struct LineSocket::Impl {
    Socket socket = kBadSocket;
    std::string buffer;
};

LineSocket::LineSocket() : m_impl(std::make_unique<Impl>()) {}
LineSocket::~LineSocket() { this->close(); }

void LineSocket::close() {
    if (m_impl->socket != kBadSocket) closeSocket(m_impl->socket);
    m_impl->socket = kBadSocket;
    m_impl->buffer.clear();
}

bool LineSocket::connect(std::string const& host, std::string const& port, std::atomic<bool> const& stop) {
    this->close();
    if (!netInit()) return false;
    addrinfo hints{}, *list = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &list) != 0) return false;
    for (auto* a = list; a && !stop && m_impl->socket == kBadSocket; a = a->ai_next) {
        Socket s = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == kBadSocket) continue;
        bool ok = setNonBlocking(s);
        if (ok && ::connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) != 0) {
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
        if (ok) m_impl->socket = s;
        else closeSocket(s);
    }
    freeaddrinfo(list);
    return m_impl->socket != kBadSocket;
}

bool LineSocket::sendLine(std::string line) {
    if (m_impl->socket == kBadSocket) return false;
    line += "\r\n";
    size_t sent = 0;
    while (sent < line.size()) {
        if (waitSocket(m_impl->socket, true, 2000) != 1) return false;
        auto n = ::send(m_impl->socket, line.data() + sent, static_cast<int>(line.size() - sent), kSendFlags);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

LineSocket::Read LineSocket::read(std::vector<std::string>& lines, int timeoutMs) {
    if (m_impl->socket == kBadSocket) return Read::Closed;
    int ready = waitSocket(m_impl->socket, false, timeoutMs);
    if (ready < 0) return Read::Closed;
    if (ready == 0) return Read::Timeout;
    char chunk[4096];
    auto n = ::recv(m_impl->socket, chunk, static_cast<int>(sizeof(chunk)), 0);
    if (n <= 0) return Read::Closed;
    auto& buffer = m_impl->buffer;
    buffer.append(chunk, static_cast<size_t>(n));
    size_t pos;
    while ((pos = buffer.find('\n')) != std::string::npos) {
        auto line = buffer.substr(0, pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(std::move(line));
        buffer.erase(0, pos + 1);
    }
    return buffer.size() > kMaxBuffer ? Read::Closed : Read::Data;
}

}
