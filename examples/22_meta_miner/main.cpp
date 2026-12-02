#include "miner.hpp"
#include "services.hpp"

#include <Windows.h>
#include <shellapi.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <format>
#include <ranges>
#include <string>
#include <string_view>

namespace metaminer {
namespace {

using asi::json::Object;
using asi::json::Value;
using SteadyClock = std::chrono::steady_clock;

constexpr ImVec4 accent{0.20f, 0.90f, 0.76f, 1.0f};
constexpr ImVec4 muted{0.45f, 0.50f, 0.58f, 1.0f};

enum class Rpc {
    setPlayerPosition = 12,
    destroyObject = 47,
    dialog = 61,
    gameText = 73,
    material = 84,
    serverMessage = 93
};

constexpr const char* tabs[] = {
    "Main", "Ore / Scanner", "Navigation", "Safety", "Statistics", "Telegram", "AI", "Diagnostics"
};

Value defaultSettings() {
    return Object{
        {"token", ""}, {"userId", ""},
        {"aiEnabled", false}, {"aiProvider", "proxy"}, {"aiModel", "nvidia/nemotron-3.5-lightning:free"},
        {"aiBaseUrl", "https://api.openai.com/v1/chat/completions"}, {"aiApiKey", ""},
        {"aiProxyModel", "nvidia/nemotron-3.5-lightning:free"}, {"aiProxyUrl", "https://openrouter.ai/api/v1"},
        {"aiAutoB", false}, {"aiRespondAdmin", false}, {"aiRespondPM", false}, {"aiRespondDialog", false},
        {"aiDelayMin", 900}, {"aiDelayMax", 2200}, {"protFake3D", true}, {"protVehCheck", true}, {"playerAvoid", true},
        {"logEnabled", true}, {"fakeModels", ""}, {"routeFallback", true},
        {"autoBEnabled", false}, {"autoBReplies", ""}, {"resumeMode", false},
        {"sprint", false}, {"autojump", false}, {"antiStuck", true}, {"collision", false},
        {"stopDialog", false}, {"stopPos", false}, {"stopAdmin", false},
        {"mineStone", true}, {"mineMetal", true}, {"mineSilver", true}, {"mineBronze", true}, {"mineGold", true},
        {"esp", true}, {"renderRadius", 100}, {"scanRadius", 180}, {"maxCandidates", 10},
        {"layerTolerance", 2.75}, {"target", 1000}
    };
}

std::filesystem::path configurationPath() {
    return asi::moduleDirectory() / "metaminer.ini";
}

void chat(std::string_view text) {
    (void)asi::sampAddChatMessage(std::format("{{20f0c0}}[MetaMiner]{{ffffff}} {}", text), 0xFFFFFFFF);
}

template <typename Callback>
void gameThread(Callback&& callback) {
    if (asi::isGameThread()) {
        callback();
    } else {
        asi::post_to_game_thread(std::forward<Callback>(callback));
    }
}

asi::Result<std::string> readSmallString(asi::net::BitStreamView& packet) {
    const auto length = packet.readUInt8();
    if (!length) return length.error();
    return packet.readText(*length);
}

bool isAdminMessage(std::string_view lower) {
    std::string plain;
    for (std::size_t offset = 0; offset < lower.size();) {
        const auto token = lower.substr(offset, 8);
        if (token.size() == 8 && token.front() == '{' && token.back() == '}'
            && std::ranges::all_of(token.substr(1, 6), [](unsigned char ch) { return std::isxdigit(ch) != 0; })) {
            offset += token.size();
        } else {
            plain.push_back(lower[offset++]);
        }
    }
    return plain.find("admin") != std::string::npos || plain.find("админ") != std::string::npos;
}

void section(const char* title, const char* hint) {
    ImGui::TextColored(accent, "%s", title);
    ImGui::SameLine();
    ImGui::TextColored(muted, "%s", hint);
    ImGui::Separator();
    ImGui::Spacing();
}

void card(const char* title, const std::string& value, float width) {
    ImGui::PushID(title);
    if (ImGui::BeginChild("##card", {width, 68}, ImGuiChildFlags_Borders)) {
        ImGui::TextColored(ImVec4{0.55f, 0.60f, 0.68f, 1.0f}, "%s", title);
        ImGui::TextColored(accent, "%s", value.c_str());
    }
    ImGui::EndChild();
    ImGui::PopID();
}

void applyTheme(ImGuiStyle& style) {
    style.WindowRounding = 4.0f;
    style.WindowTitleAlign = ImVec2{0.5f, 0.5f};
    style.FrameRounding = 4.0f;
    style.ItemSpacing = ImVec2{10, 5};
    style.ScrollbarSize = 15;
    style.ScrollbarRounding = 0;
    style.GrabMinSize = 9.6f;
    style.GrabRounding = 1.0f;
    style.WindowPadding = ImVec2{10, 10};
    style.AntiAliasedLines = true;
    style.FramePadding = ImVec2{5, 4};
    style.DisplayWindowPadding = ImVec2{27, 27};
    style.DisplaySafeAreaPadding = ImVec2{5, 5};
    style.ButtonTextAlign = ImVec2{0.5f, 0.5f};
    style.IndentSpacing = 12.0f;
    style.Alpha = 1.0f;

    style.Colors[ImGuiCol_Text] = {1.00f, 1.00f, 1.00f, 1.00f};
    style.Colors[ImGuiCol_TextDisabled] = {0.50f, 0.50f, 0.50f, 1.00f};
    style.Colors[ImGuiCol_WindowBg] = {0.06f, 0.06f, 0.06f, 0.94f};
    style.Colors[ImGuiCol_PopupBg] = {0.08f, 0.08f, 0.08f, 0.94f};
    style.Colors[ImGuiCol_Border] = {0.43f, 0.43f, 0.50f, 0.50f};
    style.Colors[ImGuiCol_BorderShadow] = {0.00f, 0.00f, 0.00f, 0.00f};
    style.Colors[ImGuiCol_FrameBg] = {0.44f, 0.44f, 0.44f, 0.60f};
    style.Colors[ImGuiCol_FrameBgHovered] = {0.57f, 0.57f, 0.57f, 0.70f};
    style.Colors[ImGuiCol_FrameBgActive] = {0.76f, 0.76f, 0.76f, 0.80f};
    style.Colors[ImGuiCol_TitleBg] = {0.04f, 0.04f, 0.04f, 1.00f};
    style.Colors[ImGuiCol_TitleBgActive] = {0.16f, 0.16f, 0.16f, 1.00f};
    style.Colors[ImGuiCol_TitleBgCollapsed] = {0.00f, 0.00f, 0.00f, 0.60f};
    style.Colors[ImGuiCol_MenuBarBg] = {0.14f, 0.14f, 0.14f, 1.00f};
    style.Colors[ImGuiCol_ScrollbarBg] = {0.02f, 0.02f, 0.02f, 0.53f};
    style.Colors[ImGuiCol_ScrollbarGrab] = {0.31f, 0.31f, 0.31f, 1.00f};
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = {0.41f, 0.41f, 0.41f, 1.00f};
    style.Colors[ImGuiCol_ScrollbarGrabActive] = {0.51f, 0.51f, 0.51f, 1.00f};
    style.Colors[ImGuiCol_CheckMark] = {0.13f, 0.75f, 0.55f, 0.80f};
    style.Colors[ImGuiCol_SliderGrab] = {0.13f, 0.75f, 0.75f, 0.80f};
    style.Colors[ImGuiCol_SliderGrabActive] = {0.13f, 0.75f, 1.00f, 0.80f};
    style.Colors[ImGuiCol_Button] = {0.13f, 0.75f, 0.55f, 0.40f};
    style.Colors[ImGuiCol_ButtonHovered] = {0.13f, 0.75f, 0.75f, 0.60f};
    style.Colors[ImGuiCol_ButtonActive] = {0.13f, 0.75f, 1.00f, 0.80f};
    style.Colors[ImGuiCol_Header] = {0.13f, 0.75f, 0.55f, 0.40f};
    style.Colors[ImGuiCol_HeaderHovered] = {0.13f, 0.75f, 0.75f, 0.60f};
    style.Colors[ImGuiCol_HeaderActive] = {0.13f, 0.75f, 1.00f, 0.80f};
    style.Colors[ImGuiCol_Separator] = {0.13f, 0.75f, 0.55f, 0.40f};
    style.Colors[ImGuiCol_SeparatorHovered] = {0.13f, 0.75f, 0.75f, 0.60f};
    style.Colors[ImGuiCol_SeparatorActive] = {0.13f, 0.75f, 1.00f, 0.80f};
    style.Colors[ImGuiCol_ResizeGrip] = {0.13f, 0.75f, 0.55f, 0.40f};
    style.Colors[ImGuiCol_ResizeGripHovered] = {0.13f, 0.75f, 0.75f, 0.60f};
    style.Colors[ImGuiCol_ResizeGripActive] = {0.13f, 0.75f, 1.00f, 0.80f};
    style.Colors[ImGuiCol_PlotLines] = {0.61f, 0.61f, 0.61f, 1.00f};
    style.Colors[ImGuiCol_PlotLinesHovered] = {1.00f, 0.43f, 0.35f, 1.00f};
    style.Colors[ImGuiCol_PlotHistogram] = {0.90f, 0.70f, 0.00f, 1.00f};
    style.Colors[ImGuiCol_PlotHistogramHovered] = {1.00f, 0.60f, 0.00f, 1.00f};
    style.Colors[ImGuiCol_TextSelectedBg] = {0.26f, 0.59f, 0.98f, 0.35f};
}

class Plugin {
public:
    Plugin() : settings_(defaultSettings()), miner_(settings_), services_(settings_, {
        [this] { miner_.start(false); },
        [this] { miner_.stop(); },
        [this] { return telegramStatus(); },
        [this] { return telegramStats(); },
        [this] { return miner_.oreReport(); },
        [this] {
            const bool enabled = !settings_["esp"].asBool(true);
            settings_["esp"] = enabled;
            return enabled;
        }
    }) {}

