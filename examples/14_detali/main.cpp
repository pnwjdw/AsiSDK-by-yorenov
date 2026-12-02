#include <asi/sdk.hpp>

#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace {

constexpr int tuningPacket = 220;
constexpr int showDialogRpc = 61;
constexpr int garageKey = 18;
constexpr int scanStartDelay = 150;
constexpr int exitDelay = 500;

struct Part {
    int category;
    int group;
    int id;
};

struct PartSet {
    const char* name;
    std::array<Part, 10> parts;
};

constexpr PartSet partSets[] = {
    {"Improv", {{{0, 4, 0}, {0, 5, 3}, {0, 6, 6}, {0, 6, 7}, {0, 7, 12},
                {1, 8, 15}, {1, 9, 18}, {1, 10, 21}, {2, 11, 24}, {2, 12, 27}}}},
    {"Sport", {{{0, 4, 1}, {0, 5, 4}, {0, 6, 8}, {0, 6, 9}, {0, 7, 13},
               {1, 8, 16}, {1, 9, 19}, {1, 10, 22}, {2, 11, 25}, {2, 12, 28}}}},
    {"SportPlus", {{{0, 4, 2}, {0, 5, 5}, {0, 6, 10}, {0, 6, 11}, {0, 7, 14},
                   {1, 8, 17}, {1, 9, 20}, {1, 10, 23}, {2, 11, 26}, {2, 12, 29}}}}
};

struct Settings {
    bool categories[std::size(partSets)] = {true, true, true};
    int delay = 100;
    bool singlePart = true;
    bool autoEnter = false;
    bool autoExit = false;
    bool autoPay = false;
};

