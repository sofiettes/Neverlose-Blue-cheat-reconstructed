#pragma once

#include "position.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace position {

using Offset = std::uint64_t;
using Bytes = std::vector<std::uint8_t>;
using View = std::span<const std::uint8_t>;
constexpr Offset error_position = ~Offset{0};
constexpr Offset sign_bit = Offset{1} << 63;

struct Stream {
    Word count = 0;
    Word flags = 0;
    Word encoding = 0;
    Word mode = 0;
    Word extra = 0;
    Word capacity = 0;
    Bytes prefix;
    Bytes remainder;

    // Keep masks with the fields they describe. The same bit can mean
    // different things in the stream flags and in the descriptor mode.
    bool has_buffer() const { return (flags & 0xc0) != 0; }
    bool reading() const { return (flags & 1) != 0; }
    bool writing() const { return (flags & 2) != 0; }
    bool update_mode() const { return (flags & 4) != 0; }
    bool needs_text_scan() const { return encoding == 1 && (extra & 2); }
    bool uses_default_capacity() const { return (flags & 0x40) && !(flags & 0x100); }
    bool translated() const { return (mode & 0x80) != 0; }
    bool wide() const { return encoding == 1 || encoding == 2; }
    Word unit_bytes() const { return wide() ? 2u : 1u; }
    Word extra_bytes_at_end() const { return (flags & 0x20) ? unit_bytes() : 0u; }
    Word extra_bytes_after_restore() const { return (mode & 0x04) ? unit_bytes() : 0u; }
};

struct Seek {
    enum class Origin : Word { begin = 0, current = 1, end = 2 };
    Origin origin;
    Offset offset;
    bool operator==(const Seek&) const = default;
};

struct Trace {
    std::string calls;
    void add(std::string_view event) {
        if (!calls.empty())
            calls += ' ';
        calls += event;
    }
};

// The device is the boundary of the integrated model. A seek records its
// arguments and returns a scripted value. The read supplies at most 4 KiB.
struct Device {
    Offset position = 0;
    Offset base = 0;
    Offset start_reply = 0;
    Offset end_reply = 0;
    Offset restore_reply = 0;
    bool ok = true;
    Bytes data;
    std::array<std::uint8_t, 256> lengths{};

    Trace worker, helper;
    std::vector<Seek> seeks;
    Word reads = 0;

    Offset current() {
        seeks.push_back({Seek::Origin::current, 0});
        return position;
    }

    Offset end() {
        seeks.push_back({Seek::Origin::end, 0});
        return end_reply;
    }

    Offset start() {
        seeks.push_back({Seek::Origin::begin, base});
        return start_reply;
    }

    Offset restore(Offset previous) {
        seeks.push_back({Seek::Origin::begin, previous});
        return restore_reply;
    }

    bool read() {
        if (data.size() > 4096)
            throw std::invalid_argument("Scripted read exceeds 4096 bytes");
        ++reads;
        return ok;
    }
};

} // namespace position
