#include "helper.hpp"

ASI_PLUGIN_TASK("ShachtaHelper", "4.0") {
    static shachta::Helper helper;
    asi::script_author("roldozer");
    asi::script_description("Рендер руды, оповещения и статистика шахты");
    asi::text::setGameCodePage(1251);
    co_await asi::sampReady();
    co_await asi::wait(100);
    helper.start();
}
