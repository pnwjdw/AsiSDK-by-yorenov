#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <ctime>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

namespace radio_notifier {

struct Preferences {
    bool windowNotify = true;
    bool telegramNotify = false;
    bool chatNotify = true;
    bool autoReact = false;
    bool autoSpawn = false;
    int afkMinutes = 5;
    int mode = 0;
    int reconnectMinutes = 25;
    int jitterMin = 20;
    int jitterMax = 35;
};

class RadioNotifier {
public:
    asi::Task run();

private:
    Preferences prefs_;
    Preferences draft_;
    asi::json::Value saved_ = asi::json::Value::object();
    std::filesystem::path config_;
    std::mt19937 random_;
    std::vector<std::string> keywords_;
    std::vector<std::string> priority_;
    std::vector<std::string> lastPoints_;
    std::string keywordText_ = "строй, построение, сбор, собираемся, выговор, тренировка, двор, выговоры, ты тут, ты на месте, отзовись, ты здесь, are you here, afk";
    std::string nickname_;
    std::string token_;
    std::string chatId_;
    std::string notification_;
    std::array<char, 1024> keywordInput_{};
    std::array<char, 64> nicknameInput_{};
    std::array<char, 128> tokenInput_{};
    std::array<char, 64> chatIdInput_{};
    ImFont* menuFont_ = nullptr;
    std::time_t notificationTime_ = 0;
    std::time_t lastNotification_ = 0;
    std::time_t lastActivity_ = 0;
    std::time_t reconnectAt_ = 0;
    std::int64_t telegramOffset_ = -1;
    bool open_ = false;
    bool inputCaptured_ = false;
    bool showNotification_ = false;
    bool reconnectPending_ = false;

    void load();
    void save();
    void copyDraft();
    void updateKeywords();
    void setOpen(bool open);
    void initializeFont();
    void draw();
    void drawMenu();
    void drawNotice(std::time_t time);
    void drawReconnect(std::time_t time);
    void drawMainTab();
    void drawSpawnTab();
    void checkMessage(std::string text, bool test, bool requireTag);
    asi::Task react(std::string text, bool afk, bool test);
    asi::Task telegramPolling();
    void sendTelegram(std::string_view text, std::string_view emoji) const;
    int reconnectDelay();
    void serverMessage(asi::net::BitStreamView stream);
    void chatMessage(asi::net::BitStreamView stream);
    asi::HookDecision spawnDialog(asi::net::BitStreamView stream);
    void spawnPacket(asi::net::BitStreamView stream);
};

}
