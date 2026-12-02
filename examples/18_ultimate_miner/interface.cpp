#include "miner.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace ultimate_miner {
namespace {

constexpr ImVec4 cyan{0.05f, 0.85f, 1, 1};
constexpr ImVec4 purple{0.61f, 0.35f, 1, 1};
constexpr ImVec4 green{0.20f, 1, 0.55f, 1};
constexpr ImVec4 dim{0.35f, 0.40f, 0.50f, 1};
constexpr std::array tabs{"Основное", "ESP", "Бот", "База", "Спавн", "Доход", "Маршруты", "Авто-ответ"};

class MenuStyle {
public:
    MenuStyle() : original_(ImGui::GetStyle()) {
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 12;
        style.ChildRounding = 10;
        style.FrameRounding = 8;
        style.PopupRounding = 8;
        style.ScrollbarRounding = 10;
        style.GrabRounding = 8;
        style.WindowBorderSize = 1;
        style.FrameBorderSize = 0;
        style.WindowPadding = {16, 14};
        style.FramePadding = {10, 6};
        style.ItemSpacing = {10, 8};
        style.ItemInnerSpacing = {8, 6};
        style.ScrollbarSize = 12;
        style.GrabMinSize = 10;
        style.WindowTitleAlign = {0.5f, 0.5f};

        auto* color = style.Colors;
        color[ImGuiCol_Text] = {0.92f, 0.96f, 0.99f, 1};
        color[ImGuiCol_TextDisabled] = {0.40f, 0.48f, 0.56f, 1};
        color[ImGuiCol_WindowBg] = {0.028f, 0.035f, 0.055f, 0.98f};
        color[ImGuiCol_ChildBg] = {0.045f, 0.055f, 0.080f, 0.60f};
        color[ImGuiCol_PopupBg] = {0.040f, 0.050f, 0.075f, 0.98f};
        color[ImGuiCol_Border] = {0.05f, 0.85f, 1, 0.18f};
        color[ImGuiCol_BorderShadow] = {0, 0, 0, 0};
        color[ImGuiCol_FrameBg] = {0.08f, 0.10f, 0.15f, 1};
        color[ImGuiCol_FrameBgHovered] = {0.10f, 0.18f, 0.26f, 1};
        color[ImGuiCol_FrameBgActive] = {0.05f, 0.85f, 1, 0.25f};
        color[ImGuiCol_TitleBg] = {0.025f, 0.030f, 0.050f, 1};
        color[ImGuiCol_TitleBgActive] = {0.035f, 0.25f, 0.38f, 1};
        color[ImGuiCol_TitleBgCollapsed] = {0.025f, 0.030f, 0.050f, 0.75f};
        color[ImGuiCol_Button] = {0.08f, 0.12f, 0.18f, 1};
        color[ImGuiCol_ButtonHovered] = {0.05f, 0.55f, 0.85f, 0.45f};
        color[ImGuiCol_ButtonActive] = {0.05f, 0.85f, 1, 0.60f};
        color[ImGuiCol_Header] = {0.08f, 0.14f, 0.20f, 1};
        color[ImGuiCol_HeaderHovered] = {0.05f, 0.85f, 1, 0.25f};
        color[ImGuiCol_HeaderActive] = {0.05f, 0.85f, 1, 0.40f};
        color[ImGuiCol_CheckMark] = {0.05f, 0.92f, 1, 1};
        color[ImGuiCol_SliderGrab] = {0.05f, 0.85f, 1, 0.85f};
        color[ImGuiCol_SliderGrabActive] = purple;
        color[ImGuiCol_Separator] = {0.05f, 0.85f, 1, 0.15f};
        color[ImGuiCol_SeparatorHovered] = {0.05f, 0.85f, 1, 0.50f};
        color[ImGuiCol_SeparatorActive] = {0.61f, 0.35f, 1, 0.80f};
        color[ImGuiCol_ScrollbarBg] = {0.020f, 0.025f, 0.045f, 0.60f};
        color[ImGuiCol_ScrollbarGrab] = {0.08f, 0.14f, 0.20f, 1};
        color[ImGuiCol_ScrollbarGrabHovered] = {0.05f, 0.85f, 1, 0.35f};
        color[ImGuiCol_ScrollbarGrabActive] = {0.61f, 0.35f, 1, 0.80f};
        color[ImGuiCol_PlotHistogram] = cyan;
        color[ImGuiCol_PlotHistogramHovered] = purple;
    }

