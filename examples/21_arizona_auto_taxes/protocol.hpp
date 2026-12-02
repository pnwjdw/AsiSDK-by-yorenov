#pragma once

#include <asi/sdk.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace taxes {

inline constexpr int cefPacket = 220;
inline constexpr int cefSend = 18;
inline constexpr int cefReceive = 17;
inline constexpr std::string_view phoneOpen = "onActiveViewChanged|Phone";
inline constexpr std::string_view bannerActions[] = {"rewardBanner.close", "rewardsNewYear.exit", "securityBanner.close"};

enum class Outcome { success, empty, warning, error };

struct ResultMessage {
    Outcome outcome;
    std::string text;
};

struct Dialog {
    int id;
    int style;
    std::string title;
    std::string accept;
    std::string cancel;
    std::string text;
};

struct SpawnPoint {
    std::string id;
    std::string name;
    bool operator==(const SpawnPoint&) const = default;
};

struct DialogItem {
    int index;
    std::string text;
};

std::string utf8(std::string_view text);
std::string normalize(std::string_view text);
bool includes(std::string_view text, std::string_view needle);
bool validBankAction(std::string_view action);
bool isSpawnDialog(const Dialog& dialog);
bool isPaymentConfirmation(const Dialog& dialog);
std::optional<DialogItem> findSpawnItem(const Dialog& dialog, std::string_view wanted);
std::optional<int> findTaxesItem(const Dialog& dialog);
std::optional<ResultMessage> resultMessage(std::string_view text, bool confirmSent);
std::optional<Dialog> readDialog(asi::net::BitStreamView packet);
std::optional<std::string> readCefAction(asi::net::BitStreamView packet);
std::optional<std::string> readCefEvent(int id, asi::net::BitStreamView packet);
std::string printableText(asi::net::BitStreamView packet);
std::vector<SpawnPoint> readSpawnPoints(std::string_view script);
std::optional<std::string_view> bannerCommand(std::string_view delivery);
asi::Result<void> sendCefAction(std::string_view action, bool spawn = false);

}
