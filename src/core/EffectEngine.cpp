#include "EffectEngine.hpp"
#include "Text.hpp"
#include <algorithm>

namespace gdt {

EffectInfo const& effectInfo(Effect e) {
    static constexpr EffectInfo kInfo[kEffectCount] = {
        {"flip", "voltear"}, {"mirror", "espejo"}, {"tilt", "inclinar"}, {"zoom", "zoom"},
        {"shake", "temblor"}, {"dark", "oscuridad"}, {"invisible", "invisible"}, {"wave", "mareo"},
    };
    return kInfo[static_cast<size_t>(e)];
}

std::optional<Effect> parseEffect(std::string_view word) {
    auto w = text::lower(word);
    if (!w.empty() && w[0] == '!') w.erase(0, 1);
    for (size_t i = 0; i < kEffectCount; ++i) {
        auto e = static_cast<Effect>(i);
        if (w == effectInfo(e).key || w == effectInfo(e).alias) return e;
    }
    return std::nullopt;
}

bool isRandomWord(std::string_view word) {
    auto w = text::lower(word);
    return w == "azar" || w == "random";
}

std::optional<Effect> pickAllowed(EffectRules const& rules, unsigned seed) {
    std::array<Effect, kEffectCount> options{};
    size_t count = 0;
    for (size_t i = 0; i < kEffectCount; ++i)
        if (rules.allowed[i]) options[count++] = static_cast<Effect>(i);
    if (!count) return std::nullopt;
    return options[seed % count];
}

std::string allowedNames(EffectRules const& rules) {
    std::string out;
    for (size_t i = 0; i < kEffectCount; ++i) {
        if (!rules.allowed[i]) continue;
        if (!out.empty()) out += ", ";
        out += effectInfo(static_cast<Effect>(i)).alias;
    }
    return out;
}

std::optional<EffectRequest> readEffectRequest(ChatMessage const& msg, EffectRules const& rules) {
    auto words = text::words(msg.text);
    if (words.empty()) return std::nullopt;

    bool paid = (!rules.rewardId.empty() && msg.rewardId == rules.rewardId)
        || (rules.minBits > 0 && msg.bits >= rules.minBits);

    std::optional<Effect> effect;
    if (paid) {
        // "Cheer100 espejo" o el texto de un canje: vale el primer efecto que aparezca
        for (auto& w : words) {
            effect = isRandomWord(w) ? pickAllowed(rules, rules.seed) : parseEffect(w);
            if (effect) break;
        }
    } else if (rules.chatCommands && words.size() >= 2 && text::lower(words[0]) == "!fx"
               && (!rules.subsOnly || msg.subscriber || msg.vip || msg.canModerate())) {
        effect = isRandomWord(words[1]) ? pickAllowed(rules, rules.seed) : parseEffect(words[1]);
    }
    if (!effect || !rules.allowed[static_cast<size_t>(*effect)]) return std::nullopt;
    return EffectRequest{*effect, msg.login, msg.displayName, paid};
}

size_t EffectEngine::activeCount() const {
    return std::count_if(m_remaining.begin(), m_remaining.end(), [](double t) { return t > 0; });
}

bool EffectEngine::submit(EffectRequest const& r, EffectRules const& rules, double now, bool canApply) {
    if (m_paused) canApply = false;
    if (r.paid) {
        if (canApply && m_pending.empty() && !active(r.effect) && activeCount() < rules.maxActive) {
            activate(r.effect, rules.duration, r.displayName);
            return true;
        }
        if (m_pending.size() < kMaxPending) m_pending.push_back(r);
        return false;
    }
    if (!canApply || active(r.effect) || activeCount() >= rules.maxActive) return false;
    if (m_lastFree && now - *m_lastFree < rules.globalCooldown) return false;
    if (auto it = m_lastByUser.find(r.login); it != m_lastByUser.end() && now - it->second < rules.userCooldown)
        return false;
    m_lastFree = now;
    m_lastByUser[r.login] = now;
    activate(r.effect, rules.duration, r.displayName);
    return true;
}

std::optional<EffectRequest> EffectEngine::tick(double dt, EffectRules const& rules) {
    for (auto& t : m_remaining) t = t > dt ? t - dt : 0;
    if (m_paused || activeCount() >= rules.maxActive) return std::nullopt;
    for (auto it = m_pending.begin(); it != m_pending.end(); ++it) {
        if (active(it->effect)) continue;
        auto r = *it;
        m_pending.erase(it);
        activate(r.effect, rules.duration, r.displayName);
        return r;
    }
    return std::nullopt;
}

void EffectEngine::setPaused(bool paused) {
    m_paused = paused;
    if (paused) clearActive();
}

bool EffectEngine::force(Effect e, double duration) {
    if (m_paused) return false;
    activate(e, duration);
    return true;
}

// reset() no cambia el estado de pausa: eso lo decide el streamer
void EffectEngine::reset() {
    clearActive();
    m_pending.clear();
    m_lastByUser.clear();
    m_lastFree.reset();
}

}
