#include "orders.hpp"

#include <asi/json.hpp>

#include <algorithm>
#include <charconv>
#include <cctype>
#include <format>
#include <limits>

namespace taxi {
namespace {

constexpr std::string_view ordersEvent = "event.arizonaDriver.initializeOrders";
constexpr double unknownDistance = std::numeric_limits<double>::infinity();

bool isDigit(char character) {
    return character >= '0' && character <= '9';
}

bool isSpace(char character) {
    return std::isspace(static_cast<unsigned char>(character)) != 0;
}

bool isHexDigit(char character) {
    return std::isxdigit(static_cast<unsigned char>(character)) != 0;
}

void trimLeft(std::string_view& text) {
    text.remove_prefix(std::ranges::find_if_not(text, isSpace) - text.begin());
}

std::string_view extractOrderJson(std::string_view message) {
    constexpr std::string_view prefix = "window.executeEvent('";
    const auto start = message.find(prefix);
    if (start == std::string_view::npos) return {};
    message.remove_prefix(start + prefix.size());
    trimLeft(message);
    if (!message.starts_with(ordersEvent)) return {};
    message.remove_prefix(ordersEvent.size());
    if (!message.starts_with("'")) return {};
    message.remove_prefix(1);
    trimLeft(message);
    if (!message.starts_with(",")) return {};
    message.remove_prefix(1);
    trimLeft(message);
    if (!message.starts_with("`")) return {};
    message.remove_prefix(1);
    for (auto end = message.find('`'); end != std::string_view::npos; end = message.find('`', end + 1)) {
        auto suffix = message.substr(end + 1);
        trimLeft(suffix);
        if (suffix.starts_with(")")) return message.substr(0, end);
    }
    return {};
}

double orderDistance(const asi::json::Value* distance) {
    if (!distance) return unknownDistance;
    if (distance->isNumber()) return distance->asNumber();
    if (!distance->isString()) return unknownDistance;

    auto text = stripColorTags(distance->asString());
    std::erase_if(text, isSpace);
    std::ranges::replace(text, ',', '.');
    std::ranges::transform(text, text.begin(), [](char character) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
    });
    if (text.empty() || !isDigit(text.front())) return unknownDistance;

    double metres{};
    const auto end = text.data() + text.size();
    const auto [unitStart, error] = std::from_chars(text.data(), end, metres, std::chars_format::fixed);
    if (error != std::errc{}) return unknownDistance;
    const std::string_view unit(unitStart, end);
    if (unit == "km" || unit == "км") return metres * 1000;
    if (unit.empty() || unit == "m" || unit == "м") return metres;
    return unknownDistance;
}

struct Order {
    std::string id;
    double distance;
};

}

std::string stripColorTags(std::string_view text) {
    std::string result;
    result.reserve(text.size());
    for (std::size_t offset = 0; offset < text.size(); ++offset) {
        if (text[offset] == '{') {
            const auto digits = text.substr(offset + 1);
            const auto end = std::ranges::find_if_not(digits, isHexDigit);
            if (end != digits.begin() && end != digits.end() && *end == '}') {
                offset += (end - digits.begin()) + 1;
                continue;
            }
        }
        result += text[offset];
    }
    return result;
}

std::optional<std::vector<std::string>> parseOrders(std::string_view message, int maxDistance) {
    const auto json = extractOrderJson(message);
    if (json.empty()) return std::nullopt;
    auto parsed = asi::json::decode(json);
    if (!parsed || (!parsed->isArray() && !parsed->isObject())) return std::nullopt;

    const asi::json::Value* data = &*parsed;
    if (data->isArray() && !data->items().empty()) {
        const auto& first = data->items().front();
        const auto* id = first.isObject() ? first.find("id") : nullptr;
        if (first.isArray() || (first.isObject() && (!id || id->isNull()))) data = &first;
    }
    if (data->isObject()) {
        if (const auto* orders = data->find("orders"); orders && orders->isArray()) data = orders;
    }

    std::vector<Order> ranked;
    if (data->isArray()) {
        for (const auto& entry : data->items()) {
            if (!entry.isObject()) continue;
            const auto* id = entry.find("id");
            if (!id) continue;
            auto number = id->isNumber() ? std::format("{:.14g}", id->asNumber()) : id->asString();
            if (number.empty() || !std::ranges::all_of(number, isDigit)) continue;
            const auto distance = orderDistance(entry.find("distance"));
            if (maxDistance <= 0 || distance <= maxDistance) ranked.push_back({std::move(number), distance});
        }
    }
    std::ranges::stable_sort(ranked, {}, &Order::distance);

    std::vector<std::string> ids;
    ids.reserve(ranked.size());
    for (auto& order : ranked) ids.push_back(std::move(order.id));
    return ids;
}

}
