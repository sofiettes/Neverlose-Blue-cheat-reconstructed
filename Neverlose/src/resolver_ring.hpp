#pragma once

#include "resolver_image.hpp"
#include <algorithm>

namespace fc::resolver_image {
// Both the +A0 record deque and the publication deque use one item per
// block. The caller owns the pointer table, including space for growth.
inline Word ring_size(View ring, Word max_capacity) {
    const auto cap = get(ring, 8), n = get(ring, 16), head = get(ring, 12);
    if ((cap && !std::has_single_bit(cap)) || (n && n >= cap) || (head && head >= cap) ||
        cap > max_capacity)
        throw std::out_of_range("invalid resolver ring");
    return n;
}

inline Word insert_front(Image ring, Image table, Word n, Word table_allocation, Word allocation,
                         Word max_capacity) {
    auto cap = get(ring, 8);
    const auto start = get(ring, 12);
    if (cap <= n + 1) {
        const auto next = std::max(8u, cap * 2);
        if (next > max_capacity)
            throw std::length_error("resolver ring is full");
        if (!table_allocation)
            throw std::invalid_argument("missing resolver ring allocation");
        require_size(table, 0, next * 4);
        auto* const p = table.data();
        if (start)
            std::memmove(p + 4 * cap, p, 4 * start);
        std::memset(p, 0, 4 * start);
        std::memset(p + 4 * (cap + start), 0, 4 * (next - cap - start));
        cap = next;
        put(ring, 4, table_allocation);
        put(ring, 8, cap);
    }
    const auto head = (start - 1) & (cap - 1);
    auto slot = get(table, 4 * head);
    if (!slot) {
        if (!allocation)
            throw std::invalid_argument("missing resolver slot allocation");
        slot = allocation;
        put(table, 4 * head, slot);
    }
    put(ring, 12, head);
    put(ring, 16, n + 1);
    return slot;
}
} // namespace fc::resolver_image