void setTheme(ImGuiStyle& style) {
    style.Colors[ImGuiCol_Text] = {1.00f, 1.00f, 1.00f, 1.00f};
    style.Colors[ImGuiCol_TextDisabled] = {0.50f, 0.50f, 0.50f, 1.00f};
    style.Colors[ImGuiCol_WindowBg] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_ChildBg] = {0.00f, 0.00f, 0.00f, 0.00f};
    style.Colors[ImGuiCol_PopupBg] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_Border] = {0.43f, 0.43f, 0.50f, 0.50f};
    style.Colors[ImGuiCol_BorderShadow] = {0.00f, 0.00f, 0.00f, 0.00f};
    style.Colors[ImGuiCol_FrameBg] = {0.13f, 0.18f, 0.38f, 0.94f};
    style.Colors[ImGuiCol_FrameBgHovered] = {0.12f, 0.21f, 0.53f, 0.94f};
    style.Colors[ImGuiCol_FrameBgActive] = {0.14f, 0.28f, 0.83f, 0.94f};
    style.Colors[ImGuiCol_TitleBg] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_TitleBgActive] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_TitleBgCollapsed] = {0.00f, 0.00f, 0.00f, 0.51f};
    style.Colors[ImGuiCol_MenuBarBg] = {0.14f, 0.14f, 0.14f, 1.00f};
    style.Colors[ImGuiCol_ScrollbarBg] = {0.00f, 0.00f, 0.00f, 0.53f};
    style.Colors[ImGuiCol_ScrollbarGrab] = {0.17f, 0.19f, 0.29f, 0.94f};
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = {0.41f, 0.41f, 0.41f, 1.00f};
    style.Colors[ImGuiCol_ScrollbarGrabActive] = {0.51f, 0.51f, 0.51f, 1.00f};
    style.Colors[ImGuiCol_CheckMark] = {0.26f, 0.59f, 0.98f, 1.00f};
    style.Colors[ImGuiCol_SliderGrab] = {0.24f, 0.52f, 0.88f, 1.00f};
    style.Colors[ImGuiCol_SliderGrabActive] = {0.26f, 0.59f, 0.98f, 1.00f};
    style.Colors[ImGuiCol_Button] = {0.26f, 0.59f, 0.98f, 0.40f};
    style.Colors[ImGuiCol_ButtonHovered] = {0.26f, 0.59f, 0.98f, 1.00f};
    style.Colors[ImGuiCol_ButtonActive] = {0.06f, 0.53f, 0.98f, 1.00f};
    style.Colors[ImGuiCol_Header] = {0.26f, 0.59f, 0.98f, 0.31f};
    style.Colors[ImGuiCol_HeaderHovered] = {0.26f, 0.59f, 0.98f, 0.80f};
    style.Colors[ImGuiCol_HeaderActive] = {0.26f, 0.59f, 0.98f, 1.00f};
    style.Colors[ImGuiCol_Separator] = {0.43f, 0.43f, 0.50f, 0.50f};
    style.Colors[ImGuiCol_SeparatorHovered] = {0.10f, 0.40f, 0.75f, 0.78f};
    style.Colors[ImGuiCol_SeparatorActive] = {0.10f, 0.40f, 0.75f, 1.00f};
    style.Colors[ImGuiCol_ResizeGrip] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_ResizeGripHovered] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_ResizeGripActive] = {0.05f, 0.10f, 0.28f, 0.94f};
    style.Colors[ImGuiCol_Tab] = {0.25f, 0.33f, 0.63f, 0.94f};
    style.Colors[ImGuiCol_TabHovered] = {0.26f, 0.59f, 0.98f, 0.80f};
    style.Colors[ImGuiCol_TabSelected] = {0.20f, 0.41f, 0.68f, 1.00f};
    style.Colors[ImGuiCol_TabDimmed] = {0.07f, 0.10f, 0.15f, 0.97f};
    style.Colors[ImGuiCol_TabDimmedSelected] = {0.14f, 0.26f, 0.42f, 1.00f};
    style.Colors[ImGuiCol_PlotLines] = {0.61f, 0.61f, 0.61f, 1.00f};
    style.Colors[ImGuiCol_PlotLinesHovered] = {1.00f, 0.43f, 0.35f, 1.00f};
    style.Colors[ImGuiCol_PlotHistogram] = {0.90f, 0.70f, 0.00f, 1.00f};
    style.Colors[ImGuiCol_PlotHistogramHovered] = {1.00f, 0.60f, 0.00f, 1.00f};
    style.Colors[ImGuiCol_TextSelectedBg] = {0.26f, 0.59f, 0.98f, 0.35f};
    style.Colors[ImGuiCol_DragDropTarget] = {1.00f, 1.00f, 0.00f, 0.90f};
    style.Colors[ImGuiCol_NavCursor] = {0.26f, 0.59f, 0.98f, 1.00f};
    style.Colors[ImGuiCol_NavWindowingHighlight] = {1.00f, 1.00f, 1.00f, 0.70f};
    style.Colors[ImGuiCol_NavWindowingDimBg] = {0.80f, 0.80f, 0.80f, 0.20f};
    style.Colors[ImGuiCol_ModalWindowDimBg] = {0.80f, 0.80f, 0.80f, 0.35f};
}

void centerText(const char* text) {
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(text).x) * 0.5f);
    ImGui::TextUnformatted(text);
}

