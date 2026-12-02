#pragma once

#include <asi/sdk.hpp>

#include <filesystem>
#include <limits>
#include <string>

namespace skin_changer {

class SkinSettings {
public:
    int skin = 0;
    int fight = 0;
    int walk = 0;
    asi::json::Value players = asi::json::Value::object();

    void load(const std::filesystem::path& directory) {
        configDir_ = directory;
        auto defaults = asi::json::Value::object();
        defaults["main"]["skin"] = 0;
        defaults["main"]["fight"] = 0;
        defaults["main"]["walk"] = 0;
        if (auto ini = asi::inicfg::load(defaults, iniPath())) {
            const auto& main = (*ini)["main"];
            skin = readIndex(main, "skin");
            fight = readIndex(main, "fight");
            walk = readIndex(main, "walk");
        }
        saveIni();

        if (!asi::doesFileExist(playersPath())) {
            players["chapo"]["skin"] = 49;
            savePlayers();
            return;
        }
        if (auto data = asi::json::load(playersPath().wstring()); data && data->isObject()) {
            players = std::move(*data);
        }
    }

    void save() const {
        savePlayers();
        saveIni();
    }

    void savePlayers() const {
        if (auto result = asi::json::save(playersPath().wstring(), players); !result) {
            asi::log::warn(result.error().message);
        }
    }

private:
    std::filesystem::path configDir_;

    std::filesystem::path iniPath() const {
        return configDir_ / "ARZ_LauncherSkinChangerByChapo_on_kstati_ne_loshped.ini";
    }

    std::filesystem::path playersPath() const {
        return configDir_ / "ARZ_LauncherSkinChangerByChapo_spisok_loshpedov.json";
    }

    static int readIndex(const asi::json::Value& object, std::string_view key) {
        const auto* value = object.find(key);
        if (!value) return 0;
        const auto index = value->asInteger();
        return index >= 0 && index <= std::numeric_limits<int>::max() ? static_cast<int>(index) : 0;
    }

    void saveIni() const {
        auto ini = asi::json::Value::object();
        ini["main"]["skin"] = skin;
        ini["main"]["fight"] = fight;
        ini["main"]["walk"] = walk;
        if (auto result = asi::inicfg::save(ini, iniPath()); !result) {
            asi::log::warn(result.error().message);
        }
    }
};

}
