#include "protocol.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <ctime>
#include <deque>
#include <format>
#include <fstream>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>

namespace taxes {
namespace {

using asi::json::Object;
using asi::json::Value;
using Time = long long;

constexpr const char* spawnOptions[] = {"Последнее место выхода", "Вокзал", "Отель"};

constexpr int eligibleKeys[] = {
    '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M',
    'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z',
    VK_F1, VK_F2, VK_F3, VK_F4, VK_F5, VK_F6, VK_F7, VK_F8, VK_F9, VK_F10, VK_F11, VK_F12,
    VK_PRIOR, VK_NEXT, VK_END, VK_HOME, VK_INSERT, VK_DELETE,
    VK_NUMPAD0, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD4,
    VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9
};

enum class Tone { idle, busy, warning, success, error };
enum class Stage { idle, clearing, openingPhone, waitingPhone, learning, openingBank, waitingBank, waitingConfirm, confirming };
enum class Request { manual, fast, learn, automatic, periodic };
enum class SpawnMode { automatic, dialog, cef };
enum class ResultKind { item, confirm };

struct DialogResponse {
    int id;
    int item;
    ResultKind kind;
    Time at;
};

struct SpawnDialog {
    Dialog dialog;
    Time at;
    Time confirmAt = 0;
    int selectedItem = -1;
    int selectionTries = 0;
    bool native = false;
    bool suppressed = false;
    bool selectionFailed = false;
};

struct SpawnAttempt {
    int id;
    int item;
    std::string input;
    std::string text;
    Time sentAt;
    Time goneAt = 0;
    bool automatic = false;
    bool responseSeen = false;
    bool acknowledged = false;
    bool fallbackSent = false;
    bool native = false;
    bool suppressed = false;
};

struct CefSpawn {
    Time at;
    Time sentAt = 0;
    int tries = 0;
    bool acknowledged = false;
    bool serverPosition = false;
    bool serverControl = false;
};

Time now() {
    return static_cast<Time>(GetTickCount64());
}

std::string date(const char* format) {
    const auto epoch = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &epoch);
    std::array<char, 64> result{};
    std::strftime(result.data(), result.size(), format, &local);
    return result.data();
}

std::string hotkeyName(int key) {
    if (key >= VK_F1 && key <= VK_F12) return std::format("F{}", key - VK_F1 + 1);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return std::format("Num{}", key - VK_NUMPAD0);
    switch (key) {
    case VK_PRIOR: return "PageUp";
    case VK_NEXT: return "PageDown";
    case VK_END: return "End";
    case VK_HOME: return "Home";
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    default: return std::string(1, static_cast<char>(key));
    }
}

std::string_view stageName(Stage stage) {
    switch (stage) {
    case Stage::idle: return "IDLE";
    case Stage::clearing: return "CLEARING_BANNERS";
    case Stage::openingPhone: return "OPENING_PHONE";
    case Stage::waitingPhone: return "WAIT_PHONE_CEF";
    case Stage::learning: return "WAIT_BANK_LEARN_CLICK";
    case Stage::openingBank: return "OPENING_BANK_CEF";
    case Stage::waitingBank: return "WAITING_INFO_DIALOG";
    case Stage::waitingConfirm: return "WAITING_CONFIRM_DIALOG";
    case Stage::confirming: return "CONFIRMING_PAYMENT";
    }
    return "IDLE";
}

std::filesystem::path configurationPath() {
    return asi::moduleDirectory() / "ArizonaAutoTaxes.ini";
}

Value defaults() {
    return Object{{"settings", Object{
        {"enabled", true}, {"autoPayOnConnect", false}, {"closeBanners", true}, {"spawnDelaySeconds", 2},
        {"spawnMode", "auto"}, {"spawnName", ""}, {"autoSelectSpawn", true}, {"debugMode", false},
        {"cefDebug", false}, {"bankCefPayload", ""}, {"periodicAutoPay", false}, {"periodicHours", 6},
        {"periodicLastAttemptEpoch", 0}, {"menuPosXNorm", -1}, {"menuPosYNorm", -1}, {"menuWidth", 470},
        {"menuHeight", 650}, {"menuDesignVersion", 0}, {"autoPayDelaySeconds", 15}, {"spawnChoice", 0},
        {"paymentHotkey", VK_F2}
    }}, {"history", Object{{"lastPayment", "-"}, {"lastResult", "-"}}}};
}

bool connected() {
    return asi::isSampAvailable() && asi::sampGetGamestate() == asi::samp::GameState::connected;
}

bool spawned() {
    return connected() && asi::sampIsLocalPlayerSpawned() && asi::doesCharExist(asi::playerPed()).value_or(false)
        && !asi::isCharDead(asi::playerPed()).value_or(true);
}

bool gameWindow() {
    const auto window = GetForegroundWindow();
    if (!window || IsIconic(window)) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process == GetCurrentProcessId();
}

bool inputReady() {
    return gameWindow() && !asi::isPauseMenuActive() && !asi::sampIsChatInputActive();
}

void chat(std::string_view text) {
    if (asi::isSampAvailable()) (void)asi::sampAddChatMessage(std::format("[AutoTaxes] {{FFFFFF}}{}", text), 0xFF68B8FF);
}

std::optional<Dialog> liveDialog() {
    if (!asi::sampIsDialogActive()) return std::nullopt;
    return Dialog{asi::sampGetCurrentDialogId().value, asi::sampGetCurrentDialogType(), asi::sampGetDialogCaption(),
        {}, {}, asi::sampGetDialogText()};
}

class Taxes {
public:
    asi::Task run() {
        load();
        connectEvents();
        co_await asi::sampReady();
        save();
        command("tax", [this] { openMenu(!menuOpen_); });
        command("ceflearn", [this] {
            if (paying()) chat("Оплата уже выполняется");
            else requested_ = Request::learn;
        });
        command("cefclearbank", [this] {
            if (paying()) {
                chat("Сначала завершите текущую оплату.");
                return;
            }
            setting("bankCefPayload") = "";
            save();
            chat(std::format("CEF Банка очищен. Нажмите {} для нового обучения.", hotkeyName(integer("paymentHotkey"))));
        });
        chat("Скрипт загружен. Меню: /tax");

        while (true) {
            co_await asi::wait(0);
            bool fault = false;
            try {
                tick();
            } catch (const std::exception& error) {
                releaseEnter();
                asi::log::error(error.what());
                finish(Outcome::error, "Внутренняя ошибка; подробности в журнале AsiSDK");
                requested_.reset();
                setting("enabled") = false;
                save();
                fault = true;
            }
            while (fault && !flag("enabled")) co_await asi::wait(100);
        }
    }

    void draw();

private:
    Value& setting(std::string_view key) {
        return config_["settings"][key];
    }

    bool flag(std::string_view key) { return setting(key).asBool(); }
    int integer(std::string_view key) { return static_cast<int>(setting(key).asInteger()); }
    std::string string(std::string_view key) { return setting(key).asString(); }
    bool paying() const { return stage_ != Stage::idle; }
    bool fast() const { return source_ == Request::fast; }

    void load() {
        if (auto loaded = asi::inicfg::load(config_, configurationPath())) {
            for (const auto& [name, defaults] : config_.members()) {
                auto* values = loaded->find(name);
                if (!values || !values->isObject()) continue;
                for (const auto& [key, value] : values->members()) {
                    if (const auto* expected = defaults.find(key); expected && expected->type() == value.type()) {
                        config_[name][key] = value;
                    }
                }
            }
        }
        setting("autoPayDelaySeconds") = std::clamp(integer("autoPayDelaySeconds"), 5, 300);
        setting("periodicHours") = std::clamp(integer("periodicHours"), 1, 24);
        setting("periodicLastAttemptEpoch") = std::max(0ll, setting("periodicLastAttemptEpoch").asInteger());
        setting("spawnDelaySeconds") = std::clamp(integer("spawnDelaySeconds"), 0, 300);
        const auto choice = integer("spawnChoice");
        if (choice != 1 && choice != 2) setting("spawnChoice") = 0;
        setting("menuWidth") = std::clamp(setting("menuWidth").asNumber(470), 380.0, 900.0);
        setting("menuHeight") = std::clamp(setting("menuHeight").asNumber(650), 420.0, 1000.0);
        const auto key = integer("paymentHotkey");
        if (std::ranges::find(eligibleKeys, key) == std::end(eligibleKeys)) setting("paymentHotkey") = VK_F2;
        if (integer("menuDesignVersion") != 122) {
            setting("menuWidth") = 980;
            setting("menuHeight") = 760;
            setting("menuDesignVersion") = 122;
        }
        copySpawnName(string("spawnName"));
    }

    void save() {
        const auto result = asi::inicfg::save(config_, configurationPath(), asi::inicfg::Encoding::gameCodePage);
        if (!result) chat("Ошибка сохранения ArizonaAutoTaxes.ini.");
    }

    void logFile(std::string_view text) {
        std::ofstream out(asi::moduleDirectory() / "ArizonaAutoTaxes.log", std::ios::app);
        if (out) out << '[' << date("%H:%M:%S") << "] " << text << '\n';
    }

    void debug(std::string_view text) {
        if (flag("debugMode") || flag("cefDebug")) asi::print("[AutoTaxes] {}", text);
        if (flag("cefDebug")) logFile(text);
    }

    void cefLog(std::string_view direction, int subId, std::string_view text, unsigned bytes) {
        if (!flag("cefDebug")) return;
        const auto lower = asi::text::lower(text);
        const bool login = includes(lower, "password") || includes(lower, "token") || includes(lower, "authlogin")
            || includes(lower, "auth.login") || includes(lower, "authorization");
        logFile(std::format("[CEF {}] packet=220 subId={} size={} payload={}", direction, subId, bytes,
            login ? "[hidden login data]" : text));
    }

