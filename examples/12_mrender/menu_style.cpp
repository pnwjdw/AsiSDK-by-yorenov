#include "mrender.hpp"

#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mrender {
namespace {

bool installIcons(ImFontAtlas& atlas) {
    static int moduleAnchor;
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&moduleAnchor), &module)) return false;
    const auto resource = FindResourceW(module, L"MRENDER_ICON_FONT", MAKEINTRESOURCEW(10));
    if (!resource) return false;
    const auto data = LoadResource(module, resource);
    if (!data) return false;
    auto* bytes = LockResource(data);
    const auto size = SizeofResource(module, resource);
    if (!bytes || size == 0) return false;

    static const ImWchar glyphs[]{0xF000, 0xF8FF, 0};
    ImFontConfig config;
    config.MergeMode = true;
    config.DstFont = atlas.Fonts[0];
    config.FontDataOwnedByAtlas = false;
    return atlas.AddFontFromMemoryTTF(bytes, static_cast<int>(size), 13.0f, &config, glyphs) != nullptr;
}

}

void initializeMenuStyle() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    auto& style = ImGui::GetStyle();
    style.WindowPadding = {8, 8};
    style.WindowRounding = 5;
    style.ChildRounding = 5;
    style.FramePadding = {2, 2};
    style.FrameRounding = 5;
    style.ItemSpacing = {5, 5};
    style.ItemInnerSpacing = {5, 5};
    style.TouchExtraPadding = {0, 0};
    style.IndentSpacing = 5;
    style.ScrollbarSize = 13;
    style.ScrollbarRounding = 5;
    style.GrabMinSize = 20;
    style.GrabRounding = 5;
    style.WindowTitleAlign = {0.5f, 0.5f};
    style.ButtonTextAlign = {0.5f, 0.5f};

    auto* colors = style.Colors;
    colors[ImGuiCol_Text] = {0.95f, 0.96f, 0.98f, 1};
    colors[ImGuiCol_TextDisabled] = {0.36f, 0.42f, 0.47f, 1};
    colors[ImGuiCol_WindowBg] = {0.11f, 0.15f, 0.17f, 1};
    colors[ImGuiCol_ChildBg] = {0.15f, 0.18f, 0.22f, 1};
    colors[ImGuiCol_PopupBg] = {0.08f, 0.08f, 0.08f, 0.94f};
    colors[ImGuiCol_Border] = {0.43f, 0.43f, 0.50f, 0.50f};
    colors[ImGuiCol_BorderShadow] = {0, 0, 0, 0};
    colors[ImGuiCol_FrameBg] = {0.20f, 0.25f, 0.29f, 1};
    colors[ImGuiCol_FrameBgHovered] = {0.12f, 0.20f, 0.28f, 1};
    colors[ImGuiCol_FrameBgActive] = {0.09f, 0.12f, 0.14f, 1};
    colors[ImGuiCol_TitleBg] = {0.09f, 0.12f, 0.14f, 0.65f};
    colors[ImGuiCol_TitleBgCollapsed] = {0, 0, 0, 0.51f};
    colors[ImGuiCol_TitleBgActive] = {0.08f, 0.10f, 0.12f, 1};
    colors[ImGuiCol_MenuBarBg] = {0.15f, 0.18f, 0.22f, 1};
    colors[ImGuiCol_ScrollbarBg] = {0.02f, 0.02f, 0.02f, 0.39f};
    colors[ImGuiCol_ScrollbarGrab] = {0.20f, 0.25f, 0.29f, 1};
    colors[ImGuiCol_ScrollbarGrabHovered] = {0.18f, 0.22f, 0.25f, 1};
    colors[ImGuiCol_ScrollbarGrabActive] = {0.09f, 0.21f, 0.31f, 1};
    colors[ImGuiCol_CheckMark] = {0.28f, 0.56f, 1, 1};
    colors[ImGuiCol_SliderGrab] = {0.28f, 0.56f, 1, 1};
    colors[ImGuiCol_SliderGrabActive] = {0.37f, 0.61f, 1, 1};
    colors[ImGuiCol_Button] = {0.20f, 0.25f, 0.29f, 1};
    colors[ImGuiCol_ButtonHovered] = {0.28f, 0.56f, 1, 1};
    colors[ImGuiCol_ButtonActive] = {0.06f, 0.53f, 0.98f, 1};
    colors[ImGuiCol_Header] = {0.20f, 0.25f, 0.29f, 0.55f};
    colors[ImGuiCol_HeaderHovered] = {0.26f, 0.59f, 0.98f, 0.80f};
    colors[ImGuiCol_HeaderActive] = {0.26f, 0.59f, 0.98f, 1};
    colors[ImGuiCol_ResizeGrip] = {0.26f, 0.59f, 0.98f, 0.25f};
    colors[ImGuiCol_ResizeGripHovered] = {0.26f, 0.59f, 0.98f, 0.67f};
    colors[ImGuiCol_ResizeGripActive] = {0.06f, 0.05f, 0.07f, 1};
    colors[ImGuiCol_PlotLines] = {0.61f, 0.61f, 0.61f, 1};
    colors[ImGuiCol_PlotLinesHovered] = {1, 0.43f, 0.35f, 1};
    colors[ImGuiCol_PlotHistogram] = {0.90f, 0.70f, 0, 1};
    colors[ImGuiCol_PlotHistogramHovered] = {1, 0.60f, 0, 1};
    colors[ImGuiCol_TextSelectedBg] = {0.25f, 1, 0, 0.43f};
    colors[ImGuiCol_ModalWindowDimBg] = {1, 0.98f, 0.95f, 0.73f};

    auto& atlas = *io.Fonts;
    if (atlas.Fonts.empty()) atlas.AddFontDefault();
    (void)installIcons(atlas);
}

