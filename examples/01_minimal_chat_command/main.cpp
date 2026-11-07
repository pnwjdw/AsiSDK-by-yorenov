#include <asi/sdk.hpp>

#include <string>
#include <string_view>

ASI_PLUGIN("MinimalChatCommand", "1.0") {
    asi::script_author("AsiSDK");
    asi::script_description(u8"Команда /hello и приветствие в чате SA-MP");

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampReady();

        auto command = asi::sampRegisterChatCommand("hello", [](std::string_view arguments) {
            std::string name = arguments.empty() ? std::string("игрок") : std::string(arguments);
            asi::print("/hello от {}", name);
            auto sent = asi::sampAddChatMessage("Привет, " + name + "!", 0xFF33CCFF);
            if (!sent) asi::log::warn(sent.error().message);
        });
        if (!command) {
            asi::log::error("команда /hello не зарегистрирована: " + command.error().message);
            co_return;
        }

        auto greeting = asi::sampAddChatMessage(u8"MinimalChatCommand загружен, введите /hello", 0xFFFFFFFF);
        if (!greeting) asi::log::warn(greeting.error().message);
    });
}