    void command(std::string_view name, std::function<void()> handler) {
        const auto result = asi::sampRegisterChatCommand(name, [handler = std::move(handler)](std::string_view) {
            handler();
        });
        if (!result) asi::log::warn(result.error().message);
    }

    void connectEvents();
    asi::HookDecision onDialog(Dialog dialog);
    void onMessage(std::string_view text);
    void onDialogAnswer(int id, int button, int item, std::string input);
    void onCefAction(std::string_view action);
    void onCefEvent(std::string_view script);

    void transition(Stage stage, std::string status, Time delay, Time timeout) {
        stage_ = stage;
        const auto p = now();
        due_ = p + delay;
        deadline_ = p + timeout;
        setStatus(std::move(status), Tone::busy);
        debug(std::format("state={}", stageName(stage)));
    }

    void setStatus(std::string status, Tone tone) {
        status_ = std::move(status);
        tone_ = tone;
    }

    void closePhone() {
        if (std::exchange(openedPhone_, false) && connected()) (void)asi::sampSendChat("/phone");
    }

    void finish(Outcome outcome, std::string_view message) {
        if (outcome == Outcome::success || outcome == Outcome::empty) {
            paid_ = true;
            if (flag("periodicAutoPay")) setting("periodicLastAttemptEpoch") = std::time(nullptr);
        }
        closePhone();
        stage_ = Stage::idle;
        menuPausedAt_ = inputPausedAt_ = 0;
        response_.reset();
        result_.reset();
        candidate_.clear();
        confirmed_ = phoneConfirmed_ = learning_ = false;
        if (outcome == Outcome::error) {
            setStatus("Ошибка: " + std::string(message), Tone::error);
        } else {
            setStatus(std::string(message), outcome == Outcome::warning ? Tone::warning : Tone::success);
        }
        config_["history"]["lastResult"] = status_;
        if (outcome == Outcome::success) config_["history"]["lastPayment"] = date("%d.%m.%Y %H:%M:%S");
        debug(std::format("state={} result={}", outcome == Outcome::error ? "ERROR" : "SUCCESS", status_));
        save();
        chat(status_);
    }

    void shiftTimers(Time delay) {
        if (!paying() || delay <= 0) return;
        due_ += delay;
        deadline_ += delay;
        started_ += delay;
        if (response_) response_->at += delay;
    }

    void safetyHold(Time delay, std::string_view reason) {
        const auto t = now();
        const auto until = t + delay;
        const auto base = std::max(t, safetyUntil_);
        shiftTimers(until - base);
        safetyUntil_ = std::max(safetyUntil_, until);
        readySince_ = 0;
        debug(std::format("safety hold {}ms: {}", delay, reason));
    }

    void openMenu(bool open) {
        menuOpen_ = open;
        if (open) needsLayout_ = true;
        else {
            capture_ = false;
            saveMenu_ = true;
        }
        (void)asi::gui::setInputCapture(open);
    }

    void windowMessage(asi::WindowMessage& event) {
        if (event.wparam != VK_ESCAPE || (!menuOpen_ && !escapeBlocked_ && now() >= escapeUntil_)) return;
        if (event.message == WM_KEYDOWN || event.message == WM_SYSKEYDOWN) {
            if (menuOpen_) openMenu(false);
            escapeBlocked_ = true;
            escapeUntil_ = now() + 2000;
            event.consume(true, false);
        }
        if (event.message == WM_KEYUP || event.message == WM_SYSKEYUP) {
            escapeBlocked_ = false;
            escapeUntil_ = now() + 100;
            event.consume(true, false);
        }
    }

    Time periodicRemaining() {
        return std::max<Time>(0, setting("periodicLastAttemptEpoch").asInteger() + integer("periodicHours") * 3600 - std::time(nullptr));
    }

    std::string activitySummary() {
        if (!flag("periodicAutoPay")) return "Проверка активности выключена вместе с расписанием.";
        if (periodicRemaining() > 300) return "Проверка активности начнётся за 5 минут до срока.";
        const auto seconds = std::max<Time>(0, inputIdle_ / 1000);
        return std::format("Последняя активность: {} мин {:02} сек назад", seconds / 60, seconds % 60);
    }

    void tickPeriodicActivity(Time t) {
        if (!flag("enabled") || !flag("periodicAutoPay") || paying()) return;
        const auto epoch = setting("periodicLastAttemptEpoch").asInteger();
        if (epoch <= 0 || epoch > std::time(nullptr)) {
            setting("periodicLastAttemptEpoch") = std::time(nullptr);
            save();
        } else if (periodicRemaining() <= 300) {
            if (t >= pollActivityAt_) {
                pollActivityAt_ = t + 1000;
                LASTINPUTINFO input{sizeof(input)};
                if (GetLastInputInfo(&input)) {
                    const auto idle = static_cast<DWORD>(t) - input.dwTime;
                    lastActivity_ = std::max(lastActivity_, t - idle);
                }
                inputIdle_ = std::max<Time>(0, t - lastActivity_);
            }
            if (periodicRemaining() == 0 && inputIdle_ < 300000) {
                setting("periodicLastAttemptEpoch") = std::time(nullptr);
                periodicRetryAt_ = 0;
                save();
                debug("periodic timer restarted for full interval: activity in last 5 minutes");
                setStatus("Интервал автооплаты начат заново: обнаружена активность", Tone::warning);
            }
        }
    }

    void tickActivityGuard(Time t) {
        if (!activityUntil_) return;
        if (t >= activityUntil_ || !flag("enabled") || !flag("autoPayOnConnect") || sessionUsed_ || paying()) {
            activityUntil_ = 0;
            return;
        }
        const bool typing = asi::sampIsChatInputActive();
        const bool moving = asi::wasKeyPressed('W') || asi::wasKeyPressed('A') || asi::wasKeyPressed('S') || asi::wasKeyPressed('D');
        if (!typing && !moving) return;
        activityUntil_ = 0;
        autoCancelled_ = true;
        sessionUsed_ = true;
        readySince_ = 0;
        setStatus(std::format("Автооплата отменена: вы {} в первые 10 секунд после спавна.",
            typing ? "открыли чат" : "начали движение"), Tone::warning);
        chat(status_);
        chat(std::format("Рекомендация: нажмите {} для быстрой оплаты налогов.", hotkeyName(integer("paymentHotkey"))));
        debug("auto payment cancelled by player activity during 10-second spawn guard");
    }

    void tickHotkey() {
        if (capture_) {
            if (!menuOpen_ || asi::wasKeyPressed(VK_ESCAPE)) {
                capture_ = false;
                return;
            }
            if (!inputReady()) return;
            const auto key = std::ranges::find_if(eligibleKeys, [](int key) { return asi::wasKeyPressed(key); });
            if (key == std::end(eligibleKeys)) return;
            setting("paymentHotkey") = *key;
            capture_ = false;
            save();
        } else if (inputReady() && asi::wasKeyPressed(integer("paymentHotkey"))) {
            if (paying()) chat("Оплата уже выполняется");
            else requested_ = Request::fast;
        }
    }

    void resetSession() {
        sessionReset_ = false;
        cefSpawn_.reset();
        spawnPoints_.clear();
        banners_.clear();
        openedPhone_ = false;
        if (paying()) finish(Outcome::error, "Соединение с сервером изменилось");
        sessionUsed_ = paid_ = autoCancelled_ = false;
        readySince_ = activityUntil_ = firstSpawn_ = settledAt_ = 0;
        spawnDialog_.reset();
        spawnAttempt_.reset();
        spawnSelected_ = watchdogUsed_ = spawnSending_ = false;
        releaseEnter();
        enterUsed_ = false;
        phoneConfirmed_ = learning_ = false;
        candidate_.clear();
        backgroundAt_ = inputPausedAt_ = safetyUntil_ = 0;
    }

    bool startPayment(Request request);
    void tickPayment(Time t);
    bool tickBanner(Time t);
    void tick();

    SpawnMode spawnMode() {
        const auto mode = string("spawnMode");
        if (mode == "cef") return SpawnMode::cef;
        if (mode == "dialog") return SpawnMode::dialog;
        return SpawnMode::automatic;
    }

    std::string spawnName() {
        const auto custom = string("spawnName");
        return custom.empty() ? spawnOptions[integer("spawnChoice")] : custom;
    }

    void rememberSpawn(Dialog dialog, bool native);
    bool tickNativeSpawn(Time t);
    bool tickCefSpawn(Time t);
    bool tickSpawnEnter(Time t);
    bool tickSpawnAttempt(Time t, const std::optional<Dialog>& live, bool liveSpawn, bool native);
    void finishSpawn(Time t, bool fromCef);
    void releaseEnter() {
        if (std::exchange(releaseEnterAt_, 0)) keybd_event(VK_RETURN, 28, KEYEVENTF_KEYUP, 0);
    }

    void drawPrimary(float scale);
    void drawAutomation(float scale);
    void drawSpawn(float scale);
    void drawDiagnostics(float scale);
    void loadFonts();
    bool drawCheck(const char* label, std::string_view name);
    bool drawInt(const char* label, std::string_view name, int min, int max, int step, int fastStep);
    void copySpawnName(std::string_view name);

