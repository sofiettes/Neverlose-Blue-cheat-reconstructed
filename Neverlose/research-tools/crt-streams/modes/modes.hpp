#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace modes {
using Word = std::uint32_t;

struct Result {
    Word open_flags = 0;
    Word stream_flags = 0;
    bool valid = false;
    bool invalid = false; // A returning invalid-argument event.
    Word error = 0;
    bool operator==(const Result&) const = default;
};

namespace detail {

// Each parse owns its duplicate checks. The flags themselves are retained
// on rejection, including any encoding bit set before a bad trailing unit.
struct Options {
    Result out;
    bool update = false;
    bool commit = false;
    bool access_hint = false;

    bool unique_flag(Word bit, Word conflict) {
        if (out.open_flags & conflict)
            return false;
        out.open_flags |= bit;
        return true;
    }

    bool apply(Word option) {
        switch (option) {
        case ' ':
            return true;
        case '+':
            if (update)
                return false;
            // A direct call can start with the update bit set and a fresh guard.
            // The first attempt consumes the guard even when that bit rejects it.
            update = true;
            if (out.open_flags & 2)
                return false;
            out.open_flags = (out.open_flags & ~1u) | 2;
            out.stream_flags = (out.stream_flags & ~3u) | 4;
            return true;
        case 'b':
            return unique_flag(0x8000, 0xc000);
        case 't':
            return unique_flag(0x4000, 0xc000);
        case 'D':
            return unique_flag(0x0040, 0x0040);
        case 'T':
            return unique_flag(0x1000, 0x1000);
        case 'c':
        case 'n':
            if (commit)
                return false;
            commit = true;
            if (option == 'c')
                out.stream_flags |= 0x800;
            else
                out.stream_flags &= ~0x800u;
            return true;
        case 'R':
        case 'S':
            if (access_hint)
                return false;
            access_hint = true;
            out.open_flags |= option == 'R' ? 0x10u : 0x20u;
            return true;
        case 'N':
            out.open_flags |= 0x80;
            return true;
        case 'x':
            if (!(out.open_flags & 0x200))
                return false;
            out.open_flags |= 0x400;
            return true;
        default:
            return false;
        }
    }

    Result reject() {
        out.error = 22;
        out.invalid = true;
        return out;
    }
};

struct Encoding {
    std::string_view name;
    Word flag;
};

inline constexpr Encoding encodings[] = {
    {"UTF-8", 0x40000},
    {"UTF-16LE", 0x20000},
    {"UNICODE", 0x10000},
};

enum class Match { exact, ignore_ascii_case };

constexpr Word ascii_upper(Word unit) {
    return unit >= 'a' && unit <= 'z' ? unit - ('a' - 'A') : unit;
}

// Read virtual units up to the first zero. Exhaustion supplies a terminator.
template <class Unit> class Cursor {
public:
    explicit Cursor(std::span<const Unit> input) : rest_(input) {}

    Word peek() const { return rest_.empty() ? 0 : rest_.front(); }
    void advance() { rest_ = rest_.subspan(1); }
    void spaces() {
        while (peek() == ' ')
            advance();
    }

    bool encoding(Result& out) {
        spaces();
        if (!consume("ccs"))
            return false;
        spaces();
        if (!consume("="))
            return false;
        spaces();

        for (const auto& encoding : encodings) {
            if (!consume(encoding.name, Match::ignore_ascii_case))
                continue;
            // Keep the flag even if the trailing characters invalidate the mode.
            out.open_flags |= encoding.flag;
            spaces();
            return peek() == 0;
        }
        return false;
    }

private:
    // A failed prefix comparison leaves the cursor ready for the next name.
    bool consume(std::string_view word, Match match = Match::exact) {
        if (word.size() > rest_.size())
            return false;
        for (std::size_t i = 0; i < word.size(); ++i) {
            Word actual = rest_[i];
            Word expected = static_cast<unsigned char>(word[i]);
            if (match == Match::ignore_ascii_case) {
                actual = ascii_upper(actual);
                expected = ascii_upper(expected);
            }
            if (actual != expected)
                return false;
        }
        rest_ = rest_.subspan(word.size());
        return true;
    }

    std::span<const Unit> rest_;
};

template <class Unit>
Result parse_units(std::span<const Unit> input, Word defaults, Word initial_error) {
    Options opts;
    opts.out.stream_flags = defaults;
    opts.out.error = initial_error;
    Cursor<Unit> cursor(input);
    cursor.spaces();
    switch (cursor.peek()) {
    case 'r':
        opts.out.stream_flags = 1;
        break;
    case 'w':
        opts.out.open_flags = 0x301;
        opts.out.stream_flags = 2;
        break;
    case 'a':
        opts.out.open_flags = 0x109;
        opts.out.stream_flags = 2;
        break;
    default:
        return opts.reject();
    }

    cursor.advance();
    while (const Word unit = cursor.peek()) {
        cursor.advance();
        if (unit == ',') {
            if (!cursor.encoding(opts.out))
                return opts.reject();
            break;
        }
        if (!opts.apply(unit))
            return opts.reject();
    }
    opts.out.valid = true;
    return opts.out;
}
} // namespace detail

inline Result parse(std::span<const std::uint8_t> units, Word default_flags = 0,
                    Word initial_error = 0) {
    return detail::parse_units(units, default_flags, initial_error);
}

inline Result parse(std::span<const std::uint16_t> units, Word default_flags = 0,
                    Word initial_error = 0) {
    return detail::parse_units(units, default_flags, initial_error);
}

} // namespace modes
