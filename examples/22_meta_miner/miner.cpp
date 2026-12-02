#include "miner.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <numbers>
#include <numeric>
#include <tuple>

namespace metaminer {
namespace {

struct OreType {
    std::string_view texture;
    std::string_view name;
    std::string_view filter;
    std::string_view icon;
    asi::Color color;
    int priority;
};

constexpr std::array oreTypes = {
    OreType{"cs_rockdetail2", "Stone", "mineStone", "🪨 Камень", 0xFFD0D0D0, 1},
    OreType{"ab_flakeywall", "Metal", "mineMetal", "🔩 Металл", 0xFFFFD34D, 2},
    OreType{"metalic128", "Silver", "mineSilver", "🥈 Серебро", 0xFFC8C8C8, 4},
    OreType{"Strip_Gold", "Bronze", "mineBronze", "🥉 Бронза", 0xFFCD7F32, 3},
    OreType{"gold128", "Gold", "mineGold", "🥇 Золото", 0xFFFFD700, 5}
};

struct RouteKey {
    RouteAction action;
    const char* name;
    int key;
    int value;
};

constexpr RouteKey routeKeys[] = {
    {RouteAction::jump, "JUMP", 0x20, 255},
    {RouteAction::forward, "FORWARD", 0x57, -255},
    {RouteAction::backward, "BACKWARD", 0x53, -255},
    {RouteAction::left, "LEFT", 0x41, -255},
    {RouteAction::right, "RIGHT", 0x44, -255},
    {RouteAction::move, "MOVE", 0, 0}
};

constexpr int moveKey = 1;
constexpr int sprintKey = 16;
constexpr int mineKey = 21;
constexpr int jumpKey = 0x20;
constexpr double miningTimeout = 10.0;

double now() {
    return asi::getGameTimer().value_or(0) / 1000.0;
}

bool oreModel(int model) {
    return model == 3930 || model == 854;
}

float distance(const asi::Vec3& first, const asi::Vec3& last) {
    return std::hypot(first.x - last.x, first.y - last.y, first.z - last.z);
}

std::optional<asi::Vec3> pedPosition(asi::Ped ped) {
    const auto position = asi::getCharCoordinates(ped);
    if (!position) return std::nullopt;
    return asi::Vec3{position->positionX, position->positionY, position->positionZ};
}

std::optional<asi::Vec3> objectPosition(asi::Object object) {
    const auto position = asi::getObjectCoordinates(object);
    if (!position || !position->result) return std::nullopt;
    return asi::Vec3{position->positionX, position->positionY, position->positionZ};
}

void key(int button, int state) {
    (void)asi::setGameKeyState(button, state);
}

void message(std::string_view text) {
    (void)asi::sampAddChatMessage(std::format("{{20f0c0}}[MetaMiner] {{ffffff}}{}", text), 0xFFFFFFFF);
}

}

std::filesystem::path resourceDirectory() {
    return asi::moduleDirectory();
}

std::string logTimestamp() {
    const auto current = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &current);
    return std::format("{:04}-{:02}-{:02} {:02}:{:02}:{:02}",
        local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
}

void writeLog(std::string_view file, std::string_view text, bool append) {
    const auto directory = resourceDirectory();
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return;
    std::ofstream out(directory / file, append ? std::ios::app : std::ios::trunc);
    if (out) out << text;
}

Miner::Miner(asi::json::Value& settings) : settings_(settings) {}

void Miner::start(bool startSession) {
    active_ = true;
    if (startSession) startedAt_ = std::time(nullptr);
    miningPosition_.reset();
    mineStarted_ = 0;
    refreshOre(true);
}

void Miner::stop() {
    active_ = false;
    miningPosition_.reset();
    mineStarted_ = 0;
}

void Miner::setAction(std::string action, std::string detail) {
    action_ = std::move(action);
    detail_ = std::move(detail);
    if (settings_["logEnabled"].asBool(true)) {
        writeLog("MetaMiner_debug.txt", std::format("{} [ACTION] {} | {}\n", logTimestamp(), action_, detail_));
    }
}

void Miner::toggleRecording() {
    if (!recording_.active) {
        if (active_) stop();
        recording_ = {};
        recording_.active = true;
        message("запись маршрута начата; повтори /recordroute для остановки");
        setAction("RECORD_START", "route recording enabled");
        return;
    }

    recording_.active = false;
    const auto directory = resourceDirectory();
    const auto path = directory / "recorded_route.lua";
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    std::ofstream out(path);
    if (out) {
        out << "return {\n";
        for (const auto& point : recording_.points) {
            const auto entry = std::ranges::find(routeKeys, point.action, &RouteKey::action);
            out << std::format("    {{x = {:.3f}, y = {:.3f}, z = {:.3f}, action = \"{}\"}},\n",
                point.position.x, point.position.y, point.position.z, entry->name);
        }
        out << "}\n";
        out.close();
    }
    const bool saved = !error && !out.fail();
    const auto name = path.u8string();
    message(std::format("запись остановлена: {} точек; файл: {}", recording_.points.size(),
        saved ? asi::text::toUtf8(name) : "ошибка сохранения"));
    setAction("RECORD_STOP", std::format("points={} saved={}", recording_.points.size(), saved));
}

void Miner::recordingTick() {
    const double current = now();
    if (!recording_.active || current - recording_.lastAt < 0.25) return;
    const auto position = pedPosition(asi::playerPed());
    if (!position || (!recording_.points.empty() && distance(*position, recording_.points.back().position) < 0.75f)) return;

    const auto action = std::ranges::find_if(routeKeys, [](const RouteKey& entry) {
        return entry.key == 0 || asi::isKeyDown(entry.key);
    });
    recording_.points.push_back({*position, action->action});
    recording_.lastAt = current;
}

void Miner::materialChanged(int id, std::string texture) {
    ++scan_.packets;
    scan_.lastId = id;
    scan_.lastTexture = texture;
    const auto type = std::ranges::find(oreTypes, texture, &OreType::texture);
    if (type == oreTypes.end()) {
        scan_.reason = "unknown texture";
        return;
    }

    const int typeIndex = static_cast<int>(type - oreTypes.begin());
    ++scan_.recognized;
    const auto object = asi::sampGetObjectHandleBySampId(id);
    if (!object || !asi::doesObjectExist(*object).value_or(false)) {
        pendingMaterials_.insert_or_assign(id, std::move(texture));
        materials_[id] = typeIndex;
        ++scan_.pending;
        scan_.reason = "object not created yet";
        return;
    }

    const auto model = asi::getObjectModel(*object);
    scan_.lastModel = model ? model->id : -1;
    if (!oreModel(scan_.lastModel)) {
        scan_.reason = std::format("wrong model {}", scan_.lastModel);
        return;
    }

    materials_[id] = typeIndex;
    const auto position = objectPosition(*object);
    if (!position) {
        pendingMaterials_.insert_or_assign(id, std::move(texture));
        scan_.reason = "coordinates unavailable";
        return;
    }

    pendingMaterials_.erase(id);
    ores_.insert_or_assign(id, Ore{*object, *position, scan_.lastModel, typeIndex});
    ++scan_.injected;
    scan_.reason = "injected";
}

void Miner::removeObject(int id) {
    ores_.erase(id);
    materials_.erase(id);
    pendingMaterials_.erase(id);
    retries_.erase(id);
}

void Miner::refreshOre(bool force) {
    const double current = now();
    if (!force && current - lastScan_ < 0.35) return;
    lastScan_ = current;
    const auto player = pedPosition(asi::playerPed());
    if (!player) return;

    scan_.models = 0;
    scan_.mapped = 0;
    scan_.nearest = 9999.0f;
    std::map<int, Ore> currentOres;
    for (const auto object : asi::getAllObjects()) {
        const auto model = asi::getObjectModel(object);
        if (!model || !oreModel(model->id)) continue;
        ++scan_.models;
        const auto id = asi::sampGetObjectSampIdByHandle(object);
        if (!id || !id->valid()) continue;
        ++scan_.mapped;
        const auto position = objectPosition(object);
        if (!position) continue;

        const auto material = materials_.find(id->value);
        const int type = material == materials_.end() ? -1 : material->second;
        scan_.nearest = std::min(scan_.nearest, distance(*player, *position));
        currentOres.insert_or_assign(id->value, Ore{object, *position, model->id, type});
    }

    for (auto item = pendingMaterials_.begin(); item != pendingMaterials_.end();) {
        const auto object = asi::sampGetObjectHandleBySampId(item->first);
        if (!object || !asi::doesObjectExist(*object).value_or(false)) {
            ++item;
            continue;
        }

        const auto model = asi::getObjectModel(*object);
        scan_.lastId = item->first;
        scan_.lastTexture = item->second;
        scan_.lastModel = model ? model->id : -1;
        if (!oreModel(scan_.lastModel)) {
            ++item;
            continue;
        }

        const auto type = std::ranges::find(oreTypes, item->second, &OreType::texture);
        if (type != oreTypes.end()) {
            materials_[item->first] = static_cast<int>(type - oreTypes.begin());
            ++scan_.resolved;
        }
        item = pendingMaterials_.erase(item);
    }

    for (const auto& [id, type] : materials_) {
        if (currentOres.contains(id)) continue;
        const auto object = asi::sampGetObjectHandleBySampId(id);
        if (!object || !asi::doesObjectExist(*object).value_or(false)) continue;
        const auto model = asi::getObjectModel(*object);
        if (!model || !oreModel(model->id)) continue;
        const auto position = objectPosition(*object);
        if (position) currentOres.insert_or_assign(id, Ore{*object, *position, model->id, type});
    }
    ores_ = std::move(currentOres);
}

bool Miner::hasNearbyPlayer(const asi::Vec3& position) const {
    const auto localPed = asi::playerPed();
    const int maxPlayer = asi::sampGetMaxPlayerId(false);
    for (int id = 0; id <= maxPlayer; ++id) {
        if (!asi::sampIsPlayerConnected(id)) continue;
        const auto ped = asi::sampGetCharHandleBySampPlayerId(id);
        if (!ped || *ped == localPed) continue;
        const auto other = pedPosition(*ped);
        if (other && distance(*other, position) <= 5.0f) return true;
    }
    return false;
}

std::optional<std::pair<int, Miner::Ore>> Miner::routeOre(const asi::Vec3& player, const asi::Vec3& waypoint) const {
    std::optional<std::pair<int, Ore>> best;
    auto score = std::make_tuple(0, 0.0f);
    for (const auto& [id, type] : materials_) {
        if (!settings_.find(oreTypes[type].filter)->asBool(true)) continue;
        const auto previous = retries_.find(id);
        if (previous != retries_.end()) {
            const auto& retry = previous->second;
            if ((retry.cycle == routeCycle_ && retry.attempts >= 2) || now() < retry.after) continue;
        }

        const auto object = asi::sampGetObjectHandleBySampId(id);
        if (!object || !asi::doesObjectExist(*object).value_or(false)) continue;
        const auto position = objectPosition(*object);
        if (!position || distance(waypoint, *position) > 15.0f || hasNearbyPlayer(*position)) continue;
        const auto nextScore = std::make_tuple(-oreTypes[type].priority, distance(player, *position));
        if (!best || nextScore < score) {
            best = std::make_pair(id, Ore{*object, *position, 0, type});
            score = nextScore;
        }
    }
    return best;
}

void Miner::recordReward(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });

    auto rewardPos = text.find('+');
    if (rewardPos != std::string::npos) {
        rewardPos = text.find_first_not_of(" \t\r\n\v\f", rewardPos + 1);
        if (rewardPos != std::string::npos && !std::isdigit(static_cast<unsigned char>(text[rewardPos]))) {
            rewardPos = std::string::npos;
        }
    }
    if (rewardPos == std::string::npos) rewardPos = text.find_first_of("0123456789");

    int amount = 1;
    if (rewardPos != std::string::npos) {
        const auto end = text.data() + text.size();
        (void)std::from_chars(text.data() + rewardPos, end, amount);
    }

    constexpr std::string_view names[] = {"stone", "metal", "silver", "bronze", "gold"};
    for (std::size_t index = 0; index < std::size(names); ++index) {
        if (text.find(names[index]) == std::string::npos) continue;
        totals_[index] += amount;
        break;
    }
}

