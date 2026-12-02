#include "dark_ghetto.hpp"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <format>
#include <numbers>

namespace dark_ghetto {
namespace {

constexpr float windowWidth = 600;
constexpr float windowHeight = 500;
constexpr float titleHeight = 44;
constexpr float sidebarWidth = 160;
constexpr float padding = 14;
constexpr float rowHeight = 34;
constexpr std::array sections{"ГРАФФИТИ", "ЗАКЛАДКИ", "ПРИТОН", "ОБЩИЕ ESP", "НАСТРОЙКИ"};
constexpr ImVec4 bg{0.015f, 0.015f, 0.020f, 1};
constexpr ImVec4 cardFill{0.050f, 0.052f, 0.060f, 1};
constexpr ImVec4 field{0.080f, 0.082f, 0.095f, 1};
constexpr ImVec4 active{0.130f, 0.135f, 0.150f, 1};
constexpr ImVec4 line{0.180f, 0.185f, 0.200f, 1};
constexpr ImVec4 writing{0.940f, 0.945f, 0.960f, 1};
constexpr ImVec4 dim{0.480f, 0.500f, 0.550f, 1};
constexpr ImVec4 knob{0.920f, 0.930f, 0.950f, 1};
constexpr ImVec4 on{0.220f, 0.750f, 0.450f, 1};
constexpr ImVec4 onTrack{0.180f, 0.550f, 0.320f, 1};

struct Blob {
    ImVec4 color;
    float radius;
    double period;
    double phase;
    float x;
    float y;
};

constexpr std::array colored{
    Blob{{0.15f, 0.25f, 0.55f, 1}, 0.72f, 17.0, 0.0, 0.26f, 0.34f},
    Blob{{0.35f, 0.15f, 0.50f, 1}, 0.64f, 23.0, 2.1, 0.74f, 0.62f},
    Blob{{0.10f, 0.45f, 0.40f, 1}, 0.52f, 31.0, 4.2, 0.54f, 0.20f}
};

constexpr std::array graphite{
    Blob{{0.20f, 0.22f, 0.25f, 1}, 0.78f, 19.0, 0.0, 0.24f, 0.30f},
    Blob{{0.12f, 0.13f, 0.15f, 1}, 0.66f, 27.0, 2.4, 0.76f, 0.66f},
    Blob{{0.28f, 0.30f, 0.33f, 1}, 0.44f, 37.0, 4.7, 0.58f, 0.22f}
};

ImU32 tint(ImVec4 color, float opacity = 1) {
    color.w *= opacity;
    return ImGui::ColorConvertFloat4ToU32(color);
}

float ease(float progress) {
    const auto rest = 1 - progress;
    return 1 - rest * rest * rest;
}

float textWidth(ImFont* font, float size, const char* text) {
    return font ? font->CalcTextSizeA(size, FLT_MAX, 0, text).x : ImGui::CalcTextSize(text).x;
}

void tracked(ImDrawList& draw, ImFont* font, ImVec2 position, const char* text, ImU32 color, float tracking) {
    if (font) ImGui::PushFont(font);
    const float size = ImGui::GetFontSize();
    for (std::string_view chars(text); !chars.empty();) {
        const auto first = static_cast<unsigned char>(chars.front());
        std::size_t count = 1;
        if (first >= 0xF0) count = 4;
        else if (first >= 0xE0) count = 3;
        else if (first >= 0xC0) count = 2;
        const std::string symbol(chars.substr(0, count));
        draw.AddText(position, color, symbol.c_str());
        position.x += textWidth(font, size, symbol.c_str()) + tracking;
        chars.remove_prefix(symbol.size());
    }
    if (font) ImGui::PopFont();
}

class MenuStyle {
public:
    MenuStyle() : saved_(ImGui::GetStyle()) {
        auto& style = ImGui::GetStyle();
        style.WindowRounding = 12;
        style.ChildRounding = 10;
        style.FrameRounding = 8;
        style.WindowPadding = {0, 0};
        style.FramePadding = {10, 6};
        style.ItemSpacing = {9, 8};
        auto* colors = style.Colors;
        colors[ImGuiCol_WindowBg] = {bg.x, bg.y, bg.z, 0.92f};
        colors[ImGuiCol_Text] = writing;
        colors[ImGuiCol_TextDisabled] = dim;
        colors[ImGuiCol_Border] = {line.x, line.y, line.z, 0.25f};
        colors[ImGuiCol_FrameBg] = {field.x, field.y, field.z, 0.40f};
        colors[ImGuiCol_FrameBgHovered] = {field.x, field.y, field.z, 0.50f};
        colors[ImGuiCol_FrameBgActive] = {field.x, field.y, field.z, 0.55f};
        colors[ImGuiCol_CheckMark] = on;
        colors[ImGuiCol_ScrollbarBg] = {0, 0, 0, 0};
        colors[ImGuiCol_ScrollbarGrab] = {0, 0, 0, 0};
        colors[ImGuiCol_ScrollbarGrabHovered] = {0, 0, 0, 0};
        colors[ImGuiCol_ScrollbarGrabActive] = {0, 0, 0, 0};
        colors[ImGuiCol_NavHighlight] = {0, 0, 0, 0};
    }

