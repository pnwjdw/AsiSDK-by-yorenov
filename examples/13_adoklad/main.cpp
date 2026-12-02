#include <asi/sdk.hpp>

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <string>
#include <string_view>

namespace {

constexpr int screenshotKey = static_cast<int>(asi::Key::F8);
constexpr asi::Color infoColor = 0xFF00AAFF;
constexpr asi::Color errorColor = 0xFFFF0000;

std::filesystem::path configurationPath() {
    return asi::moduleDirectory() / "doklad_settings.ini";
}

void applyTheme(ImGuiStyle& style) {
    style.WindowPadding = {10, 10};
    style.FramePadding = {8, 6};
    style.ItemSpacing = {8, 8};
    style.ItemInnerSpacing = {4, 4};
    style.ScrollbarSize = 12;
    style.GrabMinSize = 12;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 1;
    style.WindowRounding = 8;
    style.ChildRounding = 8;
    style.FrameRounding = 8;
    style.PopupRounding = 8;
    style.ScrollbarRounding = 8;
    style.GrabRounding = 8;
    style.Colors[ImGuiCol_FrameBg] = {0.48f, 0.16f, 0.16f, 0.54f};
    style.Colors[ImGuiCol_FrameBgHovered] = {0.98f, 0.26f, 0.26f, 0.40f};
    style.Colors[ImGuiCol_FrameBgActive] = {0.98f, 0.26f, 0.26f, 0.67f};
    style.Colors[ImGuiCol_TitleBg] = {0.04f, 0.04f, 0.04f, 1.00f};
    style.Colors[ImGuiCol_TitleBgActive] = {0.48f, 0.16f, 0.16f, 1.00f};
    style.Colors[ImGuiCol_CheckMark] = {0.98f, 0.26f, 0.26f, 1.00f};
    style.Colors[ImGuiCol_Button] = {0.98f, 0.26f, 0.26f, 0.40f};
    style.Colors[ImGuiCol_ButtonHovered] = {0.98f, 0.26f, 0.26f, 1.00f};
    style.Colors[ImGuiCol_ButtonActive] = {0.98f, 0.06f, 0.06f, 1.00f};
    style.Colors[ImGuiCol_Text] = {1.00f, 1.00f, 1.00f, 1.00f};
    style.Colors[ImGuiCol_WindowBg] = {0.06f, 0.06f, 0.06f, 0.94f};
    style.Colors[ImGuiCol_Border] = {0.43f, 0.43f, 0.50f, 0.50f};
}

class Reports {
public:
    asi::Task run() {
        loadSettings();
        asi::gui::onInitialize([] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
        });
        asi::gui::onFrame([this] {
            draw();
            ImGui::GetIO().MouseDrawCursor = menuOpen_ && asi::isGameWindowForeground();
        });
        asi::onExitScript([this](bool) {
            if (screenshotPressed_) (void)asi::setVirtualKeyDown(screenshotKey, false);
        });

        co_await asi::sampReady();
        registerCommand("doklad", [this] { toggleReports(); });
        registerCommand("dokladoff", [this] {
            active_ = false;
            (void)asi::sampAddChatMessage("Автоматические доклады отключены.", infoColor);
        });
        registerCommand("dmenu", [this] { setMenuOpen(!menuOpen_); });

        while (true) {
            co_await asi::wait(0);
            if (active_ && !sending_ && std::time(nullptr) - lastReport_ >= interval_) sendReport();
        }
    }

private:
    void registerCommand(std::string_view command, std::function<void()> callback) {
        const auto result = asi::sampRegisterChatCommand(command, [callback = std::move(callback)](std::string_view) {
            callback();
        });
        if (!result) asi::log::warn(result.error().message);
    }

    void loadSettings() {
        const auto loaded = asi::inicfg::load(asi::json::Object{{"doklad", asi::json::Object{
            {"post", ""}, {"name", ""}, {"condition", "Стабильное"},
            {"reportInterval", 600}, {"autoTime", true}, {"autoF8", true}
        }}}, configurationPath());
        if (!loaded) return;
        const auto* fields = loaded->find("doklad");
        if (!fields) return;

        const auto readField = [&](std::string_view key, std::array<char, 256>& buffer) {
            if (const auto* value = fields->find(key)) {
                const auto text = value->asString();
                buffer.fill(0);
                std::copy_n(text.begin(), std::min(text.size(), buffer.size() - 1), buffer.begin());
            }
        };
        readField("post", post_);
        readField("name", name_);
        readField("condition", condition_);
        if (const auto* value = fields->find("reportInterval")) interval_ = static_cast<int>(value->asInteger(600));
        if (const auto* value = fields->find("autoTime")) autoTime_ = value->asBool(true);
        if (const auto* value = fields->find("autoF8")) autoF8_ = value->asBool(true);
    }

