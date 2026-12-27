#include "fc/antiaim_cadence.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

using I = std::int32_t;
using U = std::uint32_t;
using Byte = std::uint8_t;
using Vec = fc::CadenceVector;
using Pair = fc::CadencePair;
constexpr auto nan_value = std::numeric_limits<float>::quiet_NaN();

int checks{};

void check(bool value, const char* message) {
    ++checks;
    if (!value)
        throw std::runtime_error(message);
}

struct Fixture final : fc::AntiAimCadenceEffects {
    fc::AntiAimCadenceState s;
    fc::AntiAimCadenceInputs in;
    fc::CadenceTrace trace;
    Byte published = 7;
    I draw = 1;
    bool throw_draw{};
    int queries{};
    std::vector<I> bounds;
    std::vector<U> seeds;
    std::vector<Pair> pairs;
    std::vector<Vec> offsets;
    bool first_result{};
    bool second_result{true};

    Fixture() {
        s.initial = 1;
        s.target = 9;
        in.configured = 12;
        in.limit = 15;
        in.hard_limit = 17;
        in.current = 1;
        in.previous = 7;
        in.enabled = in.fake_lag = true;
        in.stamp = 100;
        in.flags = 1;
        in.movement = 2;
        in.rate = 64;
        in.counter = 101;
        in.tick_base = 51;
        in.interval = 1.0f / 64;
    }

    void random_seed(U seed) override { seeds.push_back(seed); }

    I random_int(I low, I high) override {
        check(low == 0 && high > 0 && seeds.size() == bounds.size() + 1, "seed/bounds order");
        bounds.push_back(high);
        if (throw_draw)
            throw std::logic_error("fixture draw");
        return draw;
    }

    fc::CadenceTrace trace_inputs() override {
        ++queries;
        return trace;
    }

    bool test_pair(const Pair& pair, const Pair& subject, const Vec& offset) override {
        check(subject == trace.subject, "trace subject");
        pairs.push_back(pair);
        offsets.push_back(offset);
        return pairs.size() == 1 ? first_result : second_result;
    }

    void run() { fc::update_anti_aim_cadence(s, in, published, *this); }
};

void limits() {
    fc::AntiAimCadenceInputs inputs;
    for (const bool second : {false, true}) {
        const I reserve = second ? 1 : 2;
        for (const bool queued : {false, true}) {
            for (const I mode : {-1, 0, 1, 2}) {
                fc::resolve_anti_aim_limits(inputs, true, mode, queued, 0, second);
                const I expected = mode == 1 && queued ? 3 : 7;
                check(inputs.hard_limit == expected && inputs.limit == expected - reserve,
                      "queue selects the hard limit, second rules read sets reserve");
            }
        }
        constexpr I low = std::numeric_limits<I>::min();
        constexpr I high = std::numeric_limits<I>::max();
        constexpr I cases[][2] = {{low, low}, {-1, -1}, {0, 59},  {1, 1},    {2, 2},
                                  {3, 3},     {17, 17}, {18, 17}, {high, 17}};
        for (const auto& pair : cases) {
            fc::resolve_anti_aim_limits(inputs, false, 1, true, pair[0], second);
            check(inputs.hard_limit == pair[1], "signed hard limit and zero exception");
            check(inputs.limit == (pair[1] > reserve ? pair[1] - reserve : 0), "limit floor");
        }
    }
}

void precheck() {
    for (U mask = 0; mask < 64; ++mask) {
        Fixture f;
        f.s.initial = (mask & 1u) ? 3 : 0;
        f.in.enabled = !(mask & 2u);
        f.in.blocked = (mask & 4u) != 0;
        f.in.override_byte = (mask & 8u) ? 2 : 0;
        f.in.weapon.present = (mask & 16u) != 0;
        f.in.weapon.code = 0x40;
        f.in.current = (mask & 32u) ? 14 : 13;
        fc::precheck_anti_aim_cadence(f.s, f.in, f.published);
        check(f.published == (!(mask & 15u) && mask != 48u ? 0 : 7), "precheck guards");
    }
    Fixture f;
    f.s.initial = 0;
    f.in.limit = std::numeric_limits<I>::min();
    f.in.weapon = {true, 0x40};
    fc::precheck_anti_aim_cadence(f.s, f.in, f.published);
    check(f.published == 0, "precheck decrement wraps");
    f.s.initial = 0xfe;
    f.s.blocker = f.s.pending = 1;
    f.s.consecutive = 32;
    fc::reset_anti_aim_cadence(f.s);
    check(f.s.initial == 0xfe && !f.s.target && !f.s.blocker && !f.s.pending && !f.s.consecutive,
          "receiver reset preserves +29");
}

