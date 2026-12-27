#include "fc/resolver_replay.hpp"
#include "fc/resolver_preparation.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
#include <xmmintrin.h>

namespace {

using Word = std::uint32_t;
using Vec = std::array<float, 3>;
using Matrix = std::array<float, 12>;
using Pair = fc::ShotPairBits2;
using Image = std::vector<std::byte>;

constexpr Word globals = 0x42200000u;
constexpr Word shot = 0x10000, snapshot = shot + 0xD0, player = 0x20000, box = player + 0x320;
constexpr Word matrices = 0x32000, studio = 0x34000, hitbox = studio + 0x1040;
constexpr Word entry = 0x38000, owner = 0x39000, context = 0x3B000, rows = 0x3D000;
constexpr Word config = 0x40000, arena = 0x70000, target = 64, slot = owner + target * 0x44;
constexpr Word table = 0x424B34F0u + 72 * target;
constexpr Word ring = 0x75000, current = 0x73000, previous = 0x74000;
constexpr Word newest = 0x50000, older = 0x60000;
constexpr std::array<Word, 5> banks{0x78C0, 0xA8C0, 0x90C0, 0xC0C0, 0xD8C0};
unsigned checks{};

void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
    ++checks;
}

Matrix translation(float x, float y = 0, float z = 0) {
    return {1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z};
}

struct Fixture {
    Image local = Image(0x80000);
    Image cells = Image(0x310000);
    std::array<fc::ResolverReplayRegion, 2> regions{{{shot, local}, {globals, cells}}};
    std::array<fc::ResolverReplayInteger, 1> values{{{0x1234, 1}}};
    fc::ResolverReplayStorage memory{regions, true, values, {}, arena, arena + 0x2000};
    const std::array<fc::ShotPairBits3, 1> impacts{std::bit_cast<fc::ShotPairBits3>(Vec{10, 0, 0})};
    fc::ResolverHistoryInput input{shot, player, context, impacts, true};

    std::byte* ptr(Word a, std::size_t n) {
        const auto offset = a >= globals ? a - globals : a - shot;
        auto& image = a >= globals ? cells : local;
        if (offset + n > image.size())
            throw std::out_of_range("bad replay fixture");
        return image.data() + offset;
    }

    template <class T> void put(Word a, T value) { std::memcpy(ptr(a, sizeof(T)), &value, sizeof(T)); }

    template <class T = Word> T get(Word a) {
        T value;
        std::memcpy(&value, ptr(a, sizeof(T)), sizeof(T));
        return value;
    }

