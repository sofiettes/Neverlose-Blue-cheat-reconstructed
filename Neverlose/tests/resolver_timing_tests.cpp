#include "fc/resolver_timing.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using Bytes = std::vector<std::byte>;
using Word = std::uint32_t;
using View = std::span<const std::byte>;
constexpr float dt = 1.0f / 64, missing = std::numeric_limits<float>::max();
constexpr auto yes = std::byte{1}, no = std::byte{};
Word checks{};

void check(bool pass, const char* message) {
    if (!pass)
        throw std::runtime_error(message);
    ++checks;
}

template <class T> void put(Bytes& image, Word offset, T value) {
    if (offset + sizeof(T) > image.size())
        throw std::out_of_range("timing fixture");
    std::memcpy(image.data() + offset, &value, sizeof(value));
}

template <class T = Word> T get(View image, Word offset) {
    T value;
    if (offset + sizeof(T) > image.size())
        throw std::out_of_range("timing fixture");
    std::memcpy(&value, image.data() + offset, sizeof(value));
    return value;
}

struct Fixture {
    Bytes o = Bytes(0x80), c = Bytes(0x348), p = Bytes(0x348), older = Bytes(0x98);
    Bytes globals = Bytes(0x24), actor = Bytes(0x40), studio = Bytes(0x300);
    fc::ResolverAnimationImages images{};
    fc::ResolverTimingInputs inputs{};
    fc::ResolverStudioModel model{};

    Fixture() {
        images.current = c;
        images.owner = o;
        images.actor = actor;
        images.globals = globals;
        images.previous = p;
        inputs.duration_limit = 16;
        inputs.gravity = 64;
        inputs.simulation_time_offset = 0x20u;
        put(globals, 0x20, dt);
        put(p, 0x4C, 100 * dt);
        put(p, 0x44, 100);
        put(p, 0x38, 1);
        put(c, 0x38, 1);
        put(o, 0x44, 1);
        put(o, 0x28, 180 * dt);
    }

    void begin(float tick = 104, int server_tick = 300, bool force = false) {
        put(o, 0x24, 100 * dt);
        put(o, 0x4C, 100);
        fc::begin_resolver_timing_ordinary(images, tick * dt, server_tick, force);
    }

    void cycle(float phase, float target, float previous = 8, float rate = 8) {
        put(p, 0x340, previous);
        put(p, 0x344, phase);
        put(c, 0x340, rate);
        put(c, 0x344, target);
    }

    void jump() {
        put(studio, 0xBC, 1);
        put(studio, 0xC0, 0x180);
        put(studio, 0x18C, 0x1000);
        put(studio, 0x190, 985);
        model.studio = studio;
        put(p, 0x24, 100.0f);
    }

    void prepare() { fc::prepare_resolver_timing_ordinary(images, model, inputs); }

    void expect(Word ticks, const char* message) {
        check(get(c, 0x40) == ticks && get<float>(c, 0x50) == float(ticks) * dt, message);
        check(get<float>(o, 0x20) == get<float>(c, 0x4C) - get<float>(c, 0x50), "owner start time");
    }
};

void owner_defaults() {
    constexpr auto untouched = std::byte{0xAC};
    Bytes owner(0x8D70, untouched), proxy(8, untouched);
    fc::initialize_resolver_owner_ordinary(owner, 0x300000, 17, proxy, 0x900000);
    const auto zero = [](std::byte value) { return value == no; };
    check(!get(owner, 0) && get(owner, 4) == 17, "unbound owner and target index");
    check(owner[0x3E] == yes && owner[0x3F] == no && owner[0x40] == no, "initial reset flag");
    check(!get(owner, 0x28) && get(owner, 0x44) == 0xFFFFFFFFu && !get(owner, 0x48) &&
              !get(owner, 0x4C) && !get(owner, 0x50),
          "clock sentinels");
    check(get(proxy, 0) == 0x3000A0 && !get(proxy, 4) && get(owner, 0xA0) == 0x900000,
          "record ring proxy back pointer and head");
    check(std::all_of(owner.begin() + 0xA4, owner.begin() + 0xD0C, zero),
          "empty record, velocity and yaw histories");
    check(get(owner, 0xD0C) == 1 && get(owner, 0xD5C) == 1 && owner[0xD64] == no,
          "initial span and angle counts");
    check(get(owner, 0xD78) == 0x4205F92Cu && get(owner, 0xED4) == 0x4206D2C4u &&
              get<float>(owner, 0xE7C) == 1 && get<float>(owner, 0xEAC) == 1,
          "command, filter and movement defaults");
    check(std::all_of(owner.begin() + 0xEE4, owner.begin() + 0x1080, zero), "empty worker queues");
    for (Word job = 0x1080; job <= 0x1470; job += 0xFC) {
        check(std::all_of(owner.begin() + job, owner.begin() + job + 0x31, zero) &&
                  owner[job + 0x31] == yes && owner[job + 0x32] == no && owner[job + 0x33] == no,
              "job header");
        check(owner[job + 0x34] == untouched && owner[job + 0xF3] == untouched &&
                  !get(owner, job + 0xF4) && !get(owner, job + 0xF8),
              "partial job initialization");
    }
    for (auto at : {0x41, 0x43, 0x54, 0x63, 0xD65, 0xDAD, 0xDC1, 0x156C, 0x1570, 0x8D6F})
        check(owner[at] == untouched, "preserve constructor gaps");
}

