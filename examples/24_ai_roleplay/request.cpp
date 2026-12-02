#include "request.hpp"

#include <asi/json.hpp>
#include <asi/text.hpp>

#include <Windows.h>
#include <winhttp.h>

#include <array>
#include <chrono>
#include <format>
#include <memory>

namespace airp {
namespace {

using asi::json::Object;
using asi::json::Value;
using Clock = std::chrono::steady_clock;

struct Response {
    DWORD status = 0;
    std::string body;
};

struct CloseInternetHandle {
    void operator()(void* handle) const noexcept {
        WinHttpCloseHandle(handle);
    }
};

using InternetHandle = std::unique_ptr<void, CloseInternetHandle>;

std::string urlEscape(std::string_view value) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (unsigned char ch : value) {
        const bool plain = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')
            || ch == '-' || ch == '_' || ch == '.' || ch == '~';
        if (plain) {
            encoded.push_back(static_cast<char>(ch));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[ch >> 4]);
            encoded.push_back(hex[ch & 0x0F]);
        }
    }
    return encoded;
}

Response post(const wchar_t* host, std::wstring_view path, std::wstring_view headers, std::string body) {
    const auto deadline = Clock::now() + std::chrono::seconds(30);
    InternetHandle session(WinHttpOpen(L"AI RolePlay Arizona", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) return {};
    WinHttpSetTimeouts(session.get(), 8000, 8000, 8000, 30000);
    InternetHandle connection(WinHttpConnect(session.get(), host, INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) return {};
    InternetHandle request(WinHttpOpenRequest(connection.get(), L"POST", path.data(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) return {};

    DWORD redirect = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirect, sizeof(redirect));
    const auto size = static_cast<DWORD>(body.size());
    if (!WinHttpSendRequest(request.get(), headers.data(), static_cast<DWORD>(headers.size()), body.data(), size, size, 0)
        || !WinHttpReceiveResponse(request.get(), nullptr)) {
        return {};
    }

    Response response;
    DWORD statusSize = sizeof(response.status);
    WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &response.status, &statusSize, WINHTTP_NO_HEADER_INDEX);
    std::array<char, 8192> buffer;
    while (true) {
        if (Clock::now() >= deadline) return {};
        DWORD received = 0;
        if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &received)) return {};
        if (!received) break;
        if (response.body.size() + received > 4 * 1024 * 1024) return {};
        response.body.append(buffer.data(), received);
    }
    return response;
}

const Value* first(const Value* field) {
    if (!field || !field->isArray() || field->items().empty()) return nullptr;
    return &field->items().front();
}

const Value* find(const Value* value, std::string_view key) {
    return value && value->isObject() ? value->find(key) : nullptr;
}

const Value* googleText(const Value& data) {
    if (const auto* error = data.find("error"); error && !error->isNull()) return nullptr;
    const auto* candidate = first(data.find("candidates"));
    const auto* part = first(find(find(candidate, "content"), "parts"));
    return find(part, "text");
}

std::optional<std::string> parse(const Response& response, bool chatFormat) {
    if (response.status != 200) return std::nullopt;
    const auto data = asi::json::decode(response.body);
    if (!data || !data->isObject()) return std::nullopt;
    if (chatFormat) {
        const auto* choice = first(data->find("choices"));
        if (const auto* value = find(find(choice, "message"), "content"); value && value->isString()) {
            return std::string(trimmed(value->asString()));
        }
    }
    if (const auto* value = googleText(*data); value && value->isString()) return std::string(trimmed(value->asString()));
    return std::nullopt;
}

}

std::string_view trimmed(std::string_view value) {
    constexpr std::string_view spaces = " \t\r\n\v\f";
    const auto first = value.find_first_not_of(spaces);
    if (first == std::string_view::npos) return {};
    return value.substr(first, value.find_last_not_of(spaces) - first + 1);
}

std::optional<std::string> generate(Provider provider, std::string_view token, std::string_view model,
    std::string_view userPrompt, std::string_view systemPrompt) {
    constexpr auto contentHeaders = L"Content-Type: application/json\r\nAccept: application/json\r\n";
    if (provider == Provider::google) {
        const auto path = asi::text::widen(std::format("/v1beta/models/{}:generateContent?key={}", urlEscape(model), urlEscape(token)));
        const auto parts = Value::array({Object{{"text", std::format("{}\n\n{}", systemPrompt, userPrompt)}}});
        const auto body = asi::json::encode(Object{{"contents", Value::array({Object{{"parts", parts}}})}});
        return parse(post(L"generativelanguage.googleapis.com", path, contentHeaders, body), false);
    }

    if (token.find_first_of("\r\n") != std::string_view::npos) return std::nullopt;
    auto headers = std::wstring(contentHeaders) + asi::text::widen(std::format("Authorization: Bearer {}\r\n", token));
    const auto messages = Value::array({Object{{"role", "system"}, {"content", systemPrompt}},
        Object{{"role", "user"}, {"content", userPrompt}}});
    const auto body = asi::json::encode(Object{
        {"model", model}, {"messages", messages}, {"temperature", 0.7}, {"max_tokens", 512}
    });
    if (provider == Provider::groq) {
        return parse(post(L"api.groq.com", L"/openai/v1/chat/completions", headers, body), true);
    }
    headers += L"HTTP-Referer: https://www.blast.hk/members/565645/\r\nX-Title: AI RolePlay Arizona\r\n";
    return parse(post(L"openrouter.ai", L"/api/v1/chat/completions", headers, body), true);
}

}