    Fixture() {
        put(shot + 0x18, target);
        put(shot + 0x1C, 77u);
        put(shot + 0x20, 151u);
        put(shot + 0xA4, 3u);
        put(shot + 0xC0, 5u);
        put(shot + 0x180, 0x20u);
        put(shot + 0x184, 0x7FFFFFFFu);
        put(snapshot, Vec{8, 0, 0});
        put(snapshot + 0x18, Vec{7, 8, 9});
        put(snapshot + 0x24, Vec{-1, -2, -3});
        put(snapshot + 0x30, Vec{1, 2, 3});
        put(snapshot + 0x70, 90.0f);
        put(snapshot + 0x78, -21.0f);
        put(snapshot + 0x80, 31u);
        put(snapshot + 0x94, 55.0f);
        for (auto offset : banks)
            put(snapshot + offset, translation(10.9375f, 20));
        put(snapshot + banks[2], translation(10.9375f));

        put(0x424B1C98, owner);
        put(slot + 0x20, 0x3A000u);
        put(slot + 0x30, 1u);
        put(0x3A000, 0x3A800u);
        put(0x3A804, 0x3A200u);
        put(0x3A808, 1u);
        put(0x3A200, entry);
        put(entry + 8, 77u);
        put(0x424F639C, config);
        put(0x4223CA04, 0x3A300u);
        put(0x3A300, 41.25f);

        put(0x425006E8, 0x320u);
        put(0x425008D0, 0x9920u);
        put(0x42500658, 0x9924u);
        put(0x424F4B24, 0x138u);
        put(0x424B0010, 0x114u);
        put(0x424F6398, 0x104u);
        put(0x425008C0, 0x200u);
        put(0x42501CAC, 0x2690u);
        put(0x424F4AA8, 0x26A0u);
        put(0x42241C50, 0x3A400u);
        put(0x3A400, 0x12345678u);
        put(0x424F4AE8, 0x2950u);
        put(0x424F4ABC, 0x9FCu);
        put(0x42501CA8, 0x2750u);
        put(0x42501CB0, 0x274Cu);

        put(player + 0x64, target);
        put(player + 0xA0, Vec{100, 101, 102});
        put(player + 0xAC, Vec{100, 101, 102});
        put(player + 0xC4, Vec{10, 20, 30});
        put(player + 0xD0, Vec{10, 20, 30});
        put(player + 0x104, 5u);
        put(player + 0x114, Vec{1, 2, 3});
        put(player + 0x138, Vec{1000, 1001, 1002});
        put(player + 0x200, 66.0f);
        put(player + 0x9920, 0x7FC00120u);
        put(player + 0x9924, 99u);
        put(box + 4, player);
        put(box + 8, Vec{-5, -6, -7});
        put(box + 0x14, Vec{5, 6, 7});
        put(box + 0x22, std::uint8_t{2});
        put(player + 0x2914, matrices);
        put(player + 0x2920, 1u);
        put(player + 0x26A0, matrices);
        put(matrices, translation(500, 600, 700));
        put(player + 0x2950, 0x3A500u);
        put(0x3A500, studio);
        put(player + 0x274C, 1.0f);
        const auto m = std::numeric_limits<float>::max();
        put(player + 0x2970, Vec{m, m, m});
        put(studio + 0x9C, 1u);
        put(studio + 0xA0, 0x200u);
        put(studio + 0xAC, 1u);
        put(studio + 0xB0, 0x1000u);
        put(studio + 0x1004, 1u);
        put(studio + 0x1008, 0x40u);
        put(studio + 0x2B4, 1u);
        put(hitbox + 4, 3u);
        put(hitbox + 8, Vec{-1, -1, -1});
        put(hitbox + 0x14, Vec{1, 1, 1});
        put(table - 0x28, std::uint8_t{1});
        transform(translation(0));
    }

    void transform(Matrix matrix, Word index = 0) {
        put(table, rows);
        put(table + 4, rows + (index + 1) * 64);
        put(rows + index * 64, matrix);
        put(rows + index * 64 + 0x30, hitbox);
    }

    auto run() { return fc::update_resolver_replay_ordinary(input, memory); }

    void records(bool two = true) {
        put(context + 0xA0, 0x3A700u);
        put(0x3A700, context + 0xA0);
        put(context + 0xA4, 0x3A710u);
        put(context + 0xA8, 2u);
        put(context + 0xB0, two ? 2u : 1u);
        put(0x3A710, current);
        put(0x3A714, previous);
        put(shot + 0x2C, 100u);
        put(shot + 0x30, 64u);
        put(shot + 0x90, 99u);
        put(shot + 0x70, 72.0f);
        put(shot + 0x74, 64.0f);
        put(shot + 0x180, 0u);
        put(0x3A320, 1.0f / 64);
        put(0x3A530, 0x3A600u);
        put(0x3A600, 0x100u);
        put(snapshot + 0x38, 72.0f);
        put(snapshot + 0xC0, translation(10.9375f));
        for (auto row : {current, previous}) {
            put(row + 0x44, row == current ? 100u : 99u);
            put(row + 0x74, 1.0f);
            put(row + 0x78, row == current ? 3.25f : 2.0f);
            put(row + 0x90, 72.0f);
            put(row + 0x94, 64.0f);
        }
    }

