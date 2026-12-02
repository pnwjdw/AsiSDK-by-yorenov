#include "inventory.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <cstdlib>
#include <limits>
#include <sstream>

namespace farm {
namespace {

using asi::json::Value;

std::optional<double> number(const Value* value) {
    if (!value) return std::nullopt;
    if (value->isNumber()) {
        const auto n = value->asNumber();
        return std::isfinite(n) ? std::optional(n) : std::nullopt;
    }
    if (!value->isString()) return std::nullopt;
    const auto text = value->asString();
    char* end = nullptr;
    const auto n = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || !std::isfinite(n)) return std::nullopt;
    while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
    return *end == '\0' ? std::optional(n) : std::nullopt;
}

std::optional<int> integer(const Value* value) {
    const auto n = number(value);
    if (!n || std::floor(*n) != *n || *n < INT_MIN || *n > INT_MAX) return std::nullopt;
    return static_cast<int>(*n);
}

const Value* field(const Value& object, std::initializer_list<std::string_view> names) {
    for (const auto name : names) {
        const auto* value = object.find(name);
        if (value && !value->isNull() && (!value->isBool() || value->asBool())) return value;
    }
    return nullptr;
}

std::optional<double> textAmount(const Value* value) {
    if (!value || !value->isString()) return std::nullopt;
    const auto text = value->asString();
    constexpr std::string_view spaces = " \t\r\n\v\f";
    constexpr std::string_view digits = "0123456789";
    const auto read = [&](std::size_t start, char suffix) -> std::optional<double> {
        if (start == text.npos || start == text.size()) return std::nullopt;
        const auto end = text.find_first_not_of(digits, start);
        if (end == start) return std::nullopt;
        if (suffix == ' ' && text.find_first_not_of(spaces, end) != text.npos) return std::nullopt;
        if (suffix == ')' && (end == text.npos || text[end] != ')')) return std::nullopt;
        const auto amount = text.substr(start, end - start);
        return std::strtod(amount.c_str(), nullptr);
    };
    if (const auto amount = read(text.find_first_not_of(spaces), ' ')) return amount;
    for (auto at = text.find_first_of("xX"); at != text.npos; at = text.find_first_of("xX", at + 1)) {
        if (const auto amount = read(text.find_first_not_of(spaces, at + 1), 0)) return amount;
    }
    for (auto at = text.find('('); at != text.npos; at = text.find('(', at + 1)) {
        if (const auto amount = read(at + 1, ')')) return amount;
    }
    return std::nullopt;
}

std::optional<std::string_view> inventoryPayload(std::string_view raw) {
    constexpr std::string_view call = "window.executeEvent(";
    constexpr std::string_view name = "event.inventory.playerInventory";
    constexpr std::string_view spaces = " \t\r\n\v\f";
    for (auto at = raw.find(call); at != raw.npos; at = raw.find(call, at + call.size())) {
        const auto quote = at + call.size();
        const auto closeName = quote + name.size() + 1;
        if (closeName + 1 >= raw.size() || (raw[quote] != '\'' && raw[quote] != '"') ||
            raw.substr(quote + 1, name.size()) != name ||
            (raw[closeName] != '\'' && raw[closeName] != '"') || raw[closeName + 1] != ',') continue;
        const auto start = raw.find_first_not_of(spaces, closeName + 2);
        if (start == raw.npos) return std::nullopt;
        if (raw[start] == '`') {
            const auto end = raw.find("`)", start + 1);
            if (end != raw.npos) return raw.substr(start + 1, end - start - 1);
        } else if (raw[start] == '[') {
            bool quoted = false;
            bool escaped = false;
            int depth = 0;
            for (auto end = start; end < raw.size(); ++end) {
                const auto ch = raw[end];
                if (escaped) {
                    escaped = false;
                    continue;
                }
                if (quoted && ch == '\\') {
                    escaped = true;
                    continue;
                }
                if (ch == '"') quoted = !quoted;
                if (quoted) continue;
                if (ch == '[') ++depth;
                if (ch == ']' && --depth == 0) {
                    if (end + 1 < raw.size() && raw[end + 1] == ')') return raw.substr(start, end - start + 1);
                    break;
                }
            }
        }
        return std::nullopt;
    }
    return std::nullopt;
}

}

