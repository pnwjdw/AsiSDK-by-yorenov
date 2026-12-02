#include <asi/sdk.hpp>

#include "catalog.hpp"
#include "skin_search.hpp"
#include "skin_settings.hpp"
#include "skin_style.hpp"

#include <Windows.h>

#include <array>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <regex>
#include <span>
#include <string>
#include <vector>

namespace skin_changer {
namespace {

constexpr int setSkinRpc = 153;
constexpr int setFightStyleRpc = 89;
constexpr float windowWidth = 400;
constexpr float windowHeight = 330;
constexpr auto addPlayerPopup = "Добавление лошпеда";
constexpr ImGuiWindowFlags fixedWindow = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize;

enum class Tab { home, skin, walk, fight, players };

ImFont* mergeIconFont(ImFontAtlas& atlas, ImFont* destination) {
    static int moduleAnchor;
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&moduleAnchor), &module)) return nullptr;

    const auto resource = FindResourceW(module, L"SKIN_CHANGER_ICON_FONT", MAKEINTRESOURCEW(10));
    if (!resource) return nullptr;
    const auto data = LoadResource(module, resource);
    if (!data) return nullptr;
    auto* bytes = LockResource(data);
    const auto size = SizeofResource(module, resource);
    if (!bytes || size == 0) return nullptr;

    static const ImWchar glyphs[]{0xF000, 0xF8FF, 0};
    ImFontConfig config;
    config.MergeMode = true;
    config.DstFont = destination;
    config.FontDataOwnedByAtlas = false;
    return atlas.AddFontFromMemoryTTF(bytes, static_cast<int>(size), 20, &config, glyphs);
}

void centeredText(const std::string& text) {
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - ImGui::CalcTextSize(text.c_str()).x) / 2);
    ImGui::TextUnformatted(text.c_str());
}

void setPlayerSkin(asi::samp::PlayerId player, int model) {
    asi::BitStream stream;
    if (stream.writeInt32(player.value) && stream.writeInt32(model)) {
        (void)asi::raknetEmulRpcReceiveBitStream(setSkinRpc, stream).ok();
    }
}

void setPlayerFightStyle(asi::samp::PlayerId player, int style) {
    asi::BitStream stream;
    if (stream.writeUInt16(static_cast<std::uint16_t>(player.value)) &&
        stream.writeUInt8(static_cast<std::uint8_t>(style))) {
        (void)asi::raknetEmulRpcReceiveBitStream(setFightStyleRpc, stream).ok();
    }
}

class SkinChanger {
public:
    asi::Task run() {
        asi::gui::onInitialize([this] { loadFonts(); });
        asi::gui::onFrame([this] {
            draw();
            ImGui::GetIO().MouseDrawCursor = windowOpen_ && asi::isGameWindowForeground();
        });
        co_await asi::sampReady();

        const auto gameRoot = asi::gameDirectory();
        launcher_ = asi::doesFileExist(gameRoot / "_CoreGame.asi") ||
                    asi::doesFileExist(gameRoot / "_ci.asi");
        loadLauncherSkins(gameRoot / "SAMP" / "SAMP.ide");
        settings_.load(asi::moduleDirectory());

        if (auto command = asi::sampRegisterChatCommand("askin", [this](std::string_view) {
                setWindowOpen(!windowOpen_);
            }); !command) {
            asi::log::error(command.error().message);
        }

        for (;;) {
            co_await asi::wait(0);
            updateSkins();
        }
    }

private:
    SkinSettings settings_;
    std::vector<Skin> skins_{std::begin(standardSkins), std::end(standardSkins)};
    std::array<char, 256> search_{};
    std::array<char, 22> addPlayerName_{"Nick_Name"};
    std::string selectedPlayer_ = "NONE";
    ImFont* menuFont_ = nullptr;
    ImFont* titleFont_ = nullptr;
    Tab tab_ = Tab::home;
    int addPlayerSkin_ = 0;
    bool launcher_ = false;
    bool icons_ = false;
    bool windowOpen_ = false;

