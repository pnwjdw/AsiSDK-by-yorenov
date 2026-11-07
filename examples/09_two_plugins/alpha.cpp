#include <asi/sdk.hpp>

#include <atomic>
#include <string>

namespace {

std::atomic<int> g_messages{0};

int __cdecl alphaMessageCount() { return g_messages.load(); }

int __cdecl alphaAdd(int a, int b) { return a + b; }

}

ASI_PLUGIN("PluginAlpha", "1.0") {
    asi::script_description(u8"Первый из двух независимых ASI: экспорт C-функций, команда, консоль и глобальная переменная");

    auto exported = asi::publishExport("alpha.messageCount", reinterpret_cast<void*>(&alphaMessageCount));
    if (!exported) asi::log::error(exported.error().message);
    auto add = asi::publishExport("alpha.add", reinterpret_cast<void*>(&alphaAdd));
    if (!add) asi::log::error(add.error().message);

    auto global = asi::setSampfuncsGlobalVar("alpha.loaded", 1);
    if (!global) asi::log::warn(global.error().message);

    auto console = asi::sampfuncsRegisterConsoleCommand("alpha.status", [](std::string_view arguments) {
        asi::print("PluginAlpha: сообщений сервера {}, аргументы \"{}\"", g_messages.load(), arguments);
    });
    if (!console) asi::log::warn(console.error().message);

    asi::net::onReceiveRpc(93, [](asi::net::NetMessage&) {
        ++g_messages;
        return asi::HookDecision::pass;
    }, 10);

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampReady();
        auto command = asi::sampRegisterChatCommand("alpha", [](std::string_view) {
            (void)asi::sampAddChatMessage("PluginAlpha: получено сообщений сервера " + std::to_string(g_messages.load()), 0xFF66CCFF).ok();
        });
        if (!command) asi::log::warn(command.error().message);
    });
}
