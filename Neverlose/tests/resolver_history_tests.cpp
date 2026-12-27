#include "fc/resolver_history.hpp"
#include "fc/target_feedback_compact.hpp"

#include <array>
#include <bit>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#include <xmmintrin.h>

namespace {

using Word = std::uint32_t;
using Pair = fc::ShotPairBits2;
using Triple = fc::ShotPairBits3;
constexpr Word shot = 0x10000, target = 64, entity = 0x2345678, context = 0x20000;
constexpr Word entry = 0x30000, owner = 0x40000, slot = owner + (target << 6) + target * 4;
constexpr Word pairs = 0x50000, record = 0x424F7E98 + 0x98;
constexpr Word history = 0x70000 + 0x425000;
constexpr Word snapshot = shot + 0xD0, destination = 0xB0000;
constexpr std::array<Word, 4> yaw_words{0x80000000u, 0x7FC000A5u, 0xBF800000u, 0x3F800000u};
unsigned checks{};

void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
    ++checks;
}

Word bits(float value) {
    return std::bit_cast<Word>(value);
}

Triple xyz(float x, float y = 0, float z = 0) {
    return {bits(x), bits(y), bits(z)};
}

struct Effects final : fc::ResolverHistoryEffects, fc::TargetFeedbackCompactEffects {
    std::unordered_map<Word, std::uint8_t> bytes;
    std::array<Triple, 2> impacts{xyz(10), xyz(30)};
    fc::ResolverHistoryInput in{shot, entity, context, std::span(impacts).first(1)};
    std::array<bool, 16> hit{};
    std::vector<Pair> applied;
    std::vector<Word> yaws;
    std::vector<fc::ResolverReplayMatrixCopy> copies;
    std::vector<fc::ShotPairTraceRequest> rays;
    std::vector<Word> writes;
    std::optional<fc::ResolverReplayFeedback> feedback;
    std::vector<Word> trials;
    bool saved{};
    Triple endpoint = xyz(10);
    std::uint8_t gate{};
    Word convar{}, offset_bits{};
    Word suppression{};
    bool change_in_prepare{}, change_in_suppression{};
    unsigned prepared{};
    int gates{}, growth{}, times{}, integers{};
    bool fail_growth{}, supported{true}, change_flags{}, move_point{};

    Effects() {
        for (Word i = 0; i < 24; i += 4)
            put(shot + i, 0);
        put(shot + 0x18, target);
        put(shot + 0x1C, 77);
        put(shot + 0x20, 151);
        put(shot + 0x2C, 100);
        bytes[shot + 0x94] = 1;
        bytes[shot + 0x95] = 0;
        put(shot + 0xA4, 17);
        put(shot + 0xB4, bits(10));
        put(shot + 0xB8, 0);
        put(shot + 0xBC, 0);
        put(shot + 0xC0, 0);
        put(shot + 0xC4, 9);
        put(shot + 0xC8, 8);
        put(shot + 0x154, 90);
        put(shot + 0x164, bits(30));
        put(shot + 0x180, 0);
        put(shot + 0xF198, 0);
        for (Word i = 0; i < 4; ++i)
            put(snapshot + 0x70 + i * 4, yaw_words[i]);
        put(entity + 0x2914, destination);
        put(entity + 0x2920, 128);
        put(0x42508430, 0);
        put(0x424B1C98, owner);
        put(slot + 0x20, 0x60000);
        put(slot + 0x2C, 0xFFFFFFFFu);
        put(slot + 0x30, 2);
        put(slot + 0x34, 0xFFFFFFFFu);
        put(0x60000, 0x61000);
        put(0x61004, 0x62000);
        put(0x61008, 4);
        put(0x6200C, 0x63000);
        put(0x63008, 76);
        put(0x62000, entry);
        put(entry + 8, 77);
        put(entry + 0x14, 99);
        bytes[entry + 0x1A] = 0;
        bytes[entry + 0x1C] = 1;
        bytes[entry + 0x28] = 0;
        put(entry + 0x3C, pairs);
        put(entry + 0x40, pairs);
        put(entry + 0x44, pairs + 40);
        put(0x4223CA04, 0x64000);
        put(0x64000, bits(41.25f));
        put(0x64020, bits(0.125f));
        put(0x424B004C, 0x70000);
        put(context + 0xA0, 0x80000);
        put(context + 0xAC, 3);
        put(context + 0xB0, 0);
        put(0x42501CA4, 0);
        put(0x42241C4C, 0);
        put(record, 151);
        bytes[record + 0x11] = 0;
        put(record + 0x14, 3);
    }