void receive_clock() {
    Fixture f;
    fc::receive_resolver_clock_ordinary(f.o, 0, 2.0f);
    fc::receive_resolver_clock_ordinary(f.o, 0, 3.0f);
    check(!get(f.o, 0x44) && get(f.o, 0x48) == 2 && get<float>(f.o, 0x28) == 3,
          "consecutive zero input count");
    fc::receive_resolver_clock_ordinary(f.o, 19, 4.0f);
    check(get(f.o, 0x44) == 19 && !get(f.o, 0x48) && get<float>(f.o, 0x28) == 4,
          "nonzero input clears count");
    Bytes actor(0x26C), globals(0x40);
    f.images.actor = actor;
    f.images.globals = globals;
    put(f.o, 4, 17);
    put(globals, 0x1C, 1000);
    put(globals, 0x20, dt);
    put(globals, 0x38, 100);
    put(globals, 0x3C, 32);
    for (Word raw = 0; raw < 256; ++raw) {
        const auto expected = float(raw < 228 ? 900 + raw : 644 + raw) * dt;
        const auto received = fc::receive_resolver_clock_ordinary(f.images, raw);
        check(received == expected && get<float>(actor, 0x268) == expected &&
                  get<float>(f.o, 0x28) == expected && get(f.o, 0x44) == raw,
              "client epoch and upper wrap");
    }
    put(globals, 0x1C, 1024);
    put(globals, 0x38, 256);
    check(fc::receive_resolver_clock_ordinary(f.images, 0) == 1024 * dt, "lower wrap");
    check(fc::receive_resolver_clock_ordinary(f.images, 128) == 896 * dt, "ordered half-period tie");
    put(globals, 0x1C, 15);
    put(globals, 0x38, 100);
    check(fc::receive_resolver_clock_ordinary(f.images, 10) == 10 * dt, "signed truncation");
}

void baseline_and_gap() {
    Fixture f;
    f.o[0x39] = f.o[0x3A] = f.o[0x3D] = yes;
    f.begin();
    check(f.o[0x39] == no && f.o[0x3A] == no && f.o[0x3B] == yes && f.o[0x3C] == yes && f.o[0x3D] == no,
          "prior pattern retained");
    check(get<float>(f.o, 0x1C) == 100 * dt && get<float>(f.o, 0x24) == 104 * dt &&
              get(f.o, 0x50) == 100 && get(f.o, 0x4C) == 300 && get(f.c, 0x44) == 300,
          "clock rollover");
    f.images.previous = {};
    f.inputs.update_mark = true;
    put(f.c, 0x54, 104 * dt);
    f.prepare();
    f.expect(1, "first record one tick");
    check(f.c[0] == yes && f.c[4] == yes, "first record exact mark");
    f.inputs.resumed_tick = 111;
    f.prepare();
    f.expect(1, "resumed record");
    check(f.c[4] == no && get<float>(f.c, 0x4C) == 110 * dt && get<float>(f.actor, 0x20) == 110 * dt,
          "actor tick minus one");
    for (int gap = -2; gap <= 65; ++gap) {
        Fixture r;
        r.begin(100.0f + float(gap));
        r.p[2] = yes;
        r.prepare();
        r.expect(gap >= 1 && gap <= 62 ? Word(gap) : 1u, "gap admissibility");
        check(get<float>(r.c, 0x58) == missing && r.c[0x9C] == no, "no cycle estimate");
    }
    Fixture t;
    t.begin(102.5f);
    t.prepare();
    check(get(t.c, 0x40) == 3 && get<float>(t.c, 0x50) == 2.5f * dt,
          "gap preserves fractional seconds");
}

