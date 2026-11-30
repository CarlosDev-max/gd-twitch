#include "ChatOverlay.hpp"
#include "../App.hpp"
#include "../core/Layout.hpp"
#include "../core/Text.hpp"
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

void ChatOverlay::onChat(ChatMessage const& msg) {
    // comandos de moderación del chat en pantalla (no borran nada en Twitch)
    if (msg.canModerate() && msg.text.starts_with('!')) {
        auto command = text::lower(msg.text.substr(0, msg.text.find(' ')));
        if (command == "!chatclear") return this->onClearAll();
        if (command == "!chatoff" || command == "!chaton") {
            m_muted = command == "!chatoff";
            m_dirty = true;
            return;
        }
    }
    if (settingBool("chat-hide-commands") && msg.text.starts_with('!') && msg.bits == 0) return;
    if (settingBool("chat-subs-only") && msg.bits == 0
        && !msg.subscriber && !msg.vip && !msg.canModerate()) return;
    auto& filters = App::get().filters();
    if (moderation::isListedUser(filters.hiddenUsers, msg.login)) return;
    if (moderation::containsBlocked(filters.words, msg.text)
        || moderation::containsBlocked(filters.words, msg.displayName)) return;
    if (filters.hideLinks && !msg.canModerate() && moderation::containsLink(msg.text)) return;

    auto clean = text::toAscii(msg.text);
    if (settingBool("chat-trim-spam")) clean = text::squeeze(clean, 4);
    if (settingBool("chat-calm-caps")) clean = text::calmCaps(clean);
    auto body = text::truncate(std::move(clean), 200);
    if (text::words(body).empty()) return;  // solo emojis u otro alfabeto
    auto name = text::toAscii(msg.displayName);
    if (name.empty()) name = msg.login;

    Line line{msg.id, msg.login, name, body, "", parseColor(msg.color), {255, 255, 255}, std::chrono::steady_clock::now()};
    if (msg.broadcaster) line.badge = "[LIVE]", line.badgeColor = {255, 80, 80};
    else if (msg.moderator) line.badge = "[MOD]", line.badgeColor = {90, 220, 110};
    else if (msg.vip) line.badge = "[VIP]", line.badgeColor = {255, 110, 200};
    else if (msg.subscriber) line.badge = "[SUB]", line.badgeColor = {180, 140, 255};
    if (msg.firstMessage && settingBool("chat-highlight-new")) {
        if (line.badge.empty()) line.badge = "[NUEVO]", line.badgeColor = {90, 220, 255};
        line.highlight = {40, 150, 190, 90};
    }

    // mismas reglas que las palabras bloqueadas, pero para destacar
    if (moderation::containsBlocked(filters.highlights, msg.text)) line.highlight = {50, 160, 90, 110};
    if (settingBool("chat-highlight-mentions") && text::mentions(msg.text, App::get().channel()))
        line.highlight = {134, 76, 232, 120};
    // los bits se destacan siempre: es alguien que está apoyando el directo
    if (msg.bits > 0) {
        line.badge = fmt::format("[{} BITS]", msg.bits);
        line.badgeColor = {255, 210, 60};
        line.highlight = {190, 140, 20, 110};
    }

    if (settingBool("chat-group-repeats") && !m_lines.empty()) {
        auto& last = m_lines.back();
        if (msg.bits == 0 && line.at - last.at < std::chrono::seconds(30)
            && text::lower(last.text) == text::lower(line.text)) {
            ++last.repeats;
            last.at = line.at;  // mientras se repita no se borra
            m_dirty = true;
            return;
        }
    }
    m_lines.push_back(std::move(line));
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
    m_panel.destroy();
    m_moving = false;
    m_muted = false;
}

void ChatOverlay::setMoving(bool moving) {
    m_moving = moving;
    m_dirty = true;
    m_lastBuild = {};
    if (moving) this->rebuild();
}

void ChatOverlay::dragBy(CCPoint delta) {
    auto win = CCDirector::get()->getWinSize();
    auto f = layout::fraction(win.width, win.height, m_size.width, m_size.height, settingInt("overlay-margin"),
                              {m_position.x + delta.x, m_position.y + delta.y});
    Mod::get()->setSavedValue<double>("chat-x", f.x);
    Mod::get()->setSavedValue<double>("chat-y", f.y);
    if (settingString("chat-position") != "personalizada")
        Mod::get()->setSettingValue<std::string>("chat-position", "personalizada");
    this->rebuild();
}

void ChatOverlay::onTick() {
    auto now = std::chrono::steady_clock::now();
    if (int fade = settingInt("chat-fade-seconds"); fade > 0 && !m_moving) {
        while (!m_lines.empty() && now - m_lines.front().at > std::chrono::seconds(fade)) {
            m_lines.pop_front();
            m_dirty = true;
        }
    }
    bool hidden = !m_moving && (m_muted || (settingBool("chat-hide-in-level") && PlayLayer::get()));
    if (hidden != m_hidden) {
        m_hidden = hidden;
        m_dirty = true;
    }
    if (m_panel.lost()) m_dirty = true;
    // como mucho 10 redibujados por segundo, aunque el chat vaya rapidísimo
    if (m_dirty && now - m_lastBuild >= std::chrono::milliseconds(100)) {
        m_lastBuild = now;
        m_dirty = false;
        this->rebuild();
    }
}

