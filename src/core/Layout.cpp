#include "Layout.hpp"
#include "Text.hpp"
#include <algorithm>

namespace gdt::layout {

std::vector<std::string> wrap(std::string_view text, size_t maxLines,
                              std::function<bool(size_t, std::string const&)> const& fits) {
    std::vector<std::string> lines;
    if (maxLines == 0) return lines;
    auto words = text::words(text);
    std::string current;
    size_t i = 0;
    bool cut = false;
    while (i < words.size()) {
        auto index = lines.size();
        auto candidate = current.empty() ? words[i] : current + " " + words[i];
        if (fits(index, candidate)) {
            current = std::move(candidate);
            ++i;
            continue;
        }
        if (current.empty()) {
            // una palabra sola que no entra: se corta por letras (al menos una, para avanzar)
            size_t n = 1;
            while (n < words[i].size() && fits(index, words[i].substr(0, n + 1))) ++n;
            current = words[i].substr(0, n);
            words[i].erase(0, n);
            if (words[i].empty()) ++i;
            if (i >= words.size()) break;
        }
        if (lines.size() + 1 == maxLines) {
            cut = true;
            break;
        }
        lines.push_back(std::move(current));
        current.clear();
    }
    if (!current.empty()) {
        if (cut) {
            while (!current.empty() && !fits(lines.size(), current + "...")) current.pop_back();
            current += "...";
        }
        lines.push_back(std::move(current));
    }
    return lines;
}

Point place(float screenW, float screenH, float w, float h, float margin, float fx, float fy) {
    float freeW = std::max(0.f, screenW - w - margin * 2);
    float freeH = std::max(0.f, screenH - h - margin * 2);
    return {margin + freeW * std::clamp(fx, 0.f, 1.f), margin + freeH * std::clamp(fy, 0.f, 1.f)};
}

Point fraction(float screenW, float screenH, float w, float h, float margin, Point p) {
    float freeW = screenW - w - margin * 2;
    float freeH = screenH - h - margin * 2;
    return {
        freeW > 0 ? std::clamp((p.x - margin) / freeW, 0.f, 1.f) : 0.f,
        freeH > 0 ? std::clamp((p.y - margin) / freeH, 0.f, 1.f) : 0.f,
    };
}

}
