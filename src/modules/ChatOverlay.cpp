#include "ChatOverlay.hpp"
#include "../core/Text.hpp"
#include <Geode/ui/OverlayManager.hpp>
#include <charconv>

using namespace geode::prelude;

namespace gdt {

static ccColor3B parseColor(std::string const& hex) {
    unsigned value = 0;
    if (hex.size() != 7 || hex[0] != '#') return {255, 200, 60};
    auto [ptr, ec] = std::from_chars(hex.data() + 1, hex.data() + 7, value, 16);
    if (ec != std::errc{} || ptr != hex.data() + 7) return {255, 200, 60};
    // aclarar para que los colores oscuros se lean sobre el fondo
    auto channel = [](unsigned c) { return static_cast<GLubyte>(80 + (c & 0xFF) * 175 / 255); };
    return {channel(value >> 16), channel(value >> 8), channel(value)};
}

static bool isHiddenUser(std::string const& login) {
    auto list = text::lower(settingString("chat-hidden-users"));
    for (auto& c : list)
        if (c == ',') c = ' ';
    for (auto& name : text::words(list))
        if (name == login) return true;
    return false;
}

void ChatOverlay::onChat(ChatMessage const& msg) {
    if (settingBool("chat-hide-commands") && msg.text.starts_with('!')) return;
    if (isHiddenUser(msg.login)) return;
    auto body = text::truncate(text::toAscii(msg.text), 70);
    if (text::words(body).empty()) return;  // solo emojis u otro alfabeto
    auto name = text::toAscii(msg.displayName);
    if (name.empty()) name = msg.login;
    m_lines.push_back({msg.id, msg.login, name, body, parseColor(msg.color), std::chrono::steady_clock::now()});
    while (m_lines.size() > 15) m_lines.pop_front();
    m_dirty = true;
}

void ChatOverlay::onClearUser(std::string const& login) {
    m_dirty |= std::erase_if(m_lines, [&](auto& l) { return l.login == login; }) > 0;
}
void ChatOverlay::onClearMessage(std::string const& msgId) {
    m_dirty |= std::erase_if(m_lines, [&](auto& l) { return l.id == msgId; }) > 0;
}
void ChatOverlay::onClearAll() {
    m_lines.clear();
    m_dirty = true;
}

void ChatOverlay::onDisable() {
    m_lines.clear();
    if (m_panel) m_panel->removeFromParent();
    m_panel = nullptr;
}

void ChatOverlay::onTick() {
    auto now = std::chrono::steady_clock::now();
    if (int fade = settingInt("chat-fade-seconds"); fade > 0) {
        while (!m_lines.empty() && now - m_lines.front().at > std::chrono::seconds(fade)) {
            m_lines.pop_front();
            m_dirty = true;
        }
    }
    bool hidden = settingBool("chat-hide-in-level") && PlayLayer::get();
    if (hidden != m_hidden) {
        m_hidden = hidden;
        m_dirty = true;
    }
    // Geode vacía el overlay al recargar texturas: hay que volver a crearlo
    if (m_panel && !m_panel->getParent()) {
        m_panel = nullptr;
        m_dirty = true;
    }
    // como mucho 10 redibujados por segundo, aunque el chat vaya rapidísimo
    if (m_dirty && now - m_lastBuild >= std::chrono::milliseconds(100)) {
        m_lastBuild = now;
        m_dirty = false;
        this->rebuild();
    }
}

void ChatOverlay::rebuild() {
    if (!m_panel) {
        m_panel = CCNode::create();
        m_panel->setID("chat-panel"_spr);
        OverlayManager::get()->addChild(m_panel);
    }
    m_panel->removeAllChildren();
    if (m_hidden || m_lines.empty()) return;

    constexpr float kWidth = 190.f, kLine = 11.f, kPad = 4.f;
    size_t count = std::min<size_t>(m_lines.size(), settingInt("chat-max-lines"));
    float height = count * kLine + kPad * 2;
    float scale = static_cast<float>(Mod::get()->getSettingValue<double>("chat-scale"));

    auto bg = CCLayerColor::create(
        ccc4(0, 0, 0, static_cast<GLubyte>(settingInt("chat-background"))), kWidth, height);
    m_panel->addChild(bg);

    for (size_t i = 0; i < count; ++i) {
        auto& line = m_lines[m_lines.size() - count + i];
        float y = height - kPad - kLine * (i + .5f);

        auto name = CCLabelBMFont::create((line.name + ":").c_str(), "chatFont.fnt");
        name->setAnchorPoint({0.f, .5f});
        name->setPosition({kPad, y});
        name->setColor(line.color);
        name->setScale(.55f);
        name->limitLabelWidth(kWidth * .4f, .55f, .1f);
        m_panel->addChild(name);

        float x = kPad + name->getScaledContentSize().width + 3.f;
        float room = kWidth - kPad - x;
        auto body = line.text;
        auto label = CCLabelBMFont::create(body.c_str(), "chatFont.fnt");
        label->setScale(.55f);
        while (label->getScaledContentSize().width > room && body.size() > 8) {
            body = text::truncate(body, body.size() - 3);
            label->setString(body.c_str());
        }
        label->setAnchorPoint({0.f, .5f});
        label->setPosition({x, y});
        m_panel->addChild(label);
    }

    auto win = CCDirector::get()->getWinSize();
    auto corner = settingString("chat-position");
    bool right = corner.ends_with("derecha"), top = corner.starts_with("arriba");
    m_panel->setScale(scale);
    // se deja un margen arriba para no tapar la barra de progreso
    m_panel->setPosition({
        right ? win.width - kWidth * scale - 5.f : 5.f,
        top ? win.height - height * scale - 25.f : 5.f,
    });
}

}
