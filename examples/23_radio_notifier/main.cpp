#include "radio_notifier.hpp"

#include <windows.h>
#include <wininet.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <memory>
#include <regex>
#include <sstream>

namespace radio_notifier {
namespace {

constexpr std::int64_t configVersion = 5;
constexpr auto configTag = "{4090FF}[RadioNotifier]{FFFFFF} ";

struct TelegramPoll {
    std::string body;
    std::atomic<bool> complete = false;
};

void say(const std::string& message) {
    if (const auto sent = asi::sampAddChatMessage(message, 0xFFFFFFFF); !sent) asi::print("[RadioNotifier] " + message);
}

std::string asciiLower(std::string value) {
    for (char& ch : value) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return value;
}

std::string urlEncode(std::string_view value) {
    std::string result;
    for (const unsigned char ch : value) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') ||
            ch == '-' || ch == '_' || ch == '.' || ch == '~') result += static_cast<char>(ch);
        else result += std::format("%{:02X}", ch);
    }
    return result;
}

bool validToken(std::string_view token) {
    return !token.empty() && token.find_first_not_of("0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz:_-") == std::string_view::npos;
}

std::string noSpace(std::string text) {
    std::erase_if(text, [](char ch) { return ch == ' ' || ch == '\r' || ch == '\n' || ch == '\t' || ch == '\f' || ch == '\v'; });
    return text;
}

class InternetHandle {
public:
    explicit InternetHandle(HINTERNET value) : value_(value) {}
    ~InternetHandle() { if (value_) InternetCloseHandle(value_); }
    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;

    HINTERNET get() const { return value_; }
    explicit operator bool() const { return value_ != nullptr; }

private:
    HINTERNET value_;
};

