#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

namespace stream_table {
using Word = std::uint32_t;
constexpr Word reserved = 0x2000;
constexpr std::size_t first_candidate = 3;

struct Stream {
    Word flags{};
    Word descriptor{};
};

namespace detail {
// The service returns the word it saw before the conditional write.
// Even a successful comparison can reveal an earlier owner's reservation.
template <class Services> bool try_reserve(Stream& stream, Services& service) {
    if (stream.flags & reserved)
        return false;

    service.block("lock");
    service.acquire(stream);
    Word expected = stream.flags;
    for (;;) {
        service.block("compare");
        const Word observed = service.compare_exchange(stream, expected, expected | reserved);
        if (observed == expected)
            break;
        expected = observed;
    }

    service.block("check_owner");
    if (!(expected & reserved))
        return true;

    service.block("release");
    service.release(stream);
    return false;
}

// The installer sees the new table entry even if allocation returned null.
template <class Services> bool fill_hole(Stream*& entry, Services& service) {
    service.block("allocate");
    entry = service.allocate(1, 56);
    service.after_install(entry, 0);
    if (!entry)
        return false;

    service.block("initialize");
    entry->descriptor = 0xffffffffu;
    // On an ordinary return, the caller proceeds regardless of the status.
    service.initialize(*entry, 32, 4000, 0);
    service.reserve(*entry, reserved);
    service.acquire(*entry);
    return true;
}
} // namespace detail

// The caller holds the table lock. A selected stream stays locked.
template <class Services> Stream** select(Stream** out, std::span<Stream*> table, Services& service) {
    if (!out || table.size() < first_candidate)
        throw std::invalid_argument("Expected an output cell and three reserved entries");

    service.block("begin");
    for (std::size_t index = first_candidate;; ++index) {
        service.block("check_bounds");
        if (index == table.size())
            break;

        service.block("inspect_entry");
        Stream*& entry = table[index];
        if (!entry) {
            // The first hole ends the scan even when allocation fails.
            if (!detail::fill_hole(entry, service))
                break;
            service.block("select");
            *out = entry;
        } else {
            service.block("check_reservation");
            Stream* candidate = entry;
            if (!detail::try_reserve(*candidate, service)) {
                service.block("advance");
                continue;
            }
            service.block("select");
            *out = candidate;
        }
        service.block("return");
        return out;
    }

    service.block("no_slot");
    *out = nullptr;
    service.block("return");
    return out;
}
} // namespace stream_table