    void loadLauncherSkins(const std::filesystem::path& path) {
        std::ifstream input(path);
        if (!input) {
            asi::print(u8"Ошибка загрузки Launcher скинов, файл не найден");
            return;
        }
        bool afterPeds = false;
        int count = 0;
        const std::regex entry(R"(([0-9]+), ([a-zA-Z0-9]+))");
        for (std::string line; std::getline(input, line);) {
            if (line.starts_with("peds")) {
                afterPeds = true;
                continue;
            }
            if (!afterPeds) continue;

            std::smatch match;
            if (!std::regex_search(line, match, entry)) continue;
            const auto digits = match[1].str();
            int model = 0;
            if (std::from_chars(digits.data(), digits.data() + digits.size(), model).ec != std::errc{}) continue;
            if (model <= 311) continue;

            if (launcher_) skins_.push_back({model, std::format("(ARZ) {} ({})", match[2].str(), model)});
            ++count;
        }
        asi::print("Загружено {} лаунчерных скинов!", count);
        if (launcher_) asi::print(u8"Лаунчер, загружаю скины...");
    }

    void loadFonts() {
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
        io.MouseDrawCursor = false;
        if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();

        if (const auto fonts = asi::getFolderPath(0x14)) {
            const auto bodyPath = *fonts / "trebuc.ttf";
            if (asi::doesFileExist(bodyPath)) {
                menuFont_ = io.Fonts->AddFontFromFileTTF(asi::text::narrow(bodyPath.wstring()).c_str(),
                                                         13, nullptr, io.Fonts->GetGlyphRangesCyrillic());
            }
        }

        icons_ = mergeIconFont(*io.Fonts, menuFont_ ? menuFont_ : io.Fonts->Fonts[0]) != nullptr;
        if (const auto fonts = asi::getFolderPath(0x14)) {
            const auto titlePath = *fonts / "trebucbd.ttf";
            if (asi::doesFileExist(titlePath)) {
                titleFont_ = io.Fonts->AddFontFromFileTTF(asi::text::narrow(titlePath.wstring()).c_str(),
                                                          20, nullptr, io.Fonts->GetGlyphRangesCyrillic());
            }
        }
    }

    void setWindowOpen(bool open) {
        windowOpen_ = open;
        (void)asi::gui::setInputCapture(open).ok();
    }

    const Skin* skinAt(int index) const {
        if (index <= 0 || static_cast<std::size_t>(index) > skins_.size()) return nullptr;
        return &skins_[index - 1];
    }

    void apply() {
        settings_.save();
        const auto ped = asi::playerPed();
        if (!ped) return;
        const auto id = asi::sampGetPlayerIdByCharHandle(ped);
        if (id) {
            if (const auto* skin = skinAt(settings_.skin)) setPlayerSkin(*id, skin->id);
            if (settings_.fight > 0 && static_cast<std::size_t>(settings_.fight) <= std::size(fightStyles)) {
                setPlayerFightStyle(*id, fightStyles[settings_.fight - 1].id);
            }
        }
        if (settings_.walk > 0 && static_cast<std::size_t>(settings_.walk) <= std::size(walkStyles)) {
            (void)asi::setAnimGroupForChar(ped, walkStyles[settings_.walk - 1].group).ok();
        }
    }

    void updateSkins() {
        if (const auto* skin = skinAt(settings_.skin)) {
            const auto model = asi::getCharModel(asi::playerPed());
            if (model && model->id != skin->id) apply();
        }
        for (const auto ped : asi::getAllChars()) {
            const auto id = asi::sampGetPlayerIdByCharHandle(ped);
            if (!id) continue;
            const auto nick = asi::sampGetPlayerNickname(*id);
            if (!nick) continue;
            const auto* player = settings_.players.find(*nick);
            if (!player) continue;
            const auto* skin = player->find("skin");
            if (!skin || !skin->isNumber()) continue;
            const auto model = asi::getCharModel(ped);
            if (model && model->id != skin->asInteger()) {
                settings_.save();
                setPlayerSkin(*id, static_cast<int>(skin->asInteger()));
            }
        }
    }

