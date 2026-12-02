#include "services.hpp"

#include <asi/sdk.hpp>

#include <Windows.h>
#include <d3d9.h>
#include <winhttp.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <iterator>
#include <optional>
#include <random>
#include <regex>
#include <string_view>
#include <vector>

namespace metaminer {
namespace {

using asi::json::Object;
using asi::json::Value;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Microsoft::WRL::ComPtr;

constexpr std::string_view defaultModel = "nvidia/nemotron-3.5-lightning:free";
constexpr std::string_view defaultProxy = "https://openrouter.ai/api/v1";
constexpr std::array<std::string_view, 2> fallbackModels{
    "google/gemma-4-31b-it:free", "nvidia/nemotron-3-super-120b-a12b:free"
};
constexpr std::array<std::string_view, 9> staleModels{
    "", "openrouter/free", "deepseek/deepseek-chat-v3-0324:free", "nvidia/nemotron-3-ultra-550b-a55b:free",
    "qwen/qwen3-coder:free", "openai/gpt-oss-20b:free", "openai/gpt-oss-20b", "deepseek/deepseek-chat-v3.1", "gpt-4o-mini"
};

struct HttpResponse {
    DWORD status = 0;
    std::string body;
    std::string error;
};

struct CloseInternetHandle {
    void operator()(void* handle) const noexcept {
        WinHttpCloseHandle(handle);
    }
};

using InternetHandle = std::unique_ptr<void, CloseInternetHandle>;

HttpResponse request(std::string_view url, std::wstring_view headers, std::string& body) {
    const auto deadline = Clock::now() + 12s;
    const auto address = asi::text::widen(url);
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = parts.dwUrlPathLength = parts.dwExtraInfoLength = DWORD(-1);
    if (!WinHttpCrackUrl(address.c_str(), static_cast<DWORD>(address.size()), 0, &parts)
        || parts.nScheme != INTERNET_SCHEME_HTTPS || parts.dwHostNameLength == 0) {
        return {0, {}, "Invalid HTTPS endpoint"};
    }
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (path.empty()) path = L"/";
    if (parts.dwExtraInfoLength) path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

    InternetHandle session(WinHttpOpen(L"MetaMinerBETA", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return {0, {}, "WinHttpOpen failed"};
    WinHttpSetTimeouts(session.get(), 4000, 4000, 4000, 8000);
    InternetHandle connection(WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
    if (!connection) return {0, {}, "WinHttpConnect failed"};
    InternetHandle message(WinHttpOpenRequest(connection.get(), body.empty() ? L"GET" : L"POST",
        path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!message) return {0, {}, "WinHttpOpenRequest failed"};

    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(message.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));
    const auto size = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(message.get(), headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.data(),
            static_cast<DWORD>(headers.size()), body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data(), size, size, 0)
        || !WinHttpReceiveResponse(message.get(), nullptr)) {
        return {0, {}, std::format("HTTPS request failed ({})", GetLastError())};
    }

    HttpResponse response;
    DWORD statusSize = sizeof(response.status);
    WinHttpQueryHeaders(message.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &response.status, &statusSize, WINHTTP_NO_HEADER_INDEX);
    std::array<char, 8192> buffer;
    while (true) {
        if (Clock::now() >= deadline) return {0, {}, "HTTPS request timed out"};
        DWORD received = 0;
        if (!WinHttpReadData(message.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &received)) {
            return {0, {}, std::format("HTTPS read failed ({})", GetLastError())};
        }
        if (received == 0) break;
        if (response.body.size() + received > 4 * 1024 * 1024) return {0, {}, "HTTPS response too large"};
        response.body.append(buffer.data(), received);
    }
    return response;
}

std::future<HttpResponse> requestAsync(std::string url, std::wstring headers = {}, std::string body = {}) {
    return std::async(std::launch::async, [url = std::move(url), headers = std::move(headers), body = std::move(body)]() mutable {
        return request(url, headers, body);
    });
}

bool ready(const std::future<HttpResponse>& result) {
    return result.valid() && result.wait_for(0ms) == std::future_status::ready;
}

std::string_view trimmed(std::string_view value) {
    constexpr std::string_view whitespace = " \t\r\n\v\f";
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::string_view::npos) return {};
    return value.substr(first, value.find_last_not_of(whitespace) - first + 1);
}

std::string compact(std::string_view value, std::size_t limit) {
    std::string output;
    bool space = false;
    for (unsigned char character : value) {
        if (character == 0) continue;
        if (std::isspace(character)) {
            space = !output.empty();
            continue;
        }
        if (space) output += ' ';
        space = false;
        output += static_cast<char>(character);
    }
    if (output.size() > limit) {
        while (limit > 0 && (static_cast<unsigned char>(output[limit]) & 0xC0) == 0x80) --limit;
        output.resize(limit);
    }
    return output;
}

std::string stringField(const Value& value, std::string_view name, std::string_view fallback = {}) {
    const auto* field = value.isObject() ? value.find(name) : nullptr;
    if (field && field->isNumber() && name == "userId") return std::to_string(field->asInteger());
    return field ? field->asString(fallback) : std::string(fallback);
}

bool boolField(const Value& value, std::string_view name) {
    const auto* field = value.isObject() ? value.find(name) : nullptr;
    return field && field->asBool();
}

int intField(const Value& value, std::string_view name, int fallback) {
    const auto* field = value.isObject() ? value.find(name) : nullptr;
    return field ? static_cast<int>(std::clamp(field->asInteger(fallback), 0ll, 60000ll)) : fallback;
}

std::string stringId(const Value* field) {
    if (!field) return {};
    return field->isNumber() ? std::to_string(field->asInteger()) : field->asString();
}

bool good(const HttpResponse& response) {
    return response.status >= 200 && response.status < 300 && response.error.empty();
}

std::string httpError(const HttpResponse& response) {
    if (!response.error.empty()) return response.error;
    return std::format("HTTP {}: {}", response.status, compact(response.body, 1800));
}

std::string redact(std::string message, std::string_view key) {
    if (key.empty()) return message;
    constexpr std::string_view replacement = "[REDACTED]";
    for (auto index = message.find(key); index != std::string::npos; index = message.find(key, index + replacement.size())) {
        message.replace(index, key.size(), replacement);
    }
    return message;
}

void logAiResponse(const HttpResponse& response, std::string_view key) {
    std::ofstream file(asi::moduleDirectory() / "MetaMiner_ai_raw.txt", std::ios::app);
    if (!file) return;
    const auto now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    file << std::format("--- {} {:04}-{:02}-{:02} {:02}:{:02}:{:02} ---\n",
        good(response) ? "HTTP_OK" : "HTTP_FAIL", local.tm_year + 1900, local.tm_mon + 1,
        local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
    if (!good(response)) file << "code=" << response.status << "; body=";
    file << redact(response.body.empty() ? response.error : response.body, key) << "\n\n";
}

std::string telegramUrl(std::string_view token, std::string_view method) {
    return std::format("https://api.telegram.org/bot{}/{}", token, method);
}

std::future<HttpResponse> telegramPost(std::string_view token, std::string_view method, const Value& payload) {
    return requestAsync(telegramUrl(token, method), L"Content-Type: application/json\r\n", asi::json::encode(payload));
}

std::string telegramError(const HttpResponse& response, const asi::Result<Value>& result, std::string_view token) {
    if (result) {
        const auto description = stringField(*result, "description");
        if (!description.empty()) return redact(description, token);
    }
    return good(response) ? "Invalid Telegram JSON" : redact(httpError(response), token);
}

std::string chatCompletionsUrl(std::string url) {
    url = trimmed(url);
    constexpr std::string_view suffix = "/chat/completions";
    while (url.ends_with('/')) url.pop_back();
    if (url.empty()) return {};
    while (url.ends_with(suffix)) url.resize(url.size() - suffix.size());
    return url + std::string(suffix);
}

std::string answerText(const Value& node) {
    if (node.isString()) return compact(node.asString(), 180);
    if (node.isArray()) {
        for (const auto& item : node.items()) {
            auto answer = answerText(item);
            if (!answer.empty()) return answer;
        }
    }
    if (node.isObject()) {
        for (const auto key : {"choices", "message", "content", "output_text", "output", "text", "answer", "result", "value"}) {
            const auto* field = node.find(key);
            if (!field) continue;
            auto answer = answerText(*field);
            if (!answer.empty()) return answer;
        }
    }
    return {};
}

std::vector<std::string> replyOptions(std::string_view phrases) {
    std::vector<std::string> replies;
    while (!phrases.empty()) {
        const auto delimiter = phrases.find(',');
        const auto phrase = trimmed(phrases.substr(0, delimiter));
        if (!phrase.empty()) replies.emplace_back(phrase);
        if (delimiter == std::string_view::npos) break;
        phrases.remove_prefix(delimiter + 1);
    }
    return replies;
}

std::string pmPrefix(const std::string& text) {
    static const std::regex privateId(R"(PM.*?ID\s*[:#]?\s*(\d+)|PM\s+from\s+\[(\d+)\])", std::regex::icase);
    std::smatch match;
    if (!std::regex_search(text, match, privateId)) return {};
    return "/pm " + (match[1].matched ? match[1].str() : match[2].str()) + " ";
}

std::string capture(const std::filesystem::path& path) {
    using SaveSurface = HRESULT (WINAPI*)(LPCWSTR, int, IDirect3DSurface9*, const PALETTEENTRY*, const RECT*);
    using Module = std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>;
    Module library(LoadLibraryExW(L"d3dx9_25.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_APPLICATION_DIR), FreeLibrary);
    if (!library) return "d3dx9_25.dll unavailable";
    const auto save = reinterpret_cast<SaveSurface>(GetProcAddress(library.get(), "D3DXSaveSurfaceToFileW"));
    if (!save) return "D3DXSaveSurfaceToFileW unavailable";
    auto* device = reinterpret_cast<IDirect3DDevice9*>(asi::getD3DDevicePtr());
    if (!device) return "D3D device unavailable";

    ComPtr<IDirect3DSurface9> backBuffer;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, backBuffer.GetAddressOf()))) return "GetBackBuffer failed";
    D3DSURFACE_DESC description{};
    if (FAILED(backBuffer->GetDesc(&description))) return "GetDesc failed";
    ComPtr<IDirect3DSurface9> surface;
    if (FAILED(device->CreateOffscreenPlainSurface(description.Width, description.Height, description.Format,
            D3DPOOL_SYSTEMMEM, surface.GetAddressOf(), nullptr))) return "CreateOffscreenPlainSurface failed";
    if (FAILED(device->GetRenderTargetData(backBuffer.Get(), surface.Get()))) return "GetRenderTargetData failed";
    constexpr int png = 3;
    if (FAILED(save(path.c_str(), png, surface.Get(), nullptr, nullptr))) return "D3DXSaveSurfaceToFileW failed";
    return {};
}

template <std::size_t N>
void setInput(std::array<char, N>& field, std::string_view value) {
    field.fill(0);
    std::copy_n(value.begin(), std::min(value.size(), N - 1), field.begin());
}

void checkSetting(Value& settings, const char* label, std::string_view key) {
    bool value = boolField(settings, key);
    if (ImGui::Checkbox(label, &value)) settings[key] = value;
}

template <std::size_t N>
void inputSetting(Value& settings, const char* label, std::string_view key, bool secret = false) {
    std::array<char, N> value;
    setInput(value, stringField(settings, key));
    ImGui::TextUnformatted(label);
    ImGui::PushID(label);
    if (ImGui::InputText("##value", value.data(), value.size(), secret ? ImGuiInputTextFlags_Password : 0)) {
        settings[key] = value.data();
    }
    ImGui::PopID();
}

}

struct Services::Impl {
    using Answer = std::function<void(std::string)>;

