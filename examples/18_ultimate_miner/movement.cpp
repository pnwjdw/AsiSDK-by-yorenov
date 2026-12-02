#include "miner.hpp"

#include <cmath>
#include <limits>
#include <numbers>

namespace ultimate_miner {
namespace {

constexpr float radians = std::numbers::pi_v<float> / 180;
constexpr double stuckInterval = 1.8;
constexpr double stuckDistance = 0.5;
constexpr int maxBounces = 3;
constexpr float probeDistance = 3;

void keyState(int key, int value) {
    (void)asi::setGameKeyState(key, value).ok();
}

void virtualKey(int key, bool pressed) {
    (void)asi::setVirtualKeyDown(key, pressed).ok();
}

void stopMoving() {
    keyState(1, 0);
    keyState(16, 0);
    keyState(2, 0);
}

asi::Task bounce(int attempt, int duration) {
    stopMoving();
    virtualKey(0x20, true);
    co_await asi::wait(60);
    virtualKey(0x20, false);
    keyState(2, attempt % 2 == 0 ? -128 : 128);
    co_await asi::wait(duration);
    keyState(2, 0);
}

bool clearAhead(const asi::Vec3& player, float dx, float dy) {
    const asi::Vec3 from{player.x, player.y, player.z + 0.8f};
    const asi::Vec3 to{player.x + dx * probeDistance, player.y + dy * probeDistance, from.z};
    const auto collision = asi::processLineOfSight(from, to);
    return !collision || !collision->has_value();
}

std::vector<asi::Vec3> otherPlayers() {
    std::vector<asi::Vec3> others;
    const auto local = asi::playerPed();
    for (const auto ped : asi::getAllChars()) {
        if (ped == local) continue;
        if (const auto coords = charPosition(ped)) others.push_back(*coords);
    }
    return others;
}

bool occupied(const asi::Vec3& point, const std::vector<asi::Vec3>& players) {
    for (const auto& player : players) {
        if (distance(point, player) < 5) return true;
    }
    return false;
}

}

asi::Task Miner::autoMine() {
    double previousPress = 0;
    for (;;) {
        co_await asi::wait(50);
        const auto ped = asi::playerPed();
        if (!settings_.autoMine || !walking(ped) || now() - previousPress <= 6) continue;
        const auto player = charPosition(ped);
        if (!player) continue;
        bool nearOre = false;
        database_.nearby(*player, 1, [&](const std::string&, const Ore& ore) {
            if (ore.collected == 0 && distance(*player, ore.position) < 3) nearOre = true;
        });
        if (!nearOre) continue;
        const auto velocity = asi::getCharVelocity(ped);
        if (!velocity || std::hypot(velocity->vecX, velocity->vecY) >= 0.05f ||
            asi::isCharPlayingAnim(ped, "BOMBER_plant").value_or(false)) continue;

        keyState(21, 255);
        virtualKey(18, true);
        co_await asi::wait(100);
        virtualKey(18, false);
        previousPress = now();
    }
}

bool Miner::canPatrol() const {
    return settings_.autoRoute && walking(asi::playerPed()) && !asi::sampIsChatInputActive() &&
           !asi::sampIsDialogActive() && !asi::isPauseMenuActive();
}

void Miner::steer(const asi::Vec3& player, const asi::Vec3& destination, bool sprint) {
    float dx = destination.x - player.x;
    float dy = destination.y - player.y;
    if (const float length = std::hypot(dx, dy); length > 0) {
        dx /= length;
        dy /= length;
    }
    if (!clearAhead(player, dx, dy)) {
        for (const auto degrees : {25, -25, 50, -50, 75, -75}) {
            const float angle = degrees * radians;
            const float x = dx * std::cos(angle) - dy * std::sin(angle);
            const float y = dx * std::sin(angle) + dy * std::cos(angle);
            if (clearAhead(player, x, y)) {
                dx = x;
                dy = y;
                break;
            }
        }
    }

    const float heading = asi::getHeadingFromVector2d(dx, dy).value_or(cameraHeading_);
    const float difference = std::remainder(heading - cameraHeading_, 360);
    if (std::abs(difference) > 1) {
        const float delta = std::copysign(std::max(2.0f, std::abs(difference * 0.45f)), difference);
        cameraHeading_ = std::fmod(cameraHeading_ + delta + 360, 360);
    } else {
        cameraHeading_ = heading;
    }
    (void)asi::setCameraPositionUnfixed(0, (cameraHeading_ - 90) * radians).ok();
    cameraActive_ = true;
    keyState(1, -255);
    keyState(16, sprint ? 1 : 0);
}

void Miner::releaseCamera() {
    if (!cameraActive_) return;
    stopMoving();
    (void)asi::restoreCamera().ok();
    cameraActive_ = false;
}

std::string Miner::readyOre(const asi::Vec3& player) {
    const auto timestamp = now();
    double bestDistance = 50;
    std::string best;
    std::optional<std::vector<asi::Vec3>> others;
    database_.nearby(player, 13, [&](const std::string& key, const Ore& ore) {
        if (ore.collected != 0 || timestamp < ore.bannedUntil) return;
        const double currentDistance = distance(player, ore.position);
        if (currentDistance >= bestDistance) return;
        if (!others) others = otherPlayers();
        if (!occupied(ore.position, *others)) {
            best = key;
            bestDistance = currentDistance;
        }
    });
    return best;
}

std::size_t Miner::nearestWaypoint(const asi::Vec3& player) const {
    double best = std::numeric_limits<double>::infinity();
    std::size_t chosen = 0;
    for (std::size_t index = 0; index < route_.size(); ++index) {
        if (const double current = distance(player, route_[index]); current < best) {
            best = current;
            chosen = index;
        }
    }
    return chosen;
}

asi::Task Miner::runToOre(Ore& ore, RunResult& result) {
    result = RunResult::abort;
    if (occupied(ore.position, otherPlayers())) {
        ore.bannedUntil = now() + 6;
        co_return;
    }

    auto lastDistance = std::numeric_limits<double>::infinity();
    double previousCheck = now();
    const double started = previousCheck;
    double occupancyCheck = 0;
    int bounces = 0;
    while (canPatrol()) {
        const auto player = charPosition(asi::playerPed());
        if (!player) break;
        const double remaining = distance(*player, ore.position);
        if (remaining <= 1.5) {
            result = RunResult::arrived;
            break;
        }
        if (now() - occupancyCheck > 0.5) {
            occupancyCheck = now();
            if (occupied(ore.position, otherPlayers())) break;
        }

        steer(*player, ore.position, remaining > 4);
        if (now() - previousCheck >= stuckInterval) {
            if (lastDistance - remaining < stuckDistance) {
                if (++bounces >= maxBounces) {
                    ore.bannedUntil = now() + 30;
                    result = RunResult::stuck;
                    break;
                }
                co_await bounce(bounces, 300);
            } else {
                bounces = 0;
            }
            lastDistance = remaining;
            previousCheck = now();
        }
        if (now() - started > 14) {
            result = RunResult::timeout;
            break;
        }
        co_await asi::wait(0);
    }
    stopMoving();
}

asi::Task Miner::mineTarget(std::string key) {
    const auto found = database_.all().find(key);
    if (found == database_.all().end()) co_return;
    auto& ore = found->second;
    RunResult status = RunResult::abort;
    co_await runToOre(ore, status);
    if (status != RunResult::arrived) co_return;

    const double started = now();
    while (settings_.autoRoute && walking(asi::playerPed()) && ore.collected == 0) {
        lastMine_ = key;
        lastMineTime_ = now();
        stopMoving();
        keyState(21, 255);
        virtualKey(18, true);
        co_await asi::wait(110);
        virtualKey(18, false);
        keyState(21, 0);
        co_await asi::wait(350);
        if (now() - started > 15) {
            ore.bannedUntil = now() + 15;
            break;
        }
    }
}

asi::Task Miner::followRoute(std::string& detour) {
    double previousCheck = now();
    auto lastPosition = charPosition(asi::playerPed()).value_or(asi::Vec3{});
    double oreCheck = 0;
    int bounces = 0;
    double waypointTime = now();
    auto lastIndex = routeIndex_;
    while (canPatrol() && !route_.empty()) {
        const auto player = charPosition(asi::playerPed());
        if (!player) break;
        const auto count = route_.size();
        if (routeIndex_ >= count) routeIndex_ = 0;

        if (now() - oreCheck > 0.3) {
            oreCheck = now();
            detour = readyOre(*player);
            if (!detour.empty()) co_return;
        }
        for (std::size_t visited = 0; visited < count && distance(*player, route_[routeIndex_]) < 3; ++visited) {
            routeIndex_ = (routeIndex_ + 1) % count;
        }
        if (routeIndex_ != lastIndex || now() - waypointTime > 4) {
            if (routeIndex_ == lastIndex) routeIndex_ = (routeIndex_ + 1) % count;
            lastIndex = routeIndex_;
            waypointTime = now();
        }

        auto aim = routeIndex_;
        double ahead = distance(*player, route_[aim]);
        for (int step = 0; step < 8 && ahead < 7; ++step) {
            const auto next = (aim + 1) % count;
            ahead += distance(route_[aim], route_[next]);
            aim = next;
        }
        steer(*player, route_[aim], true);
        if (now() - previousCheck >= stuckInterval) {
            if (std::hypot(player->x - lastPosition.x, player->y - lastPosition.y) < stuckDistance) {
                ++bounces;
                co_await bounce(bounces, 250);
                if (bounces >= maxBounces) {
                    if (!route_.empty()) routeIndex_ = (routeIndex_ + 3) % route_.size();
                    bounces = 0;
                }
            } else {
                bounces = 0;
            }
            lastPosition = *player;
            previousCheck = now();
        }
        co_await asi::wait(0);
    }
    stopMoving();
}

asi::Task Miner::patrol() {
    bool resync = true;
    bool active = false;
    for (;;) {
        const auto player = charPosition(asi::playerPed());
        if (!player || !canPatrol()) {
            releaseCamera();
            active = false;
            co_await asi::wait(300);
        } else {
            if (!active) {
                resync = true;
                active = true;
            }

            auto ore = readyOre(*player);
            if (ore.empty() && !route_.empty()) {
                target_.clear();
                if (resync) {
                    routeIndex_ = nearestWaypoint(*player);
                    resync = false;
                }
                co_await followRoute(ore);
            }
            if (!ore.empty()) {
                target_ = ore;
                co_await mineTarget(std::move(ore));
                resync = true;
            } else if (route_.empty()) {
                co_await asi::wait(500);
            }
        }
        co_await asi::wait(0);
    }
}

}