    Value config_ = defaults();
    bool menuOpen_ = false;
    bool capture_ = false;
    bool relearnRequested_ = false;
    bool saveMenu_ = false;
    bool needsLayout_ = true;
    bool escapeBlocked_ = false;
    Time escapeUntil_ = 0;
    int page_ = 0;
    int screenWidth_ = 0;
    int screenHeight_ = 0;
    std::array<char, 256> spawnName_{};
    ImFont* bodyFont_ = nullptr;
    ImFont* titleFont_ = nullptr;
    ImFont* heroFont_ = nullptr;

    Stage stage_ = Stage::idle;
    Tone tone_ = Tone::idle;
    std::string status_ = "Ожидание";
    std::optional<Request> requested_;
    Request source_ = Request::manual;
    std::optional<std::string> cancel_;
    std::optional<DialogResponse> response_;
    std::optional<ResultMessage> result_;
    Time due_ = 0;
    Time deadline_ = 0;
    Time started_ = 0;
    Time backgroundAt_ = 0;
    Time safetyUntil_ = 0;
    Time menuPausedAt_ = 0;
    Time inputPausedAt_ = 0;
    Time resumeAt_ = 0;
    bool phoneConfirmed_ = false;
    bool openedPhone_ = false;
    bool confirmed_ = false;
    bool learning_ = false;
    std::string candidate_;

    std::deque<std::string_view> banners_;
    std::map<std::string_view, Time> bannerLast_;
    Time bannerNextAt_ = 0;
    int bannerFailures_ = 0;

    bool sessionReset_ = false;
    bool connected_ = false;
    bool sessionUsed_ = false;
    bool autoCancelled_ = false;
    bool paid_ = false;
    Time readySince_ = 0;
    Time firstSpawn_ = 0;
    Time activityUntil_ = 0;
    Time periodicRetryAt_ = 0;
    Time lastActivity_ = now();
    Time pollActivityAt_ = 0;
    Time inputIdle_ = 0;

