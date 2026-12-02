#include "bot.hpp"

#include <algorithm>
#include <format>
#include <numbers>

#include <windows.h>

namespace farm {
namespace {

const ImVec4 accent{0.72f, 0.85f, 1.0f, 1.0f};
const ImVec4 enabledColor{0.53f, 0.89f, 0.70f, 1.0f};
const ImVec4 disabledColor{0.94f, 0.58f, 0.59f, 1.0f};
constexpr int menuFlags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings;

struct EndWindow {
    ~EndWindow() { ImGui::End(); }
};

void section(const char* label) {
    ImGui::TextColored({0.67f, 0.80f, 0.98f, 1.0f}, "%s", label);
    ImGui::Separator();
}

bool button(const char* label, bool selected, float width, float height, bool danger = false) {
    if (selected) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.36f, 0.63f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.46f, 0.76f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.12f, 0.29f, 0.53f, 1));
    } else if (danger) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.19f, 0.22f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.56f, 0.24f, 0.28f, 1));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.34f, 0.15f, 0.18f, 1));
    }
    const bool clicked = ImGui::Button(label, {width, height});
    if (selected || danger) ImGui::PopStyleColor(3);
    return clicked;
}

bool number(const char* label, int& value, const char* unit, int step, int min, int max) {
    ImGui::PushID(label);
    ImGui::Text("%s: %d %s", label, value, unit);
    ImGui::SameLine();
    const bool minus = ImGui::Button("-", {25, 21});
    ImGui::SameLine();
    const bool plus = ImGui::Button("+", {25, 21});
    ImGui::PopID();
    if (minus || plus) value = std::clamp(value + (plus ? step : -step), min, max);
    return minus || plus;
}

std::string timeText(std::uint64_t total) {
    const auto seconds = total / 1000;
    return std::format("{:02}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60);
}

void styleMenu() {
    auto& style = ImGui::GetStyle();
    style.WindowRounding = 5;
    style.ChildRounding = style.FrameRounding = style.GrabRounding = 3;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = style.FrameBorderSize = 0;
    style.WindowPadding = {10, 9};
    style.FramePadding = {7, 4};
    style.ItemSpacing = {7, 5};
    style.ItemInnerSpacing = {6, 4};
    constexpr std::array colors{
        std::pair{ImGuiCol_Text, ImVec4{0.92f, 0.94f, 0.97f, 1}},
        std::pair{ImGuiCol_TextDisabled, ImVec4{0.55f, 0.60f, 0.67f, 1}},
        std::pair{ImGuiCol_WindowBg, ImVec4{0.075f, 0.090f, 0.115f, 0.98f}},
        std::pair{ImGuiCol_ChildBg, ImVec4{0.075f, 0.090f, 0.115f, 1}},
        std::pair{ImGuiCol_PopupBg, ImVec4{0.10f, 0.12f, 0.16f, 1}},
        std::pair{ImGuiCol_Border, ImVec4{0.22f, 0.28f, 0.37f, 1}},
        std::pair{ImGuiCol_FrameBg, ImVec4{0.14f, 0.18f, 0.24f, 1}},
        std::pair{ImGuiCol_FrameBgHovered, ImVec4{0.19f, 0.28f, 0.41f, 1}},
        std::pair{ImGuiCol_FrameBgActive, ImVec4{0.20f, 0.33f, 0.52f, 1}},
        std::pair{ImGuiCol_Button, ImVec4{0.14f, 0.21f, 0.31f, 1}},
        std::pair{ImGuiCol_ButtonHovered, ImVec4{0.20f, 0.36f, 0.57f, 1}},
        std::pair{ImGuiCol_ButtonActive, ImVec4{0.15f, 0.29f, 0.49f, 1}},
        std::pair{ImGuiCol_CheckMark, ImVec4{0.43f, 0.69f, 1, 1}},
        std::pair{ImGuiCol_Separator, ImVec4{0.22f, 0.28f, 0.37f, 1}},
        std::pair{ImGuiCol_Header, ImVec4{0.17f, 0.31f, 0.51f, 1}},
        std::pair{ImGuiCol_HeaderHovered, ImVec4{0.22f, 0.40f, 0.65f, 1}},
        std::pair{ImGuiCol_HeaderActive, ImVec4{0.17f, 0.33f, 0.56f, 1}},
        std::pair{ImGuiCol_ScrollbarBg, ImVec4{0.08f, 0.10f, 0.14f, 1}},
        std::pair{ImGuiCol_ScrollbarGrab, ImVec4{0.24f, 0.32f, 0.45f, 1}},
        std::pair{ImGuiCol_ScrollbarGrabHovered, ImVec4{0.30f, 0.43f, 0.59f, 1}},
        std::pair{ImGuiCol_ScrollbarGrabActive, ImVec4{0.35f, 0.50f, 0.72f, 1}},
        std::pair{ImGuiCol_TitleBg, ImVec4{0.10f, 0.18f, 0.30f, 1}},
        std::pair{ImGuiCol_TitleBgActive, ImVec4{0.14f, 0.27f, 0.46f, 1}},
        std::pair{ImGuiCol_TextSelectedBg, ImVec4{0.20f, 0.42f, 0.70f, 0.75f}},
        std::pair{ImGuiCol_NavCursor, ImVec4{0.43f, 0.69f, 1, 1}},
    };
    for (const auto& [key, color] : colors) style.Colors[key] = color;
}

}

