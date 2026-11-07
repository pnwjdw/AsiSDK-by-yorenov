#include <asi/sdk.hpp>

#include <charconv>
#include <deque>
#include <string>
#include <string_view>

namespace {

struct SpawnedCar {
    asi::OwnedVehicle vehicle;
    asi::OwnedMarker marker;
};

constexpr std::size_t kMaxCars = 3;
std::deque<SpawnedCar> g_cars;
asi::Model g_nextModel = 411;

asi::Task loadModel(asi::Model model) {
    auto requested = asi::requestModel(model);
    if (!requested) throw asi::Exception(requested.error());
    for (int attempt = 0; attempt < 200; ++attempt) {
        if (asi::hasModelLoaded(model).value_or(false)) co_return;
        (void)asi::loadAllModelsNow().ok();
        co_await asi::wait(0);
    }
    throw asi::Exception(asi::makeError(asi::Errc::not_ready, "модель " + std::to_string(model.id) + " не загрузилась"));
}

asi::Task spawnCar(asi::Model model) {
    auto available = asi::isModelAvailable(model);
    if (!available.value_or(false)) {
        asi::print("модель {} недоступна", model.id);
        co_return;
    }
    co_await loadModel(model);
    asi::Ped player = asi::playerPed();
    auto place = asi::must(asi::getOffsetFromCharInWorldCoords(player, 0.0f, 5.0f, 0.5f));
    float heading = asi::getCharHeading(player).value_or(0.0f);
    auto car = asi::own(asi::createCar(model, place.X, place.Y, place.Z));
    (void)asi::markModelAsNoLongerNeeded(model).ok();
    if (!car) {
        asi::log::warn("машина не создана: " + car.error().message);
        co_return;
    }
    (void)asi::setCarHeading(*car, heading + 90.0f).ok();
    auto marker = asi::own(asi::addBlipForCar(*car));
    SpawnedCar spawned{std::move(*car), marker ? std::move(*marker) : asi::OwnedMarker()};
    g_cars.push_back(std::move(spawned));
    while (g_cars.size() > kMaxCars) g_cars.pop_front();
    asi::print("создана машина модели {} (хендл {}), всего {}", model.id, g_cars.back().vehicle.get().raw(), g_cars.size());
    if (asi::isSampAvailable()) {
        auto id = asi::sampGetPlayerIdByCharHandle(player);
        if (id) asi::print("SA-MP ID игрока: {} (это не хендл педа {})", id->value, player.raw());
    }
}

std::string_view trim(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    return text;
}

void reportCars() {
    for (const auto& car : g_cars) {
        asi::Vehicle handle = car.vehicle.get();
        if (!handle.isCurrentSession()) {
            asi::print("хендл {} относится к прошлой сессии", handle.raw());
            continue;
        }
        auto health = asi::getCarHealth(handle);
        if (health) asi::print("машина {}: здоровье {}", handle.raw(), *health);
        else asi::print("машина {}: {}", handle.raw(), health.error().message);
    }
}

}

ASI_PLUGIN("Entities", "1.0") {
    asi::script_description(u8"Создание машин с RAII-владением, метки, модели и хендлы");

    asi::onStartNewGame([](int) { g_cars.clear(); });
    asi::onLoadGame([](const asi::json::Value&) { g_cars.clear(); });
    asi::onExitScript([](bool quitGame) {
        if (quitGame) {
            for (auto& car : g_cars) {
                (void)car.vehicle.release();
                (void)car.marker.release();
            }
        }
        g_cars.clear();
    });

    if (asi::isSampLoaded()) {
        asi::lua_thread::create([]() -> asi::Task {
            co_await asi::sampReady();
            auto command = asi::sampRegisterChatCommand("veh", [](std::string_view arguments) {
                std::string_view text = trim(arguments);
                int model = 0;
                auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), model);
                if (text.empty() || error != std::errc() || end != text.data() + text.size() || model < 400 || model > 611) {
                    (void)asi::sampAddChatMessage("использование: /veh 400..611", 0xFFFF6347).ok();
                    return;
                }
                asi::lua_thread::create(spawnCar, asi::Model(model));
            });
            if (!command) asi::log::warn(command.error().message);
        });
    }

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        asi::print("F10 — создать машину, Shift+F10 — удалить все, Ctrl+F10 — состояние");
        while (true) {
            co_await asi::wait(0);
            if (!asi::wasKeyPressed(asi::Key::F10) || asi::sampIsChatInputActive() || asi::isSampfuncsConsoleActive()) continue;
            if (asi::isKeyDown(asi::Key::Shift)) {
                asi::print("удаляю {} машин", g_cars.size());
                g_cars.clear();
            } else if (asi::isKeyDown(asi::Key::Control)) {
                reportCars();
            } else {
                asi::lua_thread::create(spawnCar, g_nextModel);
                g_nextModel = g_nextModel.id >= 415 ? asi::Model(411) : asi::Model(g_nextModel.id + 1);
            }
        }
    });
}