    asi::Task run() {
        loadSettings();
        connectCallbacks();
        co_await asi::sampReady();

        chat("готов. /metamine - старт/стоп, /mmstatus - статус");
        if (settings_["resumeMode"].asBool()) {
            miner_.start(true);
            chat("продолжение работы после reload");
        }
        registerCommands();
        services_.start();

        while (true) {
            co_await asi::wait(0);
            try {
                co_await miner_.tick();
            } catch (const std::exception& error) {
                miner_.stop();
                miner_.setAction("ERROR", error.what());
                writeLog("MetaMiner_crash.txt", std::format("{} [CRASH] engine: {}\n", logTimestamp(), error.what()));
                chat(std::format("engine error: {}", error.what()));
            }
            drawEsp_ = true;
        }
    }

private:
    void loadSettings() {
        Value defaults = Object{{"main", settings_}};
        const auto configFile = configurationPath();
        if (auto loaded = asi::inicfg::load(defaults, configFile)) {
            if (const auto* main = loaded->find("main"); main && main->isObject()) {
                for (const auto& [key, value] : main->members()) settings_[key] = value;
            }
        }
        const bool hasApiKey = !settings_["aiApiKey"].asString().empty();
        if (hasApiKey) settings_["aiEnabled"] = true;
        const auto models = settings_["fakeModels"].asString();
        std::ranges::copy(models | std::views::take(fakeModels_.size() - 1), fakeModels_.begin());

        if (!asi::doesFileExist(configFile)) saveSettings();
        savedSettings_ = settings_;
        const auto startup = std::format("MetaMiner started; ore model=3930; aiEnabled={}; provider={}; proxyModel={}; keySet={}",
            settings_["aiEnabled"].asBool(), settings_["aiProvider"].asString(), settings_["aiProxyModel"].asString(), hasApiKey);
        writeLog("MetaMiner_startup.txt", std::format("MetaMiner startup log\nstarted={}\nmessage={}\n", logTimestamp(), startup), false);
        if (settings_["logEnabled"].asBool(true)) {
            writeLog("MetaMiner_debug.txt", std::format("{} [BOOT] {}\n", logTimestamp(), startup));
        }
    }

