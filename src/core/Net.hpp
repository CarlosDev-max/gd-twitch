#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace gdt::net {
    // Conexión TCP por líneas, usada desde un hilo de red (nunca desde el hilo del juego).
    class LineSocket {
    public:
        LineSocket();
        ~LineSocket();
        LineSocket(LineSocket const&) = delete;
        LineSocket& operator=(LineSocket const&) = delete;

        // Corta antes si `stop` pasa a true
        bool connect(std::string const& host, std::string const& port, std::atomic<bool> const& stop);
        bool sendLine(std::string line);
        enum class Read { Data, Timeout, Closed };
        // Agrega a `lines` las líneas completas que llegaron (sin el \n)
        Read read(std::vector<std::string>& lines, int timeoutMs);
        void close();
    private:
        struct Impl;
        std::unique_ptr<Impl> m_impl;
    };
}
