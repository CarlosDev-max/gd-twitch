#include "Requests.hpp"
#include "../core/Text.hpp"
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

namespace gdt {

void Requests::load() {
    m_queue.deserialize(Mod::get()->getSavedValue<std::string>("request-queue", ""));
    m_queue.open = Mod::get()->getSavedValue<bool>("requests-open", true);
}

void Requests::save() {
    ++m_revision;
    Mod::get()->setSavedValue<std::string>("request-queue", m_queue.serialize());
    Mod::get()->setSavedValue<bool>("requests-open", m_queue.open);
}

void Requests::setOpen(bool open) {
    m_queue.open = open;
    this->save();
}
void Requests::remove(int levelId) {
    if (m_queue.take(levelId)) this->save();
}
void Requests::clear() {
    m_queue.clear();
    this->save();
}
void Requests::onClearUser(std::string const& login) {
    if (m_queue.removeAllOf(login)) this->save();
}

void Requests::onChat(ChatMessage const& msg) {
    auto words = text::words(msg.text);
    if (words.empty()) return;
    auto cmd = text::lower(words[0]);

    if (cmd == "!unreq") {
        if (m_queue.removeLastOf(msg.login)) this->save();
        return;
    }
    if (msg.canModerate()) {
        if (cmd == "!reqopen") return this->setOpen(true);
        if (cmd == "!reqclose") return this->setOpen(false);
        if (cmd == "!reqclear") return this->clear();
        if (cmd == "!reqdel" && words.size() >= 2) {
            if (auto levelId = RequestQueue::parseLevelId(words[1])) this->remove(*levelId);
            return;
        }
    }
    if ((cmd != "!req" && cmd != "!request") || words.size() < 2) return;
    if (settingBool("requests-subs-only") && !msg.subscriber && !msg.canModerate()) return;
    auto levelId = RequestQueue::parseLevelId(words[1]);
    if (!levelId) return;

    auto name = text::toAscii(msg.displayName);
    if (name.empty()) name = msg.login;
    RequestRules rules{
        static_cast<size_t>(settingInt("requests-max-queue")),
        static_cast<size_t>(settingInt("requests-max-per-user")),
    };
    if (m_queue.add({*levelId, msg.login, name}, rules) != AddResult::Added) return;
    this->save();
    if (settingBool("requests-notify") && !PlayLayer::get()) {
        Notification::create(fmt::format("{} pidio el nivel {}", name, *levelId), NotificationIcon::Info)->show();
    }
}

void Requests::play(int levelId) {
    // cambiar de escena en un nivel o en el editor puede hacer perder progreso
    if (PlayLayer::get() || LevelEditorLayer::get()) {
        Notification::create("Primero sali del nivel", NotificationIcon::Warning)->show();
        return;
    }
    this->remove(levelId);
    auto search = GJSearchObject::create(SearchType::Search, std::to_string(levelId));
    CCDirector::get()->replaceScene(CCTransitionFade::create(.5f, LevelBrowserLayer::scene(search)));
}

}
