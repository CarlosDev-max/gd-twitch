#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gdt::moderation {
    // "uno, dos tres cosas,  cuatro" -> {"uno", "dos tres cosas", "cuatro"} (en minúsculas, sin acentos)
    std::vector<std::string> parseList(std::string_view commaSeparated);
    bool isListedUser(std::vector<std::string> const& users, std::string_view login);
    // Compara palabras o frases completas: bloquear "ano" no bloquea "mano".
    // Con un asterisco al final se bloquea todo lo que empiece así: "spam*" tapa "spammer".
    bool containsBlocked(std::vector<std::string> const& blocked, std::string_view text);
    bool containsLink(std::string_view text);
}