    void replacements() {
        put(0x424B004C, ring - target * 0x10940u);
        put(ring, 0x3A730u);
        put(0x3A730, ring);
        put(ring + 4, 0x3A740u);
        put(ring + 8, 2u);
        put(ring + 0xC, 3u);
        put(ring + 0x10, 2u);
        put(0x3A744, newest);
        put(0x3A740, older);
        put(shot + 0x2C, 100u);
        put(slot + 8, std::uint8_t{1});
        put(slot + 9, std::uint8_t{1});
        for (auto source : {newest, older}) {
            std::memcpy(ptr(source, 0xF0C0), ptr(snapshot, 0xF0C0), 0xF0C0);
            put(source + 0x84, source == newest ? 100u : 99u);
            put(source + 0x94, source == newest ? 1.25f : 1.0f);
            put(source + 0xF0BC, source);
            put(source + 0x3C, target);
        }
    }

    void stop_before_trace() {
        memory.environment_matches = false;
        try {
            (void)run();
        } catch (const fc::UnsupportedShotPairSelectionPath&) {
            return;
        }
        throw std::runtime_error("expected the trace gate to stop after setup");
    }
};

void refresh_and_dirty() {
    {
        Fixture f;
        f.put(player + 0xE8, 0x812u);
        f.put(player + 0xAC, Vec{13, 15, 17});
        f.put(player + 0xD0, Vec{190, -190, 550});
        (void)f.run();
        check(f.get<Vec>(player + 0xA0) == Vec{13, 15, 17} && f.get<float>(player + 0x450) == 13,
              "refresh stale absolute origin before capture");
        check(f.get<Vec>(player + 0xC4) == Vec{-170, 170, 190} && f.get(player + 0xE8) == 0xC012,
              "single-turn correction and absolute dirty bit");
    }
    for (auto mode : {2u, 3u}) {
        Fixture f;
        f.put(player + 0xA0, f.get<Vec>(snapshot));
        f.put(box + 8, f.get<Vec>(snapshot + 0x24));
        f.put(box + 0x14, f.get<Vec>(snapshot + 0x30));
        f.put(box + 0x2A, static_cast<std::uint8_t>(mode));
        (void)f.run();
        check(f.get(player + 0xE8) == (mode == 2 ? 0xC000u : 0u),
              "angle-only bounds mode invalidation");
    }
    {
        Fixture f;
        f.memory.absolute_queries_enabled = false;
        f.put(player + 0xE8, 0x800u);
        f.put(player + 0xAC, Vec{13, 15, 17});
        (void)f.run();
        check(f.get<Vec>(player + 0xA0) == Vec{100, 101, 102} && f.get(player + 0xE8) == 0xC000,
              "disabled absolute query still clears dirty on setter");
    }
}

void replace_before_replay() {
    {
        Fixture f;
        f.replacements();
        f.put(shot + 0x180, 0u);
        (void)f.run();
        check(f.get(snapshot + 0xF0BC) == newest && f.get(shot + 0x180) == 0x20 &&
                  f.get(entry + 0x2C) == 2,
              "tick replacement through last word and fresh selector");
        f.put(slot + 9, std::uint8_t{0});
        (void)f.run();
        check(f.get(snapshot + 0xF0BC) == older, "override subtracts one from limit");
        f.put(slot + 8, std::uint8_t{0});
        f.memory.feedback.local_index = 1;
        (void)f.run();
        check(f.get(snapshot + 0xF0BC) == newest, "signed local-index decision");
    }
    for (int path = 0; path < 3; ++path) {
        Fixture f;
        f.records(false);
        f.replacements();
        f.put(0x42241C4C, 1u);
        f.memory.time_bits = 0;
        f.put(shot + 0x175, std::uint8_t{1});
        f.put(shot + 0x164, path == 1 ? 1.140625f : 1.125f);
        if (path == 2)
            f.put(older, Vec{80, 0, 0});
        (void)f.run();
        check(f.get(snapshot + 0xF0BC) == (path == 0 ? older : newest),
              "time fraction tie, above half and discontinuity fallback");
    }
    {
        Fixture f;
        f.replacements();
        f.put(newest + 0xB4, 0xFFFFFFFFu);
        f.put(newest + 0xC0, translation(12));
        fc::ResolverPreparationInputs setup{};
        setup.actor.active = true;
        setup.model.model.studio = {f.ptr(studio, 0x2000), 0x2000};
        setup.bones = fc::ResolverCorrectionBones{};
        f.memory.preparation = &setup;
        (void)f.run();
        check(f.get(shot + 0x184) == 0 && f.get<Matrix>(snapshot + banks[0]) == translation(12),
              "replacement without sentinel reaches 413F3AC0");
    }
}

