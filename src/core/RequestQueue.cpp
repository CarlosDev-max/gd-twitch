#include "RequestQueue.hpp"
#include "Text.hpp"
#include <algorithm>
#include <charconv>
#include <vector>

namespace gdt {

char const* filterReason(LevelRequest const& request, LevelFilter const& filter) {
    if (request.info != InfoState::Ready) return nullptr;
    if (filter.onlyRated && request.unrated) return "no tiene rate";
    if (!filter.allowPlatformer && request.platformer) return "es de plataforma";
    if (!request.platformer && request.lengthIndex > filter.maxLength) return "es demasiado largo";
    return nullptr;
}

AddResult RequestQueue::add(LevelRequest r, RequestRules const& rules) {
    if (!open) return AddResult::Closed;
    if (m_blocked.contains(r.levelId)) return AddResult::Blocked;
    if (rules.rejectPlayed && m_played.contains(r.levelId)) return AddResult::Played;
    size_t mine = 0;
    for (auto& item : m_items) {
        if (item.levelId == r.levelId) return AddResult::Duplicate;
        if (item.login == r.login) ++mine;
    }
    if (m_items.size() >= rules.maxQueue) return AddResult::QueueFull;
    if (rules.maxPerUser && mine >= rules.maxPerUser) return AddResult::UserLimit;
    auto spot = m_items.end();
    // detrás de los canjes que ya estaban, delante del primer pedido gratis
    if (rules.paidFirst && r.paid)
        spot = std::find_if(m_items.begin(), m_items.end(), [](auto& item) { return !item.paid; });
    m_items.insert(spot, std::move(r));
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

std::optional<int> RequestQueue::findLevelId(std::string_view message) {
    std::optional<int> found;
    for (auto const& raw : text::words(message)) {
        std::string_view word = raw;
        if (word.starts_with('#')) word.remove_prefix(1);
        while (!word.empty() && (word.back() == ',' || word.back() == '.' || word.back() == '!'))
            word.remove_suffix(1);
        auto id = parseLevelId(word);
        if (!id) continue;
        if (found) return std::nullopt;  // con dos números no se sabe cuál es
        found = id;
    }
    return found;
}

LevelRequest* RequestQueue::find(int levelId) {
    for (auto& item : m_items)
        if (item.levelId == levelId) return &item;
    return nullptr;
}

size_t RequestQueue::position(int levelId) const {
    for (size_t i = 0; i < m_items.size(); ++i)
        if (m_items[i].levelId == levelId) return i + 1;
    return 0;
}

static std::string label(LevelRequest const& r) {
    return r.name.empty() ? std::to_string(r.levelId) : r.name + " (" + std::to_string(r.levelId) + ")";
}

std::string RequestQueue::summary(size_t howMany) const {
    std::string state = open ? "abierta" : "cerrada";
    if (m_items.empty()) return "la cola esta " + state + " y no hay niveles";
    std::string out = "cola " + state + " con " + std::to_string(m_items.size()) + ". Siguen: ";
    for (size_t i = 0; i < m_items.size() && i < howMany; ++i) {
        if (i) out += ", ";
        out += label(m_items[i]);
    }
    return out;
}

std::string RequestQueue::positionsOf(std::string_view login) const {
    std::string out;
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i].login != login) continue;
        out += out.empty() ? "tus pedidos: " : ", ";
        out += label(m_items[i]) + " en el lugar " + std::to_string(i + 1);
    }
    return out.empty() ? "no tenes pedidos en la cola" : out;
}

std::string RequestQueue::exportText() const {
    std::string out;
    for (size_t i = 0; i < m_items.size(); ++i) {
        auto const& r = m_items[i];
        out += std::to_string(i + 1) + ". " + std::to_string(r.levelId);
        if (!r.name.empty()) out += " - " + r.name;
        out += " (pidio " + r.displayName + ")\n";
    }
    return out;
}

bool RequestQueue::moveToBack(int levelId) {
    auto item = this->take(levelId);
    if (!item) return false;
    m_items.push_back(std::move(*item));
    return true;
}

bool RequestQueue::moveToFront(int levelId) {
    auto item = this->take(levelId);
    if (!item) return false;
    m_items.push_front(std::move(*item));
    return true;
}

std::optional<AddResult> RequestQueue::swapLast(std::string_view login, int levelId, RequestRules const& rules) {
    auto mine = std::find_if(m_items.rbegin(), m_items.rend(), [&](auto& r) { return r.login == login; });
    if (mine == m_items.rend()) return std::nullopt;
    if (!open) return AddResult::Closed;
    if (m_blocked.contains(levelId)) return AddResult::Blocked;
    if (rules.rejectPlayed && m_played.contains(levelId)) return AddResult::Played;
    if (this->find(levelId)) return AddResult::Duplicate;
    // los datos del nivel anterior no sirven: se vuelven a consultar
    LevelRequest next{levelId, mine->login, mine->displayName};
    next.paid = mine->paid;
    *mine = std::move(next);
    return AddResult::Added;
}

void RequestQueue::block(int levelId) {
    m_blocked.insert(levelId);
    this->take(levelId);
}

static std::string clean(std::string s) {
    for (auto& c : s)
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}

// Una request por línea: id, login, nombre, estado, nivel, creador, dificultad, puesto, canje
// (las líneas de la v0.1 solo tienen los tres primeros campos)
std::string RequestQueue::serialize() const {
    std::string out;
    for (auto& r : m_items) {
        out += std::to_string(r.levelId);
        for (auto const& field : {r.login, r.displayName, std::to_string(static_cast<int>(r.info)),
                                  r.name, r.creator, r.difficulty, r.rank, std::string(r.paid ? "1" : "0")}) {
            out += '\t' + clean(field);
        }
        out += '\n';
    }
    return out;
}

void RequestQueue::deserialize(std::string_view data) {
    m_items.clear();
    while (!data.empty()) {
        auto nl = data.find('\n');
        auto line = data.substr(0, nl);
        data = nl == std::string_view::npos ? std::string_view{} : data.substr(nl + 1);
        std::vector<std::string> f;
        while (true) {
            auto tab = line.find('\t');
            f.emplace_back(line.substr(0, tab));
            if (tab == std::string_view::npos) break;
            line.remove_prefix(tab + 1);
        }
        if (f.size() < 3) continue;
        auto id = parseLevelId(f[0]);
        if (!id) continue;
        LevelRequest r{*id, f[1], f[2]};
        if (f.size() >= 8) {
            if (f[3] == "1") r.info = InfoState::Ready;
            if (f[3] == "2") r.info = InfoState::Missing;
            r.name = f[4]; r.creator = f[5]; r.difficulty = f[6]; r.rank = f[7];
        }
        if (f.size() >= 9) r.paid = f[8] == "1";
        m_items.push_back(std::move(r));
    }
}

std::string RequestQueue::serializeBlocked() const {
    std::string out;
    for (int id : m_blocked) out += std::to_string(id) + ',';
    return out;
}

void RequestQueue::deserializeBlocked(std::string_view data) {
    m_blocked.clear();
    while (!data.empty()) {
        auto comma = data.find(',');
        if (auto id = parseLevelId(data.substr(0, comma))) m_blocked.insert(*id);
        data = comma == std::string_view::npos ? std::string_view{} : data.substr(comma + 1);
    }
}

}