void drawSettingsHint(const char* body) {
    if (!ImGui::IsItemHovered()) return;
    static ImGuiID hoveredItem = 0;
    static double hoveredAt = 0;
    const auto item = ImGui::GetItemID();
    const auto now = ImGui::GetTime();
    if (item != hoveredItem) {
        hoveredItem = item;
        hoveredAt = now;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10, 10});
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, static_cast<float>(std::min((now - hoveredAt) * 5, 1.0)));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4{0.11f, 0.11f, 0.11f, 1});
    if (ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(450);
        ImGui::TextColored(ImGui::GetStyle().Colors[ImGuiCol_ButtonHovered], "%s", "Подсказка:");
        ImGui::TextUnformatted(body);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

void centered(const char* text) {
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(text).x) / 2);
    ImGui::TextUnformatted(text);
}

void link(const wchar_t* url, const char* title) {
    const auto size = ImGui::CalcTextSize(title);
    const auto screen = ImGui::GetCursorScreenPos();
    const auto cursor = ImGui::GetCursorPos();
    ImGui::PushID(title);
    if (ImGui::InvisibleButton("##link", size)) ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
    const auto hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    ImGui::SetCursorPos(cursor);
    const auto color = hovered ? ImVec4{0, 0.5f, 1, 1} : ImVec4{0, 0.3f, 0.8f, 1};
    ImGui::TextColored(color, "%s", title);
    if (hovered) {
        ImGui::GetWindowDrawList()->AddLine({screen.x, screen.y + size.y}, {screen.x + size.x, screen.y + size.y},
                                           ImGui::GetColorU32(color));
    }
}

void drawSpinner() {
    constexpr float radius = 7;
    const auto cursor = ImGui::GetCursorScreenPos();
    const auto angle = static_cast<float>(std::fmod(ImGui::GetTime() * 8, 2 * std::numbers::pi));
    const ImVec2 center{cursor.x + radius + 1, cursor.y + radius + 1};
    auto* draw = ImGui::GetWindowDrawList();
    draw->PathArcTo(center, radius, angle, angle + std::numbers::pi_v<float> * 1.65f, 24);
    draw->PathStroke(ImGui::GetColorU32(ImGuiCol_ButtonHovered), 0, 3.0f);
    ImGui::Dummy({radius * 2 + 2, radius * 2 + 2});
}

}
