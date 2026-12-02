#include "protocol.hpp"

#include <algorithm>
#include <cctype>
#include <ranges>
#include <utility>

namespace taxes {
namespace {

bool listStyle(int style) {
    return style == 2 || style == 4 || style == 5;
}

std::string_view trim(std::string_view text) {
    constexpr std::string_view whitespace = " \t\r\n\v\f";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(whitespace) - first + 1);
}

std::string stripColors(std::string_view text) {
    std::string output;
    while (!text.empty()) {
        std::size_t length = 1;
        if (text.front() == '{') {
            const auto end = text.find('}');
            if ((end == 7 || end == 9) && std::ranges::all_of(text.substr(1, end - 1), [](unsigned char ch) {
                return std::isxdigit(ch) != 0;
            })) length = end + 1;
        }
        if (length == 1) output.push_back(text.front());
        text.remove_prefix(length);
    }
    return output;
}

bool digits(std::string_view text) {
    return !text.empty() && std::ranges::all_of(text, [](unsigned char ch) { return ch >= '0' && ch <= '9'; });
}

asi::Result<std::string> readShortString(asi::net::BitStreamView& packet) {
    const auto length = packet.readUInt8();
    if (!length) return length.error();
    const auto text = packet.readBytesAsString(*length);
    if (!text) return text.error();
    return utf8(*text);
}

std::string stringField(const asi::json::Value* field) {
    if (!field) return {};
    if (field->isNumber()) return std::to_string(field->asInteger());
    return field->asString();
}

const asi::json::Value* pick(const asi::json::Value& data, std::initializer_list<std::string_view> names) {
    for (auto name : names) {
        if (const auto* field = data.find(name)) return field;
    }
    return nullptr;
}

}

std::string utf8(std::string_view text) {
    if (asi::text::isValidUtf8(text)) return std::string(text);
    return asi::text::convert(text, 1251, 65001);
}

bool includes(std::string_view text, std::string_view needle) {
    return text.find(needle) != std::string_view::npos;
}

std::string normalize(std::string_view text) {
    std::string output = asi::text::lower(stripColors(utf8(text)));
    for (std::size_t offset = output.find("ё"); offset != std::string::npos; offset = output.find("ё", offset + 2)) {
        output.replace(offset, 2, "е");
    }
    for (std::size_t offset = output.find(" "); offset != std::string::npos; offset = output.find(" ", offset + 1)) {
        output.replace(offset, 2, " ");
    }
    std::erase(output, '\r');
    return output;
}

bool validBankAction(std::string_view action) {
    constexpr std::string_view prefix = "launchedApp|";
    return action.starts_with(prefix) && digits(action.substr(prefix.size()));
}

bool isSpawnDialog(const Dialog& dialog) {
    return listStyle(dialog.style) && includes(normalize(dialog.title), "выбор места спавна");
}

bool isPaymentConfirmation(const Dialog& dialog) {
    if (dialog.style != 0 || !includes(normalize(dialog.accept), "оплатить")) return false;
    const auto text = normalize(dialog.text);
    return includes(normalize(dialog.title), "оплата всех налогов")
        || (includes(text, "вы хотите оплатить") && includes(text, "налог"));
}

std::optional<DialogItem> findSpawnItem(const Dialog& dialog, std::string_view name) {
    const auto wanted = normalize(name);
    int row = dialog.style == 5 ? -1 : 0;
    for (auto line : dialog.text | std::views::split('\n')) {
        const auto text = std::string_view(line.begin(), line.end());
        const auto raw = stripColors(text.substr(0, text.find('\t')));
        const auto normalized = normalize(raw);
        auto label = trim(normalized);
        if (label.starts_with('[')) {
            const auto end = label.find(']');
            if (end != std::string_view::npos && digits(label.substr(1, end - 1))) label = trim(label.substr(end + 1));
        }
        if (row >= 0 && label == wanted) return DialogItem{row, std::string(trim(raw))};
        ++row;
    }
    return std::nullopt;
}

std::optional<int> findTaxesItem(const Dialog& dialog) {
    if (!listStyle(dialog.style)) return std::nullopt;
    const auto text = normalize(dialog.text);
    int row = dialog.style == 5 ? -1 : 0;
    for (auto line : text | std::views::split('\n')) {
        if (row >= 0 && includes(std::string_view(line.begin(), line.end()), "оплата всех налогов")) return row;
        ++row;
    }
    return std::nullopt;
}

std::optional<ResultMessage> resultMessage(std::string_view text, bool confirmSent) {
    if ((confirmSent || includes(text, "налог")) && includes(text, "недостаточно")
        && (includes(text, "денег") || includes(text, "средств"))) {
        return ResultMessage{Outcome::error, "Недостаточно средств для оплаты"};
    }
    if (includes(text, "не удалось оплатить") || includes(text, "ошибка оплаты налог")) {
        return ResultMessage{Outcome::error, "Сервер отклонил оплату налогов"};
    }
    if (confirmSent && includes(text, "налог")
        && (includes(text, "вы успешно оплатили") || includes(text, "вы оплатили")
            || includes(text, "налоги успешно оплачены") || includes(text, "налоги оплачены"))) {
        return ResultMessage{Outcome::success, "Налоги оплачены"};
    }
    constexpr std::string_view noTaxes[] = {"у вас нет налогов", "нет налогов для оплаты", "все налоги оплачены",
        "налогов для оплаты нет", "у вас нет неоплаченных налогов", "у вас отсутствуют неоплаченные налоги"};
    if (std::ranges::any_of(noTaxes, [&](const auto label) { return includes(text, label); })) {
        return ResultMessage{Outcome::empty, "Налогов для оплаты нет"};
    }
    return std::nullopt;
}

