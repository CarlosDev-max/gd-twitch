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
}
