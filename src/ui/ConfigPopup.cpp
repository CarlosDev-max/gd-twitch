#include "Popups.hpp"
#include "Common.hpp"
#include "../App.hpp"
#include "../core/Step.hpp"
#include "../core/Text.hpp"
#include <Geode/loader/SettingV3.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/NineSlice.hpp>
#include <Geode/ui/Notification.hpp>
#include <Geode/ui/TextInput.hpp>
#include <algorithm>
#include <charconv>
#include <cmath>

using namespace geode::prelude;

namespace gdt {
namespace {

constexpr float kWidth = 420.f, kHeight = 286.f;
// ancho que queda abajo para las acciones cuando también está "Restablecer"
constexpr float kFooterWithReset = 196.f;
// panel de la derecha
constexpr float kLeft = 120.f, kRight = 410.f, kCenter = (kLeft + kRight) / 2;
constexpr float kRowsTop = 218.f, kRow = 26.f, kFooter = 22.f;

constexpr ccColor3B kPopupColor{27, 21, 45};
constexpr ccColor3B kPanelColor{12, 8, 24};
constexpr ccColor3B kAccent{134, 76, 232};
constexpr ccColor3B kMutedText{178, 168, 214};

struct Choice {
    char const* value;
    char const* text;
};
std::vector<Choice> const kCorners{
    {"arriba-izquierda", "Arriba izq."}, {"arriba-derecha", "Arriba der."},
    {"abajo-izquierda", "Abajo izq."}, {"abajo-derecha", "Abajo der."},
};

struct Action {
    std::string text;
    std::function<void()> run;
};

enum class Section { Home, Chat, Effects, Requests, Moderation, App };

struct SectionInfo {
    Section id;
    char const* name;
    std::vector<char const*> pages;  // vacío: una sola página
};

std::vector<SectionInfo> const& sections() {
    static std::vector<SectionInfo> const list{
        {Section::Home, "Inicio", {}},
        {Section::Chat, "Chat", {"Aspecto", "Opciones", "Mensajes"}},
        {Section::Effects, "Efectos", {"Probar", "Activar", "Tiempos", "Cuales", "HUD"}},
        {Section::Requests, "Pedidos", {"Cola", "Avisos", "Datos"}},
        {Section::Moderation, "Moderacion", {}},
#ifdef GEODE_IS_WINDOWS
        {Section::App, "App", {}},
#endif
    };
    return list;
}

// se recuerda dónde estaba mientras el juego sigue abierto
size_t s_section = 0;
size_t s_page = 0;

void notify(char const* text, NotificationIcon icon) {
    Notification::create(text, icon)->show();
}

NineSlice* panel(CCNode* parent, CCPoint center, CCSize size, ccColor3B color, GLubyte opacity) {
    auto node = NineSlice::create("square02b_001.png", {0, 0, 80, 80});
    node->setScaleMultiplier(.4f);
    node->setContentSize(size);
    node->setColor(color);
    node->setOpacity(opacity);
    node->setPosition(center);
    parent->addChild(node);
    return node;
}

// Pestaña: un rectángulo con texto que se toca entero
CCMenuItemSpriteExtra* tab(CCNode* menu, char const* text, CCPoint position, CCSize size, bool active,
                           geode::Function<void(CCMenuItemSpriteExtra*)> callback) {
    auto face = CCNode::create();
    face->setContentSize(size);
    panel(face, size / 2, size, active ? kAccent : ccColor3B{58, 48, 90}, active ? 255 : 170);
    auto name = ui::label(face, text, {size.width / 2, size.height / 2 + 1.f}, .4f, size.width - 10.f);
    if (!active) name->setColor(kMutedText);
    auto item = CCMenuItemExt::createSpriteExtra(face, std::move(callback));
    item->setPosition(position);
    menu->addChild(item);
    return item;
}

// Botón de GD que se achica si el texto no entra en `maxWidth`
ButtonSprite* fittedSprite(char const* text, float scale, float maxWidth) {
    auto sprite = ButtonSprite::create(text, scale);
    auto width = sprite->getScaledContentWidth();
    if (width <= maxWidth) return sprite;
    return ButtonSprite::create(text, scale * maxWidth / width);
}

CCMenuItemSpriteExtra* fittedButton(CCNode* menu, char const* text, CCPoint position, float scale,
                                    float maxWidth, geode::Function<void(CCMenuItemSpriteExtra*)> callback) {
    auto item = CCMenuItemExt::createSpriteExtra(fittedSprite(text, scale, maxWidth), std::move(callback));
    item->setPosition(position);
    menu->addChild(item);
    return item;
}

class ConfigPopup : public Popup {
    CCNode* m_content = nullptr;
    CCMenu* m_menu = nullptr;
    float m_y = kRowsTop;
    int m_rowCount = 0;
    bool m_dirty = false;
    std::vector<std::string> m_keys;  // ajustes de la página, para restablecer
    std::vector<geode::Function<void()>> m_live;  // textos que cambian solos
    TextInput* m_channel = nullptr;
    TextInput* m_port = nullptr;

public:
    bool init() override {
        if (!Popup::init(kWidth, kHeight, "square02b_001.png", {0, 0, 80, 80})) return false;
        m_bgSprite->setColor(kPopupColor);
        this->setTitle("GD Twitch", "goldFont.fnt", .75f, 19.f);
        if (auto icon = CCSprite::create("hub-button.png"_spr)) {
            icon->setScale(24.f / icon->getContentHeight());
            icon->setPosition({kWidth / 2 - m_title->getScaledContentWidth() / 2 - 17.f, kHeight - 19.f});
            m_mainLayer->addChild(icon);
        }
        panel(m_mainLayer, {61.f, 129.f}, {102.f, 238.f}, kPanelColor, 150);
        panel(m_mainLayer, {kCenter, 129.f}, {kRight - kLeft + 4.f, 238.f}, kPanelColor, 110);

        m_content = CCNode::create();
        m_mainLayer->addChild(m_content, 1);
        this->rebuild();
        this->schedule(schedule_selector(ConfigPopup::refresh), .1f);
        return true;
    }

protected:
    // Los botones nunca redibujan directo (se borrarían a sí mismos): marcan y se hace acá
    void refresh(float) {
        if (m_dirty) this->rebuild();
        for (auto& update : m_live) update();
    }

