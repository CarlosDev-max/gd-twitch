#include "Effects.hpp"
#include "../App.hpp"
#include "../core/Layout.hpp"
#include "../core/Text.hpp"
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Notification.hpp>
#include <cmath>

using namespace geode::prelude;

namespace gdt {

static double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// true cuando la run va tan lejos que no hay que arriesgarla con un efecto
static bool protectedRun(PlayLayer* layer) {
    int limit = settingInt("effects-protect-percent");
    if (limit <= 0 || layer->m_isPracticeMode || (layer->m_level && layer->m_level->isPlatformer())) return false;
    return layer->getCurrentPercent() >= limit;
}

EffectRules Effects::rules() {
    EffectRules r;
    r.chatCommands = settingBool("effects-chat-commands");
    r.seed = random::generate(0u, 1000000u);
    r.subsOnly = settingBool("effects-subs-only");
    r.minBits = settingInt("effects-min-bits");
    r.rewardId = settingString("effects-reward-id");
    r.duration = settingInt("effects-duration");
    r.maxActive = settingInt("effects-max-active");
    r.globalCooldown = settingInt("effects-global-cooldown");
    r.userCooldown = settingInt("effects-user-cooldown");
    for (size_t i = 0; i < kEffectCount; ++i)
        r.allowed[i] = settingBool(std::string("effect-") + effectInfo(static_cast<Effect>(i)).key);
    return r;
}

void Effects::announce(EffectRequest const& r) {
    auto name = text::toAscii(r.displayName);
    if (name.empty()) name = r.login;
    Notification::create(name + " activo: " + effectInfo(r.effect).alias, NotificationIcon::Info, 1.5f)->show();
}

void Effects::onDisable() {
    m_engine.reset();
    m_hud.destroy();
    m_hudText.clear();
}

void Effects::setPaused(bool paused) {
    m_engine.setPaused(paused);
    Notification::create(paused ? "Efectos frenados" : "Efectos reanudados",
        paused ? NotificationIcon::Warning : NotificationIcon::Success)->show();
}

char const* Effects::testBlocker() const {
    if (!this->enabled()) return "El modulo Efectos esta apagado";
    auto layer = PlayLayer::get();
    if (!layer) return "Entra a un nivel, pausa y toca el boton del mod";
    if (settingBool("effects-practice-only") && !layer->m_isPracticeMode)
        return "Estan solo para practica: activa el modo practica";
    if (protectedRun(layer)) return "La run esta protegida: ya pasaste el limite";
    if (m_engine.paused()) return "Los efectos estan frenados";
    return nullptr;
}

bool Effects::test(Effect effect) {
    auto problem = this->testBlocker();
    if (!problem && !m_engine.force(effect, settingInt("effects-duration"))) problem = "No se pudo activar";
    Notification::create(problem ? problem : "Listo: reanuda el nivel para verlo",
        problem ? NotificationIcon::Warning : NotificationIcon::Success)->show();
    return !problem;
}

void Effects::submit(EffectRequest const& request, EffectRules const& current) {
    auto layer = PlayLayer::get();
    bool canApply = layer && !m_levelDone && (!settingBool("effects-practice-only") || layer->m_isPracticeMode)
        && !protectedRun(layer);
    if (m_engine.submit(request, current, nowSeconds(), canApply)) this->announce(request);
}

std::optional<Effect> Effects::randomAllowed() {
    auto current = rules();
    return pickAllowed(current, current.seed);
}

bool Effects::redeem(EffectRequest const& request) {
    auto current = rules();
    if (!this->enabled() || !current.allowed[static_cast<size_t>(request.effect)]) return false;
    if (m_engine.pending() >= EffectEngine::kMaxPending) return false;
    this->submit(request, current);
    return true;
}

void Effects::onTick() {
    this->drawHud();
}

// Lista de efectos activos con el tiempo que les queda
void Effects::drawHud() {
    std::vector<std::string> lines;
    if (settingBool("effects-hud") && PlayLayer::get()) {
        for (size_t i = 0; i < kEffectCount; ++i) {
            auto e = static_cast<Effect>(i);
            if (!m_engine.active(e)) continue;
            auto line = fmt::format("{} {}s", effectInfo(e).alias, static_cast<int>(m_engine.remaining(e) + .99));
            if (auto who = text::toAscii(m_engine.activatedBy(e)); !who.empty()) line += " - " + who;
            lines.push_back(std::move(line));
        }
        if (auto waiting = m_engine.pending()) {
            auto const& next = m_engine.pendingRequests().front();
            lines.push_back(fmt::format("en espera: {} (sigue {})", waiting, effectInfo(next.effect).alias));
        }
        if (m_engine.paused()) lines.push_back("EFECTOS FRENADOS");
    }
    auto position = settingString("effects-hud-position");
    std::string key = position + std::to_string(settingInt("overlay-margin"));
    for (auto& line : lines) key += '\n' + line;
    if (key == m_hudText && !m_hud.lost()) return;  // sin cambios: no se redibuja
    m_hudText = key;

    auto panel = m_hud.clear();
    if (lines.empty()) return;
    constexpr float kWidth = 160.f, kLine = 12.f;
    float height = lines.size() * kLine + 6.f;
    panel->addChild(CCLayerColor::create(ccc4(0, 0, 0, 110), kWidth, height));
    for (size_t i = 0; i < lines.size(); ++i) {
        auto label = CCLabelBMFont::create(lines[i].c_str(), "bigFont.fnt");
        label->limitLabelWidth(kWidth - 8.f, .3f, .1f);
        label->setPosition({kWidth / 2, height - 3.f - kLine * (i + .5f)});
        panel->addChild(label);
    }
    auto win = CCDirector::get()->getWinSize();
    auto at = layout::place(win.width, win.height, kWidth, height, settingInt("overlay-margin"),
        position.ends_with("derecha") ? 1.f : 0.f, position.starts_with("arriba") ? 1.f : 0.f);
    if (position.starts_with("arriba")) at.y = std::max(0.f, at.y - 20.f);
    panel->setPosition({at.x, at.y});
}

void Effects::onChat(ChatMessage const& msg) {
    if (msg.canModerate()) {
        auto words = text::words(msg.text);
        auto command = words.empty() ? std::string() : text::lower(words[0]);
        if (command == "!fxstop") return this->setPaused(true);
        if (command == "!fxstart") return this->setPaused(false);
        // corta lo que está activo sin frenar los que vengan después
        if (command == "!fxclear") return m_engine.clearActive();
    }
    auto current = rules();
    // "!fx" solo, o "!fx lista": responde qué efectos hay (necesita la app)
    if (auto words = text::words(msg.text);
        current.chatCommands && !words.empty() && text::lower(words[0]) == "!fx"
        && (words.size() == 1 || text::lower(words[1]) == "lista")) {
        auto now = std::chrono::steady_clock::now();
        auto names = allowedNames(current);
        if (!names.empty() && now - m_lastList >= std::chrono::seconds(10)) {
            m_lastList = now;
            App::get().reply("@" + msg.login + " efectos: " + names + ", azar. Usa !fx nombre", msg.id);
        }
        if (msg.bits == 0 && msg.rewardId.empty()) return;
    }
    if (!msg.rewardId.empty() && msg.rewardId != current.rewardId) {
        m_lastRewardId = msg.rewardId;
        log::info("Canje de puntos con texto, ID: {}", msg.rewardId);
    }
    // con la app conectada los canjes llegan por ahí: no hay que contarlos dos veces
    if (App::get().appConnected()) {
        if (!msg.rewardId.empty()) return;
        current.rewardId.clear();
    }
    if (auto request = readEffectRequest(msg, current)) this->submit(*request, current);
}

void Effects::restore(PlayLayer* layer, EffectVisuals& v) {
    if (v.transformed) {
        layer->setPosition(v.position);
        layer->setRotation(v.rotation);
        layer->setScaleX(v.scaleX);
        layer->setScaleY(v.scaleY);
        v.transformed = false;
    }
    if (v.hidPlayers) {
        if (layer->m_player1) layer->m_player1->setVisible(v.player1Visible);
        if (layer->m_player2) layer->m_player2->setVisible(v.player2Visible);
        v.hidPlayers = false;
    }
    if (v.dark) {
        v.dark->removeFromParent();
        v.dark = nullptr;
    }
}

void Effects::frame(PlayLayer* layer, EffectVisuals& v) {
    auto now = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now - v.lastFrame).count();
    v.lastFrame = now;
    // Tras una pausa el salto de tiempo es grande: no se lo descontamos a los efectos
    dt = std::min(dt, 0.1);
    m_levelDone = v.done;

