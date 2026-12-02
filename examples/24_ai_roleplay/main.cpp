#include "request.hpp"

#include <asi/sdk.hpp>

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <filesystem>
#include <format>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>

namespace airp {
namespace {

constexpr const char* providerNames[] = {"Google AI Studio", "GroqCloud", "OpenRouter"};
constexpr const char* providerKeys[] = {"google", "groq", "openrouter"};
constexpr const char* googleModels[] = {"gemini-3.5-flash-lite", "gemini-3.5-flash", "gemini-2.5-flash", "gemini-3.1-flash-lite"};
constexpr const char* groqModels[] = {"qwen/qwen3.8-27b"};
constexpr const char* routerModels[] = {
    "openrouter/free", "qwen/qwen3.8-27b:free", "google/gemma-4-26b-a4b-it:free", "nex-agi/nex-n2.5-mini:free"
};
constexpr auto portraitName = "image-removebg-preview.png";
constexpr ImVec4 authorColor{0.35f, 0.90f, 0.52f, 1.0f};
constexpr std::string_view defaultPrompt = R"rp(Ты - генератор RP-отыгровок для Arizona RP.
Главное правило: никогда не отвечай пользователю как собеседник и не веди обычный разговор. Всегда генерируй только действие, реплику или реакцию моего персонажа.
Пиши только готовые строки для отправки в SA-MP чат, без пояснений, заголовков, Markdown и комментариев.
Используй только команды: /me, /do, /try, /todo, /s, /c, /n.
Сохраняй точный смысл пользовательского запроса, профиль персонажа и указанный адресат.
Если в запросе есть слова «сказал», «сказала», «ответил», «поприветствовал» или указана фраза в кавычках, это речь моего персонажа. Оформи её внутри /me с кавычками. Например, запрос «сказал привет человеку напротив» должен дать: /me сказал: «Привет.» человеку напротив.
Если пользователь пишет просто «привет», не отвечай ему в обычном чате. Сгенерируй RP-действие персонажа: /me произнёс: «Привет.» человеку напротив.
Правило оформления команд: команда /me всегда пишется именно строчными буквами как /me. После /me не ставь знаки препинания: пиши действие продолжением, например /me поправил воротник.
Команда /do всегда пишется именно строчными буквами как /do, но текст после неё начинай с заглавной буквы и обязательно заканчивай знаком препинания, например /do На столе лежит паспорт.
Не заменяй /me на /ME и не заменяй /do на /DO. Не ставь точку, запятую, двоеточие или другой знак сразу после команды /me.
Не придумывай действия и ответы других игроков. Не описывай их мысли, слова или действия как свершившийся факт.
Все строки пиши на русском языке и от лица моего персонажа.)rp";

std::filesystem::path configurationPath() {
    return asi::moduleDirectory() / "settings.ini";
}

template <std::size_t Size>
void setText(std::array<char, Size>& field, std::string_view text) {
    field.fill(0);
    auto length = std::min(field.size() - 1, text.size());
    if (length < text.size()) {
        while (length > 0 && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) --length;
    }
    std::copy_n(text.begin(), length, field.begin());
}

std::string escapedPrompt(std::string_view value) {
    std::string result;
    for (const char ch : value) {
        if (ch == '\r' || ch == '\n') result += "\\n";
        else result += ch;
    }
    return result;
}

std::string decodedPrompt(std::string_view value) {
    std::string result;
    while (!value.empty()) {
        if (value.starts_with("\\n")) {
            result += '\n';
            value.remove_prefix(2);
        } else {
            result += value.front();
            value.remove_prefix(1);
        }
    }
    return result;
}

struct ProviderFields {
    std::array<char, 512> key{};
    std::array<char, 256> model{};
    int modelIndex = 0;
};

struct PendingReply {
    std::optional<std::string> text;
    std::atomic<bool> ready = false;
};

std::string encodeChat(std::string_view text) {
    const auto wide = asi::text::widen(text);
    if (wide.empty()) return std::string(text);

    std::string encoded;
    encoded.reserve(wide.size());
    for (std::size_t offset = 0; offset < wide.size();) {
        const bool pair = wide[offset] >= 0xD800 && wide[offset] <= 0xDBFF && offset + 1 < wide.size()
            && wide[offset + 1] >= 0xDC00 && wide[offset + 1] <= 0xDFFF;
        const int length = pair ? 2 : 1;
        char character{};
        BOOL substituted = FALSE;
        if (WideCharToMultiByte(1251, WC_NO_BEST_FIT_CHARS, wide.data() + offset, length,
                &character, 1, nullptr, &substituted) && !substituted) {
            encoded.push_back(character);
        }
        offset += length;
    }
    return encoded;
}

class RolePlay {
public:
    asi::Task run() {
        asi::gui::onInitialize([] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
        });
        asi::gui::onFrame([this] {
            draw();
            ImGui::GetIO().MouseDrawCursor = open_ && asi::isGameWindowForeground();
        });
        co_await asi::sampReady();
        loadSettings();
        const auto command = asi::sampRegisterChatCommand("airp", [this](std::string_view) {
            setOpen(!open_);
        });
        if (!command) asi::log::warn(command.error().message);
    }

private:
    void loadSettings() {
        setText(fields_[0].model, googleModels[0]);
        setText(fields_[1].model, groqModels[0]);
        setText(fields_[2].model, routerModels[0]);
        setText(system_, defaultPrompt);

        std::ifstream in(configurationPath(), std::ios::binary);
        for (std::string line; std::getline(in, line);) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const auto delimiter = line.find('=');
            if (delimiter == std::string::npos) continue;

            const auto key = std::string_view(line).substr(0, delimiter);
            const auto value = std::string_view(line).substr(delimiter + 1);
            if (key == "provider") {
                const auto found = std::ranges::find(providerKeys, value);
                if (found != std::end(providerKeys)) provider_ = static_cast<int>(found - std::begin(providerKeys));
            } else if (key == "api_key") setText(fields_[0].key, value);
            else if (key == "groq_api_key") setText(fields_[1].key, value);
            else if (key == "openrouter_api_key") setText(fields_[2].key, value);
            else if (key == "model" && !value.empty()) setText(fields_[0].model, value);
            else if (key == "groq_model" && !value.empty() && value != "llama-3.1-8b-instant") setText(fields_[1].model, value);
            else if (key == "openrouter_model" && !value.empty() && value != "openai/gpt-oss-20b:free") setText(fields_[2].model, value);
            else if (key == "bio") setText(bio_, value);
            else if (key == "system_prompt" && value.find('?') == std::string_view::npos
                && value.find("РўС") == std::string_view::npos && value.find("You generate") == std::string_view::npos
                && value.find("Правило оформления команд") != std::string_view::npos) {
                setText(system_, decodedPrompt(value));
            }
        }
        findModelIndex(fields_[0], googleModels);
        findModelIndex(fields_[1], groqModels);
        findModelIndex(fields_[2], routerModels);
    }

    template <std::size_t Size>
    static void findModelIndex(ProviderFields& field, const char* const (&models)[Size]) {
        const auto found = std::ranges::find(models, std::string_view(field.model.data()));
        if (found != std::end(models)) field.modelIndex = static_cast<int>(found - std::begin(models));
    }

    void saveSettings() {
        std::ofstream out(configurationPath(), std::ios::binary | std::ios::trunc);
        if (!out) return;
        std::string bio(bio_.data());
        std::ranges::replace(bio, '\r', ' ');
        std::ranges::replace(bio, '\n', ' ');
        out << "provider=" << providerKeys[provider_]
            << "\napi_key=" << fields_[0].key.data()
            << "\ngroq_api_key=" << fields_[1].key.data()
            << "\nopenrouter_api_key=" << fields_[2].key.data()
            << "\nmodel=" << fields_[0].model.data()
            << "\ngroq_model=" << fields_[1].model.data()
            << "\nopenrouter_model=" << fields_[2].model.data()
            << "\nbio=" << bio
            << "\nsystem_prompt=" << escapedPrompt(system_.data()) << '\n';
    }

    void setOpen(bool open) {
        open_ = open;
        (void)asi::gui::setInputCapture(open);
    }

    void submit() {
        std::string input(trimmed(prompt_.data()));
        if (input.empty()) {
            status_ = "Введите действие персонажа.";
            return;
        }
        if (busy_) return;

        const auto biography = trimmed(bio_.data());
        if (!biography.empty()) input = std::format("Профиль персонажа:\n{}\n\nСитуация для отыгровки:\n{}", biography, input);
        const auto system = trimmed(system_.data());
        const auto& provider = fields_[provider_];
        const auto token = trimmed(provider.key.data());
        const auto model = trimmed(provider.model.data());
        if (token.empty()) {
            constexpr const char* missing[] = {"Ключ Google пуст.", "Ключ Groq пуст.", "Ключ OpenRouter пуст."};
            status_ = missing[provider_];
            return;
        }
        if (model.empty()) {
            status_ = "Не указана модель.";
            return;
        }

        saveSettings();
        busy_ = true;
        status_ = "Отправка запроса...";
        asi::lua_thread::create([this](Provider provider, std::string key, std::string model,
            std::string systemPrompt, std::string userPrompt) -> asi::Task {
            auto reply = std::make_shared<PendingReply>();
            try {
                asi::background::post([reply, provider, key = std::move(key), model = std::move(model),
                        systemPrompt = std::move(systemPrompt), userPrompt = std::move(userPrompt)] {
                    try {
                        reply->text = generate(provider, key, model, userPrompt, systemPrompt);
                    } catch (...) {
                        reply->text.reset();
                    }
                    reply->ready.store(true, std::memory_order_release);
                });
            } catch (const std::exception&) {
                busy_ = false;
                status_ = "Не удалось запустить фоновый запрос.";
                co_return;
            }

            status_ = "Ожидание ответа API...";
            for (int attempt = 0; attempt < 600 && !reply->ready.load(std::memory_order_acquire); ++attempt) {
                co_await asi::wait(50);
            }
            busy_ = false;
            if (!reply->ready.load(std::memory_order_acquire) || !reply->text) {
                status_.clear();
                co_return;
            }
            setText(result_, *reply->text);
            status_ = "Готово. Результат создан.";
        }, static_cast<Provider>(provider_), std::string(token), std::string(model),
            std::string(system.empty() ? defaultPrompt : system), std::move(input));
    }

    void sendResult() {
        const auto text = trimmed(result_.data());
        if (text.empty()) {
            status_ = "Сначала создайте отыгровку.";
            return;
        }
        asi::lua_thread::create([this](std::string messages) -> asi::Task {
            auto lines = std::string_view(messages);
            while (!lines.empty()) {
                const auto delimiter = lines.find_first_of("\r\n");
                const auto line = trimmed(lines.substr(0, delimiter));
                if (!line.empty()) {
                    (void)asi::sampSendChat(asi::gameBytes(encodeChat(line)));
                    co_await asi::wait(delay_);
                }
                if (delimiter == std::string_view::npos) break;
                lines.remove_prefix(delimiter + 1);
            }
            status_ = "Отыгровка отправлена в чат.";
        }, std::string(text));
    }

    void drawPortrait(float height, float alpha) {
        if (!portraitChecked_) {
            portraitChecked_ = true;
            const auto path = asi::moduleDirectory() / portraitName;
            if (asi::doesFileExist(path)) {
                if (const auto texture = asi::renderLoadTextureFromFile(path)) portrait_ = *texture;
            }
        }
        if (portrait_) {
            ImGui::ImageWithBg(reinterpret_cast<ImTextureID>(portrait_.native()), {ImGui::GetContentRegionAvail().x, height},
                {0, 0}, {1, 1}, {0, 0, 0, 0}, {1, 1, 1, alpha});
        }
    }

    template <std::size_t Size>
    void drawProviderFields(ProviderFields& field, const char* keyLabel, const char* keyHelp, const char* modelLabel,
        const char* modelsLabel, const char* const (&models)[Size]) {
        ImGui::TextUnformatted(keyLabel);
        if (ImGui::InputText("##api_key", field.key.data(), field.key.size(), ImGuiInputTextFlags_Password)) saveSettings();
        ImGui::TextWrapped("%s", keyHelp);
        ImGui::TextUnformatted(modelLabel);
        if (ImGui::InputText("##model", field.model.data(), field.model.size())) saveSettings();
        if (ImGui::Combo(modelsLabel, &field.modelIndex, models, static_cast<int>(Size))) {
            setText(field.model, models[field.modelIndex]);
            saveSettings();
        }
    }

    void drawProvider() {
        ImGui::TextUnformatted("Выберите AI-провайдера");
        if (ImGui::Combo("Провайдер", &provider_, providerNames, static_cast<int>(std::size(providerNames)))) saveSettings();
        ImGui::Separator();
        ImGui::PushID(provider_);
        switch (static_cast<Provider>(provider_)) {
        case Provider::google:
            drawProviderFields(fields_[0], "API-ключ Google AI Studio", "Ключ можно создать на aistudio.google.com.",
                "Модель Google", "Доступные модели Google", googleModels);
            break;
        case Provider::groq:
            drawProviderFields(fields_[1], "API-ключ GroqCloud", "Ключ можно создать на console.groq.com/keys.",
                "Модель Groq", "Доступные модели Groq", groqModels);
            break;
        case Provider::openRouter:
            drawProviderFields(fields_[2], "Ключ OpenRouter", "Ключ создаётся на openrouter.ai/keys. Выбирайте только модели с пометкой :free.",
                "Бесплатная модель OpenRouter", "Доступные бесплатные модели", routerModels);
            break;
        }
        ImGui::PopID();
    }

    void drawWorkspace() {
        drawPortrait(105, 0.18f);
        ImGui::TextUnformatted("Системный промпт");
        if (ImGui::InputTextMultiline("##system_prompt", system_.data(), system_.size(), {-1, 95})) saveSettings();
        if (ImGui::Button("Восстановить строгий промпт")) {
            setText(system_, defaultPrompt);
            saveSettings();
        }
        ImGui::Separator();
        ImGui::TextUnformatted("Профиль персонажа");
        if (ImGui::InputTextMultiline("##bio", bio_.data(), bio_.size(), {-1, 75})) saveSettings();
        ImGui::TextUnformatted("Что делает персонаж?");
        ImGui::InputTextMultiline("##prompt", prompt_.data(), prompt_.size(), {-1, 65});
        if (ImGui::Button("Сгенерировать отыгровку", {-1, 38})) submit();
        ImGui::Separator();
        ImGui::TextUnformatted("Результат");
        ImGui::InputTextMultiline("##result", result_.data(), result_.size(), {-1, 125});
        ImGui::SliderInt("Задержка между строками, мс", &delay_, 300, 3000);
        if (ImGui::Button("Отправить в чат", {-1, 38})) sendResult();
        ImGui::TextWrapped("Статус: %s", status_.c_str());
    }

    void drawAuthor() {
        drawPortrait(210, 0.22f);
        ImGui::TextColored(authorColor, "WIMEWELIX");
        ImGui::Separator();
        ImGui::TextWrapped("Автор скрипта AI RolePlay для Arizona RP.");
        ImGui::TextWrapped("Профиль автора на BlastHack:");
        ImGui::TextWrapped("https://www.blast.hk/members/565645/");
        ImGui::Separator();
        ImGui::TextWrapped("Используйте /airp, чтобы открыть это окно.");
    }

    void draw() {
        if (!open_) return;
        ImGui::SetNextWindowSize({760, 760}, ImGuiCond_FirstUseEver);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4{0.025f, 0.07f, 0.045f, 0.96f});
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4{0.08f, 0.30f, 0.18f, 0.90f});
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4{0.12f, 0.45f, 0.25f, 0.95f});
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.06f, 0.28f, 0.16f, 0.95f});
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{0.10f, 0.45f, 0.23f, 0.98f});
        if (ImGui::Begin("AI RolePlay Arizona", &open_)) {
            ImGui::TextUnformatted("AI RolePlay Arizona");
            ImGui::SameLine();
            ImGui::TextColored(authorColor, "WIMEWELIX");
            ImGui::Separator();
            if (ImGui::BeginTabBar("##airp_tabs")) {
                if (ImGui::BeginTabItem("Провайдер")) {
                    drawProvider();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Рабочая область")) {
                    drawWorkspace();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Об авторе")) {
                    drawAuthor();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
        }
        ImGui::End();
        ImGui::PopStyleColor(5);
        if (!open_) setOpen(false);
    }

    int provider_ = 0;
    std::array<ProviderFields, 3> fields_;
    std::array<char, 4096> system_{};
    std::array<char, 2048> prompt_{};
    std::array<char, 8192> bio_{};
    std::array<char, 4096> result_{};
    std::string status_ = "Готово";
    asi::DxTexture portrait_;
    int delay_ = 1100;
    bool open_ = false;
    bool busy_ = false;
    bool portraitChecked_ = false;
};

RolePlay app;

}
}

ASI_PLUGIN_TASK("AIRolePlay", "1.3") {
    asi::script_author("WIMEWELIX");
    asi::script_description(u8"Подготовка текстов для ролевой игры на Arizona RP");
    co_await airp::app.run();
}
