#include "bot.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <limits>
#include <numbers>
#include <sstream>

#include <windows.h>

namespace farm {
namespace {

constexpr std::string_view chatPrefix = "{cc66ff}[FarmBot v0.3]: {ffffff}";
constexpr int kShowDialog = 61;
constexpr int kSetPlayerPos = 12;
constexpr int kGamemodeRestart = 40;
constexpr int kConnectionRejected = 130;
constexpr int kConnectionClosed = 32;
constexpr int kConnectionLost = 33;
constexpr int kCefPacket = 220;

enum class Gait { turn, run, sprint };

bool inRange(Vec3 current, Vec3 point) {
    return distance(xy(current), xy(point)) <= 1 && distance(current, point) <= 2;
}

}

void Admins::apply(std::string_view text) {
    const auto n = std::min(text.size(), buffer.size() - 1);
    std::copy_n(text.begin(), n, buffer.begin());
    buffer[n] = '\0';
    text = std::string_view(buffer.data(), n);
    if (text.starts_with("\xef\xbb\xbf")) text.remove_prefix(3);
    names.clear();
    constexpr std::string_view delimiters = " \t\r\n\v\f,;";
    for (auto begin = text.find_first_not_of(delimiters); begin != text.npos;) {
        const auto end = text.find_first_of(delimiters, begin);
        const auto nick = text.substr(begin, end - begin);
        if (nick.size() >= 3 && nick.size() <= 24 &&
            std::all_of(nick.begin(), nick.end(), [](unsigned char ch) {
                return (ch < 128 && std::isalnum(ch)) ||
                    std::string_view("_.[]()$@=").find(ch) != std::string_view::npos;
            }) &&
            std::any_of(nick.begin(), nick.end(), [](unsigned char ch) { return ch < 128 && std::isalpha(ch); })) {
            names.insert(asi::text::lower(nick));
        }
        begin = end == text.npos ? text.npos : text.find_first_not_of(delimiters, end);
    }
}

void Admins::start() {
    apply(defaultAdmins);
    if (!load()) message = "Встроенный список: " + std::to_string(names.size()) + " | " + message;
}

bool Admins::load() {
    std::ifstream input(dataPath("FarmBot_admins.txt"), std::ios::binary);
    if (!input) {
        message = "Файл не найден";
        return false;
    }
    std::string text(buffer.size(), '\0');
    input.read(text.data(), text.size());
    text.resize(static_cast<std::size_t>(input.gcount()));
    if (text.size() >= buffer.size()) {
        message = "Файл слишком большой (макс. 65535 байт)";
        return false;
    }
    if (text.find('\0') != text.npos) {
        message = "Нужен обычный текстовый файл";
        return false;
    }
    apply(text);
    message = "Список загружен";
    return true;
}

void Admins::save() {
    const auto path = dataPath("FarmBot_admins.txt");
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream output(path, std::ios::binary);
    if (!output) {
        message = "Не удалось открыть файл для записи";
        return;
    }
    const std::string text(buffer.data());
    output.write(text.data(), text.size());
    output.close();
    if (!output) {
        message = "Ошибка записи списка";
        return;
    }
    apply(text);
    message = "Список сохранён";
}

void Admins::restore() {
    apply(defaultAdmins);
    message = "Исходный список восстановлен. Нажмите Сохранить список для записи в TXT.";
}

void FarmBot::start() {
    settings_.load();
    admins_.start();
    inventory_.load();
    font_ = asi::renderCreateFont("Century Gothic", 12, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
    statTick_ = saveTick_ = scanTick_ = clock();
    (void)asi::sampAddChatMessage(std::string(chatPrefix) + "Скрипт загружен!", 0xffffffff).ok();
    asi::print("[FarmBot ALT READ] build=click-alt-164-48-52ms; guarded-ui");
    const auto command = asi::sampRegisterChatCommand("farm", [this](std::string_view) { toggleMenu(); });
    if (!command) asi::log::error(command.error().message);
    const auto farmitem = asi::sampRegisterChatCommand("farmitem",
        [this](std::string_view args) { inventory_.command(args); });
    if (!farmitem) asi::log::error(farmitem.error().message);
    asi::onWindowMessage([this](asi::WindowMessage& event) {
        if (event.message == WM_KILLFOCUS || (event.message == WM_ACTIVATEAPP && event.wparam == 0) ||
            (event.message == WM_SIZE && event.wparam == SIZE_MINIMIZED)) {
            if (capture_ && asi::gui::setInputCapture(false, false)) capture_ = false;
            stop();
        }
    });
    asi::onExitScript([this](bool) {
        terminating_ = true;
        stop();
        menu_ = false;
        updateCursor();
        inventory_.reset(clock());
        asi::renderReleaseFont(font_);
    });
    asi::onGameTick([this] { tick(); });
    asi::onD3DPresent([this] { drawMarker(); });
    asi::gui::onInitialize([this] { initializeMenu(); });
    asi::gui::onFrame([this] { draw(); });
    asi::lua_thread::create([this] { return work(); });
}

void FarmBot::observeNetwork() {
    asi::net::onReceiveRpc([this](asi::net::NetMessage& msg) {
        switch (msg.id()) {
        case kShowDialog:
            if (running_) settings_.stopWithDialog ? stop() : releaseKeys();
            break;
        case kSetPlayerPos:
            if (running_) settings_.stopOnTeleport ? stop() : releaseKeys();
            break;
        case kGamemodeRestart:
        case kConnectionRejected:
            reset();
            break;
        }
        return asi::HookDecision::pass;
    });
    asi::net::onReceivePacket([this](asi::net::NetMessage& msg) {
        if (msg.id() == kCefPacket) {
            try {
                inventory_.packet(msg.payload(), clock(), epoch_, running_);
            } catch (const std::exception& error) {
                asi::print("[FarmBot inventory] {}", error.what());
            }
        }
        if (msg.id() == kConnectionClosed || msg.id() == kConnectionLost) reset();
        return asi::HookDecision::pass;
    });
}

bool FarmBot::connected() const {
    return asi::isSampAvailable() && asi::sampGetGamestate() == asi::samp::GameState::connected &&
        asi::sampIsLocalPlayerSpawned();
}

bool FarmBot::chatOrPause() const {
    return asi::sampIsChatInputActive() || asi::sampIsDialogActive() || asi::isPauseMenuActive();
}

bool FarmBot::controls(unsigned epoch) {
    if (epoch != epoch_ || !running_) return false;
    if (terminating_ || !asi::isGameWindowForeground() || !connected()) {
        stop();
        return false;
    }
    if (chatOrPause()) {
        releaseKeys();
        return false;
    }
    const auto ped = asi::playerPed();
    if (!asi::doesCharExist(ped).value_or(false) || asi::isCharDead(ped).value_or(true) ||
        asi::isCharInAnyCar(ped).value_or(true)) {
        stop();
        return false;
    }
    return true;
}

bool FarmBot::changeKey(asi::Key key, bool pressed, bool& state) {
    if (pressed == state) return true;
    const auto input = asi::setVirtualKeyDown(static_cast<int>(key), pressed);
    if (!input) {
        asi::print("[FarmBot] key {} error: {}", static_cast<int>(key), input.error().message);
        return false;
    }
    state = pressed;
    return true;
}

bool FarmBot::alt(bool enabled, Tick now) {
    if (!enabled) {
        if (!changeKey(asi::Key::LMenu, false, altKey_)) return false;
        altPulse_ = {};
        return true;
    }
    if (altKey_) {
        if (!changeKey(asi::Key::LMenu, false, altKey_)) return false;
        altPulse_ = {now, randomInt(48, 52)};
        return true;
    }
    if (altPulse_.at && now - *altPulse_.at < static_cast<Tick>(altPulse_.delay)) return true;
    altPulse_ = {};
    return changeKey(asi::Key::LMenu, true, altKey_);
}

void FarmBot::jump(bool enabled, Tick now) {
    if (!enabled) {
        changeKey(asi::Key::Space, false, spaceKey_);
        jumpPulse_ = {};
        return;
    }
    if (spaceKey_) {
        if (jumpPulse_.at && now - *jumpPulse_.at >= 80) {
            changeKey(asi::Key::Space, false, spaceKey_);
            jumpPulse_ = {now, randomInt(settings_.jumpPause - 200, settings_.jumpPause + 200)};
        }
        return;
    }
    if (!jumpPulse_.at) {
        jumpPulse_ = {now, randomInt(200, 400)};
    } else if (now - *jumpPulse_.at >= static_cast<Tick>(jumpPulse_.delay)) {
        if (changeKey(asi::Key::Space, true, spaceKey_)) jumpPulse_ = {now, 80};
        else jumpPulse_ = {now, randomInt(settings_.jumpPause - 200, settings_.jumpPause + 200)};
    }
}

void FarmBot::sprint(bool enabled) {
    if (!enabled && !sprintGame_) return;
    if (asi::setGameKeyState(16, enabled ? 255 : 0)) sprintGame_ = enabled;
}

void FarmBot::releaseMovement() {
    changeKey(asi::Key::LShift, false, shiftKey_);
    changeKey(asi::Key::W, false, walkKey_);
    if (spaceKey_) (void)asi::setGameKeyState(14, 0).ok();
    jump(false, 0);
    sprint(false);
    marker_.reset();
}

void FarmBot::releaseKeys() {
    alt(false, 0);
    releaseMovement();
}

void FarmBot::stop() {
    ++epoch_;
    running_ = false;
    releaseKeys();
}

void FarmBot::fault(std::string_view text) {
    stop();
    asi::print("[FarmBot] {}", text);
    (void)asi::sampAddChatMessage(std::string(chatPrefix) + std::string(text), 0xffffffff).ok();
}

void FarmBot::enable(bool enabled) {
    if (!enabled || terminating_ || !asi::isGameWindowForeground() || !connected() ||
        walkKey_ || shiftKey_ || spaceKey_) {
        stop();
        return;
    }
    if (!running_) ++epoch_;
    running_ = true;
}

void FarmBot::setCrop(bool linen) {
    if (settings_.linen == linen) return;
    stop();
    settings_.linen = linen;
    settings_.save();
}

void FarmBot::reset() {
    inventory_.reset(clock());
    stop();
    blocked_ = {};
}

void FarmBot::tick() {
    if (terminating_) return;
    updateBind();
    updateCursor();
    const auto now = clock();
    const bool active = connected();
    if (wasConnected_ && !active && asi::sampGetGamestate() != asi::samp::GameState::connected) reset();
    wasConnected_ = active;
    if (now - statTick_ >= 250) {
        inventory_.flush(now);
        if (statRunning_ && now - statTick_ < 5000) inventory_.work(now - statTick_);
        if ((statRunning_ && !running_) || now - saveTick_ >= 15000) {
            inventory_.save();
            saveTick_ = now;
        }
        statRunning_ = running_;
        statTick_ = now;
    }
    if (now - scanTick_ >= 100) {
        scanTick_ = now;
        try {
            scanNearby(now);
        } catch (const std::exception& error) {
            nearby_.clear();
            previousSelf_.reset();
            previousScan_.reset();
            if (running_) fault(std::string("Nearby monitor error: ") + error.what());
        }
    }
}

void FarmBot::scanNearby(Tick now) {
    const auto here = position(asi::playerPed());
    const auto plausible = [](Vec3 p) {
        return std::abs(p.x) < 100000 && std::abs(p.y) < 100000 && std::abs(p.z) < 100000;
    };
    if (!asi::isGameWindowForeground() || !connected() || !here || !plausible(*here) ||
        (!settings_.stopSuddenPlayer && !settings_.stopNearAdmin)) {
        nearby_.clear();
        previousSelf_.reset();
        previousScan_.reset();
        return;
    }
    const bool shortGap = previousScan_ && now - *previousScan_ <= 350 &&
        previousSelf_ && distance(*here, *previousSelf_) < 6;
    std::unordered_map<std::string, Vec3> fresh;
    std::string reason;
    for (const auto ped : asi::getAllChars()) {
        if (ped == asi::playerPed() || !asi::doesCharExist(ped).value_or(false)) continue;
        const auto id = asi::sampGetPlayerIdByCharHandle(ped);
        if (!id) continue;
        const auto point = position(ped);
        const auto nick = asi::sampGetPlayerNickname(*id);
        if (!point || !plausible(*point) || !nick) continue;
        const auto lower = asi::text::lower(*nick);
        const auto key = lower + ":" + std::to_string(id->value);
        fresh[key] = *point;
        if (!running_) continue;
        const auto d = distance(*here, *point);
        if (settings_.stopNearAdmin && d <= settings_.adminRadius && admins_.names.contains(lower)) {
            reason = "Known admin nearby: " + *nick;
        } else if (settings_.stopSuddenPlayer && reason.empty() && shortGap && d <= 12) {
            const auto old = nearby_.find(key);
            if ((old != nearby_.end() && distance(old->second, *point) >= 10) ||
                (old == nearby_.end() && d <= 8)) {
                reason = "Sudden player appearance: " + *nick;
            }
        }
    }
    nearby_ = std::move(fresh);
    previousSelf_ = here;
    previousScan_ = now;
    if (!reason.empty() && running_) fault(reason);
}

asi::Task FarmBot::work() {
    while (!terminating_) {
        co_await asi::wait(50);
        const auto epoch = epoch_;
        if (!controls(epoch)) {
            releaseKeys();
            continue;
        }
        try {
            std::optional<Plant> target;
            bool interrupted = false;
            co_await select(epoch, target, interrupted);
            if (target) {
                co_await collect(epoch, std::move(*target));
            } else if (!interrupted) {
                releaseKeys();
                co_await asi::wait(settings_.idleDelay);
            }
            if (epoch == epoch_) releaseKeys();
        } catch (const std::exception& error) {
            if (epoch == epoch_) fault("Ошибка обработки растения. Бот остановлен.");
            asi::print("[FarmBot] {}", error.what());
        }
    }
}

asi::Task FarmBot::select(unsigned epoch, std::optional<Plant>& result, bool& interrupted) {
    const auto now = clock();
    const auto crop = settings_.crop();
    auto& blocked = blocked_[index(crop)];
    std::erase_if(blocked, [now](const auto& entry) { return now - entry.second.since >= entry.second.duration; });
    const auto here = position(asi::playerPed());
    if (!here) throw std::runtime_error("Invalid player coordinates");
    float bestDistance = std::numeric_limits<float>::infinity();
    std::vector<Plant> beds;
    for (int id = 0; id < 2048; ++id) {
        if (id > 0 && id % 256 == 0) {
            co_await asi::wait(0);
            if (!controls(epoch) || settings_.crop() != crop) {
                interrupted = true;
                result.reset();
                co_return;
            }
        }
        auto plant = readPlant(id, crop);
        if (!plant || blocked.contains(plant->bed)) continue;
        const auto d = distance(*here, plant->point);
        if (plant->ready() && d < bestDistance) {
            result = *plant;
            bestDistance = d;
        }
        beds.push_back(std::move(*plant));
    }
    if (!controls(epoch) || settings_.crop() != crop || (result && !valid(*result))) {
        interrupted = true;
        result.reset();
        co_return;
    }
    if (result || !settings_.waitForCrop) co_return;
    const auto updated = position(asi::playerPed());
    if (!updated) co_return;
    int soonest = INT_MAX;
    for (const auto& bed : beds) {
        auto plant = readPlant(bed.id, crop);
        if (!plant || plant->bed != bed.bed || blocked.contains(bed.bed) || distance(plant->point, bed.point) > 0.3f) continue;
        const auto time = plant->remaining();
        if (!time) continue;
        const auto d = distance(*updated, plant->point);
        if (!result || *time < soonest || (*time == soonest && d < bestDistance)) {
            plant->waiting = true;
            result = std::move(*plant);
            soonest = *time;
            bestDistance = d;
        }
    }
}

asi::Task FarmBot::collect(unsigned epoch, Plant plant) {
    const auto block = [&](Tick duration) { blocked_[index(plant.crop)][plant.bed] = {clock(), duration}; };
    if (!controls(epoch)) co_return;
    if (!valid(plant)) {
        block(5000);
        co_return;
    }
    if (!inRange(position(asi::playerPed()).value_or(Vec3{}), plant.point)) {
        WalkResult result = WalkResult::cancelled;
        co_await walk(epoch, plant, result);
        if (epoch != epoch_) co_return;
        if (result != WalkResult::arrived &&
            !((result == WalkResult::unreachable || result == WalkResult::cancelled) &&
                inRange(position(asi::playerPed()).value_or(Vec3{}), plant.point) && valid(plant))) {
            alt(false, 0);
            if (result == WalkResult::missing) block(5000);
            if (result == WalkResult::occupied) block(3000);
            if (result == WalkResult::unreachable) block(30000);
            co_return;
        }
    }
    releaseMovement();
    (void)asi::setGameKeyState(14, 0).ok();
    if (plant.waiting) {
        alt(false, 0);
        while (settings_.waitForCrop && controls(epoch) && valid(plant)) {
            const auto current = readPlant(plant.id, plant.crop);
            if (current && current->ready(true)) break;
            co_await asi::wait(100);
        }
        const auto current = readPlant(plant.id, plant.crop);
        if (!settings_.waitForCrop || !controls(epoch) || !valid(plant) ||
            !current || !current->ready(true)) co_return;
        plant.waiting = false;
    }
    plant.harvesting = true;
    asi::print("[FarmBot ALT] arrived id={} tick={}", plant.id, clock());
    while (controls(epoch) && valid(plant)) {
        const auto now = clock();
        inventory_.touch(plant.crop, now, epoch);
        if (!alt(true, now)) {
            block(30000);
            break;
        }
        co_await asi::wait(0);
    }
    alt(false, 0);
    plant.harvesting = false;
    if (epoch == epoch_ && !valid(plant)) block(3000);
}

asi::Task FarmBot::plan(unsigned epoch, const Plant& plant, Vec3 start, std::optional<Route>& route,
    WalkResult& result) {
    using Steady = std::chrono::steady_clock;
    const auto range = distance(xy(start), xy(plant.point));
    const int count = range < 1.8f ? 1 : (range < 3.5f ? 145 : 1000);
    auto batchStart = Steady::now();
    int batch = 0;
    for (int i = 1; i <= count; ++i) {
        if (i > 1 && (batch >= 16 || Steady::now() - batchStart >= std::chrono::milliseconds(3))) {
            co_await asi::wait(0);
            batchStart = Steady::now();
            batch = 0;
        }
        ++batch;
        if (!controls(epoch)) co_return;
        if (!valid(plant)) {
            result = WalkResult::missing;
            co_return;
        }
        auto path = candidate(xy(start), xy(plant.point), i);
        const auto clear = routeClear(start, path.points, 1.1f);
        if (!clear) {
            fault("Проверка пути недоступна. Бот остановлен.");
            co_return;
        }
        if (!*clear) continue;
        if (i == 1 && range >= 8 && randomInt(1, 100) == 1) {
            auto zig = candidate(xy(start), xy(plant.point), randomInt(1001, 1010));
            if (routeClear(start, zig.points, 1.1f).value_or(false)) path = std::move(zig);
        }
        route = std::move(path);
        co_return;
    }
    result = WalkResult::unreachable;
}

asi::Task FarmBot::walk(unsigned epoch, const Plant& plant, WalkResult& result) {
    if (!controls(epoch)) co_return;
    const auto origin = position(asi::playerPed());
    if (!origin) {
        result = WalkResult::unreachable;
        co_return;
    }
    releaseKeys();
    if (inRange(*origin, plant.point)) {
        result = WalkResult::arrived;
        co_return;
    }
    std::optional<Route> route;
    co_await plan(epoch, plant, *origin, route, result);
    if (!route || !controls(epoch)) co_return;
    const auto check = position(asi::playerPed());
    if (!check || distance(*origin, *check) > 0.75f) co_return;
    auto turn = Turn::fromCamera();
    if (!std::isfinite(turn.heading)) {
        result = WalkResult::unreachable;
        co_return;
    }

    const auto start = xy(*origin);
    const auto target = xy(plant.point);
    float progress = 0;
    const auto initialAim = aim(*route, start, target, start, progress);
    auto gait = std::abs(angleDelta(heading(initialAim - start), turn.heading)) <= 20 ? Gait::run : Gait::turn;
    const auto started = clock();
    auto last = started, lastMotion = started, progressAt = started;
    std::optional<Tick> validAt, playersAt, alignedAt, playerWait;
    float bestDistance = std::numeric_limits<float>::infinity();
    float bestProgress = 0, speed = 0, instant = 0, closing = 0;
    auto lastPoint = start;
    bool finalApproach = false, coasting = false, avoiding = false;
    std::optional<Vec2> detour;
    Bypass bypass;
    while (controls(epoch)) {
        const auto now = clock();
        if (!validAt || now - *validAt >= 100) {
            validAt = now;
            if (!valid(plant)) {
                result = WalkResult::missing;
                break;
            }
        }
        const auto point = position(asi::playerPed());
        if (!point) {
            fault("Некорректные координаты персонажа. Бот остановлен.");
            break;
        }
        if (inRange(*point, plant.point)) {
            result = valid(plant) ? WalkResult::arrived : WalkResult::missing;
            break;
        }
        const auto p = xy(*point);
        const auto remaining = distance(p, target);
        if (remaining <= 0.4f) {
            fault("Цель находится на другой высоте или недоступна.");
            break;
        }
        const auto dt = std::min((now - last) / 1000.0f, 0.05f);
        last = now;
        const auto sampleDt = (now - lastMotion) / 1000.0f;
        if (sampleDt >= 0.08f) {
            instant = std::min(12.0f, distance(lastPoint, p) / sampleDt);
            speed += (1 - std::exp(-sampleDt / 0.22f)) * (instant - speed);
            closing = std::clamp((distance(lastPoint, target) - remaining) / sampleDt, -12.0f, 12.0f);
            lastPoint = p;
            lastMotion = now;
        }
        if (now - started >= 45000) {
            fault("Превышено время движения. Бот остановлен.");
            break;
        }
        auto goal = aim(*route, start, target, p, progress, speed);
        if (!playersAt || now - *playersAt >= 100) {
            playersAt = now;
            if (settings_.avoidPlayers) {
                detour = playerAim(nearbyPlayers(*point, plant.point), *point, target, goal, bypass, now, avoiding);
            } else {
                avoiding = false;
                detour.reset();
            }
        }
        if (avoiding && !detour) {
            if (!playerWait) playerWait = now;
            releaseMovement();
            gait = Gait::turn;
            alignedAt.reset();
            progressAt = now;
            if (now - *playerWait >= 8000) {
                result = WalkResult::occupied;
                break;
            }
            co_await asi::wait(0);
            continue;
        }
        playerWait.reset();
        if (avoiding && detour) goal = *detour;
        if (gait == Gait::turn || (avoiding && speed > 0.45f)) progressAt = now;
        if (remaining < bestDistance - 0.35f || (progress - bestProgress) * distance(start, target) >= 0.35f) {
            bestDistance = std::min(bestDistance, remaining);
            bestProgress = progress;
            progressAt = now;
        } else if (now - progressAt >= 3500) {
            result = WalkResult::unreachable;
            break;
        }
        const auto angle = heading(goal - p);
        if (!std::isfinite(angle)) {
            fault("Invalid heading");
            break;
        }
        turn.update(angle, remaining, dt);
        const auto error = std::abs(angleDelta(angle, turn.heading));
        if (error <= 20) {
            if (!alignedAt) alignedAt = now;
        } else alignedAt.reset();

        const auto brakeSpeed = std::max(speed, instant);
        const auto brake = std::clamp(1 + brakeSpeed * 0.65f + brakeSpeed * brakeSpeed * 0.035f, 3.2f, 10.0f);
        const auto coastDistance = 1 + std::min(0.35f, std::max(0.0f, closing - 2) * 0.10f);
        if (distance(*point, plant.point) > 3 || error > 25 || closing <= 0.7f || avoiding) coasting = false;
        else if (coasting) coasting = remaining <= coastDistance + 0.15f;
        else coasting = closing >= 3.5f && remaining <= coastDistance;
        if (remaining <= brake) finalApproach = true;

        const bool turnOnly = gait == Gait::turn
            ? error > 20 || !alignedAt || now - *alignedAt < 65 || std::abs(turn.velocity) > 65
            : error >= (remaining < 2.5f ? 48 : 72);
        const auto next = turnOnly || (avoiding && error > 15) ? Gait::turn
            : (settings_.sprint && !finalApproach && !avoiding ? Gait::sprint : Gait::run);
        if (next == Gait::turn && gait != Gait::turn) alignedAt.reset();
        gait = next;
        const bool sprinting = gait == Gait::sprint && !coasting;
        if (!sprinting) changeKey(asi::Key::LShift, false, shiftKey_);
        changeKey(asi::Key::W, !coasting && gait != Gait::turn, walkKey_);
        if (sprinting) changeKey(asi::Key::LShift, true, shiftKey_);
        sprint(sprinting);
        if (!settings_.jumps) (void)asi::setGameKeyState(14, 0).ok();
        jump(settings_.jumps && !avoiding && !finalApproach &&
            remaining > settings_.jumpStopDistance && gait != Gait::turn && error <= 20, now);
        if (!alt(false, now)) break;
        marker_ = settings_.showTarget ? std::optional(plant.point) : std::nullopt;
        co_await asi::wait(0);
    }
    if (epoch == epoch_) {
        releaseMovement();
        (void)asi::setGameKeyState(14, 0).ok();
    }
}

}