    void open(size_t section, size_t page) {
        s_section = section;
        s_page = page;
        m_dirty = true;
    }

    // ---- piezas de una fila ----

    float nextRow(int rows = 1) {
        float height = kRow * rows;
        float center = m_y - height / 2;
        if (m_rowCount++ % 2 == 0)
            panel(m_content, {kCenter, center}, {kRight - kLeft - 6.f, height - 2.f}, {70, 56, 120}, 70);
        m_y -= height;
        return center;
    }

    // Nombre del ajuste, con el botón de ayuda si tiene descripción
    void rowName(char const* text, float y, char const* key, float maxWidth = 140.f) {
        auto name = ui::label(m_content, text, {kLeft + 10.f, y}, .38f, maxWidth, "bigFont.fnt", 0.f);
        if (!key) return;
        auto setting = Mod::get()->getSetting(key);
        if (!setting) return;
        auto description = setting->getDescription();
        if (!description) return;
        auto icon = CCSprite::createWithSpriteFrameName("GJ_infoIcon_001.png");
        icon->setScale(.45f);
        auto title = std::string(text);
        auto item = CCMenuItemExt::createSpriteExtra(icon, [title, body = *description](auto) {
            FLAlertLayer::create(title.c_str(), body, "OK")->show();
        });
        item->setPosition({kLeft + 20.f + name->getScaledContentWidth(), y});
        m_menu->addChild(item);
    }

    void note(float y, std::string const& text, ccColor3B color = kMutedText) {
        ui::label(m_content, text, {kCenter, y}, .55f, kRight - kLeft - 20.f, "chatFont.fnt")->setColor(color);
    }

    void noteRow(std::string const& text) {
        this->note(this->nextRow(), text);
    }

