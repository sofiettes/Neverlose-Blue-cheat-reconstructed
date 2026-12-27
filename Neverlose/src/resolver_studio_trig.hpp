#pragma once

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>

namespace fc::resolver_studio_math {
namespace trig {
using U = std::uint32_t;

inline U bits(float x) {
    return std::bit_cast<U>(x);
}

inline float value(U x) {
    return std::bit_cast<float>(x);
}

struct Split {
    float hi, lo;
};

struct Center {
    float x, cosine;
    Split for_acos, for_asin;
};

// 10AFF3DE and 10AFF7BF. Each exponent bin has 64 centers. Both
// tables split asin(center) into a coarse value and its signed residual.
inline const Center& center(float x) {
    static const auto table = [] {
        std::array<Center, 256> result{};
        for (U i = 0; i < result.size(); ++i) {
            const float c = value(0x3D810000 + (i << 17));
            const double arc = std::asin(static_cast<double>(c));
            const auto split = [arc](U mask) {
                const float hi = value(bits(static_cast<float>(arc)) & ~mask);
                return Split{hi, static_cast<float>(arc - hi)};
            };
            result[i] = {c, static_cast<float>(std::sqrt(1.0 - static_cast<double>(c) * c)), split(31),
                         split(15)};
        }
        return result;
    }();
    return table.at((bits(x) - 0x3D800000u) >> 17);
}

constexpr float third = 1.0f / 6.0f, fifth = 3.0f / 40.0f, seventh = 5.0f / 112.0f;
constexpr Split half_pi{std::numbers::pi_v<float> / 2, -4.371138828673793e-8f};
constexpr Split half_pi_c{1.5707964897155762f, -1.6292068494294654e-7f};

struct Difference {
    const Center& c;
    float linear, cubic;
};

// For central arguments the residual angle is the difference of two
// arcsines. The quotient avoids cancellation in its linear term.
inline Difference central(float x) {
    const auto& c = center(x);
    const float a = x * c.cosine, b = c.x * std::sqrt(1.0f - x * x);
    const float d = a - b;
    return {c, (x - c.x) * (x + c.x) / (a + b), (third * d) * (d * d)};
}

// The high range reduces through sqrt(1-x*x). Keep the split product
// in the linear correction even when the root used a single subtraction.
inline Difference high(float x, bool acos) {
    const float hi = value(bits(x) & ~0xFFFu), lo = x - hi;
    const float head = 1.0f - hi * hi, tail = (x + hi) * lo;
    const float root = std::sqrt(acos ? head - tail : 1.0f - x * x);
    const auto& c = center(root);
    const float p = root * c.cosine;
    const float d = (hi * c.x - p) + lo * c.x;
    return {c, ((head - c.x * c.x) - tail) / ((p + p) + d), (-third * d) * (d * d)};
}

// Subtract a small correction from a split angle.
inline float subtract(Split base, float linear, float cubic) {
    const float h = linear - base.hi;
    const float r = linear - (base.hi + h);
    return ((base.lo - cubic) - r) - h;
}
} // namespace trig

// 10AFF392. Spherical interpolation can also supply negative products
// for bones with fixed alignment.
inline float studio_acos(float argument) {
    using namespace trig;
    const float x = std::abs(argument);
    const bool negative = argument < 0;
    if (x < 0.0625f) {
        const float sq = argument * argument;
        const float h = argument - half_pi_c.hi;
        const float r = argument - (half_pi_c.hi + h);
        if (x < 0x1p-16f)
            return (half_pi_c.lo - r) - h;
        const float t = (-third * argument) * sq + half_pi_c.lo;
        return (((sq * sq) * (-fifth * argument) + t) - r) - h;
    }
    if (bits(x) < 0x3F5DB3D7u) {
        const auto [c, linear, cubic] = central(x);
        const auto [hi, lo] = c.for_acos;
        const float a = half_pi_c.hi - (negative ? -hi : hi);
        const float b = half_pi_c.lo - (negative ? -lo : lo);
        const float y = negative ? -linear : linear;
        const float h = a - y, r = y - (a - h);
        return (((negative ? cubic : -cubic) + b) - r) + h;
    }
    if (bits(x) < 0x3F7E0000u) {
        const auto [c, linear, cubic] = high(x, true);
        auto [hi, lo] = c.for_acos;
        if (negative) {
            hi -= 2 * half_pi.hi;
            lo -= 2 * half_pi.lo;
        }
        const float angle = ((cubic + lo) + linear) + hi;
        return negative ? -angle : angle;
    }
    if (x < 1) {
        const float sq = 0.5f - 0.5f * x;
        const float root = std::sqrt(sq), hi = value(bits(root) & ~0xFFFu);
        const float lo = root - hi;
        const float rem = ((sq - hi * hi) - lo * ((root + root) - lo)) / root;
        const float poly = ((-third - fifth * sq) - seventh * (sq * sq)) * sq;
        const float t = root + root;
        const float delta = ((poly * t + (negative ? 2 * half_pi.lo : 0)) - rem) - t;
        return negative ? 2 * half_pi.hi + delta : -delta;
    }
    if (x == 1)
        return negative ? 2 * half_pi.hi : 0;
    return std::acos(argument);
}

// 10AFF76F. The quaternion scaling path supplies lengths in [0,1].
inline float studio_asin(float x) {
    using namespace trig;
    if (!(x >= 0 && x <= 1))
        return std::asin(x);
    if (x < 0x1p-16f)
        return x;
    if (x < 0.0625f) {
        const float sq = x * x, quad = sq * sq;
        return ((quad * (x * fifth) + (x * third) * sq) + (x * seventh) * (sq * quad)) + x;
    }
    if (bits(x) <= 0x3F5DB3D7u) {
        const auto [c, linear, cubic] = central(x);
        return (linear + (cubic + c.for_asin.lo)) + c.for_asin.hi;
    }
    if (bits(x) < 0x3F7F0000u) {
        const auto [c, linear, cubic] = high(x, false);
        const Split base{half_pi.hi - c.for_asin.hi, half_pi.lo - c.for_asin.lo};
        return subtract(base, linear, cubic);
    }
    if (x == 1)
        return half_pi.hi;
    const float r = std::sqrt(1.0f - x * x);
    const float xh = value(bits(x) & ~0xFFFu), xl = x - xh;
    const float rh = value(bits(r) & ~0xFFFu), dl = rh - r;
    const float error = (((1.0f - xh * xh) - (xh + xh) * xl) - rh * rh) - xl * xl;
    const float tail = (error + (r + r + dl) * dl) / (r + r);
    const float sq = r * r;
    const float poly = ((r * third) * sq + (r * fifth) * (sq * sq));
    return subtract({half_pi.hi, (half_pi.lo - poly) - tail}, r, 0);
}

// 101A3F80 -> 10B018EE. The resolver uses small angles. Reduce to the
// nearest multiple of pi/32 and retain separate high and low products.
inline float studio_sin(float x) {
    if (!(std::abs(x) <= 4.0f) || x == 0)
        return std::sin(x);
    static const auto circle = [] {
        std::array<std::array<double, 2>, 64> values{};
        for (unsigned i = 0; i < 64; ++i) {
            const double angle = (i % 16) * (std::numbers::pi / 32);
            const double s = std::sin(angle), c = std::cos(angle);
            switch (i / 16) {
                case 0:
                    values[i] = {s, c};
                    break;
                case 1:
                    values[i] = {c, -s};
                    break;
                case 2:
                    values[i] = {-s, -c};
                    break;
                default:
                    values[i] = {-c, s};
                    break;
            }
        }
        return values;
    }();
    const float scaled = x * (32.0f / std::numbers::pi_v<float>);
    const float rounded = (scaled + 12582912.0f) - 12582912.0f;
    const auto [s, c] = circle[static_cast<int>(rounded) & 63];
    const double d = x - rounded * 0x1.921fb54444000p-4;
    const double small = d + rounded * 0x1.2e7b9676733afp-44;
    const double sq = d * d, quad = sq * sq;
    const double cosine = (1.0 - 0.5 * sq) + (1.0 / 24) * quad;
    const double sine = (1.0 - (1.0 / 6) * sq) + (1.0 / 120) * quad;
    return static_cast<float>(s * cosine + (small * c) * sine);
}
} // namespace fc::resolver_studio_math
