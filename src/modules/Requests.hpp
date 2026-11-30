#pragma once
#include "Module.hpp"
#include "LevelFetcher.hpp"
#include "../core/RequestQueue.hpp"

namespace gdt {
    class Requests final : public Module {
    public:
        char const* id() const override { return "requests"; }
        char const* title() const override { return "Level requests"; }
        void load();
        void onDisable() override { m_fetcher.cancel(); }
        void onTick() override;
        void onChat(ChatMessage const& msg) override;
        void onClearUser(std::string const& login) override;

        RequestQueue const& queue() const { return m_queue; }
        unsigned revision() const { return m_revision; }
        // Devuelve false si el pedido no entró. `paid` (canje) no cuenta el límite por usuario.
        bool submit(std::string const& login, std::string const& name, std::string const& input,
                    std::string const& replyTo, bool paid);
        void setOpen(bool open);
        void remove(int levelId);
        void skip(int levelId);
        void block(int levelId);
        void unblockAll();
        void clear();
        // false (y avisa) si ahora no se puede cambiar de pantalla
        bool canPlay();
        // Saca el nivel de la cola y abre la búsqueda del juego con su ID
        void play(int levelId);
        void playRandom();
    private:
        void save();
        void swap(ChatMessage const& msg, std::string const& input);
        void infoChanged(int levelId);
        // false si todavía no pasó la pausa entre respuestas informativas
        bool infoCooldownOver();
        std::chrono::steady_clock::time_point m_lastInfo{};
        RequestQueue m_queue;
        LevelFetcher m_fetcher;
        geode::Function<void(int)> m_onInfo;
        unsigned m_revision = 0;
    };
}
