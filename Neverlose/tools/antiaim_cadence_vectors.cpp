// Deterministic inputs and answers from the authored cadence model.
// replay_antiaim_cadence.py reads one space-separated case per line.
#include "fc/antiaim_cadence.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <xmmintrin.h>

namespace {
using I = std::int32_t;
using U = std::uint32_t;
using Byte = std::uint8_t;
using Vec = fc::CadenceVector;

struct Effects final : fc::AntiAimCadenceEffects {
    bool transition{};
    int queries{};
    int pairs{};
    int seeds{};
    int draws{};
    U seed[2]{};
    I bound[2]{};
    I requested{};

    void random_seed(U value) override {
        if (seeds >= 2 || draws != seeds)
            throw std::logic_error("unexpected seed");
        seed[seeds++] = value;
    }

    I random_int(I low, I high) override {
        if (low || high < 1 || seeds != draws + 1)
            throw std::logic_error("unexpected draw");
        bound[draws++] = high;
        return std::min(requested, high);
    }

    fc::CadenceTrace trace_inputs() override {
        ++queries;
        fc::CadenceTrace t{};
        t.has_subject = t.enabled = transition;
        return t;
    }

    bool test_pair(const fc::CadencePair&, const fc::CadencePair&, const Vec&) override {
        return ++pairs == 2;
    }
};

template <class... Values> void emit(Values... v) {
    ((std::cout << ' ' << +v), ...);
}

void vector_bits(const Vec& v) {
    for (float item : v)
        emit(std::bit_cast<U>(item));
}

void state(const fc::AntiAimCadenceState& s, Byte p) {
    emit(s.reduction, s.seed, s.countdown, s.target, std::bit_cast<U>(s.speed_delta), s.active,
         s.full_limit);
    vector_bits(s.origin);
    emit(s.last_transition, s.pending, s.initial, s.blocker, s.consecutive, p);
}

U estimate(const Vec& v, bool spatial) {
    float sum = v[1] * v[1] + v[0] * v[0];
    if (spatial)
        sum += v[2] * v[2];
    return std::bit_cast<U>(_mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(sum))));
}

struct Case {
    fc::AntiAimCadenceInputs in{};
    fc::AntiAimCadenceState s{};
    Byte p{7};
    Effects fx{};
    bool first{};
    I mode{};
    bool queued{};
    I external{};
    bool second{};
    Byte local{};
    bool flag{};
    I allowance{};

    Case() {
        in.current = 1;
        in.hard_limit = 17;
        in.limit = 15;
        in.previous = 4;
        in.enabled = true;
        in.fake_lag = true;
        in.configured = 12;
        in.seed = 0xFEDCBA98u;
        in.flags = 1;
        in.tick_base = 101;
        in.stamp = 200;
        in.reference = 20;
        in.counter = 300;
        in.rate = 64;
        in.interval = 1.0f / 64;
        in.saved_origin = {8, 4, -2};
        s.seed = 0xA1234B67u;
        s.initial = 1;
        s.target = 9;
        s.last_transition = 10;
        s.consecutive = 0xFFFFFFFFu;
    }

    void run(std::string_view stage = "update") const {
        auto after = s;
        auto out = in;
        auto publication = p;
        auto effects = fx;
        if (stage == "limits")
            fc::resolve_anti_aim_limits(out, first, mode, queued, external, second);
        else if (stage == "reset")
            fc::reset_anti_aim_cadence(after);
        else if (stage == "precheck")
            fc::precheck_anti_aim_cadence(s, in, publication);
        else if (stage == "update")
            fc::update_anti_aim_cadence(after, in, publication, effects);
        else if (stage == "late")
            fc::limit_anti_aim_cadence(in, flag, publication);
        else if (stage == "override")
            fc::override_anti_aim_cadence(after, in, local, flag, allowance, publication);
        else if (stage == "finish")
            fc::finish_anti_aim_cadence(after, in, p, out.previous);
        else
            throw std::logic_error("unknown stage");

        std::cout << stage;
        state(s, p);
        emit(in.current, in.hard_limit, in.limit, in.previous, in.override_byte, in.override_countdown,
             in.blocked, in.enabled, in.duck, in.alternate, in.force, in.fake_lag, in.configured,
             in.variability, in.body_yaw, in.seed, in.buttons, in.flags, in.movement, in.freeze,
             in.actor_flag, in.tick_base, in.stamp, in.reference, in.counter, in.rate,
             std::bit_cast<U>(in.interval));
        vector_bits(in.origin);
        vector_bits(in.saved_origin);
        vector_bits(in.velocity);
        vector_bits(in.saved_velocity);
        const auto& w = in.weapon;
        emit(w.present, w.code, w.count, w.has_info, w.capacity, w.reserve, fx.transition, fx.requested,
             first, mode, queued, external, second, local, flag, allowance);
        state(after, publication);
        emit(out.hard_limit, out.limit, out.previous, effects.queries, effects.draws, effects.seed[0],
             effects.bound[0], effects.seed[1], effects.bound[1], estimate(in.velocity, false),
             estimate(in.saved_velocity, false), estimate(in.velocity, true),
             estimate(in.saved_velocity, true));
        std::cout << '\n';
    }
};

