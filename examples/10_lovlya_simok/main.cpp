#include <asi/sdk.hpp>

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr int kCefPacket = 215;
constexpr std::uint16_t kCefCall = 2;
constexpr std::string_view kResponseFunction = "OnDialogResponse";
constexpr std::string_view kDialogQueue = "window.addDialogInQueue";
constexpr std::string_view kDialogIdPrefix = "addDialogInQueue('[";
constexpr std::string_view kDialogTypePrefix = "addDialogInQueue('[0,";
constexpr std::uint8_t kIntArgument = 'd';
constexpr std::uint8_t kStringArgument = 's';
constexpr double kAnswerTimeout = 1.0;

const std::vector<std::string> kDefaultNumbers{"111111", "222222", "333333", "444444", "555555", "666666", "777777", "888888", "999999"};

constexpr ImVec4 kMenuBackground{0.05f, 0.05f, 0.05f, 0.92f};
constexpr ImVec4 kMenuAccent{0.90f, 0.90f, 0.90f, 1.0f};
constexpr ImVec4 kTextColor{0.93f, 0.95f, 0.98f, 1.0f};
constexpr ImVec4 kMutedColor{0.55f, 0.60f, 0.68f, 1.0f};
constexpr ImVec4 kSuccessColor{0.28f, 0.88f, 0.58f, 1.0f};
constexpr ImVec4 kDangerColor{1.00f, 0.38f, 0.42f, 1.0f};

enum class Answer { none, success, fail };

struct State {
    bool window = false;
    bool useDefault = true;
    char custom[512] = "";
    bool running = false;
    bool cyclic = false;
    std::vector<std::string> numbers;
    std::size_t next = 0;
    std::string current;
    Answer answer = Answer::none;
    int dialogId = 0;
    asi::TaskHandle worker;
};

State g;

ImVec4 withAlpha(ImVec4 color, float alpha) { return ImVec4(color.x, color.y, color.z, alpha); }

ImVec4 lighter(ImVec4 color, float amount, float alpha) { return ImVec4(color.x + amount, color.y + amount, color.z + amount, alpha); }

void chat(const std::string& text) {
    auto shown = asi::sampAddChatMessage("{00FF00}[LovlyaSimok]{FFFFFF} " + text, 0xFFFFFFFF);
    if (!shown) asi::log::warn(shown.error().message);
}

bool flatButton(std::string_view label, float width, float height, ImVec4 tint) {
    std::string id(label);
    std::string_view text = label.substr(0, label.find("##"));
    ImVec2 position = ImGui::GetCursorScreenPos();
    float realWidth = width < 0.0f ? ImGui::GetContentRegionAvail().x : width;
    bool clicked = ImGui::InvisibleButton(id.c_str(), ImVec2(realWidth, height));
    float alpha = ImGui::IsItemActive() ? 0.28f : ImGui::IsItemHovered() ? 0.16f : 0.05f;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(position, ImVec2(position.x + realWidth, position.y + height), ImGui::ColorConvertFloat4ToU32(withAlpha(tint, alpha)), 9.0f);
    ImVec2 size = ImGui::CalcTextSize(text.data(), text.data() + text.size());
    draw->AddText(ImVec2(position.x + (realWidth - size.x) / 2.0f, position.y + (height - size.y) / 2.0f), ImGui::ColorConvertFloat4ToU32(kTextColor), text.data(), text.data() + text.size());
    return clicked;
}

bool toggleSwitch(const char* label, bool& value) {
    constexpr float kWidth = 36.0f;
    constexpr float kHeight = 20.0f;
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - kWidth);
    ImVec2 position = ImGui::GetCursorScreenPos();
    ImGui::PushID(&value);
    bool clicked = ImGui::InvisibleButton("##switch", ImVec2(kWidth, kHeight));
    ImGui::PopID();
    if (clicked) value = !value;
    ImU32 on = IM_COL32(static_cast<int>(kMenuAccent.x * 255), static_cast<int>(kMenuAccent.y * 255), static_cast<int>(kMenuAccent.z * 255), static_cast<int>(0.90f * 255));
    ImU32 background = value ? on : ImGui::IsItemHovered() ? 0xFF4D5056u : 0xFF3D4045u;
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(position, ImVec2(position.x + kWidth, position.y + kHeight), background, kHeight / 2.0f);
    float knob = position.x + kHeight / 2.0f + (value ? kWidth - kHeight : 0.0f);
    draw->AddCircleFilled(ImVec2(knob, position.y + kHeight / 2.0f), kHeight / 2.0f - 2.0f, 0xFFF8FAF5u, 20);
    return clicked;
}

