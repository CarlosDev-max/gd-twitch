#pragma once
#include <Geode/Geode.hpp>
#include "../core/Irc.hpp"

namespace gdt {
    // Un módulo es una función independiente que se prende y apaga con su ajuste.
    // Para sumar uno nuevo: heredar de esta clase, agregar "module-<id>" en mod.json
    // y registrarlo en App.
    class Module {
    public:
        virtual ~Module() = default;
        virtual char const* id() const = 0;
        virtual char const* title() const = 0;

        std::string settingKey() const { return std::string("module-") + this->id(); }
        bool enabled() const { return m_enabled; }

        void sync() {
            bool want = geode::Mod::get()->getSettingValue<bool>(this->settingKey());
            if (want == m_enabled) return;
            m_enabled = want;
            want ? this->onEnable() : this->onDisable();
        }

        virtual void onEnable() {}
        virtual void onDisable() {}
        virtual void onTick() {}
        virtual void onChat(ChatMessage const&) {}
        virtual void onClearUser(std::string const&) {}
        virtual void onClearAll() {}
        virtual void onClearMessage(std::string const&) {}
    private:
        bool m_enabled = false;
    };

    inline int settingInt(std::string_view key) {
        return static_cast<int>(geode::Mod::get()->getSettingValue<int64_t>(key));
    }
    inline bool settingBool(std::string_view key) {
        return geode::Mod::get()->getSettingValue<bool>(key);
    }
    inline std::string settingString(std::string_view key) {
        return geode::Mod::get()->getSettingValue<std::string>(key);
    }
}