    if (!this->enabled() || v.done || (settingBool("effects-practice-only") && !layer->m_isPracticeMode)
        || protectedRun(layer)) {
        m_engine.clearActive();
        this->restore(layer, v);
        return;
    }

    if (auto started = m_engine.tick(dt, rules())) this->announce(*started);

    auto on = [&](Effect e) { return m_engine.active(e); };

    bool wantsTransform = on(Effect::Flip) || on(Effect::Mirror) || on(Effect::Tilt)
        || on(Effect::Zoom) || on(Effect::Shake) || on(Effect::Wave);
    if (wantsTransform) {
        if (!v.transformed) {
            v.position = layer->getPosition();
            v.rotation = layer->getRotation();
            v.scaleX = layer->getScaleX();
            v.scaleY = layer->getScaleY();
            v.transformed = true;
        }
        float zoom = on(Effect::Zoom) ? 1.35f : 1.f;
        float sway = 0.f;
        if (on(Effect::Wave)) {
            v.waveTime += dt;
            sway = static_cast<float>(std::sin(v.waveTime * 2.4) * 8.0);
        } else v.waveTime = 0;
        layer->setRotation(v.rotation + (on(Effect::Flip) ? 180.f : 0.f) + (on(Effect::Tilt) ? 12.f : 0.f) + sway);
        layer->setScaleX(v.scaleX * zoom * (on(Effect::Mirror) ? -1.f : 1.f));
        layer->setScaleY(v.scaleY * zoom);
        CCPoint offset{0.f, 0.f};
        if (on(Effect::Shake)) {
            // el tipo va explicito: CCPoint tambien acepta asignar un CCSize y {x, y} es ambiguo
            offset = CCPoint{random::generate(-4.f, 4.f), random::generate(-4.f, 4.f)};
        }
        layer->setPosition(v.position + offset);
    } else if (v.transformed) {
        layer->setPosition(v.position);
        layer->setRotation(v.rotation);
        layer->setScaleX(v.scaleX);
        layer->setScaleY(v.scaleY);
        v.transformed = false;
    }

