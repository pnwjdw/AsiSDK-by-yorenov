#include "miner.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <numeric>

#include <windows.h>

namespace longminer {
namespace {

constexpr std::array oreTextures{"cs_rockdetail2", "ab_flakeywall", "metalic128", "Strip_Gold", "gold128"};
constexpr std::array oreWords{"stone", "metal", "silver", "bronze", "gold"};
constexpr std::array priority{1, 2, 4, 3, 5};
constexpr int destroyObjectRpc = 47, showGameTextRpc = 73, setMaterialRpc = 84;
constexpr float pi = std::numbers::pi_v<float>;

std::size_t index(Ore ore) { return static_cast<std::size_t>(ore); }

float distance(asi::Vec3 a, asi::Vec3 b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

std::optional<asi::Vec3> position(asi::Ped ped) {
    const auto p = asi::getCharCoordinates(ped);
    if (!p) return std::nullopt;
    return asi::Vec3{p->positionX, p->positionY, p->positionZ};
}

std::optional<asi::Vec3> position(asi::Object object) {
    const auto p = asi::getObjectCoordinates(object);
    if (!p || !p->result) return std::nullopt;
    return asi::Vec3{p->positionX, p->positionY, p->positionZ};
}

bool oreModel(asi::Object object) {
    const auto model = asi::getObjectModel(object);
    return model && (model->id == 3930 || model->id == 854);
}

void chat(std::string_view text) {
    (void)asi::sampAddChatMessage("{20f0c0}[LongMiner]: {ffffff}" + std::string(text), 0xFFFFFFFF).ok();
}

void key(int code, int value) { (void)asi::setGameKeyState(code, value).ok(); }

std::optional<asi::Vec2> screen(asi::Vec3 p) {
    const auto result = asi::convert3DCoordsToScreen(p.x, p.y, p.z);
    if (!std::isfinite(result.x) || !std::isfinite(result.y)) return std::nullopt;
    return result;
}

void tracer(asi::Vec2 from, asi::Vec2 to, float width, asi::Color color) {
    (void)asi::renderDrawLine(from.x, from.y, to.x, to.y, width, color).ok();
}

void drawCircle(asi::Vec3 point) {
    constexpr float radius = 1.5f;
    std::optional<asi::Vec2> previous;
    point.z -= 0.1f;
    for (int step = 0; step <= 360; ++step) {
        const auto angle = step * pi / 180;
        const asi::Vec3 current{point.x + radius * std::cos(angle), point.y + radius * std::sin(angle), point.z};
        const auto projected = screen(current);
        if (previous && projected && asi::isPointOnScreen(current.x, current.y, current.z, 1).value_or(false)) {
            tracer(*projected, *previous, 3, 0xFF00FF00);
        }
        previous = projected;
    }
}

}

double clockSeconds() { return std::clock() / static_cast<double>(CLOCKS_PER_SEC); }

void Miner::observe() {
    asi::net::onReceiveRpc(setMaterialRpc, [this](asi::net::NetMessage& message) {
        receivedMaterial(message.payload());
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(destroyObjectRpc, [this](asi::net::NetMessage& message) {
        removedObject(message.payload());
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(showGameTextRpc, [this](asi::net::NetMessage& message) {
        gameText(message.payload());
        return asi::HookDecision::pass;
    });
}

void Miner::start() {
    telegram_.load();
    espFont_ = asi::renderCreateFont("Arial", 9, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
    const auto menu = asi::sampRegisterChatCommand("amine", [this](std::string_view) { setMenu(!menu_); });
    const auto stats = asi::sampRegisterChatCommand("astats", [this](std::string_view) {
        tab_ = 2;
        setMenu(true);
    });
    if (!menu) asi::log::error(menu.error().message);
    if (!stats) asi::log::error(stats.error().message);
    asi::onWindowMessage([this](asi::WindowMessage& event) {
        if (event.message == WM_KILLFOCUS || (event.message == WM_ACTIVATEAPP && event.wparam == 0) ||
            (event.message == WM_SIZE && event.wparam == SIZE_MINIMIZED)) {
            if (capture_ && asi::gui::setInputCapture(false, false)) capture_ = false;
        }
    });
    asi::gui::onInitialize([this] { initializeMenu(); });
    asi::gui::onFrame([this] { drawMenu(); });
    asi::onD3DPresent([this] { draw(); });
    asi::onExitScript([this](bool) { close(); });
    asi::lua_thread::create([this] { return work(); });
    asi::lua_thread::create([this] {
        return telegram_.poll([this](std::string_view command) { telegramCommand(command); });
    });
    chat(std::format("Скрипт загружен! Маршрут Eclipse: {} точек", route().size()));
}

void Miner::close() {
    if (noCollision_) {
        noCollision_ = false;
        updateCollisions();
    }
    if (capture_) setMenu(false);
    asi::renderReleaseFont(espFont_);
}

void Miner::setMenu(bool open) {
    menu_ = open;
    const bool capture = menu_ && asi::isGameWindowForeground();
    if (capture_ != capture && asi::gui::setInputCapture(capture, false)) capture_ = capture;
}

void Miner::updateCollisions() const {
    for (const auto ped : asi::getAllChars()) {
        if (ped != asi::playerPed() && asi::doesCharExist(ped).value_or(false)) {
            (void)asi::setCharCollision(ped, !noCollision_).ok();
        }
    }
    for (const auto vehicle : asi::getAllVehicles()) {
        if (asi::doesVehicleExist(vehicle).value_or(false)) (void)asi::setCarCollision(vehicle, !noCollision_).ok();
    }
    for (const auto object : asi::getAllObjects()) {
        if (asi::doesObjectExist(object).value_or(false)) (void)asi::setObjectCollision(object, !noCollision_).ok();
    }
}

void Miner::receivedMaterial(asi::net::BitStreamView payload) {
    const auto id = payload.readUInt16();
    if (!id || payload.readUInt8().value_or(0) != 1 || !payload.ignoreBits(24)) return;
    const auto librarySize = payload.readUInt8();
    if (!librarySize || !payload.ignoreBits(*librarySize * 8)) return;
    const auto textureSize = payload.readUInt8();
    if (!textureSize) return;
    const auto texture = payload.readBytesAsString(*textureSize);
    if (!texture) return;
    const auto name = std::find(oreTextures.begin(), oreTextures.end(), *texture);
    if (name == oreTextures.end()) return;
    const auto type = static_cast<Ore>(name - oreTextures.begin());
    const auto object = asi::sampGetObjectHandleBySampId(*id);
    if (object && asi::doesObjectExist(*object).value_or(false) && oreModel(*object)) {
        ores_[*id] = type;
        pendingMaterials_.erase(*id);
    } else {
        pendingMaterials_[*id] = type;
    }
}

void Miner::removedObject(asi::net::BitStreamView payload) {
    const auto id = payload.readUInt16();
    if (!id) return;
    const auto handle = asi::sampGetObjectHandleBySampId(*id);
    if (handle) handleTypes_.erase(handle->raw());
    ores_.erase(*id);
    retries_.erase(*id);
}

void Miner::gameText(asi::net::BitStreamView payload) {
    if (!payload.ignoreBits(64)) return;
    const auto size = payload.readUInt32();
    if (!size || *size > payload.unreadBits() / 8) return;
    const auto message = payload.readText(*size);
    if (!message) return;
    const auto text = asi::text::lower(*message);
    auto digits = text.npos;
    for (auto plus = text.find('+'); plus != text.npos; plus = text.find('+', plus + 1)) {
        const auto start = text.find_first_not_of(" \t\r\n\v\f", plus + 1);
        if (start != text.npos && text[start] >= '0' && text[start] <= '9') {
            digits = start;
            break;
        }
    }
    if (digits == text.npos) digits = text.find_first_of("0123456789");
    long long amount = 1;
    if (digits != text.npos) {
        const auto result = std::from_chars(text.data() + digits, text.data() + text.size(), amount);
        if (result.ec != std::errc{}) amount = 1;
    }
    for (std::size_t i = 0; i < oreWords.size(); ++i) {
        if (text.find(oreWords[i]) != text.npos) {
            constexpr auto maximum = std::numeric_limits<long long>::max() / 5;
            counts_[i] += std::min(amount, maximum - counts_[i]);
            break;
        }
    }
}

void Miner::refreshOres() {
    const auto now = clockSeconds();
    if (now - lastScan_ < 0.5) return;
    lastScan_ = now;
    for (const auto& [id, type] : ores_) {
        const auto object = asi::sampGetObjectHandleBySampId(id);
        if (object && asi::doesObjectExist(*object).value_or(false) && oreModel(*object)) {
            handleTypes_[object->raw()] = type;
        }
    }
    for (auto it = pendingMaterials_.begin(); it != pendingMaterials_.end();) {
        const auto object = asi::sampGetObjectHandleBySampId(it->first);
        if (object && asi::doesObjectExist(*object).value_or(false) && oreModel(*object)) {
            ores_[it->first] = it->second;
            handleTypes_[object->raw()] = it->second;
            it = pendingMaterials_.erase(it);
        } else {
            ++it;
        }
    }
}

Ore Miner::oreType(asi::Object object) {
    const auto cached = handleTypes_.find(object.raw());
    if (cached != handleTypes_.end()) return cached->second;
    for (const auto& [id, type] : ores_) {
        const auto handle = asi::sampGetObjectHandleBySampId(id);
        if (handle && *handle == object) {
            handleTypes_[object.raw()] = type;
            return type;
        }
    }
    return Ore::unknown;
}

void Miner::draw() {
    const auto player = position(asi::playerPed());
    if (!player) return;
    const auto here = screen(*player);
    if (marker_) {
        drawCircle(*marker_);
        const auto target = screen(*marker_);
        if (esp_ && here && target) tracer(*here, *target, 1, 0xFF00FF00);
    }
    if (!esp_) return;
    for (const auto object : asi::getAllObjects()) {
        if (!asi::doesObjectExist(object).value_or(false) || !oreModel(object) ||
            !asi::isObjectOnScreen(object).value_or(false)) continue;
        const auto p = position(object);
        if (!p) continue;
        const auto metres = distance(*player, *p);
        if (metres > renderRadius_) continue;
        const auto target = screen({p->x, p->y, p->z + 0.55f});
        if (!target) continue;
        const auto ore = index(oreType(object));
        (void)asi::renderFontDrawText(espFont_, std::format("{} {:.0f}m", oreNames[ore], metres),
            target->x, target->y, oreColors[ore]).ok();
        if (here) tracer(*here, *target, 1, oreColors[ore]);
    }
}

std::optional<Miner::Deposit> Miner::nearestDeposit(asi::Vec3 waypoint, asi::Vec3 player) const {
    std::vector<asi::Vec3> players;
    const int maximum = asi::sampGetMaxPlayerId(false);
    for (int id = 0; id <= maximum; ++id) {
        if (!asi::sampIsPlayerConnected(id)) continue;
        const auto ped = asi::sampGetCharHandleBySampPlayerId(id);
        if (!ped || *ped == asi::playerPed()) continue;
        if (const auto p = position(*ped)) players.push_back(*p);
    }
    const auto now = clockSeconds();
    std::optional<Deposit> best;
    for (const auto& [id, type] : ores_) {
        if (!selected_[index(type)]) continue;
        const auto retry = retries_.find(id);
        if (retry != retries_.end() && (retry->second.attempts >= 2 || now < retry->second.after)) continue;
        const auto object = asi::sampGetObjectHandleBySampId(id);
        if (!object || !asi::doesObjectExist(*object).value_or(false)) continue;
        const auto p = position(*object);
        if (!p || distance(waypoint, *p) > 15 ||
            std::any_of(players.begin(), players.end(), [&](asi::Vec3 other) { return distance(*p, other) <= 5; })) continue;
        const auto metres = distance(*p, player);
        if (!best || priority[index(type)] > priority[index(best->type)] ||
            (priority[index(type)] == priority[index(best->type)] && metres < best->distance)) {
            best = Deposit{id, type, *p, metres};
        }
    }
    return best;
}

bool Miner::recoverIfStuck(asi::Vec3 position) {
    const auto now = clockSeconds();
    if (!antiStuck_ || (currentMiningTarget_ && now - lastMine_ <= 10)) {
        stoppedAt_ = 0;
        lastPosition_ = position;
        return false;
    }
    if (!lastPosition_ || distance(*lastPosition_, position) >= 0.35f) {
        lastPosition_ = position;
        stoppedAt_ = now;
        return false;
    }
    if (stoppedAt_ == 0) stoppedAt_ = now;
    if (recoverUntil_ > now) {
        move(now + 0.01 >= recoverUntil_ - 0.20 ? Key::jump : Key::none);
        return true;
    }
    if (now - stoppedAt_ < 3 || now - lastRecovery_ < 2) return false;
    lastRecovery_ = stoppedAt_ = now;
    recoverUntil_ = now + 0.65;
    lastPosition_ = position;
    move(Key::jump);
    return true;
}

void Miner::face(asi::Vec3 from, asi::Vec3 to) {
    const auto heading = asi::getHeadingFromVector2d(to.x - from.x, to.y - from.y);
    if (!heading) return;
    const auto difference = std::remainder(*heading - cameraHeading_, 360.0f);
    if (std::abs(difference) > 1) {
        const auto step = std::copysign(std::max(std::abs(difference) * 0.1f, 0.5f), difference);
        cameraHeading_ = std::fmod(cameraHeading_ + step + 360, 360.0f);
    } else {
        cameraHeading_ = *heading;
    }
    (void)asi::setCameraPositionUnfixed(0, (cameraHeading_ - 90) * pi / 180).ok();
}

void Miner::move(Key special) const {
    key(1, -255);
    if (sprint_) key(16, 1);
    if (special != Key::none) key(static_cast<int>(special), special == Key::jump ? 255 : -255);
}

void Miner::attempt(int id) {
    auto& retry = retries_[id];
    ++retry.attempts;
    retry.after = clockSeconds() + 2;
}

asi::Task Miner::followRoute() {
    const auto player = position(asi::playerPed());
    if (!player || recoverIfStuck(*player)) co_return;
    const auto points = route();
    const auto& waypoint = points[waypoint_];
    const auto ore = nearestDeposit(waypoint.position, *player);
    if (ore) {
        marker_ = ore->position;
        const auto now = clockSeconds();
        if (ore->distance <= 1.5f) {
            if (!currentMiningTarget_) {
                currentMiningTarget_ = ore->position;
                lastMine_ = now;
            }
            if (now - lastMine_ > 10) {
                attempt(ore->id);
            } else {
                key(1, 0);
                key(16, 0);
                key(21, -256);
                co_await asi::wait(200);
                key(21, 0);
                co_await asi::wait(500);
                const auto object = asi::sampGetObjectHandleBySampId(ore->id);
                if (object && asi::doesObjectExist(*object).value_or(false)) attempt(ore->id);
                else retries_.erase(ore->id);
            }
            currentMiningTarget_.reset();
            lastMine_ = 0;
        } else {
            if (currentMiningTarget_ && distance(*player, *currentMiningTarget_) <= 1.5f && now - lastMine_ <= 10) {
                face(*player, *currentMiningTarget_);
            } else {
                currentMiningTarget_.reset();
                face(*player, ore->position);
            }
            move();
        }
        co_return;
    }
    currentMiningTarget_.reset();
    lastMine_ = 0;
    if (distance(*player, waypoint.position) <= 5) waypoint_ = (waypoint_ + 1) % points.size();
    face(*player, points[waypoint_].position);
    move(waypoint.key);
}

long long Miner::total() const { return std::accumulate(counts_.begin(), counts_.end(), 0LL); }

asi::Task Miner::work() {
    while (true) {
        co_await asi::wait(0);
        setMenu(menu_);
        updateCollisions();
        if (esp_) refreshOres();
        if (running_ && !sessionRunning_) sessionStart_ = std::time(nullptr);
        sessionRunning_ = running_;
        marker_.reset();
        if (running_) {
            if (total() >= goal_) {
                running_ = false;
                constexpr std::string_view text = "Бот добыл заданное количество ресурсов";
                chat(std::string(text) + "!");
                telegram_.notify(text);
            } else {
                co_await followRoute();
            }
        } else {
            stoppedAt_ = recoverUntil_ = lastMine_ = 0;
            lastPosition_.reset();
            currentMiningTarget_.reset();
        }
        if (asi::testCheat("amiii")) running_ = !running_;
    }
}

void Miner::telegramCommand(std::string_view command) {
    if (command.starts_with("/start")) {
        telegram_.notify("Привет! Это бот для шахты. Доступные команды ниже.\nDeveloped by fokich & Frolovski");
    } else if (command.starts_with("Mode")) {
        running_ = !running_;
        telegram_.notify(running_ ? "Режим включён" : "Режим отключён");
    } else if (command.starts_with("Stats")) {
        telegram_.notify(std::format("Добыча:\nКамень: {}\nМеталл: {}\nСеребро: {}\nБронза: {}\nЗолото: {}\nОсталось: {}",
            counts_[0], counts_[1], counts_[2], counts_[3], counts_[4], goal_ - total()));
    } else {
        telegram_.notify("Неизвестная команда!");
    }
}

}