void compare_candidate_records() {
    for (bool hurt : {true, false}) {
        Fixture f;
        f.records();
        f.input.target_hurt = hurt;
        f.put(shot + 0x94, static_cast<std::uint8_t>(!hurt));
        for (Word n = 1; n <= 3; ++n) {
            (void)f.run();
            check(f.get(slot + 0x10) == n && f.get(slot + 0x1C) == n, "trial streak and sample count");
            check(f.get<std::uint8_t>(slot + 8) == (n == 3), "third matching trial publishes override");
            check(f.get(shot + 0x88) == (((n == 3) == hurt) ? current : previous),
                  "chosen context row before and after vote");
            check(f.get<Matrix>(matrices) == translation(500, 600, 700), "all probe poses restored");
        }
        check(f.get(slot + 0x14) == (hurt ? 3u : 0u) && f.get(slot + 0x18) == 0, "distance tallies");
        check(f.get<std::uint8_t>(slot + 9) == unsigned(hurt) && f.get<std::uint8_t>(shot + 0x95) == 1,
              "override and discrepancy");
        check(f.get<float>(snapshot + banks[0] + 0x2C) == (hurt ? -0.75f : -2.0f),
              "final correction uses selected record despite sentinel");
    }
    {
        Fixture f;
        f.records();
        f.put(shot + 0x90, 100u);
        f.put(0x4223F428, 0x3A900u);
        f.put(0x3AA6C, 10u);
        f.put(0x4223DC24, 32u);
        f.put(slot + 0xB, std::uint8_t{0xAB});
        (void)f.run();
        check(f.get(slot + 0x10) == 3 && f.get<std::uint8_t>(slot + 9) == 1 &&
                  f.get<std::uint8_t>(slot + 0xB) == 0xAB,
              "close fast vote leaves empty prefix untouched");
    }
    {
        Fixture f;
        f.records(false);
        f.put(0x424B004C, ring - target * 0x10940u);
        f.put(0x42241C4C, 1u);
        f.memory.time_bits = 0u;
        f.put(snapshot + 8, 24.0f);
        f.put(snapshot + 0xC0, translation(10, 0, 96));
        f.put(current + 0x90, 68.0f);
        (void)f.run();
        check(f.get<float>(context + 0xB4) == 1 && f.get<float>(context + 0xB8) == 96 &&
                  f.get<float>(snapshot + banks[0] + 0x2C) == 92,
              "changed height and shot clock override");
    }
    {
        Fixture f;
        f.records(false);
        f.memory.feedback.actor_active = false;
        f.put(0x42500650, 0x300u);
        (void)f.run();
        check(f.get(shot + 0x88) == current &&
                  f.get<Matrix>(snapshot + banks[0]) == translation(10.9375f, 20),
              "inactive mismatch retains original banks");
        f.put(current + 0x10, f.get<Vec>(player + 0x138));
        (void)f.run();
        check(f.get<float>(snapshot + banks[0] + 0x2C) == -0.75f,
              "inactive position match admits trials");
    }
    {
        Fixture f;
        f.records();
        f.put(slot + 0x10, 2u);
        f.put(current + 0x78, 4.0f);
        (void)f.run();
        check(f.get(slot + 0x10) == 1 && f.get<std::uint8_t>(slot + 0xB) == 1,
              "opposing trial resets old streak");
    }
    {
        Fixture f;
        f.records(false);
        f.input.target_hurt = false;
        f.put(current + 0x2C, 370.0f);
        f.put(current + 0x78, 2.0f);
        check(f.run()->reason == 2, "normalized yaw difference exactly ten");
        f.put(current + 0x2C, 371.0f);
        check(f.run()->reason == 5, "record discrepancy reaches missed-shot reason");
        f.put(slot + 0x14, 3u);
        f.put(slot + 0x1C, 2u);
        (void)f.run();
        check(f.get(slot + 0x14) == 0 && f.get(slot + 0x1C) == 0 && f.get<std::uint8_t>(slot + 9) == 1,
              "shared-row one-sided threshold clears tallies");
    }
}

