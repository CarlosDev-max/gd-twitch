#include "LevelFetcher.hpp"
#include "Module.hpp"

using namespace geode::prelude;

namespace gdt {

void LevelFetcher::cancel() {
    m_search.cancel();
    m_rank.cancel();
    m_busy = false;
}

void LevelFetcher::tick(RequestQueue& queue, geode::Function<void(int)>& changed) {
    auto now = std::chrono::steady_clock::now();
    if (m_busy || now - m_last < std::chrono::seconds(2)) return;

    int levelId = 0;
    for (auto const& item : queue.items()) {
        if (item.info != InfoState::Pending) continue;
        if (auto it = m_retryAfter.find(item.levelId); it != m_retryAfter.end() && now < it->second) continue;
        levelId = item.levelId;
        break;
    }
    if (!levelId) return;
    m_busy = true;
    m_last = now;

    auto request = web::WebRequest();
    request.userAgent("")  // el servidor de GD rechaza otros user agents
        .header("Content-Type", "application/x-www-form-urlencoded")
        .bodyString(fmt::format("type=0&str={}&secret=Wmfd2893gb7", levelId))
        .timeout(asp::Duration::fromSecs(10));

    // `queue` y `changed` viven tanto como el módulo, que nunca se destruye
    m_search.spawn(request.post("https://www.boomlings.com/database/getGJLevels21.php"),
        [this, levelId, &queue, &changed](web::WebResponse response) {
            m_busy = false;
            auto body = response.string().unwrapOr("");
            auto data = response.ok() ? parseLevelSearch(body, levelId) : std::nullopt;
            auto item = queue.find(levelId);
            if (!item) return;  // ya lo sacaron de la cola
            if (data) {
                item->info = InfoState::Ready;
                item->name = data->name;
                item->creator = data->creator;
                item->difficulty = levelSummary(*data);
                item->unrated = data->stars <= 0;
                item->platformer = data->platformer;
                item->lengthIndex = data->lengthIndex;
                bool demon = data->demon, extreme = data->extreme, platformer = data->platformer;
                changed(levelId);
                if (demon && settingBool("requests-fetch-tiers")) {
                    // hasta que llegue el tier no se pide otro nivel (cancelaría esta consulta)
                    m_busy = true;
                    this->fetchRank(levelId, extreme, platformer, queue, changed);
                }
            } else if (response.ok() && body == "-1") {
                item->info = InfoState::Missing;
                changed(levelId);
            } else {
                log::warn("No se pudieron pedir los datos del nivel {} (codigo {})", levelId, response.code());
                m_retryAfter[levelId] = std::chrono::steady_clock::now() + std::chrono::seconds(60);
            }
        });
}

void LevelFetcher::fetchRank(int levelId, bool extreme, bool platformer, RequestQueue& queue,
                             geode::Function<void(int)>& changed) {
    // AREDL tiene una lista aparte para los niveles de plataforma
    auto url = extreme
        ? fmt::format("https://api.aredl.net/v2/api/{}/levels/{}", platformer ? "arepl" : "aredl", levelId)
        : fmt::format("https://gdladder.com/api/levels/{}", levelId);
    auto request = web::WebRequest();
    request.timeout(asp::Duration::fromSecs(10));
    m_rank.spawn(request.get(url), [this, levelId, extreme, platformer, &queue, &changed](web::WebResponse response) {
        m_busy = false;
        auto item = queue.find(levelId);
        if (!item || !response.ok()) return;  // el tier es un extra: si falla, se omite
        auto json = response.json();
        if (!json) return;
        auto value = json.unwrap();
        if (extreme) {
            // cualquiera de los dos datos puede faltar
            std::optional<int> position;
            std::optional<double> enjoyment;
            if (auto p = value["position"].asInt(); p.isOk()) position = static_cast<int>(p.unwrap());
            if (auto e = value["edel_enjoyment"].asDouble(); e.isOk()) enjoyment = e.unwrap();
            bool pending = value["is_edel_pending"].asBool().unwrapOr(false);
            auto rank = extremeRank(position, enjoyment, pending);
            if (platformer && rank.starts_with("AREDL")) rank.replace(0, 5, "AREPL");
            if (rank.empty()) return;
            item->rank = rank;
        } else {
            auto rating = value["Rating"].asDouble();
            if (rating.isErr()) return;
            item->rank = fmt::format("GDDL tier {}", static_cast<int>(rating.unwrap() + .5));
        }
        changed(levelId);
    });
}

}