    void saveSettings() {
        settings_["resumeMode"] = miner_.active();
        const auto path = configurationPath();
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            asi::log::warn(error.message());
            return;
        }
        const auto saved = asi::inicfg::save(Object{{"main", settings_}}, path);
        if (!saved) {
            asi::log::warn(saved.error().message);
            return;
        }
        savedSettings_ = settings_;
        lastSave_ = SteadyClock::now();
    }

    void registerCommand(std::string_view name, std::function<void()> handler) {
        const auto subscribed = asi::sampRegisterChatCommand(name, [handler = std::move(handler)](std::string_view) {
            handler();
        });
        if (!subscribed) asi::log::warn(subscribed.error().message);
    }

    void registerCommands() {
        registerCommand("recordroute", [this] { miner_.toggleRecording(); });
        registerCommand("amine", [this] {
            menuOpen_ = !menuOpen_;
            const auto captured = asi::gui::setInputCapture(menuOpen_);
            if (!captured) asi::log::warn(captured.error().message);
        });
        registerCommand("metamine", [this] {
            if (miner_.active()) {
                miner_.stop();
            } else {
                miner_.start(true);
                chat("бот запущен");
            }
        });
        registerCommand("mmdebug", [this] {
            miner_.toggleDebug();
            miner_.debugReport();
            chat(std::format("debug: {}", miner_.debug() ? "ON" : "OFF"));
        });
        registerCommand("mmstatus", [this] {
            miner_.debugReport();
            chat(miner_.status());
        });
        registerCommand("mmai", [this] { switchSetting("aiEnabled", "AI"); });
        registerCommand("autob", [this] { switchSetting("autoBEnabled", "AutoB"); });
    }