    struct AiQuery {
        std::string endpoint;
        std::string model;
        std::string key;
        std::string prompt;
        Answer deliver;
        std::size_t retries = 0;
        Clock::time_point retryAt{};
        std::future<HttpResponse> result;
    };

    struct DelayedAction {
        Clock::time_point at;
        std::function<void()> run;
    };

    struct Outgoing {
        std::string token;
        std::future<HttpResponse> result;
    };

    Value& settings;
    ServiceActions actions;
    asi::ScopedSubscription tickSubscription;
    asi::ScopedSubscription exitSubscription;
    std::mt19937 random{std::random_device{}()};
    std::string token;
    std::string chatId;
    std::string telegramErrorText;
    bool telegramOnline = false;
    bool skipUpdates = true;
    bool checking = false;
    bool screenshotPending = false;
    long long offset = 0;
    Clock::time_point pollAt{};
    std::future<HttpResponse> updates;
    std::future<HttpResponse> validation;
    std::vector<Outgoing> outgoing;
    std::optional<AiQuery> ai;
    std::string aiError;
    Clock::time_point lastAi{};
    Clock::time_point lastAutoB{};
    bool autoBPending = false;
    std::vector<DelayedAction> delayed;

    Impl(Value& settings, ServiceActions actions) : settings(settings), actions(std::move(actions)) {}

