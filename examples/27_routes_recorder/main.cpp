#include <asi/sdk.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <ctime>
#include <format>
#include <fstream>
#include <numbers>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr auto configName = "[routes recorder] setting.ini";
constexpr asi::Color routeColor = 0xFFA60880;
constexpr std::uintptr_t controllerState = 0xB73458;
constexpr std::uintptr_t acceleratorOffset = 0x20;
constexpr std::uintptr_t brakeOffset = 0x0C;
constexpr const char* routeNames[] = {"Route 0", "Route 1", "Route 2", "Route 3", "Route 4", "Route 5", "Route 6"};

enum class Work { idle, record, play };
enum class Travel { foot, car };

struct Waypoint {
    float x;
    float y;
    std::string action;
    bool jump;
};

struct Settings {
    int menuKey = 57;
    std::string command = "recroute";
    int recordKey = 79;
    int interval = 80;
    bool loop = true;
    int loopDelay = 1000;
};

std::filesystem::path configurationPath() {
    return asi::moduleDirectory() / configName;
}

std::filesystem::path routePath(int route, Travel travel) {
    return asi::moduleDirectory() / "routes recorder" / std::format("route {}", route)
        / (travel == Travel::car ? "incar" : "onfoot") / "data.txt";
}

void message(std::string_view text) {
    (void)asi::sampAddChatMessage(std::format("{{a60880}}Routes recorder: {{FFFFFF}}{}", text), 0xFFFFFFFF);
}

double milliseconds() {
    return std::clock() * 1000.0 / CLOCKS_PER_SEC;
}

void input(int button, int value) {
    (void)asi::setGameKeyState(button, value);
}

void pressCarControl(std::uintptr_t offset) {
    if (asi::isGameVersionOriginal()) (void)asi::memory::setuint8(controllerState + offset, 255);
}

std::optional<asi::Vehicle> currentCar() {
    if (!asi::isCharInAnyCar(asi::playerPed()).value_or(false)) return std::nullopt;
    const auto car = asi::storeCarCharIsInNoSave(asi::playerPed());
    if (!car || !*car) return std::nullopt;
    return *car;
}

template <typename Number>
std::optional<Number> parseNumber(std::string_view text) {
    Number number{};
    const auto converted = std::from_chars(text.data(), text.data() + text.size(), number);
    if (converted.ec != std::errc{} || converted.ptr != text.data() + text.size()) return std::nullopt;
    return number;
}

std::optional<Waypoint> parseWaypoint(std::string_view line) {
    std::array<std::string_view, 4> fields;
    for (auto& field : fields) {
        const auto start = line.find('{');
        const auto end = line.find('}', start == std::string_view::npos ? start : start + 1);
        if (end == std::string_view::npos) return std::nullopt;
        field = line.substr(start + 1, end - start - 1);
        line.remove_prefix(end + 1);
    }

    const auto x = parseNumber<float>(fields[0]);
    const auto y = parseNumber<float>(fields[1]);
    if (!x || !y) return std::nullopt;
    return Waypoint{*x, *y, std::string(fields[2]), fields[3] == "jump"};
}

