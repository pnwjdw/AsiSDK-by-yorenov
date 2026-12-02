#include "bot.hpp"

ASI_PLUGIN_TASK("FarmBot", "0.3") {
    static farm::FarmBot bot;
    asi::script_author("lokvoodik");
    asi::script_description("Сбор хлопка и льна на Arizona RP");
    asi::text::setGameCodePage(1251);
    while (!asi::samp::status().moduleLoaded) co_await asi::wait(100);
    bot.observeNetwork();
    co_await asi::sampReady();
    co_await asi::wait(200);
    bot.start();
}
