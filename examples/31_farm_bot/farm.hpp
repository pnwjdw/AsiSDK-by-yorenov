#pragma once

#include <asi/sdk.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace farm {

using asi::Vec2;
using asi::Vec3;
using Tick = std::uint32_t;

enum class Crop { cotton, linen };

constexpr std::size_t index(Crop crop) { return static_cast<std::size_t>(crop); }
constexpr const char* cropName(Crop crop) { return crop == Crop::cotton ? "cotton" : "linen"; }
constexpr const char* cropLabel(Crop crop) { return crop == Crop::cotton ? "Хлопок" : "Лён"; }

Tick clock();
std::optional<Vec3> position(asi::Ped ped);
std::filesystem::path dataPath(std::filesystem::path name);
int randomInt(int minimum, int maximum);

inline Vec2 xy(Vec3 v) { return {v.x, v.y}; }
inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
inline Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
inline Vec2 operator*(Vec2 v, float scale) { return {v.x * scale, v.y * scale}; }
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float length(Vec2 v) { return std::hypot(v.x, v.y); }
inline float distance(Vec2 a, Vec2 b) { return length(a - b); }
inline float distance(Vec3 a, Vec3 b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

struct Settings {
    bool showHud = true;
    bool linen = false;
    bool sprint = true;
    bool jumps = true;
    bool avoidPlayers = true;
    int jumpPause = 850;
    int jumpStopDistance = 12;
    bool showTarget = false;
    int markerRadius = 3;
    bool stopWithDialog = false;
    bool stopNearAdmin = false;
    int adminRadius = 30;
    bool stopSuddenPlayer = true;
    bool stopOnTeleport = true;
    bool waitForCrop = true;
    int idleDelay = 100;
    int hudWidth = 205;
    int hudHeight = 82;
    int key1 = 'O';
    int key2 = 'H';

    Crop crop() const { return linen ? Crop::linen : Crop::cotton; }
    void load();
    void save() const;
};

const std::vector<int>& bindKeys();
std::string keyName(int key);

struct Plant {
    int id;
    int bed;
    Crop crop;
    Vec3 point;
    std::string text;
    bool waiting = false;
    bool harvesting = false;

    bool ready(bool partial = false) const;
    std::optional<int> remaining() const;
};

std::optional<Plant> readPlant(int id, Crop crop);
bool valid(const Plant& plant);

}
