#include <asi/sdk.hpp>

#include <string>
#include <string_view>

namespace {

constexpr int applyAnimationRpc = 86;
constexpr int specialActionRpc = 88;

class NoAnim {
public:
    asi::Task run() {
        if (!asi::isSampLoaded() || !asi::isSampfuncsLoaded()) co_return;
        while (!asi::isSampAvailable()) co_await asi::wait(100);

        asi::net::onReceiveRpc(applyAnimationRpc, [this](asi::net::NetMessage& message) {
            return filterAnimation(message.payload());
        });
        asi::net::onReceiveRpc(specialActionRpc, [this](asi::net::NetMessage&) {
            return enabled_ && blockAction_ ? asi::HookDecision::block : asi::HookDecision::pass;
        });

        auto command = asi::sampRegisterChatCommand("noanim", [this](std::string_view args) {
            toggle(asi::text::lower(args));
        });
        if (!command) {
            asi::log::error(command.error().message);
            co_return;
        }

        say("Загружен. Команды: /noanim, /noanim all, /noanim act");
        co_await asi::wait(-1);
    }

private:
    bool enabled_ = true;
    bool blockAll_ = false;
    bool blockAction_ = false;

    static void say(const std::string& text) {
        (void)asi::sampAddChatMessage("{66CCFF}[NoAnim]{FFFFFF} " + text, 0xFFFFFFFF).ok();
    }

    asi::HookDecision filterAnimation(asi::net::BitStreamView stream) const {
        if (!enabled_) return asi::HookDecision::pass;
        const auto playerId = stream.readUInt16();
        if (!playerId) return asi::HookDecision::pass;
        if (blockAll_) return asi::HookDecision::block;

        const auto localId = asi::sampGetPlayerIdByCharHandle(asi::playerPed());
        return localId && localId->value == *playerId ? asi::HookDecision::block : asi::HookDecision::pass;
    }

    void toggle(std::string_view args) {
        if (args == "all") {
            blockAll_ = !blockAll_;
            say(blockAll_ ? "Анимации других игроков: {00FF00}режем" : "Анимации других игроков: {FF0000}не трогаем");
        } else if (args == "act") {
            blockAction_ = !blockAction_;
            say(blockAction_ ? "Блок SpecialAction: {00FF00}вкл" : "Блок SpecialAction: {FF0000}выкл");
        } else {
            enabled_ = !enabled_;
            say(enabled_ ? "Скрипт: {00FF00}включён" : "Скрипт: {FF0000}выключен");
        }
    }
};

NoAnim noAnim;

}

ASI_PLUGIN("NoAnim", "1.0") {
    asi::script_author("urmom");
    asi::script_description(u8"Управление серверными анимациями в клиенте SA-MP");
    asi::lua_thread::create([] { return noAnim.run(); });
}