void replay_and_restore() {
    Fixture f;
    const auto result = f.run();
    check(result && result->entry == entry && result->reason == 0 && result->state == 1, "hit state");
    check(f.get(entry + 0x2C) == 2 && f.get(entry + 0x30) == 0, "extended ray winner");
    check(f.get(context + 0xF60) == std::bit_cast<Word>(41.25f), "feedback stamp");
    check(f.get(entry + 0x3C) == arena && f.get(entry + 0x40) == arena + 8 &&
              f.get<Pair>(arena) == Pair{0, 2},
          "direct pair from the selected physical bank");
    check(f.get<Vec>(player + 0xA0) == Vec{100, 101, 102} &&
              f.get<Vec>(player + 0x138) == Vec{1000, 1001, 1002},
          "distinct position backups");
    check(f.get<Vec>(player + 0xC4) == Vec{10, 20, 30} && f.get<Vec>(player + 0x114) == Vec{1, 2, 3},
          "angle and velocity restore");
    check(f.get(player + 0x104) == 5 && f.get<float>(player + 0x200) == 66, "scalar restore");
    check(f.get<Vec>(box + 8) == Vec{-5, -6, -7} && f.get<Vec>(box + 0x14) == Vec{5, 6, 7} &&
              f.get<float>(box + 0x24) == std::sqrt(110.0f),
          "restored bounds and radius");
    check(f.get(player + 0x9920) == 0x7FC00120u && f.get(player + 0x9924) == 99, "owner fields");
    check(f.get<Matrix>(matrices) == translation(500, 600, 700), "original matrix restored");
    check(f.get(player + 0x2690) == 0x12345678 && f.get(player + 0x26A4) == 0xFFF00 &&
              f.get(player + 0x26A8) == 0xFFF00,
          "counter and masks retained");
    check(f.get<std::uint8_t>(table + 12) == 0, "marker cleared");
}

void setup_and_transforms() {
    {
        Fixture f;
        f.put(snapshot + banks[0], translation(10, 4, 8));
        f.put(player + 0x274C, 2.0f);
        f.transform(translation(4, 2, 4));
        f.transform(translation(2, 2, 4), 1);
        f.stop_before_trace();
        check(f.get<Vec>(player + 0xA0) == Vec{8, 0, 0} && f.get<Vec>(player + 0xC4) == Vec{0, 90, 0},
              "snapshot position and selected yaw");
        check(f.get<Vec>(player + 0x114) == Vec{7, 8, 9} && f.get(player + 0x104) == 31 &&
                  f.get<float>(player + 0x200) == 55,
              "hot property offsets");
        check(f.get<float>(player + 0x448) == -1 && f.get<float>(player + 0x450) == 8,
              "absolute coordinate frame");
        check(f.get<Vec>(box + 8) == Vec{-1, -2, -3} && f.get<Vec>(box + 0x14) == Vec{1, 2, 3},
              "active collision bounds");
        check(f.get<Matrix>(matrices) == Matrix{0.25f, 0, 0, 10, 0, 0.25f, 0, 2, 0, 0, 0.25f, 4},
              "repeated row scale around snapshot, including basis");
        check(f.get<std::uint8_t>(table + 12) == 1, "active row marker");
    }
    {
        Fixture f;
        f.put(player + 0x274C, 2.0f);
        f.put(player + 0x2750, 1u);
        f.put(studio + 0x9C, 2u);
        f.put(snapshot + banks[0], Matrix{0, -1, 0, 8, 1, 0, 0, 4, 0, 0, 1, 1});
        f.transform(translation(3, 5, 7));
        f.stop_before_trace();
        check(f.get<Matrix>(matrices) == Matrix{0, -1, 0, 3, 1, 0, 0, 7, 0, 0, 1, 8},
              "multi-bone scale mode and left multiplication");
    }
    {
        Fixture f;
        f.put(snapshot + banks[2], translation(10, 5));
        f.transform(translation(0, -5));
        f.put(hitbox + 8, Vec{0, 0, -2});
        f.put(hitbox + 0x14, Vec{0, 0, 2});
        f.put(hitbox + 0x30, 0.5f);
        const auto result = f.run();
        check(result && f.get(entry + 0x2C) == 2 && f.get<Pair>(arena) == Pair{0, 2},
              "transformed capsule through extended and direct rays");
    }
}