    ~MenuStyle() { ImGui::GetStyle() = original_; }

    MenuStyle(const MenuStyle&) = delete;
    MenuStyle& operator=(const MenuStyle&) = delete;

private:
    ImGuiStyle original_;
};

bool toggle(const char* label, bool& value) {
    constexpr ImVec4 on{0, 0.72f, 0.92f, 1};
    constexpr ImVec4 off{0.12f, 0.14f, 0.19f, 1};
    constexpr ImVec4 offHover{0.18f, 0.21f, 0.28f, 1};
    ImGui::PushID(label);
    ImGui::PushStyleColor(ImGuiCol_Button, value ? on : off);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, value ? cyan : offHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, value ? cyan : offHover);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12);
    const bool clicked = ImGui::Button(value ? "  ON  " : "  OFF ", {64, 26});
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    ImGui::PopID();
    ImGui::SameLine();
    ImGui::TextColored(value ? cyan : dim, "%s", label);
    if (clicked) value = !value;
    return clicked;
}

void separator(ImVec4 color) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Separator, color);
    ImGui::Separator();
    ImGui::PopStyleColor();
    ImGui::Spacing();
}

int drawTabs(int current) {
    constexpr float spacing = 4;
    const auto width = std::max(45.0f, std::floor((ImGui::GetWindowWidth() - 32 - spacing * (tabs.size() - 1)) / tabs.size()));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {spacing, 8});
    for (int i = 0; i < static_cast<int>(tabs.size()); ++i) {
        if (i != 0) ImGui::SameLine();
        if (current == i) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.50f, 0.28f, 0.90f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.55f, 0.32f, 0.95f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, purple);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{1, 1, 1, 1});
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.06f, 0.08f, 0.12f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.10f, 0.14f, 0.22f, 1});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.14f, 0.18f, 0.28f, 1});
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.50f, 0.55f, 0.65f, 1});
        }
        if (ImGui::Button(tabs[i], {width, 30})) current = i;
        ImGui::PopStyleColor(4);
    }
    ImGui::PopStyleVar(2);
    return current;
}

}

void Miner::initFont() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    const auto fonts = asi::getFolderPath(0x14);
    if (!fonts) return;
    const auto path = *fonts / "arial.ttf";
    if (!asi::doesFileExist(path)) return;
    auto* atlas = io.Fonts;
    menuFont_ = atlas->AddFontFromFileTTF(asi::text::narrow(path.wstring()).c_str(), 13, nullptr, atlas->GetGlyphRangesCyrillic());
}

