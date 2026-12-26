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

// The script supplies allocation and lock operations. A compare operation
// returns the value observed immediately before the conditional write.
// The caller already holds the table lock. A selected stream stays locked.
template <class Services> Stream** select(Stream** out, std::span<Stream*> table, Services& service) {
    if (!out || table.size() < first_candidate)
        throw std::invalid_argument("Expected an output cell and three reserved entries");

    service.block("begin");
    std::size_t index = first_candidate;
    for (;;) {
        service.block("check_bounds");
        if (index == table.size())
            break;
        service.block("inspect_entry");
        Stream*& entry = table[index];
        if (!entry) {
            // The first hole ends the scan even when allocation fails.
            service.block("allocate");
            Stream* allocated = service.allocate(1, 56);
            entry = allocated;
            service.after_install(entry, 0);
            if (!entry)
                break;
            service.block("initialize");
            entry->descriptor = 0xffffffffu;
            service.initialize(*entry, 32, 4000, 0);
            service.reserve(*entry, reserved);
            service.acquire(*entry);
            service.block("select");
            *out = entry;
            service.block("return");
            return out;
        }

        service.block("check_reservation");
        Stream* stream = entry;
        if (!(stream->flags & reserved)) {
            service.block("lock");
            service.acquire(*stream);
            Word observed = stream->flags;
            // Each failed compare supplies the expected flags for the retry.
            // Test the flags from the successful attempt, including bit 13.
            for (;;) {
                service.block("compare");
                const Word old = service.compare_exchange(*stream, observed, observed | reserved);
                if (old == observed)
                    break;
                observed = old;
            }
            service.block("check_owner");
            if (!(observed & reserved)) {
                service.block("select");
                *out = stream;
                service.block("return");
                return out;
            }
            service.block("release");
            service.release(*stream);
        }
        service.block("advance");
        ++index;
    }
    service.block("no_slot");
    *out = nullptr;
    service.block("return");
    return out;
}
} // namespace stream_table
