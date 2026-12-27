#include "fc/resolver_world.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <initializer_list>
#include <iostream>

namespace {
using V = fc::ResolverHullVector;
using Sides = std::array<fc::ResolverWorldPlane, 6>;

struct Shape {
    bool packed;
    fc::ResolverWorldBox box;
    Sides sides{};

    Shape(bool pack, V lo, V hi, int base = 1) : packed(pack), box{lo, hi, {}} {
        for (int i = 0; i < 6; ++i) {
            const int axis = i % 3;
            auto& side = sides[i];
            side.normal[axis] = i < 3 ? -1.f : 1.f;
            side.distance = i < 3 ? -lo[axis] : hi[axis];
            side.surface = box.surfaces[i] = static_cast<std::int16_t>(base + i);
        }
    }
};

void scalar(float f) {
    std::cout << ' ' << std::bit_cast<std::uint32_t>(f);
}

void vector_words(V v) {
    for (float f : v)
        scalar(f);
}

void emit(const char* label, V start, V end, float extent, std::initializer_list<Shape> shapes) {
    std::cout << label;
    vector_words(start);
    vector_words(end);
    scalar(extent);
    std::cout << ' ' << shapes.size();
    std::array<fc::ResolverWorldBrush, 2> brushes{};
    std::size_t n = 0;
    for (const auto& shape : shapes) {
        auto& brush = brushes.at(n++);
        brush.contents = 1;
        std::cout << ' ' << shape.packed;
        if (shape.packed) {
            brush.shape = shape.box;
            vector_words(shape.box.mins);
            vector_words(shape.box.maxs);
            for (auto surface : shape.box.surfaces)
                std::cout << ' ' << surface;
        } else {
            brush.shape = std::span<const fc::ResolverWorldPlane>{shape.sides};
            for (const auto& side : shape.sides) {
                vector_words(side.normal);
                scalar(side.distance);
                std::cout << ' ' << side.surface;
            }
        }
    }
    fc::ResolverBrushWorld world({brushes.data(), n}, {});
    const V lo{-extent, -extent, -extent}, hi{extent, extent, extent};
    const auto hit = world.sweep_virtual14({0, 0, start, end, lo, hi});
    scalar(hit.fraction);
    vector_words(hit.normal);
    vector_words(hit.end);
    std::cout << ' ' << hit.start_solid << ' ' << hit.all_solid << ' ' << hit.surface << '\n';
}

void vertical(bool packed, float extent) {
    const float top = extent == 2.f ? 68.f : 64.f;
    for (float z :
         {45.f, 46.f, 46.015625f, 46.03125f, 46.0625f, 48.f, 54.25f, top - 0.125f, top, top + 0.125f}) {
        Shape slab(packed, {-40, -40, z + extent}, {40, 40, 100});
        emit("vertical", {12, -9, 46}, {12, -9, top}, extent, {slab});
    }
    for (float length : {0.5f, 2.5f, 5.f}) {
        const float x = 0.6f * length + extent;
        Shape wall(packed, {x, -24, 0}, {24, 24, 96});
        emit("history", {0, 0, 52}, {3, 4, 52}, extent, {wall});
    }
}

void crossings(bool packed, float extent) {
    Shape box(packed, {-12, -12, -12}, {12, 12, 12}, -14);
    for (int axis = 0; axis < 3; ++axis) {
        for (float sign : {-1.f, 1.f}) {
            V from{}, to{};
            from[axis] = sign * 36.5f;
            to[axis] = -sign * 32.f;
            emit("faces", from, to, extent, {box});
            emit("escape", {}, to, extent, {box});
            from[(axis + 1) % 3] = to[(axis + 1) % 3] = 12.f + extent;
            emit("tangent", from, to, extent, {box});
            from[(axis + 1) % 3] = to[(axis + 1) % 3] = 12.25f + extent;
            emit("miss", from, to, extent, {box});
        }
    }
    emit("inside", {1, 2, 3}, {4, 5, 6}, extent, {box});
    emit("tie", {-30, -30, -30}, {10, 10, 10}, extent, {box});
    emit("tie", {30, 30, 30}, {-10, -10, -10}, extent, {box});
    emit("miss", {-60, 0, 0}, {0, 60, 0}, extent, {box});
}

void ordered(bool first, bool second) {
    const Shape wall(first, {7, -16, -16}, {14, 16, 16});
    const V end{20, 0, 0};
    for (float x : {6.f, 7.f, 8.f}) {
        const Shape next(second, {x, -16, -16}, {15, 16, 16}, 11);
        emit("ordered", {}, end, 2, {wall, next});
    }
    const Shape escape(second, {-8, -16, -16}, {6, 16, 16}, 11);
    emit("ordered", {}, end, 2, {wall, escape});
    emit("ordered", {}, end, 2, {escape, wall});
}
} // namespace

int main() {
    for (bool packed : {false, true}) {
        for (float extent : {2.f, 8.f}) {
            vertical(packed, extent);
            crossings(packed, extent);
        }
        for (bool second : {false, true})
            ordered(packed, second);
    }
    for (float extent : {2.f, 8.f}) {
        for (float x : {-10.f, 0.f, 10.f}) {
            Shape slope(false, {-64, -64, 0}, {64, 64, 128});
            slope.sides[2] = {{0.6f, 0.f, -0.8f}, -48.f, 13};
            emit("slope", {x, 0, 46}, {x, 0, 68}, extent, {slope});
        }
    }
}
