#include "orders.hpp"

#include <asi/sdk.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using asi::HookDecision;
using namespace std::chrono_literals;

constexpr int cefPacket = 220;
constexpr int showDialogRpc = 61;
constexpr int clientMessageRpc = 93;
constexpr std::array<std::string_view, 5> orderWords{"подтвержд", "такси", "заказ", "вызов", "клиент"};
constexpr std::array<std::string_view, 4> errorWords{"ошибка", "уже принят", "отмен", "недоступ"};
constexpr std::array<std::string_view, 4> takenWords{
    "вы приняли вызов", "вы взяли заказ", "вы приняли заказ", "принял ваш вызов"
};
constexpr std::array<std::string_view, 1> lostWords{"уже принят или отмен"};

struct Settings {
    int gap = 100;
    int burst = 15;
    int pause = 20;
    int maxDist = 0;
    bool confirm = true;
    bool onlyCar = true;
    bool hud = true;

    asi::json::Value toIni() const {
        return asi::json::Object{{"main", asi::json::Object{
            {"gap", gap}, {"burst", burst}, {"pause", pause}, {"maxDist", maxDist},
            {"confirm", confirm}, {"onlyCar", onlyCar}, {"hud", hud}
        }}};
    }

    void load(const std::filesystem::path& path) {
        const auto ini = asi::inicfg::load(toIni(), path);
        if (!ini) return;
        const auto* main = ini->find("main");
        if (!main || !main->isObject()) return;

        const auto number = [main](std::string_view key, int fallback) {
            const auto* value = main->find(key);
            return value ? static_cast<int>(std::clamp(value->asInteger(fallback),
                static_cast<long long>(std::numeric_limits<int>::min()),
                static_cast<long long>(std::numeric_limits<int>::max()))) : fallback;
        };
        const auto flag = [main](std::string_view key, bool fallback) {
            const auto* value = main->find(key);
            return value ? value->asBool(fallback) : fallback;
        };
        gap = number("gap", gap);
        burst = number("burst", burst);
        pause = number("pause", pause);
        maxDist = number("maxDist", maxDist);
        confirm = flag("confirm", confirm);
        onlyCar = flag("onlyCar", onlyCar);
        hud = flag("hud", hud);
    }

    void clampMenuValues() {
        maxDist = std::max(0, maxDist);
        pause = std::max(0, pause);
        gap = std::max(50, gap);
        burst = std::max(1, burst);
    }
};

std::optional<int> nonnegativeInteger(std::string_view arguments) {
    const std::string input(arguments);
    char* suffix = nullptr;
    const double value = std::strtod(input.c_str(), &suffix);
    if (suffix == input.c_str() || !std::isfinite(value)) return std::nullopt;
    if (std::string_view(suffix).find_first_not_of(" \t\n\v\f\r") != std::string_view::npos) return std::nullopt;
    return static_cast<int>(std::clamp(std::floor(value), 0.0, static_cast<double>(std::numeric_limits<int>::max())));
}

bool isDriver() {
    const auto ped = asi::playerPed();
    const auto inCar = asi::isCharInAnyCar(ped);
    if (!inCar || !*inCar) return false;
    const auto car = asi::storeCarCharIsInNoSave(ped);
    if (!car) return false;
    const auto driver = asi::getDriverOfCar(*car);
    return driver && *driver == ped;
}

void say(std::string_view message, asi::Color color = 0xFF4141) {
    const auto result = asi::sampAddChatMessage(std::format("[TaxiLovlya] {{ffffff}}{}", message), color);
    if (!result) asi::log::warn(result.error().message);
}

bool hasWord(std::string_view text, std::span<const std::string_view> words) {
    const auto normalized = asi::text::lower(taxi::stripColorTags(text));
    return std::ranges::any_of(words, [&](std::string_view word) { return normalized.find(word) != std::string::npos; });
}

std::optional<std::string> readCef(asi::net::BitStreamView packet) {
    const auto id = packet.readUInt8();
    const auto event = packet.readUInt8();
    if (!id || *id != cefPacket || !event || *event != 17 || !packet.ignoreBits(32)) return std::nullopt;
    const auto length = packet.readUInt16();
    const auto compression = packet.readUInt8();
    if (!length || *length == 0 || *length > 32767 || !compression) return std::nullopt;
    auto message = *compression ? packet.decodeString(*length + *compression) : packet.readBytesAsString(*length);
    if (!message) return std::nullopt;
    if (*compression) return asi::text::toGame(*message);
    return std::move(*message);
}

