#pragma once
#include "Irc.hpp"
#include <array>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace gdt {
    enum class Effect { Flip, Mirror, Tilt, Zoom, Shake, Dark, Invisible, Wave, Count };
    constexpr size_t kEffectCount = static_cast<size_t>(Effect::Count);

    struct EffectInfo {
        char const* key;    // comando en inglés y sufijo del ajuste "effect-<key>"
        char const* alias;  // comando en español
    };
    EffectInfo const& effectInfo(Effect e);
    std::optional<Effect> parseEffect(std::string_view word);

    struct EffectRules {
        bool chatCommands = true;
        bool subsOnly = false;  // los gratis solo para subs, VIPs y mods
        int minBits = 0;  // 0 = bits desactivados
        std::string rewardId;
        double duration = 8, globalCooldown = 15, userCooldown = 60;
        size_t maxActive = 3;
        std::array<bool, kEffectCount> allowed{true, true, true, true, true, true, true, true};
        unsigned seed = 0;  // número al azar para "!fx azar"
    };

    struct EffectRequest {
        Effect effect;
        std::string login, displayName;
        bool paid = false;  // bits o puntos del canal
    };

    bool isRandomWord(std::string_view word);  // "azar" o "random"
    // Uno de los efectos permitidos según `seed`; nullopt si no hay ninguno
    std::optional<Effect> pickAllowed(EffectRules const& rules, unsigned seed);

    // "voltear, espejo, ..." con los permitidos; vacío si no hay ninguno
    std::string allowedNames(EffectRules const& rules);

    // Decide qué pide un mensaje. nullopt si no es un pedido de efecto válido.
    std::optional<EffectRequest> readEffectRequest(ChatMessage const& msg, EffectRules const& rules);

    // Lógica de tiempos, sin nada del juego. Los pedidos pagos nunca se descartan por
    // cooldown: esperan en cola hasta que haya un nivel en el que aplicarlos.
    class EffectEngine {
    public:
        // now: segundos de un reloj monótono. canApply: hay un nivel donde mostrar el efecto.
        // Devuelve true si el efecto arrancó ya.
        bool submit(EffectRequest const& r, EffectRules const& rules, double now, bool canApply);
        // Avanza dt segundos de juego. Devuelve el pedido pago que acaba de arrancar, si hubo.
        std::optional<EffectRequest> tick(double dt, EffectRules const& rules);
        bool active(Effect e) const { return m_remaining[static_cast<size_t>(e)] > 0; }
        double remaining(Effect e) const { return m_remaining[static_cast<size_t>(e)]; }
        // Quién pidió el efecto activo; vacío si fue una prueba
        std::string const& activatedBy(Effect e) const { return m_by[static_cast<size_t>(e)]; }
        size_t pending() const { return m_pending.size(); }
        size_t activeCount() const;
        std::deque<EffectRequest> const& pendingRequests() const { return m_pending; }
        // Botón de pánico: apaga lo activo y no deja empezar nada nuevo.
        // Los pagos que lleguen mientras tanto quedan esperando.
        void setPaused(bool paused);
        bool paused() const { return m_paused; }
        // Para el botón de prueba: sin cooldowns
        bool force(Effect e, double duration);
        void clearActive() { m_remaining.fill(0); }
        void reset();
        static constexpr size_t kMaxPending = 20;
    private:
        void activate(Effect e, double duration, std::string by = "") {
            m_remaining[static_cast<size_t>(e)] = duration;
            m_by[static_cast<size_t>(e)] = std::move(by);
        }
        std::array<double, kEffectCount> m_remaining{};
        std::array<std::string, kEffectCount> m_by{};
        std::deque<EffectRequest> m_pending;
        bool m_paused = false;
        std::optional<double> m_lastFree;
        std::map<std::string, double> m_lastByUser;
    };
}