void ChatOverlay::rebuild() {
    auto panel = m_panel.clear();
    if (m_hidden || (m_lines.empty() && !m_moving)) return;

    constexpr float kLine = 11.f, kPad = 4.f, kFont = .55f;
    float width = static_cast<float>(settingInt("chat-width"));
    size_t perMessage = settingInt("chat-lines-per-message");
    size_t maxRows = settingInt("chat-max-lines");
    bool badges = settingBool("chat-badges");

    std::deque<Line> sample;
    if (m_moving && m_lines.empty()) {
        sample.push_back({"", "", "Ejemplo", "Arrastra para mover el chat", "[MOD]",
                          {255, 200, 60}, {90, 220, 110}, {}});
        sample.push_back({"", "", "Otro", "Asi se van a ver los mensajes", "", {120, 200, 255}, {}, {}});
    }
    auto const& source = sample.empty() ? m_lines : sample;

    // se arma de abajo hacia arriba: entran los mensajes más nuevos que quepan
    auto content = CCNode::create();
    auto measure = CCLabelBMFont::create("", "chatFont.fnt");
    size_t rows = 0;
    for (auto it = source.rbegin(); it != source.rend() && rows < maxRows; ++it) {
        auto const& message = *it;
        std::vector<CCLabelBMFont*> header;
        float indent = kPad;
        auto addHeader = [&](std::string const& value, ccColor3B color, float limit) {
            auto label = CCLabelBMFont::create(value.c_str(), "chatFont.fnt");
            label->setAnchorPoint({0.f, .5f});
            label->setColor(color);
            label->limitLabelWidth(limit, kFont, .1f);
            label->setPositionX(indent);
            indent += label->getScaledContentSize().width + 3.f;
            header.push_back(label);
        };
        if (badges && !message.badge.empty()) addHeader(message.badge, message.badgeColor, width * .2f);
        addHeader(message.name + ":", message.color, width * .4f);
        // el contador va antes del texto: al final se perdía cuando el mensaje se cortaba
        if (message.repeats > 1)
            addHeader(fmt::format("x{}", message.repeats), {255, 210, 60}, width * .15f);

        // la primera línea va después del nombre; las siguientes ocupan todo el ancho
        auto lines = layout::wrap(message.text, std::min(perMessage, maxRows - rows),
            [&](size_t index, std::string const& value) {
                measure->setString(value.c_str());
                float room = width - kPad - (index == 0 ? indent : kPad + 6.f);
                return measure->getContentSize().width * kFont <= room;
            });
        for (size_t i = 0; i < lines.size(); ++i) {
            float y = kPad + kLine * (rows + (lines.size() - 1 - i) + .5f);
            auto label = CCLabelBMFont::create(lines[i].c_str(), "chatFont.fnt");
            label->setAnchorPoint({0.f, .5f});
            label->setScale(kFont);
            label->setPosition({i == 0 ? indent : kPad + 6.f, y});
            content->addChild(label);
            if (i == 0)
                for (auto part : header) {
                    part->setPositionY(y);
                    content->addChild(part);
                }
        }
        if (message.highlight.a) {
            auto mark = CCLayerColor::create(message.highlight, width - 2.f, kLine * lines.size());
            mark->setPosition({1.f, kPad + kLine * rows});
            content->addChild(mark, -1);
        }
        rows += lines.size();
    }

    float height = rows * kLine + kPad * 2;
    float scale = static_cast<float>(Mod::get()->getSettingValue<double>("chat-scale"));
    auto alpha = static_cast<GLubyte>(settingInt("chat-background"));
    if (m_moving) alpha = std::max<GLubyte>(alpha, 160);
    panel->addChild(CCLayerColor::create(ccc4(0, 0, 0, alpha), width, height));
    panel->addChild(content);

    auto win = CCDirector::get()->getWinSize();
    auto corner = settingString("chat-position");
    float fx = corner.ends_with("derecha") ? 1.f : 0.f;
    float fy = corner.starts_with("arriba") ? 1.f : corner.starts_with("medio") ? .5f : 0.f;
    if (corner == "personalizada") {
        fx = static_cast<float>(Mod::get()->getSavedValue<double>("chat-x", 0.0));
        fy = static_cast<float>(Mod::get()->getSavedValue<double>("chat-y", 0.5));
    }
    // tipos explícitos: CCPoint y CCSize aceptan asignarse entre sí y con llaves es ambiguo
    m_size = CCSize{width * scale, height * scale};
    auto at = layout::place(win.width, win.height, m_size.width, m_size.height, settingInt("overlay-margin"), fx, fy);
    // arriba se deja lugar para no tapar la barra de progreso
    if (corner.starts_with("arriba")) at.y = std::max(0.f, at.y - 20.f);
    m_position = CCPoint{at.x, at.y};
    panel->setScale(scale);
    panel->setPosition(m_position);
}

}