    void history_fixture() {
        put(0x42241C4C, 1);
        put(context + 0xB0, 2);
        put(0x80000, 0x81000);
        put(0x81004, 0x82000);
        put(0x81008, 4);
        put(0x82000, 0x83000);
        put(0x8200C, 0x84000);
        put(0x83044, 100);
        put(0x84044, 99);
        for (auto v : {0x83010u, 0x84010u, 0x88000u, 0x89000u}) {
            put(v, 0);
            put(v + 4, 0);
            put(v + 8, 0);
        }
        put(0x84010, bits(200));
        put(history, 0x85000);
        put(history + 0xC, 3);
        put(history + 0x10, 2);
        put(0x85000, 0x86000);
        put(0x86004, 0x87000);
        put(0x86008, 4);
        put(0x8700C, 0x88000);
        put(0x87000, 0x89000);
        put(0x88084, 99);
        put(0x89084, 98);
        put(0x88000, bits(64));
        put(0x89000, bits(128));
    }

    void put(Word a, Word v) {
        for (Word i = 0; i < 4; ++i)
            bytes[a + i] = static_cast<std::uint8_t>(v >> (i * 8));
    }

    Word read_word(Word a) override {
        Word v{};
        for (Word i = 0; i < 4; ++i)
            v |= Word{bytes.at(a + i)} << (i * 8);
        return v;
    }

    std::uint8_t read_byte(Word a) override { return bytes.at(a); }

    void write_word(Word a, Word v) override {
        writes.push_back(a);
        put(a, v);
    }

    void write_byte(Word a, std::uint8_t v) override {
        writes.push_back(a);
        bytes[a] = v;
    }

    Word integer_virtual34(Word receiver) override {
        if (receiver == 0x91000) {
            check(prepared == applied.size(), "suppression queried before history");
            if (change_in_suppression)
                put(snapshot + 0xB0, 0x40);
            return suppression;
        }
        check(receiver == 0x90000, "integer receiver");
        ++integers;
        return convar;
    }

    Word float_virtual30_return_bits(Word receiver) override {
        check(receiver == 0x2E18D9F8, "timing receiver");
        ++times;
        return offset_bits;
    }

    std::uint8_t gate_41b71c70() override {
        ++gates;
        return gate;
    }

    const fc::ResolverReplayFeedback* replay_feedback() const override {
        return feedback ? &*feedback : nullptr;
    }

    void save_replay_413f8ab0() override { saved = true; }

    void correct_replay_record_414b53f0(Word source, Word row, float time,
                                        bool use_entry_height) override {
        check(saved && source == snapshot && time == 1 && use_entry_height,
              "candidate correction follows save and uses shot clock");
        trials.push_back(row);
    }

    void begin_replay_413fa900(Word base, const fc::ShotPairApplyInput& a) override {
        check(base == snapshot && a.expected_entity == entity && a.trailing_one == 1,
              "apply parameters");
        applied.push_back(a.pair);
    }

    void apply_replay_angles(Word actor, Triple angles) override {
        check(actor == entity && angles[0] == 0 && angles[2] == 0 && applied.size() == yaws.size() + 1,
              "replay angles");
        yaws.push_back(angles[1]);
    }