    void homeButton(Tab tab, float x, float y, const char* icon, const char* label) {
        ImGui::SetCursorPos({x, y});
        ImGui::PushID(label);
        if (ImGui::Button("##tab", {160, 50})) {
            tab_ = tab;
            search_[0] = '\0';
        }
        ImGui::PopID();
        if (icons_) {
            ImGui::SetCursorPos({x + 10, y + 20});
            ImGui::TextUnformatted(icon);
        }
        ImGui::SetCursorPos({x + 50, y + 7 + ImGui::CalcTextSize(label).y / 2});
        if (titleFont_) ImGui::PushFont(titleFont_);
        ImGui::TextUnformatted(label);
        if (titleFont_) ImGui::PopFont();
    }

    void drawHome() {
        homeButton(Tab::skin, 30, 70, "\uF553", "Скин");
        homeButton(Tab::walk, 210, 70, "\uF554", "Походка");
        homeButton(Tab::fight, 30, 150, "\uF255", "Стиль боя");
        homeButton(Tab::players, 210, 150, "\uF0C0", "Игроки");

        ImGui::SetCursorPos({30, 230});
        if (ImGui::BeginChild("status", {340, 70}, ImGuiChildFlags_Borders)) {
            centeredText(launcher_ ? "Скины с лаунчера: доступны" : "Скины с лаунчера: недоступны");
            centeredText(std::format("Доступные скины: {}", skins_.size()));
            centeredText(std::format("Доступные стили боя: {}, стили ходьбы: {}",
                                     std::size(fightStyles), std::size(walkStyles)));
        }
        ImGui::EndChild();
        ImGui::SetCursorPosY(windowHeight - 23);
        centeredText("by chapo");
    }

    template <class Entry, class Label>
    bool drawChoices(std::span<const Entry> entries, int& selection, Label label, const SkinSearch* search = nullptr) {
        bool changed = false;
        int index = 0;
        for (const auto& entry : entries) {
            ++index;
            const std::string text = label(entry);
            if (search && !search->matches(text)) continue;

            const bool active = selection == index;
            ImGui::SetCursorPosX(5);
            ImGui::PushID(index);
            if (ImGui::Selectable((active && search ? "• " + text : text).c_str(), active)) {
                selection = index;
                changed = true;
            }
            ImGui::PopID();
        }
        return changed;
    }

    template <class Entry, class Label>
    void drawSetting(std::span<const Entry> entries, int& selection, Label label) {
        ImGui::SetCursorPosX(5);
        if (ImGui::Selectable("Выкл", selection == 0)) {
            selection = 0;
            apply();
        }
        const SkinSearch search(search_.data());
        if (drawChoices(entries, selection, label, &search)) apply();
    }

    static std::string skinLabel(const Skin& skin) {
        return std::format("{} - {}", skin.id, skin.name);
    }

    void drawPlayers() {
        for (const auto& [nick, entry] : settings_.players.members()) {
            const auto* model = entry.find("skin");
            if (!model) continue;
            ImGui::SetCursorPosX(5);
            const auto label = std::format("{}: скин: {}", nick, model->asInteger());
            if (ImGui::Selectable(label.c_str(), nick == selectedPlayer_)) {
                selectedPlayer_ = nick;
                settings_.savePlayers();
            }
        }
    }

    void drawPlayerButtons() {
        ImGui::SetCursorPosX(55);
        if (ImGui::Button("Добавить", {160, 20})) ImGui::OpenPopup(addPlayerPopup);
        ImGui::SameLine(235);
        if (ImGui::Button("Удалить", {160, 20})) {
            if (settings_.players.erase(selectedPlayer_)) {
                settings_.save();
            } else {
                (void)asi::sampAddChatMessage(selectedPlayer_ + " не найден в списке :(", 0xFFFFFFFF).ok();
            }
        }
    }

