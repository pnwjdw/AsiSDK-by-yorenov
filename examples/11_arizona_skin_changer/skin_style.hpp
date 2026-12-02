#pragma once

#include <imgui/imgui.h>

namespace skin_changer {

class SkinStyle {
public:
    SkinStyle() : saved_(ImGui::GetStyle()) {
        auto& style = ImGui::GetStyle();
        style.WindowPadding = {0, 4};
        style.WindowRounding = 5;
        style.ChildRounding = 5;
        style.FramePadding = {5, 2};
        style.FrameRounding = 5;
        style.ItemSpacing = {7, 5};
        style.ItemInnerSpacing = {1, 1};
        style.IndentSpacing = 6;
        style.ScrollbarSize = 12;
        style.ScrollbarRounding = 5;
        style.GrabMinSize = 20;
        style.GrabRounding = 2;
        style.WindowTitleAlign = {0.5f, 0.5f};

        auto* color = style.Colors;
        color[ImGuiCol_Text] = {0.95f, 0.96f, 0.98f, 1.00f};
        color[ImGuiCol_TextDisabled] = {0.36f, 0.42f, 0.47f, 1.00f};
        color[ImGuiCol_WindowBg] = {0.11f, 0.15f, 0.17f, 1.00f};
        color[ImGuiCol_ChildBg] = {0.15f, 0.18f, 0.22f, 1.00f};
        color[ImGuiCol_PopupBg] = {0.08f, 0.08f, 0.08f, 0.94f};
        color[ImGuiCol_Border] = {0.43f, 0.43f, 0.50f, 0.50f};
        color[ImGuiCol_BorderShadow] = {0, 0, 0, 0};
        color[ImGuiCol_FrameBg] = {0.20f, 0.25f, 0.29f, 1.00f};
        color[ImGuiCol_FrameBgHovered] = {0.12f, 0.20f, 0.28f, 1.00f};
        color[ImGuiCol_FrameBgActive] = {0.09f, 0.12f, 0.14f, 1.00f};
        color[ImGuiCol_TitleBg] = {0.09f, 0.12f, 0.14f, 0.65f};
        color[ImGuiCol_TitleBgCollapsed] = {0, 0, 0, 0.51f};
        color[ImGuiCol_TitleBgActive] = {0.08f, 0.10f, 0.12f, 1.00f};
        color[ImGuiCol_MenuBarBg] = {0.15f, 0.18f, 0.22f, 1.00f};
        color[ImGuiCol_ScrollbarBg] = {0.02f, 0.02f, 0.02f, 0.39f};
        color[ImGuiCol_ScrollbarGrab] = {0.20f, 0.25f, 0.29f, 1.00f};
        color[ImGuiCol_ScrollbarGrabHovered] = {0.18f, 0.22f, 0.25f, 1.00f};
        color[ImGuiCol_ScrollbarGrabActive] = {0.09f, 0.21f, 0.31f, 1.00f};
        color[ImGuiCol_CheckMark] = {0.20f, 0.25f, 0.29f, 0.50f};
        color[ImGuiCol_SliderGrab] = {0.20f, 0.25f, 0.29f, 0.50f};
        color[ImGuiCol_SliderGrabActive] = {0.37f, 0.61f, 1.00f, 1.00f};
        color[ImGuiCol_Button] = {0.20f, 0.25f, 0.29f, 1.00f};
        color[ImGuiCol_ButtonHovered] = {0.20f, 0.25f, 0.29f, 0.50f};
        color[ImGuiCol_ButtonActive] = {0.20f, 0.25f, 0.29f, 0.50f};
        color[ImGuiCol_Header] = {0.20f, 0.25f, 0.29f, 0.55f};
        color[ImGuiCol_HeaderHovered] = {0.26f, 0.59f, 0.98f, 0.80f};
        color[ImGuiCol_HeaderActive] = {0.26f, 0.59f, 0.98f, 1.00f};
        color[ImGuiCol_ResizeGrip] = {0.26f, 0.59f, 0.98f, 0.25f};
        color[ImGuiCol_ResizeGripHovered] = {0.26f, 0.59f, 0.98f, 0.67f};
        color[ImGuiCol_ResizeGripActive] = {0.06f, 0.05f, 0.07f, 1.00f};
        color[ImGuiCol_PlotLines] = {0.61f, 0.61f, 0.61f, 1.00f};
        color[ImGuiCol_PlotLinesHovered] = {1.00f, 0.43f, 0.35f, 1.00f};
        color[ImGuiCol_PlotHistogram] = {0.90f, 0.70f, 0, 1.00f};
        color[ImGuiCol_PlotHistogramHovered] = {1.00f, 0.60f, 0, 1.00f};
        color[ImGuiCol_TextSelectedBg] = {0.25f, 1.00f, 0, 0.43f};
        color[ImGuiCol_ModalWindowDimBg] = {1.00f, 0.98f, 0.95f, 0.73f};
    }

    ~SkinStyle() {
        ImGui::GetStyle() = saved_;
    }

    SkinStyle(const SkinStyle&) = delete;
    SkinStyle& operator=(const SkinStyle&) = delete;

private:
    ImGuiStyle saved_;
};

}