    void start() {
        tickSubscription = asi::onGameTick([this] { tick(); }).scoped();
        exitSubscription = asi::onExitScript([this](bool) {
            tickSubscription.cancel();
            updates = {};
            validation = {};
            outgoing.clear();
            ai.reset();
            delayed.clear();
        }).scoped();
    }

    void notify(std::string text) {
        if (token.empty() || chatId.empty()) return;
        if (token != trimmed(stringField(settings, "token")) || chatId != trimmed(stringField(settings, "userId"))) return;
        outgoing.push_back({token, telegramPost(token, "sendMessage", Object{{"chat_id", chatId}, {"text", std::move(text)}})});
    }

    void synchronizeTelegram() {
        auto configuredToken = std::string(trimmed(stringField(settings, "token")));
        auto configuredChat = std::string(trimmed(stringField(settings, "userId")));
        if (configuredToken == token && configuredChat == chatId) return;
        if ((updates.valid() && !ready(updates)) || (validation.valid() && !ready(validation))) return;
        updates = {};
        validation = {};
        token = std::move(configuredToken);
        chatId = std::move(configuredChat);
        telegramOnline = false;
        telegramErrorText.clear();
        skipUpdates = true;
        offset = 0;
        pollAt = {};
    }

    void processUpdate(const Value& update) {
        if (!update.isObject()) return;
        if (const auto* id = update.find("update_id"); id && id->isNumber()) offset = id->asInteger() + 1;
        if (skipUpdates) return;
        const auto* message = update.find("message");
        if (!message || !message->isObject()) return;
        const auto* chat = message->find("chat");
        if (!chat || !chat->isObject() || stringId(chat->find("id")) != chatId) return;
        const auto text = stringField(*message, "text");
        if (!text.empty()) telegramCommand(text);
    }

