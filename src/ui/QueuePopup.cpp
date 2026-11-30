#include "Popups.hpp"
#include "Common.hpp"
#include "../App.hpp"
#include <Geode/ui/Notification.hpp>

using namespace geode::prelude;

namespace gdt {
namespace {

class QueuePopup : public Popup {
protected:
    static constexpr int kPerPage = 4;
    CCNode* m_content = nullptr;
    int m_page = 0;
    unsigned m_seen = 0;

public:
    bool init() override {
        if (!Popup::init(420.f, 270.f)) return false;
        this->setTitle("Level requests");
        m_content = CCNode::create();
        m_mainLayer->addChild(m_content);
        this->rebuild();
        this->schedule(schedule_selector(QueuePopup::watch), .25f);
        return true;
    }

protected:
    // Los botones no llaman a rebuild() (se borrarían a sí mismos): lo hace watch()
    void watch(float) {
        if (App::get().requests.revision() != m_seen) this->rebuild();
    }

    void rebuild() {
        auto& requests = App::get().requests;
        auto const& items = requests.queue().items();
        m_seen = requests.revision();
        m_content->removeAllChildren();
        auto menu = ui::menu(m_content);

        int pages = std::max(1, (static_cast<int>(items.size()) + kPerPage - 1) / kPerPage);
        m_page = std::clamp(m_page, 0, pages - 1);

        if (items.empty()) ui::label(m_content, "No hay pedidos. En el chat: !req ID", {210.f, 145.f}, .4f, 380.f);

        for (int row = 0; row < kPerPage; ++row) {
            size_t index = m_page * kPerPage + row;
            if (index >= items.size()) break;
            auto const& item = items[index];
            float y = 207.f - row * 38.f;
            int levelId = item.levelId;

            std::string title = fmt::format("{}. {}", index + 1,
                item.info == InfoState::Ready ? item.name : fmt::format("Nivel {}", levelId));
            std::string detail = fmt::format("ID {}", levelId);
            if (item.info == InfoState::Ready) {
                if (!item.creator.empty()) detail += " por " + item.creator;
                detail += " - " + item.difficulty;
            } else if (item.info == InfoState::Missing) {
                detail += " - no encontrado en el servidor";
            }
            ui::label(m_content, title, {18.f, y + 11.f}, .4f, 240.f, "bigFont.fnt", 0.f);
            ui::label(m_content, detail, {18.f, y - 1.f}, .5f, 240.f, "chatFont.fnt", 0.f);
            auto extra = "pidio " + item.displayName + (item.paid ? " (canje)" : "");
            if (item.info == InfoState::Ready && !item.rank.empty()) extra = item.rank + " - " + extra;
            ui::label(m_content, extra, {18.f, y - 11.f}, .45f, 240.f, "chatFont.fnt", 0.f)
                ->setColor({170, 210, 255});

            ui::button(menu, "Abrir", {326.f, y + 8.f}, .45f, [this, levelId](auto) {
                if (!App::get().requests.canPlay()) return;
                // onClose destruye este botón (y sus capturas): copiar el ID antes
                int id = levelId;
                this->onClose(nullptr);
                App::get().requests.play(id);
            });
            ui::button(menu, "X", {390.f, y + 8.f}, .45f, [levelId](auto) { App::get().requests.remove(levelId); });
            // abajo, las acciones de todos los días en chico
            ui::button(menu, "ID", {290.f, y - 9.f}, .35f, [levelId](auto) {
                clipboard::write(std::to_string(levelId));
                Notification::create("ID copiado", NotificationIcon::Success)->show();
            });
            ui::button(menu, "Saltar", {336.f, y - 9.f}, .35f, [levelId](auto) {
                App::get().requests.skip(levelId);
            });
            ui::button(menu, "Bloq.", {388.f, y - 9.f}, .35f, [levelId](auto) {
                createQuickPopup("Bloquear nivel",
                    fmt::format("Sacar el nivel {} y no aceptarlo mas?", levelId), "No", "Bloquear",
                    [levelId](auto, bool yes) { if (yes) App::get().requests.block(levelId); });
            });
        }

        ui::label(m_content, fmt::format("Pagina {}/{} - {} en cola", m_page + 1, pages, items.size()),
                  {210.f, 52.f}, .3f, 250.f);
        if (auto blocked = requests.queue().blocked().size()) {
            ui::button(menu, "Desbloquear", {370.f, 250.f}, .35f, [blocked](auto) {
                createQuickPopup("Desbloquear", fmt::format("Desbloquear los {} niveles bloqueados?", blocked),
                    "No", "Si", [](auto, bool yes) { if (yes) App::get().requests.unblockAll(); });
            });
        }

        if (!items.empty()) {
            ui::button(menu, "Copiar", {78.f, 250.f}, .35f, [](auto) {
                clipboard::write(App::get().requests.queue().exportText());
                Notification::create("Cola copiada", NotificationIcon::Success)->show();
            });
        }

        ui::button(menu, "<", {28.f, 24.f}, .6f, [this](auto) { --m_page; m_seen = ~0u; });
        ui::button(menu, requests.queue().open ? "Cerrar cola" : "Abrir cola", {112.f, 24.f}, .55f, [](auto) {
            auto& r = App::get().requests;
            r.setOpen(!r.queue().open);
        });
        ui::button(menu, "Al azar", {222.f, 24.f}, .55f, [this](auto) {
            auto& r = App::get().requests;
            if (r.queue().items().empty() || !r.canPlay()) return;
            this->onClose(nullptr);
            App::get().requests.playRandom();
        });
        ui::button(menu, "Vaciar", {312.f, 24.f}, .55f, [](auto) {
            createQuickPopup("Vaciar cola", "Borrar <cr>todos</c> los pedidos?", "No", "Borrar",
                [](auto, bool yes) { if (yes) App::get().requests.clear(); });
        });
        ui::button(menu, ">", {392.f, 24.f}, .6f, [this](auto) { ++m_page; m_seen = ~0u; });
    }
};

}

void showQueue() {
    if (auto popup = ui::createPopup<QueuePopup>()) popup->show();
}

}
