#include "helper.hpp"

#include <cmath>
#include <format>

#include <windows.h>

namespace shachta {
namespace {

constexpr float windowWidth = 560, windowHeight = 440, sideWidth = 128, rowWidth = 346;
constexpr ImVec4 accent{1, 0.75f, 0.20f, 1};

ImU32 packed(float r, float g, float b, float a = 1) {
    return IM_COL32(static_cast<int>(r * 255), static_cast<int>(g * 255),
        static_cast<int>(b * 255), static_cast<int>(a * 255));
}

void section(const char* label) {
    ImGui::Spacing();
    ImGui::TextColored(accent, "%s", label);
    ImGui::Separator();
    ImGui::Spacing();
}

void slider(const char* label, int& value, int lower, int upper) {
    ImGui::TextDisabled("%s", label);
    ImGui::PushID(label);
    ImGui::SetNextItemWidth(rowWidth);
    ImGui::SliderInt("##value", &value, lower, upper);
    ImGui::PopID();
}

bool accentButton(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 0.75f, 0.20f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 0.82f, 0.38f, 1));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.90f, 0.65f, 0.10f, 1));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.08f, 0.08f, 0.10f, 1));
    const bool clicked = ImGui::Button(label, {rowWidth, 30});
    ImGui::PopStyleColor(4);
    return clicked;
}

}

void Helper::initializeMenu() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {0, 0};
    style.WindowRounding = 14;
    style.ChildRounding = 10;
    style.FramePadding = {8, 5};
    style.FrameRounding = 7;
    style.ItemSpacing = {8, 6};
    style.ItemInnerSpacing = {8, 4};
    style.IndentSpacing = 21;
    style.ScrollbarSize = 5;
    style.ScrollbarRounding = 13;
    style.GrabMinSize = 14;
    style.GrabRounding = 7;
    style.WindowTitleAlign = style.ButtonTextAlign = {0.5f, 0.5f};
    constexpr std::array colors{
        std::pair{ImGuiCol_Text, ImVec4{0.92f, 0.92f, 0.94f, 1}},
        std::pair{ImGuiCol_TextDisabled, ImVec4{0.55f, 0.55f, 0.62f, 1}},
        std::pair{ImGuiCol_WindowBg, ImVec4{0.06f, 0.06f, 0.08f, 0.97f}},
        std::pair{ImGuiCol_ChildBg, ImVec4{0.09f, 0.09f, 0.12f, 1}},
        std::pair{ImGuiCol_PopupBg, ImVec4{0.08f, 0.08f, 0.11f, 0.98f}},
        std::pair{ImGuiCol_Border, ImVec4{0.20f, 0.20f, 0.27f, 1}},
        std::pair{ImGuiCol_BorderShadow, ImVec4{0, 0, 0, 0}},
        std::pair{ImGuiCol_FrameBg, ImVec4{0.14f, 0.14f, 0.19f, 1}},
        std::pair{ImGuiCol_FrameBgHovered, ImVec4{0.19f, 0.19f, 0.25f, 1}},
        std::pair{ImGuiCol_FrameBgActive, ImVec4{0.23f, 0.23f, 0.30f, 1}},
        std::pair{ImGuiCol_TitleBg, ImVec4{0.06f, 0.06f, 0.08f, 1}},
        std::pair{ImGuiCol_TitleBgActive, ImVec4{0.10f, 0.10f, 0.14f, 1}},
        std::pair{ImGuiCol_TitleBgCollapsed, ImVec4{0.06f, 0.06f, 0.08f, 1}},
        std::pair{ImGuiCol_MenuBarBg, ImVec4{0.09f, 0.09f, 0.12f, 1}},
        std::pair{ImGuiCol_ScrollbarBg, ImVec4{0, 0, 0, 0}},
        std::pair{ImGuiCol_ScrollbarGrab, ImVec4{1, 0.75f, 0.20f, 0.45f}},
        std::pair{ImGuiCol_ScrollbarGrabHovered, ImVec4{1, 0.75f, 0.20f, 0.70f}},
        std::pair{ImGuiCol_ScrollbarGrabActive, ImVec4{1, 0.75f, 0.20f, 0.95f}},
        std::pair{ImGuiCol_CheckMark, accent},
        std::pair{ImGuiCol_SliderGrab, ImVec4{1, 0.75f, 0.20f, 0.85f}},
        std::pair{ImGuiCol_SliderGrabActive, ImVec4{1, 0.85f, 0.40f, 1}},
        std::pair{ImGuiCol_Button, ImVec4{0.18f, 0.18f, 0.24f, 1}},
        std::pair{ImGuiCol_ButtonHovered, ImVec4{0.25f, 0.25f, 0.33f, 1}},
        std::pair{ImGuiCol_ButtonActive, ImVec4{0.30f, 0.30f, 0.40f, 1}},
        std::pair{ImGuiCol_Header, ImVec4{1, 0.75f, 0.20f, 0.25f}},
        std::pair{ImGuiCol_HeaderHovered, ImVec4{1, 0.75f, 0.20f, 0.35f}},
        std::pair{ImGuiCol_HeaderActive, ImVec4{1, 0.75f, 0.20f, 0.45f}},
        std::pair{ImGuiCol_Separator, ImVec4{0.22f, 0.22f, 0.30f, 1}},
        std::pair{ImGuiCol_SeparatorHovered, ImVec4{1, 0.75f, 0.20f, 0.60f}},
        std::pair{ImGuiCol_SeparatorActive, ImVec4{1, 0.75f, 0.20f, 0.90f}},
        std::pair{ImGuiCol_ResizeGrip, ImVec4{0.80f, 0.80f, 0.80f, 0}},
        std::pair{ImGuiCol_ResizeGripHovered, ImVec4{0.95f, 0.95f, 0.95f, 0}},
        std::pair{ImGuiCol_ResizeGripActive, ImVec4{1, 1, 1, 0}},
        std::pair{ImGuiCol_PlotLines, accent},
        std::pair{ImGuiCol_PlotLinesHovered, ImVec4{1, 0.75f, 0.20f, 1}},
        std::pair{ImGuiCol_PlotHistogram, ImVec4{1, 0.75f, 0.20f, 0.85f}},
        std::pair{ImGuiCol_PlotHistogramHovered, ImVec4{1, 0.85f, 0.40f, 1}},
        std::pair{ImGuiCol_TextSelectedBg, ImVec4{1, 0.75f, 0.20f, 0.35f}},
        std::pair{ImGuiCol_ModalWindowDimBg, ImVec4{0, 0, 0, 0.50f}},
    };
    for (const auto& [key, color] : colors) style.Colors[key] = color;

    wchar_t windows[MAX_PATH]{};
    const auto length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    const auto folder = std::filesystem::path(windows) / L"Fonts";
    auto* atlas = io.Fonts;
    for (const auto* name : {L"trebucbd.ttf", L"arial.ttf"}) {
        std::error_code error;
        const auto path = folder / name;
        if (!std::filesystem::is_regular_file(path, error)) continue;
        const auto nameUtf8 = asi::text::narrow(path.native());
        menuFont_ = atlas->AddFontFromFileTTF(nameUtf8.c_str(), 14, nullptr, atlas->GetGlyphRangesCyrillic());
        break;
    }
}