    void pollTelegram() {
        synchronizeTelegram();
        if (token.empty()) return;

        if (ready(validation)) {
            const auto response = validation.get();
            const auto json = asi::json::decode(response.body);
            telegramOnline = good(response) && json && boolField(*json, "ok");
            telegramErrorText = telegramOnline ? "" : telegramError(response, json, token);
            skipUpdates = true;
            pollAt = {};
        }
        if (ready(updates)) {
            const auto response = updates.get();
            const auto json = asi::json::decode(response.body);
            telegramOnline = good(response) && json && boolField(*json, "ok");
            telegramErrorText = telegramOnline ? "" : telegramError(response, json, token);
            if (telegramOnline) {
                if (const auto* result = json->find("result"); result && result->isArray()) {
                    for (const auto& item : result->items()) processUpdate(item);
                }
            }
            skipUpdates = false;
            pollAt = Clock::now() + (telegramOnline ? 1200ms : 3200ms);
        }
        if (checking && !updates.valid() && !validation.valid()) {
            checking = false;
            validation = requestAsync(telegramUrl(token, "getMe"));
        }
        if (!chatId.empty() && !updates.valid() && !validation.valid() && Clock::now() >= pollAt) {
            updates = telegramPost(token, "getUpdates", Object{
                {"offset", skipUpdates ? -1 : offset}, {"limit", skipUpdates ? 1 : 10}, {"timeout", 0}
            });
        }
    }

