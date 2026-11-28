#pragma once
#include "Module.hpp"
#include "../core/RequestQueue.hpp"

namespace gdt {
    class Requests final : public Module {
    public:
        char const* id() const override { return "requests"; }
        char const* title() const override { return "Level requests"; }
        void load();
        void onChat(ChatMessage const& msg) override;
        void onClearUser(std::string const& login) override;

        RequestQueue const& queue() const { return m_queue; }
        unsigned revision() const { return m_revision; }
        void setOpen(bool open);
        void remove(int levelId);
        void clear();
        // Saca el nivel de la cola y abre la búsqueda del juego con su ID
        void play(int levelId);
    private:
        void save();
        RequestQueue m_queue;
        unsigned m_revision = 0;
    };
}