void reseed() {
    for (I v = -100; v <= 100; ++v) {
        Fixture f;
        f.in.current = 0;
        f.in.seed = 0xfedcba98u;
        f.in.variability = v;
        f.in.saved_origin = {1, 2, 3};
        f.s.active = f.s.full_limit = 5;
        f.s.reduction = 4;
        f.s.countdown = 2;
        f.in.fake_lag = false;
        f.run();
        check(f.s.origin == f.in.saved_origin && !f.s.active && !f.s.full_limit, "opening reset");
        check(f.s.seed == f.in.seed && !f.s.target && f.s.countdown == 1, "opening fields");
        if (v == 100) {
            check(f.s.reduction == 1 && f.seeds == std::vector<U>{f.in.seed} &&
                      f.bounds == std::vector<I>{12},
                  "percentage draw before decision");
        } else {
            check(!f.s.reduction && f.bounds.empty(), "integer division precedes multiply");
        }
    }
    Fixture f;
    f.in.current = 0;
    f.in.configured = std::numeric_limits<I>::max();
    f.in.variability = 200;
    f.run();
    check(f.bounds.empty(), "wrapped negative high");
    f.in.configured = 9;
    f.in.seed = 77;
    f.s.reduction = 6;
    f.throw_draw = true;
    try {
        f.run();
        check(false, "missing draw failure");
    } catch (const std::logic_error&) {
        check(f.s.seed == 77 && f.s.reduction == 6 && !f.s.target, "retained opening writes");
    }
}

void priority() {
    for (U b = 0; b < 256; ++b) {
        Fixture f;
        f.in.enabled = false;
        f.in.blocked = true;
        f.in.force = true;
        f.s.countdown = 9;
        f.in.override_byte = static_cast<Byte>(b);
        f.run();
        check(f.published == b && f.s.pending == (b != 0) && !f.s.countdown, "raw override");
    }
    for (int gate = 0; gate < 7; ++gate) {
        Fixture f;
        if (gate == 0)
            f.in.duck = true;
        if (gate == 1)
            f.s.initial = 0;
        if (gate == 2)
            f.in.fake_lag = false;
        if (gate == 3)
            f.in.limit = 1;
        if (gate == 4)
            f.in.flags = 0x40;
        if (gate == 5)
            f.in.movement = 8;
        if (gate == 6)
            f.in.freeze = true;
        f.run();
        check(f.published == 7 && !f.queries && f.s.target == 9, "eligibility leaves byte");
        f.in.current = f.in.hard_limit;
        f.in.enabled = false;
        f.run();
        check(f.published == 1, "hard limit precedes all eligibility gates");
    }
    Fixture f;
    f.s.countdown = 4;
    f.in.force = true;
    f.run();
    check(f.published == 1 && !f.s.countdown, "forced write");
    f.in.force = false;
    f.in.override_countdown = true;
    f.s.countdown = 2;
    f.s.active = f.s.full_limit = 1;
    f.run();
    check(f.s.active && f.s.full_limit && f.s.countdown == 2 && !f.published,
          "override with outstanding countdown continues to target");
    f.s.countdown = 0;
    f.run();
    check(!f.s.active && !f.s.full_limit && !f.s.countdown && f.published == 1,
          "override at countdown zero clears active and full and forces publication");
    f.in.override_countdown = false;
    f.in.alternate = true;
    f.s.active = f.s.full_limit = 1;
    f.run();
    check(!f.published && !f.s.active && f.s.full_limit == 1, "alternate clears low byte");
    f.in.current = f.in.limit;
    f.run();
    check(f.published == 1, "alternate equality");
}