void gates_and_growth() {
    for (unsigned gate = 0; gate < 3; ++gate) {
        Fixture f;
        f.put(shot + 0x180, 0xE0u);
        for (auto offset : banks)
            f.put(snapshot + offset, translation(10.9375f));
        if (gate == 1) {
            f.put(config + 0x296D6, std::uint8_t{1});
            f.put(config + 0x296D5, std::uint8_t{2});
        } else if (gate == 2) {
            f.put(0x4223FE60, 0x3A600u);
            f.put(0x3A600, 0x3A700u);
            f.put(0x42502B6C, 0x11u);
            f.put(0x3A711, std::uint8_t{1});
        }
        (void)f.run();
        const auto begin = f.get(entry + 0x3C);
        check(f.get(entry + 0x40) == begin + (gate ? 32 : 40), "four versus five pairs");
        check(f.get(entry + 0x44) == begin + (gate ? 32 : 48), "three halves capacity growth");
        check(f.get<Pair>(begin) == Pair{0, 0} && f.get<Pair>(begin + 8) == Pair{0, 2} &&
                  f.get<Pair>(begin + 16) == Pair{0, 1} && f.get<Pair>(begin + 24) == Pair{0, 3},
              "relocated vector preserves direct replay order");
        if (!gate)
            check(f.get<Pair>(begin + 32) == Pair{1, 0}, "compact choice");
    }
    {
        Fixture f;
        f.put(0x42508430, 0x1234u);
        f.put(snapshot + 0xC0, translation(10.9375f));
        f.put(snapshot + 0x30C0, translation(25, 6));
        f.put(snapshot + 0x18C0, translation(25, 6));
        (void)f.run();
        check(f.get<std::uint8_t>(entry + 0x28) == 1 && f.get(entry + 0x2C) == 0 &&
                  f.get<Pair>(arena) == Pair{0, 0},
              "suppression uses lower banks");
    }
    {
        Fixture f;
        f.input.target_hurt = false;
        f.put(player + 0x2950, 0u);
        f.put(shot + 0x180, 0u);
        const auto result = f.run();
        check(result && result->reason == 1 && result->state == 5 && f.get(slot + 0x34) == 1,
              "direct ray through replay bounds and missed-shot counter");
    }
    {
        Fixture f;
        f.put(entry + 8, 79u);
        f.put(player + 0x2920, 129u);
        check(!f.run() && f.get(player + 0x2690) == 0, "absent sequence skips capture and replay");
        f.put(entry + 8, 77u);
        bool rejected = false;
        try {
            (void)f.run();
        } catch (const std::out_of_range&) {
            rejected = true;
        }
        check(rejected, "matrix count must fit one snapshot bank");
    }
}

