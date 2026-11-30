#pragma once
#include "Module.hpp"
#include "OverlayPanel.hpp"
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
        double waveTime = 0;  // por dónde va el balanceo de "mareo"
    };

    // Todos los efectos son visuales: no tocan físicas, hitboxes ni velocidad.
    class Effects final : public Module {
    public:
        char const* id() const override { return "effects"; }
        char const* title() const override { return "Efectos del chat"; }
        void onDisable() override;
        void onChat(ChatMessage const& msg) override;
        void onTick() override;

        void frame(PlayLayer* layer, EffectVisuals& visuals);
        void finish(PlayLayer* layer, EffectVisuals& visuals);
        void restore(PlayLayer* layer, EffectVisuals& visuals);

        // Canje de puntos que llega por la app. Devuelve false si no se pudo aceptar.
        bool redeem(EffectRequest const& request);
        // Un efecto al azar entre los permitidos
        std::optional<Effect> randomAllowed();
        // Por qué no se puede probar un efecto ahora; nullptr si se puede
        char const* testBlocker() const;
        // Activa el efecto sin pasar por el chat. Avisa el resultado y devuelve si quedó activado.
        bool test(Effect effect);
        void setPaused(bool paused);
        bool paused() const { return m_engine.paused(); }
        std::string const& lastRewardId() const { return m_lastRewardId; }
        size_t pending() const { return m_engine.pending(); }
    private:
        static EffectRules rules();
        void submit(EffectRequest const& request, EffectRules const& rules);
        void announce(EffectRequest const& r);
        void drawHud();
        EffectEngine m_engine;
        OverlayPanel m_hud;
        std::string m_hudText;
        std::string m_lastRewardId;
        bool m_levelDone = false;
        std::chrono::steady_clock::time_point m_lastList{};
    };
}
