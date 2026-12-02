#include "miner.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <numbers>
#include <numeric>

namespace ultimate_miner {
namespace {

constexpr std::array<std::uint32_t, 6> oreColors{
    0xFFAAAAAA, 0xFFDDDDDD, 0xFF8899AA, 0xFF42F4DF, 0xFFFF7722, 0xFFFFDD00
};

asi::Color fade(asi::Color color, double dist) {
    const double progress = std::clamp((dist - 5) / 145, 0.0, 1.0);
    const double alpha = std::floor(255 * (1 - progress * 0.85));
    const auto desired = static_cast<std::uint8_t>(std::floor(color.alpha() * alpha / 255));
    return asi::Color::fromArgb(desired, color.red(), color.green(), color.blue());
}

std::optional<asi::Vec2> project(const asi::Vec3& point, bool allowOffscreen) {
    if (asi::isPointOnScreen(point.x, point.y, point.z, 0).value_or(false)) {
        return asi::convert3DCoordsToScreen(point.x, point.y, point.z);
    }
    if (!allowOffscreen) return std::nullopt;
    const auto camera = asi::getActiveCameraCoordinates();
    const auto look = asi::getActiveCameraPointAt();
    if (!camera || !look) return std::nullopt;

    double fx = look->X - camera->X;
    double fy = look->Y - camera->Y;
    double fz = look->Z - camera->Z;
    const double dx = point.x - camera->X;
    const double dy = point.y - camera->Y;
    const double dz = point.z - camera->Z;
    if (fx * dx + fy * dy + fz * dz <= 0.1) return std::nullopt;

    const auto forwardLength = std::hypot(fx, fy, fz);
    fx /= forwardLength;
    fy /= forwardLength;
    fz /= forwardLength;
    const auto horizontal = std::hypot(fy, fx);
    if (horizontal == 0) return std::nullopt;
    const double rx = fy / horizontal;
    const double ry = -fx / horizontal;
    const double projF = fx * dx + fy * dy + fz * dz;
    const double projR = rx * dx + ry * dy;
    const double projU = ry * fz * dx - rx * fz * dy + (rx * fy - ry * fx) * dz;
    const auto screen = asi::getScreenResolution();
    if (screen.width <= 0 || screen.height <= 0) return std::nullopt;

    const double tangent = std::tan(70 * std::numbers::pi / 360);
    const double aspect = static_cast<double>(screen.width) / screen.height;
    const auto x = (1 + projR / (projF * tangent * aspect)) * screen.width / 2;
    const auto y = (1 - projU / (projF * tangent)) * screen.height / 2;
    return asi::Vec2{static_cast<float>(x), static_cast<float>(y)};
}

void drawCircle(asi::Vec2 point, float radius, asi::Color color) {
    (void)asi::renderDrawPolygon(point.x, point.y, radius * 2, radius * 2, 24, 0, color).ok();
}

}

void Miner::renderMarker(Ore& ore, const asi::Vec3& player, std::int64_t timestamp) const {
    const double dist = distance(player, ore.position);
    if (dist >= 150) return;

    const bool active = ore.collected == 0;
    asi::Color color;
    asi::Color line;
    std::optional<double> progress;
    if (active && (settings_.basicEsp || settings_.smartEsp)) {
        if (ore.type >= 0 && ore.type < static_cast<int>(oreColors.size())) {
            color = oreColors[ore.type];
        }
        line = fade(0xFF00FF00, dist);
    } else if (!active && settings_.smartEsp) {
        const auto remaining = settings_.spawnTime - (timestamp - ore.collected);
        if (remaining > 180 || remaining <= -60) return;
        if (remaining > 60) color = 0xAAFFFFFF;
        else if (remaining > 15) color = 0xAAFFFF00;
        else if (remaining > 0) color = 0xAAAA00FF;
        else color = 0xAAFF0000;
        progress = remaining <= 0 || settings_.spawnTime == 0
            ? 1.0 : std::clamp(1.0 - static_cast<double>(remaining) / settings_.spawnTime, 0.0, 1.0);
        line = fade(color, dist);
    } else {
        return;
    }
    color = fade(color, dist);
    const auto point = project(ore.position, settings_.renderLines);
    if (!point) return;

    const double elapsed = now() - ore.respawnFlash;
    const double flash = ore.respawnFlash > 0 && elapsed < 1.5 ? 1 - elapsed / 1.5 : 0;
    const double pulse = flash > 0 ? 0.5 + 0.5 * std::sin(flash * std::numbers::pi * 6) : 1;
    const float radius = static_cast<float>(std::floor(7 + flash * 6));
    const auto alpha = static_cast<std::uint8_t>(std::floor(color.alpha() * (0.6 + 0.4 * pulse)));
    const auto bright = asi::Color::fromArgb(alpha, color.red(), color.green(), color.blue());
    const auto outline = asi::Color::fromArgb(alpha / 2, color.red() / 4, color.green() / 4, color.blue() / 4);
    drawCircle(*point, radius + 2, outline);
    drawCircle(*point, radius, bright);

    const auto* name = ore.type >= 0 && ore.type < static_cast<int>(oreNames.size()) ? oreNames[ore.type] : oreNames[0];
    const auto label = std::format("{} [{:.0f}m]", name, dist);
    const auto width = asi::renderGetFontDrawTextLength(markerFont_, label).value_or(0.0f);
    const auto height = asi::renderGetFontDrawHeight(markerFont_).value_or(0.0f);
    const float labelX = point->x - width / 2;
    const float labelY = point->y + radius + 4;
    (void)asi::renderDrawBox(labelX - 3, labelY - 1, width + 6, height + 2, 0xAA000000).ok();
    (void)asi::renderFontDrawText(markerFont_, label, labelX, labelY, bright).ok();
    if (progress) {
        const float barWidth = std::max(width + 6, 60.0f);
        const float x = point->x - barWidth / 2;
        const float y = labelY + height + 3;
        (void)asi::renderDrawBox(x, y, barWidth, 4, 0xAA000000).ok();
        (void)asi::renderDrawBox(x, y, std::max(2.0f, std::floor(barWidth * static_cast<float>(*progress))), 4, bright).ok();
    }
    if (settings_.renderLines) {
        const auto start = asi::convert3DCoordsToScreen(player.x, player.y, player.z - 1);
        (void)asi::renderDrawLine(start.x, start.y, point->x, point->y, 1.5f, line).ok();
    }
}

void Miner::buildStats(std::int64_t timestamp) {
    std::size_t active = 0;
    std::size_t pending = 0;
    for (const auto& [key, ore] : database_.all()) {
        if (ore.collected == 0) {
            ++active;
        } else {
            const auto remaining = settings_.spawnTime - (timestamp - ore.collected);
            if (remaining > -60 && remaining <= 180) ++pending;
        }
    }
    const auto total = std::accumulate(mined_.begin(), mined_.end(), std::int64_t{0});
    const auto earnings = income();
    const auto hours = sessionHours();
    statsLines_ = 8;
    stats_ = std::format("СТАТИСТИКА РУД\nДобыто за сессию: {} ({:.1f}/ч)\n", total, total / hours);
    if (earnings > 0) {
        stats_ += std::format("Доход: {} ({:.0f}/ч)\n", earnings, earnings / hours);
        ++statsLines_;
    }
    if (total > 0) {
        for (std::size_t i = 1; i < mined_.size(); ++i) {
            if (mined_[i] <= 0) continue;
            stats_ += std::format(" - {}: {}\n", oreNames[i], mined_[i]);
            ++statsLines_;
        }
        if (mined_[0] > 0) {
            stats_ += std::format(" - Неизвестно: {}\n", mined_[0]);
            ++statsLines_;
        }
    }
    stats_ += '\n';
    if (spawnSamples_ > 0) {
        stats_ += std::format("Сред. время респа: {}с ({} замеров)\n", spawnSampleSum_ / spawnSamples_, spawnSamples_);
        ++statsLines_;
    }
    stats_ += std::format("Руды в очереди на спавн: {}\nВсего точек в базе: {}\nАктивно (сейчас): {}\n",
                          pending, database_.all().size(), active);
    if (settings_.autoRoute) {
        stats_ += std::format("Авто-маршрут: цель {}\n", target_.empty() ? "нет" : "есть");
        ++statsLines_;
    }
    statsTime_ = now();
}

void Miner::renderOverlay() {
    const auto player = charPosition(asi::playerPed());
    if (!player) return;
    const auto timestamp = std::time(nullptr);
    if (settings_.showStats) {
        if (now() - statsTime_ > 0.5) buildStats(timestamp);
        const auto screen = asi::getScreenResolution();
        const float x = static_cast<float>(screen.width - 250);
        const float y = static_cast<float>(screen.height) / 2 - 100;
        (void)asi::renderDrawBox(x - 10, y - 10, 250, static_cast<float>(statsLines_ * 15 + 10), 0xAA000000).ok();
        (void)asi::renderFontDrawText(hudFont_, stats_, x, y, 0xFFFFFFFF).ok();
    }
    if (settings_.basicEsp || settings_.smartEsp) {
        database_.nearby(*player, 38, [&](const std::string&, Ore& ore) { renderMarker(ore, *player, timestamp); });
    }
}

}