void sendOrder(std::string_view id) {
    const auto command = std::format("pickOrderWorker|{}", id);
    if (command.size() > std::numeric_limits<std::uint16_t>::max()) return;
    asi::net::BitStream packet;
    if (!packet.writeUInt8(cefPacket) || !packet.writeUInt8(18)
        || !packet.writeUInt16(static_cast<std::uint16_t>(command.size()))
        || !packet.writeString(command) || !packet.writeUInt32(0)) return;
    const auto result = asi::raknetSendBitStream(packet);
    if (!result) asi::log::warn(result.error().message);
}

struct Dialog {
    asi::samp::DialogId id;
    std::uint8_t style;
    std::string title;
    std::string text;
};

std::optional<Dialog> readDialog(asi::net::BitStreamView packet) {
    const auto id = packet.readUInt16();
    const auto style = packet.readUInt8();
    const auto titleLength = packet.readUInt8();
    if (!id || !style || !titleLength) return std::nullopt;
    auto title = packet.readText(*titleLength);
    if (!title) return std::nullopt;
    for (int button = 0; button < 2; ++button) {
        const auto length = packet.readUInt8();
        if (!length || !packet.ignoreBits(*length * 8u)) return std::nullopt;
    }
    auto text = packet.decodeString(4096);
    if (!text) return std::nullopt;
    if (!asi::text::isValidUtf8(*text)) *text = asi::text::fromGame(*text);
    return Dialog{asi::samp::DialogId(*id), *style, std::move(*title), std::move(*text)};
}

class TaxiLovlya {
public:
    void start() {
        settingsPath_ = asi::moduleDirectory() / "TaxOrdLovlya.ini";
        settings_.load(settingsPath_);
        menuSettings_ = settings_;

        addCommand("taxord", [this](std::string_view) {
            toggleOrders();
            say(active_ ? "ВКЛ — открой в телефоне список заказов" : "ВЫКЛ", active_ ? 0x00FF00 : 0xFF0000);
        });
        addCommand("taxmenu", [this](std::string_view) { toggleMenu(); });
        addCommand("taxdist", [this](std::string_view arguments) { changeDistance(arguments); });
        addCommand("taxpause", [this](std::string_view arguments) { changePause(arguments); });
        addCommand("taxconfirm", [this](std::string_view) {
            settings_.confirm = !settings_.confirm;
            save();
            say(settings_.confirm ? "Автоподтверждение диалогов: ВКЛ" : "Автоподтверждение диалогов: ВЫКЛ");
        });

        asi::net::onReceivePacket(cefPacket, [this](asi::net::NetMessage& message) {
            receiveOrders(message.payload());
            return HookDecision::pass;
        });
        asi::net::onReceiveRpc(clientMessageRpc, [this](asi::net::NetMessage& message) {
            receiveChat(message.payload());
            return HookDecision::pass;
        });
        asi::net::onReceiveRpc(showDialogRpc, [this](asi::net::NetMessage& message) { return receiveDialog(message.payload()); });
        asi::onGameTick([this] { tick(); });
        asi::onD3DPresent([this] { drawHud(); });
        asi::gui::onInitialize([] { ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange; });
        asi::gui::onFrame([this] {
            drawMenu();
            ImGui::GetIO().MouseDrawCursor = menuOpen_ && asi::isGameWindowForeground();
        });
        asi::onExitScript([this](bool) {
            if (menuOpen_) setMenuOpen(false);
        });
        say("Загружен. /taxord — вкл/выкл (держи телефон со списком заказов открытым), /taxdist <м>, /taxpause <сек>, /taxconfirm");
    }

private:
    void addCommand(std::string_view name, std::function<void(std::string_view)> handler) {
        const auto result = asi::sampRegisterChatCommand(name, std::move(handler));
        if (!result) asi::log::warn(result.error().message);
    }

    void save() const {
        const auto result = asi::inicfg::save(settings_.toIni(), settingsPath_);
        if (!result) asi::log::warn(result.error().message);
    }

    void toggleOrders() {
        active_ = !active_;
        pausedUntil_ = {};
        orders_.clear();
        tried_.clear();
    }

