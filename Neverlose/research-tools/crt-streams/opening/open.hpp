#pragma once

#include "modes.hpp"
#include "selector.hpp"

#include <optional>
#include <span>
#include <utility>

namespace file_open {
using stream_table::Stream;
using stream_table::Word;

constexpr Word stream_table_lock = 8;
constexpr Word no_descriptor = 0xffffffffu;
constexpr Word read_write_permissions = 0x180u;
constexpr Word invalid_argument = 22;
constexpr Word table_exhausted = 24;

// These values name fields of the 32-bit stream header. The model stores
// the flag and descriptor words in Stream for use by the selector.
struct Buffer {
    Word cursor{}, base{}, count{}, auxiliary{}, capacity{}, marker{};
    bool operator==(const Buffer&) const = default;
};

struct State {
    Word error{};
    Word opened{};
    Word default_flags{};
};

struct Reply {
    Word status;
    Word descriptor;
};

template <class Unit> using Text = std::optional<std::span<const Unit>>;

inline void prepare(Stream& slot, Buffer& buffer) {
    buffer.count = 0;
    buffer.marker = 0;
    buffer.cursor = 0;
    buffer.base = 0;
    slot.descriptor = no_descriptor;
}

inline void discard(Stream& slot, Buffer& buffer) {
    buffer.cursor = 0;
    buffer.base = 0;
    buffer.count = 0;
    slot.descriptor = no_descriptor;
    buffer.auxiliary = 0;
    buffer.capacity = 0;
    buffer.marker = 0;
    std::exchange(slot.flags, 0u);
}

// Both width-specific open helpers parse after allocation, while the
// stream is still held. Only the low byte of the parser status matters.
template <class Unit, class Services>
bool open_descriptor(State& state, Services& service, Stream& slot, std::span<const Unit> path,
                     std::span<const Unit> mode, Word share) {
    const auto parsed = modes::parse(mode, state.default_flags, state.error);
    state.error = parsed.error;
    if (parsed.invalid)
        service.invalid();
    if (!parsed.valid)
        return false;
    // The adapter passes the output descriptor by address and appends 1.
    const Reply result =
        service.open(path, parsed.open_flags, share, read_write_permissions, 1u, state.error);
    if (result.status)
        return false;

    ++state.opened;
    slot.flags |= parsed.stream_flags;
    auto& buffer = service.buffer(slot);
    buffer.count = 0;
    buffer.marker = 0;
    buffer.base = 0;
    buffer.cursor = 0;
    slot.descriptor = result.descriptor;
    return true;
}

template <class Unit, class Services>
Stream* open_stream(State& state, Services& service, std::span<Stream*> table, Text<Unit> path,
                    Text<Unit> mode, Word share = 0x40u) {
    if (!path || !mode || mode->empty() || !mode->front()) {
        state.error = invalid_argument;
        service.invalid();
        return nullptr;
    }
    if (path->empty() || !path->front()) {
        state.error = invalid_argument;
        return nullptr;
    }

    // Table lock 8 protects selection and the first header reset.
    Stream* slot = nullptr;
    service.enter_table(stream_table_lock);
    stream_table::select(&slot, table, service);
    if (slot)
        prepare(*slot, service.buffer(*slot));
    service.leave_table(stream_table_lock);
    if (!slot) {
        state.error = table_exhausted;
        return nullptr;
    }

    const bool success = open_descriptor(state, service, *slot, *path, *mode, share);
    if (!success)
        discard(*slot, service.buffer(*slot));
    service.release(*slot);
    return success ? slot : nullptr;
}
} // namespace file_open