    void switchSetting(std::string_view key, std::string_view label) {
        const bool enabled = !settings_[key].asBool();
        settings_[key] = enabled;
        saveSettings();
        (void)asi::sampAddChatMessage(std::format("{{20f0c0}}[MetaMiner {}] {{ffffff}}{}", label, enabled ? "ON" : "OFF"), 0xFFFFFFFF);
    }

    void stopFor(std::string_view reason) {
        if (!miner_.active()) return;

        miner_.stop();
        miner_.setAction("STOP", std::string(reason));
        if (settings_["logEnabled"].asBool(true)) {
            writeLog("MetaMiner_debug.txt", std::format("{} [STOP] {}\n", logTimestamp(), reason));
        }
        chat(std::format("stopped: {}", reason));
        services_.notify(std::format("MetaMiner stopped: {}", reason));
    }

    template <typename Handler>
    void receive(Rpc id, Handler&& handler) {
        asi::net::onReceiveRpc(static_cast<int>(id), [handler = std::forward<Handler>(handler)](asi::net::NetMessage& message) {
            handler(message.payload());
            return asi::HookDecision::pass;
        });
    }

    void observeMaterial(asi::net::BitStreamView payload) {
        const auto id = payload.readUInt16();
        const auto material = payload.readUInt8();
        if (!id || !material || *material != 1 || !payload.ignoreBits(24)) return;
        if (!readSmallString(payload)) return;

        auto texture = readSmallString(payload);
        if (!texture || !payload.readUInt32()) return;
        gameThread([this, id = *id, texture = std::move(*texture)]() mutable {
            miner_.materialChanged(id, std::move(texture));
        });
    }

