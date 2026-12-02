#pragma once

#include "farm.hpp"

#include <deque>

namespace farm {

struct Route {
    float width = 0;
    float apex = 0.5f;
    float split = 0;
    std::vector<Vec2> points;
};

struct Bypass {
    std::deque<Vec2> path;
    std::optional<Tick> failedAt;
};

struct Turn {
    float heading;
    float pitch;
    float velocity = 0;
    float lastCommand;
    std::optional<float> filtered;

    static Turn fromCamera();
    void update(float desired, float distance, float dt);
};

float angleDelta(float target, float current);
float heading(Vec2 delta);
Route candidate(Vec2 start, Vec2 end, int number);
std::optional<bool> routeClear(Vec3 start, const std::vector<Vec2>& path, float trim);
Vec2 aim(const Route& route, Vec2 start, Vec2 end, Vec2 point, float& progress,
    std::optional<float> speed = {});
std::vector<Vec2> nearbyPlayers(Vec3 start, Vec3 end);
std::optional<Vec2> playerAim(const std::vector<Vec2>& players, Vec3 point, Vec2 target,
    Vec2 routeAim, Bypass& bypass, Tick now, bool& avoiding);

}