    void telegramCommand(std::string_view input) {
        input = trimmed(input);
        const auto split = input.find_first_of(" \t");
        const auto head = input.substr(0, split);
        if (split != std::string_view::npos && (head == "/игра" || head == "/game" || head == "/cmd")) {
            auto command = std::string(trimmed(input.substr(split)));
            if (command.empty()) return;
            if (!command.starts_with('/')) command.insert(command.begin(), '/');
            (void)asi::sampSendChat(command);
            (void)asi::sampAddChatMessage("{20f0c0}[MetaMiner TG]{ffffff} команда отправлена: " + command, 0xFFFFFFFF);
            notify("🎮 Отправлено в игру: " + command);
            return;
        }

        const auto command = asi::text::lower(input);
        if (command == "/start" || command == "start") {
            notify("⛏ MetaMiner подключён. Команды: /статус /старт /стоп /стата /руда /скрин /esp\n🎮 В игру: /игра /time");
        } else if (command == "/status" || command == "/статус") {
            notify(actions.status());
        } else if (command == "/startbot" || command == "/mine" || command == "/старт" || command == "mode") {
            actions.start();
            (void)asi::sampAddChatMessage("{20f0c0}[MetaMiner TG]{ffffff} запуск получен из Telegram", 0xFFFFFFFF);
            notify("▶️ MetaMiner запущен.");
        } else if (command == "/stopbot" || command == "/stop" || command == "/стоп") {
            actions.stop();
            (void)asi::sampAddChatMessage("{20f0c0}[MetaMiner TG]{ffffff} остановка получена из Telegram", 0xFFFFFFFF);
            notify("⏹ MetaMiner остановлен.");
        } else if (command == "/stats" || command == "/стата" || command == "stats") {
            notify(actions.stats());
        } else if (command == "/ore" || command == "/руда") {
            notify(actions.ore());
        } else if (command == "/screenshot" || command == "/screen" || command == "/скрин") {
            screenshotPending = true;
            notify("📸 Снимаю DirectX-скриншот...");
        } else if (command == "/esp") {
            notify(std::string("👁 ESP: ") + (actions.toggleEsp() ? "ВКЛ" : "ВЫКЛ"));
        } else {
            notify("❔ Неизвестная команда. Используй /статус /старт /стоп /стата /руда /скрин /esp");
        }
    }

