#include "farm.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdlib>
#include <random>

namespace farm {
namespace {

using asi::json::Value;

struct Switch {
    const char* section;
    const char* key;
    bool Settings::*member;
};

struct Number {
    const char* section;
    const char* key;
    int Settings::*member;
    int minimum;
    int maximum;
};

constexpr Switch switches[] = {
    {"bot", "statss", &Settings::showHud},
    {"bot", "isLien", &Settings::linen},
    {"movement", "sprint", &Settings::sprint},
    {"movement", "jumps", &Settings::jumps},
    {"movement", "avoidPlayers", &Settings::avoidPlayers},
    {"movement", "showTarget", &Settings::showTarget},
    {"safety", "stopWithDialog", &Settings::stopWithDialog},
    {"safety", "stopNearAdmin", &Settings::stopNearAdmin},
    {"safety", "stopSuddenPlayer", &Settings::stopSuddenPlayer},
    {"safety", "stopOnTeleport", &Settings::stopOnTeleport},
    {"search", "patrol", &Settings::waitForCrop},
};

constexpr Number numbers[] = {
    {"movement", "jumpPause", &Settings::jumpPause, 450, 1800},
    {"movement", "jumpStopDistance", &Settings::jumpStopDistance, 8, 25},
    {"movement", "markerRadius", &Settings::markerRadius, 1, 5},
    {"safety", "adminRadius", &Settings::adminRadius, 5, 300},
    {"search", "idleDelay", &Settings::idleDelay, 100, 1000},
    {"hud", "width", &Settings::hudWidth, 170, 615},
    {"hud", "height", &Settings::hudHeight, 72, 246},
    {"bind", "key1", &Settings::key1, 0, 255},
    {"bind", "key2", &Settings::key2, 0, 255},
};

Value serialize(const Settings& settings) {
    auto config = Value::object();
    for (const auto& entry : switches) {
        config[entry.section][entry.key] = settings.*entry.member;
    }
    for (const auto& entry : numbers) {
        config[entry.section][entry.key] = settings.*entry.member;
    }
    return config;
}

constexpr std::array cottonBeds{
    Vec3{-316.294f, -1489.070f, 12.657f}, Vec3{-315.464f, -1514.250f, 12.867f},
    Vec3{-314.104f, -1538.941f, 13.077f}, Vec3{-292.474f, -1489.070f, 8.627f},
    Vec3{-291.794f, -1514.890f, 8.677f}, Vec3{-291.034f, -1538.941f, 8.677f},
    Vec3{-269.204f, -1489.070f, 5.947f}, Vec3{-268.094f, -1514.830f, 5.947f},
    Vec3{-267.344f, -1538.809f, 4.897f}, Vec3{-246.884f, -1514.639f, 7.337f},
    Vec3{-246.614f, -1489.070f, 6.897f}, Vec3{-245.524f, -1538.609f, 5.907f},
    Vec3{-226.244f, -1538.009f, 7.157f}, Vec3{-226.244f, -1515.569f, 7.567f},
    Vec3{-225.984f, -1488.640f, 7.987f},
};

constexpr std::array linenBeds{
    Vec3{-309.909f, -1416.794f, 15.047f}, Vec3{-309.599f, -1395.703f, 13.367f},
    Vec3{-289.439f, -1416.732f, 13.157f}, Vec3{-288.339f, -1395.503f, 11.997f},
    Vec3{-265.339f, -1416.574f, 10.267f}, Vec3{-264.929f, -1395.123f, 11.407f},
    Vec3{-240.189f, -1391.443f, 10.297f}, Vec3{-239.639f, -1414.434f, 8.017f},
    Vec3{-213.739f, -1411.443f, 6.027f}, Vec3{-213.629f, -1389.404f, 7.097f},
    Vec3{-190.089f, -1387.533f, 5.697f}, Vec3{-188.459f, -1407.814f, 4.607f},
};

int matchBed(Vec3 point, Crop crop) {
    const std::span<const Vec3> beds = crop == Crop::cotton ? std::span<const Vec3>(cottonBeds)
                                                        : std::span<const Vec3>(linenBeds);
    int best = -1;
    float bestDistance = 25.0f;
    for (std::size_t i = 0; i < beds.size(); ++i) {
        const auto delta = xy(point) - xy(beds[i]);
        const auto squared = dot(delta, delta);
        if (squared <= 25.0f && std::abs(point.z - beds[i].z) <= 3.0f &&
            (best < 0 || squared < bestDistance)) {
            best = static_cast<int>(i);
            bestDistance = squared;
        }
    }
    return best;
}

void removeColors(std::string& text) {
    for (std::size_t at = text.find('{'); at != text.npos; at = text.find('{', at)) {
        const auto end = text.find('}', at + 1);
        if (end != text.npos && (end - at == 7 || end - at == 9) &&
            std::all_of(text.begin() + at + 1, text.begin() + end, [](unsigned char ch) {
                return std::isxdigit(ch) != 0;
            })) {
            text.erase(at, end - at + 1);
        } else {
            ++at;
        }
    }
}

bool digit(unsigned char ch) { return ch >= '0' && ch <= '9'; }

}

Tick clock() { return static_cast<Tick>(asi::getGameTimer().value_or(0)); }

std::optional<Vec3> position(asi::Ped ped) {
    const auto coords = asi::getCharCoordinates(ped);
    if (!coords || !std::isfinite(coords->positionX) || !std::isfinite(coords->positionY) ||
        !std::isfinite(coords->positionZ)) {
        return std::nullopt;
    }
    return Vec3{coords->positionX, coords->positionY, coords->positionZ};
}

std::filesystem::path dataPath(std::filesystem::path name) {
    return asi::moduleDirectory() / name;
}

int randomInt(int minimum, int maximum) {
    static std::mt19937 engine(std::random_device{}());
    return std::uniform_int_distribution<int>(minimum, maximum)(engine);
}

const std::vector<int>& bindKeys() {
    static const auto keys = [] {
        std::vector<int> result{0x11};
        for (int key = '0'; key <= '9'; ++key) result.push_back(key);
        for (int key = 'A'; key <= 'Z'; ++key) {
            if (std::string_view("WASD").find(static_cast<char>(key)) == std::string_view::npos) {
                result.push_back(key);
            }
        }
        for (int key = 0x70; key <= 0x7b; ++key) result.push_back(key);
        return result;
    }();
    return keys;
}

std::string keyName(int key) {
    if (key == 0x11) return "Ctrl";
    if (key >= 0x70 && key <= 0x7b) return "F" + std::to_string(key - 0x6f);
    return std::string(1, static_cast<char>(key));
}

void Settings::load() {
    const auto config = asi::inicfg::load(serialize(*this), dataPath("farmbot.ini"));
    if (!config) return;
    for (const auto& entry : switches) {
        if (const auto* section = config->find(entry.section)) {
            if (const auto* value = section->find(entry.key)) {
                this->*entry.member = value->asBool(this->*entry.member);
            }
        }
    }
    for (const auto& entry : numbers) {
        if (const auto* section = config->find(entry.section)) {
            if (const auto* value = section->find(entry.key)) {
                double number = value->asNumber(this->*entry.member);
                if (value->isString()) {
                    const auto text = value->asString();
                    char* end = nullptr;
                    const auto parsed = std::strtod(text.c_str(), &end);
                    if (end != text.c_str()) {
                        while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
                        if (*end == '\0') number = parsed;
                    }
                }
                if (std::isfinite(number)) {
                    this->*entry.member = static_cast<int>(std::round(std::clamp(number,
                        static_cast<double>(entry.minimum), static_cast<double>(entry.maximum))));
                }
            }
        }
    }
    const auto& keys = bindKeys();
    if (!std::binary_search(keys.begin(), keys.end(), key1)) key1 = 'O';
    if (key2 != 0 && !std::binary_search(keys.begin(), keys.end(), key2)) key2 = 'H';
    if (key1 == key2) key2 = 0;
    if (config->contains("main")) save();
}

void Settings::save() const {
    const auto saved = asi::inicfg::save(serialize(*this), dataPath("farmbot.ini"));
    if (!saved) asi::log::warn("[FarmBot] Configuration save failed");
}

bool Plant::ready(bool partial) const {
    if (text.find("Можно собрать") == text.npos) return false;
    if (partial) return true;
    for (auto at = text.find("10"); at != text.npos; at = text.find("10", at + 2)) {
        if ((at == 0 || !digit(text[at - 1])) && (at + 2 == text.size() || !digit(text[at + 2]))) {
            return true;
        }
    }
    return false;
}

std::optional<int> Plant::remaining() const {
    if (ready(true)) return std::nullopt;
    constexpr std::string_view prefix = "Осталось";
    const char* end = text.data() + text.size();
    for (auto at = text.find(prefix); at != text.npos; at = text.find(prefix, at + prefix.size())) {
        const char* start = text.data() + at + prefix.size();
        if (start == end || !std::isspace(static_cast<unsigned char>(*start))) continue;
        do {
            ++start;
        } while (start != end && std::isspace(static_cast<unsigned char>(*start)));
        if (start == end || !digit(*start)) continue;
        int minutes = 0;
        const auto parsed = std::from_chars(start, end, minutes);
        if (end - parsed.ptr < 3 || *parsed.ptr != ':' || !digit(parsed.ptr[1]) ||
            !digit(parsed.ptr[2]) || (end - parsed.ptr > 3 && digit(parsed.ptr[3]))) continue;
        const int seconds = (parsed.ptr[1] - '0') * 10 + parsed.ptr[2] - '0';
        if (parsed.ec != std::errc{} || seconds >= 60 || minutes > (INT_MAX - seconds) / 60) return std::nullopt;
        return minutes * 60 + seconds;
    }
    return std::nullopt;
}

std::optional<Plant> readPlant(int id, Crop crop) {
    if (!asi::sampIs3dTextDefined(id)) return std::nullopt;
    const auto info = asi::sampGet3dTextInfoById(id);
    if (!info) return std::nullopt;
    const auto point = info->position;
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) return std::nullopt;
    const int bed = matchBed(point, crop);
    if (bed < 0) return std::nullopt;
    auto text = asi::text::isValidUtf8(info->text) ? info->text : asi::text::fromGame(info->text);
    removeColors(text);
    if (text.find(cropLabel(crop)) == text.npos) return std::nullopt;
    return Plant{id, bed, crop, point, std::move(text)};
}

bool valid(const Plant& plant) {
    const auto current = readPlant(plant.id, plant.crop);
    return current && distance(current->point, plant.point) <= 0.3f &&
        (plant.waiting || current->ready(plant.harvesting));
}

}