    void liveNoteRow(geode::Function<std::string()> text) {
        float y = this->nextRow();
        auto label = ui::label(m_content, "", {kCenter, y}, .6f, kRight - kLeft - 20.f, "chatFont.fnt");
        auto update = [label, text = std::move(text)]() mutable {
            auto value = text();
            if (value == label->getString()) return;
            label->setString(value.c_str());
            label->limitLabelWidth(kRight - kLeft - 20.f, .6f, .1f);
        };
        update();
        m_live.push_back(std::move(update));
    }

    void toggleRow(char const* key, char const* text) {
        float y = this->nextRow();
        this->rowName(text, y, key, 200.f);
        // isToggled() todavía tiene el valor anterior cuando corre el callback
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.6f, [key](CCMenuItemToggler* t) {
            Mod::get()->setSettingValue<bool>(key, !t->isToggled());
        });
        toggle->toggle(settingBool(key));
        toggle->setPosition({kRight - 22.f, y});
        m_menu->addChild(toggle);
        m_keys.push_back(key);
        // el valor puede cambiar desde afuera (por ejemplo, al pegar el código de la app)
        m_live.push_back([toggle, key, shown = settingBool(key)]() mutable {
            bool value = settingBool(key);
            if (value != shown) toggle->toggle(shown = value);
        });
    }

    // Interruptor con su nombre en una grilla de dos columnas
    void toggleCell(char const* key, char const* text, size_t index) {
        size_t column = index % 2, row = index / 2;
        float left = kLeft + 6.f + column * (kRight - kLeft - 8.f) / 2;
        float y = kRowsTop - 20.f - row * 34.f;
        ui::label(m_content, text, {left + 4.f, y}, .36f, 96.f, "bigFont.fnt", 0.f);
        auto toggle = CCMenuItemExt::createTogglerWithStandardSprites(.55f, [key](CCMenuItemToggler* t) {
            Mod::get()->setSettingValue<bool>(key, !t->isToggled());
        });
        toggle->toggle(settingBool(key));
        toggle->setPosition({left + 120.f, y});
        m_menu->addChild(toggle);
        m_keys.push_back(key);
    }

    void arrow(CCPoint position, bool right, geode::Function<void()> callback) {
        // el área que se toca es más grande que el dibujo
        auto face = CCNode::create();
        face->setContentSize({24.f, 24.f});
        auto sprite = CCSprite::createWithSpriteFrameName("GJ_arrow_01_001.png");
        sprite->setFlipX(right);
        sprite->setScale(18.f / sprite->getContentHeight());
        sprite->setPosition({12.f, 12.f});
        face->addChild(sprite);
        auto item = CCMenuItemExt::createSpriteExtra(face,
            [callback = std::move(callback)](auto) mutable { callback(); });
        item->setPosition(position);
        m_menu->addChild(item);
    }

    // Fila "< valor >". `text` dice cómo mostrar el valor y `move` lo cambia
    void arrowRow(char const* key, char const* name, geode::Function<std::string()> text,
                  std::function<void(int)> move) {
        float y = this->nextRow();
        this->rowName(name, y, key);
        float left = kRight - 100.f, right = kRight - 16.f;
        auto label = ui::label(m_content, "", {(left + right) / 2, y}, .38f, 58.f);
        auto update = [label, text = std::move(text)]() mutable {
            auto value = text();
            if (value == label->getString()) return;
            label->setString(value.c_str());
            label->limitLabelWidth(58.f, .38f, .1f);
        };
        update();
        m_live.push_back(std::move(update));
        this->arrow({left, y}, false, [move] { move(-1); });
        this->arrow({right, y}, true, [move] { move(1); });
        m_keys.push_back(key);
    }

    static std::pair<double, double> intRange(char const* key) {
        auto setting = cast::typeinfo_pointer_cast<IntSettingV3>(Mod::get()->getSetting(key));
        if (!setting) return {0., 1000.};
        return {static_cast<double>(setting->getMinValue().value_or(0)),
                static_cast<double>(setting->getMaxValue().value_or(1000))};
    }