    void observeDialog(asi::net::BitStreamView payload) {
        const auto id = payload.readUInt16();
        if (!id || !payload.readUInt8()) return;
        auto title = readSmallString(payload);
        if (!title || !readSmallString(payload) || !readSmallString(payload)) return;
        auto text = payload.decodeString(4096);
        if (!text) return;

        gameThread([this, id = *id, title = std::move(*title), text = std::move(*text)]() mutable {
            if (!asi::text::isValidUtf8(text)) text = asi::text::fromGame(text);
            services_.onDialog(id, std::move(title), std::move(text));
            if (settings_["stopDialog"].asBool()) stopFor("dialog detected");
        });
    }

    void observeServerMessage(std::string text) {
        if (text.empty()) return;

        const auto lower = asi::text::lower(text);
        const bool localB = lower.starts_with("((");
        const bool privateMessage = lower.find("[pm]") != std::string::npos || lower.find("pm from") != std::string::npos;
        const bool admin = isAdminMessage(lower);
        const bool stopOnAdmin = admin && settings_["stopAdmin"].asBool();
        if ((!localB && !privateMessage) || !stopOnAdmin) {
            services_.onChat(text, localB, privateMessage, admin);
        }
        if (stopOnAdmin) {
            if (settings_["logEnabled"].asBool(true)) {
                writeLog("MetaMiner_debug.txt", std::format("{} [ADMIN] {}\n", logTimestamp(), text));
            }
            stopFor("admin message detected");
        }
    }

    void connectCallbacks() {
        receive(Rpc::material, [this](auto payload) { observeMaterial(payload); });
        receive(Rpc::dialog, [this](auto payload) { observeDialog(payload); });
        receive(Rpc::destroyObject, [this](auto payload) {
            if (const auto id = payload.readUInt16()) gameThread([this, id = *id] { miner_.removeObject(id); });
        });
        receive(Rpc::setPlayerPosition, [this](auto payload) {
            if (payload.unreadBits() < 96) return;
            gameThread([this] {
                if (settings_["stopPos"].asBool()) stopFor("server position change");
            });
        });
        receive(Rpc::gameText, [this](auto payload) {
            if (!payload.ignoreBits(64)) return;
            const auto length = payload.readUInt32();
            if (!length || *length > payload.unreadBits() / 8) return;
            if (auto text = payload.readText(*length)) {
                gameThread([this, text = std::move(*text)]() mutable { miner_.recordReward(std::move(text)); });
            }
        });
        receive(Rpc::serverMessage, [this](auto payload) {
            if (!payload.ignoreBits(32)) return;
            const auto length = payload.readUInt32();
            if (!length || *length > payload.unreadBits() / 8) return;
            if (auto text = payload.readText(*length)) {
                gameThread([this, text = std::move(*text)]() mutable { observeServerMessage(std::move(text)); });
            }
        });

        asi::onD3DPresent([this] {
            services_.captureScreenshot();
            if (!drawEsp_) return;
            drawEsp_ = false;
            miner_.drawEsp();
        });
        asi::gui::onInitialize([this] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
            const auto fonts = asi::getFolderPath(0x14);
            if (!fonts) return;
            const auto path = asi::text::toUtf8((*fonts / "trebucbd.ttf").u8string());
            if (asi::doesFileExist(*fonts / "trebucbd.ttf")) {
                auto* atlas = ImGui::GetIO().Fonts;
                menuFont_ = atlas->AddFontFromFileTTF(path.c_str(), 14.0f, nullptr, atlas->GetGlyphRangesCyrillic());
            }
        });
        asi::gui::onFrame([this] {
            drawMenu();
            ImGui::GetIO().MouseDrawCursor = menuOpen_ && asi::isGameWindowForeground();
        });
        asi::onExitScript([this](bool quitGame) {
            saveSettings();
            writeLog("MetaMiner_last.txt",
                std::format("MetaMiner {}\nreason={}\naction={}\ndetail={}\nmode={}\n",
                    version, quitGame ? "quitGame" : "terminated", miner_.action(), miner_.detail(), miner_.active()),
                false);
        });
    }

