#pragma once

#include <asi/json.hpp>
#include <asi/samp.hpp>

#include <functional>
#include <memory>
#include <string>

namespace metaminer {

struct ServiceActions {
    std::function<void()> start;
    std::function<void()> stop;
    std::function<std::string()> status;
    std::function<std::string()> stats;
    std::function<std::string()> ore;
    std::function<bool()> toggleEsp;
};

class Services {
public:
    Services(asi::json::Value& settings, ServiceActions actions);
    ~Services();

    void start();
    void notify(std::string text);
    void onChat(std::string text, bool localB, bool privateMessage, bool admin);
    void onDialog(asi::samp::DialogId id, std::string title, std::string text);
    void drawTelegram();
    void drawAi();
    bool telegramConnected() const;
    std::string aiStatus() const;
    void captureScreenshot();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