void trace_routes() {
    for (auto route :
         {fc::ResolverReplayRoute::legacy_client, fc::ResolverReplayRoute::resolver_rows}) {
        Fixture f;
        f.memory.route = route;
        f.input.target_hurt = false;
        f.put(shot + 0x180, 0u);
        f.put(player + 0x2950, 0u);
        f.put(box + 0x2A, std::uint8_t{2});
        f.put(box + 0x22, std::uint8_t{0});
        check(f.run()->reason == 2, "surrounding-bounds mode does not imply a solid");
        f.put(box + 0x22, std::uint8_t{2});
        f.put(box + 0x20, std::uint16_t{1});
        check(f.run()->reason == 2, "custom point-ray consumes absent set");
        f.put(box + 0x20, std::uint16_t{2});
        f.put(box + 0x2A, std::uint8_t{0});
        check(f.run()->reason == 1, "hull-only flag preserves point-ray bounds");
    }
    {
        Fixture f;
        f.memory.route = fc::ResolverReplayRoute::legacy_client;
        check(f.run()->state == 1 && f.get(entry + 0x2C) == 2 && f.get<Pair>(arena) == Pair{0, 2},
              "original client studio set");
    }
    {
        Fixture f;
        f.put(table + 4, rows);
        f.input.target_hurt = false;
        f.put(shot + 0x180, 0u);
        check(f.run()->reason == 2, "completed empty row test suppresses bounds");
        f.put(table - 0x28, std::uint8_t{0});
        check(f.run()->reason == 1, "inactive row table admits bounds");
    }
    {
        Fixture f;
        f.put(player + 0x274C, 2.0f);
        f.put(snapshot + banks[2], Matrix{2, 0, 0, 11.9375f, 0, 2, 0, 0, 0, 0, 2, 0});
        f.put(shot + 0xA4, 17u);
        f.put(studio + 0x2B4, 0u);
        check(f.run()->state == 1 && f.get(entry + 0x2C) == 2 && f.get<Pair>(arena) == Pair{0, 2},
              "scaled ray, prepared matrix, original endpoint and unfiltered contents");
    }
    {
        Fixture f;
        f.put(snapshot + banks[2], translation(10.5f));
        f.put(hitbox + 4, 9u);
        f.put(studio + 0x1004, 2u);
        f.put(hitbox + 0x44 + 4, 3u);
        f.put(rows + 0x34, 1u);
        check(f.run()->state == 1 && f.get(entry + 0x2C) == 2, "group loaded from separate index");
    }
    for (Word category : {0u, 1u, 2u, 3u, 6u}) {
        Fixture f;
        // Two independent hitboxes point to the same already prepared bone.
        // Only the second metadata word matches the shot. Category zero at
        // fraction 9/14 can be displaced by a nearer category zero, one or two.
        f.put(snapshot + banks[2], translation(10.0f));
        f.put(studio + 0x1004, 2u);
        f.put(hitbox + 4, 9u);
        f.put(hitbox + 0x44 + 4, 3u);
        f.put(hitbox + 0x44 + 8, Vec{-2, -1, -1});
        f.put(hitbox + 0x44 + 0x14, Vec{2, 1, 1});
        f.transform(translation(0), 1);
        f.put(rows + 64 + 0x30, hitbox + 0x44);
        f.put(rows + 64 + 0x34, 1u);
        f.put(rows + 64 + 0x38, category);
        (void)f.run();
        check(f.get<std::uint8_t>(entry + 0x28) == (category <= 2), "category-zero cutoff after two");
    }
}