    void prepare_replay_history_413f3ac0(Word base) override {
        ++prepared;
        check(base == snapshot && yaws.size() == prepared, "replay preparation order");
        if (change_in_prepare) {
            put(snapshot + 0xB0, 0x20);
            put(entity + 0x2914, destination + 0x100);
            put(entity + 0x2920, 0x10000001);
        }
    }

    void finish_replay(Word actor, fc::ResolverReplayMatrixCopy copy) override {
        check(actor == entity && prepared == copies.size() + 1, "replay copy order");
        copies.push_back(copy);
    }

    bool environment_matches() override { return supported; }

    fc::ShotPairTraceResult trace(const fc::ShotPairTraceRequest& r) override {
        check(r.mask == 0x4600400B && r.expected_entity == entity && r.ray.is_ray == 1 &&
                  copies.size() == rays.size() + 1,
              "trace parameters");
        const auto i = rays.size();
        rays.push_back(r);
        if (change_flags && i == 1)
            put(shot + 0x180, 0x40);
        if (move_point && i == 1)
            put(shot + 12, bits(25));
        return {endpoint, 17, hit.at(i) ? entity : entity + 1};
    }

    void grow_insert_414babe0(Word descriptor, Word end, Pair pair) override {
        check(descriptor == entry + 0x3C && end == read_word(entry + 0x40), "growth arguments");
        ++growth;
        if (fail_growth)
            throw std::bad_alloc{};
        put(end, pair[0]);
        put(end + 4, pair[1]);
        put(entry + 0x40, end + 8);
        put(entry + 0x44, end + 40);
    }

    Word owner_base() override { return read_word(0x424B1C98); }

    void collect_414c3840(Word s, fc::TargetFeedbackPointerVector& output, Word current,
                          Word option) override {
        check(s == slot && current == context && option == 0, "compact collection input");
        output = {0x62000, 0x62004, 0x62004};
    }

    void release_41da7be5(Word allocation, Word size) override {
        check(allocation == 0x62000 && size == 4, "compact release");
    }

    void run(Word reason, Word state) {
        const auto result = fc::update_resolver_history_ordinary(in, *this);
        check(result && result->entry == entry && result->reason == reason && result->state == state &&
                  read_word(entry + 0x14) == state,
              "resolver state");
    }

    void expect_pairs(const std::vector<Pair>& expected) {
        const auto begin = read_word(entry + 0x3C);
        check(read_word(entry + 0x40) - begin == expected.size() * 8, "pair count");
        auto cursor = begin;
        for (auto pair : expected) {
            check(read_word(cursor) == pair[0] && read_word(cursor + 4) == pair[1], "pair order");
            cursor += 8;
        }
    }
};

