#include <asi/sdk.hpp>

#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <fstream>
#include <string>
#include <string_view>

namespace {

constexpr const char* profileUrl = "https://www.blast.hk/members/600714/";
constexpr auto configName = "autopiar_config.json.ini";
constexpr auto existingConfigName = "autopiar_config.json";

constexpr ImVec4 accent{0.28f, 0.78f, 1.00f, 1.0f};
constexpr ImVec4 green{0.30f, 0.90f, 0.45f, 1.0f};
constexpr ImVec4 red{1.00f, 0.35f, 0.40f, 1.0f};
constexpr ImVec4 yellow{1.00f, 0.80f, 0.30f, 1.0f};
constexpr ImVec4 purple{0.70f, 0.45f, 1.00f, 1.0f};
constexpr ImVec4 dim{0.60f, 0.60f, 0.68f, 1.0f};
constexpr ImVec4 cardBackground{0.13f, 0.13f, 0.19f, 0.90f};

struct Channel {
    const char* command;
    const char* label;
    bool enabled = false;
    std::array<char, 128> text{};
};

std::string_view trim(std::string_view text) {
    constexpr std::string_view space = " \t\r\n";
    const auto first = text.find_first_not_of(space);
    if (first == std::string_view::npos) return {};
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}

asi::json::Value readMessages(const std::filesystem::path& path) {
    auto messages = asi::json::Value::object();
    std::ifstream input(path);
    bool insideMessages = false;
    for (std::string line; std::getline(input, line);) {
        const auto text = trim(line);
        if (text.starts_with('[') && text.ends_with(']')) {
            insideMessages = text == "[messages]";
        } else if (insideMessages) {
            const auto equals = line.find('=');
            if (equals == std::string::npos) continue;
            const auto name = trim(std::string_view(line).substr(0, equals));
            auto value = std::string_view(line).substr(equals + 1);
            if (equals && line[equals - 1] == ' ' && value.starts_with(' ')) value.remove_prefix(1);
            messages[name] = asi::text::isValidUtf8(value) ? std::string(value) : asi::text::convert(value, 1251, 65001);
        }
    }
    return messages;
}

double clockSeconds() {
    return static_cast<double>(std::clock()) / CLOCKS_PER_SEC;
}

void applyStyle(ImGuiStyle& style) {
    style.WindowRounding = 14;
    style.ChildRounding = 10;
    style.FrameRounding = 8;
    style.GrabRounding = 8;
    style.PopupRounding = 10;
    style.ScrollbarRounding = 10;
    style.WindowPadding = {0, 0};
    style.FramePadding = {12, 8};
    style.ItemSpacing = {10, 10};
    style.ItemInnerSpacing = {8, 6};
    style.ScrollbarSize = 10;
    style.Colors[ImGuiCol_WindowBg] = {0.06f, 0.06f, 0.09f, 0.98f};
    style.Colors[ImGuiCol_ChildBg] = {0.09f, 0.09f, 0.13f, 0.55f};
    style.Colors[ImGuiCol_PopupBg] = {0.08f, 0.08f, 0.11f, 0.98f};
    style.Colors[ImGuiCol_Border] = {accent.x, accent.y, accent.z, 0.25f};
    style.Colors[ImGuiCol_FrameBg] = {0.13f, 0.13f, 0.18f, 1.00f};
    style.Colors[ImGuiCol_FrameBgHovered] = {0.17f, 0.17f, 0.23f, 1.00f};
    style.Colors[ImGuiCol_FrameBgActive] = {0.20f, 0.20f, 0.27f, 1.00f};
    style.Colors[ImGuiCol_TitleBg] = {0.05f, 0.05f, 0.08f, 1.00f};
    style.Colors[ImGuiCol_TitleBgActive] = {0.07f, 0.07f, 0.11f, 1.00f};
    style.Colors[ImGuiCol_Text] = {0.92f, 0.92f, 0.95f, 1.00f};
    style.Colors[ImGuiCol_TextDisabled] = dim;
    style.Colors[ImGuiCol_CheckMark] = accent;
    style.Colors[ImGuiCol_SliderGrab] = accent;
    style.Colors[ImGuiCol_SliderGrabActive] = {accent.x, accent.y, accent.z, 0.85f};
    style.Colors[ImGuiCol_Button] = {0.15f, 0.15f, 0.20f, 1.00f};
    style.Colors[ImGuiCol_ButtonHovered] = {accent.x, accent.y, accent.z, 0.65f};
    style.Colors[ImGuiCol_ButtonActive] = {accent.x, accent.y, accent.z, 0.45f};
    style.Colors[ImGuiCol_Header] = {accent.x, accent.y, accent.z, 0.35f};
    style.Colors[ImGuiCol_HeaderHovered] = {accent.x, accent.y, accent.z, 0.55f};
    style.Colors[ImGuiCol_HeaderActive] = {accent.x, accent.y, accent.z, 0.75f};
    style.Colors[ImGuiCol_Separator] = {accent.x, accent.y, accent.z, 0.22f};
}

template <typename Draw>
void card(const char* id, const char* title, Draw&& contents) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, cardBackground);
    if (ImGui::BeginChild(id, {-1, 0})) {
        ImGui::Dummy({0, 4});
        ImGui::Indent(16);
        ImGui::TextColored(accent, "%s", title);
        ImGui::Separator();
        ImGui::Dummy({0, 2});
        contents();
        ImGui::Unindent(16);
        ImGui::Dummy({0, 4});
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void stat(const char* label, std::string_view value, ImVec4 color) {
    ImGui::TextUnformatted(label);
    ImGui::SameLine(240);
    ImGui::TextColored(color, "%.*s", static_cast<int>(value.size()), value.data());
}

void heading(const char* text) {
    ImGui::TextColored(accent, "%s", text);
    ImGui::Separator();
    ImGui::Dummy({0, 6});
}

class AutoPiar {
public:
    asi::Task run() {
        loadSettings();
        asi::onExitScript([this](bool) { saveSettings(); });
        co_await asi::sampReady();
        auto command = asi::sampRegisterChatCommand("piar", [this](std::string_view) {
            setOpen(!open_);
            copiedAt_.reset();
        });
        if (!command) asi::log::warn(command.error().message);
        asi::gui::onInitialize([] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
        });
        asi::gui::onFrame([this] {
            drawMenu();
            ImGui::GetIO().MouseDrawCursor = open_ && asi::isGameWindowForeground();
        });

        while (true) {
            co_await asi::wait(0);
            sendScheduledMessages();
        }
    }

private:
    void loadSettings() {
        const auto directory = asi::moduleDirectory();
        const auto originalPath = directory / configName;
        const auto existingPath = directory / existingConfigName;
        path_ = !asi::doesFileExist(originalPath) && asi::doesFileExist(existingPath) ? existingPath : originalPath;
        auto config = asi::json::load(path_.wstring());
        if (!config || !config->isObject()) {
            config = asi::inicfg::load(asi::json::Value::object(), path_);
            if (config) (*config)["messages"] = readMessages(path_);
        }
        if (!config) return;
        const auto general = [&](std::string_view key) {
            if (const auto* section = config->find("settings"); section && section->isObject()) {
                if (const auto* field = section->find(key)) return field;
            }
            return config->find(key);
        };
        if (const auto* field = general("enabled")) enabled_ = field->asBool();
        if (const auto* field = general("cooldown")) cooldown_ = static_cast<int>(field->asInteger(60));
        if (const auto* field = general("antiAfkEnabled")) antiAfk_ = field->asBool(true);
        if (const auto* field = general("antiAfkCooldown")) antiAfkCooldown_ = static_cast<int>(field->asInteger(180));
        const auto* messages = config->find("messages");
        const auto* enabledChannels = config->find("send_to");
        for (auto& channel : channels_) {
            if (messages) {
                if (const auto* field = messages->find(channel.command)) {
                    const auto value = field->asString();
                    auto length = std::min(value.size(), channel.text.size() - 1);
                    if (length < value.size()) {
                        while (length && (static_cast<unsigned char>(value[length]) & 0xC0) == 0x80) --length;
                    }
                    std::copy_n(value.begin(), length, channel.text.begin());
                }
            }
            if (enabledChannels) {
                if (const auto* field = enabledChannels->find(channel.command)) channel.enabled = field->asBool();
            }
        }
    }

    void saveSettings() const {
        auto messages = asi::json::Value::object();
        auto enabledChannels = asi::json::Value::object();
        for (const auto& channel : channels_) {
            messages[channel.command] = channel.text.data();
            enabledChannels[channel.command] = channel.enabled;
        }
        const auto saved = asi::inicfg::save(asi::json::Object{
            {"settings", asi::json::Object{
                {"enabled", enabled_}, {"cooldown", cooldown_},
                {"antiAfkEnabled", antiAfk_}, {"antiAfkCooldown", antiAfkCooldown_}
            }},
            {"messages", std::move(messages)},
            {"send_to", std::move(enabledChannels)}
        }, path_);
        if (!saved) asi::log::warn(saved.error().message);
    }

    void sendScheduledMessages() {
        const auto now = clockSeconds();
        if (enabled_ && now - lastSent_ >= cooldown_) {
            for (const auto& channel : channels_) {
                if (!channel.enabled || !channel.text.front()) continue;
                const auto message = std::format("/{} {}", channel.command, channel.text.data());
                (void)asi::sampSendChat(asi::gameBytes(message));
                if (std::string_view(channel.command) == "ad") {
                    asi::lua_thread::create([]() -> asi::Task {
                        co_await asi::wait(500);
                        if (asi::sampIsDialogActive()) (void)asi::sampCloseCurrentDialogWithButton(0);
                    });
                }
            }
            lastSent_ = now;
            ++sent_;
        }
        const auto antiAfkNow = clockSeconds();
        if (antiAfk_ && antiAfkNow - lastAntiAfk_ >= antiAfkCooldown_) {
            (void)asi::sampSendChat("/me осматривается");
            lastAntiAfk_ = antiAfkNow;
            ++afkSent_;
        }
    }

    void setOpen(bool open) {
        open_ = open;
        (void)asi::gui::setInputCapture(open);
    }

    void drawHeader() {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0.04f, 0.04f, 0.07f, 0.95f});
        if (ImGui::BeginChild("##header", {-1, 64})) {
            ImGui::SetCursorPos({24, 18});
            ImGui::SetWindowFontScale(1.5f);
            ImGui::TextColored(accent, "AUTO PIAR");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::SetCursorPos({240, 28});
            ImGui::TextColored(dim, "|  Arizona RP  ·  Auto Message System");
            ImGui::SetCursorPos({680, 24});
            ImGui::TextColored(enabled_ ? green : red, "%s", enabled_ ? "РАБОТАЕТ" : "ОСТАНОВЛЕН");
            ImGui::SetCursorPos({930, 18});
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.65f, 0.18f, 0.22f, 0.90f});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.90f, 0.28f, 0.32f, 1.00f});
            if (ImGui::Button("X##close", {30, 28})) open_ = false;
            ImGui::PopStyleColor(2);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Separator();
    }

    void drawSidebar() {
        static constexpr const char* tabs[] = {"ГЛАВНАЯ", "ЧАТЫ", "АНТИ-АФК", "О ПРОГРАММЕ"};
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0.05f, 0.05f, 0.08f, 0.90f});
        if (ImGui::BeginChild("##sidebar", {220, -1})) {
            ImGui::Dummy({0, 12});
            for (std::size_t index = 0; index < std::size(tabs); ++index) {
                const bool selected = tab_ == index;
                ImGui::PushStyleColor(ImGuiCol_Header,
                    selected ? ImVec4{accent.x, accent.y, accent.z, 0.55f} : ImVec4{0, 0, 0, 0});
                ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4{accent.x, accent.y, accent.z, selected ? 0.55f : 0.22f});
                ImGui::Indent(14);
                if (ImGui::Selectable(tabs[index], selected, 0, {190, 44})) tab_ = index;
                ImGui::Unindent(14);
                ImGui::Dummy({0, 4});
                ImGui::PopStyleColor(2);
            }
            ImGui::SetCursorPos({18, 540});
            ImGui::TextColored(dim, "Отправлено: %u", sent_);
            ImGui::SetCursorPos({18, 562});
            ImGui::TextColored(dim, "Анти-АФК: %u", afkSent_);
            ImGui::SetCursorPos({18, 596});
            ImGui::TextColored(purple, "Автор:");
            ImGui::SetCursorPos({18, 616});
            ImGui::TextColored(accent, "Adrian14");
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    void drawMain() {
        ImGui::PushStyleColor(ImGuiCol_Button,
            enabled_ ? ImVec4{0.65f, 0.20f, 0.25f, 0.95f} : ImVec4{0.15f, 0.65f, 0.30f, 0.95f});
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
            enabled_ ? ImVec4{0.85f, 0.28f, 0.32f, 1.0f} : ImVec4{0.20f, 0.80f, 0.38f, 1.0f});
        if (ImGui::Button(enabled_ ? "ОСТАНОВИТЬ" : "ЗАПУСТИТЬ", {-1, 60})) {
            enabled_ = !enabled_;
            if (enabled_) lastSent_ = lastAntiAfk_ = 0;
            saveSettings();
        }
        ImGui::PopStyleColor(2);
        ImGui::Dummy({0, 8});
        card("##status", "СОСТОЯНИЕ СИСТЕМЫ", [this] {
            stat("Авто-пиар:", enabled_ ? "Включён" : "Выключен", enabled_ ? green : red);
            stat("Кулдаун:", std::format("{} секунд", cooldown_), accent);
            stat("Анти-АФК:", antiAfk_ ? "Включён" : "Выключен", antiAfk_ ? green : dim);
            stat("Всего отправлено:", std::to_string(sent_), yellow);
        });
        ImGui::Dummy({0, 8});
        card("##quick", "БЫСТРАЯ НАСТРОЙКА", [this] {
            ImGui::TextUnformatted("Кулдаун отправки сообщений:");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderInt("##cd", &cooldown_, 10, 600, "%d секунд")) saveSettings();
        });
    }

    void drawChats() {
        heading("НАСТРОЙКА ЧАТОВ");
        for (auto& channel : channels_) {
            ImGui::PushID(channel.command);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, cardBackground);
            if (ImGui::BeginChild("##row", {-1, 52})) {
                ImGui::SetCursorPos({14, 17});
                if (ImGui::Checkbox("##en", &channel.enabled)) saveSettings();
                ImGui::SameLine();
                ImGui::SetCursorPos({48, 19});
                ImGui::TextUnformatted(channel.label);
                ImGui::SameLine();
                ImGui::SetCursorPos({290, 14});
                ImGui::SetNextItemWidth(-14);
                if (ImGui::InputText("##msg", channel.text.data(), channel.text.size())) saveSettings();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::PopID();
            ImGui::Dummy({0, 6});
        }
    }

    void drawAntiAfk() {
        heading("АНТИ-АФК СИСТЕМА");
        card("##afk", "НАСТРОЙКИ", [this] {
            if (ImGui::Checkbox("Включить анти-АФК", &antiAfk_)) saveSettings();
            ImGui::Dummy({0, 6});
            ImGui::TextUnformatted("Кулдаун отправки:");
            ImGui::SetNextItemWidth(-1);
            if (ImGui::SliderInt("##afkcd", &antiAfkCooldown_, 60, 600, "%d секунд")) saveSettings();
        });
        ImGui::Dummy({0, 8});
        card("##afkinfo", "ИНФОРМАЦИЯ", [this] {
            ImGui::TextUnformatted("Отправляемая команда:");
            ImGui::TextColored(accent, "/me осматривается");
            ImGui::Dummy({0, 4});
            stat("Всего отправлено:", std::to_string(afkSent_), yellow);
        });
    }

    void drawAbout() {
        heading("О ПРОГРАММЕ");
        card("##author", "АВТОР ПРОГРАММЫ", [this] {
            ImGui::SetWindowFontScale(1.3f);
            ImGui::TextColored(purple, "Adrian14");
            ImGui::SetWindowFontScale(1.0f);
            ImGui::Dummy({0, 4});
            ImGui::TextColored(dim, "BlastHack профиль:");
            ImGui::TextColored(accent, "%s", profileUrl);
            ImGui::Dummy({0, 8});
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.35f, 0.20f, 0.55f, 0.95f});
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.55f, 0.30f, 0.85f, 1.00f});
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{0.45f, 0.25f, 0.70f, 1.00f});
            if (ImGui::Button("ОТКРЫТЬ ПРОФИЛЬ НА BLASTHACK", {340, 40})) {
                const auto address = asi::text::widen(profileUrl);
                ShellExecuteW(nullptr, L"open", address.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            ImGui::PopStyleColor(3);
            ImGui::SameLine();
            if (ImGui::Button("КОПИРОВАТЬ", {150, 40})) {
                (void)asi::setClipboardText(profileUrl);
                copiedAt_ = clockSeconds();
            }
            if (copiedAt_ && clockSeconds() - *copiedAt_ < 3) {
                ImGui::Dummy({0, 4});
                ImGui::TextColored(green, "Ссылка скопирована в буфер обмена");
            }
        });
        ImGui::Dummy({0, 8});
        card("##about", "AUTO PIAR  —  MODERN EDITION", [] {
            stat("Версия:", "6.0", accent);
            stat("Платформа:", "Arizona RP", accent);
            stat("Команда меню:", "/piar", yellow);
            ImGui::Dummy({0, 4});
            ImGui::TextColored(dim, "Скрипт для автоматической отправки сообщений");
            ImGui::TextColored(dim, "в чаты Arizona RP.");
        });
        ImGui::Dummy({0, 8});
        card("##warn", "ПРЕДУПРЕЖДЕНИЕ", [] {
            ImGui::TextColored(red, "Использование скриптов может нарушать");
            ImGui::TextColored(red, "правила сервера.");
            ImGui::TextColored(dim, "Используй на свой страх и риск.");
        });
    }

    void drawMenu() {
        if (!open_) return;
        auto& style = ImGui::GetStyle();
        const auto previousStyle = style;
        applyStyle(style);
        const auto screen = asi::getScreenResolution();
        ImGui::SetNextWindowSize({980, 640}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos({screen.width * 0.5f, screen.height * 0.5f}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
        if (ImGui::Begin("##autopiar_main", &open_, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse)) {
            drawHeader();
            drawSidebar();
            ImGui::SameLine();
            if (ImGui::BeginChild("##content", {-1, -1})) {
                ImGui::Dummy({0, 10});
                ImGui::Indent(22);
                switch (tab_) {
                case 0: drawMain(); break;
                case 1: drawChats(); break;
                case 2: drawAntiAfk(); break;
                case 3: drawAbout(); break;
                }
                ImGui::Unindent(22);
            }
            ImGui::EndChild();
        }
        ImGui::End();
        style = previousStyle;
        if (!open_) setOpen(false);
    }

    std::array<Channel, 6> channels_{{
        {"vr", "/vr  —  VIP-чат"}, {"fam", "/fam —  Семейный чат"}, {"al", "/al  —  Альянс"},
        {"j", "/j   —  Общий чат"}, {"s", "/s   —  Крик"}, {"ad", "/ad  —  Объявление"}
    }};
    std::filesystem::path path_;
    std::optional<double> copiedAt_;
    std::size_t tab_ = 0;
    double lastSent_ = 0;
    double lastAntiAfk_ = 0;
    unsigned sent_ = 0;
    unsigned afkSent_ = 0;
    int cooldown_ = 60;
    int antiAfkCooldown_ = 180;
    bool open_ = false;
    bool enabled_ = false;
    bool antiAfk_ = true;
};

AutoPiar app;

}

ASI_PLUGIN_TASK("ArizonaPiar", "6.0") {
    asi::script_author("Adrian14");
    asi::script_description(u8"Периодическая отправка сообщений в чаты Arizona RP");
    co_await app.run();
}
