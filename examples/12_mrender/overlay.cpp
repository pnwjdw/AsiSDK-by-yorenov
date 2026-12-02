#include "mrender.hpp"
#include "label_pattern.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string_view>

namespace mrender {
namespace {

constexpr std::array<asi::Color, 5> colors{0xFFFF0000, 0xFFFFA500, 0xFFFFFF00, 0xFFFFFFFF, 0xFF00FFFF};
constexpr std::array clothesModels{18893, 2844, 2819, 18919, 18974, 18946, 2705, 2706};
constexpr std::array giftModels{19054, 19055, 19056, 19057, 19058};
constexpr int createTextLabel = 36;
constexpr int removeTextLabel = 58;

bool has(std::string_view text, std::string_view fragment) {
    return text.find(fragment) != std::string_view::npos;
}

asi::Vec2 project(asi::Vec3 position) {
    return asi::convert3DCoordsToScreen(position.x, position.y, position.z);
}

bool visible(asi::Vec3 position, float radius) {
    const auto result = asi::isPointOnScreen(position.x, position.y, position.z, radius);
    return result && *result;
}

}

void Overlay::installTextLabelHooks() {
    asi::net::onReceiveRpc(createTextLabel, [](asi::net::NetMessage& message) {
        auto stream = message.payload();
        const auto id = stream.readUInt16();
        const auto color = stream.readUInt32();
        const auto x = stream.readFloat();
        const auto y = stream.readFloat();
        const auto z = stream.readFloat();
        const auto distance = stream.readFloat();
        const auto ignoreWalls = stream.readUInt8();
        const auto player = stream.readUInt16();
        const auto vehicle = stream.readUInt16();
        if (id && color && x && y && z && distance && ignoreWalls && player && vehicle) {
            if (const auto text = stream.decodeString(4096)) {
                (void)asi::sampCreate3dTextEx(asi::samp::TextLabelId(*id), *text, *color, *x, *y, *z, *distance,
                    *ignoreWalls != 0, asi::samp::PlayerId(*player), asi::samp::VehicleId(*vehicle));
            }
        }
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(removeTextLabel, [](asi::net::NetMessage& message) {
        auto stream = message.payload();
        if (const auto id = stream.readUInt16()) (void)asi::sampDestroy3dText(asi::samp::TextLabelId(*id));
        return asi::HookDecision::pass;
    });
}

void Overlay::refresh(const Config& config) {
    markers_.clear();
    if (!asi::isSampAvailable()) return;
    const auto ped = asi::playerPed();
    const auto coordinates = asi::getCharCoordinates(ped);
    if (!coordinates) return;
    const asi::Vec3 origin{coordinates->positionX, coordinates->positionY, coordinates->positionZ};
    start_ = project(origin);
    color_ = colors[config.color];
    width_ = static_cast<float>(config.width + 1);
    const auto screen = asi::getScreenResolution();
    const auto append = [&](asi::Vec2 target, asi::Vec3 position, std::string_view name, std::string_view separator,
                            std::string_view suffix, bool drawText) {
        std::string label;
        if (drawText) {
            label = name;
            if (!config.hideDistance) {
                label += std::format("{}{:.0f}м{}", separator,
                    std::hypot(origin.x - position.x, origin.y - position.y, origin.z - position.z), suffix);
            }
        }
        markers_.push_back({target, std::move(label)});
    };

    if (config.enabled(Resource::deer)) {
        for (const auto animal : asi::getAllChars()) {
            if (animal == ped || asi::sampGetPlayerIdByCharHandle(animal)) continue;
            const auto model = asi::getCharModel(animal);
            if (!model || model->id != 3150) continue;
            const auto point = asi::getCharCoordinates(animal);
            if (!point) continue;
            const asi::Vec3 position{point->positionX, point->positionY, point->positionZ};
            if (visible(position, 0)) append(project(position), position, " Олень", "\n Дистанция: ", "", true);
        }
    }

    if (config.enabled(Resource::seeds) || config.enabled(Resource::clothes) || config.enabled(Resource::gift)) {
        for (const auto object : asi::getAllObjects()) {
            const auto model = asi::getObjectModel(object);
            if (!model) continue;
            std::string_view name;
            if (config.enabled(Resource::seeds) && model->id == 859) {
                name = " Семена";
            } else if (config.enabled(Resource::clothes) && std::ranges::find(clothesModels, model->id) != clothesModels.end()) {
                name = " Рваная одежда";
            } else if (config.enabled(Resource::gift) && std::ranges::find(giftModels, model->id) != giftModels.end()) {
                name = " Подарок";
            }
            if (name.empty()) continue;
            const auto onScreen = asi::isObjectOnScreen(object);
            if (!onScreen || !*onScreen) continue;
            const auto point = asi::getObjectCoordinates(object);
            if (!point || !point->result) continue;
            const asi::Vec3 position{point->positionX, point->positionY, point->positionZ};
            append(project(position), position, name, "\n Дистанция: ", "", true);
        }
    }

    std::array<std::string, customKeys.size()> encodedPatterns;
    std::array<std::optional<LabelPattern>, customKeys.size()> customPatterns;
    for (std::size_t index = 0; index < customPatterns.size(); ++index) {
        if (!config.customEnabled[index]) continue;
        encodedPatterns[index] = asi::text::convert(config.customText[index].data(), 65001, 1251);
        customPatterns[index].emplace(encodedPatterns[index]);
    }
    const bool matchCustom = std::ranges::any_of(config.customEnabled, [](bool enabled) { return enabled; });
    const bool matchGraffiti = config.repaint || std::ranges::any_of(config.graffiti, [](bool enabled) { return enabled; });
    const bool matchResources = config.enabled(Resource::bookmark) || config.enabled(Resource::flax) ||
        config.enabled(Resource::cotton) || config.enabled(Resource::tree) || config.enabled(Resource::wood) ||
        config.enabled(Resource::underground) || config.enabled(Resource::mushroom) || config.enabled(Resource::ore);
    if (!matchCustom && !matchGraffiti && !matchResources) return;
    for (int id = 0; id <= 2048; ++id) {
        const auto label = asi::sampGet3dTextInfoById(asi::samp::TextLabelId(id));
        if (!label) continue;
        const auto& text = label->text;
        std::optional<asi::Vec2> target;
        bool projected = false;
        const auto draw = [&](std::string_view content, std::string_view separator, std::string_view suffix) {
            if (!projected) {
                projected = true;
                if (visible(label->position, 1)) target = project(label->position);
            }
            if (target) {
                const bool drawText = target->x < screen.width && target->y < screen.height;
                append(*target, label->position, content, separator, suffix, drawText);
            }
        };
        const auto full = [&] {
            draw(text, "\n - (Дистанция: ", ") -");
        };
        const auto shortText = [&](std::string_view name) {
            draw(name, "\n Дистанция: ", "");
        };

        if (config.enabled(Resource::bookmark) && has(text, "Закладка")) full();
        if (config.enabled(Resource::flax) && has(text, "Лён")) full();
        if (config.enabled(Resource::cotton) && has(text, "Хлопок")) full();
        if (config.enabled(Resource::tree) && (has(text, "Кокосовое дерево") || has(text, "Сливовое дерево") ||
                has(text, "Яблочное дерево"))) full();
        if (config.enabled(Resource::wood) && has(text, "Дерево высшего качества")) shortText(" Дерево выс.качества");
        if (config.enabled(Resource::underground) && has(text, "Место добычи ресурсов")) shortText(" Руда(Подземная)");
        if (matchGraffiti && has(text, "Банда: ")) {
            for (std::size_t index = 0; index < gangs.size(); ++index) {
                if (config.graffiti[index] && has(text, std::string("Банда: {90EE90}") + gangs[index].colorAndName)) {
                    draw(text, "\n\n         - (Дистанция: ", ") -");
                }
            }
            if (config.repaint && !has(text, "Повторно закрасить можно через:") && std::ranges::any_of(gangs, [&](const Gang& gang) {
                    return has(text, std::string("Банда: {ff6666}") + gang.colorAndName);
                })) full();
        }
        if (config.enabled(Resource::mushroom) && has(text, "Срезать гриб")) shortText(" Гриб");
        if (config.enabled(Resource::ore) && has(text, "Месторождение ресурсов")) shortText(" Руда");
        if (matchCustom) {
            const auto encodedText = asi::text::convert(text, 65001, 1251);
            for (const auto& pattern : customPatterns) {
                if (pattern && pattern->matches(encodedText)) full();
            }
        }
    }
}

void Overlay::draw() {
    if (markers_.empty()) return;
    if (!font_) {
        auto created = asi::renderCreateFont("Tahoma", 9, asi::FontBold | asi::FontBorder);
        if (!created) return;
        font_ = std::move(*created);
    }
    for (const auto& marker : markers_) {
        (void)asi::renderDrawLine(start_.x, start_.y, marker.target.x, marker.target.y, width_, color_);
        if (!marker.text.empty()) (void)asi::renderFontDrawText(font_, marker.text, marker.target.x, marker.target.y, color_);
    }
}

}