void cycle_and_clock() {
    Fixture f;
    f.begin();
    f.cycle(0.75f, 0.125f, 8, 4);
    f.prepare();
    f.expect(4, "positive clock retains gap");
    check(get<float>(f.c, 0x58) == 4 * dt && f.c[0x9C] == no, "switch rate after wrap");
    f.cycle(0.75f, 0.0f, 8, 4);
    f.inputs.duration_limit = 1;
    f.prepare();
    f.expect(4, "clock keeps duration over cap");
    check(get<float>(f.c, 0x58) == dt && f.c[0x9C] == yes, "crossing before cap");
    f.inputs.duration_limit = 16;
    put(f.o, 0x44, 0);
    f.prepare();
    f.expect(2, "cycle replaces gap");
    check(get<float>(f.c, 0x4C) == 102 * dt && get<float>(f.o, 0x24) == 102 * dt &&
              get<float>(f.actor, 0x20) == 102 * dt && f.c[2] == no,
          "estimated time publication");
    f.cycle(0.0f, 0.0625f);
    f.begin();
    f.prepare();
    f.expect(1, "cycle half-step tie counts");
    f.cycle(0.0f, 0.0600f);
    f.begin();
    f.prepare();
    f.expect(4, "cycle under half step ignored");
    check(get<float>(f.c, 0x58) == missing && f.c[2] == yes, "unresolved time");
    f.cycle(0, 0.5f);
    put(f.c, 0x54, 102 * dt);
    put(f.c, 0x6C, 106 * dt);
    f.begin();
    f.prepare();
    check(get<float>(f.c, 0x4C) == 102 * dt, "stamp replaces larger estimate");
    put(f.c, 0x228, 0.25f);
    f.begin();
    f.prepare();
    check(get<float>(f.c, 0x4C) == 106 * dt, "positive weight admits newer gate");
    put(f.c, 0x3C, 7);
    put(f.o, 0x28, 104 * dt);
    f.begin();
    f.prepare();
    check(get<float>(f.c, 0x4C) == 104 * dt && f.c[2] == no, "ceiling tie and mismatched identity");
    put(f.o, 0x28, 103 * dt);
    f.begin();
    f.prepare();
    check(get<float>(f.c, 0x4C) == 104 * dt && f.c[2] == yes, "ceiling rejects future candidates");
}

void corrections() {
    Fixture f;
    f.begin(102, 102);
    f.prepare();
    f.expect(1, "near pair missing cycle maps through indefinite conversion");
    f.cycle(0, 0.5f);
    f.prepare();
    f.expect(5, "near pair adds one tick to longer cycle");
    f.begin(102, 106);
    f.prepare();
    f.expect(2, "six ticks is outside near range");
    f.begin(99, 300);
    f.prepare();
    f.expect(5, "backwards time adds one");
    f.begin(100, 300);
    f.inputs.older = f.older;
    put(f.p, 0x58, 4 * dt);
    f.prepare();
    f.expect(5, "third row and repeated time");
    f.inputs.older = {};
    f.begin(104, 120);
    put(f.p, 0x44, 118);
    f.prepare();
    f.expect(2, "two missing ticks removed");
    put(f.p, 0x44, 120);
    f.prepare();
    f.expect(1, "nonpositive adjusted count clamped");
    f.p[0] = yes;
    f.prepare();
    f.expect(4, "previous reset bypasses clock gap");
}

