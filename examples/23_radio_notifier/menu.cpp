#include "radio_notifier.hpp"

#include <algorithm>
#include <format>

namespace radio_notifier {
namespace {

constexpr ImGuiWindowFlags overlayFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove;
constexpr ImVec4 accent{0.30f, 0.55f, 0.95f, 1};

class MenuStyle {
public:
    MenuStyle() : saved_(ImGui::GetStyle()) {
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 8;
        style.ChildRounding = 6;
        style.FrameRounding = 6;
        style.PopupRounding = 6;
        style.ScrollbarRounding = 9;
        style.GrabRounding = 6;
        style.TabRounding = 6;
        style.WindowPadding = {14, 14};
        style.FramePadding = {10, 6};
        style.ItemSpacing = {8, 8};
        style.ItemInnerSpacing = {6, 6};
        style.WindowBorderSize = 0;
        style.FrameBorderSize = 0;
        style.PopupBorderSize = 0;
        style.IndentSpacing = 18;

        auto* color = style.Colors;
        color[ImGuiCol_WindowBg] = {0.07f, 0.08f, 0.10f, 0.97f};
        color[ImGuiCol_ChildBg] = {0.09f, 0.10f, 0.12f, 1};
        color[ImGuiCol_PopupBg] = {0.08f, 0.09f, 0.11f, 0.98f};
        color[ImGuiCol_Border] = {0.16f, 0.18f, 0.22f, 0.60f};
        color[ImGuiCol_FrameBg] = {0.13f, 0.14f, 0.17f, 1};
        color[ImGuiCol_FrameBgHovered] = {0.17f, 0.19f, 0.24f, 1};
        color[ImGuiCol_FrameBgActive] = {0.20f, 0.23f, 0.30f, 1};
        color[ImGuiCol_TitleBg] = {0.06f, 0.07f, 0.09f, 1};
        color[ImGuiCol_TitleBgActive] = {0.08f, 0.09f, 0.12f, 1};
        color[ImGuiCol_MenuBarBg] = {0.08f, 0.09f, 0.11f, 1};
        color[ImGuiCol_CheckMark] = accent;
        color[ImGuiCol_SliderGrab] = accent;
        color[ImGuiCol_SliderGrabActive] = {0.40f, 0.65f, 1, 1};
        color[ImGuiCol_Button] = {0.16f, 0.35f, 0.65f, 0.75f};
        color[ImGuiCol_ButtonHovered] = {0.22f, 0.45f, 0.80f, 0.90f};
        color[ImGuiCol_ButtonActive] = {0.18f, 0.40f, 0.75f, 1};
        color[ImGuiCol_Header] = {0.16f, 0.35f, 0.65f, 0.55f};
        color[ImGuiCol_HeaderHovered] = {0.22f, 0.45f, 0.80f, 0.75f};
        color[ImGuiCol_HeaderActive] = {0.20f, 0.40f, 0.75f, 0.90f};
        color[ImGuiCol_Separator] = {0.20f, 0.22f, 0.27f, 1};
        color[ImGuiCol_SeparatorHovered] = {0.30f, 0.55f, 0.95f, 0.60f};
        color[ImGuiCol_Tab] = {0.10f, 0.11f, 0.14f, 1};
        color[ImGuiCol_TabHovered] = {0.22f, 0.45f, 0.80f, 0.80f};
        color[ImGuiCol_TabSelected] = {0.18f, 0.38f, 0.70f, 1};
        color[ImGuiCol_TabDimmed] = {0.09f, 0.10f, 0.12f, 1};
        color[ImGuiCol_TabDimmedSelected] = {0.13f, 0.15f, 0.19f, 1};
        color[ImGuiCol_ScrollbarBg] = {0.07f, 0.08f, 0.10f, 1};
        color[ImGuiCol_ScrollbarGrab] = {0.20f, 0.22f, 0.27f, 1};
        color[ImGuiCol_ScrollbarGrabHovered] = {0.26f, 0.29f, 0.35f, 1};
        color[ImGuiCol_ScrollbarGrabActive] = accent;
        color[ImGuiCol_ResizeGrip] = {0.30f, 0.55f, 0.95f, 0.25f};
        color[ImGuiCol_ResizeGripHovered] = {0.30f, 0.55f, 0.95f, 0.55f};
        color[ImGuiCol_ResizeGripActive] = {0.30f, 0.55f, 0.95f, 0.80f};
        color[ImGuiCol_Text] = {0.92f, 0.93f, 0.95f, 1};
        color[ImGuiCol_TextDisabled] = {0.55f, 0.57f, 0.62f, 1};
        color[ImGuiCol_TextSelectedBg] = {0.30f, 0.55f, 0.95f, 0.35f};
    }