constexpr I low = std::numeric_limits<I>::min();
constexpr I high = std::numeric_limits<I>::max();

void limits() {
    for (bool second : {false, true}) {
        for (I value : {low, -1, 0, 1, 2, 3, 7, 16, 17, 18, 59, high}) {
            Case v;
            v.second = second;
            v.external = value;
            v.run("limits");
        }
        for (I mode : {-1, 0, 1, 2}) {
            for (bool queued : {false, true}) {
                Case v;
                v.first = true;
                v.second = second;
                v.queued = queued;
                v.mode = mode;
                v.run("limits");
            }
        }
    }
}

void stages() {
    for (int mask = 0; mask < 32; ++mask) {
        Case v;
        v.in.enabled = (mask & 1) != 0;
        v.in.blocked = (mask & 2) != 0;
        v.s.initial = (mask & 4) != 0;
        v.in.override_byte = (mask & 8) ? 5 : 0;
        v.in.weapon.present = (mask & 16) != 0;
        v.in.weapon.code = 0x40;
        v.s.blocker = v.s.pending = v.s.active = v.s.full_limit = 1;
        v.s.countdown = -1;
        v.s.origin = {1, 2, 3};
        v.s.speed_delta = 3.125f;
        v.s.reduction = 4;
        if (mask < 8)
            v.run("reset");
        for (I current : {13, 14, 15}) {
            v.in.current = current;
            v.run("precheck");
        }
        v.in.current = (mask & 4) ? 17 : 16;
        v.flag = (mask & 8) != 0;
        v.p = (mask & 16) ? 7 : 0;
        v.run("late");
        v.run("finish");
        v.in.duck = (mask & 8) != 0;
        v.in.alternate = (mask & 16) != 0;
        v.s.blocker = 0;
        v.in.current = 1;
        for (Byte local = 0; local < 3; ++local) {
            v.local = local;
            v.run("override");
        }
    }
    Case v;
    v.s.initial = 0;
    v.in.weapon.present = true;
    v.in.limit = low;
    v.in.weapon.code = 0x40;
    v.run("precheck");
    v.s.initial = 1;
    v.local = 1;
    v.in.limit = 15;
    for (I current : {14, 15, 16}) {
        v.in.current = current;
        for (I allowance : {-1, 0, 1}) {
            v.allowance = allowance;
            v.run("override");
        }
    }
}