void Miner::turnToward(const asi::Vec3& from, const asi::Vec3& to) {
    const auto heading = asi::getHeadingFromVector2d(to.x - from.x, to.y - from.y);
    if (!heading) return;

    const float difference = std::remainder(*heading - cameraHeading_, 360.0f);
    if (std::abs(difference) > 1.0f) {
        const auto step = std::copysign(std::max(std::abs(difference) * 0.1f, 0.5f), difference);
        cameraHeading_ = std::fmod(cameraHeading_ + step + 360.0f, 360.0f);
    } else {
        cameraHeading_ = *heading;
    }
    (void)asi::setCameraPositionUnfixed(0.0f, (cameraHeading_ - 90.0f) * std::numbers::pi_v<float> / 180.0f);
}

bool Miner::tryRecover(const asi::Vec3& position) {
    const double current = now();
    if (!settings_["antiStuck"].asBool(true) || (miningPosition_ && current - mineStarted_ <= miningTimeout)) {
        stuckSince_ = 0;
        lastPosition_ = position;
        return false;
    }
    if (!lastPosition_ || distance(*lastPosition_, position) >= 0.35f) {
        stuckSince_ = current;
        lastPosition_ = position;
        return false;
    }
    if (stuckSince_ == 0) stuckSince_ = current;

    if (recoveringUntil_ > current) {
        key(moveKey, -255);
        if (settings_["sprint"].asBool()) key(sprintKey, 1);
        if (current + 0.01 >= recoveringUntil_ - 0.20) key(jumpKey, 255);
        return true;
    }
    if (current - stuckSince_ < 3.0 || current - lastRecovery_ < 2.0) return false;

    lastRecovery_ = current;
    stuckSince_ = current;
    recoveringUntil_ = current + 0.65;
    lastPosition_ = position;
    key(moveKey, -255);
    if (settings_["sprint"].asBool()) key(sprintKey, 1);
    key(jumpKey, 255);
    return true;
}