void thresholds() {
    Fixture f;
    f.in.velocity = {0, 0, 10};
    f.run();
    check(f.published == 1, "3D speed reaches ten");
    f.in.body_yaw = 1;
    f.published = 7;
    f.run();
    check(f.published == 7, "count equals raw body yaw");
    for (int delta = -6; delta <= 6; ++delta) {
        Fixture g;
        g.in.velocity = {4, 0, 0};
        g.in.reference = 2;
        g.in.stamp = 2u + static_cast<U>(delta);
        g.run();
        const bool near = std::abs(delta) <= 4;
        check(g.s.countdown == (near ? 2 : 0) && g.s.blocker == static_cast<Byte>(near),
              "wrapped recency");
        if (near) {
            check(g.published == 1 && g.s.target == 9, "recent stamp and positive count");
            g.in.current = 0;
            g.in.origin = {100, 0, 0};
            g.s.blocker = 0;
            g.run();
            check(g.s.countdown == 1 && g.s.full_limit && !g.published, "countdown skips distance");
        }
    }
    for (bool active : {false, true}) {
        for (float x : {64.0f, 64.01f, nan_value}) {
            Fixture g;
            g.s.active = active;
            g.in.origin = {x, 0, 0};
            g.run();
            check(g.published == (x > 64.0f ? 1 : (active ? 0 : 7)), "distance choices");
        }
    }
}

void target() {
    for (I configured : {-1, 0, 1, 5, 6, 50}) {
        for (I reduction : {0, 1, 9}) {
            for (I previous : {0, 1, 4}) {
                for (I coin : {0, 1}) {
                    Fixture f;
                    f.s.active = 1;
                    f.s.reduction = reduction;
                    f.s.seed = 505;
                    f.in.weapon = {true, 0x40};
                    f.in.configured = configured;
                    f.in.previous = previous;
                    f.in.limit = 6;
                    f.draw = coin;
                    f.run();
                    I expected = configured <= 0 ? 0 : (configured >= 5 ? 5 : configured);
                    expected = expected > reduction ? expected - reduction : 0;
                    const bool tie = reduction && expected == previous;
                    const bool random = tie && expected;
                    if (tie)
                        expected += (!expected || coin) ? 1 : -1;
                    check(f.s.target == expected, "adjusted target");
                    check(f.published == (expected > 1 ? 0 : 7), "reaching target preserves byte");
                    check(random ? f.bounds == std::vector<I>{1} && f.seeds == std::vector<U>{505}
                                 : f.bounds.empty(),
                          "tie draw");
                }
            }
        }
    }
}

void triggers() {
    for (I base : {-2147483600, -100, 0, 100, 2147483600}) {
        for (I offset : {-1, 0, 1}) {
            Fixture f;
            f.in.tick_base = base + offset;
            f.s.reduction = 4;
            f.run();
            check(f.s.full_limit == (offset == 0) && f.s.active == (offset == 0), "periodic");
        }
    }
    Fixture f;
    f.in.actor_flag = true;
    f.in.tick_base = 100;
    f.run();
    check(!f.s.active && f.published == 7, "actor flag precedes periodic");
    f.s.pending = 7;
    f.run();
    check(f.s.active && f.s.full_limit && !f.s.pending, "pending precedes actor flag");

    for (I trigger = 0; trigger < 11; ++trigger) {
        Fixture g;
        g.s.reduction = 4;
        if (trigger == 0)
            g.s.last_transition = 80;
        if (trigger == 1)
            g.in.flags = 0;
        if (trigger == 2) {
            g.in.velocity = {6, 0, 0};
            g.in.saved_velocity = {0, 6, 0};
        }
        if (trigger == 3) {
            g.in.velocity = {6, 0, 0};
            g.in.saved_velocity = {3, 0, 0};
        }
        if (trigger == 4) {
            g.in.weapon = {true, 0, 5, true, 6, 1};
            g.in.buttons = 0x2000;
        }
        if (trigger == 5) {
            g.in.weapon = {true, 0, 0, false, 0, 0, true};
            g.in.selection = 2;
        }
        if (trigger == 6) {
            g.in.limit = 16;
            g.in.velocity = g.in.saved_velocity = {256, 0, 0};
        }
        if (trigger == 7) {
            g.in.velocity = {3, 0, 0};
            g.in.saved_velocity = {nan_value, 0, 0};
        }
        if (trigger == 8)
            g.s.last_transition = 79;
        if (trigger == 9) {
            g.in.velocity = {6, 0, 0};
            g.in.saved_velocity = {3, 0, 0};
            g.s.speed_delta = 3;
        }
        if (trigger == 10) {
            g.in.limit = 16;
            g.in.velocity = g.in.saved_velocity = {255.99f, 0, 0};
        }
        g.run();
        check(g.s.active == (trigger < 8) && !g.s.full_limit, "non-full trigger");
        if (trigger < 8)
            check(g.s.target == 8, "reduction honored");
    }
    Fixture g;
    g.in.velocity = {6, 0, 0};
    g.in.saved_velocity = {3, 0, 0};
    g.run();
    check(std::fabs(g.s.speed_delta - 3.0f) < 0.00001f && g.s.active, "speed delta written last");
    g.s.active = 0;
    g.run();
    check(!g.s.active, "prior speed delta suppresses change");
    g.s.countdown = 1;
    g.run();
    check(g.s.active && g.s.full_limit, "positive countdown and horizontal speed");
}