void timing_flags() {
    Fixture f;
    f.begin(104, 109);
    f.prepare();
    check(f.o[0x3A] == no && f.c[0xE] == no && f.c[2] == no, "five ticks exactly");
    f.begin(104, 110);
    f.prepare();
    check(f.o[0x3A] == yes && f.c[0xE] == yes && f.c[2] == no, "six ticks, no reversal");
    f.begin(99, 99);
    f.prepare();
    check(f.o[0x3A] == yes && f.c[0xE] == yes && f.c[2] == yes, "clock reversal");
    put(f.o, 0x44, 0);
    f.begin(104, 109);
    f.prepare();
    check(f.o[0x3A] == no && f.c[0xE] == no && f.c[2] == yes, "preserve unresolved mark");
    put(f.o, 0x44, 1);
    for (int offset = -2; offset <= 2; ++offset) {
        f.begin(104, 300);
        put(f.o, 8, 77);
        put(f.p, 0x44, 296 + offset);
        f.prepare();
        const auto expected = offset == -1 || offset == 1 ? 300u : 77u;
        check(get(f.o, 8) == expected, "owner tick only on one-tick discrepancy");
    }
}

void vertical() {
    for (Word n = 1; n <= 33; ++n) {
        Fixture f;
        f.begin(106, 106);
        f.jump();
        const float k = float(n);
        put(f.c, 0x18, (100 * k - k * k * 0.5f) * dt);
        f.prepare();
        f.expect(n <= 32 ? n : 6, "paired vertical probes, thirty-two tick maximum");
    }
    Fixture t;
    t.jump();
    t.begin(106, 106);
    t.inputs.older = t.older;
    put(t.older, 0x4C, 105 * dt);
    put(t.c, 0x18, 99.5f * dt);
    t.prepare();
    t.expect(6, "third row must match previous proximity");
    put(t.older, 0x4C, 90 * dt);
    t.prepare();
    t.expect(1, "third row admits jump probe");
    put(t.c, 0x38, 3);
    t.prepare();
    t.expect(6, "duck bit mismatch");
}

void distance_and_speed() {
    Fixture f;
    put(f.p, 0x1C, 64.0f);
    put(f.c, 0x10, 7.5f);
    f.begin();
    f.prepare();
    f.expect(4, "ordinary clock rejects distance");
    put(f.o, 0x44, 0);
    f.prepare();
    f.expect(8, "missing estimate uses two-record distance");
    f.inputs.older = f.older;
    put(f.p, 0x50, 2 * dt);
    put(f.older, 0x10, -5.0f);
    f.prepare();
    f.expect(3, "three-record speed");
    put(f.c, 0x10, 50.0f);
    f.prepare();
    f.expect(4, "unforced out-of-range estimate discarded");
    f.begin(104, 300, true);
    f.prepare();
    f.expect(16, "forced upper bound");
    put(f.c, 0x10, 0.1f);
    f.prepare();
    f.expect(1, "forced lower bound");
    put(f.older, 0x10, 0.0f);
    f.prepare();
    f.expect(4, "stationary prior displacement");
    Fixture t;
    t.begin(104, 106);
    put(t.p, 0x44, 103);
    put(t.p, 0x1C, 64.0f);
    put(t.c, 0x10, 8.0f);
    t.prepare();
    t.expect(8, "two-tick catch-up threshold");
    put(t.p, 0x44, 102);
    t.prepare();
    t.expect(4, "prior tick tie disables catch-up");

    Fixture s;
    s.begin(101);
    put(s.c, 0x10, 350 * dt);
    s.prepare();
    check(!get(s.o, 0x2C), "strict speed threshold");
    put(s.c, 0x10, 360 * dt);
    put(s.p, 0x1C, 110.0f);
    s.prepare();
    check(!get(s.o, 0x2C), "strict speed difference");
    put(s.p, 0x1C, 109.0f);
    s.prepare();
    check(get(s.o, 0x2C) == 300, "speed anomaly stores server tick");
    put(s.o, 0x2C, 0);
    put(s.c, 0x10, 0.0f);
    put(s.c, 0x18, 9.0f);
    put(s.p, 0x38, 0);
    put(s.c, 0x38, 2);
    put(s.c, 0x5C, 1.0f);
    s.prepare();
    check(!get(s.o, 0x2C), "airborne crouch shift removed");
}
} // namespace

int main() {
    try {
        owner_defaults();
        receive_clock();
        baseline_and_gap();
        cycle_and_clock();
        corrections();
        timing_flags();
        vertical();
        distance_and_speed();
        std::cout << checks << " resolver timing checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "resolver timing: " << e.what() << '\n';
        return 1;
    }
}
