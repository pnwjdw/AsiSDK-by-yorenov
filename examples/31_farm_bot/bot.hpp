#pragma once

#include "inventory.hpp"
#include "route.hpp"

#include <unordered_map>
#include <unordered_set>

namespace farm {

extern const std::string_view defaultAdmins;

class Admins {
public:
    std::array<char, 65536> buffer{};
    std::unordered_set<std::string> names;
    std::string message;

    void start();
    bool load();
    void save();
    void restore();

private:
    void apply(std::string_view text);
};

class FarmBot {
public:
    void observeNetwork();
    void start();

private:
    enum class WalkResult { arrived, cancelled, missing, occupied, unreachable };
    struct Blocked { Tick since; Tick duration; };
    struct Pulses { std::optional<Tick> at; int delay = 0; };
    struct Binding { bool settled = false; std::vector<int> keys; };

    bool connected() const;
    bool controls(unsigned epoch);
    bool chatOrPause() const;
    bool changeKey(asi::Key key, bool pressed, bool& state);
    bool alt(bool enabled, Tick now);
    void jump(bool enabled, Tick now);
    void sprint(bool enabled);
    void releaseMovement();
    void releaseKeys();
    void stop();
    void fault(std::string_view text);
    void reset();
    void enable(bool enabled);
    void setCrop(bool linen);
    void toggleMenu();
    void tick();
    void scanNearby(Tick now);
    void updateBind();
    void updateCursor();
    void drawMarker();
    void initializeMenu();
    void draw();
    bool drawMenu();
    bool drawBasicMenu();
    void drawHud();
    void drawSettings();
    void drawAdmins();
    void drawStats();

    asi::Task work();
    asi::Task select(unsigned epoch, std::optional<Plant>& result, bool& interrupted);
    asi::Task collect(unsigned epoch, Plant plant);
    asi::Task walk(unsigned epoch, const Plant& plant, WalkResult& result);
    asi::Task plan(unsigned epoch, const Plant& plant, Vec3 start, std::optional<Route>& route,
        WalkResult& result);

    Settings settings_;
    Admins admins_;
    Inventory inventory_;
    asi::DxFont font_;
    unsigned epoch_ = 0;
    bool running_ = false, terminating_ = false;
    bool walkKey_ = false, shiftKey_ = false, spaceKey_ = false, altKey_ = false, sprintGame_ = false;
    Pulses altPulse_, jumpPulse_;
    std::array<std::unordered_map<int, Blocked>, 2> blocked_;
    std::optional<Vec3> marker_;
    std::unordered_map<std::string, Vec3> nearby_;
    std::optional<Vec3> previousSelf_;
    std::optional<Tick> previousScan_;
    Tick statTick_ = 0, saveTick_ = 0, scanTick_ = 0;
    bool statRunning_ = false, wasConnected_ = false;

    bool menu_ = false, menuPlaced_ = false, capture_ = false, bindWasDown_ = false;
    bool menuFallback_ = false, hudFailed_ = false;
    std::optional<Binding> binding_;
    int tab_ = 0;
    float width_ = 450;
    std::array<float, 4> heights_{265, 610, 395, 335};
    struct Grip { ImVec2 position; ImVec2 size; };
    struct Drag { Grip grip; ImVec2 mouse; int tab; };
    std::optional<Grip> grip_;
    std::optional<Drag> drag_;
    bool hudDirty_ = false;
    int drawnHudWidth_ = 0, drawnHudHeight_ = 0;
};

}
