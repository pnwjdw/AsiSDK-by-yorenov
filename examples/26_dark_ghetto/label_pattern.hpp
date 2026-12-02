#pragma once

#include <array>
#include <bitset>
#include <cstddef>
#include <string_view>
#include <vector>

namespace dark_ghetto {

class LabelPattern {
public:
    explicit LabelPattern(std::string_view pattern);
    bool matches(std::string_view name) const;

private:
    using CharacterSet = std::bitset<256>;

    enum class Kind { character, end, captureStart, captureEnd, captureMatch, balanced, frontier };
    enum class Repeat { once, optional, greedy, greedyOnce, lazy };

    struct Item {
        Kind kind;
        Repeat repeat = Repeat::once;
        CharacterSet characters;
        unsigned char first = 0;
        unsigned char second = 0;
    };

    struct Capture {
        std::size_t start = 0;
        std::size_t end = 0;
    };

    static constexpr std::size_t maxCaptures = 32;
    using Captures = std::array<Capture, maxCaptures>;

    static CharacterSet characterClass(unsigned char code);
    static bool readSet(std::string_view pattern, std::size_t& cursor, CharacterSet& set);
    static std::size_t balancedEnd(std::string_view subject, std::size_t start, const Item& item);
    bool match(std::string_view subject, std::size_t offset, std::size_t next,
               Captures captures, unsigned& steps) const;

    std::string_view literal_;
    std::vector<Item> pattern_;
    bool anchored_ = false;
    bool valid_ = true;
};

}