void decisions() {
    for (I countdown : {-1, 0, 1, 2}) {
        for (I gate = 0; gate < 18; ++gate) {
            Case v;
            v.s.countdown = countdown;
            v.s.active = v.s.full_limit = 1;
            switch (gate) {
                case 0:
                    v.in.override_countdown = true;
                    break;
                case 1:
                    v.s.blocker = 1;
                    break;
                case 2:
                    v.in.override_byte = 231;
                    v.in.enabled = false;
                    break;
                case 3:
                    v.in.blocked = true;
                    break;
                case 4:
                    v.in.current = v.in.hard_limit;
                    v.in.enabled = false;
                    break;
                case 5:
                    v.in.force = true;
                    break;
                case 6:
                    v.in.duck = v.in.force = true;
                    break;
                case 7:
                    v.s.initial = 0;
                    v.in.force = true;
                    break;
                case 8:
                    v.in.fake_lag = false;
                    break;
                case 9:
                    v.in.limit = 1;
                    break;
                case 10:
                    v.in.flags = 0x40;
                    break;
                case 11:
                    v.in.movement = 8;
                    break;
                case 12:
                    v.in.freeze = true;
                    break;
                case 13:
                    v.in.alternate = true;
                    break;
                case 14:
                    v.in.alternate = true;
                    v.in.current = v.in.limit;
                    break;
                case 15:
                    v.in.enabled = false;
                    break;
                case 16:
                    v.s.pending = 1;
                    break;
                case 17:
                    v.in.actor_flag = true;
                    break;
            }
            v.run();
        }
    }

    for (I variability : {low, -101, -1, 0, 1, 99, 100, 101, 200, high}) {
        for (I countdown : {low, 0, 1, 2, high}) {
            Case v;
            v.in.current = 0;
            v.s.countdown = countdown;
            v.s.full_limit = v.s.active = 1;
            v.s.reduction = 123;
            v.in.variability = variability;
            v.fx.requested = 8;
            v.in.tick_base = 100;
            v.run();
        }
    }
    for (I configured : {-1, 0, 4, 12, 14, 15, 16, high}) {
        for (I reduction : {0, 1, 8, 12, high}) {
            for (I requested : {0, 1}) {
                Case v;
                v.s.active = 1;
                v.in.configured = configured;
                v.in.weapon.present = true;
                v.in.weapon.code = 0x40;
                v.s.reduction = reduction;
                v.in.previous = configured <= reduction ? 0 : 4;
                v.fx.requested = requested;
                v.run();
            }
        }
    }
    for (I previous : {0, 4, 11}) {
        Case v;
        v.in.current = 0;
        v.in.variability = 100;
        v.fx.requested = 12 - previous;
        v.in.previous = previous;
        v.in.counter = 10;
        v.run();
    }
}

void motion() {
    for (I tick : {low, -2147483600, -101, -100, -99, 0, 1, 99, 100, 101, 2147483600, high}) {
        Case v;
        v.in.tick_base = tick;
        v.run();
    }
    for (I dt : {-1, 0, 20, 21, 22, 23, high}) {
        Case v;
        v.s.last_transition = 0xFFFFFFFEu;
        v.in.counter = v.s.last_transition + static_cast<U>(dt);
        v.run();
    }
    for (float distance : {63.0f, 64.0f, 64.015625f}) {
        Case v;
        v.in.origin = {0, 0, distance};
        v.in.actor_flag = true;
        v.run();
        v.s.active = 1;
        v.run();
        v.s.countdown = 1;
        v.run();
    }
    for (I difference : {-5, -4, 0, 4, 5, low}) {
        for (I count : {0, 1}) {
            Case v;
            v.in.current = count;
            v.in.reference = 0xFFFFFFFEu;
            v.in.stamp = v.in.reference + static_cast<U>(difference);
            v.in.velocity = {0, 0, 4};
            v.run();
        }
    }
    for (float speed : {0.0f, 1.99f, 2.0f, 2.1f, 4.0f, 9.99f, 10.0f, 16.0f, 256.0f}) {
        Case v;
        v.in.velocity = {speed, 0, 0};
        v.run();
        v.in.body_yaw = 1;
        v.run();
        v.in.saved_velocity = {speed, 0, 0};
        v.run();
        v.in.saved_velocity = {0, speed, 0};
        v.run();
        v.s.countdown = 1;
        v.run();
    }
    for (int i = 0; i < 9; ++i) {
        Case v;
        v.in.buttons = 0x2000;
        v.in.weapon = {true, 0x40, 4, true, 12, 10, false};
        if (i == 0)
            v.in.weapon.count = -1;
        if (i == 1)
            v.in.weapon.capacity = 4;
        if (i == 2)
            v.in.weapon.reserve = 0;
        if (i == 3)
            v.in.weapon.has_info = false;
        if (i == 4)
            v.in.buttons = 0;
        if (i == 5)
            v.fx.transition = true;
        if (i == 6) {
            v.in.flags = 0;
            v.in.movement = 2;
        }
        if (i == 7) {
            v.in.flags = 0;
            v.in.movement = 3;
        }
        v.run();
    }
}
} // namespace

int main() {
    limits();
    stages();
    decisions();
    motion();
    return std::cout ? 0 : 1;
}