void FarmBot::updateBind() {
    const auto down = [this] {
        return asi::isKeyDown(settings_.key1) && (settings_.key2 == 0 || asi::isKeyDown(settings_.key2));
    };
    if (binding_) {
        if (!menu_ || !asi::isGameWindowForeground() || asi::isKeyDown(asi::Key::Escape)) {
            binding_.reset();
        } else {
            std::vector<int> keys;
            for (const int key : bindKeys()) {
                if (asi::isKeyDown(key)) keys.push_back(key);
            }
            if (!binding_->settled) {
                binding_->settled = keys.empty();
            } else {
                for (const int key : keys) {
                    if (std::find(binding_->keys.begin(), binding_->keys.end(), key) == binding_->keys.end()) {
                        binding_->keys.push_back(key);
                    }
                }
                if (binding_->keys.size() > 2) {
                    binding_.reset();
                } else if (keys.empty() && !binding_->keys.empty()) {
                    if (binding_->keys.front() != 0x11 || binding_->keys.size() == 2) {
                        settings_.key1 = binding_->keys.front();
                        settings_.key2 = binding_->keys.size() == 2 ? binding_->keys.back() : 0;
                        settings_.save();
                    }
                    binding_.reset();
                }
            }
        }
    } else if (down() && !bindWasDown_ && asi::isGameWindowForeground() && connected() && !chatOrPause()) {
        toggleMenu();
    }
    bindWasDown_ = down();
}

void FarmBot::toggleMenu() {
    menu_ = !menu_;
    updateCursor();
}

void FarmBot::updateCursor() {
    const bool capture = menu_ && asi::isGameWindowForeground();
    if (capture != capture_ && asi::gui::setInputCapture(capture, false)) capture_ = capture;
}

void FarmBot::initializeMenu() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    try {
        styleMenu();
        io.ConfigWindowsResizeFromEdges = true;
    } catch (const std::exception& error) {
        asi::print("[FarmBot UI] initialization: {}", error.what());
        menuFallback_ = true;
    }
    try {
        wchar_t windows[MAX_PATH]{};
        const auto length = GetWindowsDirectoryW(windows, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) return;
        const auto folder = std::filesystem::path(windows) / L"Fonts";
        const auto atlas = io.Fonts;
        for (const auto* name : {L"arial.ttf", L"segoeui.ttf", L"trebucbd.ttf"}) {
            const auto path = folder / name;
            if (!std::filesystem::is_regular_file(path)) continue;
            const auto utf8 = asi::text::narrow(path.native());
            if (auto* font = atlas->AddFontFromFileTTF(utf8.c_str(), 14.0f, nullptr, atlas->GetGlyphRangesCyrillic())) {
                io.FontDefault = font;
                break;
            }
        }
    } catch (const std::exception& error) {
        asi::print("[FarmBot UI] font: {}", error.what());
    }
}

void FarmBot::draw() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    if (!asi::isGameWindowForeground()) {
        updateCursor();
        grip_.reset();
        drag_.reset();
        return;
    }
    bool menuVisible = false;
    if (menu_) {
        try {
            menuVisible = menuFallback_ ? drawBasicMenu() : drawMenu();
        } catch (const std::exception& error) {
            asi::print("[FarmBot UI] {}: {}", menuFallback_ ? "basic menu" : "dashboard", error.what());
            stop();
            if (menuFallback_) menu_ = false;
            else menuFallback_ = true;
        }
    } else {
        grip_.reset();
        drag_.reset();
    }
    if (settings_.showHud && connected() && !hudFailed_) {
        try {
            drawHud();
        } catch (const std::exception& error) {
            asi::print("[FarmBot UI] mini status: {}", error.what());
            stop();
            hudFailed_ = true;
        }
    }
    updateCursor();
    io.MouseDrawCursor = menuVisible && asi::isGameWindowForeground();
}

