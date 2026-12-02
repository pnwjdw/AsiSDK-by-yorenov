#include "mrender.hpp"

#include <chrono>
#include <format>

namespace mrender {
namespace {

using Clock = std::chrono::steady_clock;
constexpr asi::Color chatColor = 0xFF0000;
constexpr std::array colorNames{"Красный", "Оранжевый", "Желтый", "Белый(Standart)", "Аква"};
constexpr std::array widthNames{"1.0", "2.0", "3.0(Standart)", "4.0", "5.0"};
constexpr std::array pageNames{
    "\uF5DA Рендер", "\uF5BD Рендер граффити", "\uF05A Информация",
    "\uF4FE Кастомизация", "\uF0AD Авто-обновление"
};
constexpr std::array pageTitles{"Основное", "Рендер граффити", "Информация", "Кастомизация", "Авто-обновление"};

enum class Page { render, graffiti, info, settings, update };

void message(std::string_view text) {
    (void)asi::sampAddChatMessage(std::format("[MRender] {{D5DEDD}}{}", text), chatColor);
}

class MRender {
public:
    asi::Task run() {
        path_ = asi::moduleDirectory() / "MRender.ini";
        config_.load(path_);
        if (!asi::doesFileExist(path_)) save();
        co_await asi::sampReady();
        if (!asi::isSampfuncsLoaded()) co_return;

        registerMenuCommand();
        const auto reset = asi::sampRegisterChatCommand("removeconfig", [this](std::string_view) {
            resetRequested_ = true;
        });
        if (!reset) asi::log::warn(reset.error().message);
        overlay_.installTextLabelHooks();
        asi::gui::onInitialize(initializeMenuStyle);
        asi::gui::onFrame([this] {
            drawMenu();
            ImGui::GetIO().MouseDrawCursor = open_ && asi::isGameWindowForeground();
        });
        asi::onD3DPresent([this] { overlay_.draw(); });
        asi::onGameTick([this] { tick(); });
        asi::onExitScript([this](bool) {
            if (open_) setOpen(false);
        });
        announce();
    }

private:
    void announce() const {
        message("Скрипт загружен, версия: 1.9.6");
        message(std::format("Команда: /{}", config_.command.data()));
        message("Команда для удаления/cброса конфига: /removeconfig");
    }

    void registerMenuCommand() {
        menuCommand_.cancel();
        auto registered = asi::sampRegisterChatCommand(config_.command.data(), [this](std::string_view) { setOpen(!open_); });
        if (registered) menuCommand_ = *registered;
        else asi::log::warn(registered.error().message);
    }

    void setOpen(bool value) {
        open_ = value;
        (void)asi::gui::setInputCapture(value);
    }

    void save(bool saveExpandedRows = false) {
        const auto saved = config_.save(path_, saveExpandedRows);
        if (!saved) asi::log::warn(saved.error().message);
    }

    void tick() {
        if (unloadRequested_) {
            unloadRequested_ = false;
            setOpen(false);
            (void)asi::thisPlugin().unload();
            return;
        }
        if (resetRequested_) {
            resetRequested_ = false;
            config_ = Config{};
            page_ = Page::render;
            keyNotice_ = {};
            setOpen(false);
            registerMenuCommand();
            save();
            announce();
            message("Конфиг скрипта сброшен!");
        }
        if (asi::isKeyJustPressed(keys[config_.key])) setOpen(!open_);
        overlay_.refresh(config_);
    }

    void hint(const char* description) const {
        if (!config_.hideHints) drawSettingsHint(description);
    }

    void drawCustomObject(std::size_t index) {
        ImGui::PushID(static_cast<int>(index));
        ImGui::Checkbox(std::format("Свой объект №{}", index + 1).c_str(), &config_.customEnabled[index]);
        hint("Данный чекбокс позволяет добавить свой кастомный триггер на надпись\nПримечание: Учитывайте регистр надписи");
        if (index == 1 && !config_.extraObjects) {
            ImGui::SameLine();
            if (ImGui::Button("\uF067", {20, 18})) config_.extraObjects = 1;
        }
        if (index == 4 && config_.extraObjects) {
            ImGui::SameLine();
            if (ImGui::Button("Скрыть до №2")) config_.extraObjects = 0;
        }
        ImGui::Text("Название для obj №%d", static_cast<int>(index + 1));
        ImGui::SameLine();
        auto& text = config_.customText[index];
        ImGui::InputText("##object", text.data(), text.size());
        if (index == 0) hint("Напишите сюда текст, на который хотите сделать триггер\nПримечание: Если надпись ALT- то так и пишите ALT");
        ImGui::PopID();
    }

    void drawRender() {
        for (std::size_t index = 0; index < resourceToggles.size(); ++index) {
            const auto& item = resourceToggles[index];
            ImGui::Checkbox(item.title, &config_.resources[index]);
            hint(item.hint);
        }
        ImGui::TextUnformatted("Все функции с пометкой * действуют на производительность(Потеря FPS)\nРешение в разработке.");
        ImGui::Separator();
        centered("Свои объекты(триггеры)");
        for (std::size_t index = 0; index < config_.customEnabled.size() && (index < 2 || config_.extraObjects); ++index) {
            drawCustomObject(index);
        }
        save(true);
    }

    void drawGraffiti() {
        for (std::size_t index = 0; index < gangs.size(); ++index) {
            if (ImGui::Checkbox(gangs[index].label, &config_.graffiti[index])) {
                config_.repaint = false;
            }
        }
        save(true);
    }

