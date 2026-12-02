#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <ctime>
#include <map>
#include <optional>
#include <tuple>
#include <unordered_map>

namespace shachta {

inline constexpr char watermarkText[] = "Mod by roldozer";
inline constexpr char defaultPattern[] = "Месторождение";

struct Settings {
    bool render = true, line = true, counter = true, watermark = true;
    bool infiniteRun = false, nearestOnly = false, sound = true, hud = true;
    bool fixTime = false, fixWeather = false;
    int maxDistance = 300, soundDistance = 20, hour = 12, weather = 1;
    std::array<float, 4> color{1.0f, 0.8f, 0.0f, 1.0f};
    std::string pattern = defaultPattern;
    long long total = 0;

    void load();
    void save() const;
};

class Helper {
public:
    void start();

private:
    using Key = std::tuple<int, int, int>;
    struct Ore {
        asi::Vec3 position;
        float distance = 0;
        bool alerted = false, seen = false;
    };

    void setMenu(bool open);
    void update();
    void updateOres(asi::Vec3 player);
    void draw();
    void setPattern(std::string_view text);
    void save();
    void setSkin(asi::Model model);
    void setCj(bool enabled);
    void setInfiniteRun();
    void close();
    void initializeMenu();
    void drawMenu();
    void drawRenderTab();
    void drawAlertsTab();
    void drawCharacterTab();
    void drawVisualsTab();
    void drawSettingsTab();
    bool toggle(const char* label, bool& value);

    double elapsed() const;

    Settings settings_;
    asi::DxFont font_;
    ImFont* menuFont_ = nullptr;
    std::array<char, 64> pattern_{};
    std::string lastPattern_;
    std::optional<asi::Model> originalSkin_;
    std::map<Key, Ore> ores_;
    std::optional<Key> nearest_;
    float streamRadius_ = 10;
    int visibleOres_ = 0;
    long long sessionMined_ = 0;
    bool menu_ = false, capture_ = false, debugText_ = false, cj_ = false;
    int tab_ = 0;
    std::unordered_map<std::string_view, float> animation_;
    std::clock_t sessionStart_ = std::clock(), lastTime_ = sessionStart_;
    double fps_ = 60;
};

std::string timeText(double seconds);
void chat(std::string_view message);

}
