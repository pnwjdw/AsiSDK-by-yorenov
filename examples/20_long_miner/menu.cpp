#include "miner.hpp"

#include <algorithm>
#include <format>

#include <windows.h>

namespace longminer {
namespace {

constexpr ImVec4 accent{0.20f, 0.90f, 0.76f, 1};
constexpr ImVec4 muted{0.45f, 0.50f, 0.58f, 1};
constexpr std::array tabs{"Основное", "Руда", "Статистика", "Настройки", "Telegram"};

bool tabButton(const char* label, bool active) {
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(0.08f, 0.70f, 0.62f, 0.90f) : ImVec4(0.10f, 0.11f, 0.14f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(0.10f, 0.78f, 0.70f, 1) : ImVec4(0.16f, 0.18f, 0.22f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, active ? ImVec4(0.06f, 0.62f, 0.56f, 1) : ImVec4(0.12f, 0.60f, 0.55f, 0.8f));
    const bool clicked = ImGui::Button(label, {170, 40});
    ImGui::PopStyleColor(3);
    return clicked;
}

void section(const char* label) {
    ImGui::TextColored(accent, "%s", label);
    ImGui::Separator();
    ImGui::Spacing();
}

void card(const char* label, const std::string& value, float width) {
    ImGui::PushID(label);
    if (ImGui::BeginChild("##card", {width, 74}, ImGuiChildFlags_Borders)) {
        ImGui::TextColored({0.55f, 0.60f, 0.68f, 1}, "%s", label);
        ImGui::Spacing();
        ImGui::TextColored(accent, "%s", value.c_str());
    }
    ImGui::EndChild();
    ImGui::PopID();
}

void card(const char* label, long long value, float width) { card(label, std::to_string(value), width); }

}

void Miner::initializeMenu() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 4;
    style.WindowTitleAlign = {0.5f, 0.5f};
    style.FrameRounding = 4;
    style.ItemSpacing = {10, 5};
    style.ScrollbarSize = 15;
    style.ScrollbarRounding = 0;
    style.GrabMinSize = 9.6f;
    style.GrabRounding = 1;
    style.WindowPadding = {10, 10};
    style.AntiAliasedLines = true;
    style.FramePadding = {5, 4};
    style.DisplayWindowPadding = {27, 27};
    style.DisplaySafeAreaPadding = {5, 5};
    style.ButtonTextAlign = {0.5f, 0.5f};
    style.IndentSpacing = 12;
    style.Alpha = 1;

    constexpr ImVec4 normal{0.13f, 0.75f, 0.55f, 0.40f};
    constexpr ImVec4 hover{0.13f, 0.75f, 0.75f, 0.60f};
    constexpr ImVec4 active{0.13f, 0.75f, 1.0f, 0.80f};
    constexpr std::array colors{
        std::pair{ImGuiCol_Text, ImVec4{1, 1, 1, 1}},
        std::pair{ImGuiCol_TextDisabled, ImVec4{0.5f, 0.5f, 0.5f, 1}},
        std::pair{ImGuiCol_WindowBg, ImVec4{0.06f, 0.06f, 0.06f, 0.94f}},
        std::pair{ImGuiCol_PopupBg, ImVec4{0.08f, 0.08f, 0.08f, 0.94f}},
        std::pair{ImGuiCol_Border, ImVec4{0.43f, 0.43f, 0.5f, 0.5f}},
        std::pair{ImGuiCol_BorderShadow, ImVec4{0, 0, 0, 0}},
        std::pair{ImGuiCol_FrameBg, ImVec4{0.44f, 0.44f, 0.44f, 0.60f}},
        std::pair{ImGuiCol_FrameBgHovered, ImVec4{0.57f, 0.57f, 0.57f, 0.7f}},
        std::pair{ImGuiCol_FrameBgActive, ImVec4{0.76f, 0.76f, 0.76f, 0.8f}},
        std::pair{ImGuiCol_TitleBg, ImVec4{0.04f, 0.04f, 0.04f, 1}},
        std::pair{ImGuiCol_TitleBgActive, ImVec4{0.16f, 0.16f, 0.16f, 1}},
        std::pair{ImGuiCol_TitleBgCollapsed, ImVec4{0, 0, 0, 0.6f}},
        std::pair{ImGuiCol_MenuBarBg, ImVec4{0.14f, 0.14f, 0.14f, 1}},
        std::pair{ImGuiCol_ScrollbarBg, ImVec4{0.02f, 0.02f, 0.02f, 0.53f}},
        std::pair{ImGuiCol_ScrollbarGrab, ImVec4{0.31f, 0.31f, 0.31f, 1}},
        std::pair{ImGuiCol_ScrollbarGrabHovered, ImVec4{0.41f, 0.41f, 0.41f, 1}},
        std::pair{ImGuiCol_ScrollbarGrabActive, ImVec4{0.51f, 0.51f, 0.51f, 1}},
        std::pair{ImGuiCol_CheckMark, ImVec4{0.13f, 0.75f, 0.55f, 0.8f}},
        std::pair{ImGuiCol_SliderGrab, ImVec4{0.13f, 0.75f, 0.75f, 0.8f}},
        std::pair{ImGuiCol_SliderGrabActive, active},
        std::pair{ImGuiCol_Button, normal},
        std::pair{ImGuiCol_ButtonHovered, hover},
        std::pair{ImGuiCol_ButtonActive, active},
        std::pair{ImGuiCol_Header, normal},
        std::pair{ImGuiCol_HeaderHovered, hover},
        std::pair{ImGuiCol_HeaderActive, active},
        std::pair{ImGuiCol_Separator, normal},
        std::pair{ImGuiCol_SeparatorHovered, hover},
        std::pair{ImGuiCol_SeparatorActive, active},
        std::pair{ImGuiCol_ResizeGrip, normal},
        std::pair{ImGuiCol_ResizeGripHovered, hover},
        std::pair{ImGuiCol_ResizeGripActive, active},
        std::pair{ImGuiCol_PlotLines, ImVec4{0.61f, 0.61f, 0.61f, 1}},
        std::pair{ImGuiCol_PlotLinesHovered, ImVec4{1, 0.43f, 0.35f, 1}},
        std::pair{ImGuiCol_PlotHistogram, ImVec4{0.90f, 0.70f, 0, 1}},
        std::pair{ImGuiCol_PlotHistogramHovered, ImVec4{1, 0.60f, 0, 1}},
        std::pair{ImGuiCol_TextSelectedBg, ImVec4{0.26f, 0.59f, 0.98f, 0.35f}},
    };
    for (const auto& [key, color] : colors) style.Colors[key] = color;