void Inventory::load() {
    const auto stats = asi::inicfg::load(Value::object(), dataPath("farmbot_stats.ini"));
    if (stats) {
        if (const auto* data = stats->find("total")) {
            for (const auto crop : {Crop::cotton, Crop::linen}) {
                const auto n = number(data->find(cropName(crop))).value_or(0);
                if (n >= 0 && n < 1e12) total.count[index(crop)] = static_cast<std::int64_t>(n);
            }
            const auto time = number(data->find("seconds")).value_or(0);
            if (time >= 0 && time < 1e12) total.time = static_cast<std::uint64_t>(time) * 1000;
        }
    }
    const auto config = asi::inicfg::load(Value::object(), dataPath("farmbot_inventory.ini"));
    if (!config) return;
    if (const auto* items = config->find("items")) {
        for (const auto crop : {Crop::cotton, Crop::linen}) {
            const auto id = integer(items->find(cropName(crop))).value_or(0);
            if (id > 0) ids_[index(crop)] = id;
        }
    }
}

void Inventory::save() {
    if (!dirty_) return;
    auto config = Value::object();
    auto& data = config["total"];
    data["cotton"] = total.count[0];
    data["linen"] = total.count[1];
    data["seconds"] = total.time / 1000;
    dirty_ = !asi::inicfg::save(config, dataPath("farmbot_stats.ini")).ok();
}

void Inventory::work(Tick elapsed) {
    session.time += elapsed;
    total.time += elapsed;
    dirty_ = true;
}

void Inventory::touch(Crop crop, Tick now, unsigned epoch) {
    lastAction_ = Action{crop, now, epoch};
}

void Inventory::command(std::string_view arguments) {
    std::istringstream input{std::string(arguments)};
    std::string name, digits, extra;
    int id = 0;
    input >> name >> digits;
    const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), id);
    const auto crop = name == "cotton" ? 0u : 1u;
    if ((name != "cotton" && name != "linen") || (input >> extra) ||
        read.ec != std::errc{} || read.ptr != digits.data() + digits.size() || id <= 0 ||
        id == ids_[1 - crop]) {
        (void)asi::sampAddChatMessage("[FarmBot] /farmitem cotton ID | /farmitem linen ID", 0xffffffff).ok();
        return;
    }
    if (ids_[crop] != id) {
        flush(clock(), true);
        ids_[crop] = id;
        net_ = {};
        eligible_ = {};
        auto config = Value::object();
        config["items"]["cotton"] = ids_[0];
        config["items"]["linen"] = ids_[1];
        (void)asi::inicfg::save(config, dataPath("farmbot_inventory.ini")).ok();
        asi::print("[FarmBot inventory] {} ID={}", name, id);
    }
    (void)asi::sampAddChatMessage("[FarmBot] " + name + " ID: " + digits, 0xffffffff).ok();
}

Inventory::Counts Inventory::counts(const Slots& slots) const {
    Counts result{};
    for (const auto& [slot, item] : slots) {
        for (std::size_t i = 0; i < ids_.size(); ++i) {
            if (ids_[i] == item.id) result[i] += item.amount;
        }
    }
    return result;
}

void Inventory::diff(const Counts& before, const Slots& after, std::optional<Crop> crop, Tick now) {
    const auto next = counts(after);
    for (std::size_t i = 0; i < ids_.size(); ++i) {
        const auto delta = next[i] - before[i];
        if (!delta) continue;
        net_[i] += delta;
        if (crop && i == index(*crop) && delta > 0) eligible_[i] += delta;
        lastUpdate_ = now;
        asi::print("[FarmBot inventory] delta ID={} amount={} crop={}", ids_[i], delta,
            crop ? cropName(*crop) : "nil");
    }
}

void Inventory::flush(Tick now, bool force) {
    bool pending = false;
    for (auto& container : containers_) {
        if (!container.snapshot) continue;
        const auto& snapshot = *container.snapshot;
        const bool complete = now - snapshot.at >= 300;
        if (!complete && !force) {
            pending = true;
            continue;
        }
        if (complete || container.ready) {
            auto slots = complete ? snapshot.slots : container.slots;
            const auto before = counts(container.ready ? container.slots : slots);
            for (const auto& [slot, item] : snapshot.updates) {
                if (item.id > 0) slots[slot] = item;
                else slots.erase(slot);
            }
            diff(before, slots, snapshot.crop, now);
            container.slots = std::move(slots);
            container.ready = true;
        }
        container.snapshot.reset();
    }
    if (!lastUpdate_ || (!force && (pending || now - *lastUpdate_ < 500))) return;
    for (std::size_t i = 0; i < ids_.size(); ++i) {
        const auto delta = std::min(net_[i], eligible_[i]);
        if (delta <= 0) continue;
        session.count[i] += delta;
        total.count[i] += delta;
        dirty_ = true;
        asi::print("[FarmBot inventory] increase ID={} amount={}", ids_[i], delta);
    }
    net_ = {};
    eligible_ = {};
    lastUpdate_.reset();
    save();
}

