// Standalone geometric inputs for replay_antiaim_geometry.py.
#include "fc/client_capsule_geometry.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
using Vec = std::array<float, 3>;
using Result = fc::ClientCapsuleResult;

fc::PointScalarBits3 words(Vec v) {
    return std::bit_cast<fc::PointScalarBits3>(v);
}

Vec rotate(Vec v, int axis) {
    if (axis == 1)
        return {v[2], v[0], v[1]};
    if (axis == 2)
        return {v[1], v[2], v[0]};
    return v;
}

void emit(const char* tag, Vec from, Vec step, Vec a, Vec b, float radius) {
    const auto start = words(from), delta = words(step);
    const auto lower = words(a), upper = words(b);
    const std::array<U, 6> ends{lower[0], lower[1], lower[2], upper[0], upper[1], upper[2]};
    const auto r = std::bit_cast<U>(radius);
    for (U seed : {0u, 1u}) {
        Result result{};
        // Compare both the ordinary fraction-one seed and distinguishable
        // bytes in every lane, including the padding and final flag.
        if (seed == 0) {
            result[2] = 0x80;
            result[3] = 0x3F;
        } else {
            for (std::size_t i = 0; i < result.size(); ++i)
                result[i] = static_cast<std::uint8_t>(0xA1u + i);
        }
        fc::trace_client_capsule_ordinary(result, start, delta, ends, r);
        std::printf("%s %u", tag, seed);
        for (auto v : start)
            std::printf(" %u", v);
        for (auto v : delta)
            std::printf(" %u", v);
        for (auto v : ends)
            std::printf(" %u", v);
        std::printf(" %u | ", r);
        for (auto byte : result)
            std::printf("%02X", static_cast<unsigned>(byte));
        std::putchar('\n');
    }
}

void grid() {
    // Includes the exact tangencies omitted from the analytic cross-section test.
    for (int axis = 0; axis < 3; ++axis)
        for (float radius : {0.5f, 1.f, 2.f})
            for (float y : {-2.75f, -1.25f, -.75f, 0.f, .75f, 1.25f, 2.75f})
                for (float z : {-5.f, -3.f, -2.5f, -1.f, 0.f, 1.f, 2.5f, 3.f, 5.f})
                    emit("grid", rotate({-6, y, z}, axis), rotate({10, 0, 0}, axis),
                         rotate({0, 0, -2}, axis), rotate({0, 0, 2}, axis), radius);
}

void boundaries() {
    constexpr Vec x{10, 0, 0}, p{5, 0, 0};
    for (float r : {-1.f, -0.f, 0.f, .000001f, std::nextafter(.00001f, 0.f), .00001f,
                    std::nextafter(.00001f, 1.f), 1.f})
        emit("radius", {}, x, p, p, r);
    for (float length : {0.f, std::nextafter(.001f, 0.f), .001f, std::nextafter(.001f, 1.f)}) {
        emit("axis", {}, x, p, {5, length, 0}, 1);
        emit("axis", {}, x, p, {5, 0, length}, 1);
    }
    for (float distance :
         {0.f, .0001f, std::nextafter(.01f, 0.f), .01f, std::nextafter(.01f, 1.f), .1f}) {
        for (float offset : {0.f, .4f, 1.25f}) {
            emit("short", {5, offset, 0}, {distance, 0, 0}, {}, x, .25f);
            emit("short", {6, offset, 0}, {0, 0, distance}, {1, 0, 0}, {11, 0, 0}, .25f);
        }
    }
    for (int axis = 0; axis < 3; ++axis) {
        const auto end = rotate(x, axis);
        emit("short", {}, {}, {}, end, 1);
        emit("short", rotate({-.5f, 0, 0}, axis), {}, {}, end, 1);
        emit("short", rotate({10.5f, 0, 0}, axis), {}, {}, end, 1);
    }
    for (float y : {-1.f, 0.f, std::nextafter(1.f, 0.f), 1.f, std::nextafter(1.f, 2.f)}) {
        emit("contact", {0, y, 0}, x, p, p, 1);
        emit("contact", {0, y, 0}, x, {5, 0, -2}, {5, 0, 2}, 1);
        emit("contact", {0, y, 0}, x, p, {7, 0, 0}, 1);
        emit("contact", {0, y, 0}, x, {7, 0, 0}, p, 1);
    }
    for (float x0 : {-20.f, 0.f, 4.f, 5.f, 5.5f, 6.f, 7.f}) {
        emit("sphere", {x0, 0, 0}, x, p, p, 1);
        emit("sphere", {x0, 0, 0}, {}, p, p, 1);
    }
    for (float x0 : {-.5f, 0.f, 2.f, 4.f, 4.5f})
        for (float y : {0.f, .25f})
            for (float dx : {-1.f, 1.f})
                emit("parallel", {x0, y, 0}, {dx, 0, 0}, {}, {4, 0, 0}, 1);
}

void oblique() {
    // Opposite approaches to a lifted midpoint and several transverse paths.
    constexpr Vec a{4, 10, 2}, b{6, 14, 8};
    for (float radius : {.25f, 1.f, 4.f, 8.f}) {
        const float span = std::sqrt(56.f) + 2.01f * radius;
        for (auto axis : {Vec{.6f, .8f, 0}, Vec{-.8f, .6f, 0}, Vec{0, 0, 1}}) {
            for (float sign : {-1.f, 1.f}) {
                const Vec d{sign * span * axis[0], sign * span * axis[1], sign * span * axis[2]};
                for (float z : {0.f, 2.f, 4.25f, 12.f}) {
                    const Vec start{5 - d[0], 12 - d[1], (5 + z) - d[2]};
                    emit("oblique", start, d, a, b, radius);
                }
            }
        }
    }
}
} // namespace

int main() {
    _mm_setcsr(0x1F80);
    grid();
    boundaries();
    oblique();
}
