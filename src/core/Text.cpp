#include "Text.hpp"
#include <cctype>
#include <cstdint>

namespace gdt::text {

std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::vector<std::string> words(std::string_view s) {
    std::vector<std::string> out;
    std::string cur;
    for (unsigned char c : s) {
        if (std::isspace(c)) {
            if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
        } else cur += static_cast<char>(c);
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

static char const* fold(uint32_t cp) {
    switch (cp) {
        case 0xA1: return "!";  case 0xBF: return "?";
        case 0xC0: case 0xC1: case 0xC2: case 0xC3: case 0xC4: return "A";
        case 0xC7: return "C";
        case 0xC8: case 0xC9: case 0xCA: case 0xCB: return "E";
        case 0xCC: case 0xCD: case 0xCE: case 0xCF: return "I";
        case 0xD1: return "N";
        case 0xD2: case 0xD3: case 0xD4: case 0xD5: case 0xD6: return "O";
        case 0xD9: case 0xDA: case 0xDB: case 0xDC: return "U";
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: return "a";
        case 0xE7: return "c";
        case 0xE8: case 0xE9: case 0xEA: case 0xEB: return "e";
        case 0xEC: case 0xED: case 0xEE: case 0xEF: return "i";
        case 0xF1: return "n";
        case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: return "o";
        case 0xF9: case 0xFA: case 0xFB: case 0xFC: return "u";
        default: return "";
    }
}

std::string toAscii(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        auto c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            if (c >= 0x20 && c != 0x7F) out += static_cast<char>(c);
            ++i;
            continue;
        }
        int len = (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
        if (len == 2 && i + 1 < s.size()) {
            uint32_t cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
            out += fold(cp);
        }
        i += len;
    }
    return out;
}

std::string truncate(std::string s, size_t max) {
    if (s.size() > max && max > 3) {
        s.resize(max - 3);
        s += "...";
    }
    return s;
}

std::string squeeze(std::string_view s, size_t maxRun) {
    std::string out;
    size_t run = 0;
    char last = 0;
    for (char c : s) {
        auto low = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        run = low == last ? run + 1 : 1;
        last = low;
        if (run <= maxRun || std::isdigit(static_cast<unsigned char>(c))) out += c;
    }
    return out;
}

std::string calmCaps(std::string_view s) {
    size_t upper = 0, letters = 0;
    for (unsigned char c : s) {
        if (std::isupper(c)) ++upper, ++letters;
        else if (std::islower(c)) ++letters;
    }
    // "GG" o "LOL" no molestan: recién cuenta desde diez letras, y con 8 de cada 10 en mayúscula
    if (letters < 10 || upper * 10 < letters * 8) return std::string(s);
    return lower(s);
}

bool mentions(std::string_view message, std::string_view name) {
    if (name.empty()) return false;
    auto haystack = lower(message);
    auto needle = "@" + lower(name);
    for (size_t at = haystack.find(needle); at != std::string::npos; at = haystack.find(needle, at + 1)) {
        size_t end = at + needle.size();
        if (end >= haystack.size()) return true;
        auto next = static_cast<unsigned char>(haystack[end]);
        if (!std::isalnum(next) && next != '_') return true;
    }
    return false;
}

std::string normalizeChannel(std::string_view input) {
    auto w = words(input);
    if (w.size() != 1) return "";
    std::string s = lower(w[0]);
    if (auto pos = s.find("twitch.tv/"); pos != std::string::npos) s = s.substr(pos + 10);
    if (!s.empty() && (s[0] == '#' || s[0] == '@')) s.erase(0, 1);
    if (auto end = s.find_first_of("/?"); end != std::string::npos) s.resize(end);
    if (s.empty() || s.size() > 25) return "";
    for (unsigned char c : s)
        if (!std::isalnum(c) && c != '_') return "";
    return s;
}

}
