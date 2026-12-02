#include "helper.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

#include <windows.h>

namespace shachta {
namespace {

using asi::json::Value;

constexpr std::array boolOptions{
    std::pair{"render", &Settings::render}, std::pair{"line", &Settings::line},
    std::pair{"counter", &Settings::counter}, std::pair{"watermark", &Settings::watermark},
    std::pair{"infrun", &Settings::infiniteRun}, std::pair{"nearestOnly", &Settings::nearestOnly},
    std::pair{"sound", &Settings::sound}, std::pair{"hud", &Settings::hud},
    std::pair{"fixTime", &Settings::fixTime}, std::pair{"fixWeather", &Settings::fixWeather},
};

constexpr std::array intOptions{
    std::pair{"maxdist", &Settings::maxDistance}, std::pair{"soundDist", &Settings::soundDistance},
    std::pair{"hour", &Settings::hour}, std::pair{"weather", &Settings::weather},
};

constexpr std::array colorKeys{"r", "g", "b", "a"};

Value serialize(const Settings& settings) {
    auto config = Value::object();
    auto& main = config["main"];
    for (const auto& [key, member] : boolOptions) main[key] = settings.*member;
    for (const auto& [key, member] : intOptions) main[key] = settings.*member;
    for (std::size_t i = 0; i < colorKeys.size(); ++i) main[colorKeys[i]] = settings.color[i];
    main["pattern"] = settings.pattern;
    config["stats"]["total"] = settings.total;
    return config;
}

std::filesystem::path configPath() { return asi::moduleDirectory() / "shachta.ini"; }

float distance(asi::Vec3 a, asi::Vec3 b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

std::optional<asi::Vec3> playerPosition() {
    const auto player = asi::getCharCoordinates(asi::playerPed());
    if (!player) return std::nullopt;
    return asi::Vec3{player->positionX, player->positionY, player->positionZ};
}

bool attached(auto id) { return id.valid() && id.value != 65535; }

std::optional<asi::Vec3> worldPosition(const asi::samp::TextLabelInfo& label) {
    const auto& p = label.position;
    if (attached(label.player)) {
        const auto ped = asi::sampGetCharHandleBySampPlayerId(label.player);
        if (!ped) return std::nullopt;
        const auto result = asi::getOffsetFromCharInWorldCoords(*ped, p.x, p.y, p.z);
        if (!result) return std::nullopt;
        return asi::Vec3{result->X, result->Y, result->Z};
    }
    if (attached(label.vehicle)) {
        const auto car = asi::sampGetCarHandleBySampVehicleId(label.vehicle);
        if (!car) return std::nullopt;
        const auto result = asi::getOffsetFromCarInWorldCoords(*car, p.x, p.y, p.z);
        if (!result) return std::nullopt;
        return asi::Vec3{result->X, result->Y, result->Z};
    }
    return p;
}

asi::Color drawColor(const std::array<float, 4>& color) {
    const auto channel = [](float value) {
        return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255);
    };
    return asi::Color::fromArgb(channel(color[3]), channel(color[0]), channel(color[1]), channel(color[2]));
}

}

void Settings::load() {
    auto result = asi::inicfg::load(serialize(*this), configPath());
    if (!result) return;
    auto& main = (*result)["main"];
    for (const auto& [key, member] : boolOptions) this->*member = main[key].asBool(this->*member);
    for (const auto& [key, member] : intOptions) {
        this->*member = static_cast<int>(std::clamp<long long>(main[key].asInteger(this->*member), INT_MIN, INT_MAX));
    }
    for (std::size_t i = 0; i < colorKeys.size(); ++i) {
        color[i] = static_cast<float>(std::clamp(main[colorKeys[i]].asNumber(color[i]), 0.0, 1.0));
    }
    pattern = main["pattern"].asString(pattern);
    total = (*result)["stats"]["total"].asInteger();
}

void Settings::save() const {
    const auto saved = asi::inicfg::save(serialize(*this), configPath());
    if (!saved) asi::log::warn(saved.error().message);
}

std::string timeText(double seconds) {
    const auto time = static_cast<long long>(seconds);
    return std::format("{:02}:{:02}:{:02}", time / 3600, time / 60 % 60, time % 60);
}

void chat(std::string_view message) {
    (void)asi::sampAddChatMessage("{FFFFFF}[Shachta] {A0A0A0}" + std::string(message), 0xFFFFFFFF).ok();
}

void Helper::start() {
    settings_.load();
    setPattern(settings_.pattern);
    font_ = asi::renderCreateFont("Century Gothic", 9, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
    const auto menu = asi::sampRegisterChatCommand("shachta", [this](std::string_view) {
        setMenu(!menu_);
    });
    const auto render = asi::sampRegisterChatCommand("shr", [this](std::string_view) {
        settings_.render = !settings_.render;
        chat(settings_.render ? "Рендер руды: ВКЛ" : "Рендер руды: ВЫКЛ");
    });
    const auto text = asi::sampRegisterChatCommand("shachtatext", [this](std::string_view argument) {
        if (argument.empty()) {
            chat("Использование: /shachtatext <текст 3D-метки руды>");
            return;
        }
        setPattern(argument);
        chat("Текст поиска задан: " + std::string(argument));
    });
    for (const auto* command : {&menu, &render, &text}) {
        if (!*command) asi::log::error(command->error().message);
    }
    if (settings_.infiniteRun) setInfiniteRun();
    asi::onWindowMessage([this](asi::WindowMessage& event) {
        if (event.message == WM_KILLFOCUS || (event.message == WM_ACTIVATEAPP && event.wparam == 0) ||
            (event.message == WM_SIZE && event.wparam == SIZE_MINIMIZED)) {
            if (capture_ && asi::gui::setInputCapture(false, false)) capture_ = false;
        }
    });
    asi::onGameTick([this] { update(); });
    asi::onD3DPresent([this] { draw(); });
    asi::gui::onInitialize([this] { initializeMenu(); });
    asi::gui::onFrame([this] { drawMenu(); });
    asi::onExitScript([this](bool) { close(); });
    chat("Загружено. Команды: /shachta, /shr (вкл/выкл рендер), /shachtatext <текст>");
}

void Helper::setMenu(bool open) {
    menu_ = open;
    const bool capture = menu_ && asi::isGameWindowForeground() && !asi::isPauseMenuActive();
    if (capture_ != capture && asi::gui::setInputCapture(capture, false)) capture_ = capture;
}

void Helper::setPattern(std::string_view text) {
    auto size = std::min(pattern_.size() - 1, text.size());
    while (size && (static_cast<unsigned char>(text[size - 1]) >= 128) &&
        !asi::text::isValidUtf8(text.substr(0, size))) --size;
    std::copy_n(text.begin(), size, pattern_.begin());
    pattern_[size] = '\0';
}

void Helper::save() {
    if (pattern_.front()) settings_.pattern = pattern_.data();
    settings_.save();
}

void Helper::setSkin(asi::Model model) {
    if (!asi::requestModel(model)) return;
    (void)asi::loadAllModelsNow().ok();
    if (asi::hasModelLoaded(model).value_or(false)) (void)asi::setPlayerModel(asi::PLAYER_HANDLE, model).ok();
    (void)asi::markModelAsNoLongerNeeded(model).ok();
}

void Helper::setCj(bool enabled) {
    if (enabled) {
        const auto model = asi::getCharModel(asi::playerPed());
        if (model) originalSkin_ = *model;
        setSkin(74);
    } else if (originalSkin_) {
        setSkin(*originalSkin_);
    }
}

void Helper::setInfiniteRun() {
    (void)asi::setPlayerNeverGetsTired(asi::PLAYER_HANDLE, settings_.infiniteRun).ok();
}

void Helper::close() {
    if (settings_.infiniteRun) (void)asi::setPlayerNeverGetsTired(asi::PLAYER_HANDLE, false).ok();
    if (cj_ && originalSkin_) setSkin(*originalSkin_);
    if (settings_.fixWeather) (void)asi::releaseWeather().ok();
    if (capture_) setMenu(false);
    save();
    asi::renderReleaseFont(font_);
}

double Helper::elapsed() const { return (std::clock() - sessionStart_) / static_cast<double>(CLOCKS_PER_SEC); }

void Helper::update() {
    setMenu(menu_);
    if (asi::isPauseMenuActive()) return;
    const auto now = std::clock();
    const auto dt = (now - lastTime_) / static_cast<double>(CLOCKS_PER_SEC);
    lastTime_ = now;
    if (dt > 0) fps_ = fps_ * 0.95 + 0.05 / dt;
    if (settings_.fixTime) (void)asi::setTimeOfDay(settings_.hour, 0).ok();
    if (settings_.fixWeather) (void)asi::forceWeatherNow(settings_.weather).ok();
    if (lastPattern_ != pattern_.data()) {
        lastPattern_ = pattern_.data();
        streamRadius_ = 10;
        ores_.clear();
    }
    nearest_.reset();
    visibleOres_ = 0;
    if (settings_.render && !lastPattern_.empty()) {
        if (const auto player = playerPosition()) updateOres(*player);
    }
}

void Helper::updateOres(asi::Vec3 player) {
    for (auto& [key, ore] : ores_) ore.seen = false;
    for (int id = 0; id <= 2048; ++id) {
        if (!asi::sampIs3dTextDefined(id)) continue;
        const auto label = asi::sampGet3dTextInfoById(id);
        if (!label) continue;
        if (!attached(label->player) && !attached(label->vehicle)) {
            streamRadius_ = std::max(streamRadius_, distance(player, label->position));
        }
        if (label->text.find(lastPattern_) == std::string::npos) continue;
        const auto point = worldPosition(*label);
        if (!point || !std::isfinite(point->x) || !std::isfinite(point->y) || !std::isfinite(point->z) ||
            std::abs(point->x) > 1000000.0f || std::abs(point->y) > 1000000.0f ||
            std::abs(point->z) > 1000000.0f) continue;
        const Key key{static_cast<int>(std::floor(point->x)), static_cast<int>(std::floor(point->y)),
            static_cast<int>(std::floor(point->z))};
        const auto ore = ores_.try_emplace(key, Ore{*point}).first;
        ore->second.seen = true;
        streamRadius_ = std::max(streamRadius_, distance(player, *point));
    }

    const auto limit = std::max(10.0f, streamRadius_ * 0.9f);
    float best = std::numeric_limits<float>::infinity();
    for (auto it = ores_.begin(); it != ores_.end();) {
        auto& ore = it->second;
        ore.distance = distance(player, ore.position);
        if (!ore.seen && ore.distance < limit) {
            if (ore.distance < 8) {
                ++sessionMined_;
                ++settings_.total;
            }
            it = ores_.erase(it);
            continue;
        }
        if (ore.distance <= settings_.maxDistance) {
            ++visibleOres_;
            if (ore.distance < best) {
                best = ore.distance;
                nearest_ = it->first;
            }
            if (settings_.sound && !ore.alerted && ore.distance <= settings_.soundDistance) {
                ore.alerted = true;
                (void)asi::addOneOffSound(ore.position.x, ore.position.y, ore.position.z, 1058).ok();
            }
        }
        ++it;
    }
}

void Helper::draw() {
    if (asi::isPauseMenuActive()) return;
    const auto [width, height] = asi::getScreenResolution();
    const auto drawText = [this](std::string_view text, float x, float y, asi::Color color) {
        (void)asi::renderFontDrawText(font_, text, x, y, color).ok();
    };
    if (settings_.render && !lastPattern_.empty() && visibleOres_ != 0) {
        const auto normalColor = drawColor(settings_.color);
        for (const auto& [key, ore] : ores_) {
            const auto& p = ore.position;
            if (ore.distance > settings_.maxDistance || !asi::isPointOnScreen(p.x, p.y, p.z, 3).value_or(false)) continue;
            const bool isNearest = nearest_ && *nearest_ == key;
            const auto color = isNearest ? asi::Color(0xFFFF3030) : normalColor;
            const auto size = isNearest ? 14.0f : 10.0f;
            const auto screen = asi::convert3DCoordsToScreen(p.x, p.y, p.z);
            if (settings_.line && (!settings_.nearestOnly || isNearest)) {
                (void)asi::renderDrawLine(width / 2.0f, static_cast<float>(height), screen.x, screen.y, 2, color).ok();
            }
            drawText(std::format("{:.0f}", ore.distance), screen.x - 15, screen.y + 6, 0xFFFFFFFF);
            (void)asi::renderDrawPolygon(screen.x, screen.y, size, size, 10, 0, color).ok();
        }
    }
    if (debugText_) {
        if (const auto player = playerPosition()) {
            for (int id = 0; id <= 2048; ++id) {
                if (!asi::sampIs3dTextDefined(id)) continue;
                const auto label = asi::sampGet3dTextInfoById(id);
                if (!label || label->text.empty() || distance(label->position, *player) >= 40) continue;
                const auto& p = label->position;
                if (!asi::isPointOnScreen(p.x, p.y, p.z, 3).value_or(false)) continue;
                const auto screen = asi::convert3DCoordsToScreen(p.x, p.y, p.z);
                auto text = label->text;
                std::replace(text.begin(), text.end(), '\n', ' ');
                drawText(std::format("{} [{:.0f}]", text, label->distance), screen.x, screen.y, 0xFFFFFF00);
            }
        }
    }
    auto y = height * 0.5f;
    if (settings_.counter && settings_.render) {
        const auto closest = nearest_ ? std::format("{:.0f} м", ores_.at(*nearest_).distance) : "-";
        drawText(std::format("Руд: {} | Ближайшая: {}", visibleOres_, closest), 10, y, 0xFFFFFFFF);
        y += 18;
    }
    if (settings_.hud) {
        const auto seconds = elapsed();
        const auto rate = seconds > 30 ? sessionMined_ / seconds * 3600 : 0;
        const auto id = asi::sampGetPlayerIdByCharHandle(asi::playerPed());
        const auto ping = id ? asi::sampGetPlayerPing(*id).value_or(0) : 0;
        drawText("Сессия: " + timeText(seconds), 10, y, 0xFFCCCCCC);
        drawText(std::format("Добыто: {} (всего {})", sessionMined_, settings_.total), 10, y + 16, 0xFFCCCCCC);
        drawText(std::format("В час: {:.0f}", rate), 10, y + 32, 0xFFCCCCCC);
        drawText(std::format("FPS: {:.0f} | Пинг: {}", fps_, ping), 10, y + 48, 0xFFCCCCCC);
    }
    if (settings_.watermark) {
        const auto length = asi::renderGetFontDrawTextLength(font_, watermarkText).value_or(0.0f);
        drawText(watermarkText, width - length - 10, height - 25.0f, 0xB0FFFFFF);
    }
}

}