asi::Result<void> sendDialogResponse(int dialogId, std::string_view text) {
    asi::BitStream bs;
    try {
        bs.writeUInt8(static_cast<std::uint8_t>(kCefPacket)).value();
        bs.writeUInt16(kCefCall).value();
        bs.writeUInt32(0).value();
        bs.writeUInt32(static_cast<std::uint32_t>(kResponseFunction.size())).value();
        bs.writeString(kResponseFunction).value();
        bs.writeUInt32(8).value();
        bs.writeUInt8(kIntArgument).value();
        bs.writeInt32(dialogId).value();
        bs.writeUInt8(kIntArgument).value();
        bs.writeInt32(1).value();
        bs.writeUInt8(kIntArgument).value();
        bs.writeInt32(-1).value();
        bs.writeUInt8(kStringArgument).value();
        bs.writeUInt32(static_cast<std::uint32_t>(text.size())).value();
        bs.writeString(text).value();
    } catch (const asi::Exception& error) {
        return error.error();
    }
    return asi::raknetSendBitStream(bs);
}

std::optional<std::string_view> digitsAfter(std::string_view text, std::string_view prefix) {
    for (std::size_t at = text.find(prefix); at != std::string_view::npos; at = text.find(prefix, at + 1)) {
        std::size_t start = at + prefix.size();
        std::size_t end = start;
        while (end < text.size() && text[end] >= '0' && text[end] <= '9') ++end;
        if (end > start) return text.substr(start, end - start);
    }
    return std::nullopt;
}

void readCefPacket(asi::net::BitStreamView packet) {
    if (!packet.readUInt8()) return;
    auto call = packet.readUInt16();
    if (!packet.readUInt32()) return;
    auto count = packet.readUInt8();
    if (!call || !count || *call != kCefCall || *count == 0 || *count >= 128) return;
    std::string script;
    for (int i = 0; i < *count; ++i) {
        auto length = packet.readInt32();
        if (!length || *length < 0 || *length > 20000) break;
        auto part = packet.readBytesAsString(static_cast<std::size_t>(*length));
        if (!part) break;
        script += *part;
    }
    if (script.find(kDialogQueue) == std::string::npos) return;
    if (auto id = digitsAfter(script, kDialogIdPrefix)) {
        int value = 0;
        auto [end, error] = std::from_chars(id->data(), id->data() + id->size(), value);
        if (error == std::errc()) g.dialogId = value;
    }
    if (auto type = digitsAfter(script, kDialogTypePrefix)) {
        if (*type == "0") g.answer = Answer::success;
        else if (*type == "1") g.answer = Answer::fail;
    }
}

std::vector<std::string> collectNumbers() {
    if (g.useDefault) return kDefaultNumbers;
    std::vector<std::string> numbers;
    std::string number;
    auto flush = [&] {
        if (!number.empty()) numbers.push_back(number);
        number.clear();
    };
    for (const char* c = g.custom; *c; ++c) {
        if (*c == ',') flush();
        else if (*c != ' ' && *c != '\t' && *c != '\r' && *c != '\n' && *c != '\v' && *c != '\f') number.push_back(*c);
    }
    flush();
    return numbers;
}

asi::Task bruteForce() {
    while (g.running) {
        if (g.next >= g.numbers.size()) {
            if (!g.cyclic) break;
            g.next = 0;
            co_await asi::wait(1000);
            continue;
        }
        g.current = g.numbers[g.next++];
        g.answer = Answer::none;
        auto sent = sendDialogResponse(g.dialogId, g.current);
        if (!sent) {
            chat("перебор остановлен: " + sent.error().message);
            break;
        }
        double deadline = asi::localClock() + kAnswerTimeout;
        while (g.running && g.answer == Answer::none && asi::localClock() < deadline) co_await asi::wait(10);
        if (g.answer == Answer::success) {
            chat("УСПЕХ! Номер " + g.current + " куплен!");
            break;
        }
        co_await asi::wait(200);
    }
    g.running = false;
}

void startBrute(bool cyclic) {
    if (g.running) return;
    auto numbers = collectNumbers();
    if (numbers.empty()) {
        chat("список номеров пуст");
        return;
    }
    g.worker.terminate();
    g.numbers = std::move(numbers);
    g.next = 0;
    g.current.clear();
    g.cyclic = cyclic;
    g.answer = Answer::none;
    g.running = true;
    g.worker = asi::lua_thread::create(bruteForce);
}

