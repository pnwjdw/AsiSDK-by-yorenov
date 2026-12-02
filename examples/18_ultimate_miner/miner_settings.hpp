#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <filesystem>
#include <string>

namespace ultimate_miner {

struct Settings {
    bool cjRun = false;
    bool infiniteRun = false;
    bool preventFall = false;
    bool autoMine = false;
    bool fastWalk = false;
    float walkSpeed = 1.5f;
    int spawnTime = 380;
    bool basicEsp = true;
    bool renderLines = true;
    bool showStats = false;
    bool smartEsp = false;
    bool autoRoute = false;
    int hudX = 100;
    int hudY = 650;
    std::array<int, 6> prices{};
    std::string routes;
    std::string activeRoute;
    bool autoRespond = false;
    std::string replies;
    int replyCooldown = 3;

    void load(const std::filesystem::path& path) {
        auto loaded = asi::inicfg::load(encode(), path);
        if (!loaded) return;

        auto& ini = *loaded;
        auto& main = ini["main"];
        cjRun = main["cjrun"].asBool(cjRun);
        infiniteRun = main["infrun"].asBool(infiniteRun);
        preventFall = main["antifail"].asBool(preventFall);
        autoMine = main["automine"].asBool(autoMine);
        fastWalk = main["fastwalk"].asBool(fastWalk);
        walkSpeed = static_cast<float>(main["walkspeed"].asNumber(walkSpeed));
        spawnTime = static_cast<int>(main["spawn_time"].asInteger(spawnTime));
        basicEsp = main["esp_basic"].asBool(basicEsp);
        renderLines = main["render_lines"].asBool(renderLines);
        showStats = main["stats"].asBool(showStats);
        auto& advanced = ini["adv"];
        smartEsp = advanced["esp_smart"].asBool(smartEsp);
        autoRoute = advanced["autoroute"].asBool(autoRoute);
        hudX = static_cast<int>(advanced["hud_x"].asInteger(hudX));
        hudY = static_cast<int>(advanced["hud_y"].asInteger(hudY));
        for (std::size_t i = 1; i < prices.size(); ++i) {
            prices[i] = static_cast<int>(ini["price"][priceKeys[i]].asInteger(prices[i]));
        }
        routes = stringValue(ini["routes"]["list"]);
        activeRoute = stringValue(ini["routes"]["active"]);
        auto& respond = ini["auto"];
        autoRespond = respond["auto_respond"].asBool(autoRespond);
        replies = stringValue(respond["auto_respond_text"]);
        replyCooldown = static_cast<int>(respond["auto_respond_delay"].asInteger(replyCooldown));
    }

    void save(const std::filesystem::path& path) const {
        if (auto result = asi::inicfg::save(encode(), path, asi::inicfg::Encoding::gameCodePage); !result) {
            asi::log::warn(result.error().message);
        }
    }

private:
    static constexpr std::array priceKeys{"", "stone", "bronze", "silver", "gold", "metal"};

    static std::string stringValue(const asi::json::Value& value) {
        if (value.isString()) return value.asString();
        if (value.isNumber()) return std::format("{}", value.asNumber());
        if (value.isBool()) return value.asBool() ? "true" : "false";
        return {};
    }

    asi::json::Value encode() const {
        using asi::json::Object;
        auto ini = asi::json::Value::object();
        ini["main"] = Object{
            {"cjrun", cjRun}, {"infrun", infiniteRun}, {"antifail", preventFall},
            {"automine", autoMine}, {"fastwalk", fastWalk}, {"walkspeed", walkSpeed},
            {"spawn_time", spawnTime}, {"esp_basic", basicEsp}, {"render_lines", renderLines},
            {"stats", showStats}
        };
        ini["adv"] = Object{{"esp_smart", smartEsp}, {"autoroute", autoRoute}, {"hud_x", hudX}, {"hud_y", hudY}};
        for (std::size_t i = 1; i < prices.size(); ++i) {
            ini["price"][priceKeys[i]] = prices[i];
        }
        ini["routes"] = Object{{"list", routes}, {"active", activeRoute}};
        ini["auto"] = Object{{"auto_respond", autoRespond}, {"auto_respond_text", replies}, {"auto_respond_delay", replyCooldown}};
        return ini;
    }
};

}
