#pragma once
#include <algorithm>
#include <cmath>

namespace gdt {
    // Valor siguiente (direction > 0) o anterior para un control con flechas: salta al
    // múltiplo de `step` que sigue, sin salirse de [min, max].
    // Ej.: con paso 5, de 1 se pasa a 5 y no a 6.
    inline double stepValue(double value, double step, double min, double max, int direction) {
        double k = value / step;
        double next = direction > 0 ? (std::floor(k + 1e-6) + 1) * step : (std::ceil(k - 1e-6) - 1) * step;
        return std::clamp(next, min, max);
    }
}