void Miner::addRetry(int id) {
    auto& retry = retries_[id];
    if (retry.cycle != routeCycle_) retry = {routeCycle_};
    ++retry.attempts;
    retry.after = now() + 2.0;
}

void Miner::advanceRoute() {
    ++routePoint_;
    if (routePoint_ < builtInRoute().size()) return;

    routePoint_ = 0;
    ++routeCycle_;
}

asi::Task Miner::followRoute() {
    const auto player = pedPosition(asi::playerPed());
    if (!player || tryRecover(*player)) co_return;

    refreshOre(false);
    auto waypoint = builtInRoute()[routePoint_];
    const auto ore = routeOre(*player, waypoint.position);
    if (ore) {
        const auto [id, object] = *ore;
        if (distance(*player, object.position) <= 1.5f) {
            if (!miningPosition_) {
                miningPosition_ = object.position;
                mineStarted_ = now();
            }
            if (now() - mineStarted_ > miningTimeout) {
                addRetry(id);
                miningPosition_.reset();
                mineStarted_ = 0;
                co_return;
            }

            key(moveKey, 0);
            key(sprintKey, 0);
            key(mineKey, -256);
            co_await asi::wait(200);
            key(mineKey, 0);
            co_await asi::wait(500);

            const auto renewed = asi::sampGetObjectHandleBySampId(id);
            if (renewed && asi::doesObjectExist(*renewed).value_or(false)) addRetry(id);
            else retries_.erase(id);
            miningPosition_.reset();
            mineStarted_ = 0;
            co_return;
        }
        if (miningPosition_ && (distance(*player, *miningPosition_) > 1.5f || now() - mineStarted_ > miningTimeout)) {
            miningPosition_.reset();
        }
        turnToward(*player, object.position);
        key(moveKey, -255);
        if (settings_["sprint"].asBool()) key(sprintKey, 1);
        co_return;
    }

    miningPosition_.reset();
    mineStarted_ = 0;
    if (distance(*player, waypoint.position) <= 5.0f) {
        advanceRoute();
        waypoint = builtInRoute()[routePoint_];
    }
    turnToward(*player, waypoint.position);
    key(moveKey, -255);
    if (settings_["sprint"].asBool()) key(sprintKey, 1);

    const auto action = std::ranges::find(routeKeys, waypoint.action, &RouteKey::action);
    if (action->key) key(action->key, action->value);
}