    void numberRow(char const* key, char const* name, int step, char const* unit = "",
                   char const* zeroText = nullptr) {
        this->arrowRow(key, name,
            [key, unit, zeroText]() -> std::string {
                int value = settingInt(key);
                if (value == 0 && zeroText) return zeroText;
                return std::to_string(value) + unit;
            },
            [key, step](int direction) {
                auto [min, max] = intRange(key);
                auto next = stepValue(settingInt(key), step, min, max, direction);
                Mod::get()->setSettingValue<int64_t>(key, static_cast<int64_t>(next));
            });
    }

    void selectorRow(char const* key, char const* name, std::vector<Choice> choices) {
        auto find = [key, choices] {
            auto value = settingString(key);
            for (size_t i = 0; i < choices.size(); ++i)
                if (value == choices[i].value) return i;
            return size_t{0};
        };
        this->arrowRow(key, name,
            [find, choices]() -> std::string { return choices[find()].text; },
            [key, find, choices](int direction) {
                size_t next = (find() + choices.size() + direction) % choices.size();
                Mod::get()->setSettingValue<std::string>(key, choices[next].value);
            });
    }

    TextInput* input(CCPoint position, float width, char const* placeholder, std::string const& value,
                     size_t maxLength) {
        constexpr float kScale = .7f;
        auto node = TextInput::create(width / kScale, placeholder, "chatFont.fnt");
        node->setScale(kScale);
        node->setPosition(position);
        node->setMaxCharCount(maxLength);
        m_content->addChild(node);
        node->setString(value);
        return node;
    }

    // Texto largo: el nombre arriba y el campo abajo, a todo el ancho
    TextInput* wideTextRow(char const* key, char const* name, char const* placeholder, char const* allowed,
                           size_t maxLength) {
        float y = this->nextRow(2);
        this->rowName(name, y + 12.f, key, 220.f);
        auto node = this->input({kCenter, y - 11.f}, kRight - kLeft - 22.f, placeholder, "", maxLength);
        if (allowed) node->setFilter(allowed);
        else node->setCommonFilter(CommonFilter::Any);
        node->setString(settingString(key));
        node->setCallback([key](std::string const& value) {
            Mod::get()->setSettingValue<std::string>(key, value);
        });
        m_keys.push_back(key);
        return node;
    }

    void buttonsRow(std::vector<Action> actions, float scale = .55f) {
        float y = this->nextRow();
        float slot = (kRight - kLeft) / actions.size();
        for (size_t i = 0; i < actions.size(); ++i) {
            fittedButton(m_menu, actions[i].text.c_str(), {kLeft + slot * (i + .5f), y}, scale, slot - 8.f,
                [run = actions[i].run](auto) { run(); });
        }
    }

    // Botones de abajo: restablecer a la izquierda y las acciones de la página a la derecha
    void footer(std::vector<Action> const& actions) {
        float space = m_keys.empty() ? kRight - kLeft - 16.f : kFooterWithReset;
        float slot = actions.empty() ? space : (space - 6.f * (actions.size() - 1)) / actions.size();
        float x = kRight - 6.f;
        for (auto it = actions.rbegin(); it != actions.rend(); ++it) {
            auto sprite = fittedSprite(it->text.c_str(), .5f, slot);
            float width = sprite->getScaledContentWidth();
            auto item = CCMenuItemExt::createSpriteExtra(sprite, [run = it->run](auto) { run(); });
            item->setPosition({x - width / 2, kFooter});
            m_menu->addChild(item);
            x -= width + 6.f;
        }
        if (m_keys.empty()) return;
        auto reset = CCLabelBMFont::create("Restablecer", "bigFont.fnt");
        reset->limitLabelWidth(68.f, .32f, .1f);
        reset->setColor(kMutedText);
        auto item = CCMenuItemExt::createSpriteExtra(reset,
            [popup = Ref<ConfigPopup>(this), keys = m_keys](auto) {
                createQuickPopup("Restablecer", "Volver a los valores de fabrica <cy>en esta pagina</c>?",
                    "No", "Si", [popup, keys](auto, bool yes) {
                        if (!yes) return;
                        for (auto const& key : keys)
                            if (auto setting = Mod::get()->getSetting(key)) setting->reset();
                        popup->m_dirty = true;
                    });
            });
        item->setPosition({kLeft + 44.f, kFooter});
        m_menu->addChild(item);
    }