std::string request(std::string url) {
    const InternetHandle session(InternetOpenW(L"RadioNotifier", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0));
    if (!session) return {};
    DWORD timeout = 15000;
    InternetSetOptionW(session.get(), INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionW(session.get(), INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    const auto wide = asi::text::widen(url);
    constexpr DWORD options = INTERNET_FLAG_SECURE | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_RELOAD |
                              INTERNET_FLAG_NO_UI | INTERNET_FLAG_NO_AUTO_REDIRECT;
    const InternetHandle response(InternetOpenUrlW(session.get(), wide.c_str(), nullptr, 0, options, 0));
    if (!response) return {};
    std::string output;
    for (;;) {
        std::array<char, 4096> chunk{};
        DWORD received = 0;
        if (!InternetReadFile(response.get(), chunk.data(), static_cast<DWORD>(chunk.size()), &received)) return {};
        if (!received) break;
        if (output.size() + received > 4 * 1024 * 1024) return {};
        output.append(chunk.data(), received);
    }
    return output;
}

std::string textField(asi::net::BitStreamView& stream) {
    const auto size = stream.readUInt8();
    if (!size) return {};
    return stream.readText(*size).value_or(std::string{});
}

std::vector<std::string> readList(const asi::json::Value& value) {
    std::vector<std::string> result;
    if (!value.isArray()) return result;
    for (const auto& entry : value.items()) result.push_back(entry.asString());
    return result;
}

asi::json::Value saveList(const std::vector<std::string>& values) {
    auto result = asi::json::Value::array();
    for (const auto& entry : values) result.push(entry);
    return result;
}

template <std::size_t N>
void writeInput(std::array<char, N>& input, std::string_view value) {
    input.fill('\0');
    std::copy_n(value.data(), std::min(value.size(), N - 1), input.data());
}

}

asi::Task RadioNotifier::run() {
    config_ = asi::moduleDirectory() / "RadioNotifier.json";
    lastActivity_ = std::time(nullptr);
    co_await asi::sampReady();
    load();
    updateKeywords();
    random_.seed(static_cast<std::uint32_t>(std::time(nullptr)));
    asi::print("[RadioNotifier] v1.1 loaded, config version {}", configVersion);

    asi::gui::onInitialize([this] { initializeFont(); });
    asi::gui::onFrame([this] { draw(); });
    asi::onWindowMessage([this](asi::WindowMessage& message) {
        if (message.message == 0x0100 || message.message == 0x0200 || message.message == 0x0201) lastActivity_ = std::time(nullptr);
    });
    for (const int id : {50, 101}) {
        asi::net::onSendRpc(id, [this](asi::net::NetMessage&) {
            lastActivity_ = std::time(nullptr);
            return asi::HookDecision::pass;
        });
    }
    asi::net::onReceiveRpc(93, [this](asi::net::NetMessage& message) {
        serverMessage(message.payload());
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(101, [this](asi::net::NetMessage& message) {
        chatMessage(message.payload());
        return asi::HookDecision::pass;
    });
    asi::net::onReceiveRpc(61, [this](asi::net::NetMessage& message) {
        return spawnDialog(message.payload());
    });
    asi::net::onReceivePacket(239, [this](asi::net::NetMessage& message) {
        spawnPacket(message.payload());
        return asi::HookDecision::pass;
    });
    (void)asi::sampRegisterChatCommand("nt", [this](std::string_view) {
        setOpen(!open_);
    }).ok();
    co_await telegramPolling();
}

void RadioNotifier::load() {
    if (std::ifstream input(config_, std::ios::binary); input) {
        std::string bytes(std::istreambuf_iterator<char>(input), {});
        if (!asi::text::isValidUtf8(bytes)) bytes = asi::text::fromGame(bytes);
        auto data = asi::json::decode(bytes);
        if (data && data->isObject()) {
            saved_ = std::move(*data);
            const auto version = saved_["version"].asInteger(1);
            auto& options = saved_["settings"];
            keywordText_ = options["keywords"].asString(keywordText_);
            nickname_ = options["my_nickname"].asString();
            prefs_.windowNotify = options["win_notify"].asBool(prefs_.windowNotify);
            prefs_.telegramNotify = options["tg_notify"].asBool(prefs_.telegramNotify);
            prefs_.chatNotify = options["chat_notify"].asBool(prefs_.chatNotify);
            prefs_.autoReact = options["auto_quit_afk"].asBool();
            prefs_.afkMinutes = static_cast<int>(options["afk_time"].asInteger(5));
            prefs_.mode = static_cast<int>(options["mode"].asInteger());
            if (const auto* interval = options.find("reconnect_delay"); interval && interval->isNumber()) {
                const double previous = interval->asNumber();
                prefs_.reconnectMinutes = static_cast<int>(version < 3 ? std::max(1.0, std::floor(previous / 60 + 0.5)) : previous);
            }
            prefs_.jitterMin = static_cast<int>(options["jitter_min"].asInteger(20));
            prefs_.jitterMax = static_cast<int>(options["jitter_max"].asInteger(35));
            auto& telegram = saved_["telegram"];
            token_ = telegram["token"].asString();
            chatId_ = telegram["chat_id"].asString();
            telegramOffset_ = telegram["tg_offset"].asInteger(-1);
            auto& spawn = saved_["spawn"];
            prefs_.autoSpawn = spawn["enabled"].asBool();
            priority_ = readList(spawn["priority"]);
            lastPoints_ = readList(spawn["last_spawn_dialog"]);
        } else {
            say(std::string(configTag) + "Конфиг повреждён, используются настройки по умолчанию.");
        }
    } else if (!asi::doesFileExist(config_)) {
        save();
    }
    draft_ = prefs_;
    writeInput(keywordInput_, keywordText_);
    writeInput(nicknameInput_, nickname_);
    writeInput(tokenInput_, token_);
    writeInput(chatIdInput_, chatId_);
}

void RadioNotifier::save() {
    saved_["version"] = static_cast<long long>(configVersion);
    auto& settings = saved_["settings"];
    settings["keywords"] = keywordText_;
    settings["my_nickname"] = nickname_;
    settings["win_notify"] = prefs_.windowNotify;
    settings["tg_notify"] = prefs_.telegramNotify;
    settings["chat_notify"] = prefs_.chatNotify;
    settings["afk_time"] = prefs_.afkMinutes;
    settings["auto_quit_afk"] = prefs_.autoReact;
    settings["mode"] = prefs_.mode;
    settings["reconnect_delay"] = prefs_.reconnectMinutes;
    settings["jitter_min"] = prefs_.jitterMin;
    settings["jitter_max"] = prefs_.jitterMax;
    auto& telegram = saved_["telegram"];
    telegram["token"] = token_;
    telegram["chat_id"] = chatId_;
    telegram["tg_offset"] = static_cast<long long>(telegramOffset_);
    auto& spawn = saved_["spawn"];
    spawn["enabled"] = prefs_.autoSpawn;
    spawn["priority"] = saveList(priority_);
    spawn["last_spawn_dialog"] = saveList(lastPoints_);

    const auto temporary = config_.wstring() + L".tmp";
    std::ofstream output(std::filesystem::path(temporary), std::ios::binary);
    output << asi::text::toGame(asi::json::encode(saved_, {true}));
    output.close();
    if (!output || !MoveFileExW(temporary.c_str(), config_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        say(std::string(configTag) + "Ошибка сохранения конфига.");
    }
}

void RadioNotifier::copyDraft() {
    prefs_ = draft_;
    nickname_ = nicknameInput_.data();
    token_ = tokenInput_.data();
    chatId_ = chatIdInput_.data();
    save();
    updateKeywords();
}

void RadioNotifier::updateKeywords() {
    keywords_.clear();
    std::istringstream input(keywordText_);
    for (std::string word; std::getline(input, word, ',');) {
        const auto start = word.find_first_not_of(" \t\r\n\v\f");
        if (start == std::string::npos) continue;
        const auto end = word.find_last_not_of(" \t\r\n\v\f");
        keywords_.push_back(asciiLower(word.substr(start, end - start + 1)));
    }
}

void RadioNotifier::sendTelegram(std::string_view text, std::string_view emoji) const {
    if (!validToken(token_) || chatId_.empty()) return;
    auto message = std::string(emoji) + ' ' + std::string(text);
    auto url = std::format("https://api.telegram.org/bot{}/sendMessage?chat_id={}&text={}", token_, urlEncode(chatId_), urlEncode(message));
    asi::background::post([url = std::move(url)] { request(url); });
}

asi::Task RadioNotifier::telegramPolling() {
    int failures = 0;
    for (;;) {
        if (prefs_.telegramNotify && validToken(token_)) {
            auto poll = std::make_shared<TelegramPoll>();
            auto url = std::format("https://api.telegram.org/bot{}/getUpdates?offset={}&timeout=10", token_, telegramOffset_);
            asi::background::post([poll, url = std::move(url)] {
                poll->body = request(url);
                poll->complete.store(true, std::memory_order_release);
            });
            for (int waited = 0; waited < 15000 && !poll->complete.load(std::memory_order_acquire); waited += 100) {
                co_await asi::wait(100);
            }
            const auto responseBody = poll->complete.load(std::memory_order_acquire) ? std::string_view(poll->body) : std::string_view{};
            auto parsed = asi::json::decode(responseBody);
            if (!parsed || !(*parsed)["ok"].asBool() || !(*parsed)["result"].isArray()) {
                ++failures;
            } else {
                failures = 0;
                for (auto& update : (*parsed)["result"].items()) {
                    telegramOffset_ = update["update_id"].asInteger() + 1;
                    auto& message = update["message"];
                    const auto command = asciiLower(message["text"].asString());
                    const auto actual = message["chat"]["id"].asInteger();
                    if ((command == "/q" || command == "/quit") && noSpace(chatId_) == std::to_string(actual)) {
                        sendTelegram("Выхожу по команде...", "👋");
                        co_await asi::wait(1000);
                        (void)asi::sampProcessChatInput("/q").ok();
                    }
                }
                save();
            }
        }
        const auto delay = std::min(2000 * (1 << std::min(failures, 5)), 60000);
        co_await asi::wait(delay);
    }
}

int RadioNotifier::reconnectDelay() {
    const double base = prefs_.reconnectMinutes * 60.0;
    const auto least = std::max(0, prefs_.jitterMin);
    const auto most = std::max(least, prefs_.jitterMax);
    const double jitter = std::uniform_real_distribution<>(least, most)(random_) / 100;
    const int sign = std::bernoulli_distribution{}(random_) ? -1 : 1;
    const auto extra = std::uniform_int_distribution<>(-40, 40)(random_);
    return static_cast<int>(std::max(30.0, std::floor(base + sign * (base * jitter) + extra + 0.5)));
}

asi::Task RadioNotifier::react(std::string text, bool afk, bool test) {
    if (prefs_.telegramNotify) sendTelegram("ВНИМАНИЕ В РАЦИИ:\n" + text, "🔔");
    if (prefs_.windowNotify) {
        notification_ = std::move(text);
        showNotification_ = true;
        notificationTime_ = std::time(nullptr);
        MessageBeep(MB_ICONASTERISK);
    }
    if (test || !prefs_.autoReact) co_return;
    if (prefs_.mode == 0) {
        if (afk) {
            if (prefs_.telegramNotify) sendTelegram("Выхожу из игры (/q)...", "🛑");
            co_await asi::wait(1500);
            (void)asi::sampProcessChatInput("/q").ok();
        }
        co_return;
    }

    const int delay = reconnectDelay();
    if (prefs_.telegramNotify) {
        sendTelegram(std::format("Реконнект через {} мин {} сек.", delay / 60, delay % 60), "🔄");
    }
    reconnectAt_ = std::time(nullptr) + delay;
    reconnectPending_ = true;
    asi::print("[RadioNotifier] Реконнект запланирован через {} сек (в {}:{:02})", delay, delay / 60, delay % 60);
    if (!asi::sampDisconnectWithReason(true)) (void)asi::sampProcessChatInput("/q").ok();
    co_await asi::wait(static_cast<std::int64_t>(delay) * 1000);
    reconnectPending_ = false;
    asi::print("[RadioNotifier] Выполняю /rec");
    (void)asi::sampProcessChatInput("/rec").ok();
}

void RadioNotifier::checkMessage(std::string text, bool test, bool requireTag) {
    static const std::regex colors(R"(\{(?:[0-9A-Fa-f]{6}|[0-9A-Fa-f]{8})\})");
    text = std::regex_replace(text, colors, "");
    std::erase_if(text, [](char ch) { return ch == '"' || ch == '\''; });
    if (!test && !nickname_.empty() && text.find(nickname_) != std::string::npos) return;
    if (!test && requireTag && text.find("[R]") == std::string::npos) return;
    const auto lower = asciiLower(text);
    if (!std::ranges::any_of(keywords_, [&](const auto& keyword) { return lower.find(keyword) != std::string::npos; })) return;

    const auto now = std::time(nullptr);
    if (!test && now - lastNotification_ <= 5) return;
    if (!test) lastNotification_ = now;
    const bool afk = now - lastActivity_ > prefs_.afkMinutes * 60;
    asi::lua_thread::create([this](std::string message, bool afk, bool test) {
        return react(std::move(message), afk, test);
    }, std::move(text), afk, test);
}

void RadioNotifier::serverMessage(asi::net::BitStreamView stream) {
    if (!stream.ignoreBits(32)) return;
    const auto size = stream.readUInt32();
    if (!size || *size > stream.unreadBits() / 8) return;
    if (auto text = stream.readText(*size)) checkMessage(std::move(*text), false, true);
}

void RadioNotifier::chatMessage(asi::net::BitStreamView stream) {
    if (!stream.ignoreBits(16)) return;
    auto text = textField(stream);
    if (text.starts_with("[R]")) checkMessage(std::move(text), false, true);
    else if (prefs_.chatNotify) checkMessage(std::move(text), false, false);
}

asi::HookDecision RadioNotifier::spawnDialog(asi::net::BitStreamView stream) {
    using asi::HookDecision;
    const auto id = stream.readUInt16();
    if (!id || !stream.ignoreBits(8)) return HookDecision::pass;
    if (textField(stream).find("Выбор места спавна") == std::string::npos) return HookDecision::pass;
    for (int button = 0; button < 2; ++button) {
        const auto size = stream.readUInt8();
        if (!size || !stream.ignoreBits(8u * *size)) return HookDecision::pass;
    }
    const auto content = stream.decodeString(4096);
    if (!content) return HookDecision::pass;

    static const std::regex spawnLabel(R"(\[\d+\] \{ffffff\}\s*(.+))");
    lastPoints_.clear();
    for (std::string_view remaining(*content); !remaining.empty();) {
        const auto first = remaining.find_first_not_of("\r\n");
        if (first == std::string_view::npos) break;
        const auto last = remaining.find_first_of("\r\n", first);
        const auto row = remaining.substr(first, last - first);
        std::match_results<std::string_view::const_iterator> match;
        remaining.remove_prefix(last == std::string_view::npos ? remaining.size() : last);
        if (!std::regex_search(row.begin(), row.end(), match, spawnLabel)) continue;
        const auto name = match[1].str();
        lastPoints_.push_back(name.find("Сохраненная точка") == std::string::npos ? name : "Сохраненная точка");
    }
    save();
    if (!prefs_.autoSpawn) return HookDecision::pass;
    for (const auto& name : priority_) {
        const auto point = std::ranges::find(lastPoints_, name);
        if (point == lastPoints_.end()) continue;
        (void)asi::sampSendDialogResponse(*id, 1, static_cast<int>(point - lastPoints_.begin()), "").ok();
        return HookDecision::block;
    }
    return HookDecision::pass;
}

void RadioNotifier::spawnPacket(asi::net::BitStreamView stream) {
    const auto bytes = stream.readBytesAsString(stream.unreadBits() / 8);
    if (!bytes) return;
    auto payload = *bytes;
    std::erase_if(payload, [](unsigned char ch) { return ch < 32 || ch == '%'; });
    static const std::regex spawnEvent(R"(window\.executeEvent\('([A-Za-z0-9.]+)',\s*'(.+)'\))");
    std::smatch match;
    if (!std::regex_search(payload, match, spawnEvent) || match[1] != "event.auth.initializeSpawnPoints") return;
    auto encoded = match[2].str();
    if (!asi::text::isValidUtf8(encoded)) encoded = asi::text::fromGame(encoded);
    const auto data = asi::json::decode(encoded);
    if (!data || !data->isArray() || data->items().empty() || !data->items().front().isArray()) return;

    const auto& points = data->items().front().items();
    lastPoints_.clear();
    for (const auto& point : points) {
        if (const auto* spawn = point.find("spawn")) lastPoints_.push_back(spawn->asString());
    }
    save();
    if (!prefs_.autoSpawn) return;
    for (const auto& name : priority_) {
        for (const auto& point : points) {
            const auto* spawn = point.find("spawn");
            const auto* id = point.find("id");
            if (!spawn || !id || spawn->asString() != name || (!id->isString() && !id->isNumber())) continue;

            const auto selection = "authSpawn|" + (id->isString() ? id->asString() : std::format("{}", id->asInteger()));
            asi::BitStream packet;
            if (packet.writeUInt8(220) && packet.writeUInt8(18) &&
                packet.writeUInt32(static_cast<std::uint32_t>(selection.size())) &&
                packet.writeString(selection) && packet.writeUInt32(0)) {
                (void)asi::raknetSendBitStreamEx(packet, 1, 7, 1).ok();
            }
            return;
        }
    }
}

RadioNotifier notifier;

}

ASI_PLUGIN("RadioNotifier", "1.1") {
    asi::script_author("Hole_Digger & AI");
    asi::script_description(u8"Уведомления о рации, Telegram и выбор точки спавна Arizona RP");
    asi::lua_thread::create([] { return radio_notifier::notifier.run(); });
}
