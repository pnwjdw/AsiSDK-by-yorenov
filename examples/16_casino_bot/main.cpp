#include <asi/sdk.hpp>

#include <cmath>
#include <cstdint>
#include <ctime>
#include <format>
#include <regex>
#include <string>

namespace {

constexpr int clientMessageRpc = 93;
constexpr int showDialogRpc = 61;

enum class Outcome { none, win, loss };
enum class Tab { main, stats, settings };

struct Statistics {
    std::int64_t wins = 0;
    std::int64_t losses = 0;
    std::int64_t bets = 0;
    double profit = 0;
    std::int64_t winStreak = 0;
    std::int64_t loseStreak = 0;

    int percent(std::int64_t value) const {
        return bets == 0 ? 0 : static_cast<int>(std::floor(static_cast<double>(value) / bets * 100.0));
    }
};

struct Settings {
    int startBet = 50;
    float multiplier = 2.12f;
    int maxBet = 10000;
    bool riskManager = false;
    int profitTarget = 500;
    int stopLoss = -500;
    int cooldown = 12;
};

double now() {
    return static_cast<double>(std::clock()) / CLOCKS_PER_SEC;
}

Outcome detectOutcome(const std::string& text) {
    static const std::regex color(R"(\{[0-9A-Fa-f]{6}\})");
    const auto clean = std::regex_replace(text, color, "");
    if (clean.find("выиграл") != std::string::npos) return Outcome::win;
    if (clean.find("проиграл") != std::string::npos) return Outcome::loss;
    return Outcome::none;
}

class CasinoBot {
public:
    asi::Task run() {
        co_await asi::sampReady();
        if (auto command = asi::sampRegisterChatCommand("cbot", [this](std::string_view) { toggleBot(); }); !command) {
            asi::log::error(command.error().message);
        }
        if (auto command = asi::sampRegisterChatCommand("casinobot", [this](std::string_view) { setWindowOpen(!windowOpen_); }); !command) {
            asi::log::error(command.error().message);
        }
        asi::net::onReceiveRpc(clientMessageRpc, [this](asi::net::NetMessage& message) {
            if (awaitingResult()) readClientMessage(message.payload());
            return asi::HookDecision::pass;
        });
        asi::net::onReceiveRpc(showDialogRpc, [this](asi::net::NetMessage& message) {
            if (awaitingResult()) readDialog(message.payload());
            return asi::HookDecision::pass;
        });
        asi::gui::onInitialize([] {
            auto& io = ImGui::GetIO();
            io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
            io.MouseDrawCursor = false;
        });
        asi::gui::onFrame([this] {
            draw();
            ImGui::GetIO().MouseDrawCursor = windowOpen_ && asi::isGameWindowForeground();
        });
        for (;;) {
            co_await asi::wait(0);
            tick();
        }
    }

private:
    Settings settings_;
    Statistics stats_;
    Tab tab_ = Tab::main;
    double currentBet_ = 50;
    double lastBetTime_ = 0;
    double startTime_ = 0;
    bool windowOpen_ = false;
    bool enabled_ = false;
    bool waiting_ = false;

    void readClientMessage(asi::net::BitStreamView stream) {
        if (!stream.ignoreBits(32)) return;
        const auto size = stream.readUInt32();
        if (!size || *size > stream.unreadBits() / 8) return;
        if (auto text = stream.readText(*size)) receive(*text);
    }

    void readDialog(asi::net::BitStreamView stream) {
        if (!stream.ignoreBits(24)) return;
        for (int field = 0; field < 3; ++field) {
            const auto size = stream.readUInt8();
            if (!size || !stream.ignoreBits(8u * *size)) return;
        }
        if (auto text = stream.decodeString(4096)) receive(*text);
    }

    bool awaitingResult() const {
        return enabled_ && waiting_;
    }

    void resetCycle() {
        waiting_ = false;
        lastBetTime_ = 0;
    }

    void toggleBot() {
        enabled_ = !enabled_;
        currentBet_ = settings_.startBet;
        resetCycle();
        if (enabled_) startTime_ = now();
    }

    void setWindowOpen(bool open) {
        windowOpen_ = open;
        (void)asi::gui::setInputCapture(open).ok();
    }