void row_endpoint_bits() {
    Fixture f;
    fc::ShotPairTraceRequest request{};
    request.expected_entity = player;
    request.ray.start = {0, 0x80000000u, 0};
    request.ray.delta = {0x40000000u, 0x80000000u, 0};
    request.ray.swept = 1;
    for (std::uint8_t prepared = 0; prepared <= 1; ++prepared) {
        f.put(table + 0xC, prepared);
        f.put(matrices, translation(6));
        const auto miss = fc::trace_resolver_replay_ordinary(request, f.memory);
        check(!miss.entity && miss.endpoint == fc::ShotPairBits3{0x40000000u, 0, 0},
              "row miss keeps the engine's offset-adjusted endpoint");
        f.put(matrices, translation(2));
        const auto hit = fc::trace_resolver_replay_ordinary(request, f.memory);
        check(hit.entity == player && hit.auxiliary_word == 3 &&
                  hit.endpoint == fc::ShotPairBits3{0x3F800000u, 0x80000000u, 0},
              "row hit recomputes from the original ray");
    }
}

void build_rows() {
    {
        Fixture f;
        f.put(table + 8, rows + 64u);
        f.put(studio + 0x9C, 4u);
        f.put(studio + 0x16C, 0x900u);
        f.put(studio + 0x900, std::array<std::uint8_t, 4>{3, 1, 2, 0});
        f.put(0x3A544, 0x3A600u);
        f.put(0x3A550, 4u);
        f.put(0x3A600, std::array<int, 4>{-1, -1, 0, -1});
        constexpr std::array names{"spine_3", "ankle_R", "head_0", "ankle_L"};
        for (Word i = 0; i < names.size(); ++i) {
            const auto row = studio + 0x200 + i * 0xD8;
            f.put(row, 0x80u);
            std::memcpy(f.ptr(row + 0x80, 8), names[i], std::strlen(names[i]) + 1);
        }
        fc::prepare_resolver_replay_rows_ordinary(player, f.memory);
        check(f.get(table - 0x24) == 2 && f.get(table - 0x20) == 0 && f.get(table - 0x1C) == 3 &&
                  f.get(table - 0x18) == 1 && f.get(table - 0x10) == 11,
              "row builder publishes correction indices and ancestry");
    }
    {
        Fixture f;
        f.put(table + 8, rows + 64u);
        f.put(hitbox + 0x24, Vec{0, 90, 0});
        f.put(rows, translation(0, 20));
        fc::prepare_resolver_replay_rows_ordinary(player, f.memory);
        check(f.get(table) == rows && f.get(table + 4) == rows + 64 && f.get<float>(rows + 4) == -1 &&
                  f.get<float>(rows + 16) == 1,
              "hitbox orientation");
        check(f.get(rows + 0x30) == hitbox && f.get(rows + 0x34) == 0 && f.get(rows + 0x38) == 1,
              "hitbox geometry, original index, category");
        check(f.run()->state == 1 && f.get(entry + 0x2C) == 2 && f.get<Pair>(arena) == Pair{0, 2},
              "studio row construction to history");
    }
    {
        Fixture f;
        f.put(table, 0u);
        f.put(studio + 0x1004, 10u);
        for (Word i = 0; i < 10; ++i)
            f.put(hitbox + i * 0x44 + 4, i);
        fc::prepare_resolver_replay_rows_ordinary(player, f.memory);
        check(f.get(table) == arena && f.get(table + 4) == arena + 640 &&
                  f.get(table + 8) == arena + 13 * 64,
              "new aligned row storage");
        constexpr std::array<Word, 10> order{1, 3, 2, 8, 4, 5, 0, 9, 6, 7};
        for (Word i = 0; i < 10; ++i)
            check(f.get(arena + i * 64 + 0x34) == order[i], "category and original index ordering");
        f.put(player + 0x2950, 0u);
        fc::prepare_resolver_replay_rows_ordinary(player, f.memory);
        check(f.get<std::uint8_t>(table - 0x28) == 0, "missing model deactivates the table");
    }
}

} // namespace

int main() {
    _mm_setcsr(0x1F80);
    try {
        replay_and_restore();
        setup_and_transforms();
        gates_and_growth();
        trace_routes();
        row_endpoint_bits();
        build_rows();
        refresh_and_dirty();
        replace_before_replay();
        compare_candidate_records();
        std::cout << checks << " resolver replay checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "resolver replay failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
