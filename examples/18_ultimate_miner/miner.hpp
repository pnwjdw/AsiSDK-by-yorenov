#pragma once

#include "miner_settings.hpp"
#include "ore_database.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace ultimate_miner {

constexpr std::array oreNames{"[?]", "Камень", "Бронза", "Серебро", "Золото", "Металл"};

double now();
std::optional<asi::Vec3> charPosition(asi::Ped ped);
bool walking(asi::Ped ped);
void say(std::string_view text);

class Miner {
public:
    asi::Task run();

private:
    enum class RunResult { arrived, abort, stuck, timeout };
    enum class Tab { main, esp, bot, database, spawn, income, routes, reply };

    Settings settings_;
    OreDatabase database_;
    std::filesystem::path configDir_;
    std::filesystem::path settingsPath_;
    std::filesystem::path databasePath_;
    std::array<std::int64_t, 6> mined_{};
    std::mt19937 random_;
    asi::DxFont hudFont_;
    asi::DxFont markerFont_;
    std::array<char, 40> routeInput_{};
    std::array<char, 256> replyInput_{};
    std::vector<asi::Vec3> route_;
    std::vector<asi::Vec3> recorded_;
    std::string recordingName_;
    std::string target_;
    std::string lastMine_;
    std::string stats_;
    ImFont* menuFont_ = nullptr;
    std::size_t routeIndex_ = 0;
    std::int64_t spawnSampleSum_ = 0;
    int spawnSamples_ = 0;
    int statsLines_ = 8;
    double statsTime_ = 0;
    double startTime_ = 0;
    double lastReply_ = 0;
    double databaseFlushTime_ = 0;
    double lastMineTime_ = 0;
    float cameraHeading_ = 0;
    Tab tab_ = Tab::main;
    bool windowOpen_ = false;
    bool recording_ = false;
    bool textureDebug_ = false;
    bool databaseDirty_ = false;
    bool cameraActive_ = false;

    void registerCommands();
    void registerHooks();
    void initFont();
    void setWindow(bool open);
    void saveSettings() const;
    void applyRunningOptions();
    void sampleOres();
    void materialChanged(asi::net::BitStreamView stream);
    void gameText(asi::net::BitStreamView stream);
    void serverMessage(asi::net::BitStreamView stream);
    void sendReply();
    void renderMenu();
    void renderOverlay();
    void renderMarker(Ore& ore, const asi::Vec3& player, std::int64_t timestamp) const;
    void buildStats(std::int64_t timestamp);
    void importDatabase();
    void exportDatabase() const;

    std::vector<std::string> routeNames() const;
    std::filesystem::path routePath(std::string_view name) const;
    bool saveRoute(std::string_view name, const std::vector<asi::Vec3>& points);
    bool loadRoute(std::string_view name);
    bool selectRoute(std::string_view name);
    void deleteRoute(std::string_view name);
    void toggleRecording(std::string_view name, bool fromMenu);
    void drawRoutes();
    void drawReplies();
    void drawSpawn();
    void drawIncome();

    asi::Task monitorDatabase();
    asi::Task autoMine();
    asi::Task patrol();
    asi::Task recordRoute();
    asi::Task delayedReply(int milliseconds);
    asi::Task runToOre(Ore& ore, RunResult& result);
    asi::Task followRoute(std::string& detour);
    asi::Task mineTarget(std::string key);
    bool canPatrol() const;
    void steer(const asi::Vec3& player, const asi::Vec3& destination, bool sprint);
    void releaseCamera();
    std::string readyOre(const asi::Vec3& player);
    std::size_t nearestWaypoint(const asi::Vec3& player) const;
    std::int64_t income() const;
    double sessionHours() const;
};

}