bool Helper::toggle(const char* label, bool& value) {
    constexpr float height = 26, switchWidth = 36, switchHeight = 18;
    auto* draw = ImGui::GetWindowDrawList();
    const auto p = ImGui::GetCursorScreenPos();
    ImGui::PushID(label);
    const bool changed = ImGui::InvisibleButton("##toggle", {rowWidth, height});
    ImGui::PopID();
    if (changed) value = !value;
    const auto target = value ? 1.0f : 0.0f;
    auto& progress = animation_.try_emplace(label, target).first->second;
    progress += (target - progress) * 0.25f;
    if (ImGui::IsItemHovered()) draw->AddRectFilled(p, {p.x + rowWidth, p.y + height}, packed(1, 1, 1, 0.06f), 6);
    draw->AddText({p.x + 8, p.y + 6}, packed(0.92f, 0.92f, 0.94f), label);
    const float x = p.x + rowWidth - switchWidth - 8;
    const float y = p.y + (height - switchHeight) / 2;
    const auto color = packed(std::lerp(0.26f, 1.0f, progress), std::lerp(0.26f, 0.75f, progress),
        std::lerp(0.32f, 0.20f, progress));
    draw->AddRectFilled({x, y}, {x + switchWidth, y + switchHeight}, color, switchHeight / 2);
    draw->AddCircleFilled({std::lerp(x + 9, x + switchWidth - 9, progress), y + 9}, 6, packed(1, 1, 1), 16);
    return changed;
}

void Helper::drawRenderTab() {
    section("Рендер руды");
    toggle("Рендер руды", settings_.render);
    toggle("Линии к рудам", settings_.line);
    toggle("Линия только к ближайшей", settings_.nearestOnly);
    toggle("Счётчик руд", settings_.counter);

    section("Настройка");
    slider("Максимальная дистанция", settings_.maxDistance, 20, 1000);
    ImGui::TextDisabled("Цвет");
    ImGui::SetNextItemWidth(rowWidth);
    ImGui::ColorEdit4("##color", settings_.color.data());
    ImGui::TextDisabled("Текст 3D-метки  (задать: /shachtatext <слово>)");
    ImGui::SetNextItemWidth(rowWidth);
    ImGui::InputText("##pattern", pattern_.data(), pattern_.size());

    section("Отладка");
    toggle("Показывать 3D-тексты рядом", debugText_);
}

void Helper::drawAlertsTab() {
    section("Сигнал руды");
    toggle("Звук при приближении к руде", settings_.sound);
    slider("Дистанция сигнала", settings_.soundDistance, 5, 100);
    section("Статистика");
    toggle("HUD статистики (сессия, FPS, пинг)", settings_.hud);
    ImGui::Spacing();
    ImGui::TextDisabled("Время сессии");
    ImGui::SameLine(170);
    ImGui::TextUnformatted(timeText(elapsed()).c_str());
    ImGui::TextDisabled("Добыто (сессия)");
    ImGui::SameLine(170);
    ImGui::Text("%lld", sessionMined_);
    ImGui::TextDisabled("Добыто (всего)");
    ImGui::SameLine(170);
    ImGui::Text("%lld", settings_.total);
    ImGui::Spacing();
    if (ImGui::Button("Сбросить сессию", {rowWidth, 28})) {
        sessionStart_ = std::clock();
        sessionMined_ = 0;
    }
}

