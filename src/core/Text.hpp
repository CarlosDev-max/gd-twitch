#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace gdt::text {
    std::string lower(std::string_view s);
    std::vector<std::string> words(std::string_view s);
    // Las fuentes de GD solo dibujan bien ASCII: saca acentos y descarta el resto (emojis, etc.)
    std::string toAscii(std::string_view utf8);
    std::string truncate(std::string s, size_t max);
    // "siiiiiiiiii!!!!!!!!" -> "siiii!!!!": ningún caracter seguido más de `maxRun` veces.
    // Los dígitos no se tocan, para no cambiar números.
    std::string squeeze(std::string_view s, size_t maxRun);
    // Acepta "Canal", "#canal", "@canal" o "https://twitch.tv/canal". Devuelve "" si no es válido.
    std::string normalizeChannel(std::string_view input);
}
