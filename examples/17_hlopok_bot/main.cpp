#include <asi/sdk.hpp>

#include <cmath>
#include <ctime>

namespace {

bool enabled = false;
std::clock_t lastPress = 0;

void toggle() {
    enabled = !enabled;
    const auto text = enabled
        ? "[Hlopok Bot] {00FF00}Активирован. {FFFFFF}Ищу спелый хлопок..."
        : "[Hlopok Bot] {FF0000}Деактивирован.";
    (void)asi::sampAddChatMessage(text, 0xFFFFFFFF).ok();
}

bool hasRipeCotton() {
    const auto player = asi::getCharCoordinates(asi::playerPed());
    if (!player) return false;
    for (int id = 0; id < 2048; ++id) {
        if (!asi::sampIs3dTextDefined(id)) continue;
        const auto label = asi::sampGet3dTextInfoById(id);
        if (!label) continue;
        const auto& position = label->position;
        const auto distance = std::hypot(player->positionX - position.x, player->positionY - position.y,
            player->positionZ - position.z);
        if (distance <= 3.0f && label->text.find("Хлопок") != std::string::npos &&
            label->text.find("Можно собрать") != std::string::npos) return true;
    }
    return false;
}

void collect() {
    if (!enabled || !hasRipeCotton()) return;
    const auto now = std::clock();
    if (now - lastPress < CLOCKS_PER_SEC * 3 / 2) return;
    (void)asi::setGameKeyState(21, 255).ok();
    lastPress = std::clock();
}

}

ASI_PLUGIN_TASK("HlopokBot", "1.0") {
    asi::script_description("Сбор спелого хлопка рядом с персонажем");
    asi::text::setGameCodePage(1251);
    co_await asi::waitUntil([] { return asi::isSampLoaded(); });
    if (!asi::isSampfuncsLoaded()) co_return;
    while (!asi::isSampAvailable()) co_await asi::wait(100);
    const auto command = asi::sampRegisterChatCommand("hbot", [](std::string_view) { toggle(); });
    if (!command) {
        asi::log::error(command.error().message);
        co_return;
    }
    while (true) {
        co_await asi::wait(0);
        collect();
    }
}