    std::vector<SpawnPoint> spawnPoints_;
    std::optional<CefSpawn> cefSpawn_;
    std::optional<SpawnDialog> spawnDialog_;
    std::optional<SpawnAttempt> spawnAttempt_;
    bool cefSending_ = false;
    bool spawnSending_ = false;
    bool spawnSelected_ = false;
    bool watchdogUsed_ = false;
    bool enterUsed_ = false;
    Time settledAt_ = 0;
    Time releaseEnterAt_ = 0;
};

void Taxes::connectEvents() {
    asi::gui::onInitialize([this] {
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        io.MouseDrawCursor = false;
        loadFonts();
    });
    asi::gui::onFrame([this] { draw(); });
    asi::onWindowMessage([this](auto& event) { windowMessage(event); });
    asi::onExitScript([this](bool quit) {
        releaseEnter();
        save();
        if (!quit) closePhone();
    });

    asi::net::onReceiveRpc(61, [this](asi::net::NetMessage& message) {
        auto dialog = readDialog(message.payload());
        return dialog ? onDialog(std::move(*dialog)) : asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(93, [this](asi::net::NetMessage& message) {
        auto packet = message.payload();
        if (!packet.ignoreBits(32)) return asi::HookDecision::pass;
        const auto length = packet.readUInt32();
        if (length && *length <= packet.unreadBits() / 8) {
            if (const auto text = packet.readBytesAsString(*length)) onMessage(*text);
        }
        return asi::HookDecision::pass;
    });
    asi::net::onSendRpc(60, [this](asi::net::NetMessage& message) {
        auto packet = message.payload();
        const auto id = packet.readUInt16();
        const auto button = packet.readUInt8();
        const auto item = packet.readInt16();
        const auto length = packet.readUInt8();
        if (id && button && item && length) {
            if (auto text = packet.readBytesAsString(*length)) onDialogAnswer(*id, *button, *item, utf8(*text));
        }
        return asi::HookDecision::pass;
    });
    for (const int rpc : {12, 13}) {
        asi::net::onReceiveRpc(rpc, [this](asi::net::NetMessage&) {
            if (cefSpawn_ && cefSpawn_->sentAt) cefSpawn_->serverPosition = true;
            return asi::HookDecision::pass;
        });
    }
    asi::net::onReceiveRpc(15, [this](asi::net::NetMessage& message) {
        if (cefSpawn_ && cefSpawn_->sentAt) {
            const auto active = message.payload().readUInt8();
            if (active) cefSpawn_->serverControl = *active != 0;
        }
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(139, [this](asi::net::NetMessage&) {
        sessionReset_ = true;
        return asi::HookDecision::pass;
    });
    for (const int id : {32, 33}) {
        asi::net::onReceivePacket(id, [this](asi::net::NetMessage&) {
            sessionReset_ = true;
            return asi::HookDecision::pass;
        });
    }
    asi::net::onSendPacket(cefPacket, [this](asi::net::NetMessage& message) {
        auto packet = message.payload();
        auto action = readCefAction(packet);
        if (flag("cefDebug")) {
            auto sub = packet.readUInt8();
            if (sub && *sub == cefPacket) sub = packet.readUInt8();
            cefLog("SEND", sub.value_or(0), action ? *action : printableText(message.payload()), message.payload().bytesUsed());
        }
        if (action) onCefAction(*action);
        return asi::HookDecision::pass;
    });
    for (const int id : {239, cefPacket}) {
        asi::net::onReceivePacket(id, [this](asi::net::NetMessage& message) {
            auto packet = message.payload();
            if (auto script = readCefEvent(message.id(), packet)) onCefEvent(*script);
            if (message.id() == cefPacket && flag("cefDebug")) {
                auto sub = packet.readUInt8();
                if (sub && *sub == cefPacket) sub = packet.readUInt8();
                cefLog("RECV", sub.value_or(0), printableText(message.payload()), message.payload().bytesUsed());
            }
            return asi::HookDecision::pass;
        });
    }
}

void Taxes::rememberSpawn(Dialog dialog, bool native) {
    const auto t = now();
    if (spawnDialog_ && spawnDialog_->dialog.id == dialog.id) {
        auto& pending = *spawnDialog_;
        if (pending.dialog.text != dialog.text || pending.dialog.style != dialog.style) pending.confirmAt = 0;
        pending.dialog.text = std::move(dialog.text);
        pending.dialog.style = dialog.style;
        pending.native |= native;
    } else {
        spawnDialog_ = SpawnDialog{std::move(dialog), t + integer("spawnDelaySeconds") * 1000, 0, -1, 0, native};
    }
    readySince_ = 0;
}

asi::HookDecision Taxes::onDialog(Dialog dialog) {
    using asi::HookDecision;
    debug(std::format("dialog={} style={} title={} b1={} b2={} state={}", dialog.id, dialog.style,
        dialog.title, dialog.accept, dialog.cancel, stageName(stage_)));
    if (isSpawnDialog(dialog)) {
        const bool suppressed = flag("enabled") && flag("autoSelectSpawn") && spawnMode() != SpawnMode::cef
            && integer("spawnDelaySeconds") <= 2 && findSpawnItem(dialog, spawnName()).has_value();
        rememberSpawn(std::move(dialog), false);
        if (suppressed) {
            spawnDialog_->suppressed = true;
            return HookDecision::block;
        }
        return HookDecision::pass;
    }

    spawnDialog_.reset();
    if (!paying() || !flag("enabled") || stage_ == Stage::openingPhone || stage_ == Stage::waitingPhone
        || stage_ == Stage::learning) return HookDecision::pass;

    if (auto response = resultMessage(normalize(dialog.text), confirmed_)) {
        result_ = std::move(*response);
        return HookDecision::block;
    }
    if (stage_ == Stage::openingBank || stage_ == Stage::waitingBank) {
        if (const auto index = findTaxesItem(dialog)) {
            if (learning_ && !candidate_.empty()) {
                setting("bankCefPayload") = candidate_;
                learning_ = false;
                chat("CEF Банка сохранён: " + candidate_);
                save();
            }
            response_ = DialogResponse{dialog.id, *index, ResultKind::item, now() + (fast() ? 80 : 200)};
            return HookDecision::block;
        }
    }
    if (stage_ == Stage::waitingConfirm && isPaymentConfirmation(dialog)) {
        response_ = DialogResponse{dialog.id, 0, ResultKind::confirm, now() + (fast() ? 80 : 250)};
        return HookDecision::block;
    }
    if (dialog.id != 65535) {
        response_.reset();
        result_ = ResultMessage{Outcome::error, "Появился посторонний или неизвестный диалог"};
    }
    return HookDecision::pass;
}

void Taxes::onMessage(std::string_view text) {
    const auto message = normalize(text);
    if (includes(message, "вы выбрали место спавна")) {
        if (cefSpawn_) cefSpawn_->acknowledged = true;
        if (spawnAttempt_) {
            spawnAttempt_->responseSeen = true;
            spawnAttempt_->acknowledged = true;
            debug("spawn server acknowledgement received");
        }
    }
    if (includes(message, "простояли") && includes(message, "afk")) {
        safetyHold(10000, "AFK return message");
        setStatus("Пауза скрипта после AFK", Tone::warning);
    }
    if (paying() && flag("enabled") && stage_ != Stage::openingPhone && stage_ != Stage::waitingPhone
        && stage_ != Stage::learning && !includes(message, "]:") && !includes(message, "реклама")
        && !includes(message, "говорит:")) {
        if (auto response = resultMessage(message, confirmed_)) result_ = std::move(*response);
    }
}

void Taxes::onDialogAnswer(int id, int button, int item, std::string input) {
    if (spawnAttempt_ && spawnAttempt_->id == id) {
        if (button == 1 && item == spawnAttempt_->item) {
            spawnAttempt_->responseSeen = true;
        } else if (!spawnSending_) {
            spawnAttempt_->responseSeen = true;
            spawnAttempt_->automatic = false;
            spawnAttempt_->item = item;
            spawnAttempt_->input = std::move(input);
        }
    } else if (spawnDialog_ && spawnDialog_->dialog.id == id) {
        spawnAttempt_ = SpawnAttempt{id, item, std::move(input), {}, now(), 0, false, true};
        spawnSelected_ = true;
    }
    if (spawnDialog_ || spawnAttempt_) readySince_ = 0;
}

void Taxes::onCefEvent(std::string_view script) {
    auto spawnPoints = readSpawnPoints(script);
    if (!spawnPoints.empty() && (!cefSpawn_ || spawnPoints != spawnPoints_)) {
        spawnPoints_ = std::move(spawnPoints);
        cefSpawn_ = CefSpawn{now() + integer("spawnDelaySeconds") * 1000};
        spawnDialog_.reset();
        spawnAttempt_.reset();
        readySince_ = 0;
        spawnSelected_ = false;
        debug(std::format("CEF spawn received: {} points", spawnPoints_.size()));
    }
    if (const auto command = bannerCommand(script)) {
        if (std::ranges::find(banners_, *command) == banners_.end()) banners_.push_back(*command);
    }
}

void Taxes::onCefAction(std::string_view action) {
    if (action.starts_with("authSpawn|") && cefSpawn_ && !cefSending_) {
        cefSpawn_->sentAt = now();
        cefSpawn_->tries = 2;
    }
    if (stage_ == Stage::waitingPhone && action == phoneOpen) {
        phoneConfirmed_ = true;
        debug("phone CEF confirmed");
    } else if (stage_ == Stage::learning && learning_ && validBankAction(action)) {
        candidate_ = action;
        debug("bank CEF candidate=" + candidate_);
        transition(Stage::waitingBank, "Проверяю диалог банка...", 0, 10000);
        chat("CEF кандидат: " + candidate_ + ". Проверяю, что это Банк...");
    }
}

bool Taxes::startPayment(Request request) {
    if (paying()) {
        chat("Оплата уже выполняется");
        return false;
    }
    if (!flag("enabled")) {
        chat("Скрипт выключен. Включите его в /tax.");
        return false;
    }
    if (cefSpawn_ || spawnDialog_ || spawnAttempt_ || now() < settledAt_) {
        chat("Сначала завершите выбор спавна.");
        return false;
    }
    if (!spawned()) {
        chat("Сначала войдите на сервер и дождитесь спавна.");
        return false;
    }
    if (!inputReady() || asi::sampIsDialogActive()) {
        chat("Закройте чат, диалог или паузу и вернитесь в окно GTA.");
        return false;
    }

    const bool knownBank = validBankAction(string("bankCefPayload"));
    if ((request == Request::automatic || request == Request::periodic) && !knownBank) {
        setStatus(std::format("Нужно один раз изучить CEF банка. Нажмите {}.",
            hotkeyName(integer("paymentHotkey"))), Tone::warning);
        chat(status_);
        return false;
    }

    source_ = request;
    if (menuOpen_) openMenu(false);
    sessionUsed_ = true;
    confirmed_ = phoneConfirmed_ = openedPhone_ = false;
    response_.reset();
    result_.reset();
    learning_ = request == Request::learn || !knownBank;
    candidate_.clear();
    started_ = now();
    if (flag("closeBanners")) banners_.assign(std::begin(bannerActions), std::end(bannerActions));
    transition(Stage::clearing, "Подготавливаю интерфейс...", fast() ? 50 : 150, 6000);
    if (learning_) {
        chat("Режим обучения CEF: после открытия телефона один раз нажмите приложение Банк вручную.");
    } else {
        chat(fast() ? std::format("Быстрая оплата по {}...", hotkeyName(integer("paymentHotkey"))) : "Начинаю автооплату налогов...");
    }
    return true;
}

bool Taxes::tickBanner(Time t) {
    if (!flag("closeBanners") || banners_.empty() || !flag("enabled") || !inputReady() || !connected() || menuOpen_) return false;
    if (t < bannerNextAt_) return true;

    const auto action = banners_.front();
    const auto last = bannerLast_.find(action);
    if (last != bannerLast_.end() && t - last->second < 2000) {
        bannerNextAt_ = last->second + 2000;
        return true;
    }
    const auto result = sendCefAction(action);
    if (!result) {
        ++bannerFailures_;
        bannerNextAt_ = t + 500;
        debug(std::format("banner close {} failed: {}", action, result.error().message));
        if (bannerFailures_ >= 2) {
            banners_.clear();
            if (paying()) finish(Outcome::error, "Не удалось закрыть CEF баннер: " + std::string(action));
        }
        return true;
    }
    cefLog("EMIT", cefSend, action, static_cast<unsigned>(action.size()) + 8);
    debug(std::format("banner close {} ok=true", action));
    bannerLast_[action] = t;
    banners_.pop_front();
    bannerFailures_ = 0;
    bannerNextAt_ = t + 200;
    return true;
}

void Taxes::tickPayment(Time t) {
    if (!paying()) return;
    if (!flag("enabled")) {
        finish(Outcome::error, "Остановлено: скрипт выключен");
        return;
    }
    if (!spawned()) {
        finish(Outcome::error, "Соединение потеряно или игрок не заспавнен");
        return;
    }
    if (t < safetyUntil_) return;
    if (!inputReady()) {
        if (!inputPausedAt_) inputPausedAt_ = t;
        return;
    }
    if (inputPausedAt_) {
        shiftTimers(t - std::exchange(inputPausedAt_, 0));
        resumeAt_ = std::max(resumeAt_, t + 300);
        return;
    }
    if (menuOpen_) {
        if (!menuPausedAt_) menuPausedAt_ = t;
        if (t - menuPausedAt_ < 10000) return;
        openMenu(false);
    }
    if (menuPausedAt_) {
        const auto delay = t - std::exchange(menuPausedAt_, 0);
        due_ += delay;
        deadline_ += delay;
        started_ += delay;
        if (response_) response_->at = std::max(response_->at, t + 300);
        resumeAt_ = t + 300;
        return;
    }
    if (t < resumeAt_) return;
    if (result_) {
        if (confirmed_ && result_->outcome != Outcome::error && t < due_) return;
        const auto result = *result_;
        finish(result.outcome, result.text);
        return;
    }
    if (t - started_ > 45000) {
        finish(Outcome::error, "Превышено общее время оплаты");
        return;
    }
    if (tickBanner(t)) return;
    if (response_) {
        if (t < response_->at) return;
        const auto response = *std::exchange(response_, std::nullopt);
        const auto item = response.kind == ResultKind::item;
        debug(std::format("response id={} button=1 item={}", response.id, response.item));
        if (item) transition(Stage::waitingConfirm, "Ожидаю подтверждение оплаты...", 0, 9000);
        else {
            confirmed_ = true;
            transition(Stage::confirming, "Подтверждаю оплату...", 1200, 9000);
        }
        (void)asi::sampSendDialogResponse(response.id, 1, response.item, item ? "Оплата всех налогов" : "");
        return;
    }
    if (t >= deadline_) {
        if (stage_ == Stage::confirming) {
            finish(Outcome::warning, "Подтверждение отправлено; сервер не подтвердил результат");
        } else if (stage_ == Stage::learning) {
            finish(Outcome::error, std::format("Не получил CEF приложения Банк. Нажмите {} и повторите.", hotkeyName(integer("paymentHotkey"))));
        } else if (stage_ == Stage::waitingBank && !candidate_.empty()) {
            setting("bankCefPayload") = "";
            finish(Outcome::error, "Перехваченный CEF не открыл Банк; обучение не сохранено.");
        } else {
            finish(Outcome::error, std::format("Таймаут: {}", stageName(stage_)));
        }
        return;
    }
    if (t < due_) return;

    switch (stage_) {
    case Stage::clearing:
        transition(Stage::openingPhone, "Открываю телефон...", 250, 6000);
        break;
    case Stage::openingPhone:
        openedPhone_ = true;
        phoneConfirmed_ = false;
        transition(Stage::waitingPhone, "Ожидаю CEF телефона...", 0, 5000);
        (void)asi::sampSendChat("/phone");
        break;
    case Stage::waitingPhone:
        if (!std::exchange(phoneConfirmed_, false)) return;
        if (learning_) {
            transition(Stage::learning, "Нажмите приложение Банк один раз...", 0, 20000);
            chat("Телефон открыт. Один раз перейдите на нужную вкладку и нажмите Банк вручную; дальше скрипт сделает всё сам.");
        } else {
            transition(Stage::openingBank, "Открываю Банк через CEF...", fast() ? 80 : 200, 4000);
        }
        break;
    case Stage::openingBank:
        if (const auto action = string("bankCefPayload"); !action.empty()) {
            const auto result = sendCefAction(action);
            if (result) {
                cefLog("EMIT", cefSend, action, static_cast<unsigned>(action.size()) + 8);
                transition(Stage::waitingBank, "Ожидаю диалог Банка...", 0, 10000);
            } else {
                finish(Outcome::error, "CEF Bank: " + result.error().message);
            }
        } else {
            finish(Outcome::error, "CEF Bank: invalid CEF payload");
        }
        break;
    default:
        break;
    }
}

void Taxes::finishSpawn(Time t, bool fromCef) {
    const bool automatic = fromCef || (spawnAttempt_ && spawnAttempt_->automatic);
    cefSpawn_.reset();
    spawnDialog_.reset();
    spawnAttempt_.reset();
    spawnSelected_ = true;
    settledAt_ = t + 2000;
    readySince_ = 0;
    if (automatic && !autoCancelled_ && !paid_) sessionUsed_ = false;
    setStatus(fromCef ? "CEF: выбор места спавна подтверждён"
        : "Место спавна выбрано; ожидаю готовность игрока", Tone::busy);
    if (!fromCef) debug("spawn selection completed: response observed and dialog gone");
}

bool Taxes::tickCefSpawn(Time t) {
    if (!cefSpawn_) return false;
    auto& spawn = *cefSpawn_;
    readySince_ = 0;
    if ((spawn.acknowledged || (spawn.serverPosition && spawn.serverControl)) && spawned()) {
        finishSpawn(t, true);
        return true;
    }
    if (paying()) finish(Outcome::error, "Открыто меню CEF спавна");
    if (!flag("enabled") || !flag("autoSelectSpawn") || spawnMode() == SpawnMode::dialog) {
        setStatus("Ожидаю ручной выбор CEF спавна", Tone::warning);
        return true;
    }
    if (!inputReady() || menuOpen_ || asi::sampIsDialogActive()) return true;
    if (spawn.sentAt) {
        if (t - spawn.sentAt < 10000) {
            setStatus("Ожидаю подтверждение CEF спавна...", Tone::busy);
            return true;
        }
        if (spawn.tries >= 2 || !firstSpawn_ || t - firstSpawn_ < 120000) {
            setStatus("CEF спавн не подтверждён; телефон ожидает закрытия меню", Tone::warning);
            return true;
        }
    }
    if (t < spawn.at) return true;

    const auto wanted = normalize(spawnName());
    const auto point = std::ranges::find_if(spawnPoints_, [&](const auto& current) { return normalize(current.name) == wanted; });
    if (point == spawnPoints_.end()) {
        setStatus("Выбранное место отсутствует в CEF списке; выберите другое в /tax", Tone::warning);
        return true;
    }
    ++spawn.tries;
    spawn.sentAt = t;
    cefSending_ = true;
    const auto result = sendCefAction("authSpawn|" + point->id, true);
    cefSending_ = false;
    debug(std::format("CEF spawn id={} name={} sent={}", point->id, point->name, result.ok()));
    if (!result) setStatus("Ошибка отправки CEF спавна: " + result.error().message, Tone::error);
    return true;
}

bool Taxes::tickSpawnAttempt(Time t, const std::optional<Dialog>& live, bool liveSpawn, bool native) {
    if (!spawnAttempt_) return false;
    auto& attempt = *spawnAttempt_;
    const int liveId = native ? live->id : spawnDialog_ ? spawnDialog_->dialog.id : -1;
    if ((liveSpawn && liveId != attempt.id) || (native && !attempt.text.empty() && live->text != attempt.text)) {
        spawnAttempt_.reset();
        return false;
    }
    if (live && !liveSpawn) {
        spawnAttempt_.reset();
        spawnDialog_.reset();
        return false;
    }
    if (!flag("enabled") || !inputReady() || menuOpen_) return true;

    if (attempt.automatic && !attempt.responseSeen && !attempt.fallbackSent && t - attempt.sentAt >= 300) {
        attempt.fallbackSent = true;
        spawnSending_ = true;
        const auto result = asi::sampSendDialogResponse(attempt.id, 1, attempt.item, attempt.input);
        spawnSending_ = false;
        debug(std::format("spawn explicit response id={} item={} ok={}", attempt.id, attempt.item, result.ok()));
    }
    if (attempt.responseSeen && !native && (attempt.native || attempt.acknowledged || attempt.suppressed || !attempt.automatic)) {
        if (!attempt.goneAt) attempt.goneAt = t;
        if (t - attempt.goneAt >= 500) finishSpawn(t, false);
        return true;
    }
    if (liveSpawn) attempt.goneAt = 0;
    if (t - attempt.sentAt < 8000) {
        setStatus("Проверяю закрытие меню спавна...", Tone::busy);
        return true;
    }
    spawnAttempt_.reset();
    if (!liveSpawn) {
        spawnDialog_.reset();
        readySince_ = 0;
        settledAt_ = t + 2000;
        debug("spawn dialog gone but response not confirmed; no blind retry");
        return true;
    }
    setStatus("Меню спавна осталось открытым; ожидаю контроль 120 секунд", Tone::warning);
    return false;
}

bool Taxes::tickNativeSpawn(Time t) {
    if (!connected()) return false;
    if (spawnDialog_ && spawnDialog_->suppressed && (!flag("enabled") || !flag("autoSelectSpawn")
        || spawnMode() == SpawnMode::cef || !findSpawnItem(spawnDialog_->dialog, spawnName()))) {
        const auto& dialog = spawnDialog_->dialog;
        (void)asi::sampShowDialog(dialog.id, dialog.title, dialog.text, dialog.accept, dialog.cancel,
            static_cast<asi::samp::DialogStyle>(dialog.style));
        spawnDialog_->suppressed = false;
        spawnDialog_->native = true;
    }

    auto live = liveDialog();
    const bool native = live && isSpawnDialog(*live);
    if (native) rememberSpawn(*live, true);
    const bool liveSpawn = native || (!live && spawnDialog_ && !spawnDialog_->native);
    if (tickSpawnAttempt(t, live, liveSpawn, native)) return true;
    if (!liveSpawn) {
        if (spawnDialog_) {
            spawnDialog_.reset();
            readySince_ = 0;
            settledAt_ = t + 2000;
        }
        return t < settledAt_;
    }

    readySince_ = 0;
    if (paying()) finish(Outcome::error, "Оплата приостановлена: открыто меню спавна");
    const bool watchdog = firstSpawn_ && t - firstSpawn_ >= 120000 && !paid_ && !watchdogUsed_;
    if (!flag("enabled") || !flag("autoSelectSpawn") || spawnMode() == SpawnMode::cef) {
        setStatus("Ожидаю ручной выбор места спавна", Tone::warning);
        return true;
    }
    if (paid_) return true;
    if (!watchdog && (spawnSelected_ || t < spawnDialog_->at)) {
        setStatus("Ожидаю выбор места спавна", Tone::warning);
        return true;
    }
    if (watchdogUsed_ && spawnSelected_) {
        setStatus("Меню спавна не закрылось после повторной попытки; выберите вручную", Tone::warning);
        return true;
    }
    const auto name = spawnName();
    const auto item = findSpawnItem(spawnDialog_->dialog, name);
    if (!item) {
        setStatus(std::format("Место «{}» отсутствует; выберите вручную", name), Tone::warning);
        return true;
    }
    if (!inputReady() || menuOpen_) return true;
    auto& pending = *spawnDialog_;
    if (!native) {
        if (watchdog) {
            watchdogUsed_ = true;
            chat("Прошло 2 минуты: повторяю ответ полученному меню спавна через RPC.");
        }
        spawnAttempt_ = SpawnAttempt{pending.dialog.id, item->index, item->text, pending.dialog.text, t, 0,
            true, false, false, true, false, pending.suppressed};
        spawnSelected_ = true;
        spawnSending_ = true;
        const auto result = asi::sampSendDialogResponse(pending.dialog.id, 1, item->index, item->text);
        spawnSending_ = false;
        debug(std::format("spawn CEF-backed RPC id={} item={} ok={}", pending.dialog.id, item->index, result.ok()));
        setStatus("Ожидаю подтверждение выбора спавна от сервера", Tone::busy);
        return true;
    }
    if (pending.selectionFailed) {
        if (!watchdog) return true;
        pending.selectionFailed = false;
        pending.selectionTries = 0;
    }
    if (!pending.confirmAt || pending.selectedItem != item->index) {
        ++pending.selectionTries;
        (void)asi::sampSetCurrentDialogListItem(item->index);
        pending.confirmAt = t + 150;
        pending.selectedItem = item->index;
        return true;
    }
    if (t < pending.confirmAt || !asi::sampIsDialogActive()
        || asi::sampGetCurrentDialogId().value != pending.dialog.id) return true;
    if (asi::sampGetCurrentDialogListItem() != item->index) {
        pending.confirmAt = 0;
        if (pending.selectionTries >= 3) {
            pending.selectionFailed = true;
            spawnSelected_ = true;
            if (watchdog) watchdogUsed_ = true;
            setStatus("SA-MP не применил выбор строки спавна; выберите вручную", Tone::error);
            chat(status_);
        }
        return true;
    }

    if (watchdog) {
        watchdogUsed_ = true;
        chat("Прошло 2 минуты: меню спавна открыто, налоги не оплачены. Повторяю выбор.");
    }
    spawnAttempt_ = SpawnAttempt{pending.dialog.id, item->index, item->text, pending.dialog.text, t, 0,
        true, false, false, false, true};
    spawnSelected_ = true;
    spawnSending_ = true;
    const auto result = asi::sampCloseCurrentDialogWithButton(1);
    spawnSending_ = false;
    debug(std::format("spawn native response id={} item={} watchdog={} ok={}", pending.dialog.id, item->index, watchdog, result.ok()));
    setStatus("Выбираю спавн: " + name, Tone::busy);
    return true;
}

bool Taxes::tickSpawnEnter(Time t) {
    if (!flag("autoSelectSpawn") || enterUsed_ || !firstSpawn_ || t - firstSpawn_ < 150000
        || !flag("enabled") || paid_ || paying() || !spawned()
        || !inputReady() || menuOpen_ || t < safetyUntil_) return false;
    const auto dialog = liveDialog();
    if (dialog && !isSpawnDialog(*dialog)) return false;
    if (!cefSpawn_ && !spawnDialog_ && !dialog) return false;

    enterUsed_ = true;
    releaseEnterAt_ = t + 80;
    keybd_event(VK_RETURN, 28, 0, 0);
    readySince_ = 0;
    setStatus("150 секунд без оплаты: нажимаю Enter для меню спавна", Tone::warning);
    chat(status_);
    debug("spawn recovery: physical Enter down at 150 seconds or later");
    return true;
}

void Taxes::tick() {
    const auto t = now();
    const bool connectedNow = connected();
    tickPeriodicActivity(t);
    if (releaseEnterAt_) {
        if (t >= releaseEnterAt_ || !flag("enabled") || !connectedNow || !gameWindow()) releaseEnter();
        return;
    }
    if (std::exchange(saveMenu_, false)) save();
    if (sessionReset_ || (connected_ && !connectedNow)) resetSession();
    connected_ = connectedNow;
    if (auto cancel = std::exchange(cancel_, std::nullopt); cancel && paying()) finish(Outcome::error, *cancel);
    if (!firstSpawn_ && spawned()) {
        firstSpawn_ = t;
        if (flag("enabled") && flag("autoPayOnConnect") && !sessionUsed_) {
            activityUntil_ = t + 10000;
            debug("10-second post-spawn activity guard started");
        }
    }

    if (!gameWindow()) {
        readySince_ = 0;
        if (!backgroundAt_) {
            backgroundAt_ = t;
            debug("automation suspended: GTA window is not foreground");
        }
        return;
    }
    if (backgroundAt_) {
        shiftTimers(t - std::exchange(backgroundAt_, 0));
        safetyHold(10000, "GTA returned to foreground");
        setStatus("Пауза автоматики после возврата в GTA", Tone::warning);
        return;
    }
    if (t < safetyUntil_) {
        readySince_ = 0;
        return;
    }
    tickActivityGuard(t);
    tickHotkey();
    if (tickSpawnEnter(t)) return;
    if (tickCefSpawn(t) || tickNativeSpawn(t)) {
        if (std::exchange(requested_, std::nullopt)) chat("Сначала завершите выбор спавна.");
        return;
    }
    if (std::exchange(relearnRequested_, false)) requested_ = Request::learn;
    if (const auto request = std::exchange(requested_, std::nullopt)) startPayment(*request);
    tickPayment(t);

    if (!spawned() || !inputReady() || asi::sampIsDialogActive() || menuOpen_) {
        readySince_ = 0;
        return;
    }
    if (!readySince_) readySince_ = t;
    if (!flag("enabled") || paying() || activityUntil_) return;
    if (flag("autoPayOnConnect") && !sessionUsed_ && t - readySince_ >= integer("autoPayDelaySeconds") * 1000) {
        sessionUsed_ = true;
        startPayment(Request::automatic);
        return;
    }
    if (!flag("periodicAutoPay") || periodicRemaining() != 0 || t < periodicRetryAt_) return;
    if (!validBankAction(string("bankCefPayload"))) {
        periodicRetryAt_ = t + 60000;
        setStatus("Периодическая оплата ждёт обучения CEF Банка", Tone::warning);
    } else if (startPayment(Request::periodic)) {
        setting("periodicLastAttemptEpoch") = std::time(nullptr);
        save();
    } else {
        periodicRetryAt_ = t + 60000;
    }
}

constexpr ImVec4 background{0.025f, 0.038f, 0.085f, 0.985f};
constexpr ImVec4 panel{0.040f, 0.066f, 0.135f, 0.98f};
constexpr ImVec4 tabIdle{0.045f, 0.065f, 0.135f, 1};
constexpr ImVec4 accent{0.36f, 0.28f, 0.98f, 1};
constexpr ImVec4 blue{0.12f, 0.58f, 1.00f, 1};
constexpr ImVec4 pink{1.00f, 0.28f, 0.55f, 1};
constexpr ImVec4 green{0.26f, 0.94f, 0.57f, 1};
constexpr ImVec4 amber{1.00f, 0.72f, 0.28f, 1};
constexpr ImVec4 red{1.00f, 0.34f, 0.42f, 1};
constexpr ImVec4 textColor{0.95f, 0.97f, 1.00f, 1};
constexpr ImVec4 muted{0.56f, 0.64f, 0.82f, 1};
constexpr ImVec4 border{0.24f, 0.34f, 0.80f, 0.90f};

ImU32 color(ImVec4 value) {
    return ImGui::ColorConvertFloat4ToU32(value);
}

void label(ImVec4 text, std::string_view message) {
    ImGui::TextColored(text, "%.*s", static_cast<int>(message.size()), message.data());
}

void hint(std::string_view message) {
    ImGui::PushStyleColor(ImGuiCol_Text, muted);
    ImGui::TextWrapped("%.*s", static_cast<int>(message.size()), message.data());
    ImGui::PopStyleColor();
}

void applyTheme(ImGuiStyle& style) {
    style.WindowRounding = 11;
    style.ChildRounding = 10;
    style.FrameRounding = 8;
    style.WindowPadding = {15, 13};
    style.FramePadding = {11, 8};
    style.ItemSpacing = {10, 9};
    style.ItemInnerSpacing = {8, 5};
    style.WindowTitleAlign = {0.5f, 0.5f};
    style.ScrollbarSize = 11;
    style.ScrollbarRounding = 6;
    style.GrabRounding = 7;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.FrameBorderSize = 0;
    style.Colors[ImGuiCol_Text] = textColor;
    style.Colors[ImGuiCol_TextDisabled] = muted;
    style.Colors[ImGuiCol_WindowBg] = background;
    style.Colors[ImGuiCol_ChildBg] = panel;
    style.Colors[ImGuiCol_PopupBg] = {0.035f, 0.052f, 0.115f, 1};
    style.Colors[ImGuiCol_Border] = border;
    style.Colors[ImGuiCol_TitleBg] = {0.025f, 0.040f, 0.100f, 1};
    style.Colors[ImGuiCol_TitleBgActive] = {0.035f, 0.055f, 0.145f, 1};
    style.Colors[ImGuiCol_FrameBg] = {0.055f, 0.080f, 0.165f, 1};
    style.Colors[ImGuiCol_FrameBgHovered] = {0.080f, 0.120f, 0.235f, 1};
    style.Colors[ImGuiCol_FrameBgActive] = {0.100f, 0.145f, 0.300f, 1};
    style.Colors[ImGuiCol_Button] = {0.20f, 0.18f, 0.62f, 1};
    style.Colors[ImGuiCol_ButtonHovered] = {0.28f, 0.25f, 0.82f, 1};
    style.Colors[ImGuiCol_ButtonActive] = accent;
    style.Colors[ImGuiCol_Header] = {0.16f, 0.17f, 0.48f, 1};
    style.Colors[ImGuiCol_HeaderHovered] = {0.22f, 0.24f, 0.66f, 1};
    style.Colors[ImGuiCol_HeaderActive] = accent;
    style.Colors[ImGuiCol_CheckMark] = {0.38f, 0.72f, 1, 1};
    style.Colors[ImGuiCol_ScrollbarBg] = {0.020f, 0.030f, 0.075f, 1};
    style.Colors[ImGuiCol_ScrollbarGrab] = {0.17f, 0.22f, 0.52f, 1};
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = accent;
    style.Colors[ImGuiCol_ScrollbarGrabActive] = blue;
    style.Colors[ImGuiCol_Separator] = {0.18f, 0.25f, 0.58f, 0.85f};
    style.Colors[ImGuiCol_ResizeGrip] = {0.27f, 0.38f, 0.90f, 0.55f};
    style.Colors[ImGuiCol_ResizeGripHovered] = blue;
    style.Colors[ImGuiCol_ResizeGripActive] = accent;
}

template <typename Draw>
void card(const char* id, float height, Draw&& draw, ImVec4 bg = panel) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, bg);
    ImGui::PushStyleColor(ImGuiCol_Border, border);
    if (ImGui::BeginChild(id, {-1, height}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) draw();
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
}

std::string timeLabel(Time seconds) {
    return std::format("{:02}:{:02}:{:02}", seconds / 3600, (seconds / 60) % 60, seconds % 60);
}

void logo(float scale) {
    const auto p = ImGui::GetCursorScreenPos();
    auto* list = ImGui::GetWindowDrawList();
    const auto size = 52.0f * scale;
    const auto point = [p, size](float x, float y) { return ImVec2{p.x + size * x, p.y + size * y}; };
    list->AddTriangleFilled(point(0.48f, 0.02f), point(0.92f, 0.82f), point(0.63f, 0.64f), color(pink));
    list->AddTriangleFilled(point(0.36f, 0.34f), point(0.62f, 0.65f), point(0.13f, 0.67f), color(blue));
    list->AddTriangleFilled(point(0.28f, 0.55f), point(0.62f, 0.70f), point(0.08f, 0.82f), color({0.10f, 0.72f, 1, 1}));
    list->AddTriangleFilled(point(0.19f, 0.73f), point(0.62f, 0.77f), point(0.04f, 0.96f), color({0.20f, 0.42f, 1, 1}));
    list->AddLine(point(0.05f, 0.98f), point(0.94f, 0.86f), color({0.50f, 0.30f, 1, 0.70f}), 2 * scale);
    ImGui::Dummy({size, size});
}

void Taxes::loadFonts() {
    const auto fonts = asi::getFolderPath(0x14);
    if (!fonts) return;
    const auto regular = *fonts / (asi::doesFileExist(*fonts / "segoeui.ttf") ? "segoeui.ttf" : "arial.ttf");
    const auto bold = *fonts / "segoeuib.ttf";
    auto* atlas = ImGui::GetIO().Fonts;
    const auto add = [atlas](const auto& path, float size) -> ImFont* {
        if (!asi::doesFileExist(path)) return nullptr;
        const auto text = asi::text::toUtf8(path.u8string());
        return atlas->AddFontFromFileTTF(text.c_str(), size, nullptr, atlas->GetGlyphRangesCyrillic());
    };
    bodyFont_ = add(regular, 16);
    titleFont_ = add(bold, 25);
    heroFont_ = add(bold, 30);
}

bool Taxes::drawCheck(const char* title, std::string_view name) {
    bool value = flag(name);
    if (!ImGui::Checkbox(title, &value)) return false;
    setting(name) = value;
    return true;
}

bool Taxes::drawInt(const char* title, std::string_view name, int min, int max, int step, int fastStep) {
    int value = integer(name);
    if (!ImGui::InputInt(title, &value, step, fastStep)) return false;
    setting(name) = std::clamp(value, min, max);
    return true;
}

void Taxes::copySpawnName(std::string_view name) {
    spawnName_.fill(0);
    auto count = std::min(spawnName_.size() - 1, name.size());
    if (count < name.size()) {
        while (count && (static_cast<unsigned char>(name[count]) & 0xC0) == 0x80) --count;
    }
    std::copy_n(name.begin(), count, spawnName_.begin());
}

void Taxes::drawPrimary(float scale) {
    card("##statusHero", 128 * scale, [this, scale] {
        const auto start = ImGui::GetCursorPos();
        const auto p = ImGui::GetCursorScreenPos();
        const auto radius = 24 * scale;
        const ImVec2 center{p.x + radius + 2 * scale, p.y + radius + 10 * scale};
        const bool enabled = flag("enabled");
        const auto stateColor = enabled ? green : red;
        auto* list = ImGui::GetWindowDrawList();
        list->AddCircleFilled(center, radius, color({stateColor.x, stateColor.y, stateColor.z, 0.12f}), 32);
        list->AddCircleFilled(center, radius * 0.70f, color(stateColor), 32);
        if (enabled) {
            const auto ink = color({0.02f, 0.12f, 0.09f, 1});
            const ImVec2 middle{center.x - radius * 0.05f, center.y + radius * 0.22f};
            list->AddLine({center.x - radius * 0.28f, center.y}, middle, ink, 4 * scale);
            list->AddLine(middle, {center.x + radius * 0.34f, center.y - radius * 0.27f}, ink, 4 * scale);
        }
        ImGui::Dummy({62 * scale, 58 * scale});
        ImGui::SameLine();
        const auto textStart = ImGui::GetCursorPosX();
        ImGui::SetCursorPosY(start.y + 7 * scale);
        if (heroFont_) ImGui::PushFont(heroFont_);
        label(stateColor, enabled ? "Скрипт работает" : "Скрипт выключен");
        if (heroFont_) ImGui::PopFont();
        ImGui::SetCursorPos({textStart, start.y + 47 * scale});
        hint(enabled ? "Готов к автоматической оплате" : "Автоматизация остановлена");

        const auto buttonWidth = 265 * scale;
        ImGui::SetCursorPos({ImGui::GetWindowWidth() - buttonWidth - 18 * scale, start.y + 19 * scale});
        ImGui::PushStyleColor(ImGuiCol_Button, accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.28f, 0.50f, 1, 1});
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, blue);
        if (ImGui::Button(std::format("Заплатить сейчас   {}##payHero", hotkeyName(integer("paymentHotkey"))).c_str(),
                {buttonWidth, 54 * scale})) {
            if (paying()) chat("Оплата уже выполняется");
            else requested_ = Request::manual;
        }
        ImGui::PopStyleColor(3);

        ImGui::SetCursorPos({start.x, start.y + 82 * scale});
        if (drawCheck("Включить скрипт##heroEnabled", "enabled")) {
            if (!flag("enabled")) cancel_ = "Остановлено: скрипт выключен";
            save();
        }
        ImGui::SameLine();
        if (ImGui::Button("Изменить клавишу##heroHotkey")) capture_ = true;
        if (capture_) {
            ImGui::SameLine();
            label(amber, "Нажмите новую клавишу; Escape — отмена");
        }
    }, {0.025f, 0.095f, 0.118f, 0.96f});

    ImGui::Spacing();
    const auto gap = 10 * scale;
    const auto width = (ImGui::GetContentRegionAvail().x - gap) * 0.5f;
    ImGui::PushStyleColor(ImGuiCol_ChildBg, panel);
    ImGui::PushStyleColor(ImGuiCol_Border, border);
    if (ImGui::BeginChild("##lastPayCard", {width, 110 * scale}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar)) {
        label(muted, "Последняя оплата");
        if (titleFont_) ImGui::PushFont(titleFont_);
        ImGui::TextUnformatted(config_["history"]["lastPayment"].asString("-").c_str());
        if (titleFont_) ImGui::PopFont();
        const auto result = config_["history"]["lastResult"].asString("-");
        label(result == "-" ? muted : green, result);
    }
    ImGui::EndChild();
    ImGui::SameLine(0, gap);
    if (ImGui::BeginChild("##nextPayCard", {width, 110 * scale}, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar)) {
        label(muted, "Следующая проверка");
        if (heroFont_) ImGui::PushFont(heroFont_);
        ImGui::TextUnformatted(flag("periodicAutoPay") ? timeLabel(periodicRemaining()).c_str() : "--:--:--");
        if (heroFont_) ImGui::PopFont();
        hint(flag("periodicAutoPay") ? "Периодическая оплата включена" : "Периодическая оплата выключена");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);

    ImGui::Spacing();
    card("##features", 225 * scale, [this, scale] {
        struct Feature {
            const char* title;
            const char* hint;
            int page;
            ImVec4 accent;
        };
        const Feature features[] = {
            {"Автоматическая оплата", "Настроить оплату после входа и по таймеру", 1, blue},
            {"Выбор места спавна", "SA-MP Dialog / CEF и задержка выбора", 2, {0.40f, 0.36f, 1, 1}},
            {"Закрытие мешающих окон", "Автоматическое закрытие известных CEF-баннеров", 1, pink},
            {"Умная проверка активности", "Не вмешивается в игру, если вы недавно были активны", 1, green}
        };
        for (const auto& row : features) {
            ImGui::PushID(row.title);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.045f, 0.070f, 0.145f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.075f, 0.105f, 0.220f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.10f, 0.14f, 0.30f, 1});
            const auto p = ImGui::GetCursorScreenPos();
            const auto rowWidth = ImGui::GetContentRegionAvail().x;
            const auto rowHeight = 43 * scale;
            if (ImGui::Button("##feature", {rowWidth, rowHeight})) page_ = row.page;
            ImGui::PopStyleColor(3);
            auto* list = ImGui::GetWindowDrawList();
            list->AddCircleFilled({p.x + 18 * scale, p.y + rowHeight * 0.5f}, 6 * scale, color(row.accent), 20);
            list->AddText({p.x + 36 * scale, p.y + 7 * scale}, color(textColor), row.title);
            const auto textWidth = ImGui::CalcTextSize(row.hint).x;
            list->AddText({p.x + rowWidth - textWidth - 20 * scale, p.y + 8 * scale}, color(muted), row.hint);
            if (&row != &features[std::size(features) - 1]) ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 3 * scale);
            ImGui::PopID();
        }
    }, {0.030f, 0.048f, 0.105f, 0.98f});
}

