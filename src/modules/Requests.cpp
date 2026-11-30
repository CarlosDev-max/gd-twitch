#include "Requests.hpp"
#include "../App.hpp"
#include "../core/Text.hpp"
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

namespace gdt {

void Requests::load() {
    m_queue.deserialize(Mod::get()->getSavedValue<std::string>("request-queue", ""));
    m_queue.deserializeBlocked(Mod::get()->getSavedValue<std::string>("blocked-levels", ""));
    m_queue.open = Mod::get()->getSavedValue<bool>("requests-open", true);
    m_onInfo = [this](int levelId) { this->infoChanged(levelId); };
}

void Requests::save() {
    ++m_revision;
    Mod::get()->setSavedValue<std::string>("request-queue", m_queue.serialize());
    Mod::get()->setSavedValue<std::string>("blocked-levels", m_queue.serializeBlocked());
    Mod::get()->setSavedValue<bool>("requests-open", m_queue.open);
}

void Requests::setOpen(bool open) {
    m_queue.open = open;
    this->save();
}
void Requests::remove(int levelId) {
    if (m_queue.take(levelId)) this->save();
}
void Requests::skip(int levelId) {
    if (m_queue.moveToBack(levelId)) this->save();
}
void Requests::block(int levelId) {
    m_queue.block(levelId);
    this->save();
}
void Requests::unblockAll() {
    m_queue.unblockAll();
    this->save();
}
void Requests::clear() {
    m_queue.clear();
    this->save();
}
void Requests::onClearUser(std::string const& login) {
    if (m_queue.removeAllOf(login)) this->save();
}

void Requests::onTick() {
    if (settingBool("requests-fetch-info")) m_fetcher.tick(m_queue, m_onInfo);
}

void Requests::infoChanged(int levelId) {
    auto item = m_queue.find(levelId);
    // a quien pagó con puntos hay que decirle cómo recuperarlos
    auto refund = item && item->paid ? ". Pedile al streamer que te devuelva los puntos" : "";
    if (item && item->info == InfoState::Missing && settingBool("requests-reject-missing")) {
        App::get().reply(fmt::format("@{} el nivel {} no existe, lo saque de la cola{}", item->login, levelId, refund), "");
        m_queue.take(levelId);
    } else if (item) {
        auto limit = settingString("requests-max-length");
        LevelFilter filter{settingBool("requests-only-rated"), settingBool("requests-allow-platformer"),
            limit == "medio" ? 2 : limit == "largo" ? 3 : 4};
        if (auto why = filterReason(*item, filter)) {
            App::get().reply(fmt::format("@{} saque el nivel {}: {}{}", item->login, levelId, why, refund), "");
            m_queue.take(levelId);
        }
    }
    this->save();
}

bool Requests::submit(std::string const& login, std::string const& name, std::string const& input,
                      std::string const& replyTo, bool paid) {
    auto answer = [&](std::string const& message) {
        App::get().reply("@" + login + " " + message, replyTo);
    };
    auto levelId = RequestQueue::findLevelId(input);
    if (!levelId) {
        answer("manda solo el ID del nivel, por ejemplo: !req 128");
        return false;
    }
    LevelRequest request{*levelId, login, name};
    request.paid = paid;
    RequestRules rules{
        static_cast<size_t>(settingInt("requests-max-queue")),
        paid ? 0 : static_cast<size_t>(settingInt("requests-max-per-user")),
        settingBool("requests-no-repeat"),
        settingBool("requests-paid-first"),
    };
    switch (m_queue.add(std::move(request), rules)) {
        case AddResult::Added: break;
        case AddResult::Closed: answer("la cola esta cerrada"); return false;
        case AddResult::Duplicate: answer("ese nivel ya esta en la cola"); return false;
        case AddResult::QueueFull: answer("la cola esta llena"); return false;
        case AddResult::UserLimit: answer("ya tenes el maximo de pedidos en la cola"); return false;
        case AddResult::Blocked: answer("ese nivel esta bloqueado"); return false;
        case AddResult::Played: answer("ese nivel ya se jugo"); return false;
    }
    this->save();
    answer(fmt::format("agregue el nivel {} (lugar {})", *levelId, m_queue.position(*levelId)));
    if (!PlayLayer::get()) {  // en un nivel ni se ve ni se oye nada
        if (settingBool("requests-notify"))
            Notification::create(fmt::format("{} pidio el nivel {}", name, *levelId), NotificationIcon::Info)->show();
        if (settingBool("requests-sound")) FMODAudioEngine::sharedEngine()->playEffect("reward01.ogg");
    }
    return true;
}

void Requests::swap(ChatMessage const& msg, std::string const& input) {
    auto answer = [&](std::string const& message) {
        App::get().reply("@" + msg.login + " " + message, msg.id);
    };
    auto levelId = RequestQueue::findLevelId(input);
    if (!levelId) return answer("manda el ID del nivel nuevo, por ejemplo: !cambiar 128");
    RequestRules rules;
    rules.rejectPlayed = settingBool("requests-no-repeat");
    auto result = m_queue.swapLast(msg.login, *levelId, rules);
    if (!result) return answer("no tenes pedidos para cambiar");
    switch (*result) {
        case AddResult::Added:
            this->save();
            return answer(fmt::format("cambie tu pedido por el nivel {} (lugar {})", *levelId,
                m_queue.position(*levelId)));
        case AddResult::Closed: return answer("la cola esta cerrada");
        case AddResult::Duplicate: return answer("ese nivel ya esta en la cola");
        case AddResult::Blocked: return answer("ese nivel esta bloqueado");
        case AddResult::Played: return answer("ese nivel ya se jugo");
        default: return;
    }
}

bool Requests::infoCooldownOver() {
    auto now = std::chrono::steady_clock::now();
    if (now - m_lastInfo < std::chrono::seconds(8)) return false;
    m_lastInfo = now;
    return true;
}

void Requests::onChat(ChatMessage const& msg) {
    auto words = text::words(msg.text);
    if (words.empty()) return;
    auto cmd = text::lower(words[0]);

    bool wantsQueue = cmd == "!cola" || cmd == "!queue";
    bool wantsPosition = cmd == "!pos" || cmd == "!mipos";
    if (wantsQueue || wantsPosition) {
        // sin la app no hay con qué responder; la pausa evita que el chat lo use para llenar todo
        if (settingBool("requests-chat-info") && App::get().appConnected() && this->infoCooldownOver()) {
            auto answer = wantsQueue ? m_queue.summary(3) : m_queue.positionsOf(msg.login);
            App::get().reply("@" + msg.login + " " + answer, msg.id);
        }
        return;
    }

    if (cmd == "!unreq") {
        if (m_queue.removeLastOf(msg.login)) this->save();
        return;
    }
    if (msg.canModerate()) {
        auto target = words.size() >= 2 ? RequestQueue::parseLevelId(words[1]) : std::nullopt;
        if (cmd == "!reqopen") return this->setOpen(true);
        if (cmd == "!reqclose") return this->setOpen(false);
        if (cmd == "!reqclear") return this->clear();
        if (cmd == "!reqdel") { if (target) this->remove(*target); return; }
        if (cmd == "!reqtop") {
            if (target && m_queue.moveToFront(*target)) this->save();
            return;
        }
        if (cmd == "!reqban") { if (target) this->block(*target); return; }
        if (cmd == "!requnban") {
            if (target) m_queue.unblock(*target), this->save();
            return;
        }
    }
    bool wantsSwap = cmd == "!cambiar" || cmd == "!reqswap";
    if ((cmd != "!req" && cmd != "!request" && !wantsSwap) || words.size() < 2) return;
    if (settingBool("requests-subs-only") && !msg.subscriber && !msg.canModerate()) return;

    auto name = text::toAscii(msg.displayName);
    if (name.empty()) name = msg.login;
    // todo lo que sigue al comando, por si el ID no es la primera palabra
    auto arguments = msg.text.substr(msg.text.find(words[0]) + words[0].size());
    if (wantsSwap) return this->swap(msg, arguments);
    this->submit(msg.login, name, arguments, msg.id, false);
}

bool Requests::canPlay() {
    // cambiar de escena en un nivel o en el editor puede hacer perder progreso
    if (!PlayLayer::get() && !LevelEditorLayer::get()) return true;
    Notification::create("Primero sali del nivel", NotificationIcon::Warning)->show();
    return false;
}

void Requests::play(int levelId) {
    if (!this->canPlay()) return;
    if (auto item = m_queue.find(levelId); item && settingBool("requests-announce")) {
        auto name = item->name.empty() ? std::string() : " (" + item->name + ")";
        App::get().reply(fmt::format("Ahora toca el nivel {}{}, pedido por @{}", levelId, name, item->login), "");
    }
    auto item = m_queue.find(levelId);
    m_queue.markPlayed(levelId, item ? item->displayName : std::string());
    this->remove(levelId);
    auto search = GJSearchObject::create(SearchType::Search, std::to_string(levelId));
    CCDirector::get()->replaceScene(CCTransitionFade::create(.5f, LevelBrowserLayer::scene(search)));
}

void Requests::completed(int levelId, std::string const& levelName) {
    auto requester = m_queue.requesterOf(levelId);
    if (!this->enabled() || requester.empty() || !settingBool("requests-announce")) return;
    // una sola vez, aunque se vuelva a ganar
    if (!m_celebrated.insert(levelId).second) return;
    auto name = levelName.empty() ? std::to_string(levelId) : levelName;
    App::get().reply(fmt::format("GG! Nivel completado: {}, pedido por {}", name, requester), "");
}

void Requests::playRandom() {
    auto const& items = m_queue.items();
    if (items.empty()) return;
    this->play(items[random::generate(size_t{0}, items.size())].levelId);
}

}