    // ---- armado de la ventana ----

    void rebuild() {
        m_dirty = false;
        m_live.clear();
        m_keys.clear();
        m_channel = nullptr;
        m_port = nullptr;
        m_content->removeAllChildren();
        m_menu = ui::menu(m_content);
        m_menu->setZOrder(5);  // por encima de los fondos de las filas
        m_y = kRowsTop;
        m_rowCount = 0;

        auto const& list = sections();
        s_section = std::min(s_section, list.size() - 1);
        auto const& current = list[s_section];
        s_page = current.pages.empty() ? 0 : std::min(s_page, current.pages.size() - 1);

        for (size_t i = 0; i < list.size(); ++i) {
            tab(m_menu, list[i].name, {61.f, 228.f - 34.f * i}, {94.f, 30.f}, i == s_section,
                [this, i](auto) { this->open(i, 0); });
        }
        if (!current.pages.empty()) {
            float width = (kRight - kLeft - 8.f) / current.pages.size();
            for (size_t i = 0; i < current.pages.size(); ++i) {
                tab(m_menu, current.pages[i], {kLeft + 4.f + width * (i + .5f), 234.f}, {width - 4.f, 21.f},
                    i == s_page, [this, i, section = s_section](auto) { this->open(section, i); });
            }
        }

        switch (current.id) {
            case Section::Home: this->homePage(); break;
            case Section::Chat: this->chatPage(); break;
            case Section::Effects: this->effectsPage(); break;
            case Section::Requests: this->requestsPage(); break;
            case Section::Moderation: this->moderationPage(); break;
            case Section::App: this->appPage(); break;
        }
    }

    void homePage() {
        // estado de la conexión, donde las otras secciones tienen sus pestañas
        auto status = ui::label(m_content, "", {kCenter, 234.f}, .36f, kRight - kLeft - 16.f);
        auto update = [status] {
            auto text = App::get().statusText();
            if (App::get().appConnected()) text += " + app";
            if (text == status->getString()) return;
            status->setString(text.c_str());
            status->limitLabelWidth(kRight - kLeft - 16.f, .36f, .1f);
        };
        update();
        m_live.push_back(update);

        float y = this->nextRow();
        this->rowName("Canal", y, "channel", 40.f);
        m_channel = this->input({kLeft + 145.f, y}, 138.f, "tu canal", "", 60);
        // permite pegar el link completo del canal
        m_channel->setFilter("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_./:#@-");
        m_channel->setString(settingString("channel"));
        fittedButton(m_menu, "Guardar", {kRight - 36.f, y}, .45f, 64.f, [this](auto) {
            auto channel = text::normalizeChannel(m_channel->getString());
            if (channel.empty()) return notify("Ese canal no es valido", NotificationIcon::Warning);
            m_channel->setString(channel);
            Mod::get()->setSettingValue<std::string>("channel", channel);
            notify("Canal guardado", NotificationIcon::Success);
        });

        this->toggleRow("module-chat", "Chat en pantalla");
        this->toggleRow("module-effects", "Efectos del chat");
        this->toggleRow("module-requests", "Level requests");
        m_keys.clear();  // el inicio no tiene "restablecer"

        this->buttonsRow({
            {"Ver cola", [] { showQueue(); }},
            {"Probar efectos", [this] { this->open(2, 0); }},
        });
        this->buttonsRow({{"Frenar / reanudar efectos", [] {
            auto& effects = App::get().effects;
            effects.setPaused(!effects.paused());
        }}});
        this->liveNoteRow([] {
            auto queued = App::get().requests.queue().items().size();
            auto text = fmt::format("En cola: {}", queued);
            if (App::get().effects.paused()) text += "  -  EFECTOS FRENADOS";
            return text;
        });

        this->footer({{"Ajustes de Geode", [] { openSettingsPopup(Mod::get()); }}});
    }