void Miner::renderMenu() {
    if (!windowOpen_) return;
    const MenuStyle style;
    if (menuFont_) ImGui::PushFont(menuFont_);
    ImGui::SetNextWindowSize({680, 560}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos({200, 200}, ImGuiCond_FirstUseEver);
    bool open = true;
    if (ImGui::Begin("Ultimate Miner##mainwnd", &open, ImGuiWindowFlags_NoCollapse)) {
        ImGui::TextColored(cyan, "ULTIMATE MINER");
        ImGui::SameLine();
        ImGui::TextColored(dim, "v2.1");
        ImGui::SameLine(ImGui::GetWindowWidth() - 180);
        ImGui::TextColored(purple, "Точек в базе: %zu", database_.all().size());
        separator({0.05f, 0.85f, 1, 0.40f});
        tab_ = static_cast<Tab>(drawTabs(static_cast<int>(tab_)));
        separator({0.61f, 0.35f, 1, 0.30f});

        bool changed = false;
        switch (tab_) {
        case Tab::main:
            changed |= toggle("Бег CJ", settings_.cjRun);
            changed |= toggle("Бесконечный бег", settings_.infiniteRun);
            changed |= toggle("Анти-падение", settings_.preventFall);
            changed |= toggle("Авто-выкапывание (ALT)", settings_.autoMine);
            changed |= toggle("Фаст Волк (свой бег)", settings_.fastWalk);
            if (settings_.fastWalk) {
                ImGui::Spacing();
                ImGui::SetNextItemWidth(200);
                changed |= ImGui::SliderFloat("Скорость бега", &settings_.walkSpeed, 1, 3, "%.2fx");
            }
            break;
        case Tab::esp:
            changed |= toggle("Обычный РВХ (150м)", settings_.basicEsp);
            changed |= toggle("Умный спавн РВХ", settings_.smartEsp);
            ImGui::TextWrapped("Умный РВХ показывает таймеры спавна руды даже вне зоны прорисовки.");
            ImGui::Spacing();
            changed |= toggle("Трассеры до руды (линии)", settings_.renderLines);
            changed |= toggle("Статистика руд (HUD)", settings_.showStats);
            ImGui::Spacing();
            ImGui::SetNextItemWidth(130);
            changed |= ImGui::InputInt("Спавн таймер (сек)", &settings_.spawnTime);
            break;
        case Tab::bot:
            changed |= toggle("Авто-маршрут", settings_.autoRoute);
            ImGui::TextWrapped("Сам бегает к готовой руде (или встаёт под ту, что вот-вот появится). Копание оставь на Авто-выкапывание.");
            separator(ImGui::GetStyleColorVec4(ImGuiCol_Separator));
            changed |= toggle("Авто-выкапывание (ALT)", settings_.autoMine);
            ImGui::TextWrapped("Авто-копает руду рядом, имитируя нажатие ALT.");
            separator(ImGui::GetStyleColorVec4(ImGuiCol_Separator));
            ImGui::TextColored(cyan, "Активный маршрут: %s (%zu точек)",
                               settings_.activeRoute.empty() ? "стандартный" : settings_.activeRoute.c_str(), route_.size());
            ImGui::TextDisabled("Запись, выбор и удаление маршрутов — на вкладке \"Маршруты\".");
            break;
        case Tab::database:
            ImGui::TextColored(cyan, "Точек в базе: %zu", database_.all().size());
            ImGui::Spacing();
            if (ImGui::Button("Экспорт базы", {205, 30})) exportDatabase();
            ImGui::SameLine();
            if (ImGui::Button("Импорт (слияние)", {205, 30})) importDatabase();
            ImGui::Spacing();
            ImGui::TextDisabled("Для импорта положи miner_import.dat рядом с плагином.");
            break;
        case Tab::spawn: drawSpawn(); break;
        case Tab::income: drawIncome(); break;
        case Tab::routes: drawRoutes(); break;
        case Tab::reply: drawReplies(); break;
        }
        if (changed) saveSettings();
    }
    ImGui::End();
    if (menuFont_) ImGui::PopFont();
    if (!open) setWindow(false);
}

void Miner::drawSpawn() {
    if (spawnSamples_ > 0) {
        ImGui::Text("Замеров: %d    Среднее: %lldс    Текущий: %dс",
                    spawnSamples_, spawnSampleSum_ / spawnSamples_, settings_.spawnTime);
        ImGui::Spacing();
        const auto label = std::format("{}/10", spawnSamples_);
        ImGui::ProgressBar(std::min(1.0f, spawnSamples_ / 10.0f), {-1, 18}, label.c_str());
        ImGui::Spacing();
        if (spawnSamples_ >= 10) ImGui::TextColored(green, "Таймер откалиброван автоматически");
        else ImGui::TextColored(purple, "Накапливаем замеры...");
    } else {
        ImGui::TextDisabled("Нет замеров. Играй — скрипт сам замеряет время респавна.");
    }
    ImGui::Spacing();
    if (ImGui::Button("Сбросить замеры", {-1, 26})) {
        spawnSampleSum_ = 0;
        spawnSamples_ = 0;
    }
}

void Miner::drawIncome() {
    ImGui::TextWrapped("Задай цену за 1 шт. каждого типа руды. Доход считается из добытого за сессию.");
    ImGui::Spacing();
    ImGui::PushItemWidth(140);
    bool changed = false;
    for (std::size_t i = 1; i < oreNames.size(); ++i) {
        changed |= ImGui::InputInt(oreNames[i], &settings_.prices[i]);
    }
    ImGui::PopItemWidth();
    if (changed) saveSettings();
    separator(ImGui::GetStyleColorVec4(ImGuiCol_Separator));
    ImGui::TextColored(cyan, "Доход за сессию: %lld", income());
    ImGui::TextColored(purple, "Доход в час: %.0f", income() / sessionHours());
    ImGui::TextDisabled("Добыто всего: %lld шт.", std::accumulate(mined_.begin() + 1, mined_.end(), std::int64_t{0}));
}

void Miner::drawRoutes() {
    ImGui::TextColored(cyan, "Активный: %s  (%zu точек)",
                       settings_.activeRoute.empty() ? "стандартный" : settings_.activeRoute.c_str(), route_.size());
    ImGui::Spacing();
    if (recording_) {
        ImGui::TextColored(purple, "ЗАПИСЬ... точек: %zu", recorded_.size());
        if (ImGui::Button("Остановить и сохранить", {-1, 30})) toggleRecording(routeInput_.data(), true);
    } else {
        ImGui::TextUnformatted("Имя нового маршрута:");
        ImGui::SetNextItemWidth(-1);
        ImGui::InputText("##rname", routeInput_.data(), routeInput_.size());
        if (ImGui::Button("Записать маршрут", {-1, 30})) toggleRecording({}, true);
        ImGui::TextDisabled("Имя можно задать в чате: /minerec имя  (стоп: /minerec)");
    }
    separator(ImGui::GetStyleColorVec4(ImGuiCol_Separator));
    ImGui::TextColored(cyan, "Сохранённые маршруты:");
    ImGui::Spacing();
    const auto names = routeNames();
    if (names.empty()) ImGui::TextDisabled("Пока нет. Запиши первый маршрут выше.");
    for (const auto& name : names) {
        ImGui::PushID(name.c_str());
        const bool active = name == settings_.activeRoute;
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, purple);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, purple);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, purple);
        }
        if (ImGui::Button((active ? "> " + name : name).c_str(), {-66, 26})) selectRoute(name);
        if (active) ImGui::PopStyleColor(3);
        ImGui::SameLine();
        if (ImGui::Button("X", {54, 26})) deleteRoute(name);
        ImGui::PopID();
    }
}