std::optional<Dialog> readDialog(asi::net::BitStreamView packet) {
    const auto id = packet.readUInt16();
    const auto style = packet.readUInt8();
    if (!id || !style) return std::nullopt;
    auto title = readShortString(packet);
    auto accept = readShortString(packet);
    auto cancel = readShortString(packet);
    auto text = packet.decodeString(4096);
    if (!title || !accept || !cancel || !text) return std::nullopt;
    return Dialog{*id, *style, std::move(*title), std::move(*accept), std::move(*cancel), utf8(*text)};
}

std::optional<std::string> readCefAction(asi::net::BitStreamView packet) {
    auto id = packet.readUInt8();
    if (id && *id == cefPacket) id = packet.readUInt8();
    if (!id || *id != cefSend) return std::nullopt;
    const auto length = packet.readUInt16();
    if (!length) return std::nullopt;

    auto widened = packet;
    auto extended = widened.readUInt16();
    if (extended && *extended == 0 && *length >= 10 && widened.unreadBits() >= *length * 8u) {
        auto text = widened.readBytesAsString(*length);
        if (text && text->starts_with("authSpawn|")) return *text;
    }
    const auto text = packet.readBytesAsString(*length);
    if (!text) return std::nullopt;
    return *text;
}

std::optional<std::string> readCefEvent(int id, asi::net::BitStreamView packet) {
    if (id == 239) {
        if (packet.bytesUsed() > 262144) return std::nullopt;
        const auto text = packet.readBytesAsString(packet.unreadBits() / 8);
        if (!text) return std::nullopt;
        return *text;
    }
    auto sub = packet.readUInt8();
    if (sub && *sub == cefPacket) sub = packet.readUInt8();
    if (!sub || *sub != cefReceive || !packet.ignoreBits(32)) return std::nullopt;
    const auto length = packet.readUInt16();
    const auto encoded = packet.readUInt8();
    if (!length || !encoded || *length > 32768) return std::nullopt;
    auto text = *encoded ? packet.decodeString(*length + *encoded) : packet.readBytesAsString(*length);
    if (!text) return std::nullopt;
    return *text;
}

std::string printableText(asi::net::BitStreamView packet) {
    std::string current;
    std::string longest;
    for (unsigned index = 0; index < std::min(packet.bytesUsed(), 768u); ++index) {
        const auto byte = packet.readUInt8();
        if (!byte) break;
        if (*byte >= 32 && *byte <= 126) current.push_back(static_cast<char>(*byte));
        else {
            if (current.size() > longest.size()) longest = std::move(current);
            current.clear();
        }
    }
    if (current.size() > longest.size()) longest = std::move(current);
    return longest.size() >= 4 ? longest : std::string();
}

std::vector<SpawnPoint> readSpawnPoints(std::string_view script) {
    constexpr std::string_view prefix = "window.executeEvent('event.auth.initializeSpawnPoints',";
    const auto position = script.find(prefix);
    if (position == std::string_view::npos) return {};
    const auto tail = trim(script.substr(position + prefix.size()));
    if (tail.empty() || (tail.front() != '`' && tail.front() != '\'')) return {};
    const auto end = tail.find(tail.front() == '`' ? "`)" : "')", 1);
    if (end == std::string_view::npos) return {};
    const auto decoded = asi::json::decode(utf8(tail.substr(1, end - 1)));
    if (!decoded) return {};
    const auto* points = pick(*decoded, {"points", "spawnPoints", "spawns"});
    if (!points) points = &*decoded;
    if (!points->isArray()) return {};
    if (!points->items().empty() && points->items().front().isArray()) points = &points->items().front();

    std::vector<SpawnPoint> output;
    for (const auto& entry : points->items()) {
        if (!entry.isObject()) continue;
        auto id = stringField(pick(entry, {"id", "spawnId", "spawn_id"}));
        const auto* name = pick(entry, {"spawn", "name", "title"});
        if (digits(id) && name && name->isString()) output.push_back({std::move(id), name->asString()});
    }
    return output;
}

std::optional<std::string_view> bannerCommand(std::string_view delivery) {
    const bool activeView = includes(delivery, "event.setActiveView");
    if (includes(delivery, "event.rewardBanner.initializeRewards") || includes(delivery, "event.rewardBanner.initializeData")
        || (activeView && includes(delivery, "RewardBanner"))) return bannerActions[0];
    if (activeView && includes(delivery, "RewardsNewYear")) return bannerActions[1];
    if (includes(delivery, "securityBanner") && includes(delivery, "cef.modals.showModal")) return bannerActions[2];
    return std::nullopt;
}

asi::Result<void> sendCefAction(std::string_view action, bool spawn) {
    constexpr std::string_view spawnPrefix = "authSpawn|";
    if (action.size() > 65535 || (spawn && (!action.starts_with(spawnPrefix) || !digits(action.substr(spawnPrefix.size()))))
        || (!spawn && !validBankAction(action) && std::ranges::find(bannerActions, action) == std::end(bannerActions))) {
        return asi::makeError(asi::Errc::invalid_argument, "invalid CEF payload");
    }

    asi::BitStream packet;
    if (auto result = packet.writeUInt8(cefPacket); !result) return result;
    if (auto result = packet.writeUInt8(cefSend); !result) return result;
    const auto length = spawn ? packet.writeUInt32(static_cast<std::uint32_t>(action.size()))
        : packet.writeUInt16(static_cast<std::uint16_t>(action.size()));
    if (!length) return length;
    if (auto result = packet.writeString(action); !result) return result;
    if (auto result = packet.writeUInt32(0); !result) return result;
    if (spawn) return asi::raknetSendBitStreamEx(packet, 1, 7, 1);
    return asi::raknetSendBitStream(packet);
}

}
