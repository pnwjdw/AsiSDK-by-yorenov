#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace mrender {

enum class Resource { flax, cotton, bookmark, seeds, deer, ore, tree, wood, clothes, mushroom, gift, underground };

struct Toggle {
    const char* key;
    const char* title;
    const char* hint;
};

inline constexpr std::array resourceToggles{
    Toggle{"rflax", "Лен", "Активирует рендер на ресурс лен\nПримечание: Рендер срабатывает на грядки льна у домов"},
    Toggle{"rcotton", "Хлопок", "Активирует рендер на ресурс хлопок\nПримечание: Рендер срабатывает на грядки хлопка у домов"},
    Toggle{"rbookmark", "Закладки", "Активирует рендер на закладки"},
    Toggle{"rseeds", "Семена*", "Активирует рендер на семена наркотиков"},
    Toggle{"rdeer", "Олени", "Активирует рендер на оленей"},
    Toggle{"rore", "Руда", "Активирует рендер на руду\nПримечание: Рендер не показывает название руд"},
    Toggle{"rtree", "Деревья с плодами", "Активирует рендер на деревья"},
    Toggle{"rwood", "Деревья высшего качества", "Активирует рендер на деревья высшего качества"},
    Toggle{"rclothes", "Рваная одежда*", "Активирует рендер на рваную одежду"},
    Toggle{"rmushroom", "Грибы", "Активирует рендер на грибы"},
    Toggle{"rgift", "Подарки(По карте)*", "Активирует рендер на подарки, которые спавнятся по карте"},
    Toggle{"rore_underground", "Руда(Подземная шахта)", "Активирует рендер на руду, которая находится в подземной шахте"}
};

struct Gang {
    const char* key;
    const char* label;
    const char* colorAndName;
};

inline constexpr std::array gangs{
    Gang{"rgrove", "Грув", "{009327}Grove Street"},
    Gang{"rballas", "Баллас", "{CC00CC}East Side Ballas"},
    Gang{"rrifa", "Рифа", "{6666FF}The Rifa"},
    Gang{"raztec", "Ацтек", "{00FFE2}Varrios Los Aztecas"},
    Gang{"rNightWolves", "Ночные волки", "{A87878}Night Wolves"},
    Gang{"rvagos", "Вагос", "{D1DB1C}Los Santos Vagos"}
};

inline constexpr std::array customKeys{"myObjectOne", "myObjectTwo", "myObjectThree", "myObjectFour", "myObjectFive"};
inline constexpr std::array customNames{"nameObjectOne", "nameObjectTwo", "nameObjectThree", "nameObjectFour", "nameObjectFive"};
inline constexpr std::array keys{asi::Key::F12, asi::Key::F2, asi::Key::F3};
inline constexpr std::array keyNames{"F12", "F2", "F3"};

struct Config {
    std::array<bool, resourceToggles.size()> resources{};
    std::array<bool, gangs.size()> graffiti{};
    std::array<bool, customKeys.size()> customEnabled{};
    std::array<std::array<char, 256>, customKeys.size()> customText{};
    std::array<char, 256> command{};
    bool repaint = false;
    bool hideHints = false;
    bool hideDistance = false;
    int extraObjects = 0;
    int originalExtraObjects = 0;
    int key = 0;
    int color = 3;
    int width = 2;

    Config();
    bool enabled(Resource resource) const;
    void load(const std::filesystem::path& path);
    asi::Result<void> save(const std::filesystem::path& path, bool saveExpandedRows);

private:
    asi::json::Value loaded_ = asi::json::Value::object();
    std::optional<int> savedExpandedRows_;
    asi::json::Value encode() const;
};

class Overlay {
public:
    void refresh(const Config& config);
    void draw();
    void installTextLabelHooks();

private:
    struct Marker {
        asi::Vec2 target;
        std::string text;
    };

    asi::DxFont font_;
    std::vector<Marker> markers_;
    asi::Vec2 start_{};
    asi::Color color_ = 0xFFFFFFFF;
    float width_ = 3.0f;
};

void initializeMenuStyle();
void drawSettingsHint(const char* body);
void centered(const char* text);
void link(const wchar_t* url, const char* title);
void drawSpinner();

}
