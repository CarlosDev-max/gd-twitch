#pragma once
#include <optional>
#include <string>
#include <string_view>

namespace gdt {
    struct LevelData {
        std::string name, creator, difficulty;
        int stars = 0;
        bool demon = false;
        bool extreme = false;
    };

    // Respuesta de getGJLevels21.php: niveles#creadores#canciones#página#hash
    // nullopt si el nivel pedido no está en la respuesta.
    std::optional<LevelData> parseLevelSearch(std::string_view body, int levelId);

    // Texto de la cola para un extreme, con lo que traiga AREDL: puesto y enjoyment de EDEL
    // (de 0 a 100). Vacío si no hay ninguno de los dos.
    std::string extremeRank(std::optional<int> position, std::optional<double> edelEnjoyment, bool edelPending);
}
