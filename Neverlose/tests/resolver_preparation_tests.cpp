#include "fc/resolver_preparation.hpp"
#include "projection_output_cases.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <xmmintrin.h>

namespace {
using Word = std::uint32_t;
using Vec = std::array<float, 3>;
using Data = std::vector<std::byte>;
using Result = fc::ResolverPreparationResult;
constexpr Word source = 0xC0, output = 0x78C0, stride = 0x1800;
unsigned checks{};

void check(bool pass, const char* text) {
    if (!pass)
        throw std::runtime_error(text);
    ++checks;
}

template <class T> void write(Data& v, Word at, T value) {
    if (at + sizeof(value) > v.size())
        throw std::out_of_range("preparation fixture");
    std::memcpy(v.data() + at, &value, sizeof(value));
}

template <class T = Word> T read(const Data& v, Word at) {
    T value;
    if (at + sizeof(value) > v.size())
        throw std::out_of_range("preparation fixture");
    std::memcpy(&value, v.data() + at, sizeof(value));
    return value;
}

struct Fixture {
    Data studio = Data(0x1400), entry = Data(0xF0C0), context = Data(0xF44);
    Data record = Data(0x100), history = Data(3 * 0x38);
    std::array<Word, 8> masks{0x100, 0x100, 0x100, 0x100, 0x100, 0x100, 0x100, 0x100};
    std::array<std::int32_t, 8> parents{1, -1, 5, 7, -1, 4, -1, 6};
    fc::ResolverPreparationInputs in{{{studio}, masks, parents}, {}};

    Fixture() {
        write(studio, 0x9C, 8u);
        write(studio, 0xA0, 0x200u);
        write(studio, 0x16C, 0xE00u);
        write(studio, 0xE00, std::array<std::uint8_t, 8>{2, 3, 4, 0, 5, 6, 1, 7});
        constexpr std::array names{"Head_0", "spine_3", "ankle_L", "ankle_R",
                                   "elbow",  "hip",     "knee",    "wrist"};
        for (Word i = 0; i < names.size(); ++i) {
            const auto offset = 0x200u + i * 0xD8u;
            write(studio, offset, 0x1000u + i * 16u - offset);
            std::memcpy(studio.data() + 0x1000u + i * 16u, names[i], std::strlen(names[i]) + 1);
        }
        write(entry, 0x3C, 3u);
        write(entry, 0x38, 72.0f);
        write(entry, 0xB4, 0xFFFFFFFFu);
        in.actor.active = true;
        in.actor.view_height = 64;
        in.clock_tick = 64;
        in.interval = 1.0f / 64;
        for (Word i = 0; i < 5; ++i) {
            for (Word j = 0; j < 8; ++j)
                position(j, {0, 0, 0}, i);
            position(0, {0, 0, 70.0f + i}, i);
            position(1, {0, 0, 40}, i);
        }
        std::fill(entry.begin() + output, entry.end(), std::byte{0xCC});
    }

    void position(Word bone, Vec p, Word bank = 0) {
        const auto row = source + bank * stride + bone * 48;
        write(entry, row, std::array<float, 12>{1, 0, 0, p[0], 0, 1, 0, p[1], 0, 0, 1, p[2]});
    }

    float axis(Word bone, Word component = 2, Word bank = 0) const {
        return read<float>(entry, output + bank * stride + bone * 48 + component * 16 + 12);
    }

    Result prepare() { return fc::prepare_resolver_entry_ordinary(entry, in); }

