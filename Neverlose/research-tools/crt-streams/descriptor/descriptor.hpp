#pragma once

#include <bit>
#include <cstdint>
#include <optional>
#include <vector>

namespace descriptor {

using Word = std::uint32_t;
inline constexpr Word invalid_descriptor = 0xffffffffu;
inline constexpr Word invalid_argument = 22;
inline constexpr Word allowed_permissions = 0x180u;

enum class Width { byte, wide };

struct Request {
    Width width;
    bool output_present;
    Word path_token;  // Zero represents an absent path. No string is read.
    Word flags;  // Open options passed down by the mode parser.
    Word sharing;
    Word permissions;
    Word strict;
    bool operator==(const Request&) const = default;
};

struct OpenInput {
    Request request;
    Word initial_descriptor;
    Word initial_acquired;
};

struct Reply {
    Word descriptor;
    Word acquired;
    Word status;
    std::uint8_t flags;  // Current flag byte in the descriptor table.
};

enum class Action { write, error, invalid, service, clear, release };

struct Event {
    Action action;
    Word value;
    std::int32_t page = 0;  // Used only by clear.
    Word offset = 0;
    bool operator==(const Event&) const = default;
};

struct Result {
    Word status = 0;
    std::optional<Word> output;
    std::optional<std::uint8_t> flags_written;
    std::vector<Event> events;
};

struct FlagLocation {
    std::int32_t page;
    Word offset;
    bool operator==(const FlagLocation&) const = default;
};

// Arithmetic only. No descriptor table is allocated or dereferenced.
constexpr FlagLocation locate_flags(Word number) {
    const auto page = std::bit_cast<std::int32_t>(number) >> 6;
    const auto row = number & 63u;
    return {page, 56u * row + 40u};
}

inline void release_if_acquired(Result& result, const Reply& reply) {
    if (reply.acquired == 0) {
        return;
    }
    if (reply.status != 0) {
        const auto location = locate_flags(reply.descriptor);
        const auto flags = static_cast<std::uint8_t>(reply.flags & 0xfeu);
        result.flags_written = flags;
        result.events.push_back({Action::clear, flags, location.page, location.offset});
    }
    result.events.push_back({Action::release, reply.descriptor});
}

// Both character widths have the same caller contract. The supplied operation
// receives the width and all request fields and returns an ordinary reply.
template <class Open>
Result run(const Request& request, Open&& open) {
    Result result;
    const auto write_sentinel = [&] {
        result.output = invalid_descriptor;
        result.events.push_back({Action::write, invalid_descriptor});
    };
    if (request.output_present) {
        write_sentinel();
    }
    const bool bad_permissions =
        request.strict != 0 && (request.permissions & ~allowed_permissions) != 0;
    if (!request.output_present || !request.path_token || bad_permissions) {
        result.status = invalid_argument;
        result.events.push_back({Action::error, invalid_argument});
        result.events.push_back({Action::invalid, invalid_argument});
        return result;
    }

    const Reply reply = open(OpenInput{request, *result.output, 0});
    result.output = reply.descriptor;
    result.status = reply.status;
    result.events.push_back({Action::service, reply.descriptor});
    release_if_acquired(result, reply);
    if (reply.status != 0) {
        write_sentinel();
    }
    return result;
}

} // namespace descriptor
