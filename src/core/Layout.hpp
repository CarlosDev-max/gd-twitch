#pragma once
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace gdt::layout {
    // Parte el texto en como mucho maxLines líneas. fits(índice, línea) dice si entra.
    std::vector<std::string> wrap(std::string_view text, size_t maxLines,
                                  std::function<bool(size_t, std::string const&)> const& fits);

    struct Point { float x = 0, y = 0; };
    // fx, fy: 0 = pegado a la izquierda / abajo, 1 = pegado a la derecha / arriba
    Point place(float screenW, float screenH, float w, float h, float margin, float fx, float fy);
    // La inversa de place, para guardar la posición después de arrastrar
    Point fraction(float screenW, float screenH, float w, float h, float margin, Point position);
}