bool FarmBot::drawMenu() {
    const auto& io = ImGui::GetIO();
    const auto mouse = io.MousePos;
    const int drawnTab = tab_;
    const auto [screenWidth, screenHeight] = asi::getScreenResolution();
    const ImVec2 screen{static_cast<float>(screenWidth), static_cast<float>(screenHeight)};
    const float maxW = std::max(1.0f, screen.x - 24);
    const float maxH = std::max(1.0f, screen.y - 24);
    const float minW = std::min(380.0f, maxW);
    const float minH = std::min(175.0f, maxH);
    const auto onGrip = [&mouse](const Grip& grip) {
        return mouse.x >= grip.position.x && mouse.x <= grip.position.x + 20 &&
            mouse.y >= grip.position.y + grip.size.y - 20 && mouse.y <= grip.position.y + grip.size.y;
    };
    if (drag_ && (!ImGui::IsMouseDown(0) || drag_->tab != tab_)) drag_.reset();
    if (drag_) {
        const auto& drag = *drag_;
        width_ = std::clamp(std::round(drag.grip.size.x + drag.mouse.x - mouse.x), minW, maxW);
        heights_[tab_] = std::clamp(std::round(drag.grip.size.y + mouse.y - drag.mouse.y), minH, maxH);
        const auto right = drag.grip.position.x + drag.grip.size.x;
        ImGui::SetNextWindowPos({std::clamp(right - width_, 0.0f, std::max(0.0f, screen.x - width_)),
            drag.grip.position.y}, ImGuiCond_Always);
    } else if (!menuPlaced_) {
        ImGui::SetNextWindowPos({screen.x / 2, screen.y / 2}, ImGuiCond_Always, {0.5f, 0.5f});
    }
    ImGui::SetNextWindowSize({std::clamp(width_, minW, maxW), std::clamp(heights_[tab_], minH, maxH)},
        ImGuiCond_Always);
    auto flags = menuFlags;
    if (drag_ || (grip_ && onGrip(*grip_))) flags |= ImGuiWindowFlags_NoMove;
    const bool visible = ImGui::Begin("FarmBot v0.3##farm_dashboard", &menu_, flags);
    const EndWindow end;
    menuPlaced_ = true;
    if (!visible) return false;

    constexpr std::array tabs{"Главная", "Настройки", "Админы", "Статистика"};
    const auto tabWidth = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3) / 4;
    for (int i = 0; i < tabs.size(); ++i) {
        if (i != 0) ImGui::SameLine();
        if (button(tabs[i], tab_ == i, tabWidth, 26)) tab_ = i;
    }
    ImGui::Separator();
    switch (tab_) {
    case 0:
        ImGui::TextUnformatted("Состояние:");
        ImGui::SameLine();
        ImGui::TextColored(running_ ? enabledColor : disabledColor, "%s", running_ ? "Включён" : "Выключен");
        ImGui::Spacing();
        ImGui::TextUnformatted("Культура:");
        if (ImGui::RadioButton("Хлопок", !settings_.linen)) setCrop(false);
        ImGui::SameLine();
        if (ImGui::RadioButton("Лён", settings_.linen)) setCrop(true);
        if (ImGui::Checkbox("Показывать мини-статус", &settings_.showHud)) settings_.save();
        ImGui::Separator();
        if (button(running_ ? "Остановить" : "Запустить", !running_, -1, 30, running_)) enable(!running_);
        break;
    case 1: drawSettings(); break;
    case 2: drawAdmins(); break;
    case 3: drawStats(); break;
    }
    ImGui::Separator();
    ImGui::TextDisabled("lokvoodik");
    const auto p = ImGui::GetWindowPos();
    const auto size = ImGui::GetWindowSize();
    grip_ = Grip{p, size};
    const bool hovered = onGrip(*grip_) && ImGui::IsWindowHovered();
    if (hovered && ImGui::IsMouseClicked(0)) drag_ = Drag{*grip_, mouse, drawnTab};
    if (hovered || drag_) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
    auto* list = ImGui::GetWindowDrawList();
    auto color = accent;
    color.w = hovered || drag_ ? 1.0f : 0.65f;
    const float bottom = p.y + size.y;
    list->PushClipRect(p, {p.x + size.x, bottom}, false);
    for (const float grip : {5.0f, 9.0f, 13.0f}) {
        list->AddLine({p.x + 4, bottom - 4 - grip}, {p.x + 4 + grip, bottom - 4},
            ImGui::GetColorU32(color), 1.5f);
    }
    list->PopClipRect();
    return menu_;
}

