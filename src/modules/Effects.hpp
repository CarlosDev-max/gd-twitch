#pragma once
#include "Module.hpp"
#include "../core/EffectEngine.hpp"
#include <chrono>

namespace gdt {
    // Lo que el efecto cambió en un nivel concreto, para poder dejarlo como estaba.
    struct EffectVisuals {
        bool transformed = false;
        cocos2d::CCPoint position;
        float rotation = 0, scaleX = 1, scaleY = 1;
        bool hidPlayers = false;
        bool player1Visible = true, player2Visible = true;
        geode::Ref<cocos2d::CCNode> dark;
        std::chrono::steady_clock::time_point lastFrame{};
        bool done = false;  // nivel completado
    };

    // Todos los efectos son visuales: no tocan físicas, hitboxes ni velocidad.
    class Effects final : public Module {
    public:
        char const* id() const override { return "effects"; }
        char const* title() const override { return "Efectos del chat"; }
        void onDisable() override { m_engine.reset(); }
        void onChat(ChatMessage const& msg) override;

        void frame(PlayLayer* layer, EffectVisuals& visuals);
        void finish(PlayLayer* layer, EffectVisuals& visuals);
        void restore(PlayLayer* layer, EffectVisuals& visuals);
        std::string const& lastRewardId() const { return m_lastRewardId; }
        size_t pending() const { return m_engine.pending(); }
    private:
        static EffectRules rules();
        void announce(EffectRequest const& r);
        EffectEngine m_engine;
        std::string m_lastRewardId;
        bool m_levelDone = false;
    };
}