    void chatPage() {
        if (s_page == 0) {
            auto positions = kCorners;
            positions.push_back({"medio-izquierda", "Medio izq."});
            positions.push_back({"medio-derecha", "Medio der."});
            positions.push_back({"personalizada", "A mano"});
            this->selectorRow("chat-position", "Posicion", positions);
            this->arrowRow("chat-scale", "Tamano",
                [] { return fmt::format("{:.1f}x", Mod::get()->getSettingValue<double>("chat-scale")); },
                [](int direction) {
                    auto now = Mod::get()->getSettingValue<double>("chat-scale");
                    Mod::get()->setSettingValue<double>("chat-scale", stepValue(now, .1, .5, 2.0, direction));
                });
            this->numberRow("chat-width", "Ancho", 10);
            // la opacidad se guarda de 0 a 255 pero se muestra como porcentaje
            auto percent = [] { return std::round(settingInt("chat-background") * 100.0 / 255.0); };
            this->arrowRow("chat-background", "Fondo",
                [percent] { return fmt::format("{}%", static_cast<int>(percent())); },
                [percent](int direction) {
                    auto next = stepValue(percent(), 10, 0, 100, direction);
                    Mod::get()->setSettingValue<int64_t>("chat-background",
                        static_cast<int64_t>(std::round(next * 255.0 / 100.0)));
                });
            this->numberRow("chat-max-lines", "Renglones visibles", 1);
            this->numberRow("chat-lines-per-message", "Por mensaje", 1);
            this->toggleRow("chat-badges", "Insignias");
        } else if (s_page == 2) {
            this->toggleRow("chat-trim-spam", "Recortar letras repetidas");
            this->toggleRow("chat-calm-caps", "Bajar los gritos");
            this->toggleRow("chat-group-repeats", "Juntar mensajes iguales");
            this->toggleRow("chat-highlight-mentions", "Resaltar menciones");
            this->toggleRow("chat-highlight-new", "Marcar a los nuevos");
            this->wideTextRow("chat-highlight-words", "Palabras a resaltar", "por coma; gg* toma ggs", nullptr, 200);
        } else {
            this->numberRow("chat-fade-seconds", "Borrar mensajes", 5, " s", "Nunca");
            this->toggleRow("chat-hide-in-level", "Ocultar mientras jugas");
            this->toggleRow("chat-hide-commands", "Ocultar comandos (!)");
            this->toggleRow("chat-subs-only", "Mostrar solo a subs");
            this->numberRow("overlay-margin", "Margen de pantalla", 5);
            this->wideTextRow("chat-hidden-users", "Usuarios ocultos", "bots separados por coma", nullptr, 400);
        }
        this->footer({
            {"Probar", [] {
                if (!App::get().chat.enabled()) return notify("El chat esta apagado", NotificationIcon::Warning);
                ChatMessage message;
                message.login = message.displayName = "prueba";
                message.moderator = true;
                message.text = "Hola! Este es un mensaje de prueba bastante largo para ver como queda en varias lineas";
                App::get().chat.onChat(message);
            }},
            {"Mover", [this] {
                if (!App::get().chat.enabled()) return notify("El chat esta apagado", NotificationIcon::Warning);
                this->onClose(nullptr);
                showMoveChat();
            }},
        });
    }

