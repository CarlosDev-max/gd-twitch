#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace gdt {
    // Lo que se sabe del nivel que se está jugando
    struct PlayingLevel {
        int id = 0;  // 0: nivel propio sin subir
        std::string name, creator;
        int attempts = 0, best = 0;  // best: porcentaje en modo normal
        bool platformer = false;
        std::string requester;  // quién lo pidió, si salió de la cola
    };

    // Respuesta a !nivel y !intentos. `level` es nullptr si no se está jugando nada.
    // nullopt si el mensaje no es ninguno de esos comandos.
    std::optional<std::string> levelCommandAnswer(std::string_view command, PlayingLevel const* level);
}
