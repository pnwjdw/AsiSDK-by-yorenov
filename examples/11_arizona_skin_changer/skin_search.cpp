#include "skin_search.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace skin_changer {
namespace {

unsigned char byte(char value) {
    return static_cast<unsigned char>(value);
}

char asciiLower(char value) {
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + 'a' - 'A') : value;
}

}

SkinSearch::CharacterSet SkinSearch::characterClass(unsigned char code) {
    int (*test)(int) = nullptr;
    switch (asciiLower(static_cast<char>(code))) {
    case 'a': test = std::isalpha; break;
    case 'c': test = std::iscntrl; break;
    case 'd': test = std::isdigit; break;
    case 'g': test = std::isgraph; break;
    case 'l': test = std::islower; break;
    case 'p': test = std::ispunct; break;
    case 's': test = std::isspace; break;
    case 'u': test = std::isupper; break;
    case 'w': test = std::isalnum; break;
    case 'x': test = std::isxdigit; break;
    case 'z': test = [](int value) -> int { return value == 0; }; break;
    }

    CharacterSet set;
    if (!test) return set.set(code);
    for (std::size_t value = 0; value < set.size(); ++value) set.set(value, test(static_cast<int>(value)) != 0);
    if (code >= 'A' && code <= 'Z') set.flip();
    return set;
}

bool SkinSearch::readSet(std::string_view pattern, std::size_t& cursor, CharacterSet& set) {
    const bool negate = cursor < pattern.size() && pattern[cursor] == '^';
    if (negate) ++cursor;
    const auto first = cursor;
    while (cursor < pattern.size()) {
        const auto start = cursor;
        const auto value = byte(pattern[cursor++]);
        if (value == ']' && start != first) {
            if (negate) set.flip();
            return true;
        }
        if (value == '%' && cursor < pattern.size()) {
            set |= characterClass(byte(pattern[cursor++]));
        } else if (cursor + 1 < pattern.size() && pattern[cursor] == '-' && pattern[cursor + 1] != ']') {
            const auto upper = byte(pattern[cursor + 1]);
            for (unsigned character = value; character <= upper; ++character) set.set(character);
            cursor += 2;
        } else {
            set.set(value);
        }
    }
    return false;
}

SkinSearch::SkinSearch(std::string_view pattern) {
    if (pattern.find_first_of("^$*+?.([%-") == std::string_view::npos) {
        literal_ = pattern;
        return;
    }
    anchored_ = pattern.starts_with('^');
    std::size_t cursor = anchored_ ? 1 : 0;
    std::vector<unsigned char> open;
    std::bitset<maxCaptures> positionCaptures;
    unsigned char captureCount = 0;
    while (cursor < pattern.size() && valid_) {
        Item item{Kind::character};
        const auto token = byte(pattern[cursor++]);
        if (token == '(') {
            if (captureCount >= maxCaptures) {
                valid_ = false;
                break;
            }
            item.first = captureCount++;
            if (cursor < pattern.size() && pattern[cursor] == ')') {
                positionCaptures.set(item.first);
                ++cursor;
                continue;
            } else {
                item.kind = Kind::captureStart;
                open.push_back(item.first);
            }
        } else if (token == ')') {
            if (open.empty()) {
                valid_ = false;
                break;
            }
            item.kind = Kind::captureEnd;
            item.first = open.back();
            open.pop_back();
        } else if (token == '$' && cursor == pattern.size()) {
            item.kind = Kind::end;
        } else if (token == '[') {
            valid_ = readSet(pattern, cursor, item.characters);
        } else if (token == '.') {
            item.characters.set();
        } else if (token == '%') {
            if (cursor == pattern.size()) {
                valid_ = false;
                break;
            }
            const auto escape = byte(pattern[cursor++]);
            if (escape == 'b' && cursor + 1 < pattern.size()) {
                item.kind = Kind::balanced;
                item.first = byte(pattern[cursor++]);
                item.second = byte(pattern[cursor++]);
            } else if (escape == 'f' && cursor < pattern.size() && pattern[cursor++] == '[') {
                item.kind = Kind::frontier;
                valid_ = readSet(pattern, cursor, item.characters);
            } else if (escape >= '1' && escape <= '9') {
                item.kind = Kind::captureMatch;
                item.first = static_cast<unsigned char>(escape - '1');
                valid_ = item.first < captureCount && !positionCaptures.test(item.first) &&
                         std::ranges::find(open, item.first) == open.end();
            } else if (escape == '0' || escape == 'f' || escape == 'b') {
                valid_ = false;
            } else {
                item.characters = characterClass(escape);
            }
        } else {
            item.characters.set(token);
        }

        if (item.kind == Kind::character && cursor < pattern.size()) {
            switch (pattern[cursor]) {
            case '?': item.repeat = Repeat::optional; break;
            case '*': item.repeat = Repeat::greedy; break;
            case '+': item.repeat = Repeat::greedyOnce; break;
            case '-': item.repeat = Repeat::lazy; break;
            }
            if (item.repeat != Repeat::once) ++cursor;
        }
        pattern_.push_back(item);
    }
    valid_ = valid_ && open.empty();
}