    void effectsPage() {
        switch (s_page) {
            case 0: return this->testPage();
            case 1: {
                this->toggleRow("effects-chat-commands", "Gratis con !fx");
                this->toggleRow("effects-subs-only", "!fx solo para subs");
                float y = this->nextRow();
                this->rowName("Bits minimos", y, "effects-min-bits");
                auto bits = this->input({kRight - 48.f, y}, 78.f, "0", "", 6);
                bits->setCommonFilter(CommonFilter::Uint);
                bits->setString(std::to_string(settingInt("effects-min-bits")));
                bits->setCallback([](std::string const& value) {
                    int number = 0;
                    std::from_chars(value.data(), value.data() + value.size(), number);
                    Mod::get()->setSettingValue<int64_t>("effects-min-bits", std::clamp(number, 0, 100000));
                });
                m_keys.push_back("effects-min-bits");
                auto reward = this->wideTextRow("effects-reward-id", "ID del canje de puntos",
                    "vacio = sin puntos", "abcdefABCDEF0123456789-", 36);
                this->noteRow("Canjea la recompensa (con texto) y toca \"Usar ultimo canje\"");
                this->footer({{"Usar ultimo canje", [reward] {
                    auto const& id = App::get().effects.lastRewardId();
                    if (id.empty())
                        return notify("Todavia no llego ningun canje con texto", NotificationIcon::Info);
                    reward->setString(id);
                    Mod::get()->setSettingValue<std::string>("effects-reward-id", id);
                    notify("ID guardado", NotificationIcon::Success);
                }}});
                return;
            }
            case 2:
                this->numberRow("effects-duration", "Duracion", 1, " s");
                this->numberRow("effects-max-active", "Efectos a la vez", 1);
                this->numberRow("effects-global-cooldown", "Espera general", 5, " s", "Sin");
                this->numberRow("effects-user-cooldown", "Espera por usuario", 15, " s", "Sin");
                this->toggleRow("effects-practice-only", "Solo en practica");
                this->numberRow("effects-protect-percent", "Proteger run desde", 5, "%", "No");
                return this->footer({});
            case 4:
                this->toggleRow("effects-hud", "Contador en pantalla");
                this->selectorRow("effects-hud-position", "Esquina del contador", kCorners);
                this->noteRow("Muestra los efectos activos, su tiempo y quien los pidio");
                return this->footer({});
            default: {
                static constexpr char const* kNames[kEffectCount][2] = {
                    {"effect-flip", "Voltear"}, {"effect-mirror", "Espejo"}, {"effect-tilt", "Inclinar"},
                    {"effect-zoom", "Zoom"}, {"effect-shake", "Temblor"}, {"effect-dark", "Oscuridad"},
                    {"effect-invisible", "Invisible"}, {"effect-wave", "Mareo"},
                };
                for (size_t i = 0; i < kEffectCount; ++i) this->toggleCell(kNames[i][0], kNames[i][1], i);
            }
                return this->footer({});
        }
    }

    void testPage() {
        this->liveNoteRow([]() -> std::string {
            auto problem = App::get().effects.testBlocker();
            return problem ? problem : "Toca un efecto y despues reanuda el nivel";
        });
        if (!App::get().effects.enabled()) {
            this->buttonsRow({{"Prender Efectos", [] {
                Mod::get()->setSettingValue<bool>("module-effects", true);
            }}});
        }
        // si el módulo se prende o apaga, la página cambia
        m_live.push_back([this, was = App::get().effects.enabled()] {
            if (App::get().effects.enabled() != was) m_dirty = true;
        });

        float top = m_y - 20.f;
        for (size_t i = 0; i < kEffectCount; ++i) {
            auto effect = static_cast<Effect>(i);
            size_t column = i % 2, row = i / 2;
            fittedButton(m_menu, effectInfo(effect).alias,
                {kLeft + (kRight - kLeft) * (column ? .73f : .27f), top - row * 31.f}, .6f, 128.f,
                [this, effect](auto) {
                    // si se activó, se cierra la ventana para volver a la pausa y reanudar
                    if (App::get().effects.test(effect)) this->onClose(nullptr);
                });
        }
        this->footer({{"Frenar / reanudar", [] {
            auto& effects = App::get().effects;
            effects.setPaused(!effects.paused());
        }}});
    }