bool FarmBot::drawBasicMenu() {
    const bool visible = ImGui::Begin("FarmBot v0.3##fallback", &menu_);
    const EndWindow end;
    if (!visible) return menu_ && ImGui::IsWindowCollapsed();
    ImGui::TextUnformatted("lokvoodik");
    ImGui::TextUnformatted("Упрощённое меню (ошибка оформления записана в лог)");
    if (ImGui::Button(running_ ? "Остановить" : "Запустить")) enable(!running_);
    if (ImGui::RadioButton("Хлопок", !settings_.linen)) setCrop(false);
    if (ImGui::RadioButton("Лён", settings_.linen)) setCrop(true);
    if (ImGui::Checkbox("Показывать мини-статус", &settings_.showHud)) settings_.save();
    drawSettings();
    drawAdmins();
    drawStats();
    if (ImGui::Button("Закрыть")) menu_ = false;
    return menu_;
}

void FarmBot::drawSettings() {
    section("Управление");
    auto keys = keyName(settings_.key1);
    if (settings_.key2) keys += " + " + keyName(settings_.key2);
    ImGui::Text("Открыть меню: %s", keys.c_str());
    if (button(binding_ ? "Нажмите клавиши... (Esc — отмена)" : "Изменить бинд", binding_.has_value(), -1, 26)) {
        binding_.emplace();
    }
    if (binding_) ImGui::TextWrapped("Нажмите и отпустите одну или две клавиши. F1–F12, буквы (кроме WASD), цифры, Ctrl.");
    ImGui::Spacing();
    section("Движение");
    bool changed = ImGui::Checkbox("Быстрый бег", &settings_.sprint);
    if (ImGui::Checkbox("Прыжки", &settings_.jumps)) {
        if (!settings_.jumps) jump(false, 0);
        changed = true;
    }
    changed |= ImGui::Checkbox("Избегать игроков", &settings_.avoidPlayers);
    changed |= number("Пауза между прыжками", settings_.jumpPause, "мс", 50, 450, 1800);
    changed |= number("Дистанция без прыжков", settings_.jumpStopDistance, "м", 1, 8, 25);
    ImGui::Spacing();
    section("Поиск урожая");
    changed |= ImGui::Checkbox("Ожидать созревания", &settings_.waitForCrop);
    changed |= number("Пауза повторного поиска", settings_.idleDelay, "мс", 50, 100, 1000);
    ImGui::TextDisabled("Готовая грядка или ближайшее созревание");
    ImGui::Spacing();
    section("Отображение");
    changed |= ImGui::Checkbox("Метка растения", &settings_.showTarget);
    changed |= number("Радиус метки", settings_.markerRadius, "м", 1, 1, 5);
    ImGui::Spacing();
    section("Автоостановка");
    changed |= ImGui::Checkbox("Резкое появление игрока рядом", &settings_.stopSuddenPlayer);
    changed |= ImGui::Checkbox("Телепортация персонажа", &settings_.stopOnTeleport);
    changed |= ImGui::Checkbox("Остановка при диалоге", &settings_.stopWithDialog);
    ImGui::Spacing();
    if (button("Сбросить настройки", false, -1, 26)) {
        stop();
        settings_ = {};
        changed = true;
    }
    if (changed) settings_.save();
}

void FarmBot::drawAdmins() {
    section("Администраторы");
    bool changed = ImGui::Checkbox("Остановка при администраторе рядом", &settings_.stopNearAdmin);
    changed |= number("Радиус остановки", settings_.adminRadius, "м", 5, 5, 300);
    if (changed) settings_.save();
    ImGui::TextDisabled("Ников в активном списке: %zu", admins_.names.size());
    ImGui::TextWrapped("Вставьте ники через пробел, запятую или с новой строки.");
    ImGui::InputTextMultiline("##farm_admin_names", admins_.buffer.data(), admins_.buffer.size(), {-1, 115});
    if (button("Сохранить список", true, 145, 26)) admins_.save();
    ImGui::SameLine();
    if (button("Загрузить TXT", false, 120, 26)) admins_.load();
    if (button("Восстановить исходный список", false, -1, 26)) admins_.restore();
    ImGui::TextDisabled("FarmBot_admins.txt");
    ImGui::TextWrapped("%s", admins_.message.c_str());
    if (settings_.stopNearAdmin && admins_.names.empty()) ImGui::TextWrapped("Список пуст: проверка не сработает.");
}