void Miner::drawReplies() {
    ImGui::TextColored(cyan, "Авто-ответ в /b чат");
    ImGui::Spacing();
    bool changed = toggle("Включить авто-ответ", settings_.autoRespond);
    ImGui::Spacing();
    ImGui::TextColored(settings_.autoRespond ? green : dim,
                       settings_.autoRespond ? "Статус: Активен" : "Статус: Отключен");
    separator({0.05f, 0.85f, 1, 0.20f});
    ImGui::TextColored(purple, "Фразы для ответа:");
    ImGui::Spacing();
    ImGui::TextDisabled("Пример: Я тут, да здесь...");
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##auto_resp_str", replyInput_.data(), replyInput_.size())) {
        settings_.replies = replyInput_.data();
        changed = true;
    }
    ImGui::Spacing();
    ImGui::TextColored(dim, "Укажите варианты через запятую,");
    ImGui::TextColored(dim, "бот выберет один случайно.");
    separator({0.05f, 0.85f, 1, 0.20f});
    ImGui::TextColored(purple, "Настройки:");
    ImGui::Spacing();
    ImGui::SetNextItemWidth(200);
    changed |= ImGui::SliderInt("Задержка (сек)##autodelay", &settings_.replyCooldown, 1, 15);
    separator({0.05f, 0.85f, 1, 0.20f});
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0, 0.55f, 0.75f, 1});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.05f, 0.70f, 0.90f, 1});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, cyan);
    if (ImGui::Button("Отправить сейчас##mansend", {-1, 32})) sendReply();
    ImGui::PopStyleColor(3);
    ImGui::Spacing();
    ImGui::TextColored(dim, "Авто-ответ срабатывает при");
    ImGui::TextColored(dim, "входящем сообщении в /b чат.");
    if (changed) saveSettings();
}

}