    ~MenuStyle() { ImGui::GetStyle() = saved_; }
    MenuStyle(const MenuStyle&) = delete;
    MenuStyle& operator=(const MenuStyle&) = delete;

private:
    ImGuiStyle saved_;
};

}

void RadioNotifier::initializeFont() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    const auto fonts = asi::getFolderPath(0x14);
    if (!fonts) return;
    const auto file = *fonts / "segoeui.ttf";
    if (!asi::doesFileExist(file)) return;
    auto* atlas = io.Fonts;
    menuFont_ = atlas->AddFontFromFileTTF(asi::text::narrow(file.wstring()).c_str(), 14, nullptr, atlas->GetGlyphRangesCyrillic());
}

void RadioNotifier::setOpen(bool open) {
    open_ = open;
}

void RadioNotifier::draw() {
    const auto time = std::time(nullptr);
    const bool noticeActive = showNotification_ && time - notificationTime_ < 15;
    if (open_ || noticeActive || reconnectPending_) {
        const MenuStyle style;
        if (menuFont_) ImGui::PushFont(menuFont_);
        if (reconnectPending_) drawReconnect(time);
        if (showNotification_) drawNotice(time);
        if (open_) drawMenu();
        if (menuFont_) ImGui::PopFont();
    }

    const bool capture = open_ || (noticeActive && showNotification_);
    ImGui::GetIO().MouseDrawCursor = capture && asi::isGameWindowForeground();
    if (capture != inputCaptured_) {
        if (const auto result = asi::gui::setInputCapture(capture); result) {
            inputCaptured_ = capture;
        }
    }
}

