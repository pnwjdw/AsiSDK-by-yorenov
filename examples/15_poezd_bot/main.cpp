#include <asi/sdk.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <random>

namespace {

constexpr std::uintptr_t markerPoolAddress = 0xC7F168;
constexpr std::uintptr_t markerEntrySize = 56;
constexpr std::uintptr_t markerCount = 32;
constexpr asi::Vec2 routeDispatcher{-2102.4123535156f, 512.28790283203f};
constexpr float stationRadius = 26.0f;
constexpr float walkingRadius = 0.8f;
constexpr float travelSpeed = 35.0f;
constexpr int walkControl = 1;
constexpr int routeControl = 21;

std::optional<asi::Vec3> playerPosition() {
    const auto location = asi::getCharCoordinates(asi::playerPed());
    if (!location) return std::nullopt;
    return asi::Vec3{location->positionX, location->positionY, location->positionZ};
}

asi::Vec3 routeMarker() {
    asi::Vec3 marker{};
    for (std::uintptr_t index = 0; index < markerCount; ++index) {
        const auto position = asi::memory::get<asi::Vec3>(markerPoolAddress + index * markerEntrySize);
        if (position && (position->x != 0.0f || position->y != 0.0f || position->z != 0.0f)) marker = *position;
    }
    return marker;
}

bool inVehicle() {
    const auto result = asi::isCharInAnyCar(asi::playerPed());
    return result && *result;
}

void setTrainSpeed(float speed) {
    const auto train = asi::storeCarCharIsInNoSave(asi::playerPed());
    if (train && *train) (void)asi::setTrainSpeed(*train, speed);
}

void faceDispatcher(const asi::Vec3& position, float verticalAngle) {
    const auto heading = asi::getHeadingFromVector2d(routeDispatcher.x - position.x, routeDispatcher.y - position.y);
    if (heading) {
        constexpr float radiansPerDegree = std::numbers::pi_v<float> / 180.0f;
        (void)asi::setCameraPositionUnfixed(verticalAngle, (*heading - 90.0f) * radiansPerDegree);
    }
}

class PoezdBot {
public:
    asi::Task run() {
        co_await asi::sampReady();
        const auto command = asi::sampRegisterChatCommand("trainb", [this](std::string_view) { toggle(); });
        if (!command) {
            asi::log::error(command.error().message);
            co_return;
        }
        asi::onExitScript([this](bool) {
            if (requestPressed_) (void)asi::setGameKeyState(routeControl, 0);
        });

        for (;;) {
            co_await asi::wait(0);
            if (!enabled_) continue;
            if (inVehicle()) {
                co_await drive();
            } else {
                accelerating_ = false;
                co_await walkToDispatcher();
                co_await acceptRoute();
            }
        }
    }

private:
    void toggle() {
        enabled_ = !enabled_;
        (void)asi::printStringNow(enabled_ ? "~p~POEZD BOT: ~G~ON" : "~p~POEZD BOT: ~r~OFF", 2000);
        if (enabled_) (void)asi::sampAddChatMessage("{3b5998}[PoezdBot]{FFFFFF} - Avtor: cfg_movment", 0xFFFFFFFF);
    }

    asi::Task drive() {
        const auto position = playerPosition();
        if (!position) co_return;
        const auto marker = routeMarker();
        if (std::hypot(position->x - marker.x, position->y - marker.y, position->z - marker.z) > stationRadius) {
            if (accelerating_) setTrainSpeed(travelSpeed);
            else co_await accelerate();
        } else {
            co_await brake();
            co_await asi::wait(3000);
        }
    }

    asi::Task accelerate() {
        accelerating_ = true;
        for (int step = 1; step <= 60; ++step) {
            setTrainSpeed(step * 0.5f);
            co_await asi::wait(130);
        }
        setTrainSpeed(travelSpeed);
    }

    asi::Task brake() {
        static constexpr std::array schedule{
            30.0f, 25.5f, 25.0f, 25.5f, 23.5f, 20.5f, 20.0f, 15.0f, 10.0f, 5.0f
        };
        accelerating_ = false;
        for (const float speed : schedule) {
            setTrainSpeed(speed);
            co_await asi::wait(100);
        }
        setTrainSpeed(0.0f);
    }

    asi::Task walkToDispatcher() {
        if (!enabled_) co_return;
        auto position = playerPosition();
        if (!position) co_return;
        const float verticalAngle = std::uniform_int_distribution<int>(-50, 50)(random_) / 100.0f;
        faceDispatcher(*position, verticalAngle);
        while (enabled_ && std::hypot(routeDispatcher.x - position->x, routeDispatcher.y - position->y) > walkingRadius) {
            (void)asi::setGameKeyState(walkControl, -255);
            co_await asi::wait(1);
            position = playerPosition();
            if (!position) co_return;
            faceDispatcher(*position, verticalAngle);
        }
    }

    asi::Task acceptRoute() {
        while (!inVehicle() && enabled_) {
            requestPressed_ = true;
            (void)asi::setGameKeyState(routeControl, 255);
            co_await asi::wait(0);
            (void)asi::setGameKeyState(routeControl, 0);
            requestPressed_ = false;
            co_await asi::wait(100);
            (void)asi::sampSendDialogResponse(asi::sampGetCurrentDialogId(), 1, 0, "");
            co_await asi::wait(500);
        }
    }

    std::mt19937 random_{std::random_device{}()};
    bool enabled_ = false;
    bool accelerating_ = false;
    bool requestPressed_ = false;
};

PoezdBot bot;

}

ASI_PLUGIN("PoezdBot", "1.0") {
    asi::script_author("cfg_movment");
    asi::script_description("Управление поездом по отметкам маршрута в Arizona RP");
    asi::script_url("https://www.blast.hk/threads/245061/");
    asi::lua_thread::create([] { return bot.run(); });
}