asi::Task Miner::tick() {
    recordingTick();
    if (active_) {
        if (settings_["routeFallback"].asBool(true)) {
            setAction("ROUTE_FALLBACK", "no reachable dynamic ore");
            co_await followRoute();
        } else {
            miningPosition_.reset();
            mineStarted_ = 0;
            key(moveKey, 0);
            key(sprintKey, 0);
            key(jumpKey, 0);
            setAction("IDLE", "fallback disabled");
        }
    }
}

void Miner::drawEsp() {
    if (!settings_["esp"].asBool(true)) return;
    refreshOre(false);
    const auto player = pedPosition(asi::playerPed());
    if (!player) return;

    if (!espFont_) espFont_ = asi::renderCreateFont("Arial", 9, asi::FontBold | asi::FontBorder).value_or(asi::DxFont());
    if (!espFont_) return;
    const auto origin = asi::convert3DCoordsToScreen(player->x, player->y, player->z);
    const auto radius = static_cast<float>(settings_["renderRadius"].asNumber(100));
    for (const auto& [id, ore] : ores_) {
        const float meters = distance(*player, ore.position);
        if (!asi::doesObjectExist(ore.handle).value_or(false) || meters > radius
            || !asi::isObjectOnScreen(ore.handle).value_or(false)) continue;
        const auto screen = asi::convert3DCoordsToScreen(ore.position.x, ore.position.y, ore.position.z + 0.55f);
        const auto color = ore.type >= 0 ? oreTypes[ore.type].color : 0xFFFFFFFF;
        const auto name = ore.type >= 0 ? oreTypes[ore.type].name : "Ore?";
        (void)asi::renderFontDrawText(espFont_, std::format("{} {:.0f}m", name, meters), screen.x, screen.y, color);
        (void)asi::renderDrawLine(origin.x, origin.y, screen.x, screen.y, 1.0f, color);
    }
}

