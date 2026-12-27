#include "fc/resolver_history_rows.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using Word = std::uint32_t;
using View = std::span<const std::byte>;
using Data = std::vector<std::byte>;
using Vec = fc::ResolverHullVector;
constexpr Word width = 0x38, base = 0x310000u, body = 0xDDC;
constexpr auto yes = std::byte{1};
Word checks = 0;

void check(bool pass, const char* message) {
    if (!pass)
        throw std::runtime_error(message);
    ++checks;
}

template <class T> void put(Data& target, Word at, T value) {
    if (at + sizeof(value) > target.size())
        throw std::out_of_range("row fixture");
    std::memcpy(target.data() + at, &value, sizeof(value));
}

template <class T = Word> T get(View target, Word at) {
    if (at + sizeof(T) > target.size())
        throw std::out_of_range("row fixture");
    T value;
    std::memcpy(&value, target.data() + at, sizeof(value));
    return value;
}

struct World final : fc::ResolverHistoryWorld {
    std::vector<Word> sites;
    Word materials{};
    bool ground{}, obstruction{}, air_clip{};

    float friction_virtual10(std::int16_t surface) final {
        check(surface == 7, "material from supporting hit");
        ++materials;
        return 0.4f;
    }

    fc::ResolverHullHit sweep_virtual14(const fc::ResolverHullSweep& q) final {
        sites.push_back(q.site);
        check(q.actor == 0x777 && q.mask == 0x201400Bu && q.mins[0] == -16 && q.maxs[2] == 72,
              "world hull binding");
        check(q.collision_group == 8 && q.extents == Vec{16, 16, 36} && !q.ray &&
                  q.center[2] == q.start[2] + 36 && q.start_offset[2] == -36,
              "centered hull and filter");
        if (ground && (q.site == 0x4146B723 || q.site == 0x4146CA12))
            return {q.start, 0, {0, 0, 1}, false, false, 7};
        if (obstruction && (q.site == 0x4146CBAA || q.site == 0x4146CE4A))
            return {q.start, 0, {-1, 0, 0}};
        if (q.site == 0x4146D4F8)
            return {{q.start[0], q.start[1], 6}, 0.5f, {0, 0, 1}};
        if (air_clip && q.site == 0x4146BF6B)
            return {q.start, 0.25f, {-1, 0, 0}};
        if (air_clip && q.site == 0x4146C084)
            return {q.start, 0.5f, {0, 1, 0}};
        return {q.end};
    }
};

struct Fixture {
    Data o = Data(0xF48), current = Data(0x98), prior = Data(0x98), older = Data(0x98);
    Data buf = Data(500 * width, std::byte{0xAA});
    World world;
    fc::ResolverHistoryPhysics phys{};
    fc::ResolverRowEnvironment env{1.0f / 64, 64, 16};
    fc::ResolverHistoryRows rows{o, buf};

    Fixture() {
        put(o, 0xF3C, base);
        put(o, 0xF40, base + width);
        put(o, 0xF44, base + width);
        put(o, 0, 0x777u);
        put(o, 4, 3u);
        put(o, 0x4C, 100);
        put(o, 0xB4, 1.0f);
        put(o, 0xB8, 69.0f);
        put(current, 0x38, 1);
        put(current, 0x40, 4);
        put(current, 0x4C, 10.0f);
        put(current, 0x90, 72.0f);
        put(current, 0x94, 64.0f);
        put(current, 0x28, 10.0f);
        put(current, 0x2C, 65.0f);
        put(prior, 0x38, 1);
        put(prior, 0x40, 2);
        put(prior, 0x28, 11.0f);
        put(prior, 0x2C, 20.0f);
        put(older, 0x28, 10.5f);
        put(older, 0x2C, -60.0f);
        phys.mins = {-16, -16, 0};
        phys.maxs = {16, 16, 72};
        phys.max_speed = 250;
        phys.gravity = 800;
        phys.jump_impulse = 300;
        phys.step_height = 18;
        phys.modifier = 1;
        phys.duck_speed = 8;
        phys.eye_height = 64;
        phys.ground_accel = 6;
        phys.air_accel = 12;
        phys.air_cap = 30;
        phys.stamina_max = 80;
    }