void selection_and_history() {
    Effects e;
    e.put(shot + 0x180, 0xE0);
    e.put(shot + 0xC0, 5);
    e.in.target_hurt = true;
    e.in.impacts = e.impacts;
    e.hit[4] = e.hit[6] = e.hit[9] = true;
    e.run(0, 1);
    check(e.applied ==
              std::vector<Pair>{
                  {0, 0}, {1, 0}, {2, 0}, {3, 0}, {0, 1}, {0, 0}, {2, 0}, {1, 0}, {3, 0}, {0, 1}},
          "two distinct replay orders");
    constexpr std::array<Word, 10> variants{0, 1, 2, 3, 0, 0, 2, 1, 3, 0};
    constexpr std::array<Word, 10> offsets{0x78C0, 0xA8C0, 0x90C0, 0xC0C0, 0xD8C0,
                                           0x78C0, 0x90C0, 0xA8C0, 0xC0C0, 0xD8C0};
    for (std::size_t i = 0; i < variants.size(); ++i) {
        check(e.yaws[i] == yaw_words[variants[i]] && e.copies[i].source == snapshot + offsets[i] &&
                  e.copies[i].destination == destination && e.copies[i].bytes == 6144,
              "both extended and direct replay choose yaw and bank");
    }
    check(e.rays[0].ray.delta == xyz(14) && e.rays[5].ray.delta == xyz(30),
          "nearest extended ray versus last direct ray");
    check(e.writes.size() >= 8 && e.writes[0] == shot + 0xF194 && e.writes[1] == shot + 0xF190 &&
              e.writes[2] == shot + 0xF199 && e.writes[3] == shot + 0xF198 &&
              e.writes[4] == context + 0xF60 && e.writes[5] == entry + 0x28 &&
              e.writes[6] == entry + 0x2C && e.writes[7] == entry + 0x30,
          "publication order");
    check(e.read_byte(entry + 0x28) == 1 && e.read_word(entry + 0x2C) == 4 &&
              e.read_word(entry + 0x30) == 0,
          "selection overrides");
    e.expect_pairs({{0, 2}, {1, 0}});
    check(fc::read_target_feedback_compact_ordinary(context, target, e) == 0, "compact +30 override");

    Effects previous;
    previous.in.target_hurt = true;
    previous.put(shot + 0xF194, 123);
    previous.put(shot + 0xF190, 456);
    previous.bytes[shot + 0xF199] = 0x40;
    previous.run(0, 1);
    check(previous.applied == std::vector<Pair>{{8, 9}}, "failed selector fallback");
    check(previous.read_word(entry + 0x2C) == 123 &&
              fc::read_target_feedback_compact_ordinary(context, target, previous) == 456,
          "preserve stale override on failed selection");

    Effects same;
    same.in.target_hurt = true;
    same.put(shot + 0xC0, 3);
    same.put(shot + 0xC8, 1);
    same.put(shot + 0x180, 0x20);
    same.bytes[shot + 0xF198] = 1;
    same.hit[1] = true;
    same.run(0, 1);
    check(same.read_byte(shot + 0xF198) == 0 && !same.bytes.contains(context + 0xF64),
          "same selection clears change byte");

    Effects tie;
    tie.in.target_hurt = true;
    tie.in.impacts = tie.impacts;
    tie.put(shot + 0xB4, bits(20));
    tie.put(shot + 0x180, 0x20);
    tie.run(0, 1);
    check(tie.rays.front().ray.delta == xyz(34) && tie.rays[3].ray.delta == xyz(30),
          "equal distances choose the later impact");

    Effects fourth;
    fourth.in.target_hurt = true;
    fourth.put(shot + 0x180, 0x60);
    fourth.hit[3] = true;
    fourth.run(0, 1);
    check(fourth.applied[3] == Pair{0, 1} && fourth.read_word(entry + 0x2C) == 3,
          "selector publishes the ordinal even without the optional third pose");

    Effects unordered;
    unordered.in.target_hurt = true;
    unordered.put(shot + 0x180, 0x20);
    unordered.endpoint = {0x7FC00001u, 0, 0};
    unordered.hit[1] = true;
    unordered.run(0, 1);
    check(unordered.applied[3] == Pair{8, 9} && unordered.read_word(entry + 0x2C) == 1,
          "unordered selector distance retains override and invokes direct fallback");
}

