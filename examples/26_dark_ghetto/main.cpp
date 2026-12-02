#include "dark_ghetto.hpp"
#include "label_pattern.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <format>
#include <limits>
#include <optional>
#include <vector>

namespace dark_ghetto {
namespace {

asi::json::Value defaults() {
    asi::json::Value result = asi::json::Value::object();
    result["main"] = asi::json::Object{
        {"grafEnabled", false}, {"grafOnlyAvailable", true}, {"autoPaint", false},
        {"delayMin", 150}, {"delayMax", 400}, {"drwhEnabled", false}, {"keyword", "Закладка"},
        {"pritonEnabled", true}, {"pritonAutoFarm", true}, {"pritonTracer", true},
        {"minDist", 0}, {"maxDist", 300}, {"drawLines", true}, {"showList", true}, {"bg", "Графит"},
        {"colLineR", 1.0}, {"colLineG", 1.0}, {"colLineB", 1.0}, {"colLineA", 0.5},
        {"colTextR", 0.29}, {"colTextG", 0.85}, {"colTextB", 0.50}, {"colTextA", 1.0}
    };
    return result;
}

bool has(std::string_view text, std::string_view value) {
    return text.find(value) != std::string_view::npos;
}

std::string plain(std::string text) {
    for (auto start = text.find('{'); start != std::string::npos; start = text.find('{', start)) {
        const auto end = text.find('}', start + 1);
        if (end == std::string::npos) break;
        text.erase(start, end - start + 1);
    }
    return text;
}

std::string asciiLower(std::string text) {
    for (auto& ch : text) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return text;
}

float distance(const asi::Vec3& a, const asi::Vec3& b) {
    return asi::getDistanceBetweenCoords3d(a.x, a.y, a.z, b.x, b.y, b.z)
        .value_or(std::numeric_limits<float>::infinity());
}

std::optional<asi::Vec3> playerPosition() {
    if (const auto p = asi::getCharCoordinates(asi::playerPed())) {
        return asi::Vec3{p->positionX, p->positionY, p->positionZ};
    }
    return std::nullopt;
}

std::optional<asi::Vec3> objectPosition(asi::Object object) {
    if (const auto p = asi::getObjectCoordinates(object); p && p->result) {
        return asi::Vec3{p->positionX, p->positionY, p->positionZ};
    }
    return std::nullopt;
}

bool dillReady(std::string_view text) {
    return has(text, "готов к сбору") || has(text, "Укроп готов");
}

ImU32 packed(const std::array<float, 4>& rgba) {
    return ImGui::ColorConvertFloat4ToU32({rgba[0], rgba[1], rgba[2], rgba[3]});
}

}

double now() {
    return static_cast<double>(std::clock()) / CLOCKS_PER_SEC;
}

asi::Task DarkGhetto::run() {
    co_await asi::sampReady();
    screen_ = asi::getScreenResolution();
    configPath_ = asi::moduleDirectory() / "dark_ghetto.ini";
    loadConfig();
    const auto keyword = text("keyword");
    std::copy_n(keyword.c_str(), std::min(keyword.size(), keyword_.size() - 1), keyword_.data());
    lineColor_ = color("colLine");
    textColor_ = color("colText");
    const auto background = std::find(backgrounds.begin(), backgrounds.end(), text("bg"));
    if (background != backgrounds.end()) background_ = static_cast<int>(background - backgrounds.begin());
    random_.seed(std::random_device{}());

    asi::gui::onInitialize([this] { initializeFonts(); });
    asi::gui::onFrame([this] { frame(); });
    asi::net::onReceiveRpc(61, [this](asi::net::NetMessage& message) {
        return filterDialog(message.payload());
    });
    (void)asi::sampRegisterChatCommand("dark", [this](std::string_view) {
        setOpen(!open_);
    }).ok();
    (void)asi::sampRegisterChatCommand("getobj", [this](std::string_view) {
        nearbyObjects();
    }).ok();
    asi::lua_thread::create([this] { return interact(); });
    co_await asi::wait(-1);
}

const asi::json::Value* DarkGhetto::findSetting(std::string_view key) const {
    const auto* main = config_.find("main");
    return main ? main->find(key) : nullptr;
}

bool DarkGhetto::flag(std::string_view key) const {
    if (const auto* field = findSetting(key)) return field->asBool();
    return false;
}

float DarkGhetto::number(std::string_view key) const {
    if (const auto* field = findSetting(key)) return static_cast<float>(field->asNumber());
    return 0;
}

std::string DarkGhetto::text(std::string_view key) const {
    if (const auto* field = findSetting(key)) return field->asString();
    return {};
}

void DarkGhetto::set(std::string_view key, asi::json::Value value) {
    config_["main"][key] = std::move(value);
}

std::array<float, 4> DarkGhetto::color(std::string_view key) const {
    const std::string prefix(key);
    return {number(prefix + 'R'), number(prefix + 'G'), number(prefix + 'B'), number(prefix + 'A')};
}

void DarkGhetto::loadConfig() {
    auto defaultsConfig = defaults();
    auto loaded = asi::inicfg::load(defaultsConfig, configPath_);
    config_ = loaded ? std::move(*loaded) : std::move(defaultsConfig);
    auto& main = config_["main"];
    for (const char* key : {"colLine", "colText"}) {
        const auto* field = main.find(key);
        if (field && (field->isArray() || field->isObject())) main.erase(key);
    }
}

void DarkGhetto::saveConfig() const {
    if (const auto saved = asi::inicfg::save(config_, configPath_); !saved) asi::log::warn(saved.error().message);
}

void DarkGhetto::setOpen(bool open) {
    open_ = open;
    (void)asi::gui::setInputCapture(open).ok();
}

void DarkGhetto::nearbyObjects() {
    const auto player = playerPosition();
    if (!player) return;
    bool found = false;
    for (const auto object : asi::getAllObjects()) {
        const auto point = objectPosition(object);
        if (!point) continue;
        const auto dist = distance(*player, *point);
        if (dist > 5) continue;
        const auto model = asi::getObjectModel(object);
        if (!model) continue;
        const auto line = std::format("[DarkGhetto] Рядом найден объект: ID {} (Дистанция: {:.1f}м)", model->id, dist);
        (void)asi::sampAddChatMessage(line, 0xFF29D87E).ok();
        found = true;
    }
    if (!found) {
        (void)asi::sampAddChatMessage("[DarkGhetto] Рядом с вами (в радиусе 5м) нет объектов.", 0xFFAA0000).ok();
    }
}

asi::Task DarkGhetto::interact() {
    double lastInteract = 0;
    for (;;) {
        co_await asi::wait(0);
        if (flag("pritonEnabled") && flag("pritonAutoFarm") && !asi::sampIsDialogActive() &&
            !asi::sampIsChatInputActive() && !asi::isPauseMenuActive() && shouldInteract() && now() - lastInteract > 1) {
            (void)asi::setVirtualKeyDown(0x12, true).ok();
            co_await asi::wait(50);
            (void)asi::setVirtualKeyDown(0x12, false).ok();
            lastInteract = now();
        }
        if (!flag("grafEnabled") || !flag("autoPaint")) continue;
        for (int id = 0; id <= 2304; ++id) {
            if (!asi::sampTextdrawIsExists(id)) continue;
            const auto value = asi::sampTextdrawGetString(id);
            if (!value || !has(*value, "particle:bloodpool_64")) continue;
            const auto lower = static_cast<int>(number("delayMin"));
            const auto upper = static_cast<int>(number("delayMax"));
            const auto delay = std::uniform_int_distribution<>(std::min(lower, upper), std::max(lower, upper))(random_);
            co_await asi::wait(delay);
            (void)asi::sampSendClickTextdraw(id).ok();
        }
    }
}

bool DarkGhetto::shouldInteract() const {
    const auto player = playerPosition();
    if (!player) return false;
    for (int id = 0; id < 2048; ++id) {
        if (!asi::sampIs3dTextDefined(id)) continue;
        const auto label = asi::sampGet3dTextInfoById(id);
        if (!label || distance(*player, label->position) > 2) continue;
        const auto text = plain(label->text);
        if (dillReady(text) || has(text, "Грядка")) return true;
    }
    for (const auto object : asi::getAllObjects()) {
        const auto model = asi::getObjectModel(object);
        if (!model || model->id != 859) continue;
        if (const auto point = objectPosition(object); point && distance(*player, *point) <= 2) return true;
    }
    return false;
}

asi::HookDecision DarkGhetto::filterDialog(asi::net::BitStreamView stream) {
    using asi::HookDecision;
    if (!flag("pritonEnabled") || !flag("pritonAutoFarm")) return HookDecision::pass;
    const auto id = stream.readUInt16();
    if (!id || !stream.ignoreBits(8)) return HookDecision::pass;
    const auto titleSize = stream.readUInt8();
    if (!titleSize) return HookDecision::pass;
    const auto title = stream.readText(*titleSize);
    if (!title) return HookDecision::pass;
    for (int i = 0; i < 2; ++i) {
        const auto size = stream.readUInt8();
        if (!size || !stream.ignoreBits(8u * *size)) return HookDecision::pass;
    }
    const auto body = stream.decodeString(4096);
    if (!body) return HookDecision::pass;
    const auto cleanTitle = plain(*title);
    const auto cleanBody = plain(*body);
    if (!has(cleanTitle, "ФЕРМА УКРОПА") && !has(cleanTitle, "Ферма укропа") &&
        !has(cleanBody, "ФЕРМА УКРОПА") && !has(cleanBody, "ПОСАДИТЬ УКРОП") &&
        !has(cleanBody, "Собрать") && !has(cleanBody, "СОБРАТЬ")) return HookDecision::pass;

    asi::lua_thread::create([this](int value) { return respondToDialog(value); }, static_cast<int>(*id));
    return HookDecision::block;
}

asi::Task DarkGhetto::respondToDialog(int id) {
    co_await asi::wait(20);
    (void)asi::sampSendDialogResponse(id, 1, 0, "").ok();
    (void)asi::sampCloseCurrentDialogWithButton(1).ok();
}

void DarkGhetto::drawEsp() const {
    const bool graffiti = flag("grafEnabled");
    const bool stash = flag("drwhEnabled");
    const bool dill = flag("pritonEnabled") && flag("pritonTracer");
    if ((!graffiti && !stash && !dill) || !asi::sampIsLocalPlayerSpawned() || asi::sampIsScoreboardOpen()) return;
    const auto player = playerPosition();
    if (!player) return;

    const auto keyword = asciiLower(text("keyword"));
    const LabelPattern pattern(keyword);
    const auto minDistance = number("minDist");
    const auto maxDistance = number("maxDist");
    std::vector<Point> found;
    for (int id = 0; id < 2048; ++id) {
        if (!asi::sampIs3dTextDefined(id)) continue;
        const auto label = asi::sampGet3dTextInfoById(id);
        if (!label) continue;
        auto value = plain(label->text);
        std::string_view tag;
        if (graffiti && has(value, "Банда:")) {
            if (flag("grafOnlyAvailable") && has(value, "Повторно закрасить")) continue;
            tag = "Граффити";
            if (const auto newline = value.find('\n'); newline != std::string::npos) value.resize(newline);
        } else if (stash && !keyword.empty() && pattern.matches(asciiLower(value))) {
            tag = "Закладка";
        } else if (dill && dillReady(value)) {
            tag = "Укроп";
            value = "Готов к сбору";
        } else {
            continue;
        }
        const auto dist = distance(*player, label->position);
        if (dist >= minDistance && dist <= maxDistance) {
            found.push_back({dist, tag, std::move(value), label->position});
        }
    }

    auto* draw = ImGui::GetBackgroundDrawList();
    const auto line = packed(color("colLine"));
    const auto writing = packed(color("colText"));
    const bool drawLines = flag("drawLines");
    if (bold_) ImGui::PushFont(bold_);
    for (const auto& item : found) {
        const auto [x, y, z] = item.position;
        if (!asi::isPointOnScreen(x, y, z, 0).value_or(false)) continue;
        const auto point = asi::convert3DCoordsToScreen(x, y, z);
        if (drawLines) draw->AddLine({screen_.width / 2.0f, static_cast<float>(screen_.height)}, {point.x, point.y}, line, 1.5f);
        const auto label = std::format("[{}] {}\n({:.1f}м)", item.tag, item.text, item.distance);
        draw->AddText({point.x + 1, point.y + 1}, 0xAA000000, label.c_str());
        draw->AddText({point.x, point.y}, writing, label.c_str());
    }
    if (bold_) ImGui::PopFont();
    if (!flag("showList") || found.empty()) return;

    std::ranges::sort(found, {}, &Point::distance);
    const float top = screen_.height / 2.0f - found.size() * 12.0f;
    if (heading_) ImGui::PushFont(heading_);
    draw->AddText({25, top - 29}, 0xAA000000, "Цели поблизости:");
    draw->AddText({24, top - 30}, writing, "Цели поблизости:");
    if (heading_) ImGui::PopFont();
    if (bold_) ImGui::PushFont(bold_);
    for (std::size_t i = 0; i < found.size(); ++i) {
        const auto& item = found[i];
        const auto label = std::format("{}. [{}] {} [{:.1f}м]", i + 1, item.tag, item.text, item.distance);
        const float y = top + (i + 1) * 20.0f;
        draw->AddText({25, y + 1}, 0xAA000000, label.c_str());
        draw->AddText({24, y}, writing, label.c_str());
    }
    if (bold_) ImGui::PopFont();
}

DarkGhetto darkGhetto;

}

ASI_PLUGIN("DarkGhetto", "v3.4") {
    asi::script_author("Zhukoff");
    asi::script_description(u8"Граффити, закладки и ферма укропа Arizona RP");
    asi::lua_thread::create([] { return dark_ghetto::darkGhetto.run(); });
}