    void seed(Word n = 0) {
        const std::array<View, 2> past{prior, older};
        put(o, 0xB0, n + 1);
        fc::seed_resolver_history_ordinary(o, current, std::span(past).first(n), env);
    }

    void move() {
        env.physics = &phys;
        env.world = &world;
    }

    void expand(int n) { fc::expand_resolver_history_ordinary(rows, n, env); }

    void request(int n) { fc::request_resolver_history_ordinary(rows, n, env); }

    View row(Word n) const { return rows.populated().subspan(n * width, width); }
};

void seed_and_growth() {
    Fixture f;
    const auto original = f.o;
    fc::seed_resolver_history_ordinary(f.o, f.current, {}, {}, true);
    check(f.o == original, "friendly skip leaves old state");
    f.o[0xF06] = yes;
    f.seed();
    check(f.rows.populated().empty() && get(f.o, 0xF44) == base + width, "clear only logical end");
    check(get(f.o, 0xD18) == 2 && get(f.o, 0xD0C) == 1, "first record span");
    check(f.o[0xD74] == yes && get<float>(f.o, 0xD68) == 65, "stationary first yaw");
    f.request(0);
    check(get(f.o, 0xEE4) == 0x777u, "lookup still updates actor at distance zero");
    f.request(1);
    check(f.rows.populated().empty(), "incomplete span");
    f.request(5);
    check(f.rows.populated().size() == 4 * width && get(f.o, 0xF44) == base + 4 * width,
          "complete spans");
    for (Word i = 0; i < 4; ++i) {
        const auto row = f.row(i);
        check(row[0] == yes && row[1] == (i ? yes : std::byte{}), "static AH validity");
        check(row[2] == std::byte{} && row[3] == std::byte{}, "zero tail, seed padding excluded");
        check(get<float>(row, 0x1C) == 10 + (i + 1) * f.env.interval, "row time");
        check(get<float>(row, 0x24) == 64 && get<float>(row, 0x34) == 69, "seed heights");
    }
    const auto cached = f.buf;
    f.expand(5);
    check(f.row(4)[1] == std::byte{} && get(f.o, 0xF44) == base + 6 * width, "new batch and growth");
    check(std::equal(cached.begin(), cached.begin() + 4 * width, f.buf.begin()), "old rows intact");
    f.expand(6);
    check(f.row(5)[1] == yes && get<float>(f.row(5), 0x1C) == 10 + 6 * f.env.interval,
          "incremental phase and time");
    f.expand(999);
    check(f.rows.populated().size() == 320 * width, "five-second ceiling");
    f.seed();
    check(f.rows.populated().empty() && get(f.o, 0xF44) == base + 320 * width, "reuse allocation");
    put(f.o, 0xF40, base + 1);
    bool threw = false;
    try {
        (void)f.rows.populated();
    } catch (const std::out_of_range&) {
        threw = true;
    }
    check(threw, "invalid span rejected");
}