void applyTheme(ImGuiStyle& style) {
    style.WindowRounding = 2;
    style.WindowTitleAlign = {0.5f, 0.84f};
    style.FrameRounding = 2;
    style.ItemSpacing = {5, 4};
    style.ScrollbarSize = 15;
    style.ScrollbarRounding = 0;
    style.GrabMinSize = 10;
    style.GrabRounding = 1;
    style.Colors[ImGuiCol_WindowBg] = {0.10f, 0.11f, 0.13f, 0.90f};
    style.Colors[ImGuiCol_PopupBg] = {0.30f, 0.03f, 0.30f, 1.00f};
    style.Colors[ImGuiCol_Border] = {0.43f, 0.43f, 0.50f, 0.50f};
    style.Colors[ImGuiCol_FrameBg] = {0.30f, 0.03f, 0.30f, 1.00f};
    style.Colors[ImGuiCol_TitleBg] = {0.60f, 0.00f, 0.00f, 1.00f};
    style.Colors[ImGuiCol_TitleBgActive] = {0.30f, 0.03f, 0.30f, 1.00f};
    style.Colors[ImGuiCol_TitleBgCollapsed] = {0.30f, 0.03f, 0.30f, 0.50f};
    style.Colors[ImGuiCol_Button] = {0.50f, 0.03f, 0.50f, 1.00f};
    style.Colors[ImGuiCol_ButtonHovered] = {0.65f, 0.03f, 0.50f, 1.00f};
    style.Colors[ImGuiCol_ButtonActive] = {0.90f, 0.03f, 0.50f, 1.00f};
    style.Colors[ImGuiCol_Header] = style.Colors[ImGuiCol_Button];
    style.Colors[ImGuiCol_HeaderHovered] = style.Colors[ImGuiCol_ButtonHovered];
    style.Colors[ImGuiCol_HeaderActive] = style.Colors[ImGuiCol_ButtonActive];
    style.Colors[ImGuiCol_ScrollbarGrab] = style.Colors[ImGuiCol_Button];
    style.Colors[ImGuiCol_CheckMark] = style.Colors[ImGuiCol_Button];
    style.Colors[ImGuiCol_SliderGrab] = {0.50f, 0.03f, 0.50f, 0.50f};
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = style.Colors[ImGuiCol_ButtonHovered];
    style.Colors[ImGuiCol_ScrollbarGrabActive] = style.Colors[ImGuiCol_ButtonActive];
    style.Colors[ImGuiCol_TextSelectedBg] = style.Colors[ImGuiCol_ButtonActive];
    style.Colors[ImGuiCol_ResizeGrip] = {0.44f, 0.40f, 0.40f, 0.70f};
    style.Colors[ImGuiCol_ResizeGripHovered] = {0.55f, 0.55f, 0.55f, 1.00f};
    style.Colors[ImGuiCol_ResizeGripActive] = {0.85f, 0.85f, 0.85f, 1.00f};
}

class Routes {
public:
    asi::Task run() {
        co_await asi::sampReady();
        if (!asi::isSampfuncsLoaded()) co_return;
        asi::gui::onInitialize([] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
        });
        asi::gui::onFrame([this] {
            drawMenu();
            ImGui::GetIO().MouseDrawCursor = menuOpen_ && asi::isGameWindowForeground();
        });
        asi::onD3DPresent([this] { drawPath(); });
        restart();
        while (true) {
            co_await asi::wait(0);
            if (asi::isKeyJustPressed(settings_.menuKey)) setMenuOpen(!menuOpen_);
            if (reload_) {
                setMenuOpen(false);
                co_await asi::wait(0);
                restart();
            }
        }
    }

