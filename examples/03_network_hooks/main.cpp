#include <asi/sdk.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

constexpr int kRpcClientMessage = 93;
constexpr int kRpcServerCommand = 50;
constexpr int kPacketPlayerSync = 207;

int g_syncPackets = 0;
std::optional<asi::net::BitStream> g_lastServerMessage;

struct ClientMessage {
    std::uint32_t color = 0;
    std::string text;
};

std::optional<ClientMessage> readClientMessage(asi::net::BitStreamView view) {
    auto color = view.readUInt32();
    auto length = view.readUInt32();
    if (!color || !length || *length > 4096) return std::nullopt;
    auto text = view.readText(*length);
    if (!text) return std::nullopt;
    return ClientMessage{*color, std::move(*text)};
}

asi::net::BitStream writeClientMessage(const ClientMessage& message) {
    asi::net::BitStream stream;
    std::string bytes = asi::Text(message.text).toGame();
    (void)stream.writeUInt32(message.color).ok();
    (void)stream.writeUInt32(static_cast<std::uint32_t>(bytes.size())).ok();
    (void)stream.writeString(bytes).ok();
    return stream;
}

}

ASI_PLUGIN("NetworkHooks", "1.0") {
    asi::script_description(u8"Перехват входящих и исходящих RPC и пакетов с приоритетами");

    asi::net::onReceiveRpc(kRpcClientMessage, [](asi::net::NetMessage& message) {
        auto parsed = readClientMessage(message.payload());
        if (!parsed) return asi::HookDecision::pass;
        if (parsed->text.find("реклама") != std::string::npos) {
            asi::print("заблокировано сообщение сервера: {}", parsed->text);
            return asi::HookDecision::block;
        }
        return asi::HookDecision::pass;
    }, 100);

    asi::net::onReceiveRpc(kRpcClientMessage, [](asi::net::NetMessage& message) {
        auto parsed = readClientMessage(message.payload());
        if (!parsed) return asi::HookDecision::pass;
        g_lastServerMessage = message.copy();
        parsed->text = "[сервер] " + parsed->text;
        auto replaced = message.replace(writeClientMessage(*parsed));
        if (!replaced) asi::log::warn(replaced.error().message);
        return asi::HookDecision::pass;
    });

    asi::net::onSendRpc(kRpcServerCommand, [](asi::net::NetMessage& message) {
        auto view = message.payload();
        auto length = view.readUInt32();
        if (!length || *length > 256) return asi::HookDecision::pass;
        auto command = view.readText(*length);
        if (command && command->starts_with("/local")) {
            asi::print("команда {} обработана локально и не отправлена на сервер", *command);
            return asi::HookDecision::block;
        }
        return asi::HookDecision::pass;
    });

    asi::net::onReceivePacket(kPacketPlayerSync, [](asi::net::NetMessage&) {
        ++g_syncPackets;
        return asi::HookDecision::pass;
    }, -100);

    asi::lua_thread::create([]() -> asi::Task {
        co_await asi::sampConnected();
        auto command = asi::sampRegisterChatCommand("netinfo", [](std::string_view) {
            asi::print("синхронизаций игроков: {}, RPC {} = {}", g_syncPackets, kRpcClientMessage, asi::raknetGetRpcName(kRpcClientMessage));
            ClientMessage local{0xFFFFAA00u, "локальное сообщение, эмулированное как входящий RPC"};
            auto emulated = asi::raknetEmulRpcReceiveBitStream(kRpcClientMessage, writeClientMessage(local));
            if (!emulated) asi::log::warn(emulated.error().message);
            if (g_lastServerMessage) asi::print("последнее сообщение сервера: {} бит", g_lastServerMessage->bitsUsed());
        });
        if (!command) asi::log::error(command.error().message);
        while (true) {
            co_await asi::wait(10000);
            asi::print("за 10 секунд получено {} пакетов синхронизации игроков", g_syncPackets);
            g_syncPackets = 0;
        }
    });
}
