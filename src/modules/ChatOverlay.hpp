#pragma once
#include "Module.hpp"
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
    private:
        struct Line {
            std::string id, login, name, text;
            cocos2d::ccColor3B color;
            std::chrono::steady_clock::time_point at;
        };
        void rebuild();
        std::deque<Line> m_lines;
        geode::Ref<cocos2d::CCNode> m_panel;
        std::chrono::steady_clock::time_point m_lastBuild{};
        bool m_dirty = false;
        bool m_hidden = false;
    };
}