    if (on(Effect::Invisible)) {
        if (!v.hidPlayers) {
            v.player1Visible = layer->m_player1 && layer->m_player1->isVisible();
            v.player2Visible = layer->m_player2 && layer->m_player2->isVisible();
            v.hidPlayers = true;
        }
        if (layer->m_player1) layer->m_player1->setVisible(false);
        if (layer->m_player2) layer->m_player2->setVisible(false);
    } else if (v.hidPlayers) {
        if (layer->m_player1) layer->m_player1->setVisible(v.player1Visible);
        if (layer->m_player2) layer->m_player2->setVisible(v.player2Visible);
        v.hidPlayers = false;
    }

    if (on(Effect::Dark) && !v.dark) {
        // el doble de la pantalla para que siga cubriendo aunque el nivel esté inclinado
        auto win = CCDirector::get()->getWinSize();
        auto dark = CCLayerColor::create(ccc4(0, 0, 0, 225), win.width * 2, win.height * 2);
        dark->setPosition({-win.width / 2, -win.height / 2});
        layer->addChild(dark, 1000);
        v.dark = dark;
    } else if (!on(Effect::Dark) && v.dark) {
        v.dark->removeFromParent();
        v.dark = nullptr;
    }
}

void Effects::finish(PlayLayer* layer, EffectVisuals& v) {
    m_levelDone = v.done;
    m_engine.clearActive();
    this->restore(layer, v);
}

}

class $modify(GDTwitchPlayLayer, PlayLayer) {
    struct Fields {
        gdt::EffectVisuals visuals;
    };

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        gdt::App::get().effects.frame(this, m_fields->visuals);
    }

    void resetLevel() {
        m_fields->visuals.done = false;
        PlayLayer::resetLevel();
    }

    void levelComplete() {
        // se restaura antes para que la pantalla de victoria no salga torcida
        m_fields->visuals.done = true;
        gdt::App::get().effects.finish(this, m_fields->visuals);
        // ni práctica ni prueba desde una posición inicial cuentan como completado
        if (m_level && !m_isPracticeMode && !m_isTestMode) {
            gdt::App::get().requests.completed(m_level->m_levelID.value(),
                gdt::text::toAscii(std::string(m_level->m_levelName)));
        }
        PlayLayer::levelComplete();
    }

    void onQuit() {
        gdt::App::get().effects.finish(this, m_fields->visuals);
        PlayLayer::onQuit();
    }
};