    void tick() {
        if (!enabled_) return;
        if (waiting_ && now() - lastBetTime_ > settings_.cooldown) resetCycle();
        if (waiting_) return;

        (void)asi::sampSendChat(std::format("/dice 1001 {:.0f}", currentBet_)).ok();
        waiting_ = true;
        lastBetTime_ = now();
    }

    void receive(const std::string& text) {
        switch (detectOutcome(text)) {
        case Outcome::none:
            return;
        case Outcome::win:
            ++stats_.wins;
            stats_.profit += std::floor(currentBet_ * 0.95);
            ++stats_.winStreak;
            stats_.loseStreak = 0;
            currentBet_ = settings_.startBet;
            break;
        case Outcome::loss:
            ++stats_.losses;
            stats_.profit -= currentBet_;
            ++stats_.loseStreak;
            stats_.winStreak = 0;
            currentBet_ = std::floor(currentBet_ * settings_.multiplier);
            if (currentBet_ > settings_.maxBet) {
                enabled_ = false;
                (void)asi::sampAddChatMessage("[CasinoBot] Max bet reached.", 0xFFFFFFFF).ok();
            }
            break;
        }
        ++stats_.bets;
        resetCycle();
    }

    std::string workTime() const {
        if (!enabled_ || startTime_ == 0) return "00:00:00";
        const auto elapsed = static_cast<std::int64_t>(std::floor(now() - startTime_));
        return std::format("{:02}:{:02}:{:02}", elapsed / 3600, elapsed / 60 % 60, elapsed % 60);
    }

    void drawMain() const {
        ImGui::Text("BOT: %s", enabled_ ? "ON" : "OFF");
        ImGui::Text("Bet: %.0f", currentBet_);
        ImGui::Text("Profit: %.0f", stats_.profit);
        ImGui::Text("Work Time: %s", workTime().c_str());
        ImGui::Separator();
        ImGui::TextUnformatted("Author: Tinlyy");
        ImGui::TextUnformatted("Telegram: TinlyyScr");
    }

    void drawStats() const {
        ImGui::Text("Wins: %lld (%d%%)", stats_.wins, stats_.percent(stats_.wins));
        ImGui::Text("Losses: %lld (%d%%)", stats_.losses, stats_.percent(stats_.losses));
        ImGui::Text("Profit: %.0f", stats_.profit);
        ImGui::Text("Bets: %lld", stats_.bets);
        ImGui::Text("Win streak: %lld", stats_.winStreak);
        ImGui::Text("Lose streak: %lld", stats_.loseStreak);
        ImGui::Text("Work Time: %s", workTime().c_str());
    }

    void drawSettings() {
        ImGui::InputInt("Start Bet", &settings_.startBet);
        ImGui::SliderFloat("Multiplier", &settings_.multiplier, 1.0f, 5.0f, "%.2f");
        ImGui::SliderInt("Cooldown (sec)", &settings_.cooldown, 1, 20);
        ImGui::InputInt("Max Bet", &settings_.maxBet);
        ImGui::Separator();
        ImGui::Checkbox("Risk Manager", &settings_.riskManager);
        ImGui::InputInt("Profit Target", &settings_.profitTarget);
        ImGui::InputInt("Stop Loss", &settings_.stopLoss);
        if (ImGui::Button(enabled_ ? "STOP" : "START")) toggleBot();
        if (ImGui::Button("Reset Stats")) stats_ = {};
    }

    void draw() {
        if (!windowOpen_) return;

        ImGui::SetNextWindowSize({520, 420}, ImGuiCond_FirstUseEver);
        bool open = true;
        if (ImGui::Begin("CasinoBot by Tinlyy", &open)) {
            if (ImGui::Button("Main")) tab_ = Tab::main;
            ImGui::SameLine();
            if (ImGui::Button("Stats")) tab_ = Tab::stats;
            ImGui::SameLine();
            if (ImGui::Button("Settings")) tab_ = Tab::settings;
            ImGui::Separator();
            switch (tab_) {
            case Tab::main: drawMain(); break;
            case Tab::stats: drawStats(); break;
            case Tab::settings: drawSettings(); break;
            }
        }
        ImGui::End();
        if (!open) setWindowOpen(false);
    }
};

CasinoBot bot;

}

ASI_PLUGIN("CasinoBot", "1.0") {
    asi::script_author("Tinlyy");
    asi::script_description(u8"Ставки в кости с Оливией и статистика игровой сессии");
    asi::lua_thread::create([] { return bot.run(); });
}