void Taxes::drawAutomation(float scale) {
    if (titleFont_) ImGui::PushFont(titleFont_);
    ImGui::TextUnformatted("Автоматизация");
    if (titleFont_) ImGui::PopFont();
    hint("Оплата после входа и по расписанию");
    ImGui::Spacing();
    card("##connect", 162 * scale, [this, scale] {
        label(blue, "ВХОД НА СЕРВЕР");
        if (drawCheck("Оплачивать после входа", "autoPayOnConnect")) save();
        ImGui::SetNextItemWidth(190 * scale);
        if (drawInt("Задержка, секунд", "autoPayDelaySeconds", 5, 300, 1, 5)) {
            readySince_ = 0;
            save();
        }
        hint("Отсчёт начинается только после готовности игрока и завершения выбора спавна.");
    });
    ImGui::Spacing();
    card("##schedule", 225 * scale, [this, scale] {
        label(blue, "РАСПИСАНИЕ");
        if (drawCheck("Периодическая оплата", "periodicAutoPay")) {
            if (flag("periodicAutoPay")) {
                setting("periodicLastAttemptEpoch") = std::time(nullptr);
                periodicRetryAt_ = 0;
            }
            save();
        }
        ImGui::SetNextItemWidth(190 * scale);
        if (drawInt("Интервал, часов", "periodicHours", 1, 24, 1, 1)) {
            setting("periodicLastAttemptEpoch") = std::time(nullptr);
            periodicRetryAt_ = 0;
            save();
        }
        label(flag("periodicAutoPay") ? green : muted,
            "До проверки: " + (flag("periodicAutoPay") ? timeLabel(periodicRemaining()) : "--:--:--"));
        hint("За 5 минут до срока учитывается активность. Если вы играете, запускается новый полный интервал.");
        hint(activitySummary());
    });
    ImGui::Spacing();
    card("##banners", 126 * scale, [this] {
        label(pink, "CEF-БАННЕРЫ");
        if (drawCheck("Закрывать баннеры перед оплатой", "closeBanners")) save();
        hint("Известные окна наград, календаря и безопасности закрываются до открытия банка.");
    });
}