void RadioNotifier::drawReconnect(std::time_t time) {
    const auto remaining = reconnectAt_ - time;
    if (remaining <= 0) {
        reconnectPending_ = false;
        return;
    }
    const auto screen = asi::getScreenResolution();
    ImGui::SetNextWindowPos({static_cast<float>(screen.width) - 250, 20}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({230, 70}, ImGuiCond_Always);
    if (ImGui::Begin("##ReconnectTimer", nullptr, overlayFlags | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing)) {
        ImGui::TextDisabled("Реконнект (/rec) через:");
        ImGui::TextColored(accent, "%02lld:%02lld", remaining / 60, remaining % 60);
    }
    ImGui::End();
}

void RadioNotifier::drawNotice(std::time_t time) {
    const auto remaining = 15 - (time - notificationTime_);
    if (remaining < 0) showNotification_ = false;
    const auto screen = asi::getScreenResolution();
    ImGui::SetNextWindowPos({screen.width / 2.0f - 300, screen.height / 2.0f - 110}, ImGuiCond_Always);
    ImGui::SetNextWindowSize({600, 220}, ImGuiCond_Always);
    if (ImGui::Begin("##NotificationCenter", nullptr, overlayFlags)) {
        ImGui::Spacing();
        constexpr auto title = "!!! ВНИМАНИЕ В РАЦИИ !!!";
        ImGui::SetCursorPosX((600 - ImGui::CalcTextSize(title).x) / 2);
        ImGui::TextColored({1, 0.20f, 0.20f, 1}, "%s", title);
        ImGui::Separator();
        ImGui::PushTextWrapPos(580);
        ImGui::TextUnformatted(notification_.c_str());
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPosY(170);
        ImGui::Separator();
        if (ImGui::Button("ЗАКРЫТЬ", {120, 35})) showNotification_ = false;
        ImGui::SameLine();
        ImGui::TextDisabled(" Авто-закрытие через %lld сек.", remaining);
    }
    ImGui::End();
}

void RadioNotifier::drawMenu() {
    ImGui::SetNextWindowSize({560, 700}, ImGuiCond_Always);
    if (ImGui::Begin("RadioNotifier", &open_, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
        if (ImGui::BeginTabBar("Tabs")) {
            if (ImGui::BeginTabItem("Главное")) {
                drawMainTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Слова")) {
                if (ImGui::InputTextMultiline("##keys", keywordInput_.data(), keywordInput_.size(), {-1, 300})) {
                    keywordText_ = keywordInput_.data();
                }
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Telegram")) {
                ImGui::TextUnformatted("Token:");
                ImGui::InputText("##tk", tokenInput_.data(), tokenInput_.size(), ImGuiInputTextFlags_Password);
                ImGui::TextUnformatted("Chat ID:");
                ImGui::InputText("##cid", chatIdInput_.data(), chatIdInput_.size());
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Авто-спавн")) {
                drawSpawnTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }

        const auto size = ImGui::GetWindowHeight();
        const auto available = ImGui::GetContentRegionAvail().x;
        const float width = available > 0 ? available : 532;
        const float half = (width - 8) / 2;
        ImGui::SetCursorPosY(size - 120);
        ImGui::TextColored({1, 0.55f, 0.20f, 1}, "Полный тест ниже реально выполнит /q или /rec по текущему режиму!");
        ImGui::SetCursorPosY(size - 95);
        if (ImGui::Button("ПОЛНЫЙ ТЕСТ (с реальным действием)", {width, 30})) {
            copyDraft();
            if (!prefs_.autoReact) {
                (void)asi::sampAddChatMessage("{FF7F27}[RadioNotifier]{FFFFFF} Включите «Авто-реакция при AFK», иначе реального действия не будет.", 0xFFFFFFFF).ok();
            }
            asi::lua_thread::create([this] { return react("[ПОЛНЫЙ ТЕСТ] проверка авто-реакции", true, false); });
        }
        ImGui::SetCursorPosY(size - 55);
        if (ImGui::Button("СОХРАНИТЬ ВСЁ", {half, 35})) {
            copyDraft();
            (void)asi::sampAddChatMessage("{4090FF}[RadioNotifier]{FFFFFF} Сохранено!", 0xFFFFFFFF).ok();
        }
        ImGui::SameLine();
        if (ImGui::Button("ТЕСТ (превью, без действия)", {half, 35})) checkMessage("[ТЕСТ] Найдено слово: сбор.", true, false);
    }
    ImGui::End();
}

void RadioNotifier::drawMainTab() {
    ImGui::TextColored({0.40f, 0.60f, 0.90f, 1}, "Ваш Ник (для игнора):");
    if (ImGui::InputText("##nick", nicknameInput_.data(), nicknameInput_.size())) nickname_ = nicknameInput_.data();
    ImGui::Separator();
    ImGui::Checkbox("Центральное окно + Звук", &draft_.windowNotify);
    ImGui::Checkbox("Telegram Уведомления", &draft_.telegramNotify);
    ImGui::Checkbox("Проверять и обычный чат рядом (не только рацию)", &draft_.chatNotify);
    ImGui::TextDisabled("Сработает, если кто-то рядом напишет одно из ключевых слов (вкладка «Слова»)");
    ImGui::SliderInt("Время до AFK (мин)", &draft_.afkMinutes, 1, 60);
    ImGui::Checkbox("Авто-реакция при AFK", &draft_.autoReact);
    if (ImGui::BeginCombo("Режим", draft_.mode == 0 ? "Ручной (/q)" : "Авто (Таймаут + /rec)")) {
        if (ImGui::Selectable("Ручной (/q)", draft_.mode == 0)) draft_.mode = 0;
        if (ImGui::Selectable("Авто (Таймаут + /rec)", draft_.mode == 1)) draft_.mode = 1;
        ImGui::EndCombo();
    }
    if (draft_.mode != 1) return;
    if (ImGui::InputInt("Задержка /rec (мин)", &draft_.reconnectMinutes)) {
        draft_.reconnectMinutes = std::clamp(draft_.reconnectMinutes, 1, 180);
    }
    ImGui::SliderInt("Разброс мин (%)", &draft_.jitterMin, 0, 90);
    ImGui::SliderInt("Разброс макс (%)", &draft_.jitterMax, 0, 90);
    draft_.jitterMax = std::max(draft_.jitterMax, draft_.jitterMin);
    ImGui::TextDisabled("Реальное время будет случайным ±(%d-%d%%) от этого значения", draft_.jitterMin, draft_.jitterMax);
}

void RadioNotifier::drawSpawnTab() {
    ImGui::Checkbox("Включить авто-спавн", &draft_.autoSpawn);
    ImGui::Separator();
    if (ImGui::BeginChild("PriorityList", {-1, 200}, ImGuiChildFlags_Borders)) {
        for (std::size_t index = 0; index < priority_.size(); ++index) {
            const auto value = priority_[index];
            ImGui::PushID(static_cast<int>(index));
            const bool remove = ImGui::Button("Удалить");
            ImGui::SameLine();
            const bool earlier = ImGui::Button("Вверх");
            ImGui::SameLine();
            ImGui::TextUnformatted(value.c_str());
            ImGui::PopID();
            if (remove) {
                priority_.erase(priority_.begin() + index);
                break;
            }
            if (earlier && index != 0) std::swap(priority_[index - 1], priority_[index]);
        }
    }
    ImGui::EndChild();
    ImGui::Separator();
    if (ImGui::BeginChild("LastPoints", {-1, 100}, ImGuiChildFlags_Borders)) {
        for (std::size_t i = 0; i < lastPoints_.size(); ++i) {
            const auto& selected = lastPoints_[i];
            if (selected.empty()) continue;
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Button(("Добавить: " + selected).c_str()) && std::ranges::find(priority_, selected) == priority_.end()) {
                priority_.push_back(selected);
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
}

}