    ~MenuStyle() { ImGui::GetStyle() = saved_; }
    MenuStyle(const MenuStyle&) = delete;
    MenuStyle& operator=(const MenuStyle&) = delete;

private:
    ImGuiStyle saved_;
};

}

void DarkGhetto::initializeFonts() {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
    io.MouseDrawCursor = false;
    const auto fonts = asi::getFolderPath(0x14);
    if (!fonts) return;
    auto path = *fonts / "segoeui.ttf";
    if (!asi::doesFileExist(path)) path = *fonts / "arial.ttf";
    if (!asi::doesFileExist(path)) return;
    auto* atlas = io.Fonts;
    static const ImWchar ranges[]{0x0020, 0x00FF, 0x0400, 0x045F, 0};
    const auto file = asi::text::narrow(path.wstring());
    body_ = atlas->AddFontFromFileTTF(file.c_str(), 15, nullptr, ranges);
    small_ = atlas->AddFontFromFileTTF(file.c_str(), 13, nullptr, ranges);
    heading_ = atlas->AddFontFromFileTTF(file.c_str(), 19, nullptr, ranges);
    bold_ = atlas->AddFontFromFileTTF(file.c_str(), 16, nullptr, ranges);
}

void DarkGhetto::frame() {
    auto& io = ImGui::GetIO();
    io.MouseDrawCursor = false;
    if (!open_ && menuProgress_ <= 0 && !flag("grafEnabled") && !flag("drwhEnabled") &&
        !(flag("pritonEnabled") && flag("pritonTracer"))) return;
    if (!asi::isSampAvailable()) return;

    const double current = now();
    frameDelta_ = static_cast<float>(std::clamp(previousFrame_ == 0 ? 0 : current - previousFrame_, 0.0, 0.1));
    previousFrame_ = current;
    drawEsp();
    menuProgress_ = std::clamp(menuProgress_ + (open_ ? frameDelta_ / 0.28f : -frameDelta_ / 0.20f), 0.0f, 1.0f);
    if (menuProgress_ > 0) {
        drawMenu(current);
        io.MouseDrawCursor = open_ && asi::isGameWindowForeground();
    }
}

void DarkGhetto::drawMenu(double time) {
    const MenuStyle style;
    if (body_) ImGui::PushFont(body_);
    const float grow = ease(menuProgress_);
    ImGui::SetNextWindowPos({screen_.width / 2.0f, screen_.height / 2.0f}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
    ImGui::SetNextWindowSize({windowWidth, windowHeight * std::max(0.02f, grow)}, ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, grow);
    const auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                       ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::Begin("DarkGhetto##menu", nullptr, flags)) {
        ImGui::End();
        ImGui::PopStyleVar();
        if (body_) ImGui::PopFont();
        return;
    }

    auto* draw = ImGui::GetWindowDrawList();
    const auto at = ImGui::GetWindowPos();
    const float height = ImGui::GetWindowHeight();
    drawBackground(*draw, at, height, time, grow);
    draw->AddRect(at, {at.x + windowWidth, at.y + height}, tint(line, fade_ * 0.25f), 12);
    constexpr auto title = "DarkGhetto";
    tracked(*draw, heading_, {at.x + (windowWidth - textWidth(heading_, 19, title)) / 2, at.y + 11},
            title, tint(writing, fade_), 2.4f);
    draw->AddLine({at.x, at.y + titleHeight}, {at.x + windowWidth, at.y + titleHeight}, tint(line, fade_ * 0.20f));
    ImGui::SetCursorPos({windowWidth - 36, 12});
    if (ImGui::InvisibleButton("##close", {20, 20})) setOpen(false);
    const auto cross = tint(ImGui::IsItemHovered() ? writing : dim, fade_);
    const float x = at.x + windowWidth - 36;
    const float y = at.y + 12;
    draw->AddLine({x + 6, y + 6}, {x + 14, y + 14}, cross, 1.6f);
    draw->AddLine({x + 14, y + 6}, {x + 6, y + 14}, cross, 1.6f);

    if (height >= titleHeight + 60) {
        constexpr float top = titleHeight + 12;
        constexpr float sectionHeight = 43;
        const float side = at.x + padding;
        tabProgress_ = std::min(1.0f, tabProgress_ + frameDelta_ / 0.16f);
        sectionProgress_ = std::min(1.4f, sectionProgress_ + frameDelta_);
        std::array<bool, sections.size()> hovered{};
        for (int i = 0; i < static_cast<int>(sections.size()); ++i) {
            ImGui::PushID(i);
            ImGui::SetCursorPos({padding, top + i * sectionHeight});
            if (ImGui::InvisibleButton("##tab", {sidebarWidth - padding, sectionHeight}) && i != tab_) {
                tabFrom_ += (tab_ - tabFrom_) * ease(tabProgress_);
                tabProgress_ = 0;
                sectionProgress_ = 0;
                tab_ = i;
            }
            hovered[i] = ImGui::IsItemHovered();
            ImGui::PopID();
        }
        const float current = at.y + top + (tabFrom_ + (tab_ - tabFrom_) * ease(tabProgress_)) * sectionHeight;
        draw->AddRectFilled({side, current + 2}, {side + sidebarWidth - padding, current + sectionHeight - 2},
                            tint(active, fade_ * 0.45f), 10);
        for (int i = 0; i < static_cast<int>(sections.size()); ++i) {
            const auto ink = i == tab_ ? tint(writing, fade_) : hovered[i] ? tint(writing, fade_ * 0.8f) : tint(dim, fade_);
            tracked(*draw, bold_, {side + 14, at.y + top + sectionHeight * i + (sectionHeight - 16) / 2 - 1},
                    sections[i], ink, 0.6f);
        }
        ImGui::SetCursorPos({sidebarWidth + 14, top});
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
        if (ImGui::BeginChild("##content", {windowWidth - sidebarWidth - padding - 14, -12}, 0, ImGuiWindowFlags_NoScrollbar)) {
            cardWidth_ = ImGui::GetContentRegionAvail().x;
            columnWidth_ = cardWidth_ - padding * 2;
            rowIndex_ = 1;
            fade_ = 1;
            drawSection();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    if (body_) ImGui::PopFont();
}

void DarkGhetto::drawBackground(ImDrawList& draw, ImVec2 at, float height, double time, float alpha) {
    const auto selected = text("bg");
    if (alpha <= 0.01f || selected == "Нет") return;
    const bool gray = selected == "Графит";
    const ImVec2 end{at.x + windowWidth, at.y + height};
    draw.PushClipRect(at, end, true);
    if (gray) {
        const float a = alpha * 0.35f;
        draw.AddRectFilledMultiColor(at, end, tint({0.08f, 0.09f, 0.10f, a}),
            tint({0.03f, 0.03f, 0.04f, a * 0.9f}), tint({0.01f, 0.01f, 0.02f, a * 0.8f}),
            tint({0.05f, 0.06f, 0.07f, a * 0.9f}));
    }
    for (const auto& blob : gray ? graphite : colored) {
        const auto dx = 0.17 * std::sin(time / blob.period * std::numbers::pi * 2 + blob.phase);
        const auto dy = 0.24 * std::cos(time / (blob.period * 1.37) * std::numbers::pi * 2 + blob.phase);
        const ImVec2 center{at.x + windowWidth * (blob.x + static_cast<float>(dx)),
                            at.y + height * (blob.y + static_cast<float>(dy))};
        const float radius = std::max(windowWidth, height) * blob.radius;
        for (int i = 13; i >= 1; --i) {
            const float scale = i / 13.0f;
            const float opacity = alpha * (gray ? 0.05f : 0.08f) * std::pow(1 - scale, 1.4f);
            draw.AddCircleFilled(center, radius * scale, tint(blob.color, opacity), 32);
        }
    }
    draw.PopClipRect();
}

DarkGhetto::Row DarkGhetto::rowStart() {
    ++rowIndex_;
    fade_ = std::clamp((sectionProgress_ - (rowIndex_ - 1) * 0.04f) / 0.20f, 0.0f, 1.0f);
    const Row row{ImGui::GetCursorScreenPos(), ImGui::GetWindowDrawList()};
    ImGui::Dummy({columnWidth_, rowHeight});
    return row;
}

void DarkGhetto::rowLabel(const Row& row, const char* label) {
    tracked(*row.draw, bold_, {row.pos.x, row.pos.y + 8}, label, tint(writing, fade_), 0.6f);
}

void DarkGhetto::card(const std::function<void()>& content) {
    auto* draw = ImGui::GetWindowDrawList();
    draw->ChannelsSplit(2);
    draw->ChannelsSetCurrent(1);
    ImGui::Dummy({cardWidth_, padding - 4});
    ImGui::Indent(padding);
    ImGui::BeginGroup();
    content();
    ImGui::EndGroup();
    const auto min = ImGui::GetItemRectMin();
    const auto max = ImGui::GetItemRectMax();
    ImGui::Unindent(padding);
    ImGui::Dummy({cardWidth_, padding - 4});
    draw->ChannelsSetCurrent(0);
    const ImVec2 a{min.x - padding, min.y - padding + 2}, b{min.x - padding + cardWidth_, max.y + padding - 2};
    draw->AddRectFilled(a, b, tint(cardFill, fade_ * 0.50f), 12);
    draw->AddRect(a, b, tint(line, fade_ * 0.25f), 12);
    draw->ChannelsMerge();
    ImGui::Dummy({cardWidth_, 10});
}

void DarkGhetto::toggleRow(const char* label, std::string_view key) {
    const auto row = rowStart();
    const bool enabled = flag(key);
    auto& progress = toggleProgress_.try_emplace(key, enabled ? 1.0f : 0.0f).first->second;
    progress = std::clamp(progress + (enabled ? 1 : -1) * frameDelta_ / 0.12f, 0.0f, 1.0f);
    const float x = row.pos.x + columnWidth_ - 44;
    const float y = row.pos.y + (rowHeight - 24) / 2;
    ImGui::SetCursorScreenPos(row.pos);
    if (ImGui::InvisibleButton(key.data(), {columnWidth_, rowHeight})) {
        set(key, !enabled);
        saveConfig();
    }
    rowLabel(row, label);
    row.draw->AddRectFilled({x, y}, {x + 44, y + 24}, tint(field, fade_ * (ImGui::IsItemHovered() ? 0.35f : 0.30f)), 12);
    if (progress > 0) row.draw->AddRectFilled({x, y}, {x + 44, y + 24}, tint(onTrack, fade_ * progress * 0.45f), 12);
    row.draw->AddRect({x, y}, {x + 44, y + 24}, progress > 0.5f ? tint(on, fade_ * 0.55f) : tint(line, fade_ * 0.20f), 12);
    row.draw->AddCircleFilled({x + 12 + 20 * progress, y + 12}, 9, tint(knob, fade_ * (0.65f + 0.35f * progress)), 20);
}

void DarkGhetto::sliderRow(const char* label, std::string_view key, float lo, float hi, const char* suffix) {
    const auto row = rowStart();
    constexpr float track = 110;
    constexpr float valueWidth = 70;
    float value = std::clamp(number(key), lo, hi);
    const float x = row.pos.x + columnWidth_ - valueWidth - 14 - track;
    const float y = row.pos.y + rowHeight / 2;
    ImGui::SetCursorScreenPos({x - 6, row.pos.y});
    ImGui::InvisibleButton(key.data(), {track + 12, rowHeight});
    auto& dragging = dragging_[key];
    if (ImGui::IsItemActive()) {
        value = std::floor(lo + (hi - lo) * std::clamp((ImGui::GetIO().MousePos.x - x) / track, 0.0f, 1.0f));
        if (key == "delayMin") value = std::min(value, number("delayMax"));
        else if (key == "delayMax") value = std::max(value, number("delayMin"));
        else if (key == "minDist") value = std::min(value, number("maxDist"));
        else if (key == "maxDist") value = std::max(value, number("minDist"));
        set(key, value);
        dragging = true;
    } else if (dragging) {
        dragging = false;
        saveConfig();
    }
    rowLabel(row, label);
    const float fill = track * std::clamp((value - lo) / (hi - lo), 0.0f, 1.0f);
    row.draw->AddRectFilled({x, y - 2}, {x + track, y + 2}, tint(field, fade_ * 0.30f), 2);
    row.draw->AddRectFilled({x, y - 2}, {x + fill, y + 2}, tint(knob, fade_ * 0.90f), 2);
    row.draw->AddCircleFilled({x + fill, y}, 8, tint(knob, fade_), 24);
    const ImVec2 from{row.pos.x + columnWidth_ - valueWidth, row.pos.y + (rowHeight - 28) / 2};
    const ImVec2 to{from.x + valueWidth, from.y + 28};
    row.draw->AddRectFilled(from, to, tint(field, fade_ * 0.40f), 8);
    row.draw->AddRect(from, to, tint(line, fade_ * 0.20f), 8);
    if (small_) ImGui::PushFont(small_);
    const auto labelValue = std::format("{}{}", value, suffix);
    row.draw->AddText({from.x + 6, from.y + 6}, tint(writing, fade_), labelValue.c_str());
    if (small_) ImGui::PopFont();
}

void DarkGhetto::colorRow(const char* label, std::string_view key, std::array<float, 4>& values) {
    const auto row = rowStart();
    rowLabel(row, label);
    ImGui::SetCursorScreenPos({row.pos.x + columnWidth_ - 140, row.pos.y + 4});
    ImGui::SetNextItemWidth(140);
    if (ImGui::ColorEdit4(key.data(), values.data(), ImGuiColorEditFlags_NoLabel)) {
        for (std::size_t i = 0; i < values.size(); ++i) set(std::string(key) + "RGBA"[i], values[i]);
        saveConfig();
    }
}

void DarkGhetto::buttonRow(const char* label, const char* caption, bool danger, const std::function<void()>& action) {
    const auto row = rowStart();
    rowLabel(row, label);
    const ImVec2 at{row.pos.x + columnWidth_ - 110, row.pos.y + (rowHeight - 26) / 2};
    ImGui::SetCursorScreenPos(at);
    if (ImGui::InvisibleButton(label, {110, 26})) action();
    const auto hover = ImGui::IsItemHovered();
    const auto pressed = ImGui::IsItemActive();
    auto color = hover ? tint(active, pressed ? 0.8f : 1.0f) : tint(field, 0.8f);
    if (danger) color = hover ? (pressed ? tint({0.7f, 0.15f, 0.15f, 0.8f}) : tint({0.8f, 0.2f, 0.2f, 0.9f}))
                              : tint({0.6f, 0.1f, 0.1f, 0.6f});
    row.draw->AddRectFilled(at, {at.x + 110, at.y + 26}, color, 6);
    if (small_) ImGui::PushFont(small_);
    row.draw->AddText({at.x + (110 - textWidth(small_, 13, caption)) / 2, at.y + 5}, tint(writing, fade_), caption);
    if (small_) ImGui::PopFont();
}

void DarkGhetto::drawSection() {
    switch (tab_) {
    case 0:
        card([this] {
            toggleRow("ВКЛЮЧИТЬ ГРАФФИТИ", "grafEnabled");
            toggleRow("ТОЛЬКО ДОСТУПНЫЕ", "grafOnlyAvailable");
        });
        card([this] {
            toggleRow("АВТО-КРАСКА (ЛЕГИТ)", "autoPaint");
            sliderRow("МИН. ЗАДЕРЖКА (МС)", "delayMin", 50, 1000, " мс");
            sliderRow("МАКС. ЗАДЕРЖКА (МС)", "delayMax", 50, 1000, " мс");
        });
        break;
    case 1:
        card([this] {
            toggleRow("ВКЛЮЧИТЬ ЗАКЛАДКИ", "drwhEnabled");
            const auto row = rowStart();
            rowLabel(row, "ИСКОМОЕ СЛОВО");
            ImGui::SetCursorScreenPos({row.pos.x + columnWidth_ - 140, row.pos.y + 4});
            ImGui::SetNextItemWidth(140);
            ImGui::InputText("##kw", keyword_.data(), keyword_.size());
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                set("keyword", keyword_.data());
                saveConfig();
            }
        });
        break;
    case 2:
        card([this] {
            toggleRow("ВКЛЮЧИТЬ ПОМОЩНИК ПРИТОНА", "pritonEnabled");
            toggleRow("АВТО-ПОСАДКА И СБОР", "pritonAutoFarm");
            toggleRow("ТРЕЙСЕР НА ГОТОВЫЙ УКРОП", "pritonTracer");
        });
        break;
    case 3:
        card([this] {
            sliderRow("МИН. ДИСТАНЦИЯ", "minDist", 0, 50);
            sliderRow("МАКС. ДИСТАНЦИЯ", "maxDist", 10, 500);
            toggleRow("РИСОВАТЬ ЛИНИИ", "drawLines");
            toggleRow("СПИСОК ВНЕ ЭКРАНА", "showList");
        });
        break;
    case 4:
        card([this] {
            colorRow("ЦВЕТ ТРЕЙСЕРА", "colLine", lineColor_);
            colorRow("ЦВЕТ ТЕКСТА", "colText", textColor_);
            const auto row = rowStart();
            rowLabel(row, "ФОН МЕНЮ");
            ImGui::SetCursorScreenPos({row.pos.x + columnWidth_ - 140, row.pos.y + 4});
            ImGui::SetNextItemWidth(140);
            if (ImGui::Combo("##bg", &background_, backgrounds.data(), static_cast<int>(backgrounds.size()))) {
                set("bg", backgrounds[background_]);
                saveConfig();
            }
        });
        card([this] {
            buttonRow("СБРОС НАСТРОЕК", "ПО УМОЛЧАНИЮ", false, [this] {
                loadConfig();
                saveConfig();
            });
            buttonRow("УПРАВЛЕНИЕ СКРИПТОМ", "ВЫГРУЗИТЬ", true, [this] {
                saveConfig();
                asi::lua_thread::create([]() -> asi::Task {
                    co_await asi::wait(0);
                    (void)asi::thisPlugin().unload().ok();
                });
            });
        });
        break;
    }
}

}
