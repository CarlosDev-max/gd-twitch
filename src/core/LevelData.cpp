#include "LevelData.hpp"
#include "Text.hpp"
#include <charconv>
#include <map>
#include <vector>

namespace gdt {
namespace {
    std::vector<std::string_view> split(std::string_view s, char sep) {
        std::vector<std::string_view> out;
        while (true) {
            auto pos = s.find(sep);
            out.push_back(s.substr(0, pos));
            if (pos == std::string_view::npos) return out;
            s.remove_prefix(pos + 1);
        }
    }
    int number(std::string_view s) {
        int v = 0;
        std::from_chars(s.data(), s.data() + s.size(), v);
        return v;
    }
}

std::optional<LevelData> parseLevelSearch(std::string_view body, int levelId) {
    auto sections = split(body, '#');
    if (sections.size() < 2) return std::nullopt;
    for (auto raw : split(sections[0], '|')) {
        auto parts = split(raw, ':');
        std::map<int, std::string_view> keys;
        for (size_t i = 0; i + 1 < parts.size(); i += 2) keys[number(parts[i])] = parts[i + 1];
        if (number(keys[1]) != levelId || keys[2].empty()) continue;

        LevelData out;
        out.name = text::toAscii(keys[2]);
        for (auto creator : split(sections[1], '|')) {
            auto c = split(creator, ':');
            if (c.size() >= 2 && c[0] == keys[6]) out.creator = text::toAscii(c[1]);
        }
        out.stars = number(keys[18]);
        out.demon = !keys[17].empty() && keys[17] != "0";
        if (!keys[25].empty() && keys[25] != "0") {
            out.difficulty = "Auto";
            out.demon = false;
        } else if (out.demon) {
            switch (number(keys[43])) {
                case 3: out.difficulty = "Easy Demon"; break;
                case 4: out.difficulty = "Medium Demon"; break;
                case 5: out.difficulty = "Insane Demon"; break;
                case 6: out.difficulty = "Extreme Demon"; out.extreme = true; break;
                default: out.difficulty = "Hard Demon";
            }
        } else {
            int denominator = number(keys[8]);
            int value = denominator ? number(keys[9]) / denominator : 0;
            static constexpr char const* kNames[] = {"Sin dificultad", "Easy", "Normal", "Hard", "Harder", "Insane"};
            out.difficulty = kNames[value >= 0 && value <= 5 ? value : 0];
        }
        static constexpr char const* kLengths[] = {"Muy corto", "Corto", "Medio", "Largo", "XL", "Plataforma"};
        if (int length = number(keys[15]); !keys[15].empty() && length >= 0 && length <= 5) {
            out.length = kLengths[length];
            out.lengthIndex = length;
            out.platformer = length == 5;
        }
        // 42: 1 epic, 2 legendary, 3 mythic; 19: mayor que 0 si es featured
        if (int epic = number(keys[42]); epic >= 1 && epic <= 3) {
            static constexpr char const* kEpics[] = {"Epic", "Legendary", "Mythic"};
            out.rating = kEpics[epic - 1];
        } else if (number(keys[19]) > 0) {
            out.rating = "Featured";
        }
        return out;
    }
    return std::nullopt;
}

std::string levelSummary(LevelData const& level) {
    std::string out = level.difficulty;
    if (level.stars > 0) out += " " + std::to_string(level.stars) + "*";
    else out += " (sin rate)";
    if (!level.length.empty()) out += " - " + level.length;
    if (!level.rating.empty()) out += " - " + level.rating;
    return out;
}

std::string extremeRank(std::optional<int> position, std::optional<double> edelEnjoyment, bool edelPending) {
    std::string out;
    if (position && *position > 0) out = "AREDL #" + std::to_string(*position);
    if (edelEnjoyment && *edelEnjoyment >= 0 && *edelEnjoyment <= 100) {
        if (!out.empty()) out += " - ";
        out += "EDEL " + std::to_string(static_cast<int>(*edelEnjoyment + .5));
        if (edelPending) out += " (pendiente)";
    }
    return out;
}

}