void patterns() {
    Fixture f;
    f.seed(1);
    check(get(f.o, 0xCE0) == 2 && get(f.o, 0xCE4) == 4, "older span first");
    f.request(5);
    check(f.rows.populated().size() == 2 * width && get<float>(f.row(1), 0x28) == 20,
          "history starts with prior angle");
    f.request(6);
    check(f.rows.populated().size() == 6 * width && get<float>(f.row(2), 0x28) == 65 &&
              get<float>(f.o, 0xD68) == 20,
          "cycle playback");
    check(f.row(2)[1] == std::byte{} && f.row(4)[1] == std::byte{} && f.row(5)[1] == yes,
          "incremental static marker");
    f.prior[4] = yes;
    put(f.older, 0x40, -1);
    put(f.current, 0x40, 99);
    f.seed(2);
    check(get(f.o, 0xCE0) == 1 && get(f.o, 0xCE4) == 16, "marked record skip and clamps");
    check(get<float>(f.o, 0xD6C) == 10 && get<float>(f.current, 0x28) == 10.5f &&
              get<float>(f.o, 0xF30) == 10.5f,
          "pitch order before and after filter");
    f.prior[0xB] = yes;
    f.seed(2);
    check(get(f.o, 0xD0C) == 1 && get(f.o, 0xCE0) == 16, "duck pattern break");
    f.prior[4] = std::byte{};
    put(f.prior, 0x2C, 60.0f);
    f.seed(1);
    check(get(f.o, 0xD5C) == 2, "five-degree pair remains");
    put(f.prior, 0x2C, 60.1f);
    f.seed(1);
    check(get(f.o, 0xD5C) == 1 && get<float>(f.o, 0xD68) == 65, "small pair collapses");

    Fixture r;
    put(r.o, 0xD8, 254);
    put(r.prior, 0x2C, 130.0f);
    // Repeated turns +10,+20,+10,+20 with the last sample across the wrap.
    for (float angle : {140.0f, 160.0f, 170.0f, -170.0f}) {
        put(r.current, 0x2C, angle);
        fc::record_resolver_history_pair_ordinary(r.o, r.current, r.prior, r.env.interval, false);
        put(r.prior, 0x2C, angle);
    }
    check(get(r.o, 0xD8) == 258 && get(r.o, 0xDC) == 4 && get<float>(r.o, 0xF0) == 20,
          "ring cursor and wrapped turn");
    r.seed(1);
    check(r.o[0xD64] == yes && get(r.o, 0xD5C) == 2 && get<float>(r.o, 0xD1C) == 10 &&
              get<float>(r.o, 0xD20) == 30,
          "turn match anchored offsets");
    r.expand(3);
    check(get<float>(r.row(0), 0x28) == -160 && get<float>(r.row(2), 0x28) == -140,
          "relative playback");
    fc::append_resolver_yaw_boundary_ordinary(r.o);
    r.seed(1);
    check(r.o[0xD64] == std::byte{}, "boundary stops search");
    for (Word i = 0; i < 300; ++i)
        fc::append_resolver_yaw_boundary_ordinary(r.o);
    check(get(r.o, 0xDC) == 256, "yaw ring saturation");
    put(r.current, 0x40, 5);
    put(r.current, 0x5C, 0.5f);
    put(r.current, 0x60, 8.0f);
    check(fc::set_resolver_record_view_ordinary(r.current) == 55 && get<float>(r.current, 0x94) == 55,
          "cubic eye height");
    put(r.current, 0x54, 10.0f);
    put(r.current, 0x18, 30.0f);
    put(r.prior, 0x90, 54.0f);
    fc::record_resolver_history_pair_ordinary(r.o, r.current, r.prior, r.env.interval, true);
    check(r.o[0x39] == yes && r.current[0xB] == yes && r.current[4] == yes, "producer marks");
    check(get<float>(r.o, 0xB8) == 84 && get<float>(r.current, 0x74) == r.env.interval,
          "hull change pair");
}

