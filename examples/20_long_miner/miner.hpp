#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <ctime>
#include <map>
#include <optional>
#include <span>

namespace longminer {

enum class Key : int { none = 0, jump = 0x20, forward = 0x57, back = 0x53, left = 0x41, right = 0x44 };
enum class Ore { stone, metal, silver, bronze, gold, unknown };

struct Waypoint {
    asi::Vec3 position;
    Key key;
};

std::span<const Waypoint> route();
double clockSeconds();

inline constexpr std::array oreNames{"Камень", "Металл", "Серебро", "Бронза", "Золото", "Руда"};
inline constexpr std::array<asi::Color, 6> oreColors{
    0xFFD0D0D0, 0xFFFFD34D, 0xFFC8C8C8, 0xFFCD7F32, 0xFFFFD700, 0xFFFFFFFF,
};

class Telegram {
public:
    void load();
    void save();
    void notify(std::string_view text) const;
    asi::Task poll(std::function<void(std::string_view)> command);

    std::array<char, 256> token{}, chat{};

private:
    std::string tokenValue_, chatValue_;
    unsigned configVersion_ = 0;
};

class Miner {
public:
    void observe();
    void start();

private:
    struct Deposit {
        int id;
        Ore type;
        asi::Vec3 position;
        float distance;
    };

    struct Retry {
        int attempts = 0;
        double after = 0;
    };

    void setMenu(bool open);
    void initializeMenu();
    void drawMenu();
    void mainTab();
    void oresTab();
    void statsTab();
    void settingsTab();
    void telegramTab();
    void updateCollisions() const;
    void close();
    void draw();
    void refreshOres();
    Ore oreType(asi::Object object);
    void receivedMaterial(asi::net::BitStreamView payload);
    void removedObject(asi::net::BitStreamView payload);
    void gameText(asi::net::BitStreamView payload);
    bool recoverIfStuck(asi::Vec3 position);
    void face(asi::Vec3 from, asi::Vec3 to);
    void move(Key special = Key::none) const;
    void attempt(int id);
    std::optional<Deposit> nearestDeposit(asi::Vec3 waypoint, asi::Vec3 player) const;
    asi::Task followRoute();
    asi::Task work();
    void telegramCommand(std::string_view command);
    long long total() const;

    Telegram telegram_;
    std::array<bool, 5> selected_{true, false, false, false, false};
    std::array<long long, 5> counts_{};
    bool running_ = false, sprint_ = false, autoJump_ = false, antiStuck_ = true, noCollision_ = false, esp_ = true;
    bool stopDialog_ = false, stopPosition_ = false, stopChat_ = false, exitOnStop_ = false;
    bool menu_ = false, capture_ = false, sessionRunning_ = false;
    int tab_ = 0, goal_ = 1, renderRadius_ = 100;
    std::time_t sessionStart_ = 0;
    std::size_t waypoint_ = 0;
    float cameraHeading_ = 0;
    double lastMine_ = 0, lastScan_ = 0, stoppedAt_ = 0, recoverUntil_ = 0, lastRecovery_ = 0;
    std::optional<asi::Vec3> lastPosition_, currentMiningTarget_, marker_;
    std::map<int, Ore> ores_, pendingMaterials_;
    std::map<int, Retry> retries_;
    std::map<std::int32_t, Ore> handleTypes_;
    asi::DxFont espFont_;
};

}
