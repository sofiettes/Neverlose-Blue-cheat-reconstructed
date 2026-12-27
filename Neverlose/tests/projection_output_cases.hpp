#pragma once

#include <array>
#include <bit>
#include <cstdint>

// Shared finite inputs for two independent implementations of the core.
// One ordinary output row starts at (0,0,20). The reference row is masked.
namespace projection_output {
using Triple = std::array<float, 3>;
using Words = std::array<std::uint32_t, 3>;

struct Example {
    Triple angles, reference, eye;
    float height;
    bool admitted;
    Words expected;
};

constexpr float from_word(std::uint32_t word) {
    return std::bit_cast<float>(word);
}

inline constexpr Triple eye{0, 0, 64};
inline constexpr Words unchanged{0, 0, 0x41A00000u};
inline constexpr Example examples[]{
    // The dot products straddle three. Lowering the height by one unit
    // permits the sub-tolerance horizontal components to reach the row.
    {{0, 45, 30}, {-6, -6, 58}, eye, 62, false, unchanged},
    {{0, 45, 30}, {-6, -6, 58}, eye, 61, true, {0xB5800000u, 0x35800000u, 0x41980000u}},
    {{5, 14, 5}, {-9, -5, 61}, eye, 65, false, unchanged},
    {{5, 14, 5}, {-9, -5, 61}, eye, 64, true, {0, 0, 0x41980000u}},
    {{0, 45, 30}, {0, 0, 64}, {6, 6, 58}, 68, false, unchanged},
    {{0, 45, 30}, {0, 0, 64}, {6, 6, 58}, 67, true, {0x359CC470u, 0xB5A00000u, 0x41980000u}},

    // Equal dot products, probes around the component tolerance.
    {{}, {0, from_word(0x40401060u), 64}, eye, 72, false, unchanged},
    {{}, {0, from_word(0x40401061u), 64}, eye, 72, false, unchanged},
    {{}, {0, from_word(0x40401062u), 64}, eye, 72, true, {0, 0xBA831800u, 0x41A00000u}},
    {{}, {0, 5, 64}, eye, 72, true, {0, 0xC0000001u, 0x41A00000u}},
    {{}, {14, 0, 64}, eye, 72, true, {0xC03FFFFCu, 0, 0x41A00000u}},

    // Projection skipped. Vary only Z by one ULP on either side of
    // the two examples at the squared distance limit.
    {{}, {29, 2, from_word(0x42B7E577u)}, eye, 72, true, {0xC1903563u, 0xBF9F206Du, 0xC07CAEE0u}},
    {{}, {29, 2, from_word(0x42B7E578u)}, eye, 72, false, unchanged},
    {{}, {29, 2, from_word(0x42B7E579u)}, eye, 72, false, unchanged},
    {{}, {37, 2, from_word(0x42A5BEAAu)}, eye, 72, true, {0xC1D020D7u, 0xBFB400BAu, 0x40A41560u}},
    {{}, {37, 2, from_word(0x42A5BEABu)}, eye, 72, true, {0xC1D020D7u, 0xBFB400BAu, 0x40A41550u}},
    {{}, {37, 2, from_word(0x42A5BEACu)}, eye, 72, false, unchanged},
};
} // namespace projection_output