    void saveSettings() const {
        const auto result = asi::inicfg::save(asi::json::Object{{"doklad", asi::json::Object{
            {"post", post_.data()}, {"name", name_.data()}, {"condition", condition_.data()},
            {"reportInterval", interval_}, {"autoTime", autoTime_}, {"autoF8", autoF8_}
        }}}, configurationPath(), asi::inicfg::Encoding::gameCodePage);
        if (!result) asi::log::warn(result.error().message);
    }

    bool fieldsComplete() const {
        return name_.front() && post_.front() && condition_.front();
    }

    void notifyMissingFields() {
        active_ = false;
        (void)asi::sampAddChatMessage("Заполните все поля в меню докладов!", errorColor);
    }

    std::string nextReport() const {
        const auto remaining = std::max<std::time_t>(0, interval_ - (std::time(nullptr) - lastReport_));
        return std::format("Следующий доклад через: {} мин. {} сек.", remaining / 60, remaining % 60);
    }

    void toggleReports() {
        if (!fieldsComplete()) {
            notifyMissingFields();
        } else if (active_) {
            (void)asi::sampAddChatMessage(nextReport(), infoColor);
        } else {
            active_ = true;
            sendReport();
        }
    }

    void sendReport() {
        if (sending_ || !active_) return;
        if (!fieldsComplete()) {
            notifyMissingFields();
            return;
        }

        sending_ = true;
        (void)asi::sampSendChat(std::format("/r Докладывает: {}. Пост: {} | Состояние: {}",
            name_.data(), post_.data(), condition_.data()));
        asi::lua_thread::create([this]() -> asi::Task {
            co_await asi::wait(1000);
            if (!active_) {
                sending_ = false;
                co_return;
            }
            if (autoTime_) {
                (void)asi::sampSendChat("/time");
                co_await asi::wait(1000);
            }
            if (autoF8_) {
                screenshotPressed_ = true;
                (void)asi::setVirtualKeyDown(screenshotKey, true);
                co_await asi::wait(100);
                (void)asi::setVirtualKeyDown(screenshotKey, false);
                screenshotPressed_ = false;
            }
            sending_ = false;
            lastReport_ = std::time(nullptr);
        });
    }

    void setMenuOpen(bool open) {
        menuOpen_ = open;
        (void)asi::gui::setInputCapture(open);
    }

    void draw() {
        if (!menuOpen_) return;
        auto& style = ImGui::GetStyle();
        const auto previousStyle = style;
        applyTheme(style);

        const auto size = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowSize({400, 500}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowPos({size.x * 0.5f, size.y * 0.5f}, ImGuiCond_Appearing, {0.5f, 0.5f});
        if (ImGui::Begin("A-Doklad 1.0", &menuOpen_, ImGuiWindowFlags_NoSavedSettings)) drawContents();
        ImGui::End();
        style = previousStyle;
        if (!menuOpen_) setMenuOpen(false);
    }

    void drawContents() {
        ImGui::TextUnformatted("Основные настройки:");
        bool changed = ImGui::InputText("Ваше имя", name_.data(), name_.size());
        changed |= ImGui::InputText("Название поста", post_.data(), post_.size());
        changed |= ImGui::InputText("Состояние поста", condition_.data(), condition_.size());

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Автоматизация:");
        changed |= ImGui::Checkbox("Авто /time после доклада", &autoTime_);
        changed |= ImGui::Checkbox("Авто F8 после доклада", &autoF8_);

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("Интервал между докладами (секунды):");
        if (ImGui::InputInt("##interval", &interval_)) {
            interval_ = std::max(60, interval_);
            changed = true;
        }
        if (changed) saveSettings();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (active_) ImGui::TextUnformatted(nextReport().c_str());
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextUnformatted("/doklad - активация скрипта");
        ImGui::TextUnformatted("/dokladoff - деактивация скрипта");
        ImGui::Spacing();
        if (ImGui::Button("Закрыть", {100, 30})) menuOpen_ = false;
    }

    std::array<char, 256> name_{};
    std::array<char, 256> post_{};
    std::array<char, 256> condition_{"Стабильное"};
    std::time_t lastReport_ = 0;
    int interval_ = 600;
    bool autoTime_ = true;
    bool autoF8_ = true;
    bool active_ = false;
    bool sending_ = false;
    bool screenshotPressed_ = false;
    bool menuOpen_ = false;
};

Reports reports;

}

ASI_PLUGIN_TASK("ADoklad", "1.0") {
    asi::script_description(u8"Периодические доклады в рацию в SA-MP");
    co_await reports.run();
}