void stopBrute() {
    g.running = false;
    g.worker.terminate();
}

void toggleWindow() {
    g.window = !g.window;
    auto captured = asi::gui::setInputCapture(g.window, false);
    if (!captured) asi::log::warn(captured.error().message);
}

void applyStyle() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    io.IniFilename = nullptr;
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 14.0f;
    style.ChildRounding = 10.0f;
    style.FrameRounding = 8.0f;
    style.PopupRounding = 10.0f;
    style.WindowPadding = ImVec2(14.0f, 14.0f);
    style.FramePadding = ImVec2(11.0f, 8.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);
    style.WindowBorderSize = 0.0f;
    style.ChildBorderSize = 1.0f;
    style.Colors[ImGuiCol_WindowBg] = kMenuBackground;
    style.Colors[ImGuiCol_ChildBg] = lighter(kMenuBackground, 0.03f, kMenuBackground.w);
    style.Colors[ImGuiCol_Border] = withAlpha(kMenuAccent, 0.35f);
    style.Colors[ImGuiCol_Text] = kTextColor;
}

void drawWindow() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    if (!g.window || asi::isPauseMenuActive()) return;
    auto screen = asi::getScreenResolution();
    ImGui::SetNextWindowSize(ImVec2(380, 340), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(screen.width / 2.0f, screen.height / 2.0f), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, kMenuBackground);
    ImGui::Begin("##brute_main", &g.window, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse);
    if (ImGui::IsWindowHovered() && !ImGui::IsWindowFocused()) ImGui::SetWindowFocus();

    ImGui::TextColored(kMenuAccent, "ЛОВЛЯ НОМЕРОВ");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, lighter(kMenuBackground, 0.03f, 0.95f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 12.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_Border, withAlpha(kMenuAccent, 0.18f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 16));

    ImGui::BeginChild("##content", ImVec2(-1, -1), ImGuiChildFlags_Borders);
    toggleSwitch("Стандартные (111111-999999)", g.useDefault);
    ImGui::Spacing();
    if (!g.useDefault) {
        ImGui::TextColored(kMutedColor, "Свои номера (через запятую):");
        ImGui::PushItemWidth(-1);
        ImGui::InputText("##custom", g.custom, sizeof(g.custom));
        ImGui::PopItemWidth();
        ImGui::Spacing();
    }
    if (!g.running) {
        if (flatButton("НАЧАТЬ ПЕРЕБОР", -1, 40, kMenuAccent)) startBrute(false);
        ImGui::Spacing();
        if (flatButton("ЦИКЛИЧЕСКИЙ ПЕРЕБОР", -1, 40, kMenuAccent)) startBrute(true);
    } else {
        ImGui::TextColored(kSuccessColor, "ИДЕТ ПЕРЕБОР...");
        ImGui::Spacing();
        std::string current = "Текущий: " + (g.current.empty() ? std::string("—") : g.current);
        ImGui::TextColored(kTextColor, "%s", current.c_str());
        ImGui::Spacing();
        if (flatButton("ОСТАНОВИТЬ##stop", -1, 40, kDangerColor)) stopBrute();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar(3);
    ImGui::PopStyleColor(2);

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(1);
    io.MouseDrawCursor = g.window && asi::isGameWindowForeground();
}

}

ASI_PLUGIN("LovlyaSimok", "1.0") {
    asi::script_description(u8"Ловля номеров: перебор ответов CEF-диалога (пакет 215), окно ImGui по F4 и /lovlyasimok");
    if (!asi::isSampLoaded()) {
        asi::print("SA-MP не загружен, LovlyaSimok не запускается");
        return;
    }

    asi::gui::onInitialize(applyStyle);
    asi::gui::onFrame(drawWindow);
    asi::net::onReceivePacket(kCefPacket, [](asi::net::NetMessage& message) {
        readCefPacket(message.payload());
        return asi::HookDecision::pass;
    });

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampReady();
        chat("Загружен. Активация: {FFFF00}F4 {FFFFFF}или {FFFF00}/lovlyasimok");
        auto command = asi::sampRegisterChatCommand("lovlyasimok", [](std::string_view) { toggleWindow(); });
        if (!command) asi::log::error("команда /lovlyasimok не зарегистрирована: " + command.error().message);
        while (true) {
            co_await asi::wait(0);
            if (asi::wasKeyPressed(asi::Key::F4) && !asi::sampIsChatInputActive() && !asi::isSampfuncsConsoleActive()) toggleWindow();
        }
    });
}