    void use_context() {
        write(context, 0x4C, 100u);
        write(context, 0xD0C, 1u);
        in.context = fc::ResolverPreparationContext{context, record, history, 99, 2, 102, {}, 2, false};
        for (Word i = 0; i < 3; ++i) {
            const auto at = i * 0x38;
            history[at + 1] = std::byte{1};
            write(history, at + 0x30, 1.0f);
            write(history, at + 0x34, 69.0f + i);
        }
    }
};

void banks_and_masks() {
    for (Word combination = 0; combination < 8; ++combination) {
        Fixture f;
        write(f.entry, 0xB0, combination << 5);
        const auto original = f.entry;
        check(f.prepare() == Result::actor, "actor fallback");
        check(read(f.entry, 0xB4) == 0, "fallback cache marker");
        check(
            std::equal(original.begin() + source, original.begin() + output, f.entry.begin() + source),
            "unchanged primary banks");
        for (Word bank = 0; bank < 5; ++bank) {
            const bool enabled = bank == 0 || (bank <= 2 && (combination & 1u)) ||
                                 (bank == 3 && (combination & 5u) == 5u) ||
                                 (bank == 4 && (combination & 2u));
            const auto at = output + bank * stride;
            check(read(f.entry, at + 8 * 48) == 0xCCCCCCCCu, "copy must stop after the model count");
            if (enabled) {
                check(f.axis(0, 2, bank) == 68 && f.axis(1, 2, bank) == 38.0f - bank,
                      "independent bank correction");
                check(read<float>(f.entry, at) == 1, "preserved basis");
            } else
                check(read(f.entry, at) == 0xCCCCCCCCu, "disabled bank untouched");
        }
        check(f.prepare() == Result::unchanged, "already prepared");
    }
    {
        Fixture f;
        f.in.model.model.studio = {};
        write(f.entry, source + stride - 4, 99u);
        check(f.prepare() == Result::actor && read(f.entry, output + stride - 4) == 99u,
              "null model copies a whole primary bank");
    }
    {
        Fixture f;
        write(f.entry, 0xB4, 0x7FFFFFFFu);
        check(f.prepare() == Result::unchanged, "shot sentinel");
        f.in.suppressed = true;
        check(fc::prepare_resolver_entry_ordinary({}, f.in) == Result::unchanged, "suppression first");
    }
    {
        Fixture f;
        f.masks[0] = 0x80000;
        f.masks[1] = 0x40000;
        f.masks[2] = 0;
        check(f.prepare() == Result::actor && f.axis(0) == 70 && f.axis(1) == 38 && f.axis(2) == 0,
              "masked reference still determines adjustment");
    }
}

void state_and_geometry() {
    {
        Fixture f;
        f.position(0, {0, 5, 62});
        f.prepare();
        check(f.axis(0, 1) == std::nextafter(3.0f, 0.0f), "lateral limit retains epsilon");
    }
    {
        Fixture f;
        f.position(0, {20, 0, 62});
        f.prepare();
        check(f.axis(0, 0) == 11, "horizontal distance cap");
    }
    {
        Fixture f;
        f.position(0, {0, 0, 98});
        f.prepare();
        check(f.axis(0) == 98 && f.axis(1) == 40, "squared distance exactly 900");
    }
    {
        Fixture f;
        write(f.entry, 0x38, 16.0f);
        f.position(0, {0, 0, 10});
        f.in.actor.previous_height = 8;
        f.in.actor_time = 0.125f;
        f.prepare();
        check(f.axis(0) == 9 && f.axis(1) == 39, "explicit time and height interpolation");
    }
    {
        Fixture f;
        f.in.actor.local = true;
        f.in.actor.local_angles = {0, 90, 0};
        f.position(0, {5, 0, 62});
        f.prepare();
        check(std::abs(f.axis(0, 0) - 3.0f) < 0.00001f, "local alternative orientation");
    }
    {
        Fixture f;
        f.use_context();
        write(f.context, 0xD0C, 0u);
        write(f.context, 0xB0, 1u);
        write(f.context, 0xB4, 1.0f);
        write(f.context, 0xB8, 67.0f);
        write(f.record, 0x38, 1u);
        check(f.prepare() == Result::actor && f.axis(0) == 63, "newest context height override");
        check(std::abs(f.axis(1) - (40.0f - (33.0f * (1.0f / 70.0f)) * 7.0f)) < 0.00001f,
              "grounded weighting uses z after the full correction");
    }
}

void history() {
    {
        Fixture f;
        f.use_context();
        f.in.actor_time = 10.0f;
        check(f.prepare() == Result::history && f.axis(0) == 66, "signed floor and inner clock");
        check(read(f.entry, 0xB4) == 102 && read(f.entry, 0xB8) == 100, "history cache keys");
        check(f.prepare() == Result::unchanged, "history cache hit");
        write(f.context, 0x4C, 101u);
        check(f.prepare() == Result::history && f.axis(0) == 65, "context tick invalidates cache");
    }
    for (const bool override_value : {false, true}) {
        Fixture f;
        f.use_context();
        f.in.context->index_override = override_value;
        f.in.context->local_index = 9;
        check(f.prepare() == Result::history && f.axis(0) == (override_value ? 66.0f : 65.0f),
              "feedback index override");
    }
    {
        Fixture f;
        f.use_context();
        f.in.context->floor_tick = 120;
        f.history[2 * 0x38 + 1] = std::byte{};
        f.history[0x38 + 1] = std::byte{};
        check(f.prepare() == Result::history && f.axis(0) == 65, "clamped reverse history walk");
    }
    {
        Fixture f;
        f.use_context();
        f.in.context->use_entry_height = true;
        write(f.history, 0x38 + 0x20, 61.0f);
        write(f.history, 0x38 + 0xC, 4.0f);
        check(f.prepare() == Result::history && f.axis(0) == 61, "entry height change starts now");
    }
}

void projection_output_rows() {
    for (const auto& row : projection_output::examples) {
        Fixture f;
        f.in.actor.angles = row.angles;
        f.in.actor.view_height = row.eye[2];
        write(f.entry, 0, Vec{row.eye[0], row.eye[1], 0});
        write(f.entry, 0x38, row.height);
        f.position(0, row.reference);
        f.position(1, {0, 0, 20});
        f.masks.fill(0x80u);
        f.masks[1] = 0x100u;
        const Data before(f.entry.begin() + source, f.entry.begin() + source + 8 * 48);
        Data expected = before;
        for (Word i = 0; i < 3; ++i)
            write(expected, 48 + 12 + 16 * i, row.expected[i]);
        check(f.prepare() == Result::actor, "projection output uses the actor state");
        check(std::equal(before.begin(), before.end(), f.entry.begin() + source),
              "source bank preserved");
        check(std::equal(expected.begin(), expected.end(), f.entry.begin() + output),
              "only the ordinary selected translation can change");
    }
}

void weighting_boundaries() {
    {
        Fixture f;
        f.in.actor.flags = 1;
        f.position(2, {0, 0, 70});
        f.position(3, {0, 0, 72});
        f.position(4, {0, 0, 71});
        f.position(5, {0, 0, 72});
        f.position(6, {0, 0, 73});
        check(f.prepare() == Result::actor, "equal head and lower ankle");
        check(f.axis(4) == 71, "displaced height below the step keeps the original row");
        check(f.axis(5) == 70, "displaced height at the step takes full weight");
        check(f.axis(6) == 71, "displaced height above the step takes full weight");
    }
    {
        Fixture f;
        f.in.actor.flags = 1;
        f.position(0, {0, 0, 67});
        f.position(1, {0, 0, 10});
        write(f.entry, 0x38, 70.0f);
        check(f.prepare() == Result::actor, "one unit of vertical correction");
        check(f.axis(0) == 66, "head below the spine takes full correction");
        // Moved height 9, lower ankle 0, head 67. Direct division differs by one ULP.
        check(std::bit_cast<Word>(f.axis(1)) == 0x411DD9CBu,
              "rounded reciprocal before multiplication");
    }
}

void distinct_chain_targets() {
    constexpr std::array<Vec, 2> targets{Vec{-2, 1, 1}, Vec{3, -1, 2}};
    for (bool reverse : {false, true}) {
        Fixture f;
        f.in.actor.flags = 1;
        write(f.studio, 0x11C, 2u);
        write(f.studio, 0x120, 0xB00u);
        for (Word side = 0; side < 2; ++side) {
            const Word chain = 0xB00 + (reverse ? 1 - side : side) * 16;
            const Word links = 0xC00 + side * 0x60;
            write(f.studio, chain + 0xC, links - chain);
            write(f.studio, links, 4 + side * 2);
            write(f.studio, links + 0x1C, 5 + side * 2);
            write(f.studio, links + 0x38, 2 + side);
            const auto [x, y, z] = targets[side];
            f.position(2 + side, targets[side]);
            f.position(4 + side * 2, {x, y, z + 40});
            f.position(5 + side * 2, {x + 5, y, z + 20});
        }
        check(f.prepare() == Result::actor, "distinct ankle targets");
        for (Word side = 0; side < 2; ++side) {
            for (Word axis = 0; axis < 3; ++axis)
                check(f.axis(2 + side, axis) == targets[side][axis],
                      "each tip retains its own original target");
            check(read<float>(f.entry, output + (4 + side * 2) * 48) < 0.5f,
                  "each chain recomputes its basis");
        }
    }
}

void hierarchy_and_chains() {
    Fixture f;
    const auto bones = fc::resolver_correction_bones_ordinary(f.in.model);
    check(bones.active && bones.head == 0 && bones.spine == 1 &&
              bones.ankles == std::array<std::int32_t, 2>{2, 3},
          "model bone names");
    check(bones.weighted[0] == 0xFE, "spine itself remains weighted, descendants do not");
    {
        Fixture repeated;
        std::memcpy(repeated.studio.data() + 0x1050, "HEAD_0", 7);
        const auto result = fc::resolver_correction_bones_ordinary(repeated.in.model);
        check(result.head == 0, "binary search returns middle match before later duplicate");
    }
    write(f.studio, 0x11C, 2u);
    write(f.studio, 0x120, 0xB00u);
    f.in.actor.flags = 1;
    for (Word side = 0; side < 2; ++side) {
        const auto chain = 0xB00 + side * 16;
        const auto links = 0xC00 + side * 0x60;
        write(f.studio, chain + 0xC, links - chain);
        write(f.studio, links, 4 + side * 2);
        write(f.studio, links + 0x1C, 5 + side * 2);
        write(f.studio, links + 0x38, 2 + side);
        f.position(4 + side * 2, {0, 0, 40});
        f.position(5 + side * 2, {5, 0, 20});
    }
    check(f.prepare() == Result::actor, "grounded preparation");
    for (Word side = 0; side < 2; ++side) {
        check(f.axis(2 + side) == 0, "preserved ankle target");
        check(read<float>(f.entry, output + (4 + side * 2) * 48) < 0.5f, "chain basis recomputed");
    }
}
} // namespace

int main() {
    _mm_setcsr(0x1F80);
    try {
        banks_and_masks();
        state_and_geometry();
        history();
        hierarchy_and_chains();
        projection_output_rows();
        weighting_boundaries();
        distinct_chain_targets();
        std::cout << checks << " resolver preparation checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "preparation failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