    void captureScreenshot() {
        if (!std::exchange(screenshotPending, false) || token.empty() || chatId.empty()) return;
        const auto now = std::time(nullptr);
        std::tm local{};
        localtime_s(&local, &now);
        const auto filename = std::format("MetaMiner_{:04}{:02}{:02}_{:02}{:02}{:02}.png",
            local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
        const auto path = asi::moduleDirectory() / filename;
        const auto error = capture(path);
        if (!error.empty()) {
            notify("❌ Не удалось сохранить DirectX-скриншот: " + error);
            return;
        }

        auto url = telegramUrl(token, "sendPhoto");
        outgoing.push_back({token, std::async(std::launch::async, [path, url = std::move(url), id = chatId] {
            std::ifstream file(path, std::ios::binary);
            if (!file) return HttpResponse{0, {}, "Screenshot file not found"};
            const std::string png((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>{});
            const auto boundary = std::format("----MetaMinerBoundary{}", Clock::now().time_since_epoch().count());
            auto body = std::format(
                "--{}\r\nContent-Disposition: form-data; name=\"chat_id\"\r\n\r\n{}\r\n"
                "--{}\r\nContent-Disposition: form-data; name=\"caption\"\r\n\r\n📸 MetaMinerBETA: текущий экран работы\r\n"
                "--{}\r\nContent-Disposition: form-data; name=\"photo\"; filename=\"MetaMiner.png\"\r\n"
                "Content-Type: image/png\r\n\r\n{}\r\n--{}--\r\n", boundary, id, boundary, boundary, png, boundary);
            return request(url, asi::text::widen("Content-Type: multipart/form-data; boundary=" + boundary + "\r\n"), body);
        })});
    }

    void flushOutgoing() {
        std::erase_if(outgoing, [this](Outgoing& sent) {
            if (!ready(sent.result)) return false;
            const auto response = sent.result.get();
            const auto json = asi::json::decode(response.body);
            if (sent.token == token && (!good(response) || !json || !boolField(*json, "ok"))) {
                telegramErrorText = telegramError(response, json, sent.token);
            }
            return true;
        });
    }

    void startAi(std::string prompt, Answer deliver, bool reportUnavailable = false) {
        const auto now = Clock::now();
        const auto fail = [&](std::string message) {
            aiError = std::move(message);
            if (reportUnavailable && deliver) deliver({});
        };
        if (!boolField(settings, "aiEnabled") || ai || now - lastAi < 4s) {
            if (reportUnavailable) fail(ai ? "AI busy" : !boolField(settings, "aiEnabled") ? "AI disabled" : "AI cooldown");
            return;
        }
        lastAi = now;
        auto key = std::string(trimmed(stringField(settings, "aiApiKey")));
        if (key.empty() || key.find_first_of("\r\n") != std::string::npos) {
            fail("Missing Authentication header: set API key in the AI tab or in metaminer.ini");
            return;
        }
        auto provider = asi::text::lower(stringField(settings, "aiProvider", "proxy"));
        if (provider == "openai" && trimmed(stringField(settings, "aiBaseUrl")).empty()) {
            provider = "proxy";
            settings["aiProvider"] = provider;
        }
        const bool proxy = provider == "proxy" || provider == "builtin";
        auto model = stringField(settings, proxy ? "aiProxyModel" : "aiModel", defaultModel);
        if (proxy && std::ranges::find(staleModels, model) != staleModels.end()) {
            model = defaultModel;
            settings["aiProxyModel"] = model;
        }
        auto endpoint = chatCompletionsUrl(stringField(settings, proxy ? "aiProxyUrl" : "aiBaseUrl",
            proxy ? defaultProxy : "https://api.openai.com/v1"));
        if (endpoint.empty() || model.empty()) {
            fail("AI endpoint/model empty");
            return;
        }
        ai.emplace(std::move(endpoint), std::move(model), std::move(key), compact(prompt, 1200), std::move(deliver));
        sendAiRequest();
    }

    void sendAiRequest() {
        const Value payload = Object{
            {"model", ai->model},
            {"messages", Value::array({
                Object{{"role", "system"}, {"content", "Ты отвечаешь коротко и естественно в игровом чате SA-MP. Без markdown, без выдумок, максимум 180 символов."}},
                Object{{"role", "user"}, {"content", ai->prompt}}
            })},
            {"temperature", 0.2},
            {"max_tokens", 100}
        };
        const auto headers = asi::text::widen(std::format("Content-Type: application/json\r\nHTTP-Referer: https://openrouter.ai\r\n"
            "X-Title: MetaMinerBETA\r\nAuthorization: Bearer {}\r\n", ai->key));
        ai->result = requestAsync(ai->endpoint, headers, asi::json::encode(payload));
    }

    void tickAi() {
        if (!ai) return;
        if (!ai->result.valid()) {
            if (Clock::now() >= ai->retryAt) sendAiRequest();
            return;
        }
        if (!ready(ai->result)) return;
        const auto response = ai->result.get();
        if ((response.status == 0 || response.status == 429) && ai->retries < fallbackModels.size()) {
            ai->model = fallbackModels[ai->retries++];
            ai->retryAt = Clock::now() + 2500ms;
            return;
        }

        logAiResponse(response, ai->key);
        std::string answer;
        if (!good(response)) {
            aiError = redact(httpError(response), ai->key);
        } else if (const auto data = asi::json::decode(response.body)) {
            answer = answerText(*data);
            if (!answer.empty()) {
                aiError.clear();
                settings["aiProxyModel"] = ai->model;
            } else {
                const auto* error = data->isObject() ? data->find("error") : nullptr;
                aiError = redact(error ? stringField(*error, "message", "Invalid AI response") : "Invalid AI response", ai->key);
            }
        } else {
            aiError = redact("JSON decode failed: " + compact(response.body, 1800), ai->key);
        }
        auto deliver = std::move(ai->deliver);
        ai.reset();
        if (deliver) deliver(std::move(answer));
    }

    std::chrono::milliseconds replyDelay() {
        const auto bounds = std::minmax({intField(settings, "aiDelayMin", 900), intField(settings, "aiDelayMax", 2200)});
        return std::chrono::milliseconds(std::uniform_int_distribution<int>(bounds.first, bounds.second)(random));
    }

    void respond(std::string prompt, std::string prefix) {
        startAi(std::move(prompt), [this, prefix = std::move(prefix)](std::string answer) {
            if (answer.empty()) return;
            delayed.push_back({Clock::now() + replyDelay(), [text = prefix + answer] { (void)asi::sampSendChat(text); }});
        });
    }

    void onChat(std::string text, bool localB, bool privateMessage, bool admin) {
        if (admin && boolField(settings, "aiRespondAdmin")) {
            respond("Администратор написал: " + text + " Ответь вежливо и кратко.", "");
        } else if (localB && boolField(settings, "aiAutoB")) {
            respond("Сообщение локального /b чата: " + text + " Ответь естественно и кратко.", "/b ");
        } else if (privateMessage && boolField(settings, "aiRespondPM")) {
            respond("Личное сообщение в SA-MP: " + text + " Ответь кратко.", pmPrefix(text));
        }
        const auto now = Clock::now();
        if (!localB || !boolField(settings, "autoBEnabled") || autoBPending || now - lastAutoB < 3s) return;
        auto replies = replyOptions(stringField(settings, "autoBReplies"));
        if (replies.empty()) return;
        autoBPending = true;
        const auto delay = std::chrono::milliseconds(std::uniform_int_distribution<int>(800, 2500)(random));
        delayed.push_back({now + delay, [this, replies = std::move(replies)] {
            autoBPending = false;
            const auto now = Clock::now();
            if (!boolField(settings, "autoBEnabled") || now - lastAutoB < 3s) return;
            const auto choice = std::uniform_int_distribution<std::size_t>(0, replies.size() - 1)(random);
            const auto text = compact(replies[choice], 180);
            if (!text.empty()) (void)asi::sampSendChat("/b " + text);
            lastAutoB = now;
        }});
    }

    void onDialog(asi::samp::DialogId id, std::string title, std::string text) {
        if (!boolField(settings, "aiRespondDialog")) return;
        startAi("Игровой диалог SA-MP. Заголовок: " + title + ". Текст: " + text + " Дай краткий текстовый ответ для поля ввода.",
            [this, id](std::string answer) {
                if (answer.empty()) return;
                delayed.push_back({Clock::now() + replyDelay(), [id, answer = std::move(answer)] {
                    (void)asi::sampSendDialogResponse(id, 1, 0, answer);
                }});
            });
    }

    void tick() {
        pollTelegram();
        flushOutgoing();
        tickAi();
        const auto now = Clock::now();
        std::erase_if(delayed, [&](DelayedAction& action) {
            if (now < action.at) return false;
            action.run();
            return true;
        });
    }

    void saveSettings() const {
        const auto path = asi::moduleDirectory() / "metaminer.ini";
        const auto saved = asi::inicfg::save(Object{{"main", settings}}, path);
        if (!saved) asi::log::warn(saved.error().message);
    }
};

Services::Services(Value& settings, ServiceActions actions) : impl_(std::make_unique<Impl>(settings, std::move(actions))) {}
Services::~Services() = default;

void Services::start() { impl_->start(); }
void Services::notify(std::string text) { impl_->notify(std::move(text)); }
void Services::onChat(std::string text, bool localB, bool privateMessage, bool admin) {
    impl_->onChat(std::move(text), localB, privateMessage, admin);
}
void Services::onDialog(asi::samp::DialogId id, std::string title, std::string text) {
    impl_->onDialog(id, std::move(title), std::move(text));
}
bool Services::telegramConnected() const { return impl_->telegramOnline; }
std::string Services::aiStatus() const { return impl_->ai ? "BUSY" : "IDLE"; }
void Services::captureScreenshot() { impl_->captureScreenshot(); }

void Services::drawTelegram() {
    auto& settings = impl_->settings;
    inputSetting<256>(settings, "Token", "token", true);
    inputSetting<256>(settings, "User / Chat ID", "userId");
    if (ImGui::Button("Save and check", {240, 36})) {
        impl_->saveSettings();
        impl_->checking = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Test message", {220, 36})) notify("MetaMiner: test OK");
    ImGui::Spacing();
    ImGui::Text("Status: %s", telegramConnected() ? "OK" : "OFF");
    ImGui::TextWrapped("Error: %s", impl_->telegramErrorText.c_str());
    ImGui::Spacing();
    ImGui::TextUnformatted("Commands: /status /start /stop /stats /ore /screenshot /esp");
    ImGui::TextUnformatted("Work screenshot: /screen or /screenshot");
}

void Services::drawAi() {
    auto& settings = impl_->settings;
    const auto provider = stringField(settings, "aiProvider", "proxy");
    if (ImGui::Button(("Provider: " + provider).c_str(), {220, 34})) {
        settings["aiProvider"] = asi::text::lower(provider) == "openai" ? "proxy" : "openai";
    }
    ImGui::SameLine();
    if (ImGui::Button("Configure OpenRouter", {220, 34})) {
        settings["aiProvider"] = "proxy";
        settings["aiModel"] = defaultModel;
        settings["aiProxyModel"] = defaultModel;
        settings["aiProxyUrl"] = defaultProxy;
    }
    checkSetting(settings, "AI enabled", "aiEnabled");
    checkSetting(settings, "AI auto /b", "aiAutoB");
    checkSetting(settings, "AI replies to admin", "aiRespondAdmin");
    checkSetting(settings, "AI replies to PM", "aiRespondPM");
    checkSetting(settings, "AI replies to dialog", "aiRespondDialog");
    ImGui::Spacing();
    inputSetting<256>(settings, "Model", "aiModel");
    inputSetting<512>(settings, "OpenAI-compatible URL", "aiBaseUrl");
    inputSetting<256>(settings, "Proxy model", "aiProxyModel");
    inputSetting<512>(settings, "Proxy URL", "aiProxyUrl");
    inputSetting<512>(settings, "API key", "aiApiKey", true);
    int minDelay = intField(settings, "aiDelayMin", 900);
    int maxDelay = intField(settings, "aiDelayMax", 2200);
    if (ImGui::SliderInt("Min delay", &minDelay, 0, 5000)) settings["aiDelayMin"] = minDelay;
    if (ImGui::SliderInt("Max delay", &maxDelay, 0, 10000)) settings["aiDelayMax"] = maxDelay;
    ImGui::Spacing();
    ImGui::TextUnformatted("Auto /b is separate from AI:");
    checkSetting(settings, "Standard auto /b", "autoBEnabled");
    inputSetting<512>(settings, "Phrases separated by commas:", "autoBReplies");
    if (ImGui::Button("Save AI / AutoB", {250, 36})) impl_->saveSettings();
    ImGui::SameLine();
    if (ImGui::Button("Test AI", {150, 36})) {
        impl_->startAi("Test MetaMiner. Respond in two words: AI works.", [this](std::string answer) {
            const auto message = answer.empty() ? "{ff6060}[MetaMiner AI]{ffffff} " + impl_->aiError
                : "{20f0c0}[MetaMiner AI]{ffffff} " + answer;
            (void)asi::sampAddChatMessage(message, 0xFFFFFFFF);
        }, true);
    }
    ImGui::Text("AI status: %s", aiStatus().c_str());
    ImGui::TextWrapped("Last error: %s", impl_->aiError.c_str());
}

}