void Inventory::packet(asi::net::BitStreamView payload, Tick now, unsigned epoch, bool running) {
    if (!payload.ignoreBits(8)) return;
    if (payload.readUInt8().value_or(0) != 17 || !payload.ignoreBits(32)) return;
    const auto length = payload.readUInt16().value_or(0);
    const auto encoded = payload.readUInt8();
    if (length == 0 || !encoded) return;
    const auto raw = *encoded != 0 ? payload.decodeString(length + *encoded)
                                  : payload.readBytesAsString(length);
    if (!raw) return;
    const auto text = inventoryPayload(*raw);
    if (!text) return;
    std::string json(*text);
    if (!asi::text::isValidUtf8(json)) json = asi::text::fromGame(json);
    const auto decoded = asi::decodeJson(json);
    if (!decoded) {
        asi::log::warn("[FarmBot inventory] JSON decode failed");
        return;
    }
    const auto& data = decoded->isArray() && decoded->size() ? decoded->items().front() : *decoded;
    const auto* inventory = data.find("data");
    const auto* items = inventory ? inventory->find("items") : nullptr;
    if (!items || (!items->isArray() && !items->isObject())) {
        asi::print("[FarmBot inventory] unsupported packet: {}", json.substr(0, 600));
        return;
    }
    const auto kind = number(inventory->find("type")).value_or(0);
    const auto action = number(data.find("action")).value_or(-1);
    if ((kind != 0 && kind != 1 && kind != 28) || (action != 0 && action != 2)) return;

    flush(now);
    std::optional<Crop> crop;
    if (lastAction_ && now - lastAction_->at <= 15000 && (!running || lastAction_->epoch == epoch)) {
        crop = lastAction_->crop;
    }
    const auto type = static_cast<int>(kind);
    auto& container = containers_[type == 28 ? 2 : type];
    if (action == 0) {
        if (!container.snapshot) container.snapshot.emplace();
        container.snapshot->at = now;
        asi::print("[FarmBot inventory] snapshot part type={}", type);
    } else if (!container.ready && !container.snapshot) {
        asi::print("[FarmBot inventory] open inventory after reload; type={}", type);
        return;
    }
    auto* snapshot = container.snapshot ? &*container.snapshot : nullptr;
    if (snapshot && crop) snapshot->crop = crop;
    auto& slots = snapshot ? (action == 0 ? snapshot->slots : snapshot->updates) : container.slots;
    const auto before = counts(slots);
    const auto setItem = [&](const Value& item, std::optional<int> fallbackSlot) {
        if (!item.isArray() && !item.isObject()) return;
        const auto* fieldSlot = field(item, {"slot"});
        const auto slot = fieldSlot ? integer(fieldSlot) : fallbackSlot;
        if (!slot) return;
        const auto id = integer(field(item, {"item", "id", "itemId", "item_id", "key"})).value_or(0);
        auto amount = number(field(item, {"amount", "count", "qty", "quantity", "stack", "size", "itemcount"}));
        if (!amount) amount = textAmount(item.find("text"));
        const auto quantity = amount.value_or(1);
        if (id > 0 && quantity > 0 && quantity <= static_cast<double>(INT_MAX)) {
            slots[*slot] = Item{id, static_cast<std::int64_t>(quantity)};
        } else if (snapshot && action == 2) {
            slots[*slot] = Item{};
        } else {
            slots.erase(*slot);
        }
    };
    if (items->isArray()) {
        int slot = 1;
        for (const auto& item : items->items()) setItem(item, slot++);
    } else {
        for (const auto& [key, item] : items->members()) {
            const Value slot(key);
            setItem(item, integer(&slot));
        }
    }
    if (!snapshot) diff(before, slots, crop, now);
}

void Inventory::reset(Tick now) {
    flush(now, true);
    save();
    containers_ = {};
    net_ = {};
    eligible_ = {};
    lastUpdate_.reset();
    lastAction_.reset();
}

}