void yaw_and_matrix_switches() {
    struct Case {
        Word flags, selector, option, yaw, suppressed, normal;
    };

    constexpr Case cases[] = {
        {0, 1, 0, 0, 0x00C0, 0x78C0},    {0x80, 3, 0, 0, 0x00C0, 0x78C0},
        {0x20, 1, 0, 1, 0x30C0, 0xA8C0}, {0x20, 2, 1, 2, 0x18C0, 0x90C0},
        {0x20, 3, 0, 2, 0x18C0, 0x90C0}, {0xA0, 3, 0, 3, 0x48C0, 0xC0C0},
        {0xE0, 3, 1, 3, 0x60C0, 0xD8C0}, {0xE0, 1, 0x101, 1, 0x30C0, 0xA8C0},
        {0xE0, 4, 0, 0, 0x00C0, 0x78C0}, {0x40, 0xFFFFFFFFu, 1, 0, 0x60C0, 0xD8C0}};
    for (const auto& c : cases) {
        for (Word suppression : {0u, 0x100u}) {
            Effects e;
            e.put(shot + 0xC4, c.option);
            e.put(shot + 0xC8, c.selector);
            e.put(shot + 0x180, c.flags);
            e.put(0x42508430, 0x91000);
            e.suppression = suppression;
            e.run(2, 3);
            check(e.yaws.front() == yaw_words[c.yaw] &&
                      e.copies.front().source == snapshot + (suppression ? c.suppressed : c.normal),
                  "unexpected yaw or bank switch default");
        }
    }
    for (bool change : {false, true}) {
        Effects e;
        e.put(shot + 0xC4, 1);
        e.put(shot + 0xC8, 3);
        e.put(shot + 0x180, 0xA0);
        e.put(0x42508430, 0x91000);
        e.change_in_prepare = true;
        e.change_in_suppression = change;
        e.run(2, 3);
        const auto copy = e.copies.front();
        check(e.yaws.front() == yaw_words[3] && copy.source == snapshot + (change ? 0xD8C0 : 0x90C0),
              "flag reload after preparation and suppression");
        check(copy.destination == destination && copy.bytes == 48,
              "saved destination, fresh wrapped byte count");
    }
}

void replay_tables() {
    for (Word flags = 0; flags < 256; ++flags) {
        for (Word gate : {0u, 0x80u}) {
            Effects e;
            e.put(shot + 0x180, flags);
            e.gate = static_cast<std::uint8_t>(gate);
            e.hit[0] = true;
            std::vector<Pair> expected;
            if (flags & 0x60)
                expected.push_back({0, 0});
            if (flags & 0x20) {
                expected.push_back({0, 2});
                expected.push_back({0, 1});
                if (flags & 0x80)
                    expected.push_back({0, 3});
            }
            if (!gate && (flags & 0x40))
                expected.push_back({1, 0});
            e.run(1, expected.empty() ? 5u : 4u);
            e.expect_pairs(expected);
            check(e.gates == (expected.empty() ? 0 : 1) && e.rays.size() == expected.size() + 1,
                  "flag gates");
            check(e.read_word(slot + 0x34) == 0, "wrapped counter");
        }
    }
    Effects e;
    e.put(shot + 0x180, 0xE0);
    e.put(entry + 0x44, pairs);
    e.hit[0] = e.hit[1] = true;
    e.change_flags = true;
    e.bytes[entry + 0x1A] = 1;
    e.run(1, 4);
    e.expect_pairs({{1, 0}});
    check(e.growth == 1 && e.read_word(slot + 0x34) == 0xFFFFFFFFu, "growth and suppressed counter");
    check(fc::read_target_feedback_compact_ordinary(context, target, e) == 1,
          "single pair reaches compact");

    Effects retained;
    retained.hit[0] = true;
    retained.put(entry + 0x40, pairs + 8);
    retained.run(1, 4);
    check(retained.read_word(entry + 0x40) == pairs + 8, "existing pairs survive");
}

