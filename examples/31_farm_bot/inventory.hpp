#pragma once

#include "farm.hpp"

#include <map>

namespace farm {

struct Harvest {
    std::array<std::int64_t, 2> count{};
    std::uint64_t time = 0;
};

class Inventory {
public:
    Harvest session;
    Harvest total;

    void load();
    void save();
    void work(Tick elapsed);
    void touch(Crop crop, Tick now, unsigned epoch);
    void command(std::string_view arguments);
    void packet(asi::net::BitStreamView payload, Tick now, unsigned epoch, bool running);
    void flush(Tick now, bool force = false);
    void reset(Tick now);

private:
    struct Item {
        int id = 0;
        std::int64_t amount = 0;
    };

    using Slots = std::map<int, Item>;
    using Counts = std::array<std::int64_t, 2>;

    struct Snapshot {
        Slots slots;
        Slots updates;
        Tick at = 0;
        std::optional<Crop> crop;
    };

    struct Container {
        Slots slots;
        bool ready = false;
        std::optional<Snapshot> snapshot;
    };

    struct Action {
        Crop crop;
        Tick at;
        unsigned epoch;
    };

    Counts counts(const Slots& slots) const;
    void diff(const Counts& before, const Slots& after, std::optional<Crop> crop, Tick now);

    std::array<Container, 3> containers_{};
    std::array<int, 2> ids_{594, 595};
    Counts net_{};
    Counts eligible_{};
    std::optional<Tick> lastUpdate_;
    std::optional<Action> lastAction_;
    bool dirty_ = false;
};

}