void Taxes::drawSpawn(float scale) {
    if (titleFont_) ImGui::PushFont(titleFont_);
    ImGui::TextUnformatted("Выбор спавна");
    if (titleFont_) ImGui::PopFont();
    hint("Новая CEF-авторизация и обычные SA-MP диалоги");
    ImGui::Spacing();
    card("##spawnControl", 286 * scale, [this, scale] {
        label(blue, "ПРАВИЛО ВХОДА");
        if (drawCheck("Автоматически выбирать спавн", "autoSelectSpawn")) save();
        constexpr const char* modes[] = {"Автоматически", "Диалог SA-MP", "CEF"};
        constexpr const char* modeKeys[] = {"auto", "dialog", "cef"};
        int mode = static_cast<int>(spawnMode());
        ImGui::SetNextItemWidth(-1);
        if (ImGui::Combo("##spawnMode", &mode, modes, static_cast<int>(std::size(modes)))) {
            setting("spawnMode") = modeKeys[mode];
            save();
        }
        hint("Режим: Автоматически / Диалог SA-MP / CEF");
        label(muted, "Желаемое место");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##spawnChoice", spawnName().c_str())) {
            for (std::size_t index = 0; index < std::size(spawnOptions); ++index) {
                const bool selected = string("spawnName").empty() && integer("spawnChoice") == static_cast<int>(index);
                if (ImGui::Selectable(spawnOptions[index], selected)) {
                    setting("spawnChoice") = static_cast<int>(index);
                    setting("spawnName") = "";
                    copySpawnName({});
                    save();
                }
            }
            for (const auto& point : spawnPoints_) {
                ImGui::PushID(point.id.c_str());
                if (ImGui::Selectable(point.name.c_str(), string("spawnName") == point.name)) {
                    setting("spawnName") = point.name;
                    copySpawnName(point.name);
                    save();
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(190 * scale);
        if (drawInt("Ожидание, секунд", "spawnDelaySeconds", 0, 300, 1, 5)) save();
    });
    ImGui::Spacing();
    card("##spawnCustom", 185 * scale, [this] {
        label(blue, "СВОЁ МЕСТО");
        hint("Введите точное название точки из списка сервера. Пустое поле использует выбор выше.");
        ImGui::SetNextItemWidth(-1);
        if (ImGui::InputText("##spawnName", spawnName_.data(), spawnName_.size())) {
            setting("spawnName") = spawnName_.data();
            save();
        }
        hint("CEF-точки автоматически появляются в списке после получения меню от сервера.");
    });
}

void Taxes::drawDiagnostics(float scale) {
    if (titleFont_) ImGui::PushFont(titleFont_);
    ImGui::TextUnformatted("Диагностика");
    if (titleFont_) ImGui::PopFont();
    hint("Обучение банка и журналы событий");
    ImGui::Spacing();
    card("##cefBank", 205 * scale, [this, scale] {
        label(blue, "БАНКОВСКОЕ ПРИЛОЖЕНИЕ");
        const auto payload = string("bankCefPayload");
        const auto known = validBankAction(payload);
        label(known ? green : amber, known ? "CEF банка изучен" : "Требуется обучение CEF");
        if (known) hint(payload);
        else hint(std::format("Нажмите {} и один раз откройте Банк вручную.", hotkeyName(integer("paymentHotkey"))));
        if (ImGui::Button("Переобучить открытие банка", {-1, 38 * scale})) {
            relearnRequested_ = true;
            openMenu(false);
        }
    });
    ImGui::Spacing();
    card("##logs", 190 * scale, [this] {
        label(blue, "ЖУРНАЛЫ");
        if (drawCheck("Подробная отладка", "debugMode")) save();
        if (drawCheck("Записывать CEF-события", "cefDebug")) save();
        ImGui::TextUnformatted(std::format("Состояние: {}", stageName(stage_)).c_str());
        hint("Общий журнал: AsiSDK\nCEF: ArizonaAutoTaxes.log");
    });
}

void Taxes::draw() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    if (!menuOpen_) return;
    const auto screen = asi::getScreenResolution();
    if (screen.width <= 0 || screen.height <= 0) return;
    const auto scale = std::clamp(std::min(screen.width / 1920.0f, screen.height / 1080.0f), 0.78f, 1.30f);
    if (screen.width != screenWidth_ || screen.height != screenHeight_) {
        screenWidth_ = screen.width;
        screenHeight_ = screen.height;
        needsLayout_ = true;
    }
    auto& style = ImGui::GetStyle();
    const auto previousStyle = style;
    applyTheme(style);
    if (bodyFont_) ImGui::PushFont(bodyFont_);

    const ImVec2 bounds{screen.width * 0.96f, screen.height * 0.96f};
    const ImVec2 smallest{std::min(820 * scale, bounds.x), std::min(620 * scale, bounds.y)};
    if (std::exchange(needsLayout_, false)) {
        const auto width = std::clamp(static_cast<float>(setting("menuWidth").asNumber()) * scale, smallest.x, bounds.x);
        const auto height = std::clamp(static_cast<float>(setting("menuHeight").asNumber()) * scale, smallest.y, bounds.y);
        const auto nx = static_cast<float>(setting("menuPosXNorm").asNumber());
        const auto ny = static_cast<float>(setting("menuPosYNorm").asNumber());
        const auto left = nx >= 0 ? nx * screen.width - width * 0.5f : (screen.width - width) * 0.5f;
        const auto top = ny >= 0 ? ny * screen.height - height * 0.5f : (screen.height - height) * 0.5f;
        ImGui::SetNextWindowPos({std::clamp(left, 0.0f, screen.width - width), std::clamp(top, 0.0f, screen.height - height)});
        ImGui::SetNextWindowSize({width, height});
    }
    ImGui::SetNextWindowSizeConstraints(smallest, bounds);
    if (ImGui::Begin("Arizona Auto Taxes 1.2.1###ArizonaAutoTaxes", &menuOpen_,
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings)) {
        card("##brandHeader", 78 * scale, [this, scale] {
            const auto start = ImGui::GetCursorPos();
            logo(scale);
            ImGui::SameLine();
            const auto textLeft = ImGui::GetCursorPosX();
            ImGui::SetCursorPosY(start.y + 5 * scale);
            if (titleFont_) ImGui::PushFont(titleFont_);
            ImGui::TextUnformatted("Arizona Auto Taxes 1.2.1");
            if (titleFont_) ImGui::PopFont();
            ImGui::SetCursorPos({textLeft, start.y + 38 * scale});
            label(muted, "A R I Z O N A   R P   |   P L A Y   Y O U R   S T O R Y");
            const auto right = ImGui::GetWindowWidth() - 205 * scale;
            ImGui::SetCursorPos({std::max(ImGui::GetCursorPosX(), right), start.y + 17 * scale});
            const bool enabled = flag("enabled");
            label(enabled ? green : red, enabled ? "СКРИПТ АКТИВЕН" : "СКРИПТ ВЫКЛЮЧЕН");
            ImGui::SameLine();
            ImGui::TextDisabled("  /tax");
        }, {0.030f, 0.050f, 0.118f, 1});
        ImGui::Spacing();
        constexpr const char* tabs[] = {"Основное", "Автоматизация", "Спавн", "Диагностика"};
        const auto gap = 8 * scale;
        const auto width = std::max(100.0f, (ImGui::GetContentRegionAvail().x - gap * 3) / 4);
        for (int page = 0; page < static_cast<int>(std::size(tabs)); ++page) {
            if (page) ImGui::SameLine(0, gap);
            const bool active = page == page_;
            ImGui::PushStyleColor(ImGuiCol_Button, active ? accent : tabIdle);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4{0.44f, 0.34f, 1, 1} : ImVec4{0.09f, 0.13f, 0.29f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, active ? blue : accent);
            if (ImGui::Button(tabs[page], {width, 45 * scale})) page_ = page;
            ImGui::PopStyleColor(3);
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0, 0, 0, 0});
        if (ImGui::BeginChild("##page", {0, std::max(160.0f, ImGui::GetContentRegionAvail().y - 43 * scale)})) {
            switch (page_) {
            case 0: drawPrimary(scale); break;
            case 1: drawAutomation(scale); break;
            case 2: drawSpawn(scale); break;
            case 3: drawDiagnostics(scale); break;
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Separator();
        const auto tint = tone_ == Tone::error ? red : tone_ == Tone::success ? green
            : tone_ == Tone::busy || tone_ == Tone::warning ? amber : muted;
        label(tint, "Статус: " + status_);

        const auto size = ImGui::GetWindowSize();
        const auto pos = ImGui::GetWindowPos();
        setting("menuPosXNorm") = std::clamp((pos.x + size.x * 0.5f) / screen.width, 0.0f, 1.0f);
        setting("menuPosYNorm") = std::clamp((pos.y + size.y * 0.5f) / screen.height, 0.0f, 1.0f);
        setting("menuWidth") = std::clamp(size.x / scale, 820.0f, 1250.0f);
        setting("menuHeight") = std::clamp(size.y / scale, 620.0f, 1050.0f);
    }
    ImGui::End();
    if (bodyFont_) ImGui::PopFont();
    style = previousStyle;
    if (!menuOpen_) openMenu(false);
    io.MouseDrawCursor = menuOpen_ && asi::isGameWindowForeground();
}

Taxes app;

}
}

ASI_PLUGIN("ArizonaAutoTaxes", "1.2.1") {
    asi::script_author("ALABAI");
    asi::script_description(u8"Оплата налогов через телефон и банк Arizona RP");
    asi::lua_thread::create_in_pause([] { return taxes::app.run(); });
}
