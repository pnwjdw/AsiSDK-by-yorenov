#include <asi/sdk.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace {

constexpr std::uint32_t kKeyDown = 0x0100;
constexpr std::uint32_t kKeyUp = 0x0101;
constexpr std::uint32_t kMouseWheel = 0x020A;
constexpr std::uintptr_t kVirtualKeyInsert = 0x2D;
constexpr std::intptr_t kRepeatFlag = 1 << 30;

int g_ticks = 0;
int g_sessionTicks = 0;
int g_totalSaves = 0;
bool g_overlay = false;
asi::Ped g_sessionPlayer;

void rememberPlayer() {
    g_sessionPlayer = asi::playerPed();
    g_sessionTicks = 0;
    asi::print("сессия {}: хендл игрока {}", asi::sessionId(), g_sessionPlayer.raw());
}

asi::Task rememberPlayerInNewWorld() {
    co_await asi::wait(0);
    co_await asi::gameReady();
    rememberPlayer();
}

}

ASI_PLUGIN("EventsAndSession", "1.0") {
    asi::script_description(u8"События игры и плагинов, сохранения, сообщения окна и устаревание хендлов");

    asi::onSystemInitialized([] { asi::print("все плагины запущены"); });
    asi::onGameTick([] {
        ++g_ticks;
        ++g_sessionTicks;
    });

    asi::onStartNewGame([](int missionPack) {
        asi::print("новая игра, пакет миссий {}; прежний хендл игрока актуален: {}", missionPack, g_sessionPlayer.isCurrentSession());
        g_totalSaves = 0;
        asi::lua_thread::create(rememberPlayerInNewWorld);
    });

    asi::onLoadGame([](const asi::json::Value& saved) {
        const asi::json::Value* saves = saved.find("saves");
        g_totalSaves = saves ? static_cast<int>(saves->asInteger()) : 0;
        asi::print("загружено сохранение: ранее сохранялось {} раз, прежний хендл актуален: {}", g_totalSaves, g_sessionPlayer.isCurrentSession());
        asi::lua_thread::create(rememberPlayerInNewWorld);
    });

    asi::onSaveGame([](const asi::json::Value&) -> std::optional<asi::json::Value> {
        auto data = asi::json::Value::object();
        data["saves"] = ++g_totalSaves;
        data["ticks"] = g_sessionTicks;
        asi::print("данные плагина записаны в сохранение ({} раз)", g_totalSaves);
        return data;
    });

    asi::onQuitGame([] { asi::print("выход из игры после {} игровых кадров", g_ticks); });
    asi::onExitScript([](bool quitGame) { asi::print("плагин завершается, выход из игры: {}", quitGame); });

    asi::onScriptLoad([](const asi::PluginInfo& plugin) { asi::print("загружен плагин {} {}", plugin.name, plugin.version); });
    asi::onScriptTerminate([](const asi::PluginInfo& plugin, bool quitGame) { asi::print("завершён плагин {} (выход из игры: {})", plugin.name, quitGame); });
    asi::onSystemMessage([](std::string_view message, asi::LogLevel level, const asi::PluginInfo* source) {
        if (level == asi::LogLevel::error) asi::print("ошибка в {}: {}", source ? source->name : std::string("SDK"), message);
    });

    asi::onWindowMessage([](asi::WindowMessage& message) {
        bool insert = (message.message == kKeyDown || message.message == kKeyUp) && message.wparam == kVirtualKeyInsert;
        if (insert && !asi::sampIsChatInputActive() && !asi::isSampfuncsConsoleActive()) {
            if (message.message == kKeyDown && !(message.lparam & kRepeatFlag)) g_overlay = !g_overlay;
            message.consume(true, true);
        }
        if (message.message == kMouseWheel && g_overlay) {
            auto delta = static_cast<short>((message.wparam >> 16) & 0xFFFF);
            auto x = static_cast<short>(message.lparam & 0xFFFF);
            auto y = static_cast<short>((message.lparam >> 16) & 0xFFFF);
            asi::print("колесо {} в точке {}, {}", delta, x, y);
            message.consume(true, false);
        }
    });

    asi::onD3DPresent([] {
        if (!g_overlay) return;
        (void)asi::renderDrawBox(20, 200, 260, 24, 0xA0000000).ok();
    });

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::gameReady();
        rememberPlayer();
        asi::print("Insert — переключить панель (клавиша не доходит до игры), колесо мыши при открытой панели перехватывается");
    });
}
