#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>

namespace fc::resolver_image {

using Word = std::uint32_t;
using Image = std::span<std::byte>;
using View = std::span<const std::byte>;

static_assert(sizeof(float) == 4 && std::endian::native == std::endian::little);

// Host remainder for the ordinary numerical projection, with the original
// non-finite fallback, FSTP32 narrowing and inclusive +/-180 endpoints.
inline float normalize(float angle) {
    if (!std::isfinite(angle))
        angle = 0.0f;
    float r = static_cast<float>(std::fmod(static_cast<double>(angle), 360.0));
    if (r > 180.0f)
        r -= 360.0f;
    if (r < -180.0f)
        r += 360.0f;
    return r;
}

inline void require_size(View image, std::size_t offset, std::size_t bytes) {
    if (offset > image.size() || bytes > image.size() - offset)
        throw std::out_of_range("resolver pose image too short");
}

inline void store(Image image, std::size_t offset, const void* data, std::size_t bytes) {
    require_size(image, offset, bytes);
    std::memcpy(image.data() + offset, data, bytes);
}

inline void put(Image image, std::size_t offset, Word value) {
    store(image, offset, &value, sizeof(value));
}

inline Word get(View image, std::size_t offset) {
    require_size(image, offset, sizeof(Word));
    Word value;
    std::memcpy(&value, image.data() + offset, sizeof(value));
    return value;
}

inline void mark(Image image, std::size_t offset, bool value) {
    require_size(image, offset, 1);
    image[offset] = value ? std::byte{1} : std::byte{0};
}

// Indexed by the later selector. The side jobs are issued in reverse order.
inline constexpr std::array<Word, 5> jobs{0x1080, 0x1278, 0x117C, 0x1374, 0x1470};
inline constexpr std::array<Word, 5> banks{0x1570, 0x2D70, 0x4570, 0x5D70, 0x7570};
inline constexpr std::array<Word, 5> entry_banks{0xC0, 0x30C0, 0x18C0, 0x48C0, 0x60C0};

} // namespace fc::resolver_image
