#include "miner.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace ultimate_miner {
namespace {

std::string normalizeName(std::string_view input) {
    auto encoded = asi::text::toGame(input);
    std::erase_if(encoded, [](unsigned char ch) {
        return std::iscntrl(ch) || std::string_view(R"(\/:*?"<>|)").find(ch) != std::string_view::npos;
    });
    const auto first = encoded.find_first_not_of(" \t\r\n\v\f");
    if (first == std::string::npos) return {};
    const auto last = encoded.find_last_not_of(" \t\r\n\v\f");
    return asi::text::fromGame(encoded.substr(first, std::min<std::size_t>(last - first + 1, 40)));
}

}

std::vector<std::string> Miner::routeNames() const {
    std::istringstream input(settings_.routes);
    std::vector<std::string> names;
    for (std::string value; std::getline(input, value, '|');) {
        if (!value.empty()) names.push_back(std::move(value));
    }
    return names;
}

std::filesystem::path Miner::routePath(std::string_view name) const {
    return configDir_ / asi::text::widen(std::format("miner_route_{}.dat", normalizeName(name)));
}

bool Miner::saveRoute(std::string_view name, const std::vector<asi::Vec3>& points) {
    const auto normalized = normalizeName(name);
    if (normalized.empty() || points.size() < 2) return false;
    std::ofstream output(routePath(normalized));
    if (!output) return false;
    for (const auto& point : points) {
        output << std::format("{:.3f}|{:.3f}|{:.3f}\n", point.x, point.y, point.z);
    }
    output.close();
    if (!output) return false;

    auto names = routeNames();
    if (std::find(names.begin(), names.end(), normalized) == names.end()) {
        if (!settings_.routes.empty()) settings_.routes += '|';
        settings_.routes += normalized;
    }
    route_ = points;
    settings_.activeRoute = normalized;
    saveSettings();
    return true;
}

bool Miner::loadRoute(std::string_view name) {
    std::ifstream input(routePath(name));
    if (!input) return false;
    std::vector<asi::Vec3> points;
    for (std::string line; std::getline(input, line);) {
        asi::Vec3 point;
        if (std::sscanf(line.c_str(), "%f|%f|%f", &point.x, &point.y, &point.z) == 3 &&
            std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z)) {
            points.push_back(point);
        }
    }
    if (points.size() < 2) return false;
    route_ = std::move(points);
    return true;
}

bool Miner::selectRoute(std::string_view name) {
    if (!loadRoute(name)) return false;
    settings_.activeRoute = name;
    saveSettings();
    return true;
}

void Miner::deleteRoute(std::string_view name) {
    std::error_code error;
    std::filesystem::remove(routePath(name), error);
    const auto names = routeNames();
    settings_.routes.clear();
    for (const auto& route : names) {
        if (route == name) continue;
        if (!settings_.routes.empty()) settings_.routes += '|';
        settings_.routes += route;
    }
    if (settings_.activeRoute == name) settings_.activeRoute.clear();
    saveSettings();
}

void Miner::toggleRecording(std::string_view rawName, bool fromMenu) {
    auto name = normalizeName(rawName);
    if (recording_) {
        recording_ = false;
        if (name.empty() && !fromMenu) name = recordingName_;
        if (name.empty()) name = std::format("маршрут{}", routeNames().size() + 1);
        if (recorded_.size() < 2) {
            say("{FF4444}[Miner] Мало точек, маршрут не сохранён");
        } else if (saveRoute(name, recorded_)) {
            say(std::format("{{00FF00}}[Miner] Маршрут сохранён: {} ({} точек)", name, recorded_.size()));
        } else if (fromMenu) {
            say("{FF4444}[Miner] Мало точек, маршрут не сохранён");
        } else {
            say("{FF4444}[Miner] Не удалось сохранить маршрут");
        }
        return;
    }
    recorded_.clear();
    if (!fromMenu) recordingName_ = std::move(name);
    recording_ = true;
    if (fromMenu) {
        say("{00FFFF}[Miner] Запись маршрута началась. Пробеги круг и нажми \"Остановить и сохранить\".");
    } else {
        say("{00FFFF}[Miner] Запись ВКЛ. Пробеги круг и введи /minerec для сохранения.");
    }
}

asi::Task Miner::recordRoute() {
    for (;;) {
        co_await asi::wait(300);
        const auto ped = asi::playerPed();
        if (!recording_ || !ped || asi::isCharDead(ped).value_or(true)) continue;
        const auto position = charPosition(ped);
        if (position && (recorded_.empty() || distance(recorded_.back(), *position) >= 2)) {
            recorded_.push_back(*position);
        }
    }
}

}
