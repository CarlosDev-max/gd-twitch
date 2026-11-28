#include "Popups.hpp"
#include "../App.hpp"
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/Popup.hpp>

using namespace geode::prelude;

namespace gdt {
namespace {

CCMenuItemSpriteExtra* textButton(char const* text, float scale, geode::Function<void(CCMenuItemSpriteExtra*)> callback) {
    return CCMenuItemExt::createSpriteExtra(ButtonSprite::create(text, scale), std::move(callback));
}

CCLabelBMFont* label(CCNode* parent, std::string const& text, CCPoint position, float scale,
                     char const* font = "bigFont.fnt", float anchorX = .5f) {
    auto node = CCLabelBMFont::create(text.c_str(), font);
    node->setAnchorPoint({anchorX, .5f});
    node->setPosition(position);
    node->setScale(scale);
    parent->addChild(node);
    return node;
}

class QueuePopup : public Popup {
protected:
    static constexpr int kPerPage = 5;
    CCNode* m_content = nullptr;
    int m_page = 0;
    unsigned m_seen = 0;

    bool init() override {
        if (!Popup::init(360.f, 240.f)) return false;
        this->setTitle("Level requests");
        m_content = CCNode::create();
        m_mainLayer->addChild(m_content);
        this->rebuild();
        this->schedule(schedule_selector(QueuePopup::watch), .25f);
        return true;
    }

    void watch(float) {
        if (App::get().requests.revision() != m_seen) this->rebuild();
    }

    void rebuild() {
        auto& requests = App::get().requests;
        auto const& items = requests.queue().items();
        m_seen = requests.revision();
        m_content->removeAllChildren();

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_content->addChild(menu);

        int pages = std::max(1, (static_cast<int>(items.size()) + kPerPage - 1) / kPerPage);
        m_page = std::clamp(m_page, 0, pages - 1);

        if (items.empty()) label(m_content, "No hay pedidos. En el chat: !req ID", {180.f, 130.f}, .35f);

        for (int row = 0; row < kPerPage; ++row) {
            size_t index = m_page * kPerPage + row;
            if (index >= items.size()) break;
            auto& item = items[index];
            float y = 185.f - row * 27.f;
            label(m_content, fmt::format("{}. {}", index + 1, item.levelId), {20.f, y}, .4f, "bigFont.fnt", 0.f);
            auto who = label(m_content, item.displayName, {145.f, y}, .55f, "chatFont.fnt", 0.f);
            who->limitLabelWidth(100.f, .55f, .2f);

            int levelId = item.levelId;
            auto open = textButton("Abrir", .5f, [this, levelId](auto) {
                if (PlayLayer::get() || LevelEditorLayer::get()) return App::get().requests.play(levelId);
                // onClose destruye este boton (y sus capturas): copiar el ID antes
                int id = levelId;
                this->onClose(nullptr);
                App::get().requests.play(id);
            });
            open->setPosition({282.f, y});
            menu->addChild(open);

            auto remove = textButton("X", .5f, [levelId](auto) { App::get().requests.remove(levelId); });
            remove->setPosition({332.f, y});
            menu->addChild(remove);
        }

        label(m_content, fmt::format("Pagina {}/{} - {} en cola", m_page + 1, pages, items.size()),
              {180.f, 50.f}, .3f);

        auto add = [&](char const* text, float x, geode::Function<void(CCMenuItemSpriteExtra*)> callback) {
            auto button = textButton(text, .5f, std::move(callback));
            button->setPosition({x, 22.f});
            menu->addChild(button);
        };
        // no se llama a rebuild() desde un boton (lo borraria a el mismo): lo hace watch()
        add("<", 30.f, [this](auto) { --m_page; m_seen = ~0u; });
        add(requests.queue().open ? "Cerrar cola" : "Abrir cola", 120.f, [](auto) {
            auto& r = App::get().requests;
            r.setOpen(!r.queue().open);
        });
        add("Vaciar", 240.f, [](auto) {
            createQuickPopup("Vaciar cola", "Borrar <cr>todos</c> los pedidos?", "No", "Borrar",
                [](auto, bool yes) { if (yes) App::get().requests.clear(); });
        });
        add(">", 330.f, [this](auto) { ++m_page; m_seen = ~0u; });
    }

public:
    static QueuePopup* create() {
        auto popup = new QueuePopup();
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

class HubPopup : public Popup {
protected:
    CCLabelBMFont* m_status = nullptr;

    bool init() override {
        if (!Popup::init(300.f, 240.f)) return false;
        this->setTitle("GD Twitch");
        auto& app = App::get();

        m_status = label(m_mainLayer, "", {150.f, 195.f}, .35f);
        this->refresh(0.f);
        this->schedule(schedule_selector(HubPopup::refresh), .5f);

        auto menu = CCMenu::create();
        menu->setPosition({0.f, 0.f});
        m_mainLayer->addChild(menu);

        float y = 162.f;
        for (auto module : app.modules()) {
            auto key = module->settingKey();
            // isToggled() todavía tiene el valor anterior cuando corre el callback
            auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.7f, [key](CCMenuItemToggler* t) {
                Mod::get()->setSettingValue<bool>(key, !t->isToggled());
            });
            toggle->toggle(settingBool(key));
            toggle->setPosition({55.f, y});
            menu->addChild(toggle);
            label(m_mainLayer, module->title(), {80.f, y}, .45f, "bigFont.fnt", 0.f);
            y -= 32.f;
        }

        auto queue = textButton("Cola", .7f, [](auto) { showQueue(); });
        queue->setPosition({70.f, 58.f});
        menu->addChild(queue);

        auto settings = textButton("Ajustes", .7f, [](auto) { openSettingsPopup(Mod::get()); });
        settings->setPosition({205.f, 58.f});
        menu->addChild(settings);

        auto reward = textButton("Copiar ID de canje", .5f, [](auto) {
            auto const& id = App::get().effects.lastRewardId();
            if (id.empty()) {
                Notification::create("Activa Efectos y canjea la recompensa", NotificationIcon::Info)->show();
            } else {
                clipboard::write(id);
                Notification::create("ID copiado", NotificationIcon::Success)->show();
            }
        });
        reward->setPosition({150.f, 24.f});
        menu->addChild(reward);
        return true;
    }

    void refresh(float) {
        auto text = App::get().statusText();
        if (auto pending = App::get().effects.pending())
            text += fmt::format(" - {} efectos pagos en espera", pending);
        m_status->setString(text.c_str());
        m_status->limitLabelWidth(270.f, .35f, .1f);
    }

public:
    static HubPopup* create() {
        auto popup = new HubPopup();
        if (popup->init()) {
            popup->autorelease();
            return popup;
        }
        delete popup;
        return nullptr;
    }
};

}

void showHub() {
    if (auto popup = HubPopup::create()) popup->show();
}
void showQueue() {
    if (auto popup = QueuePopup::create()) popup->show();
}

}
