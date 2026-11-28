#include "RequestQueue.hpp"
#include <algorithm>
#include <charconv>

namespace gdt {

AddResult RequestQueue::add(LevelRequest r, RequestRules const& rules) {
    if (!open) return AddResult::Closed;
    size_t mine = 0;
    for (auto& item : m_items) {
        if (item.levelId == r.levelId) return AddResult::Duplicate;
        if (item.login == r.login) ++mine;
    }
    if (m_items.size() >= rules.maxQueue) return AddResult::QueueFull;
    if (mine >= rules.maxPerUser) return AddResult::UserLimit;
    m_items.push_back(std::move(r));
    return AddResult::Added;
}

std::optional<LevelRequest> RequestQueue::take(int levelId) {
    auto it = std::find_if(m_items.begin(), m_items.end(), [&](auto& r) { return r.levelId == levelId; });
    if (it == m_items.end()) return std::nullopt;
    auto out = std::move(*it);
    m_items.erase(it);
    return out;
}

bool RequestQueue::removeLastOf(std::string_view login) {
    for (auto it = m_items.rbegin(); it != m_items.rend(); ++it) {
        if (it->login == login) {
            m_items.erase(std::next(it).base());
            return true;
        }
    }
    return false;
}

size_t RequestQueue::removeAllOf(std::string_view login) {
    return std::erase_if(m_items, [&](auto& r) { return r.login == login; });
}

std::optional<int> RequestQueue::parseLevelId(std::string_view s) {
    if (s.size() < 3 || s.size() > 10) return std::nullopt;
    int value = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || ptr != s.data() + s.size() || value <= 0) return std::nullopt;
    return value;
}

// Una request por línea: id \t login \t nombre
std::string RequestQueue::serialize() const {
    std::string out;
    for (auto& r : m_items)
        out += std::to_string(r.levelId) + '\t' + r.login + '\t' + r.displayName + '\n';
    return out;
}

void RequestQueue::deserialize(std::string_view data) {
    m_items.clear();
    while (!data.empty()) {
        auto nl = data.find('\n');
        auto line = data.substr(0, nl);
        data = nl == std::string_view::npos ? std::string_view{} : data.substr(nl + 1);
        auto t1 = line.find('\t');
        if (t1 == std::string_view::npos) continue;
        auto t2 = line.find('\t', t1 + 1);
        if (t2 == std::string_view::npos) continue;
        auto id = parseLevelId(line.substr(0, t1));
        if (!id) continue;
        m_items.push_back({*id, std::string(line.substr(t1 + 1, t2 - t1 - 1)), std::string(line.substr(t2 + 1))});
    }
}

}