    void drawInfo() const {
        link(L"https://www.blast.hk/members/449591/", "Профиль автора на BlastHack");
        link(L"https://t.me/rendersamp", "Telegram-канал скрипта");
        link(L"https://t.me/tomatoBH", "Telegram автора скрипта");
        ImGui::Text("Запустить скрипт: /%s", config_.command.data());
        ImGui::TextUnformatted("--[] Если скрипт начал неправильно работать - сбросите конфиг");
        ImGui::TextUnformatted("--[] Для сброса конфига - используйте команду: /removeconfig");
        ImGui::TextUnformatted("--[] или кнопку в разделе Кастомизация");
        ImGui::Separator();
        ImGui::TextUnformatted("ВНИМАНИЕ!!!");
        ImGui::TextUnformatted("-- При нестабильности работы скрипта обратитесь к автору");
    }

    bool drawSettings() {
        bool changed = ImGui::Combo("Цвет текстов рендера", &config_.color, colorNames.data(), static_cast<int>(colorNames.size()));
        changed |= ImGui::Combo("Ширина линии трейсера", &config_.width, widthNames.data(), static_cast<int>(widthNames.size()));
        ImGui::SetNextItemWidth(150);
        changed |= ImGui::InputText("##Название скрипта", config_.command.data(), config_.command.size());
        ImGui::SameLine();
        ImGui::TextUnformatted("Команда активации скрипта");
        ImGui::TextUnformatted("Указывайте команду активации без / (!!!)");
        ImGui::TextUnformatted("После ввода новой команды - перезагрузите скрипты");
        ImGui::TextUnformatted("или перезайдите в игру");
        ImGui::Separator();
        if (ImGui::Button("Выгрузить скрипт", {115, 36})) unloadRequested_ = true;
        hint("Данная кнопка выгружает скрипт из игры, вы не сможете им пользоваться.\nПримечание: Чтобы скрипт вернулся, перезагрузите скрипты или перезайдите в игру.");
        ImGui::SameLine();
        if (ImGui::Button("Сбросить конфиг", {115, 36})) resetRequested_ = true;
        hint("Данная кнопка очищает все ваши настройки(ini file)\nПримечание: При нажатии на данную кнопку вы потеряете все свои настройки!");
        ImGui::Separator();
        changed |= ImGui::Checkbox("Скрыть подсказки", &config_.hideHints);
        changed |= ImGui::Checkbox("Скрыть отображение дистанции", &config_.hideDistance);
        ImGui::SetNextItemWidth(120);
        if (ImGui::Combo("Активация скрипта(клавиша)", &config_.key, keyNames.data(), static_cast<int>(keyNames.size()))) {
            keyNotice_ = Clock::now() + std::chrono::seconds(6);
            changed = true;
        }
        if (Clock::now() < keyNotice_) {
            ImGui::Text("Настройки применены.Для активации скрипта вы выбрали клавишу %s", keyNames[config_.key]);
            ImGui::SameLine();
            drawSpinner();
        }
        centered("SOON...NEW FUNCTIONS...");
        return changed;
    }

    static void drawUpdate() {
        centered("Изменения версии: (v1.9.6)");
        ImGui::TextUnformatted("- Исправлен рендер на граффити");
        ImGui::TextUnformatted("- Удален лишний спам текста при включении рендера своих объектов");
        ImGui::TextUnformatted("- Немного переделаны/удалены текста в окнах");
        ImGui::TextUnformatted("- Теперь файл сохранения INI находится в отдельной папке скрипта");
        ImGui::TextUnformatted("- В ближайших обновлениях планируется переход интерфейса на MIMGUI");
        ImGui::TextUnformatted("- Подробнее в телеграм канале...");
    }

    void drawMenu() {
        if (!open_) return;
        const auto screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({screen.x / 2, screen.y / 2}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({650, 470}, ImGuiCond_FirstUseEver);
        bool open = open_;
        if (ImGui::Begin("(MIMGUI soon...) MRender v1.9.6", &open, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize)) {
            if (ImGui::BeginChild("##menu", {150, 440}, ImGuiChildFlags_Borders)) {
                centered("Меню");
                for (std::size_t index = 0; index < pageNames.size(); ++index) {
                    if (index != 0) ImGui::Separator();
                    if (ImGui::Button(pageNames[index], {135, index == 4 ? 55.0f : 78.0f})) page_ = static_cast<Page>(index);
                }
            }
            ImGui::EndChild();
            ImGui::SameLine();
            ImGui::PushID(static_cast<int>(page_));
            if (ImGui::BeginChild("##page", {480, 440}, ImGuiChildFlags_Borders)) {
                centered(pageTitles[static_cast<std::size_t>(page_)]);
                ImGui::Separator();
                switch (page_) {
                case Page::render: drawRender(); break;
                case Page::graffiti: drawGraffiti(); break;
                case Page::info: drawInfo(); break;
                case Page::settings: if (drawSettings()) save(); break;
                case Page::update: drawUpdate(); break;
                }
            }
            ImGui::EndChild();
            ImGui::PopID();
        }
        ImGui::End();
        if (!open) setOpen(false);
    }

    Config config_;
    Overlay overlay_;
    std::filesystem::path path_;
    asi::Subscription menuCommand_;
    Clock::time_point keyNotice_{};
    Page page_ = Page::render;
    bool open_ = false;
    bool resetRequested_ = false;
    bool unloadRequested_ = false;
};

MRender plugin;

}
}

ASI_PLUGIN("MRender", "1.9.6") {
    asi::script_description("Рендер игровых объектов и 3D-надписей для Arizona RP");
    asi::script_url("https://www.blast.hk/threads/131296/");
    asi::lua_thread::create([] { return mrender::plugin.run(); });
}
