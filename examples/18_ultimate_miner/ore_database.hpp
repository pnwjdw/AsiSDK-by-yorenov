#pragma once

#include <asi/sdk.hpp>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace ultimate_miner {

inline double distance(const asi::Vec3& a, const asi::Vec3& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

struct Ore {
    asi::Vec3 position;
    std::int64_t lastSeen = 0;
    std::int64_t collected = 0;
    int type = 0;
    bool typeLocked = false;
    double respawnFlash = 0;
    double bannedUntil = 0;
};

class OreDatabase {
public:
    using Records = std::map<std::string, Ore, std::less<>>;

    Records& all() { return records_; }
    const Records& all() const { return records_; }

    template <class Callback>
    void nearby(const asi::Vec3& position, int radius, Callback visit) {
        const auto [x, y] = coordinates(position);
        for (int dx = -radius; dx <= radius; ++dx) {
            for (int dy = -radius; dy <= radius; ++dy) {
                if (auto cell = cells_.find({x + dx, y + dy}); cell != cells_.end()) {
                    for (auto point : cell->second) visit(point->first, point->second);
                }
            }
        }
    }

    std::pair<Records::iterator, bool> insert(Ore ore) {
        std::string key;
        nearby(ore.position, 1, [&](const std::string& existing, const Ore& other) {
            if (key.empty() && distance(ore.position, other.position) < 2) key = existing;
        });
        if (key.empty()) {
            key = std::format("{:.1f}_{:.1f}_{:.1f}", ore.position.x, ore.position.y, ore.position.z);
        }
        auto result = records_.try_emplace(key, ore);
        if (result.second) cells_[coordinates(ore.position)].push_back(result.first);
        return result;
    }

    int load(std::istream& input, bool importing) {
        int added = 0;
        for (std::string line; std::getline(input, line);) {
            float x, y, z;
            long long lastSeen = 0, collected = 0;
            int type = 0, locked = 0;
            const int fields = std::sscanf(line.c_str(), "%f|%f|%f|%lld|%lld|%d|%d",
                                           &x, &y, &z, &lastSeen, &collected, &type, &locked);
            if (fields < (importing ? 6 : 5)) continue;
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) continue;
            if (std::abs(x) > 100000 || std::abs(y) > 100000 || std::abs(z) > 100000) continue;
            if (insert({{x, y, z}, lastSeen, collected, type, !importing && locked == 1}).second) ++added;
        }
        return added;
    }

    bool write(const std::filesystem::path& path, bool exporting) const {
        std::ofstream file(path);
        if (!file) return false;
        for (const auto& [key, ore] : records_) {
            const auto& p = ore.position;
            file << std::format("{:.3f}|{:.3f}|{:.3f}|{}|{}|{}", p.x, p.y, p.z, ore.lastSeen, ore.collected, ore.type);
            if (!exporting) file << '|' << (ore.typeLocked ? 1 : 0);
            file << '\n';
        }
        file.close();
        return static_cast<bool>(file);
    }

private:
    Records records_;
    std::map<std::pair<int, int>, std::vector<Records::iterator>> cells_;

    static std::pair<int, int> coordinates(const asi::Vec3& position) {
        return {static_cast<int>(std::floor(position.x / 4)), static_cast<int>(std::floor(position.y / 4))};
    }
};

}