    std::string telegramStatus() const {
        return std::format("📡 Статус: {}\n🎯 Цель: нет\n🧭 Причина: fallback route",
            miner_.active() ? "РАБОТАЕТ" : "ОСТАНОВЛЕН");
    }

    std::string telegramStats() const {
        const auto& [stone, metal, silver, bronze, gold] = miner_.oreTotals();
        const auto target = settings_.find("target")->asInteger(1000);
        const auto total = miner_.total();
        return std::format("⛏ MetaMiner: статистика\n🪨 Камень: {}\n🔩 Металл: {}\n🥈 Серебро: {}\n"
                           "🥉 Бронза: {}\n🥇 Золото: {}\n📦 Добыто: {}\n🎯 Осталось: {}",
            stone, metal, silver, bronze, gold, total, std::max(0ll, target - total));
    }

    bool checkbox(const char* label, std::string_view key) {
        bool value = settings_[key].asBool();
        if (!ImGui::Checkbox(label, &value)) return false;
        settings_[key] = value;
        return true;
    }

    void slider(const char* label, std::string_view key, int low, int high) {
        int value = static_cast<int>(settings_[key].asInteger());
        if (ImGui::SliderInt(label, &value, low, high)) settings_[key] = value;
    }

    void drawMain() {
        section("Main", "dynamic world engine");
        card("Status", miner_.active() ? "RUNNING" : "STOPPED", 150);
        ImGui::SameLine();
        card("Ore nearby", std::to_string(miner_.oreCount()), 150);
        ImGui::SameLine();
        card("Target", std::to_string(settings_["target"].asInteger()), 150);
        ImGui::SameLine();
        card("Mined", std::to_string(miner_.total()), 150);
        ImGui::Spacing();
        if (ImGui::Button(miner_.active() ? "Stop" : "Start", {620, 42})) {
            if (miner_.active()) miner_.stop();
            else miner_.start(false);
        }
        ImGui::TextUnformatted("Current target: none");
        ImGui::TextUnformatted("Selection reason: fallback route");
        ImGui::Text("Action: %s | %s", miner_.action().c_str(), miner_.detail().c_str());
        ImGui::Spacing();
        slider("Mining target", "target", 1, 10000);
        checkbox("Ore ESP", "esp");
        ImGui::SetCursorPos({195, 530});
        if (ImGui::Button("Donate if you want", {300, 36})) {
            ShellExecuteW(nullptr, L"open", L"https://dalink.to/longsluv", nullptr, nullptr, SW_SHOWNORMAL);
        }
    }

    void drawScanner() {
        section("Ore / Scanner", "verified model: 3930");
        ImGui::TextColored(accent, "MODEL 3930 - ORE");
        ImGui::TextUnformatted("SAMP object IDs are dynamic (for example 905-911), so they are not hardcoded.");
        ImGui::Spacing();
        slider("Scan radius", "scanRadius", 30, 300);
        slider("ESP radius", "renderRadius", 10, 300);
        slider("Max targets", "maxCandidates", 1, 30);
        ImGui::Spacing();
        ImGui::Text("Objects found: %d", miner_.oreCount());
        const auto coordinates = asi::getCharCoordinates(asi::playerPed());
        ImGui::Text("Current Z level: %.1f", coordinates ? coordinates->positionZ : 0.0f);
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextUnformatted("Material classification (if server sends material):");
        checkbox("Stone", "mineStone");
        ImGui::SameLine();
        checkbox("Metal", "mineMetal");
        ImGui::SameLine();
        checkbox("Silver", "mineSilver");
        ImGui::SameLine();
        checkbox("Bronze", "mineBronze");
        checkbox("Gold", "mineGold");
        ImGui::TextColored(muted, "Undefined 3930 is always considered a valid target.");
    }