    void setMenuOpen(bool open) {
        menuOpen_ = open;
        const auto result = asi::gui::setInputCapture(open);
        if (!result) asi::log::warn(result.error().message);
    }

    void toggleMenu() {
        menuSettings_ = settings_;
        setMenuOpen(!menuOpen_);
    }

    void changeDistance(std::string_view arguments) {
        const auto metres = nonnegativeInteger(arguments);
        if (metres) {
            settings_.maxDist = *metres;
            save();
        }
        const auto distance = settings_.maxDist > 0 ? std::format("{} м", settings_.maxDist) : "любое";
        say(metres ? std::format("Макс. расстояние: {}", distance)
                   : std::format("Макс. расстояние сейчас {}. /taxdist <м>, 0 = любое", distance));
    }

    void changePause(std::string_view arguments) {
        const auto seconds = nonnegativeInteger(arguments);
        if (seconds) {
            settings_.pause = *seconds;
            save();
        }
        say(seconds ? std::format("Пауза после заказа: {} сек", settings_.pause)
                    : std::format("Пауза после заказа сейчас {} сек. /taxpause <сек>", settings_.pause));
    }

    void pickNext() {
        const auto now = Clock::now();
        if (!active_ || now < pausedUntil_ || (settings_.onlyCar && !isDriver()) || asi::isPauseMenuActive()) return;

        while (!sent_.empty() && now - sent_.front() > 3s) sent_.pop_front();
        if (std::ssize(sent_) >= settings_.burst || now - lastPick_ < std::chrono::milliseconds(settings_.gap)) return;

        for (const auto& id : orders_) {
            if (!tried_.insert(id).second) continue;
            sendOrder(id);
            sent_.push_back(now);
            lastPick_ = now;
            return;
        }
    }

    void takeBreak(std::string_view why) {
        pausedUntil_ = Clock::now() + std::chrono::seconds(settings_.pause);
        say(std::format("{} — пауза {} сек", why, settings_.pause), 0x40C0FF);
    }

    void receiveOrders(asi::net::BitStreamView packet) {
        if (!active_) return;
        const auto body = readCef(packet);
        if (!body) return;
        auto orders = taxi::parseOrders(*body, settings_.maxDist);
        if (!orders) return;
        orders_ = std::move(*orders);
        tried_.clear();
        pickNext();
    }

    void receiveChat(asi::net::BitStreamView packet) {
        if (!active_ || !packet.ignoreBits(32)) return;
        const auto length = packet.readUInt32();
        if (!length || *length > packet.unreadBits() / 8) return;
        const auto message = packet.readText(*length);
        if (!message) return;
        if (hasWord(*message, lostWords)) {
            pausedUntil_ = {};
            pickNext();
        } else if (hasWord(*message, takenWords)) {
            takeBreak("Заказ взят");
        }
    }

    bool mayAnswer(asi::samp::DialogId id, TimePoint now) {
        const auto previous = lastAnswer_.find(id.value);
        if (previous != lastAnswer_.end() && now - previous->second < 3s) return false;
        while (!answered_.empty() && now - answered_.front() > 5s) answered_.pop_front();
        if (answered_.size() >= 4) {
            settings_.confirm = false;
            say("Слишком много диалогов подряд — автоподтверждение выключено (/taxconfirm — включить)", 0xFFC040);
            return false;
        }
        answered_.push_back(now);
        lastAnswer_.insert_or_assign(id.value, now);
        return true;
    }

    asi::Task answer(asi::samp::DialogId id, bool isOrder) {
        co_await asi::wait(0);
        const auto result = asi::sampSendDialogResponse(id, 1, 0, "");
        if (!result) asi::log::warn(result.error().message);
        if (isOrder) takeBreak("Заказ подтверждён");
    }

    HookDecision receiveDialog(asi::net::BitStreamView packet) {
        if (!active_ || !settings_.confirm) return HookDecision::pass;
        const auto dialog = readDialog(packet);
        if (!dialog || dialog->style == 1 || dialog->style == 3 || !mayAnswer(dialog->id, Clock::now())) return HookDecision::pass;
        const bool isOrder = (hasWord(dialog->title, orderWords) || hasWord(dialog->text, orderWords))
            && !(hasWord(dialog->title, errorWords) || hasWord(dialog->text, errorWords));
        asi::lua_thread::create([this](auto id, bool order) { return answer(id, order); }, dialog->id, isOrder);
        return HookDecision::block;
    }

