#pragma once
#include "../core/LevelData.hpp"
#include "../core/RequestQueue.hpp"
#include <Geode/Geode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <chrono>
#include <map>

namespace gdt {
    // Completa los datos de los pedidos: nombre, creador y dificultad desde el servidor de GD,
    // y para los demons el tier de GDDL o el puesto en AREDL. De a un nivel y sin apuro,
    // para no abusar de ningún servidor.
    class LevelFetcher {
    public:
        // Se llama en cada frame; `changed` corre cuando se actualizó la cola
        void tick(RequestQueue& queue, geode::Function<void(int levelId)>& changed);
        void cancel();
    private:
        void fetchRank(int levelId, bool extreme, bool platformer, RequestQueue& queue,
                       geode::Function<void(int)>& changed);
        geode::async::TaskHolder<geode::utils::web::WebResponse> m_search;
        geode::async::TaskHolder<geode::utils::web::WebResponse> m_rank;
        std::map<int, std::chrono::steady_clock::time_point> m_retryAfter;
        std::chrono::steady_clock::time_point m_last{};
        bool m_busy = false;
    };
}
