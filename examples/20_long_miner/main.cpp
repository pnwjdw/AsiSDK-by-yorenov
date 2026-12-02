#include "miner.hpp"

ASI_PLUGIN_TASK("LongMiner", "1.0") {
    static longminer::Miner miner;
    asi::script_author("LongMiner");
    asi::script_description("Маршрут и добыча руды на шахте Eclipse");
    asi::text::setGameCodePage(1251);
    while (!asi::samp::status().moduleLoaded) co_await asi::wait(100);
    miner.observe();
    co_await asi::sampReady();
    co_await asi::wait(200);
    miner.start();
}