    void tick() {
        const bool menuKey = asi::isKeyDown(asi::Key::F6);
        if (menuKey && !lastMenuKey_ && !asi::sampIsChatInputActive() && !asi::sampIsDialogActive()) toggleMenu();
        lastMenuKey_ = menuKey;
        if (!orders_.empty()) pickNext();

        hudText_.clear();
        if (!active_ || !settings_.hud) return;
        const auto now = Clock::now();
        if (now < pausedUntil_) {
            hudText_ = std::format("ЛОВЛЯ: пауза {} сек", std::chrono::ceil<std::chrono::seconds>(pausedUntil_ - now).count());
            hudColor_ = 0xFF40C0FF;
        } else if (settings_.onlyCar && !isDriver()) {
            hudText_ = "ЛОВЛЯ: сядь за руль";
            hudColor_ = 0xFFFFC040;
        } else {
            hudText_ = std::format("ЛОВЛЯ ВКЛ  |  заказов: {}", orders_.size());
            hudColor_ = 0xFF40FF80;
        }
    }

    void drawHud() {
        if (hudText_.empty()) return;
        if (!font_) {
            auto font = asi::renderCreateFont("Arial", 10, asi::FontBold | asi::FontBorder);
            if (!font) return;
            font_ = std::move(*font);
        }
        const auto screen = asi::getScreenResolution();
        const auto width = asi::renderGetFontDrawTextLength(font_, hudText_);
        if (width) (void)asi::renderFontDrawText(font_, hudText_, screen.width - *width - 20.f, screen.height * .35f, hudColor_);
    }

    void drawMenu() {
        if (!menuOpen_) return;
        bool open = menuOpen_;
        ImGui::SetNextWindowSize({420, 330}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("TaxiLovlya", &open, ImGuiWindowFlags_NoCollapse)) {
            ImGui::TextUnformatted("Автоматическая ловля заказов");
            ImGui::Separator();
            if (ImGui::Button(active_ ? "Остановить ловлю" : "Запустить ловлю", {-1, 32})) toggleOrders();
            ImGui::TextUnformatted(active_ ? "Статус: включена" : "Статус: выключена");
            ImGui::Separator();
            ImGui::Checkbox("Автоподтверждение диалогов", &menuSettings_.confirm);
            ImGui::Checkbox("Только с водительского места", &menuSettings_.onlyCar);
            ImGui::Checkbox("Показывать HUD", &menuSettings_.hud);
            ImGui::InputInt("Макс. расстояние (м, 0 = любое)", &menuSettings_.maxDist);
            ImGui::InputInt("Пауза после заказа (сек)", &menuSettings_.pause);
            ImGui::InputInt("Интервал запросов (мс)", &menuSettings_.gap);
            ImGui::InputInt("Лимит запросов за 3 сек", &menuSettings_.burst);
            if (ImGui::Button("Сохранить", {140, 28})) {
                settings_ = menuSettings_;
                settings_.clampMenuValues();
                save();
                say("Настройки сохранены", 0x40FF80);
            }
            ImGui::SameLine();
            if (ImGui::Button("Обновить", {140, 28})) menuSettings_ = settings_;
        }
        ImGui::End();
        if (!open) setMenuOpen(false);
    }

    std::filesystem::path settingsPath_;
    Settings settings_;
    Settings menuSettings_;
    bool active_ = false;
    bool menuOpen_ = false;
    bool lastMenuKey_ = false;
    TimePoint pausedUntil_{};
    TimePoint lastPick_{};
    std::vector<std::string> orders_;
    std::unordered_set<std::string> tried_;
    std::deque<TimePoint> sent_;
    std::deque<TimePoint> answered_;
    std::unordered_map<int, TimePoint> lastAnswer_;
    asi::DxFont font_;
    std::string hudText_;
    asi::Color hudColor_ = 0;
};

TaxiLovlya taxiLovlya;

}

ASI_PLUGIN("TaxOrdLovlya", "3.0") {
    asi::script_author("TaxOrdLovlya, доработка");
    asi::script_description("Ловля заказов такси на Arizona RP");
    asi::script_url("https://www.blast.hk/threads/259516/");
    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampReady();
        taxiLovlya.start();
    });
}