private:
    void restart() {
        runner_.terminate();
        chatCommand_.cancel();
        loadSettings();
        selected_ = 0;
        work_ = Work::idle;
        reload_ = false;
        paused_ = false;
        stopped_ = false;
        recordedAt_ = 0;
        marker_.reset();
        for (int i = 0; i < static_cast<int>(std::size(routeNames)); ++i) {
            std::error_code error;
            std::filesystem::create_directories(routePath(i, Travel::foot).parent_path(), error);
            std::filesystem::create_directories(routePath(i, Travel::car).parent_path(), error);
        }
        const auto command = asi::sampRegisterChatCommand(settings_.command, [this](std::string_view) {
            setMenuOpen(!menuOpen_);
        });
        if (command) chatCommand_ = *command;
        else asi::log::warn(command.error().message);
        runner_ = asi::lua_thread::create([this] { return workLoop(); });
    }

    void loadSettings() {
        const auto loaded = asi::inicfg::load(asi::json::Object{{"setting", asi::json::Object{
            {"activationKey", 57}, {"activationCommand", "recroute"}, {"recordingKey", 79},
            {"recordingDelay", 80}, {"stateloop", true}, {"looptimer", 1000}
        }}}, configurationPath());
        settings_ = {};
        if (loaded) {
            if (const auto* setting = loaded->find("setting")) {
                const auto number = [setting](std::string_view key, int fallback) {
                    if (const auto* field = setting->find(key)) {
                        if (field->isNumber()) return static_cast<int>(field->asInteger(fallback));
                        return parseNumber<int>(field->asString()).value_or(fallback);
                    }
                    return fallback;
                };
                settings_.menuKey = number("activationKey", 57);
                settings_.recordKey = number("recordingKey", 79);
                settings_.interval = number("recordingDelay", 80);
                settings_.loopDelay = number("looptimer", 1000);
                if (const auto* value = setting->find("activationCommand")) settings_.command = value->asString("recroute");
                if (const auto* value = setting->find("stateloop")) settings_.loop = value->asBool(true);
            }
        }
        const auto copy = [](std::array<char, 256>& buffer, std::string_view text) {
            buffer.fill(0);
            std::copy_n(text.begin(), std::min(buffer.size() - 1, text.size()), buffer.begin());
        };
        copy(menuKey_, std::to_string(settings_.menuKey));
        copy(recordKey_, std::to_string(settings_.recordKey));
        copy(interval_, std::to_string(settings_.interval));
        copy(command_, settings_.command);
    }

    void applySettings(bool save) {
        const std::string_view interval = interval_.data();
        const auto start = interval.find_first_of("0123456789");
        const auto end = interval.find_first_not_of("0123456789", start);
        const auto delay = start == std::string_view::npos ? std::nullopt : parseNumber<int>(interval.substr(start, end - start));
        const auto menuKey = parseNumber<int>(menuKey_.data());
        const auto recordKey = parseNumber<int>(recordKey_.data());
        if (!delay || !menuKey || !recordKey || !command_.front()) {
            message("input the correct values.");
            return;
        }
        settings_.menuKey = *menuKey;
        settings_.command = command_.data();
        settings_.recordKey = *recordKey;
        settings_.interval = *delay;
        if (!save) return;

        const auto result = asi::inicfg::save(asi::json::Object{{"setting", asi::json::Object{
            {"activationKey", settings_.menuKey}, {"activationCommand", settings_.command},
            {"recordingKey", settings_.recordKey}, {"recordingDelay", settings_.interval},
            {"stateloop", settings_.loop}, {"looptimer", settings_.loopDelay}
        }}}, configurationPath());
        if (result) message("setting successfully saved.");
        else asi::log::warn(result.error().message);
    }

    asi::Task workLoop() {
        while (true) {
            co_await asi::wait(0);
            if (work_ == Work::record && asi::isKeyJustPressed(settings_.recordKey)) {
                co_await recordRoute();
            } else if (work_ == Work::play) {
                co_await playRoute();
            }
        }
    }

    asi::Task recordRoute() {
        const auto travel = currentCar() ? Travel::car : Travel::foot;
        std::ofstream out(routePath(selected_, travel));
        if (!out) co_return;
        message("creating a new route started.");

        do {
            co_await asi::wait(0);
            if (milliseconds() - recordedAt_ <= settings_.interval) continue;

            if (travel == Travel::car) {
                const auto car = currentCar();
                if (!car) break;
                const auto position = asi::getCarCoordinates(*car);
                const auto speed = asi::getCarSpeed(*car);
                if (!position || !speed) break;
                out << std::format("{{{:.14g}}}:{{{:.14g}}}:{{{:.14g}}}:{{nil}}\n",
                    position->positionX, position->positionY, *speed);
                (void)asi::printStringNow(std::format("Recording ~y~X: {:.0f} Y: {:.0f} SPEED: {:.0f}",
                    std::floor(position->positionX), std::floor(position->positionY), std::floor(*speed)), 1000);
            } else {
                const auto position = asi::getCharCoordinates(asi::playerPed());
                if (!position) break;
                if (asi::isButtonPressed(asi::PLAYER_HANDLE, 14).value_or(false)) {
                    out << std::format("{{{:.14g}}}:{{{:.14g}}}:{{nil}}:{{jump}}\n", position->positionX, position->positionY);
                    do {
                        co_await asi::wait(0);
                    } while (asi::isButtonPressed(asi::PLAYER_HANDLE, 14).value_or(false));
                    co_await asi::wait(600);
                }
                const bool sprint = asi::isButtonPressed(asi::PLAYER_HANDLE, 16).value_or(false);
                out << std::format("{{{:.14g}}}:{{{:.14g}}}:{{{}}}:{{nil}}\n",
                    position->positionX, position->positionY, sprint ? "sprint" : "nil");
                (void)asi::printStringNow(std::format("Recording ~y~X: {:.0f} Y: {:.0f}",
                    std::floor(position->positionX), std::floor(position->positionY)), 1000);
            }
            recordedAt_ = milliseconds();
        } while (!asi::isKeyJustPressed(settings_.recordKey));

        message("recording successfully finished.");
    }

    static void drive(const Waypoint& point, asi::Vehicle car) {
        const auto position = asi::getCarCoordinates(car);
        const auto direction = asi::getCarHeading(car);
        const auto speed = asi::getCarSpeed(car);
        const auto targetSpeed = parseNumber<float>(point.action);
        if (!position || !direction || !speed || !targetSpeed) return;
        const auto toward = asi::getHeadingFromVector2d(point.x - position->positionX, point.y - position->positionY);
        if (!toward) return;
        constexpr auto toDegrees = 180.0f / std::numbers::pi_v<float>;
        const auto angle = (*toward + std::abs(*direction - 360.0f)) / toDegrees;
        const auto heading = asi::getHeadingFromVector2d(std::sin(angle) * toDegrees, std::cos(angle) * toDegrees).value_or(0.0f);
        if (heading > 180.0f && heading < 355.0f) input(0, -128);
        else if (heading > 5.0f && heading <= 180.0f) input(0, 128);
        else input(0, 0);
        pressCarControl(*speed < *targetSpeed + 0.2f ? acceleratorOffset : brakeOffset);
    }

    static void walk(const Waypoint& point) {
        input(1, -128);
        if (const auto camera = asi::getActiveCameraCoordinates()) {
            if (const auto heading = asi::getHeadingFromVector2d(point.x - camera->X, point.y - camera->Y)) {
                (void)asi::setCameraPositionUnfixed(0, (*heading - 90.0f) / 57.2957795f);
            }
        }
        if (point.action == "sprint") {
            input(16, 255);
        } else if (point.jump) {
            input(16, 0);
            input(14, 255);
        }
    }

    static bool reached(const Waypoint& point, float radius) {
        const auto player = asi::playerPed();
        return asi::locateCharOnFoot2d(player, point.x, point.y, radius, radius, false).value_or(false)
            || asi::locateCharInCar2d(player, point.x, point.y, radius, radius, false).value_or(false);
    }

    asi::Task playRoute() {
        const auto travel = currentCar() ? Travel::car : Travel::foot;
        const float radius = travel == Travel::car ? 5.0f : 1.5f;
        std::ifstream in(routePath(selected_, travel));
        if (!in) {
            message("route not found.");
            work_ = Work::idle;
            co_return;
        }
        std::vector<std::string> lines;
        for (std::string line; std::getline(in, line);) lines.push_back(std::move(line));
        in.close();

        for (std::size_t index = 0; index < lines.size(); ++index) {
            const auto point = parseWaypoint(lines[index]);
            if (!point) continue;
            do {
                co_await asi::wait(0);
                marker_ = asi::Vec2{point->x, point->y};
                if (travel == Travel::car) {
                    const auto car = currentCar();
                    if (!car) stopped_ = true;
                    if (index % 2 != 0 || !car) break;
                    drive(*point, *car);
                } else {
                    walk(*point);
                }
                if (paused_) {
                    do {
                        co_await asi::wait(0);
                    } while (paused_ && !stopped_);
                    paused_ = false;
                }
                if (stopped_ || (travel == Travel::car && !currentCar())) {
                    stopped_ = true;
                    break;
                }
            } while (!reached(*point, radius));
            if (stopped_) {
                stopped_ = false;
                break;
            }
        }

        if (settings_.loop) {
            const auto id = asi::sampGetPlayerIdByCharHandle(asi::playerPed());
            const int ping = id ? asi::sampGetPlayerPing(*id).value_or(0) : 0;
            const int delay = std::max(settings_.loopDelay, 0);
            const double until = milliseconds() + delay + ping;
            if (delay > 0) message(std::format("Looping in {}ms...", delay));
            do {
                co_await asi::wait(0);
            } while (!stopped_ && milliseconds() <= until);
            if (stopped_) {
                stopped_ = false;
                work_ = Work::idle;
            }
        } else {
            work_ = Work::idle;
            while (true) {
                co_await asi::wait(0);
                const auto car = currentCar();
                if (!car) break;
                pressCarControl(brakeOffset);
                if (asi::getCarSpeed(*car).value_or(0) <= 1.0f) break;
            }
        }
    }

    void drawPath() {
        const auto point = std::exchange(marker_, std::nullopt);
        if (!point) return;
        const auto player = asi::getCharCoordinates(asi::playerPed());
        if (!player || !asi::isPointOnScreen(point->x, point->y, player->positionZ, 0).value_or(false)) return;
        const auto target = asi::convert3DCoordsToScreen(point->x, point->y, player->positionZ);
        const auto origin = asi::convert3DCoordsToScreen(player->positionX, player->positionY, player->positionZ);
        (void)asi::renderDrawLine(origin.x, origin.y, target.x, target.y, 2, routeColor);
        (void)asi::renderDrawPolygon(target.x, target.y, 10, 10, 14, 0, 0xFF000000);
        (void)asi::renderDrawPolygon(origin.x, origin.y, 10, 10, 14, 0, 0xFF000000);
    }

    void setMenuOpen(bool open) {
        menuOpen_ = open;
        (void)asi::gui::setInputCapture(open);
    }

    void drawRouteMenu() {
        ImGui::SetNextItemWidth(90);
        ImGui::SetCursorPosX(105.5f);
        ImGui::Combo("##routesList", &selected_, routeNames, static_cast<int>(std::size(routeNames)));
        ImGui::SetCursorPosX(57);
        if (ImGui::Button("Pause", {60, 20}) && work_ == Work::play) paused_ = true;
        ImGui::SameLine(121);
        if (ImGui::Button("Play", {60, 20})) {
            if (paused_) paused_ = false;
            else work_ = Work::play;
        }
        ImGui::SameLine(185);
        if (ImGui::Button("Stop", {60, 20}) && work_ == Work::play) {
            work_ = Work::idle;
            stopped_ = true;
        }
        ImGui::SetCursorPosX(94);
        if (ImGui::Button("Record new route", {117, 20}) && work_ == Work::idle) {
            work_ = Work::record;
            menuOpen_ = false;
            message("press the record button for start or stop recording.");
        }
        ImGui::SetCursorPosX(108.5f);
        if (ImGui::Button("Reload script", {90, 20})) reload_ = true;
    }

    void drawSettings() {
        struct Field {
            const char* label;
            std::array<char, 256>& buffer;
            float width;
        };
        const Field fields[] = {
            {"Recording delay", interval_, 35}, {"Recording key", recordKey_, 35},
            {"Activation command", command_, 75}, {"Activation key", menuKey_, 35}
        };
        for (const auto& field : fields) {
            ImGui::SetNextItemWidth(field.width);
            ImGui::InputText(field.label, field.buffer.data(), field.buffer.size());
        }
        ImGui::SetCursorPosX(72);
        if (ImGui::Button("Apply", {70, 20})) applySettings(false);
        ImGui::SameLine(160);
        if (ImGui::Button("Save", {70, 20})) applySettings(true);
    }

    void drawMenu() {
        if (!menuOpen_) return;
        auto& style = ImGui::GetStyle();
        const auto previousStyle = style;
        const auto doubleClickTime = ImGui::GetIO().MouseDoubleClickTime;
        ImGui::GetIO().MouseDoubleClickTime = 0.8f;
        applyTheme(style);

        const auto screen = asi::getScreenResolution();
        ImGui::SetNextWindowPos({(screen.width - 300.0f) / 2.0f, (screen.height - 190.0f) / 2.0f}, ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize({300, 190}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin("Routes recorder | by cover v0.2", &menuOpen_)) {
            if (!ImGui::CollapsingHeader("Main")) drawRouteMenu();
            const bool settingsOpen = ImGui::CollapsingHeader("Setting");
            ImGui::SetWindowSize({300, settingsOpen ? 302.0f : 190.0f}, ImGuiCond_Always);
            if (settingsOpen) drawSettings();
        }
        ImGui::End();
        style = previousStyle;
        ImGui::GetIO().MouseDoubleClickTime = doubleClickTime;
        if (!menuOpen_) setMenuOpen(false);
    }

    Settings settings_;
    asi::TaskHandle runner_;
    asi::Subscription chatCommand_;
    Work work_ = Work::idle;
    int selected_ = 0;
    double recordedAt_ = 0.0;
    bool menuOpen_ = false;
    bool paused_ = false;
    bool stopped_ = false;
    bool reload_ = false;
    std::optional<asi::Vec2> marker_;
    std::array<char, 256> menuKey_{};
    std::array<char, 256> recordKey_{};
    std::array<char, 256> interval_{};
    std::array<char, 256> command_{};
};

Routes routes;

}

ASI_PLUGIN_TASK("RoutesRecorder", "0.2") {
    asi::script_author("cover");
    asi::script_description(u8"Запись и воспроизведение пеших и автомобильных маршрутов");
    co_await routes.run();
}