void movement() {
    Fixture f;
    f.move();
    f.world.ground = true;
    put(f.current, 0x1C, 64.0f);
    f.seed();
    check(get<float>(f.o, 0xD9C) == 64 && get(f.o, body + 0x10C) == 3, "initial forward and index");
    f.expand(4);
    check(f.world.materials == 1 && f.world.sites.size() == 17, "ground support and walk traces");
    check(get<float>(f.row(3), 4) == 4 && get<float>(f.row(3), 0x10) == 64, "ground motion");
    for (Word i = 0; i < 4; ++i)
        check(f.row(i)[1] == ((i & 1) ? yes : std::byte{}), "dynamic validity is per-row");
    f.world.obstruction = true;
    f.seed();
    f.expand(1);
    check(get<float>(f.row(0), 0xC) == 6 && get<float>(f.row(0), 4) == 1 && f.o[body + 0x8A] == yes,
          "step clears wall and beats flat clip");

    Fixture air;
    air.move();
    put(air.current, 0x38, 0);
    put(air.current, 0x1C, 64.0f);
    put(air.current, 0x24, -16.0f);
    air.seed();
    air.world.air_clip = true;
    air.expand(1);
    check(air.world.sites == std::vector<Word>{0x4146BF6B, 0x4146C084, 0x4146C196, 0x4146CA12},
          "three sweeps and support");
    check(get<float>(air.row(0), 0x10) == 0 && get<float>(air.row(0), 0x14) == 0 &&
              get<float>(air.row(0), 0x18) == -28.5f,
          "plane clips and gravity");
    check(get<float>(air.o, 0xDA0) == -450 && air.o[0xD76] == yes, "air turn");
    air.world.ground = true;
    air.world.air_clip = false;
    air.expand(2);
    check(air.row(1)[0] == yes && air.world.materials == 1 && get<float>(air.row(1), 0x18) == 0,
          "land and resample surface");
    air.expand(3);
    check(get<float>(air.o, 0xD9C) == 450 && get<float>(air.o, 0xDA0) == 0, "ground command restore");

    Fixture crouch;
    crouch.move();
    put(crouch.current, 0x38, 0);
    put(crouch.current, 0x5C, 0.5f);
    crouch.phys.duck = 0.5f;
    crouch.seed(2);
    check(crouch.o[0xD74] == std::byte{} && get(crouch.o, 0xDA8) == 6, "partial duck at rest");
    crouch.expand(1);
    const auto row = crouch.row(0);
    check(get<float>(row, 0x20) == 54 && get<float>(row, 0x24) == 46, "air crouch heights");
    check(get<float>(row, 0x30) == get<float>(row, 0x1C) &&
              get<float>(row, 0x34) == get<float>(row, 0xC) + 72,
          "hull transition");
    check(get<float>(row, 0x2C) == 10 && get<float>(crouch.current, 0x28) == 10.5f,
          "dynamic pitch uses original");

    Fixture jump;
    jump.move();
    jump.world.ground = true;
    put(jump.prior, 0x38, 0);
    put(jump.current, 0x1C, 200.0f);
    put(jump.current, 0x6C, 10.0f);
    jump.phys.weapon_speed = 212.0f;
    jump.seed(1);
    check(get(jump.o, 0xDA8) == 2 && get<float>(jump.o, 0xD9C) == 212, "jump and acceleration cap");
    jump.world.ground = false;
    jump.expand(1);
    check(get<float>(jump.row(0), 0x18) == 281.25f, "jump impulse and gravity");
}

void correction() {
    Fixture f;
    f.seed();
    Data entry(0xF0C0), studio(0x140);
    put(studio, 0x9C, 3u);
    std::array<Word, 3> flags{0x100, 0x100, 0x100};
    fc::ResolverPreparationInputs in{{{studio}, flags, {}}, {}};
    in.actor.active = true;
    in.clock_tick = 64;
    in.interval = f.env.interval;
    in.context = fc::ResolverPreparationContext{f.o, f.current, {}, 102, 0, 0, {}, 2, false};
    in.bones = fc::ResolverCorrectionBones{true, 0, -1, {1, 2}, {}};
    put(entry, 0x3C, 3u);
    put(entry, 0x38, 72.0f);
    put(entry, 0xC0 + 44, 70.0f);
    const auto prepare = [&] {
        return fc::prepare_resolver_entry_with_rows_ordinary(entry, in, f.rows, f.env);
    };
    using Result = fc::ResolverPreparationResult;
    put(entry, 0xB4, 0x7FFFFFFFu);
    check(prepare() == Result::unchanged && f.rows.populated().empty(), "sentinel prevents expansion");
    put(entry, 0xB4, 0xFFFFFFFFu);
    check(prepare() == Result::history, "expand and select");
    check(get(entry, 0xB4) == 102 && get(entry, 0xB8) == 100 && f.rows.populated().size() == 2 * width,
          "published keys");
    check(get<float>(entry, 0x78C0 + 44) == 65 && get<float>(entry, 0xC0 + 44) == 70,
          "corrected secondary bank");
    put(f.o, 0xEE4, 0u);
    check(prepare() == Result::unchanged && !get(f.o, 0xEE4), "repeat pair skips request");
    in.context->base_tick = 104;
    in.context->index_override = false;
    check(prepare() == Result::history && f.rows.populated().size() == 2 * width, "index adjustment");
    in.context->base_tick = 105;
    check(prepare() == Result::history && f.rows.populated().size() == 4 * width, "next full span");
}
} // namespace

int main() {
    try {
        seed_and_growth();
        patterns();
        movement();
        correction();
        std::cout << checks << " resolver history row checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "history rows: " << e.what() << '\n';
        return 1;
    }
}