    wchar_t windows[MAX_PATH]{};
    const auto length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return;
    const auto path = std::filesystem::path(windows) / L"Fonts" / L"trebucbd.ttf";
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) return;
    const auto name = asi::text::narrow(path.native());
    if (auto* font = io.Fonts->AddFontFromFileTTF(name.c_str(), 14, nullptr, io.Fonts->GetGlyphRangesCyrillic())) {
        io.FontDefault = font;
    }
}

void Miner::drawMenu() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    setMenu(menu_);
    if (!menu_) return;
    const auto [width, height] = asi::getScreenResolution();
    ImGui::SetNextWindowPos({width / 2.0f, height / 2.0f}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({820, 520}, ImGuiCond_FirstUseEver);
    const bool visible = ImGui::Begin("##LongMinerMain", &menu_, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar);
    if (visible) {
        if (ImGui::BeginChild("##sidebar", {185, 500}, ImGuiChildFlags_Borders)) {
            ImGui::SetCursorPosY(18);
            ImGui::TextColored({0.20f, 0.95f, 0.78f, 1}, "LongMiner");
            ImGui::TextColored(muted, "AUTO MINE");
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            for (int i = 0; i < tabs.size(); ++i) {
                if (tabButton(tabs[i], i == tab_)) tab_ = i;
            }
            ImGui::SetCursorPosY(425);
            ImGui::Separator();
            ImGui::TextColored({0.35f, 0.40f, 0.48f, 1}, "Команда: /amine");
        }
        ImGui::EndChild();

        ImGui::SameLine();
        if (ImGui::BeginChild("##content", {615, 500})) {
            constexpr std::array pages{&Miner::mainTab, &Miner::oresTab, &Miner::statsTab,
                &Miner::settingsTab, &Miner::telegramTab};
            (this->*pages[tab_])();
        }
        ImGui::EndChild();
    }
    ImGui::End();
    setMenu(menu_);
    io.MouseDrawCursor = visible && menu_ && asi::isGameWindowForeground();
}

