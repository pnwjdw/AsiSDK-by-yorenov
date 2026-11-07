#include <asi/sdk.hpp>

#include <string>
#include <string_view>

namespace {

using MessageCountFn = int(__cdecl*)();
using AddFn = int(__cdecl*)(int, int);

MessageCountFn g_messageCount = nullptr;

void describeAlpha() {
    auto alpha = asi::findPlugin("PluginAlpha");
    if (!alpha) {
        asi::print("PluginBeta: PluginAlpha не найден");
        return;
    }
    asi::print("PluginBeta: найден {} {} в модуле {}, свой модуль: {}", alpha->name(), alpha->version(), asi::text::narrow(alpha->path()),
               alpha->isLocal() ? "да" : "нет");
}

}

ASI_PLUGIN("PluginBeta", "1.0") {
    asi::script_description(u8"Второй ASI: импорт функций соседа, разделение команд и выгрузка без влияния на соседа");
    asi::script_dependencies({"PluginAlpha"});

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::waitUntil([] { return asi::findPlugin("PluginAlpha").has_value(); });
        describeAlpha();

        auto count = asi::importFunction<MessageCountFn>("alpha.messageCount");
        if (count) g_messageCount = *count;
        auto add = asi::importFunction<AddFn>("alpha.add");
        if (add) asi::print("PluginBeta: alpha.add(2, 3) = {}", (*add)(2, 3));

        auto loaded = asi::getSampfuncsGlobalVar("alpha.loaded");
        asi::print("PluginBeta: глобальная переменная alpha.loaded = {}", loaded.value_or(0));

        co_await asi::sampReady();
        auto duplicate = asi::sampRegisterChatCommand("alpha", [](std::string_view) {});
        if (!duplicate) asi::print("PluginBeta: /alpha уже занята другим плагином ({})", asi::errcName(duplicate.code()));

        auto command = asi::sampRegisterChatCommand("beta", [](std::string_view arguments) {
            if (arguments == "unload") {
                asi::print("PluginBeta выгружается; PluginAlpha продолжает работать");
                auto unloaded = asi::thisPlugin().unload();
                if (!unloaded) asi::log::warn(unloaded.error().message);
                return;
            }
            int messages = g_messageCount ? g_messageCount() : -1;
            (void)asi::sampAddChatMessage("PluginBeta: PluginAlpha насчитал " + std::to_string(messages) + " сообщений", 0xFFFFCC66).ok();
            auto ran = asi::runSampfuncsConsoleCommand("alpha.status из PluginBeta");
            if (!ran) asi::log::warn(ran.error().message);
        });
        if (!command) asi::log::warn(command.error().message);
    });
}
