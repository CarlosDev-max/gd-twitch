#include "LevelCommands.hpp"
#include "Text.hpp"

namespace gdt {

std::optional<std::string> levelCommandAnswer(std::string_view command, PlayingLevel const* level) {
    auto cmd = text::lower(command);
    bool wantsLevel = cmd == "!nivel" || cmd == "!level";
    bool wantsAttempts = cmd == "!intentos" || cmd == "!attempts";
    if (!wantsLevel && !wantsAttempts) return std::nullopt;
    if (!level) return "ahora no hay ningun nivel abierto";

    // de un nivel sin subir no se dice nada: puede ser una creación todavía secreta
    bool own = level->id <= 0;
    std::string name = own ? "un nivel propio" : level->name;
    if (wantsLevel) {
        if (own) return "es " + name;
        if (!level->creator.empty()) name += " de " + level->creator;
        auto out = "es " + name + " (ID " + std::to_string(level->id) + ")";
        if (!level->requester.empty()) out += ", lo pidio " + level->requester;
        return out;
    }
    std::string out = "van " + std::to_string(level->attempts) + " intentos en " + name;
    if (!level->platformer && level->best > 0) out += ", el mejor llego a " + std::to_string(level->best) + "%";
    return out;
}

std::string helpAnswer(HelpInfo const& info) {
    std::string out;
    auto add = [&](char const* part) {
        if (!out.empty()) out += " | ";
        out += part;
    };
    if (info.effects) add("efectos: !fx lista");
    if (info.requests) add("pedir un nivel: !req ID");
    if (info.queueInfo) add("cola: !cola y !pos");
    if (info.levelInfo) add("nivel actual: !nivel e !intentos");
    return out.empty() ? "ahora no hay comandos disponibles" : out;
}

}
