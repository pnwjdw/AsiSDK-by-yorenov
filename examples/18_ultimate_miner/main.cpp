#include "miner.hpp"

#include "default_route.hpp"

#include <algorithm>
#include <charconv>
#include <ctime>
#include <numeric>
#include <sstream>
#include <unordered_set>

namespace ultimate_miner {
namespace {

constexpr int oreModel = 3930;
constexpr int materialRpc = 84;
constexpr int gameTextRpc = 73;
constexpr int clientMessageRpc = 93;
constexpr std::array textures{"", "cs_rockdetail2", "ab_flakeywall", "metalic128", "Strip_Gold", "gold128"};
constexpr std::array oreGameText{"", "stone", "bronze", "silver", "gold", "metal"};
constexpr std::array walkAnimations{
    "WALK_player", "WALK_civi", "WALK_fat", "WALK_old", "WALK_armed", "WALK_start", "RUN_player",
    "RUN_civi", "RUN_fat", "RUN_old", "RUN_armed", "sprint_civi", "sprint_panic", "JOG_playerA",
    "WOMAN_walksexy", "WOMAN_walkshop", "WOMAN_runsexy", "WOMAN_runfat"
};

std::optional<asi::Vec3> orePosition(asi::Object object) {
    const auto model = asi::getObjectModel(object);
    if (!model || model->id != oreModel) return std::nullopt;
    if (auto coords = asi::getObjectCoordinates(object); coords && coords->result) {
        return asi::Vec3{coords->positionX, coords->positionY, coords->positionZ};
    }
    return std::nullopt;
}

std::optional<std::string> rpcText(asi::net::BitStreamView& stream) {
    const auto size = stream.readUInt32();
    if (!size || *size > stream.unreadBits() / 8) return std::nullopt;
    if (auto text = stream.readText(*size)) return std::move(text).value();
    return std::nullopt;
}

}

double now() {
    return static_cast<double>(std::clock()) / CLOCKS_PER_SEC;
}

std::optional<asi::Vec3> charPosition(asi::Ped ped) {
    if (!ped) return std::nullopt;
    if (auto coords = asi::getCharCoordinates(ped)) {
        return asi::Vec3{coords->positionX, coords->positionY, coords->positionZ};
    }
    return std::nullopt;
}

bool walking(asi::Ped ped) {
    return ped && !asi::isCharDead(ped).value_or(true) && !asi::isCharInAnyCar(ped).value_or(true);
}

void say(std::string_view text) {
    (void)asi::sampAddChatMessage(text, 0xFFFFFFFF).ok();
}

asi::Task Miner::run() {
    startTime_ = now();
    co_await asi::sampReady();
    random_.seed(std::random_device{}());

    configDir_ = asi::moduleDirectory();
    settingsPath_ = asi::moduleDirectory() / "miner_v2.ini";
    databasePath_ = configDir_ / "miner_db.dat";

    settings_.load(settingsPath_);
    std::copy_n(settings_.replies.data(), std::min(settings_.replies.size(), replyInput_.size() - 1), replyInput_.data());
    if (std::ifstream input(databasePath_); input) database_.load(input, false);
    route_.assign(std::begin(defaultRoute), std::end(defaultRoute));
    if (!settings_.activeRoute.empty()) loadRoute(settings_.activeRoute);
    if (settings_.routes.empty()) saveRoute("вся шахта", route_);
    if (settings_.cjRun) (void)asi::setAnimGroupForChar(asi::playerPed(), "PLAYER").ok();
    if (settings_.infiniteRun) (void)asi::setPlayerNeverGetsTired(asi::PLAYER_HANDLE, true).ok();

    hudFont_ = asi::renderCreateFont("Arial", 10, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
    markerFont_ = asi::renderCreateFont("Arial", 9, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
    asi::gui::onInitialize([this] { initFont(); });
    asi::gui::onFrame([this] {
        renderMenu();
        ImGui::GetIO().MouseDrawCursor = windowOpen_ && asi::isGameWindowForeground();
    });
    asi::onExitScript([this](bool) {
        releaseCamera();
        (void)asi::setVirtualKeyDown(18, false).ok();
        (void)asi::setVirtualKeyDown(0x20, false).ok();
    });

    registerCommands();
    registerHooks();
    asi::lua_thread::create([this] { return monitorDatabase(); });
    asi::lua_thread::create([this] { return autoMine(); });
    asi::lua_thread::create([this] { return patrol(); });
    asi::lua_thread::create([this] { return recordRoute(); });

    for (;;) {
        co_await asi::wait(0);
        applyRunningOptions();
        renderOverlay();
    }
}

void Miner::registerCommands() {
    (void)asi::sampRegisterChatCommand("miner", [this](std::string_view) {
        setWindow(!windowOpen_);
    }).ok();
    (void)asi::sampRegisterChatCommand("minetex", [this](std::string_view) {
        textureDebug_ = !textureDebug_;
        say(textureDebug_ ? "{00FFFF}[Miner] Отладка текстур ВКЛ — подойди к руде, имена текстур появятся в чате."
                          : "{AAAAAA}[Miner] Отладка текстур ВЫКЛ");
    }).ok();
    (void)asi::sampRegisterChatCommand("minerec", [this](std::string_view name) {
        toggleRecording(name, false);
    }).ok();
}

void Miner::registerHooks() {
    asi::net::onReceiveRpc(materialRpc, [this](asi::net::NetMessage& message) {
        materialChanged(message.payload());
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(gameTextRpc, [this](asi::net::NetMessage& message) {
        gameText(message.payload());
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(clientMessageRpc, [this](asi::net::NetMessage& message) {
        serverMessage(message.payload());
        return asi::HookDecision::pass;
    });
}

void Miner::setWindow(bool open) {
    windowOpen_ = open;
    (void)asi::gui::setInputCapture(open).ok();
}

void Miner::saveSettings() const {
    settings_.save(settingsPath_);
}

void Miner::applyRunningOptions() {
    const auto ped = asi::playerPed();
    if (!ped) return;
    if (settings_.preventFall &&
        (asi::isCharPlayingAnim(ped, "FALL_collapse").value_or(false) ||
         asi::isCharPlayingAnim(ped, "BOMBER_plant").value_or(false))) {
        (void)asi::clearCharTasksImmediately(ped).ok();
    }
    if (!settings_.fastWalk || settings_.walkSpeed <= 1 || !walking(ped)) return;
    for (const char* anim : walkAnimations) {
        if (asi::isCharPlayingAnim(ped, anim).value_or(false)) {
            (void)asi::setCharAnimSpeed(ped, anim, settings_.walkSpeed).ok();
        }
    }
}

void Miner::sampleOres() {
    const auto timestamp = std::time(nullptr);
    for (const auto object : asi::getAllObjects()) {
        if (auto p = orePosition(object); p && p->x != 0) database_.insert({*p, timestamp});
    }

    std::unordered_set<std::string> visible;
    for (int id = 0; id <= 2000; ++id) {
        const auto object = asi::sampGetObjectHandleBySampId(id);
        if (!object) continue;
        const auto p = orePosition(*object);
        if (!p) continue;
        database_.nearby(*p, 1, [&](const std::string& key, const Ore& ore) {
            if (distance(*p, ore.position) < 2.5) visible.insert(key);
        });
    }

    const auto player = charPosition(asi::playerPed());
    if (!player) return;
    database_.nearby(*player, 12, [&](const std::string& key, Ore& ore) {
        if (distance(*player, ore.position) >= 45) return;
        if (!visible.contains(key)) {
            if (ore.collected == 0) {
                ore.collected = timestamp;
                databaseDirty_ = true;
            }
            return;
        }
        if (ore.collected == 0) return;
        const auto interval = timestamp - ore.collected;
        if (interval > 30 && interval < 1200) {
            spawnSampleSum_ += interval;
            ++spawnSamples_;
            const auto average = static_cast<int>(spawnSampleSum_ / spawnSamples_);
            if (spawnSamples_ >= 10 && std::abs(average - settings_.spawnTime) > 5) {
                settings_.spawnTime = average;
                saveSettings();
            }
        }
        ore.collected = 0;
        ore.respawnFlash = now();
        databaseDirty_ = true;
    });
}

asi::Task Miner::monitorDatabase() {
    for (;;) {
        co_await asi::wait(500);
        sampleOres();
        if (databaseDirty_ && now() - databaseFlushTime_ > 5) {
            databaseDirty_ = !database_.write(databasePath_, false);
            databaseFlushTime_ = now();
        }
    }
}

void Miner::materialChanged(asi::net::BitStreamView stream) {
    const auto id = stream.readUInt16();
    const auto material = stream.readUInt8();
    if (!id || !material || *material != 1 || !stream.ignoreBits(24)) return;
    const auto librarySize = stream.readUInt8();
    if (!librarySize || !stream.ignoreBits(8u * *librarySize)) return;
    const auto textureSize = stream.readUInt8();
    if (!textureSize) return;
    const auto texture = stream.readBytesAsString(*textureSize);
    if (!texture) return;

    const auto entry = std::find(textures.begin() + 1, textures.end(), *texture);
    const auto type = entry == textures.end() ? 0 : static_cast<int>(entry - textures.begin());
    if (!textureDebug_ && type == 0) return;
    const auto object = asi::sampGetObjectHandleBySampId(*id);
    if (!object) return;
    const auto p = orePosition(*object);
    if (!p) return;
    if (textureDebug_) say(std::format("{{AAAAAA}}[tex] {} => {}", *texture, type));
    if (type == 0) return;

    auto [found, added] = database_.insert({*p, std::time(nullptr), 0, type});
    auto& ore = found->second;
    if (!added && !ore.typeLocked && (type > 1 || ore.type == 0)) ore.type = type;
    databaseDirty_ = true;
}

void Miner::gameText(asi::net::BitStreamView stream) {
    if (!stream.ignoreBits(64)) return;
    const auto text = rpcText(stream);
    if (!text) return;
    const auto lower = asi::text::lower(*text);
    int type = 0;
    for (int i = 1; i < static_cast<int>(oreGameText.size()); ++i) {
        if (lower.find(oreGameText[i]) != std::string::npos) {
            type = i;
            break;
        }
    }
    if (type == 0) return;
    std::int64_t amount = 1;
    if (const auto first = lower.find_first_of("0123456789"); first != std::string::npos) {
        std::from_chars(lower.data() + first, lower.data() + lower.size(), amount);
    }
    mined_[type] += amount;

    Ore* point = nullptr;
    if (!lastMine_.empty() && now() - lastMineTime_ < 6) {
        if (auto last = database_.all().find(lastMine_); last != database_.all().end()) point = &last->second;
    }
    if (!point) {
        if (const auto p = charPosition(asi::playerPed())) {
            double nearest = 3.5;
            database_.nearby(*p, 1, [&](const std::string&, Ore& ore) {
                if (const auto dist = distance(*p, ore.position); dist < nearest) {
                    nearest = dist;
                    point = &ore;
                }
            });
        }
    }
    if (point) {
        point->type = type;
        point->typeLocked = true;
        databaseDirty_ = true;
    }
}

void Miner::serverMessage(asi::net::BitStreamView stream) {
    if (!settings_.autoRespond || !stream.ignoreBits(32)) return;
    const auto text = rpcText(stream);
    if (!text || !text->starts_with("((")) return;

    std::size_t start = 2;
    if (start < text->size() && (*text)[start] == ' ') ++start;
    if (start < text->size()) {
        const auto end = text->find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_", start);
        if (const auto id = asi::sampGetPlayerIdByCharHandle(asi::playerPed())) {
            const auto nick = asi::sampGetPlayerNickname(*id);
            if (nick && end != start && *nick == text->substr(start, end - start)) return;
        }
    }
    if (now() - lastReply_ < settings_.replyCooldown) return;
    const int delay = std::uniform_int_distribution<>(800, 2500)(random_);
    asi::lua_thread::create([this](int milliseconds) { return delayedReply(milliseconds); }, delay);
}

asi::Task Miner::delayedReply(int milliseconds) {
    co_await asi::wait(milliseconds);
    sendReply();
}

void Miner::sendReply() {
    if (!settings_.autoRespond) return;
    std::istringstream input(replyInput_.data());
    std::vector<std::string> replies;
    for (std::string value; std::getline(input, value, ',');) {
        const auto first = value.find_first_not_of(" \t\r\n\v\f");
        if (first == std::string::npos) continue;
        replies.emplace_back(value.substr(first, value.find_last_not_of(" \t\r\n\v\f") - first + 1));
    }
    if (replies.empty()) return;
    const auto index = std::uniform_int_distribution<std::size_t>{0, replies.size() - 1}(random_);
    (void)asi::sampSendChat("/b " + replies[index]).ok();
    lastReply_ = now();
}

void Miner::exportDatabase() const {
    const auto clock = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &clock);
    char timestamp[32]{};
    std::strftime(timestamp, sizeof(timestamp), "%Y%m%d_%H%M%S", &local);
    const auto file = configDir_ / std::format("miner_export_{}.dat", timestamp);
    if (database_.write(file, true)) {
        say(std::format("{{00FF00}}[Miner] Экспортировано {} точек -> {}",
                        database_.all().size(), asi::text::narrow(file.wstring())));
    } else {
        say("{FF4444}[Miner] Не удалось создать файл экспорта.");
    }
}

void Miner::importDatabase() {
    const auto file = configDir_ / "miner_import.dat";
    std::ifstream input(file);
    if (!input) {
        say("{FF4444}[Miner] Файл не найден: " + asi::text::narrow(file.wstring()));
        return;
    }
    const int added = database_.load(input, true);
    databaseDirty_ = !database_.write(databasePath_, false);
    say(std::format("{{00FF00}}[Miner] Импортировано {} новых точек.", added));
}

std::int64_t Miner::income() const {
    return std::inner_product(mined_.begin(), mined_.end(), settings_.prices.begin(), std::int64_t{0});
}

double Miner::sessionHours() const {
    return std::max(0.0167, (now() - startTime_) / 3600);
}

Miner miner;

}

ASI_PLUGIN("UltimateMiner", "2.1.1-opt") {
    asi::script_author("ownedflow");
    asi::script_description(u8"Поиск и добыча руды, маршруты и статистика шахты Arizona RP");
    asi::lua_thread::create([] { return ultimate_miner::miner.run(); });
}