std::size_t SkinSearch::balancedEnd(std::string_view subject, std::size_t start, const Item& item) {
    if (start >= subject.size() || byte(subject[start]) != item.first) return std::string_view::npos;
    unsigned depth = 1;
    for (auto cursor = start + 1; cursor < subject.size(); ++cursor) {
        const auto value = byte(subject[cursor]);
        if (value == item.second) {
            if (--depth == 0) return cursor + 1;
        } else if (value == item.first) {
            ++depth;
        }
    }
    return std::string_view::npos;
}

bool SkinSearch::match(std::string_view subject, std::size_t offset, std::size_t next,
                       Captures captures, unsigned& steps) const {
    if (!steps) return false;
    --steps;
    while (next < pattern_.size()) {
        const auto& item = pattern_[next++];
        switch (item.kind) {
        case Kind::end:
            return offset == subject.size();
        case Kind::captureStart:
            captures[item.first].start = offset;
            break;
        case Kind::captureEnd:
            captures[item.first].end = offset;
            break;
        case Kind::captureMatch: {
            const auto capture = captures[item.first];
            const auto value = subject.substr(capture.start, capture.end - capture.start);
            if (!subject.substr(offset).starts_with(value)) return false;
            offset += value.size();
            break;
        }
        case Kind::balanced:
            offset = balancedEnd(subject, offset, item);
            if (offset == std::string_view::npos) return false;
            break;
        case Kind::frontier: {
            const auto previous = offset == 0 ? 0 : byte(subject[offset - 1]);
            const auto current = offset == subject.size() ? 0 : byte(subject[offset]);
            if (item.characters.test(previous) || !item.characters.test(current)) return false;
            break;
        }
        case Kind::character: {
            const auto accepts = [&](std::size_t pos) {
                return pos < subject.size() && item.characters.test(byte(subject[pos]));
            };
            if (item.repeat == Repeat::once) {
                if (!accepts(offset)) return false;
                ++offset;
                break;
            }
            if (item.repeat == Repeat::optional) {
                return (accepts(offset) && match(subject, offset + 1, next, captures, steps)) ||
                    match(subject, offset, next, captures, steps);
            }
            if (item.repeat == Repeat::lazy) {
                do {
                    if (match(subject, offset, next, captures, steps)) return true;
                } while (steps && accepts(offset++));
                return false;
            }
            auto end = offset;
            while (accepts(end)) ++end;
            const auto first = offset + (item.repeat == Repeat::greedyOnce ? 1 : 0);
            while (steps && end >= first) {
                if (match(subject, end, next, captures, steps)) return true;
                if (end == first) break;
                --end;
            }
            return false;
        }
        }
    }
    return true;
}

bool SkinSearch::matches(std::string_view name) const {
    if (!valid_) return false;
    std::string lower(name);
    std::ranges::transform(lower, lower.begin(), asciiLower);
    if (pattern_.empty() && !anchored_) return lower.find(literal_) != std::string::npos;

    unsigned steps = 20000;
    const auto last = anchored_ ? 0 : lower.size();
    for (std::size_t start = 0; steps && start <= last; ++start) {
        if (match(lower, start, 0, {}, steps)) return true;
    }
    return false;
}

}