void FarmBot::drawStats() {
    const auto show = [](const Harvest& harvest) {
        ImGui::Text("Хлопок: %lld", static_cast<long long>(harvest.count[0]));
        ImGui::Text("Лён: %lld", static_cast<long long>(harvest.count[1]));
        ImGui::Text("Время работы: %s", timeText(harvest.time).c_str());
    };
    section("За текущий запуск скрипта");
    show(inventory_.session);
    const auto& session = inventory_.session;
    const auto rate = session.time >= 1000
        ? std::llround((session.count[0] + session.count[1]) * 3600000.0 / session.time) : 0;
    ImGui::Text("Урожай в час: %lld", rate);
    ImGui::Spacing();
    section("За всё время");
    show(inventory_.total);
}

void FarmBot::drawHud() {
    const auto [screenWidth, screenHeight] = asi::getScreenResolution();
    const auto maxW = std::clamp(screenWidth - 24, 170, 615);
    const auto maxH = std::clamp(screenHeight - 24, 72, 246);
    const auto width = std::min(settings_.hudWidth, maxW);
    const auto height = std::min(settings_.hudHeight, maxH);
    ImGui::SetNextWindowPos({static_cast<float>(std::max(0, screenWidth - width - 25)), 50}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints({170, 72}, {static_cast<float>(maxW), static_cast<float>(maxH)});
    if (drawnHudWidth_ != width || drawnHudHeight_ != height) {
        ImGui::SetNextWindowSize({static_cast<float>(width), static_cast<float>(height)}, ImGuiCond_Always);
        drawnHudWidth_ = width;
        drawnHudHeight_ = height;
    }
    auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar;
    if (!menu_) flags |= ImGuiWindowFlags_NoResize;
    const bool visible = ImGui::Begin("FarmBot##farm_mini_status", &settings_.showHud, flags);
    const EndWindow end;
    if (visible) {
        const auto size = ImGui::GetWindowSize();
        const int actualW = std::clamp(static_cast<int>(std::round(size.x)), 170, 615);
        const int actualH = std::clamp(static_cast<int>(std::round(size.y)), 72, 246);
        if (menu_ && (actualW != width || actualH != height)) {
            drawnHudWidth_ = settings_.hudWidth = actualW;
            drawnHudHeight_ = settings_.hudHeight = actualH;
            hudDirty_ = true;
        }
        ImGui::SetWindowFontScale(std::clamp(std::min((size.x - 20) / 185, (size.y - 32) / 50), 0.65f, 3.0f));
        ImGui::TextColored(accent, "FarmBot");
        ImGui::Separator();
        ImGui::TextColored(running_ ? enabledColor : disabledColor, "%s", running_ ? "Включён" : "Выключен");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Нажмите для переключения");
        if (ImGui::IsItemClicked()) enable(!running_);
        ImGui::TextDisabled("Культура: %s", settings_.linen ? "лён" : "хлопок");
    }
    if (hudDirty_ && (!menu_ || !ImGui::IsMouseDown(0))) {
        hudDirty_ = false;
        settings_.save();
    }
}

void FarmBot::drawMarker() {
    if (!marker_ || !settings_.showTarget || !running_) return;
    const auto p = *marker_;
    constexpr asi::Color color{0xffcc66ff};
    std::optional<Vec2> previous;
    for (int i = 0; i <= 12; ++i) {
        const float angle = i * std::numbers::pi_v<float> / 6;
        const float x = p.x + std::cos(angle) * settings_.markerRadius;
        const float y = p.y + std::sin(angle) * settings_.markerRadius;
        const auto current = asi::convert3DCoordsToScreen(x, y, p.z);
        if (previous && std::isfinite(current.x) && std::isfinite(current.y) &&
            std::isfinite(previous->x) && std::isfinite(previous->y) &&
            asi::isPointOnScreen(x, y, p.z, 1).value_or(false)) {
            (void)asi::renderDrawLine(current.x, current.y, previous->x, previous->y, 3, color).ok();
        }
        previous = current;
    }
    const auto text = asi::convert3DCoordsToScreen(p.x, p.y, p.z + settings_.markerRadius + 0.5f);
    if (std::isfinite(text.x) && std::isfinite(text.y)) {
        (void)asi::renderFontDrawText(font_, cropLabel(settings_.crop()), text.x, text.y, color, true).ok();
    }
}

}
