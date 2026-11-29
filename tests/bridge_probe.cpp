// Cliente real del puente para probarlo contra el servidor de la app (ver tests/e2e.mjs).
// Uso: bridge_probe <puerto> <código> <canal>
#include "../src/core/Bridge.hpp"
#include <chrono>
#include <cstdio>
#include <thread>

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    gdt::bridge::Options options;
    options.port = argv[1];
    options.token = argv[2];
    options.channel = argv[3];
    options.retryMs = 100;
    options.pingAfterMs = 200;
    options.dropAfterMs = 1500;
    gdt::bridge::Client client;
    client.start(options);
    auto end = std::chrono::steady_clock::now() + std::chrono::seconds(6);
    int last = -1;
    while (std::chrono::steady_clock::now() < end) {
        int state = static_cast<int>(client.state());
        if (state != last) {
            char const* names[] = {"off", "connecting", "connected", "denied"};
            std::printf("STATE %s\n", names[state]);
            std::fflush(stdout);
            last = state;
        }
        for (auto& r : client.poll()) {
            std::printf("GOT %s|%s|%s|%s|%s\n", r.id.c_str(), r.login.c_str(), r.displayName.c_str(),
                        r.action.c_str(), r.input.c_str());
            std::fflush(stdout);
            client.say("@" + r.login + " listo\t/ban x\nOK", "abc-123");
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    client.stop();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
}