void Miner::mainTab() {
    section(tabs[0]);
    ImGui::TextColored(muted, "Eclipse route engine");
    ImGui::Spacing();
    card("Добыто", total(), 180);
    ImGui::SameLine();
    card("Осталось", std::max(0LL, goal_ - total()), 180);
    ImGui::SameLine();
    card("Точек маршрута", static_cast<long long>(route().size()), 180);
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Button, running_ ? ImVec4(0.82f, 0.20f, 0.24f, 0.95f)
                                                    : ImVec4(0.08f, 0.70f, 0.62f, 0.95f));
    if (ImGui::Button(running_ ? "Остановить" : "Запустить", {560, 44})) running_ = !running_;
    ImGui::PopStyleColor();
    ImGui::Spacing();
    ImGui::Text("Состояние: %s", running_ ? "Работает" : "Остановлен");
    ImGui::Text("Маршрут: %zu / %zu", waypoint_ + 1, route().size());
    ImGui::Text("Цель: %d", goal_);
    ImGui::Text("Радиус: %d m", renderRadius_);
    ImGui::Spacing();
    ImGui::Checkbox("Спринт", &sprint_);
    ImGui::Checkbox("Автопрыжок", &autoJump_);
    ImGui::Checkbox("Анти-стук", &antiStuck_);
    if (ImGui::Checkbox("Без коллизии", &noCollision_)) updateCollisions();
    ImGui::Checkbox("ESP руды", &esp_);
}

void Miner::oresTab() {
    section(tabs[1]);
    ImGui::TextUnformatted("Цель добычи");
    ImGui::SetNextItemWidth(560);
    ImGui::SliderInt("##target", &goal_, 1, 10000);
    ImGui::Spacing();
    for (std::size_t i = 0; i < counts_.size(); ++i) ImGui::Checkbox(oreNames[i], &selected_[i]);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextUnformatted("Радиус поиска");
    ImGui::SetNextItemWidth(560);
    ImGui::SliderInt("##radius", &renderRadius_, 10, 300);
}

void Miner::statsTab() {
    section(tabs[2]);
    const auto elapsed = sessionStart_ > 0 ? std::time(nullptr) - sessionStart_ : 0;
    const auto perMinute = sessionStart_ > 0 && total() > 0
        ? std::format("{:.1f}", total() * 60.0 / std::max<std::time_t>(1, elapsed)) : "0";
    card("Добыто", total(), 175);
    ImGui::SameLine();
    card("Осталось", std::max(0LL, goal_ - total()), 175);
    ImGui::SameLine();
    card("Скорость / мин", perMinute, 175);
    ImGui::Spacing();
    for (std::size_t i = 0; i < counts_.size(); ++i) {
        if (i == 3) ImGui::Spacing();
        else if (i != 0) ImGui::SameLine();
        card(oreNames[i], counts_[i], 110);
    }
    ImGui::SameLine();
    card("Маршрут", std::format("{} / {}", waypoint_ + 1, route().size()), 110);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const auto time = std::format("{:02}:{:02}:{:02}", elapsed / 3600, elapsed / 60 % 60, elapsed % 60);
    ImGui::Text("Время сессии: %s", time.c_str());
    ImGui::TextUnformatted("Статистика считается по фактическому game-text награды руды.");
    ImGui::Spacing();
    if (ImGui::Button("Сбросить статистику", {250, 38})) {
        counts_ = {};
        sessionStart_ = running_ ? std::time(nullptr) : 0;
    }
}

void Miner::settingsTab() {
    section(tabs[3]);
    ImGui::Checkbox("Анти-стук", &antiStuck_);
    if (ImGui::Checkbox("Без коллизии", &noCollision_)) updateCollisions();
    ImGui::Checkbox("Stop with admin dialog", &stopDialog_);
    ImGui::Checkbox("Stop with position change", &stopPosition_);
    ImGui::Checkbox("Stop with bot check", &stopChat_);
    ImGui::Checkbox("Exit game on stop", &exitOnStop_);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::TextColored(muted, "ESP: %s", esp_ ? "ON" : "OFF");
    ImGui::Checkbox("ESP руды", &esp_);
    ImGui::TextColored(muted, "Коллизия: %s", noCollision_ ? "ВЫКЛ" : "ВКЛ");
}

void Miner::telegramTab() {
    section(tabs[4]);
    ImGui::TextUnformatted("Token");
    ImGui::InputText("##token", telegram_.token.data(), telegram_.token.size());
    ImGui::TextUnformatted("User ID");
    ImGui::InputText("##userid", telegram_.chat.data(), telegram_.chat.size());
    ImGui::Spacing();
    if (ImGui::Button("Сохранить Telegram", {250, 38})) telegram_.save();
    ImGui::SameLine();
    if (ImGui::Button("Тест сообщения", {250, 38})) telegram_.notify("LongMiner: Telegram test");
    ImGui::Spacing();
    ImGui::TextColored({0.42f, 0.48f, 0.56f, 1}, "Telegram необязателен. Запуск бота: /amine");
}

}
