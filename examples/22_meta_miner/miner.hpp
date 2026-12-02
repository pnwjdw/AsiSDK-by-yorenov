#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace metaminer {

enum class RouteAction { move, forward, backward, left, right, jump };

struct Waypoint {
    asi::Vec3 position;
    RouteAction action;
};

std::span<const Waypoint> builtInRoute();
std::filesystem::path resourceDirectory();
void writeLog(std::string_view file, std::string_view text, bool append = true);
std::string logTimestamp();

inline constexpr std::string_view version = "0.4.2-beta";

class Miner {
public:
    explicit Miner(asi::json::Value& settings);

    void start(bool startSession);
    void stop();
    void toggleRecording();
    asi::Task tick();
    void drawEsp();
    void refreshOre(bool force);
    void materialChanged(int id, std::string texture);
    void removeObject(int id);
    void recordReward(std::string text);
    void updateCollision(bool enabled);
    void debugReport();

    bool active() const { return active_; }
    bool debug() const { return debug_; }
    void toggleDebug() { debug_ = !debug_; }
    std::size_t routePoint() const { return routePoint_ + 1; }
    const std::string& action() const { return action_; }
    const std::string& detail() const { return detail_; }
    const std::array<int, 5>& oreTotals() const { return totals_; }
    void resetStats() { totals_.fill(0); }
    int total() const;
    int elapsed() const;
    double perMinute() const;
    int oreCount() const;
    std::string oreReport();
    std::string status() const;
    std::string diagnostics() const;
    void setAction(std::string action, std::string detail);

    struct ScanInfo {
        int models = 0;
        int mapped = 0;
        float nearest = 9999.0f;
        int packets = 0;
        int recognized = 0;
        int injected = 0;
        int resolved = 0;
        int pending = 0;
        int lastId = -1;
        int lastModel = -1;
        std::string lastTexture;
        std::string reason;
    };

    const ScanInfo& scanInfo() const { return scan_; }

private:
    struct Ore {
        asi::Object handle;
        asi::Vec3 position;
        int model;
        int type;
    };

    struct MiningRetry {
        int cycle = 0;
        int attempts = 0;
        double after = 0.0;
    };

    struct Recording {
        bool active = false;
        std::vector<Waypoint> points;
        double lastAt = 0.0;
    };

    bool hasNearbyPlayer(const asi::Vec3& position) const;
    void recordingTick();
    void turnToward(const asi::Vec3& from, const asi::Vec3& to);
    bool tryRecover(const asi::Vec3& position);
    void addRetry(int id);
    std::optional<std::pair<int, Ore>> routeOre(const asi::Vec3& player, const asi::Vec3& waypoint) const;
    asi::Task followRoute();
    void advanceRoute();

    asi::json::Value& settings_;
    bool active_ = false;
    bool debug_ = false;
    std::time_t startedAt_ = 0;
    std::array<int, 5> totals_{};
    std::map<int, Ore> ores_;
    std::map<int, int> materials_;
    std::map<int, std::string> pendingMaterials_;
    std::map<int, MiningRetry> retries_;
    ScanInfo scan_;
    std::size_t routePoint_ = 0;
    int routeCycle_ = 0;
    double lastScan_ = 0.0;
    double mineStarted_ = 0.0;
    std::optional<asi::Vec3> miningPosition_;
    float cameraHeading_ = 0.0f;
    std::optional<asi::Vec3> lastPosition_;
    double stuckSince_ = 0.0;
    double lastRecovery_ = 0.0;
    double recoveringUntil_ = 0.0;
    std::string action_ = "boot";
    std::string detail_;
    Recording recording_;
    asi::DxFont espFont_;
};

}
