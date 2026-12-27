#pragma once

#include <array>
#include <cstdint>

namespace fc::detail {

// Seven native switch tables select the same bits. The caller owns the flag
// source, its read order and the meaning of a set bit.
inline constexpr std::array<std::uint8_t, 19> point_selector_masks{1,  0,  0,  4, 2, 2, 2, 16, 16, 16,
                                                                   16, 32, 32, 0, 0, 8, 8, 8,  8};

constexpr std::uint32_t point_selector_mask(std::uint32_t selector) noexcept {
    return selector < point_selector_masks.size() ? point_selector_masks[selector] : 0u;
}

} // namespace fc::detail
