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

    // Qué hay prendido, para armar la respuesta de !gd
    struct HelpInfo {
        bool effects = false;     // "!fx" gratis disponible
        bool requests = false;    // se aceptan pedidos
        bool queueInfo = false;   // !cola y !pos
        bool levelInfo = false;   // !nivel e !intentos
    };
    // Solo nombra lo que funciona en ese momento
    std::string helpAnswer(HelpInfo const& info);
}