void Helper::drawCharacterTab() {
    section("Движение");
    if (toggle("Бесконечный бег", settings_.infiniteRun)) setInfiniteRun();
    section("Внешность");
    if (toggle("Скин CJ", cj_)) setCj(cj_);
}

void Helper::drawVisualsTab() {
    section("Время");
    toggle("Фиксированное время", settings_.fixTime);
    slider("Час", settings_.hour, 0, 23);
    section("Погода");
    if (toggle("Фиксированная погода", settings_.fixWeather) && !settings_.fixWeather) {
        (void)asi::releaseWeather().ok();
    }
    slider("ID погоды", settings_.weather, 0, 45);
    ImGui::Spacing();
    ImGui::TextDisabled("Только на стороне клиента");
}

void Helper::drawSettingsTab() {
    section("Интерфейс");
    toggle("Показывать водяной знак", settings_.watermark);
    section("Конфиг");
    if (accentButton("Сохранить настройки")) {
        save();
        chat("Настройки сохранены.");
    }
    section("Команды");
    for (const auto& [command, use] : {
            std::pair{"/shachta", "открыть меню"},
            std::pair{"/shr", "вкл/выкл рендер руды"},
            std::pair{"/shachtatext", "задать текст 3D-метки"}}) {
        ImGui::TextDisabled("%s", command);
        ImGui::SameLine(130);
        ImGui::TextUnformatted(use);
    }
    section("О скрипте");
    ImGui::TextUnformatted(watermarkText);
    ImGui::TextDisabled("Основа скрипта: Dazai");
}

void Helper::drawMenu() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    setMenu(menu_);
    if (!menu_ || asi::isPauseMenuActive()) return;
    if (menuFont_) ImGui::PushFont(menuFont_);
    ImGui::SetNextWindowSize({windowWidth, windowHeight}, ImGuiCond_Always);
    const bool visible = ImGui::Begin("##shachta_main", &menu_, ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoScrollWithMouse);
    if (visible) {
        ImGui::SetCursorPos({14, 10});
        ImGui::SetWindowFontScale(1.35f);
        ImGui::TextColored(accent, "SHACHTA HELPER");
        ImGui::SetWindowFontScale(1.0f);
        ImGui::SetCursorPosX(14);
        ImGui::TextDisabled("v4.0   |   %s", watermarkText);
        ImGui::SetCursorPos({windowWidth - 42, 12});
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.85f, 0.28f, 0.28f, 0.90f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.95f, 0.20f, 0.20f, 1));
        if (ImGui::Button("X", {28, 28})) menu_ = false;
        ImGui::PopStyleColor(3);

        ImGui::SetCursorPos({14, 56});
        constexpr float bodyHeight = windowHeight - 70;
        constexpr std::array tabs{"Рендер", "Оповещения", "Персонаж", "Графика", "Настройки"};
        constexpr std::array pages{&Helper::drawRenderTab, &Helper::drawAlertsTab,
            &Helper::drawCharacterTab, &Helper::drawVisualsTab, &Helper::drawSettingsTab};
        if (ImGui::BeginChild("##side", {sideWidth, bodyHeight}, ImGuiChildFlags_Borders)) {
            for (int i = 0; i < tabs.size(); ++i) {
                const bool active = tab_ == i;
                ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(1, 0.75f, 0.20f, 0.18f) : ImVec4(1, 1, 1, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(1, 0.75f, 0.20f, 0.26f) : ImVec4(1, 1, 1, 0.07f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, active ? ImVec4(1, 0.75f, 0.20f, 0.34f) : ImVec4(1, 1, 1, 0.12f));
                ImGui::PushStyleColor(ImGuiCol_Text, active ? accent : ImVec4(0.75f, 0.75f, 0.80f, 1));
                if (ImGui::Button(tabs[i], {-1, 36})) tab_ = i;
                ImGui::PopStyleColor(4);
                if (active) {
                    const auto from = ImGui::GetItemRectMin();
                    const auto to = ImGui::GetItemRectMax();
                    ImGui::GetWindowDrawList()->AddRectFilled({from.x, from.y + 6},
                        {from.x + 3, to.y - 6}, packed(1, 0.75f, 0.20f), 2);
                }
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
        if (ImGui::BeginChild("##content", {windowWidth - 36 - sideWidth, bodyHeight}, ImGuiChildFlags_Borders)) {
            (this->*pages[tab_])();
        }
        ImGui::EndChild();
    }
    ImGui::End();
    if (menuFont_) ImGui::PopFont();
    setMenu(menu_);
    io.MouseDrawCursor = visible && menu_ && asi::isGameWindowForeground() && !asi::isPauseMenuActive();
}

}