void traces() {
    for (U mask = 0; mask < 4; ++mask) {
        Fixture f;
        f.in.velocity = {1, -2, 3};
        f.in.interval = 0.5f;
        f.in.origin = {0, 2, 4};
        f.in.saved_origin = {6, 4, 2};
        f.trace.enabled = f.trace.has_subject = true;
        f.trace.local = {Vec{1, 2, 3}, Vec{4, 5, 6}};
        f.trace.subject = {Vec{9, 8, 7}, Vec{6, 5, 4}};
        f.trace.has_vector = true;
        f.trace.vector = {1, 2, -3};
        f.trace.scale = 2;
        f.first_result = (mask & 1u) != 0;
        f.second_result = (mask & 2u) != 0;
        f.run();
        check(f.pairs.size() == (f.first_result ? 1u : 2u), "transition short circuit");
        check(f.pairs[0] == Pair{Vec{1.5f, 1, 4.5f}, Vec{4.5f, 4, 7.5f}}, "projected pair");
        check(f.offsets[0] == Vec{2, 4, -6}, "scaled offset");
        if (!f.first_result)
            check(f.pairs[1] == Pair{Vec{7, 4, 1}, Vec{10, 7, 4}}, "earlier pair");
        check(f.s.last_transition == (mask == 2 ? 101u : 0u), "false then true");
    }
    Fixture f;
    f.trace.enabled = f.trace.has_subject = true;
    f.in.origin[1] = nan_value;
    f.run();
    check(f.pairs.empty(), "unordered alone cannot trigger trace");
}

void late_writes() {
    Fixture f;
    fc::limit_anti_aim_cadence(f.in, true, f.published);
    check(f.published == 1, "late limit");
    fc::override_anti_aim_cadence(f.s, f.in, 0, true, 0, f.published);
    check(!f.published && f.s.blocker, "late zero overrides limit");
    f.s.consecutive = 5;
    fc::finish_anti_aim_cadence(f.s, f.in, f.published, f.in.previous);
    check(!f.s.consecutive && f.s.blocker && f.in.previous == 7, "retain previous");
    fc::override_anti_aim_cadence(f.s, f.in, 2, true, 0, f.published);
    check(f.published == 1, "OR must equal one");
    f.s.consecutive = std::numeric_limits<U>::max();
    fc::finish_anti_aim_cadence(f.s, f.in, f.published, f.in.previous);
    check(!f.s.consecutive && !f.s.blocker && f.in.previous == 1, "counter wraps");
    f.in.enabled = false;
    f.in.current = 4;
    fc::finish_anti_aim_cadence(f.s, f.in, 0, f.in.previous);
    check(f.s.consecutive == 1 && f.in.previous == 4, "disabled publication updates count");
}

} // namespace

int main() {
    try {
        limits();
        precheck();
        reseed();
        priority();
        thresholds();
        target();
        triggers();
        traces();
        late_writes();
        std::cout << checks << " cadence checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "check " << checks << " failed at " << e.what() << '\n';
        return 1;
    }
}