    void requestsPage() {
        if (s_page == 0) {
            this->numberRow("requests-max-queue", "Largo de la cola", 5);
            this->numberRow("requests-max-per-user", "Pedidos por usuario", 1);
            this->toggleRow("requests-subs-only", "Solo subs y mods");
            this->toggleRow("requests-no-repeat", "No repetir jugados");
            this->toggleRow("requests-paid-first", "Canjes primero");
            this->liveNoteRow([] {
                auto const& queue = App::get().requests.queue();
                return fmt::format("En cola: {}  -  la cola esta {}", queue.items().size(),
                    queue.open ? "abierta" : "cerrada");
            });
        } else if (s_page == 1) {
            this->toggleRow("requests-notify", "Avisar en el juego");
            this->toggleRow("requests-sound", "Sonido al llegar uno");
            this->toggleRow("requests-chat-info", "Comandos !cola y !pos");
            this->toggleRow("requests-announce", "Avisar al abrir un nivel");
            this->noteRow("Los avisos en el chat necesitan la app (solo Windows)");
        } else {
            this->toggleRow("requests-fetch-info", "Nombre, creador y dificultad");
            this->toggleRow("requests-fetch-tiers", "Tiers, AREDL y EDEL");
            this->toggleRow("requests-reject-missing", "Sacar los que no existen");
            this->toggleRow("requests-only-rated", "Solo con rate");
            this->toggleRow("requests-allow-platformer", "Aceptar plataforma");
            this->selectorRow("requests-max-length", "Largo maximo",
                {{"cualquiera", "Todos"}, {"largo", "Hasta Largo"}, {"medio", "Hasta Medio"}});
        }
        this->footer({
            {"Pedido de prueba", [] {
                if (!App::get().requests.enabled())
                    return notify("Los pedidos estan apagados", NotificationIcon::Warning);
                bool added = App::get().requests.submit("prueba", "Prueba", "128", "", true);
                notify(added ? "Agregado el nivel 128" : "No entro: ya esta, o la cola esta cerrada",
                       added ? NotificationIcon::Success : NotificationIcon::Warning);
            }},
            {"Ver cola", [] { showQueue(); }},
        });
    }

    void moderationPage() {
        this->noteRow("Bloqueados: no aparecen ni pueden pedir niveles o efectos");
        this->wideTextRow("blocked-users", "Usuarios bloqueados", "separados por coma", nullptr, 400);
        this->wideTextRow("blocked-words", "Palabras bloqueadas", "por coma; spam* tapa spammer", nullptr, 400);
        this->toggleRow("hide-links", "Ocultar links");
        this->noteRow("Palabras y links solo se ocultan del chat en pantalla");
        this->footer({});
    }

    void appPage() {
        this->noteRow("Con la app: respuestas en el chat y canjes sin texto");
        this->toggleRow("app-enabled", "Usar la app");
        this->toggleRow("app-level-commands", "!nivel e !intentos");
        this->toggleRow("app-help-command", "!gd (ayuda en el chat)");
        this->liveNoteRow([] { return "Estado: " + App::get().appStatusText(); });
        // el código no se muestra nunca: podría salir en el directo
        this->liveNoteRow([]() -> std::string {
            return settingString("app-token").empty() ? "Codigo: falta pegarlo" : "Codigo: guardado";
        });
        float y = this->nextRow();
        this->rowName("Puerto", y, "app-port", 80.f);
        m_port = this->input({kRight - 118.f, y}, 70.f, "47832", "", 5);
        m_port->setCommonFilter(CommonFilter::Uint);
        m_port->setString(std::to_string(settingInt("app-port")));
        fittedButton(m_menu, "Guardar", {kRight - 38.f, y}, .45f, 66.f, [this](auto) {
            auto text = m_port->getString();
            int number = 0;
            std::from_chars(text.data(), text.data() + text.size(), number);
            if (number < 1024 || number > 65535)
                return notify("El puerto va de 1024 a 65535", NotificationIcon::Warning);
            Mod::get()->setSettingValue<int64_t>("app-port", number);
            notify("Puerto guardado", NotificationIcon::Success);
        });
        m_keys.clear();
        this->footer({{"Pegar codigo de la app", [] {
            auto code = clipboard::read();
            auto value = std::string_view(code);
            while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.remove_suffix(1);
            bool valid = value.size() == 32 && value.find_first_not_of("0123456789abcdef") == std::string_view::npos;
            if (!valid) return notify("Primero copia el codigo desde la app", NotificationIcon::Warning);
            Mod::get()->setSettingValue<std::string>("app-token", std::string(value));
            Mod::get()->setSettingValue<bool>("app-enabled", true);
            notify("Codigo guardado", NotificationIcon::Success);
        }}});
    }
};

}

void showHub() {
    if (auto popup = ui::createPopup<ConfigPopup>()) popup->show();
}

}
