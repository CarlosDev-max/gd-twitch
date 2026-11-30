#include "Moderation.hpp"
#include "Text.hpp"
#include <algorithm>
#include <array>
#include <cctype>

namespace gdt::moderation {

// minúsculas, sin acentos, y todo lo que no sea letra o número pasa a ser un solo espacio
static std::string simplify(std::string_view s) {
    std::string out;
    for (unsigned char c : text::lower(text::toAscii(s))) {
        if (std::isalnum(c) || c == '_') out += static_cast<char>(c);
        else if (!out.empty() && out.back() != ' ') out += ' ';
    }
    if (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

std::vector<std::string> parseList(std::string_view list) {
    std::vector<std::string> out;
    while (!list.empty()) {
        auto comma = list.find(',');
        auto raw = list.substr(0, comma);
        while (!raw.empty() && std::isspace(static_cast<unsigned char>(raw.back()))) raw.remove_suffix(1);
        // simplify() borra los signos, así que el asterisco se mira antes
        bool prefix = raw.ends_with('*');
        if (auto item = simplify(raw); !item.empty()) out.push_back(prefix ? item + '*' : item);
        list = comma == std::string_view::npos ? std::string_view{} : list.substr(comma + 1);
    }
    return out;
}

bool isListedUser(std::vector<std::string> const& users, std::string_view login) {
    auto name = text::lower(login);
    return std::find(users.begin(), users.end(), name) != users.end();
}

bool containsBlocked(std::vector<std::string> const& blocked, std::string_view message) {
    if (blocked.empty()) return false;
    auto haystack = " " + simplify(message) + " ";
    return std::any_of(blocked.begin(), blocked.end(), [&](std::string const& word) {
        // con '*' no se exige que la palabra termine ahí
        auto needle = word.ends_with('*') ? " " + word.substr(0, word.size() - 1) : " " + word + " ";
        return haystack.find(needle) != std::string::npos;
    });
}

bool containsLink(std::string_view message) {
    static constexpr std::array<std::string_view, 12> kEndings{
        "com", "net", "org", "gg", "tv", "io", "ly", "me", "xyz", "ar", "app", "link"};
    for (auto& raw : text::words(message)) {
        auto word = text::lower(raw);
        if (word.find("http://") != std::string::npos || word.find("https://") != std::string::npos
            || word.starts_with("www.")) return true;
        auto host = word.substr(0, word.find('/'));
        while (!host.empty() && std::ispunct(static_cast<unsigned char>(host.back()))) host.pop_back();
        auto dot = host.rfind('.');
        if (dot == std::string::npos || dot == 0 || !std::isalnum(static_cast<unsigned char>(host[dot - 1]))) continue;
        auto ending = std::string_view(host).substr(dot + 1);
        if (std::find(kEndings.begin(), kEndings.end(), ending) != kEndings.end()) return true;
    }
    return false;
}

}