void question(const char* text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    if (!ImGui::IsItemHovered() || !ImGui::BeginTooltip()) return;

    ImGui::PushTextWrapPos(450.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

void sendShopAction(std::string_view action) {
    asi::BitStream packet;
    if (!packet.writeUInt8(tuningPacket) || !packet.writeUInt8(18)
        || !packet.writeUInt16(static_cast<std::uint16_t>(action.size()))
        || !packet.writeString(action) || !packet.writeUInt32(0)) {
        return;
    }
    const auto sent = asi::raknetSendBitStream(packet);
    if (!sent) asi::log::warn(sent.error().message);
}

bool garageEntryNearby() {
    const auto player = asi::getCharCoordinates(asi::playerPed());
    if (!player) return false;

    for (int id = 0; id <= 2048; ++id) {
        const auto labelId = asi::samp::TextLabelId(id);
        if (!asi::sampIs3dTextDefined(labelId)) continue;

        const auto label = asi::sampGet3dTextInfoById(labelId);
        if (!label || label->text.find("Для въезда в гараж") == std::string::npos) continue;

        const auto& position = label->position;
        const auto dx = player->positionX - position.x;
        const auto dy = player->positionY - position.y;
        const auto dz = player->positionZ - position.z;
        if (dx * dx + dy * dy + dz * dz < 16.0f) return true;
    }
    return false;
}

std::string_view firstViewName(std::string_view text) {
    std::size_t next = 0;
    while (true) {
        const auto start = text.find("[\"", next);
        if (start == std::string_view::npos) return {};

        const auto end = text.find('"', start + 2);
        if (end == std::string_view::npos) return {};
        if (end > start + 2 && text.substr(end + 1).starts_with("]")) {
            return text.substr(start + 2, end - start - 2);
        }
        next = start + 2;
    }
}

class TuningShop {
public:
    void start() {
        asi::net::onReceivePacket(tuningPacket, [this](asi::net::NetMessage& message) {
            std::string text;
            auto payload = message.payload();
            text.reserve(payload.bytesUsed());
            while (payload.unreadBits() >= 8) {
                const auto byte = payload.readUInt8();
                if (!byte) break;
                if (*byte >= 32 && *byte != '%') text.push_back(static_cast<char>(*byte));
            }

            if (asi::isGameThread()) {
                onShopMessage(text);
            } else {
                asi::post_to_game_thread([this, text = std::move(text)] { onShopMessage(text); });
            }
            return asi::HookDecision::pass;
        });
        asi::net::onReceiveRpc(showDialogRpc, [this](asi::net::NetMessage& message) {
            return onDialog(message.payload());
        });
        asi::gui::onInitialize([] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
        });
        asi::gui::onFrame([this] {
            draw();
            ImGui::GetIO().MouseDrawCursor = menuOpen_ && asi::isGameWindowForeground();
        });
        asi::onExitScript([this](bool) {
            if (keyPressed_) (void)asi::setGameKeyState(garageKey, 0);
        });

        asi::lua_thread::create([this]() -> asi::Task {
            co_await asi::sampReady();
            const auto command = asi::sampRegisterChatCommand("detali", [this](std::string_view) {
                setMenuOpen(!menuOpen_);
            });
            if (!command) asi::log::error(command.error().message);

            while (true) {
                co_await asi::wait(0);
                if (!settings_.autoEnter || !garageEntryNearby()) continue;
                keyPressed_ = true;
                (void)asi::setGameKeyState(garageKey, 255);
                co_await asi::wait(0);
                (void)asi::setGameKeyState(garageKey, 0);
                keyPressed_ = false;
            }
        });
    }

private:
    void onShopMessage(std::string_view text) {
        if (!settings_.categories[0] && !settings_.categories[1] && !settings_.categories[2]) return;

        if (firstViewName(text) == "TuningStation") {
            asi::lua_thread::create([this] { return scanParts(); });
        }
        if (text.find("event.tuning.updateCart") != std::string_view::npos && settings_.singlePart) {
            stopScanning_ = true;
            asi::print("STOP");
        }
    }

    asi::HookDecision onDialog(asi::net::BitStreamView payload) {
        const auto id = payload.readUInt16();
        if (!id || !payload.readUInt8()) return asi::HookDecision::pass;

        for (int index = 0; index < 3; ++index) {
            const auto length = payload.readUInt8();
            if (!length || !payload.ignoreBits(*length * 8u)) return asi::HookDecision::pass;
        }
        const auto body = payload.decodeString(4096);
        if (!body) return asi::HookDecision::pass;

        static const std::string cartInGameEncoding = asi::Text(u8"корзине").toGame();
        if (body->find("корзине") == std::string::npos
            && body->find(cartInGameEncoding) == std::string::npos) return asi::HookDecision::pass;

        const auto confirm = [dialog = asi::samp::DialogId(*id)] {
            (void)asi::sampSendDialogResponse(dialog, 1, -1, "");
            (void)asi::sampCloseCurrentDialogWithButton(0);
            asi::print("Pursed");
        };
        if (asi::isGameThread()) confirm();
        else asi::post_to_game_thread(confirm);
        return asi::HookDecision::block;
    }

    asi::Task scanParts() {
        co_await asi::wait(scanStartDelay);
        for (std::size_t index = 0; index < std::size(partSets); ++index) {
            if (!settings_.categories[index]) continue;

            for (const Part& part : partSets[index].parts) {
                if (stopScanning_) break;
                sendShopAction(std::format("updateCategory|{{\"category\": {}}}", part.category));
                sendShopAction(std::format("updateCategory|{{\"category\": {}}}", part.group));
                sendShopAction(std::format("updateDashboard|{{\"component\": {}}}", part.id));
                sendShopAction(std::format("cartAdd|{{\"component\": {}}}", part.id));
                if (settings_.autoPay) sendShopAction("purchase");
                co_await asi::wait(settings_.delay);
            }
        }
        if (settings_.autoExit) {
            co_await asi::wait(exitDelay);
            sendShopAction("exit");
        }
    }

    void setMenuOpen(bool open) {
        menuOpen_ = open;
        (void)asi::gui::setInputCapture(open);
    }

    void drawSettings() {
        centerText("Настройки");
        for (std::size_t index = 0; index < std::size(partSets); ++index) {
            if (index != 0) ImGui::SameLine(index == 1 ? 120.0f : 200.0f);
            auto& enabled = settings_.categories[index];
            if (ImGui::RadioButton(partSets[index].name, enabled)) enabled = !enabled;
        }
        ImGui::SliderInt("Задержка", &settings_.delay, 0, 500);
        const auto delayHint = std::format(
            "Время которое будет потрачено на перебор одной детали\nРаботает по принципу - 1 деталь на {} ms",
            settings_.delay);
        question(delayHint.c_str());
        ImGui::Checkbox("Одна деталь", &settings_.singlePart);
        question("Ловит только одну деталь вместо двух");
        int duration = scanStartDelay;
        for (std::size_t index = 0; index < std::size(partSets); ++index) {
            if (settings_.categories[index]) duration += settings_.delay * static_cast<int>(partSets[index].parts.size());
        }
        ImGui::Text("Время перебора выбранных категорий: ~%dms", duration);
    }

    void drawAutomation() {
        centerText("Автоматизация");
        ImGui::Checkbox("Авто H", &settings_.autoEnter);
        question("Флудит H что бы заехать раньше всех! \nРаботает по поиску текста о возвожности заехать\n"
                 "Если у вас не работает - скачайте фикс на 3D Text");
        ImGui::SameLine();
        ImGui::Checkbox("Авто Выезд", &settings_.autoExit);
        question("Автоматически выезжает из магазина после того как перебрал все делати\n с задержкой в 0.5 секунды");
        ImGui::Checkbox("Авто Оплата", &settings_.autoPay);
        question("Автоматически оплачивает товары попавшие в корзину");
    }

    void draw() {
        if (!menuOpen_) return;

        ImGuiStyle& style = ImGui::GetStyle();
        const ImGuiStyle previousStyle = style;
        setTheme(style);

        const auto resolution = asi::getScreenResolution();
        ImGui::SetNextWindowPos({resolution.width * 0.5f, resolution.height * 0.5f}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({300.0f, 300.0f}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("[Arizona RP || Rodina RP]", &menuOpen_, ImGuiWindowFlags_NoSavedSettings)) {
            if (ImGui::BeginChild("##title", {-1.0f, 30.0f}, ImGuiChildFlags_Borders)) {
                centerText("Ловля тюнинга на [Arizona RP || Rodina RP]");
            }
            ImGui::EndChild();
            if (ImGui::BeginChild("##settings", {-1.0f, 120.0f}, ImGuiChildFlags_Borders)) drawSettings();
            ImGui::EndChild();
            if (ImGui::BeginChild("##automation", {-1.0f, -1.0f}, ImGuiChildFlags_Borders)) drawAutomation();
            ImGui::EndChild();
        }
        ImGui::End();
        style = previousStyle;
        if (!menuOpen_) setMenuOpen(false);
    }

    Settings settings_;
    bool menuOpen_ = false;
    bool stopScanning_ = false;
    bool keyPressed_ = false;
};

TuningShop shop;

}

ASI_PLUGIN("Detali", "1.0") {
    asi::script_description(u8"Ловля тюнинга на Arizona RP и Rodina RP");
    shop.start();
}