    void drawNavigation() {
        section("Navigation", "ore → Z check → fallback route");
        checkbox("Sprint", "sprint");
        checkbox("Auto-jump on Z drop", "autojump");
        checkbox("Anti-stuck", "antiStuck");
        const bool noCollision = settings_["collision"].asBool();
        if (checkbox("No collision", "collision")) miner_.updateCollision(!noCollision);
        checkbox("Use old route as fallback", "routeFallback");
        ImGui::Spacing();
        auto layerTolerance = static_cast<float>(settings_["layerTolerance"].asNumber(2.75));
        if (ImGui::SliderFloat("Z level tolerance", &layerTolerance, 0.5f, 6.0f, "%.2f")) {
            settings_["layerTolerance"] = layerTolerance;
        }
        ImGui::Text("Route points: %zu", builtInRoute().size());
        ImGui::Text("Route point: %zu / %zu", miner_.routePoint(), builtInRoute().size());
        ImGui::Text("Fallback: %s", settings_["routeFallback"].asBool(true) ? "ON" : "OFF");
    }

    void drawSafety() {
        section("Safety", "only real checks are enabled");
        checkbox("Stop on dialog", "stopDialog");
        checkbox("Stop on server position change", "stopPos");
        checkbox("Stop on admin message", "stopAdmin");
        checkbox("Do not go to ore near player", "playerAvoid");
        checkbox("Check nearby vehicle for target", "protVehCheck");
        checkbox("Fake-3D LOS protection", "protFake3D");
        ImGui::Spacing();
        ImGui::TextUnformatted("Fake object models (comma separated):");
        if (ImGui::InputText("##fakeModels", fakeModels_.data(), fakeModels_.size())) settings_["fakeModels"] = fakeModels_.data();
        ImGui::TextColored(muted, "Leave empty if exact fake-bush model IDs are not known yet.");
        ImGui::Spacing();
        if (ImGui::Button("Save settings", {250, 36})) saveSettings();
    }

    void drawStatistics() {
        section("Statistics", "actual in-game text rewards");
        card("Total", std::to_string(miner_.total()), 180);
        ImGui::SameLine();
        card("Remaining", std::to_string(std::max(0ll, settings_["target"].asInteger() - miner_.total())), 180);
        ImGui::SameLine();
        card("Per minute", std::format("{:.1f}", miner_.perMinute()), 180);
        ImGui::Spacing();
        const auto& [stone, metal, silver, bronze, gold] = miner_.oreTotals();
        ImGui::Text("Stone %d | Metal %d | Silver %d", stone, metal, silver);
        ImGui::Text("Bronze %d | Gold %d", bronze, gold);
        const auto elapsed = miner_.elapsed();
        ImGui::Text("Session: %02d:%02d:%02d", elapsed / 3600, (elapsed / 60) % 60, elapsed % 60);
        if (ImGui::Button("Reset stats", {220, 36})) miner_.resetStats();
    }

    void drawDiagnostics() {
        section("Diagnostics", "what the engine sees right now");
        const auto& info = miner_.scanInfo();
        ImGui::Text("Ore objects: %d", miner_.oreCount());
        ImGui::Text("Model 3930: %d | mapped: %d | nearest: %.1f m", info.models, info.mapped, info.nearest);
        ImGui::Text("Material packets: %d | recognized: %d | injected: %d | pending: %d",
            info.packets, info.recognized, info.injected, info.pending);
        ImGui::Text("Last material: id=%d tex=%s model=%d (%s)", info.lastId, info.lastTexture.c_str(),
            info.lastModel, info.reason.c_str());
        ImGui::TextUnformatted("Target: none");
        ImGui::TextUnformatted("Reason: fallback route");
        ImGui::Text("Action: %s", miner_.action().c_str());
        ImGui::Text("Detail: %s", miner_.detail().c_str());
        ImGui::Text("Telegram: %s", services_.telegramConnected() ? "OK" : "OFF");
        ImGui::Text("AI: %s", settings_["aiEnabled"].asBool() ? "ON" : "OFF");
        ImGui::TextUnformatted("Layer: 0");
        ImGui::Text("Debug: %s", miner_.debug() ? "ON" : "OFF");
        checkbox("Запись логов", "logEnabled");
        ImGui::Spacing();
        if (ImGui::Button(miner_.debug() ? "Выключить debug" : "Включить debug", {240, 36})) miner_.toggleDebug();
        ImGui::SameLine();
        if (ImGui::Button("Принудительный scan", {200, 36})) miner_.refreshOre(true);
        ImGui::Spacing();
        if (ImGui::Button("Сохранить настройки", {240, 36})) saveSettings();
    }

