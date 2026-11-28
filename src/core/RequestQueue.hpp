#pragma once
#include <deque>
#include <optional>
#include <string>
#include <string_view>

namespace gdt {
    struct LevelRequest {
        int levelId = 0;
        std::string login, displayName;
    };

    struct RequestRules {
        size_t maxQueue = 50;
        size_t maxPerUser = 2;
    };

    enum class AddResult { Added, Closed, Duplicate, QueueFull, UserLimit };

    class RequestQueue {
    public:
        bool open = true;
        AddResult add(LevelRequest request, RequestRules const& rules);
        std::optional<LevelRequest> take(int levelId);
        bool removeLastOf(std::string_view login);
        size_t removeAllOf(std::string_view login);
        void clear() { m_items.clear(); }
        std::deque<LevelRequest> const& items() const { return m_items; }
        std::string serialize() const;
        void deserialize(std::string_view data);
        // IDs de nivel: solo dígitos, entre 3 y 10, y que entren en un int
        static std::optional<int> parseLevelId(std::string_view s);
    private:
        std::deque<LevelRequest> m_items;
    };
}
