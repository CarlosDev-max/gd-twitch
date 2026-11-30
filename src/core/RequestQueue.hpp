#pragma once
#include <deque>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace gdt {
    // Pending: todavía no se consultó. Missing: el servidor dijo que no existe.
    enum class InfoState { Pending, Ready, Missing };

    struct LevelRequest {
        int levelId = 0;
        std::string login, displayName;
        InfoState info = InfoState::Pending;
        std::string name, creator, difficulty;
        std::string rank;  // tier de GDDL o puesto en AREDL
        bool unrated = false, platformer = false;  // para los filtros; no se guardan
        int lengthIndex = -1;  // igual que LevelData::lengthIndex; tampoco se guarda
        bool paid = false;  // entró con un canje
    };

    // Qué niveles acepta el streamer una vez que se conocen sus datos
    struct LevelFilter {
        bool onlyRated = false;
        bool allowPlatformer = true;
        int maxLength = 4;  // largo máximo de un nivel normal: 2 medio, 3 largo, 4 XL
    };
    // Motivo por el que el nivel no pasa el filtro, o nullptr si pasa
    char const* filterReason(LevelRequest const& request, LevelFilter const& filter);

    struct RequestRules {
        size_t maxQueue = 50;
        size_t maxPerUser = 2;  // 0 = sin límite (canjes de puntos)
        bool rejectPlayed = false;
        bool paidFirst = false;  // los canjes van delante de los gratis
    };

    enum class AddResult { Added, Closed, Duplicate, QueueFull, UserLimit, Blocked, Played };

    class RequestQueue {
    public:
        bool open = true;
        AddResult add(LevelRequest request, RequestRules const& rules);
        std::optional<LevelRequest> take(int levelId);
        bool removeLastOf(std::string_view login);
        size_t removeAllOf(std::string_view login);
        void clear() { m_items.clear(); }
        std::deque<LevelRequest> const& items() const { return m_items; }
        LevelRequest* find(int levelId);
        // Lugar en la cola contando desde 1; 0 si no está
        size_t position(int levelId) const;
        // Respuesta a !cola: cuántos hay y cuáles siguen
        std::string summary(size_t howMany) const;
        // Respuesta a !pos: los pedidos de ese usuario y su lugar
        std::string positionsOf(std::string_view login) const;
        // La cola entera como texto, para pegarla en otro lado
        std::string exportText() const;
        // "Saltar": el nivel pasa al final
        bool moveToBack(int levelId);
        // !reqtop: el nivel pasa a ser el siguiente
        bool moveToFront(int levelId);
        // !cambiar: otro nivel en el lugar del último pedido de ese usuario.
        // nullopt si no tiene ninguno en la cola.
        std::optional<AddResult> swapLast(std::string_view login, int levelId, RequestRules const& rules);

        // Niveles que el streamer ya abrió. No se guardan: valen mientras el juego sigue abierto
        void markPlayed(int levelId, std::string requester = "") { m_played[levelId] = std::move(requester); }
        // Quién había pedido un nivel que ya se abrió; vacío si no vino de la cola
        std::string requesterOf(int levelId) const {
            auto it = m_played.find(levelId);
            return it == m_played.end() ? std::string() : it->second;
        }
        // Los niveles bloqueados salen de la cola y no se pueden volver a pedir
        void block(int levelId);
        void unblock(int levelId) { m_blocked.erase(levelId); }
        void unblockAll() { m_blocked.clear(); }
        std::set<int> const& blocked() const { return m_blocked; }

        std::string serialize() const;
        void deserialize(std::string_view data);
        std::string serializeBlocked() const;
        void deserializeBlocked(std::string_view data);
        // IDs de nivel: solo dígitos, entre 3 y 10, y que entren en un int
        static std::optional<int> parseLevelId(std::string_view s);
        // Busca el ID en lo que escribió el espectador: acepta "#128", "128," o "juga el 128 porfa"
        static std::optional<int> findLevelId(std::string_view message);
    private:
        std::deque<LevelRequest> m_items;
        std::set<int> m_blocked;
        std::map<int, std::string> m_played;
    };
}