    void drawMenu() {
        if (!menuOpen_) return;
        ImGuiStyle& style = ImGui::GetStyle();
        const ImGuiStyle previousStyle = style;
        applyTheme(style);
        if (menuFont_) ImGui::PushFont(menuFont_);

        const auto resolution = asi::getScreenResolution();
        ImGui::SetNextWindowPos({resolution.width * 0.5f, resolution.height * 0.5f}, ImGuiCond_FirstUseEver, {0.5f, 0.5f});
        ImGui::SetNextWindowSize({900, 600}, ImGuiCond_FirstUseEver);
        const auto flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##MetaMinerMain", &menuOpen_, flags)) {
            if (ImGui::BeginChild("##nav", {190, 580}, ImGuiChildFlags_Borders)) {
                ImGui::TextColored(ImVec4{0.20f, 0.95f, 0.78f, 1.0f}, "MetaMiner");
                ImGui::TextColored(muted, "%s", version.data());
                ImGui::Separator();
                ImGui::Spacing();
                for (std::size_t index = 0; index < std::size(tabs); ++index) {
                    ImGui::PushStyleColor(ImGuiCol_Button,
                        index == activeTab_ ? ImVec4{0.08f, 0.70f, 0.62f, 0.95f} : ImVec4{0.10f, 0.11f, 0.14f, 1.0f});
                    if (ImGui::Button(tabs[index], {175, 38})) activeTab_ = index;
                    ImGui::PopStyleColor();
                }
                ImGui::Spacing();
                ImGui::Separator();
                ImGui::TextColored(muted, "/amine - open menu");
                ImGui::TextColored(muted, "/metamine - start/stop");
            }
            ImGui::EndChild();
            ImGui::SameLine();

            if (ImGui::BeginChild("##content", {690, 580})) {
                switch (activeTab_) {
                case 0: drawMain(); break;
                case 1: drawScanner(); break;
                case 2: drawNavigation(); break;
                case 3: drawSafety(); break;
                case 4: drawStatistics(); break;
                case 5: services_.drawTelegram(); break;
                case 6: services_.drawAi(); break;
                case 7: drawDiagnostics(); break;
                }
            }
            ImGui::EndChild();
        }
        ImGui::End();
        if (menuFont_) ImGui::PopFont();
        style = previousStyle;
        if (settings_ != savedSettings_ && SteadyClock::now() - lastSave_ >= std::chrono::seconds(1)) saveSettings();
        if (!menuOpen_) (void)asi::gui::setInputCapture(false);
    }

    Value settings_;
    Value savedSettings_;
    Miner miner_;
    Services services_;
    bool menuOpen_ = false;
    bool drawEsp_ = false;
    std::size_t activeTab_ = 0;
    std::array<char, 512> fakeModels_{};
    SteadyClock::time_point lastSave_{};
    ImFont* menuFont_ = nullptr;
};

Plugin plugin;

}
}

ASI_PLUGIN_TASK("MetaMiner", "0.4.2-beta") {
    asi::script_author("MetaMiner");
    asi::script_description(u8"Добыча руды, маршруты и статистика");
    co_await metaminer::plugin.run();
}