void state_and_clock() {
    for (Word kind : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 33u, 0xFFFFFFFFu}) {
        Effects e;
        e.hit[0] = true;
        e.put(shot + 0xC0, kind);
        e.run(1, 5);
        const bool first = kind == 5 || kind == 7 || kind == 8;
        const bool second = kind == 1 || kind == 2 || kind == 3;
        check(e.bytes.contains(context + 0xF60) == first && e.bytes.contains(context + 0xF64) == second,
              "context field choice");
        if (first || second)
            check(e.read_word(context + (first ? 0xF60 : 0xF64)) == bits(41.25f), "raw clock word");
    }
    for (bool stale : {false, true}) {
        Effects e;
        e.hit[0] = true;
        e.bytes[record + 0x11] = 1;
        e.put(shot + 0x180, 0x20);
        if (stale)
            e.put(record, 1);
        e.run(stale ? 1u : 4u, stale ? 4u : 3u);
        check(e.gates == (stale ? 1 : 0), "command identity");
    }
    Effects allowed;
    allowed.bytes[record + 0x11] = 1;
    allowed.put(record + 0x14, 4);
    allowed.put(shot + 0x180, 0x40);
    allowed.run(4, 3);
    allowed.expect_pairs({{0, 0}, {1, 0}});

    Effects far;
    far.put(shot + 12, bits(27));
    far.run(3, 2);
    Effects near;
    near.put(shot + 12, bits(25));
    near.run(2, 3);
    Effects moved;
    moved.put(shot + 12, bits(27));
    moved.put(shot + 0x180, 0x20);
    moved.move_point = true;
    moved.run(3, 3);
    for (Word x : {0u, 0x7FC00001u}) {
        Effects empty;
        empty.impacts[0][0] = x;
        empty.run(2, 3);
        check(empty.rays[0].ray.swept == 0, "direct zero or unordered sweep");
    }
    Effects special;
    special.bytes[shot + 0x95] = 1;
    special.run(5, 3);
    Effects geometry;
    geometry.in.impacts = geometry.impacts;
    geometry.put(shot + 4, bits(2));
    geometry.put(shot + 0x180, 0xE0);
    geometry.hit[0] = true;
    geometry.run(4, 3);
    check(geometry.gates == 0, "geometry excludes replay scan");
}

void history_gates() {
    {
        Effects e;
        e.history_fixture();
        e.feedback.emplace();
        e.put(0x42241C4C, 0);
        e.put(history + 0x10, 0);
        e.put(shot + 0x30, 8);
        e.put(shot + 0x180, 0x20);
        e.put(slot + 0x10, 0);
        e.put(slot + 0x1C, 0);
        e.bytes[shot + 0x95] = 1;
        e.hit[0] = true;
        e.run(5, 3);
        check(e.trials == std::vector<Word>{0x83000, 0x84000, 0x83000},
              "compare both records then rebuild original while streak is short");
        const std::vector<Pair> expected{{0, 0}, {2, 0}, {1, 0}, {3, 0}, {0, 0}, {2, 0},
                                         {1, 0}, {3, 0}, {8, 9}, {0, 0}, {2, 0}, {1, 0}};
        check(e.applied == expected && e.read_word(slot + 0x10) == 1 && e.read_byte(slot + 0xB) == 0,
              "trial selector three runs without flag 80 before ordinary scan");
    }
    Effects rolling;
    rolling.history_fixture();
    rolling.run(2, 3);
    check(rolling.times == 1, "two successive 64-unit steps");
    for (int i = 0; i < 4; ++i) {
        Effects e;
        e.history_fixture();
        if (i == 0)
            e.bytes[shot + 0x94] = 0; // use previous tick as the initial reference
        if (i == 1)
            e.put(0x89000, bits(129));
        if (i == 2)
            e.put(0x88084, 100); // skip first, then compare 128 to zero
        if (i == 3)
            e.put(shot + 0x164, bits(12));
        e.put(shot + 0x180, 0xE0);
        e.run(6, 5);
        check(e.times == 1 && e.rays.size() == 1 && e.gates == 0,
              "reason six suppresses pair search after both gates");
    }
    Effects stopped;
    stopped.history_fixture();
    stopped.put(0x88084, 90);
    stopped.bytes.erase(0x89084);
    stopped.run(2, 3);
    Effects nonmonotone;
    nonmonotone.history_fixture();
    nonmonotone.put(0x83044, 102);
    nonmonotone.put(0x84044, 101);
    nonmonotone.run(2, 3); // first above-limit row retained when next is also above limit
    Effects indeterminate;
    indeterminate.history_fixture();
    indeterminate.put(0x88000, 0x7FC00001u);
    indeterminate.put(shot + 0x164, 0x7FC00001u);
    indeterminate.run(2, 3);
    Effects fast;
    fast.history_fixture();
    fast.put(0x42241C4C, 0);
    fast.bytes.erase(history + 0x10);
    fast.run(2, 3);
    check(fast.times == 0, "disabled history gate still read time");
    Effects virtual_only;
    virtual_only.history_fixture();
    virtual_only.put(0x42501CA4, 0x90000);
    virtual_only.bytes.erase(0x42241C4C);
    virtual_only.convar = 99;
    virtual_only.put(history + 0x10, 0);
    virtual_only.put(shot + 0x164, bits(12.25f));
    virtual_only.run(2, 3);
    check(virtual_only.integers == 1 && virtual_only.times == 1, "virtual and empty forward ring");
    Effects negative;
    negative.history_fixture();
    negative.offset_bits = bits(13.25f);
    negative.put(shot + 0x164, bits(0));
    negative.run(6, 5); // truncate -0.75 toward zero
    Effects missing;
    missing.put(0x42501CA4, 0x90000);
    missing.run(2, 3);
    check(missing.integers == 1 && missing.times == 0, "empty reverse ring still invokes gate");
}

