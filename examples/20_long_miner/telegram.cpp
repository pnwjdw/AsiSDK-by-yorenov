#include "miner.hpp"

#include <algorithm>
#include <cctype>
#include <format>

#include <windows.h>
#include <wininet.h>

namespace longminer {
namespace {

struct HttpHandle {
    HINTERNET value = nullptr;
    ~HttpHandle() { if (value) InternetCloseHandle(value); }
};

std::filesystem::path configPath() { return asi::moduleDirectory() / "autominev1.ini"; }

std::string escaped(std::string_view text) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string result;
    result.reserve(text.size());
    for (unsigned char ch : text) {
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
            (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            result += static_cast<char>(ch);
        } else {
            result += '%';
            result += hex[ch >> 4];
            result += hex[ch & 15];
        }
    }
    return result;
}

bool validToken(std::string_view token) {
    return !token.empty() && std::all_of(token.begin(), token.end(), [](unsigned char ch) {
        return ch < 128 && (std::isalnum(ch) || ch == ':' || ch == '_' || ch == '-');
    });
}

std::string request(std::string_view token, std::string_view path) {
    if (!validToken(token)) return {};
    const HttpHandle internet{InternetOpenW(L"LongMiner", INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0)};
    if (!internet.value) return {};
    DWORD timeout = 6000;
    for (const auto option : {INTERNET_OPTION_CONNECT_TIMEOUT, INTERNET_OPTION_RECEIVE_TIMEOUT,
            INTERNET_OPTION_SEND_TIMEOUT}) {
        InternetSetOptionW(internet.value, option, &timeout, sizeof(timeout));
    }
    const auto url = asi::text::widen("https://api.telegram.org/bot" + std::string(token) + std::string(path));
    const HttpHandle response{InternetOpenUrlW(internet.value, url.c_str(), nullptr, 0,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_AUTO_REDIRECT | INTERNET_FLAG_NO_UI, 0)};
    if (!response.value) return {};
    DWORD status = 0, size = sizeof(status);
    if (!HttpQueryInfoW(response.value, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &size, nullptr) ||
        status < 200 || status >= 300) return {};
    constexpr std::size_t maximum = 1024 * 1024;
    std::string result;
    std::array<char, 4096> buffer{};
    DWORD read = 0;
    do {
        if (!InternetReadFile(response.value, buffer.data(), static_cast<DWORD>(buffer.size()), &read) ||
            result.size() + read > maximum) return {};
        result.append(buffer.data(), read);
    } while (read != 0);
    return result;
}

void copy(std::array<char, 256>& buffer, std::string_view text) {
    const auto n = std::min(buffer.size() - 1, text.size());
    std::copy_n(text.begin(), n, buffer.begin());
    buffer[n] = '\0';
}

asi::json::Value data(std::string_view token, std::string_view chat) {
    auto config = asi::json::Value::object();
    config["main"]["token"] = token;
    config["main"]["userId"] = chat;
    return config;
}

bool rightChat(const asi::json::Value& message, std::string_view configured) {
    const auto* chat = message.find("chat");
    if (!chat) return false;
    if (configured.starts_with('@')) {
        const auto* username = chat->find("username");
        return username && asi::text::lower(configured.substr(1)) == asi::text::lower(username->asString());
    }
    const auto* id = chat->find("id");
    return id && std::to_string(id->asInteger()) == configured;
}

}

void Telegram::load() {
    auto config = asi::inicfg::load(data("", ""), configPath());
    if (config) {
        auto& main = (*config)["main"];
        tokenValue_ = main["token"].asString();
        const auto& id = main["userId"];
        chatValue_ = id.isNumber() ? std::to_string(id.asInteger()) : id.asString();
    }
    copy(token, tokenValue_);
    copy(chat, chatValue_);
    std::error_code error;
    if (!std::filesystem::exists(configPath(), error) && !error) {
        (void)asi::inicfg::save(data(tokenValue_, chatValue_), configPath()).ok();
    }
}

void Telegram::save() {
    tokenValue_ = token.data();
    chatValue_ = chat.data();
    ++configVersion_;
    const auto saved = asi::inicfg::save(data(tokenValue_, chatValue_), configPath());
    if (!saved) asi::log::warn("Не удалось сохранить autominev1.ini");
}

void Telegram::notify(std::string_view text) const {
    if (!validToken(tokenValue_) || chatValue_.empty()) return;
    constexpr auto controls = R"({"keyboard": [["Mode", "Stats"]], "resize_keyboard": true})";
    auto body = "/sendMessage?chat_id=" + escaped(chatValue_) + "&reply_markup=" + escaped(controls) +
        "&text=" + escaped(text);
    asi::background::post([token = tokenValue_, body = std::move(body)] { (void)request(token, body); });
}

asi::Task Telegram::poll(std::function<void(std::string_view)> command) {
    unsigned version = configVersion_;
    std::optional<long long> lastUpdate;
    while (true) {
        if (version != configVersion_) {
            version = configVersion_;
            lastUpdate.reset();
        }
        if (!validToken(tokenValue_) || chatValue_.empty()) {
            co_await asi::wait(1000);
            continue;
        }
        const auto query = "/getUpdates?chat_id=" + escaped(chatValue_) + "&offset=-1";
        const auto response = co_await asi::background::run([token = tokenValue_, query] {
            return request(token, query);
        });
        if (version != configVersion_) continue;
        const auto decoded = asi::decodeJson(response);
        const auto* updates = decoded ? decoded->find("result") : nullptr;
        if (!updates || !updates->isArray()) {
            co_await asi::wait(1000);
            continue;
        }
        if (updates->size() == 0) {
            if (!lastUpdate) lastUpdate = 1;
            co_await asi::wait(0);
            continue;
        }
        const auto& update = updates->items().front();
        const auto* idField = update.find("update_id");
        if (idField && idField->isNumber()) {
            const auto updateId = idField->asInteger();
            if (lastUpdate && updateId != *lastUpdate) {
                const auto* message = update.find("message");
                if (message && rightChat(*message, chatValue_)) {
                    if (const auto* text = message->find("text"); text && text->isString()) {
                        command(text->asString());
                    }
                }
            }
            lastUpdate = updateId;
        }
        co_await asi::wait(0);
    }
}

}