    void drawTab() {
        ImGui::SetCursorPos({5, 45});
        if (ImGui::Button(icons_ ? "\uF100" : "<<", {40, 280})) {
            tab_ = Tab::home;
            search_[0] = '\0';
        }
        ImGui::SetCursorPos({55, 45});
        ImGui::TextUnformatted("Поиск: ");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(290);
        ImGui::InputText("##search", search_.data(), search_.size());
        ImGui::SetCursorPos({55, 70});
        const bool players = tab_ == Tab::players;
        if (ImGui::BeginChild("list", {340, players ? 225.0f : 255.0f}, ImGuiChildFlags_Borders)) {
            const auto styleLabel = [](const auto& style) { return std::string(style.name); };
            switch (tab_) {
            case Tab::home: break;
            case Tab::skin: drawSetting(std::span<const Skin>(skins_), settings_.skin, skinLabel); break;
            case Tab::walk: drawSetting(std::span<const WalkStyle>(walkStyles), settings_.walk, styleLabel); break;
            case Tab::fight: drawSetting(std::span<const FightStyle>(fightStyles), settings_.fight, styleLabel); break;
            case Tab::players: drawPlayers(); break;
            }
        }
        ImGui::EndChild();
        if (players) drawPlayerButtons();
    }

    void drawAddPlayer() {
        ImGui::SetNextWindowSize({300, 200}, ImGuiCond_Always);
        if (!ImGui::BeginPopupModal(addPlayerPopup, nullptr, fixedWindow)) return;
        ImGui::SetCursorPosX(5);
        ImGui::TextUnformatted("Ник:");
        ImGui::SameLine(50);
        ImGui::SetNextItemWidth(245);
        ImGui::InputText("##nick", addPlayerName_.data(), addPlayerName_.size());
        ImGui::SetCursorPosX(5);
        if (ImGui::BeginChild("skins", {290, 115}, ImGuiChildFlags_Borders)) {
            if (drawChoices(std::span<const Skin>(skins_), addPlayerSkin_, skinLabel)) settings_.save();
        }
        ImGui::EndChild();
        ImGui::SetCursorPos({5, 150});
        if (ImGui::Button("Добавить", {290, 20})) {
            if (const auto* skin = skinAt(addPlayerSkin_)) {
                settings_.players[addPlayerName_.data()]["skin"] = skin->id;
                settings_.save();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SetCursorPos({5, 175});
        if (ImGui::Button("Закрыть", {290, 20})) {
            settings_.save();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void drawHeader() {
        const auto origin = ImGui::GetWindowPos();
        ImGui::GetWindowDrawList()->AddRectFilled(origin, {origin.x + windowWidth, origin.y + 40},
            ImGui::GetColorU32(ImVec4(0.20f, 0.25f, 0.29f, 1)), 5, ImDrawFlags_RoundCornersTop);
        ImGui::SetCursorPos({375, 10});
        if (ImGui::Button(icons_ ? "\uF00D" : "X", {20, 20})) setWindowOpen(false);

        const char* title = "Skin Changer";
        if (titleFont_) ImGui::PushFont(titleFont_);
        const float offset = (40 - ImGui::CalcTextSize(title).y) / 2;
        ImGui::SetCursorPos({offset, offset});
        ImGui::TextUnformatted(title);
        if (titleFont_) ImGui::PopFont();
    }

    void draw() {
        if (!windowOpen_) return;
        const SkinStyle style;
        if (menuFont_) ImGui::PushFont(menuFont_);
        const auto screen = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({(screen.x - windowWidth) / 2, (screen.y - windowHeight) / 2}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({windowWidth, windowHeight}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("##ArizonaSkinChanger", nullptr, fixedWindow)) {
            drawHeader();
            if (tab_ == Tab::home) drawHome();
            else drawTab();
            if (ImGui::IsPopupOpen(addPlayerPopup)) drawAddPlayer();
        }
        ImGui::End();
        if (menuFont_) ImGui::PopFont();
    }
};

SkinChanger changer;

}
}

ASI_PLUGIN("ArizonaSkinChanger", "1.0") {
    asi::script_author("Chapo");
    asi::script_description(u8"Локальная смена скинов, походки и стиля боя для SA-MP и Arizona RP");
    asi::lua_thread::create([] { return skin_changer::changer.run(); });
}