void gates_and_failures() {
    for (int i = 0; i < 5; ++i) {
        Effects e;
        if (i == 0)
            e.in.impacts = {};
        if (i == 1)
            e.in.entity = 0;
        if (i == 2)
            e.in.target_context = 0;
        if (i == 3)
            e.put(slot + 0x30, 0);
        if (i == 4)
            e.put(shot + 0x1C, 78);
        check(!fc::update_resolver_history_ordinary(e.in, e) && e.writes.empty() && e.applied.empty(),
              "early return changed history");
    }
    Effects matched;
    matched.in.compare_impacts = true;
    matched.impacts[1] = {0x7FC00001u, 0, 0};
    matched.in.comparison_impacts = std::span(matched.impacts).last(1);
    matched.run(7, 1);

    Effects duplicate;
    duplicate.put(0x63008, 77);
    duplicate.bytes[0x6301A] = 0;
    const auto first = fc::update_resolver_history_ordinary(duplicate.in, duplicate);
    check(first && first->entry == 0x63000 && duplicate.read_word(entry + 0x14) == 99 &&
              duplicate.read_word(0x63014) == 3,
          "first matching sequence wins");

    Effects invalid;
    invalid.put(shot + 0x18, 65);
    try {
        invalid.run(0, 0);
        throw std::runtime_error("invalid target accepted");
    } catch (const std::out_of_range&) {
        check(invalid.applied.empty(), "invalid target replayed");
    }

    Effects partial;
    partial.put(shot + 0x180, 0x20);
    partial.hit[0] = true;
    partial.put(entry + 0x44, pairs + 8);
    partial.fail_growth = true;
    try {
        partial.run(1, 4);
        throw std::runtime_error("growth failure swallowed");
    } catch (const std::bad_alloc&) {
        partial.expect_pairs({{0, 0}});
        check(partial.read_word(entry + 0x14) == 99 && partial.read_word(slot + 0x34) == 0xFFFFFFFFu,
              "failed growth published state");
    }
    Effects blocked;
    blocked.supported = false;
    try {
        blocked.run(2, 3);
        throw std::runtime_error("environment failure swallowed");
    } catch (const fc::UnsupportedShotPairSelectionPath&) {
        check(blocked.applied.size() == 1 && blocked.rays.empty() && blocked.writes.empty(),
              "environment failure timing");
    }
}

} // namespace

int main() {
    const auto saved = _mm_getcsr();
    _mm_setcsr((saved | 0x1F80u) & ~(0x6000u | 0x8000u | 0x40u | 0x3Fu));
    try {
        selection_and_history();
        yaw_and_matrix_switches();
        replay_tables();
        state_and_clock();
        history_gates();
        gates_and_failures();
        _mm_setcsr(saved);
        std::cout << checks << " resolver history checks passed\n";
        return 0;
    } catch (const std::exception& ex) {
        _mm_setcsr(saved);
        std::cerr << "After " << checks << " checks: " << ex.what() << '\n';
        return 1;
    }
}
