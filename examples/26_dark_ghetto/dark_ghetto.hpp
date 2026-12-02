#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <string>
#include <string_view>

namespace dark_ghetto {

double now();
constexpr std::array backgrounds{"Графит", "Переливы", "Нет"};

class DarkGhetto {
public:
    asi::Task run();

private:
    struct Point {
        float distance;
        std::string_view tag;
        std::string text;
        asi::Vec3 position;
    };

    struct Row {
        ImVec2 pos;
        ImDrawList* draw;
    };

    asi::json::Value config_;
    std::filesystem::path configPath_;
    std::mt19937 random_;
    std::array<char, 64> keyword_{};
    std::array<float, 4> lineColor_{};
    std::array<float, 4> textColor_{};
    std::map<std::string_view, float> toggleProgress_;
    std::map<std::string_view, bool> dragging_;
    asi::ScreenSize screen_;
    ImFont* body_ = nullptr;
    ImFont* small_ = nullptr;
    ImFont* heading_ = nullptr;
    ImFont* bold_ = nullptr;
    int background_ = 0;
    int tab_ = 0;
    int rowIndex_ = 0;
    double previousFrame_ = 0;
    float frameDelta_ = 0;
    float menuProgress_ = 0;
    float tabFrom_ = 0;
    float tabProgress_ = 1;
    float sectionProgress_ = 1;
    float fade_ = 1;
    float cardWidth_ = 0;
    float columnWidth_ = 0;
    bool open_ = false;

    const asi::json::Value* findSetting(std::string_view key) const;
    bool flag(std::string_view key) const;
    float number(std::string_view key) const;
    std::string text(std::string_view key) const;
    void set(std::string_view key, asi::json::Value value);
    std::array<float, 4> color(std::string_view key) const;
    void loadConfig();
    void saveConfig() const;
    void setOpen(bool open);
    void nearbyObjects();
    asi::Task interact();
    bool shouldInteract() const;
    asi::HookDecision filterDialog(asi::net::BitStreamView stream);
    asi::Task respondToDialog(int id);
    void drawEsp() const;

    void initializeFonts();
    void frame();
    void drawMenu(double time);
    void drawBackground(ImDrawList& draw, ImVec2 at, float height, double time, float alpha);
    void drawSection();
    void card(const std::function<void()>& content);
    Row rowStart();
    void rowLabel(const Row& row, const char* label);
    void toggleRow(const char* label, std::string_view key);
    void sliderRow(const char* label, std::string_view key, float lo, float hi, const char* suffix = " м");
    void colorRow(const char* label, std::string_view key, std::array<float, 4>& values);
    void buttonRow(const char* label, const char* caption, bool danger, const std::function<void()>& action);
};

}
