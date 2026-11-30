#include "Irc.hpp"
#include <charconv>

namespace gdt {

std::string IrcMessage::tag(std::string const& key) const {
    auto it = tags.find(key);
    return it == tags.end() ? "" : it->second;
}

static std::string unescapeTag(std::string_view v) {
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i] != '\\') { out += v[i]; continue; }
        if (++i >= v.size()) break;
        switch (v[i]) {
            case 's': out += ' '; break;
            case ':': out += ';'; break;
            case 'r': out += '\r'; break;
            case 'n': out += '\n'; break;
            default: out += v[i];
        }
    }
    return out;
}

static std::string_view takeToken(std::string_view& s) {
    auto pos = s.find(' ');
    auto token = s.substr(0, pos);
    s = pos == std::string_view::npos ? std::string_view{} : s.substr(pos + 1);
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    return token;
}

std::optional<IrcMessage> parseIrc(std::string_view line) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.remove_suffix(1);
    IrcMessage msg;
    if (!line.empty() && line.front() == '@') {
        auto raw = takeToken(line).substr(1);
        while (!raw.empty()) {
            auto semi = raw.find(';');
            auto item = raw.substr(0, semi);
            raw = semi == std::string_view::npos ? std::string_view{} : raw.substr(semi + 1);
            auto eq = item.find('=');
            msg.tags[std::string(item.substr(0, eq))] =
                eq == std::string_view::npos ? "" : unescapeTag(item.substr(eq + 1));
        }
    }
    if (!line.empty() && line.front() == ':') msg.prefix = takeToken(line).substr(1);
    msg.command = takeToken(line);
    if (msg.command.empty()) return std::nullopt;
    while (!line.empty()) {
        if (line.front() == ':') {
            msg.params.emplace_back(line.substr(1));
            break;
        }
        msg.params.emplace_back(takeToken(line));
    }
    return msg;
}

std::optional<ChatMessage> toChatMessage(IrcMessage const& m) {
    if (m.command != "PRIVMSG" || m.params.size() < 2) return std::nullopt;
    ChatMessage c;
    c.login = m.prefix.substr(0, m.prefix.find('!'));
    if (c.login.empty()) return std::nullopt;
    c.displayName = m.tag("display-name");
    if (c.displayName.empty()) c.displayName = c.login;
    c.id = m.tag("id");
    c.color = m.tag("color");
    c.rewardId = m.tag("custom-reward-id");
    c.text = m.params[1];
    // Los mensajes de /me vienen envueltos en \x01ACTION ...\x01
    if (c.text.starts_with("\x01" "ACTION ")) {
        c.text.erase(0, 8);
        if (!c.text.empty() && c.text.back() == '\x01') c.text.pop_back();
    }
    auto bits = m.tag("bits");
    std::from_chars(bits.data(), bits.data() + bits.size(), c.bits);
    auto badges = "," + m.tag("badges");
    c.broadcaster = badges.find(",broadcaster/") != std::string::npos;
    c.moderator = m.tag("mod") == "1";
    c.subscriber = m.tag("subscriber") == "1" || badges.find(",founder/") != std::string::npos;
    c.vip = badges.find(",vip/") != std::string::npos;
    c.firstMessage = m.tag("first-msg") == "1";
    return c;
}

}
