#pragma once
#include "Module.hpp"
#include "OverlayPanel.hpp"
#include <chrono>
#include <deque>

namespace gdt {
    class ChatOverlay final : public Module {
    public:
        char const* id() const override { return "chat"; }
        char const* title() const override { return "Chat en pantalla"; }
        void onDisable() override;
        void onTick() override;
        void onChat(ChatMessage const& msg) override;
        void onClearUser(std::string const& login) override;
        void onClearAll() override;
        void onClearMessage(std::string const& id) override;
        void markDirty() { m_dirty = true; }
        // Mientras se acomoda con el dedo o el mouse: siempre visible y con texto de ejemplo
        void setMoving(bool moving);
        void dragBy(cocos2d::CCPoint delta);
    private:
        struct Line {
            std::string id, login, name, text;
            std::string badge;
            cocos2d::ccColor3B color, badgeColor;
            std::chrono::steady_clock::time_point at;
            int repeats = 1;  // cuántas veces seguidas se escribió lo mismo
            cocos2d::ccColor4B highlight{0, 0, 0, 0};  // fondo propio; transparente si no se resalta
        };
        void rebuild();
        std::deque<Line> m_lines;
        OverlayPanel m_panel;
        cocos2d::CCPoint m_position;
        cocos2d::CCSize m_size;
        std::chrono::steady_clock::time_point m_lastBuild{};
        bool m_dirty = false;
        bool m_hidden = false;
        bool m_moving = false;
        bool m_muted = false;  // escondido por un mod con !chatoff
    };
}
