#pragma once
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gdt {
    struct IrcMessage {
        std::map<std::string, std::string> tags;
        std::string prefix, command;
        std::vector<std::string> params;
        std::string tag(std::string const& key) const;
    };

    struct ChatMessage {
        std::string id, login, displayName, color, text, rewardId;
        int bits = 0;
        bool broadcaster = false, moderator = false, subscriber = false, vip = false;
        bool firstMessage = false;  // primera vez que escribe en el canal
        bool canModerate() const { return broadcaster || moderator; }
    };

    std::optional<IrcMessage> parseIrc(std::string_view line);
    std::optional<ChatMessage> toChatMessage(IrcMessage const& msg);
}