int Miner::total() const {
    return std::accumulate(totals_.begin(), totals_.end(), 0);
}

int Miner::elapsed() const {
    return startedAt_ ? static_cast<int>(std::difftime(std::time(nullptr), startedAt_)) : 0;
}

double Miner::perMinute() const {
    return startedAt_ ? total() * 60.0 / std::max(elapsed(), 1) : 0.0;
}

int Miner::oreCount() const {
    return static_cast<int>(std::ranges::count_if(ores_, [](const auto& entry) {
        return asi::doesObjectExist(entry.second.handle).value_or(false);
    }));
}

std::string Miner::status() const {
    return std::format("{} | ore={} | target=none | action={}", active_ ? "RUNNING" : "STOPPED", oreCount(), action_);
}

std::string Miner::diagnostics() const {
    return std::format("model3930={} mapped={} nearest={:.1f} scan={:.1f} mat={} ok={} inj={} pending={} last={}/{}/model={}",
        scan_.models, scan_.mapped, scan_.nearest, settings_.find("scanRadius")->asNumber(180),
        scan_.packets, scan_.recognized, scan_.injected, scan_.pending, scan_.lastId, scan_.lastTexture, scan_.lastModel);
}

void Miner::debugReport() {
    if (!debug_) return;

    const auto known = std::ranges::count_if(ores_, [](const auto& item) { return item.second.type >= 0; });
    const auto unknown = static_cast<int>(ores_.size()) - known;
    message(std::format("objects={} typed={} unknown={} target=none reason=fallback route | {}",
        ores_.size(), known, unknown, diagnostics()));
}

std::string Miner::oreReport() {
    refreshOre(true);
    const auto player = pedPosition(asi::playerPed());
    const Ore* best = nullptr;
    auto score = std::make_tuple(0, 0.0f);
    int count = 0;
    for (const auto& [id, ore] : ores_) {
        if (ore.type < 0 ? ore.model != 3930 : !settings_[oreTypes[ore.type].filter].asBool(true)) continue;
        const int priority = ore.type < 0 ? 0 : oreTypes[ore.type].priority;
        const float meters = player ? distance(*player, ore.position) : 0.0f;
        const auto nextScore = std::make_tuple(-priority, meters);
        if (!best || nextScore < score) {
            best = &ore;
            score = nextScore;
        }
        ++count;
    }
    if (!best) return "🔎 Выбранная руда сейчас не обнаружена.";

    const auto label = best->type >= 0 ? oreTypes[best->type].icon : "❔ Неизвестная руда";
    return std::format("⛏ Руды рядом: {}\nЛучшая: {}, {:.1f} м, Z {:.1f}",
        count, label, std::get<1>(score), best->position.z);
}

void Miner::updateCollision(bool enabled) {
    const auto self = asi::playerPed();
    for (const auto ped : asi::getAllChars()) {
        if (ped != self && asi::doesCharExist(ped).value_or(false)) (void)asi::setCharCollision(ped, enabled);
    }
    for (const auto car : asi::getAllVehicles()) {
        if (asi::doesVehicleExist(car).value_or(false)) (void)asi::setCarCollision(car, enabled);
    }
    for (const auto object : asi::getAllObjects()) {
        if (asi::doesObjectExist(object).value_or(false)) (void)asi::setObjectCollision(object, enabled);
    }
}

}
