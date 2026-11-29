#include "Effects.hpp"
#include "../App.hpp"
#include "../core/Text.hpp"
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

namespace gdt {

static double nowSeconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

EffectRules Effects::rules() {
    EffectRules r;
    r.chatCommands = settingBool("effects-chat-commands");
    r.minBits = settingInt("effects-min-bits");
    r.rewardId = settingString("effects-reward-id");
    r.duration = settingInt("effects-duration");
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

void Effects::onChat(ChatMessage const& msg) {
    auto current = rules();
    if (!msg.rewardId.empty() && msg.rewardId != current.rewardId) {
        m_lastRewardId = msg.rewardId;
        log::info("Canje de puntos con texto, ID: {}", msg.rewardId);
    }
    auto request = readEffectRequest(msg, current);
    if (!request) return;
    auto layer = PlayLayer::get();
    bool canApply = layer && !m_levelDone && (!settingBool("effects-practice-only") || layer->m_isPracticeMode);
    if (m_engine.submit(*request, current, nowSeconds(), canApply)) this->announce(*request);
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

    if (!this->enabled() || v.done || (settingBool("effects-practice-only") && !layer->m_isPracticeMode)) {
        m_engine.clearActive();
        this->restore(layer, v);
        return;
    }

    if (auto started = m_engine.tick(dt, rules())) this->announce(*started);

    auto on = [&](Effect e) { return m_engine.active(e); };

    bool wantsTransform = on(Effect::Flip) || on(Effect::Mirror) || on(Effect::Tilt)
        || on(Effect::Zoom) || on(Effect::Shake);
    if (wantsTransform) {
        if (!v.transformed) {
            v.position = layer->getPosition();
            v.rotation = layer->getRotation();
            v.scaleX = layer->getScaleX();
            v.scaleY = layer->getScaleY();
            v.transformed = true;
        }
        float zoom = on(Effect::Zoom) ? 1.35f : 1.f;
        layer->setRotation(v.rotation + (on(Effect::Flip) ? 180.f : 0.f) + (on(Effect::Tilt) ? 12.f : 0.f));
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
        PlayLayer::levelComplete();
    }

    void onQuit() {
        gdt::App::get().effects.finish(this, m_fields->visuals);
        PlayLayer::onQuit();
    }
};
