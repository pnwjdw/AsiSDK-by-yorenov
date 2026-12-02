#include <asi/sdk.hpp>

#include <array>
#include <cstdint>
#include <format>
#include <regex>
#include <string>
#include <string_view>

namespace {

struct Gang {
    std::string_view name;
    asi::Color color;
};

constexpr std::array gangs{
    Gang{"The Rifa", 0xFF6666FF}, Gang{"Grove Street", 0xFF009327},
    Gang{"East Side Ballas", 0xFFCC00CC}, Gang{"Night Wolves", 0xFF594F4F},
    Gang{"Los Santos Vagos", 0xFFD1DB1C}, Gang{"Varrios Los Aztecas", 0xFF00FFE2}
};

const Gang* findGang(std::string_view text) {
    for (const auto& gang : gangs) {
        if (text.find(gang.name) != std::string_view::npos) return &gang;
    }
    return nullptr;
}

std::string_view firstLine(std::string_view text) {
    const auto start = text.find_first_not_of("\r\n");
    if (start == std::string_view::npos) return {};
    const auto end = text.find_first_of("\r\n", start);
    if (end != std::string_view::npos && end + 1 < text.size()) return {};
    return text.substr(start, end - start);
}

void announce(std::string_view feature, bool enabled) {
    (void)asi::printString(std::format("{} {}", feature, enabled ? "~g~enable" : "~r~disable"), 1700).ok();
}

class GhettoGraffiti {
public:
    asi::Task run() {
        co_await asi::sampReady();
        graffitiFont_ = asi::renderCreateFont("ShellyAllegroC", 8, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
        stashFont_ = asi::renderCreateFont("ShellyAllegroC", 8, asi::FontBold | asi::FontBorder).value_or(asi::DxFont{});
        (void)asi::sampRegisterChatCommand("graf", [this](std::string_view) {
            showGraffiti_ = !showGraffiti_;
            announce("render graffiti", showGraffiti_);
        }).ok();
        (void)asi::sampRegisterChatCommand("zak", [this](std::string_view) {
            showStash_ = !showStash_;
            announce("zakladka", showStash_);
        }).ok();
        (void)asi::sampRegisterChatCommand("gauto", [this](std::string_view) {
            autoPaint_ = !autoPaint_;
            if (autoPaint_) nextClick_ = 0;
            announce("auto graffiti", autoPaint_);
        }).ok();

        for (;;) {
            co_await asi::wait(0);
            if (autoPaint_) autoPaint();
            if (showGraffiti_) visitLabels([this](const auto& label) { renderGraffiti(label); });
            if (showStash_) visitLabels([this](const auto& label) { renderStash(label); });
        }
    }

private:
    asi::DxFont graffitiFont_;
    asi::DxFont stashFont_;
    std::int64_t nextClick_ = 0;
    bool showGraffiti_ = false;
    bool showStash_ = false;
    bool autoPaint_ = true;

    void autoPaint() {
        const auto timer = asi::getGameTimer();
        if (!timer || *timer < nextClick_) return;
        for (int id = 0; id <= 2304; ++id) {
            if (!asi::sampTextdrawIsExists(id)) continue;
            const auto text = asi::sampTextdrawGetString(id);
            if (!text || text->find("particle:bloodpool_64") == std::string::npos) continue;

            (void)asi::sampSendClickTextdraw(id).ok();
            nextClick_ = static_cast<std::int64_t>(*timer) + 100;
            return;
        }
    }

    template <class Visitor>
    static void visitLabels(Visitor visit) {
        for (int id = 0; id <= 2048; ++id) {
            if (!asi::sampIs3dTextDefined(id)) continue;
            if (const auto label = asi::sampGet3dTextInfoById(id)) visit(*label);
        }
    }

    void renderGraffiti(const asi::samp::TextLabelInfo& label) const {
        const auto* gang = findGang(label.text);
        if (!gang) return;
        static const std::regex colorTag(R"(\{[0-9A-Fa-f]{6}\})");
        const auto clean = std::regex_replace(label.text, colorTag, "");
        const auto line = firstLine(clean);
        if (line.find(':') == std::string_view::npos) return;

        const auto& pos = label.position;
        if (!asi::isPointOnScreen(pos.x, pos.y, pos.z, 3.0f).value_or(false)) return;
        const auto player = asi::getCharCoordinates(asi::playerPed());
        if (!player) return;
        const auto playerScreen = asi::convert3DCoordsToScreen(player->positionX, player->positionY, player->positionZ);
        const auto distance = asi::getDistanceBetweenCoords3d(player->positionX, player->positionY, player->positionZ,
                                                            pos.x, pos.y, pos.z);
        if (!distance) return;

        static const std::regex labelPattern(R"(:\s*(.+))");
        std::match_results<std::string_view::const_iterator> match;
        const bool found = std::regex_search(line.begin(), line.end(), match, labelPattern);
        const auto graffitiName = found ? std::string_view(match[1].first, match[1].second) : gang->name;
        const auto point = asi::convert3DCoordsToScreen(pos.x, pos.y, pos.z);
        (void)asi::renderDrawLine(point.x, point.y, playerScreen.x, playerScreen.y, 1.5f, gang->color).ok();
        (void)asi::renderFontDrawText(graffitiFont_, std::format("{} [{:.1f}m]", graffitiName, *distance),
                                      point.x + 5, point.y - 12, gang->color).ok();
    }

    void renderStash(const asi::samp::TextLabelInfo& label) const {
        const auto& pos = label.position;
        if (label.text.find("Закладка") == std::string::npos ||
            !asi::isPointOnScreen(pos.x, pos.y, pos.z, 3.0f).value_or(false)) return;
        const auto player = asi::getCharCoordinates(asi::playerPed());
        if (!player) return;
        const auto point = asi::convert3DCoordsToScreen(pos.x, pos.y, pos.z);
        const auto playerScreen = asi::convert3DCoordsToScreen(player->positionX, player->positionY, player->positionZ);
        (void)asi::renderDrawLine(point.x, point.y, playerScreen.x, playerScreen.y, 1.5f, 0xFF9FD166).ok();
        (void)asi::renderFontDrawText(stashFont_, "{9fd166}Закладка", point.x, point.y, 0xFFFFFFFF).ok();
    }
};

GhettoGraffiti ghetto;

}

ASI_PLUGIN("GhettoGraffiti", "1.0") {
    asi::script_description(u8"Рендер граффити и закладок, автозакраска граффити Arizona RP");
    asi::lua_thread::create([] { return ghetto.run(); });
}
