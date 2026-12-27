#include "fc/resolver_timing.hpp"
#include "fc/resolver_admission.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <limits>
#include <xmmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;
using Int = std::int32_t;
using Inputs = ResolverTimingInputs;
constexpr float missing = std::numeric_limits<float>::max();

Int as_int(Word v) {
    return std::bit_cast<Int>(v);
}

Int integer(View v, Word at) {
    return as_int(get(v, at));
}

float number(View v, Word at) {
    return std::bit_cast<float>(get(v, at));
}

void write(Image dst, Word at, float value) {
    put(dst, at, std::bit_cast<Word>(value));
}

bool flag(View v, Word at) {
    require_size(v, at, 1);
    return v[at] != std::byte{};
}

// CVTTSS2SI also gives the original indefinite integer for the FLT_MAX
// duration sentinel when the near-tick branch reaches 4135783A.
Int nearest(float v) {
    return _mm_cvttss_si32(_mm_set_ss(v + 0.5f));
}

Word magnitude(Word value) {
    return as_int(value) < 0 ? 0u - value : value;
}

void duration(Image current, Int ticks, float seconds) {
    put(current, 0x40, static_cast<Word>(ticks));
    write(current, 0x50, seconds);
}

void replace_time(ResolverAnimationImages& images, const Inputs& in, float time) {
    write(images.owner, 0x24, time);
    write(images.current, 0x4C, time);
    if (in.simulation_time_offset)
        write(images.actor, *in.simulation_time_offset, time);
}

void baseline(ResolverAnimationImages& images, const Inputs& in, float dt) {
    if (in.resumed_tick) {
        const auto tick = as_int(static_cast<Word>(*in.resumed_tick) - 1);
        replace_time(images, in, float(tick) * dt);
    }
    write(images.owner, 0x20, number(images.owner, 0x24) - dt);
    const auto c = images.current;
    duration(c, 1, dt);
    mark(c, 0, true);
    mark(c, 4, in.update_mark && number(c, 0x4C) == number(c, 0x54));
}

// 41356CCC..41356E12. Use the previous playback rate until the cycle
// reaches one. Count an overshooting step on the half-step tie. The
// crossing flag compares with the count before applying the tick cap.
bool cycle_duration(Image c, View p, View owner, float dt, Int limit) {
    const auto old_rate = number(p, 0x340), rate = number(c, 0x340);
    if (old_rate <= 0 || rate <= 0)
        return false;
    auto phase = number(p, 0x344);
    auto target = number(c, 0x344);
    if (target < phase)
        target += 1;
    if (!(target > phase))
        return false;
    Int ticks = 0, crossing = -1;
    float speed = old_rate;
    while (target > phase) {
        const float step = speed * dt;
        const float next = phase + step;
        if (!(next > phase))
            throw std::invalid_argument("resolver cycle does not advance");
        phase = next;
        if (phase >= 1 && crossing == -1 && rate != old_rate)
            crossing = ticks;
        if (target >= phase || step * 0.5f >= phase - target)
            ++ticks;
        if (phase >= 1)
            speed = rate;
    }
    if (crossing != -1)
        mark(c, 0x9C, crossing + 1 == ticks);
    if (ticks <= 0)
        return false;
    ticks = std::min(ticks, limit);
    const float seconds = float(ticks) * dt;
    write(c, 0x58, seconds);
    if (!get(owner, 0x44) || number(owner, 0x24) <= number(owner, 0x1C))
        duration(c, ticks, seconds);
    return true;
}

// 41356E12..41356EEE, including the out-of-line branch at 413577B0.
// +54 replaces the cycle candidate. +6C competes with the resulting time.
void correct_clock(ResolverAnimationImages& images, const Inputs& in, bool cycle) {
    const auto c = images.current;
    const auto p = images.previous;
    const auto owner = images.owner;
    if (get(owner, 0x44))
        return;
    mark(c, 2, true);
    const auto ceiling = number(owner, 0x28), old = number(p, 0x4C);
    float chosen = missing;
    if (cycle && old < ceiling) {
        const auto predicted = old + number(c, 0x58);
        if (predicted <= ceiling)
            chosen = predicted;
    }
    const auto stamp = number(c, 0x54);
    if (get(c, 0x3C) == get(p, 0x3C) && stamp != number(p, 0x54) && stamp <= ceiling)
        chosen = stamp;
    const auto gate = number(c, 0x6C);
    if (number(p, 0x6C) != gate && (get(c, 0x38) & 1) && (!cycle || number(c, 0x228) > 0) &&
        gate <= ceiling && (chosen == missing || gate > chosen))
        chosen = gate;
    if (chosen == missing)
        return;
    mark(c, 2, false);
    replace_time(images, in, chosen);
}

float planar(float x, float y) {
    return std::sqrt(x * x + y * y);
}

// 41334060. Each of the four admissions below can independently reach
// the estimate. A forced estimate also enables clamping outside [1,limit].
void distance_duration(Image c, View p, View owner, const Inputs& in, bool cycle, float dt) {
    const float distance = planar(number(c, 0x10) - number(p, 0x10), number(c, 0x14) - number(p, 0x14));
    if (distance == 0)
        return;
    const auto after_two = [dt](View r) {
        return as_int(static_cast<Word>(nearest(number(r, 0x4C) / dt)) + 2);
    };
    const bool catch_up =
        after_two(c) >= integer(owner, 0x4C) && after_two(p) < integer(p, 0x44) && !flag(p, 0);
    const bool no_estimate = !get(owner, 0x44) && !cycle;
    const bool backwards = number(c, 0x4C) < number(p, 0x4C) && !flag(p, 2);
    const bool force = flag(owner, 0x38);
    if (!(catch_up || no_estimate || backwards || force))
        return;
    float speed;
    if (in.older.empty())
        speed = planar(number(p, 0x1C), number(p, 0x20));
    else {
        const auto inverse = 1.0f / number(p, 0x50);
        speed = planar((number(p, 0x10) - number(in.older, 0x10)) * inverse,
                       (number(p, 0x14) - number(in.older, 0x14)) * inverse);
    }
    if (speed == 0)
        return;
    const auto rounded = float(nearest(distance / (speed * dt)));
    const auto ticks = nearest(rounded);
    if (!force && (ticks < 1 || ticks > in.duration_limit))
        return;
    duration(c, std::clamp(ticks, 1, in.duration_limit),
             std::clamp(rounded * dt, dt, float(in.duration_limit) * dt));
}

// 41357557..41357727. Each pair of iterations applies a half step,
// a full step and a half step of gravity, with a height test in between.
Int vertical_duration(View c, View p, const ResolverStudioModel& model, float gravity, float dt) {
    if (number(c, 0x1BC) < number(p, 0x1BC) ||
        resolver_sequence_activity(model, integer(c, 0x1A8)) != 985 || get(c, 0x1A8) != get(p, 0x1A8) ||
        number(c, 0x5C) != number(p, 0x5C))
        return 0;
    const auto a = get(c, 0x38), b = get(p, 0x38);
    if (!(a & b & 1) || ((a ^ b) & 2))
        return 0;
    float z = number(p, 0x18), speed = number(p, 0x24);
    const auto step = gravity * dt, half = step * 0.5f, tolerance = step * dt;
    const auto target = number(c, 0x18);
    for (Int tick = 2; tick <= 32; tick += 2) {
        speed -= half;
        z += speed * dt;
        if (std::fabs(z - target) <= tolerance)
            return tick - 1;
        speed -= step;
        z += speed * dt;
        if (std::fabs(z - target) <= tolerance)
            return tick;
        speed -= half;
    }
    return 0;
}

void correct_duration(const ResolverAnimationImages& images, const ResolverStudioModel& model,
                      const Inputs& in, bool cycle, float dt) {
    const auto c = images.current;
    const auto p = images.previous;
    const auto owner = images.owner;
    const bool timed = get(owner, 0x44) != 0;
    const bool third = !in.older.empty();
    const float inverse = 1.0f / dt;
    // The pair is converted with a single reciprocal and two multiplies.
    // The third row is tested by a separate division at 41356FC1.
    const auto ct = static_cast<Word>(nearest(number(c, 0x4C) * inverse));
    const auto pt = static_cast<Word>(nearest(number(p, 0x4C) * inverse));
    const auto now = get(c, 0x44);
    const bool near_c = magnitude(ct - now) < 6, near_p = magnitude(pt - now) < 6;
    if (near_c != near_p) {
        if (!third ||
            (magnitude(static_cast<Word>(nearest(number(in.older, 0x4C) / dt)) - now) < 6) == near_p) {
            const auto found = vertical_duration(c, p, model, in.gravity, dt);
            if (found) {
                duration(c, found, float(found) * dt);
                return;
            }
        }
    }

    const float estimate = number(c, 0x58);
    const auto add_tick = [&] {
        const auto adjusted = estimate + dt;
        duration(c, nearest(adjusted / dt), adjusted);
    };
    if (near_c && near_p && estimate > number(c, 0x50)) {
        add_tick();
        return;
    }
    // A first unresolved record without a third row skips the equality
    // and backward-time probes. It can still use the distance estimate.
    if (timed || !flag(c, 2) || third) {
        const bool repeat = third && (timed || !flag(c, 2)) && now != get(p, 0x44) &&
                            number(c, 0x4C) == number(p, 0x4C) && estimate == number(p, 0x58);
        if (repeat || (!flag(p, 2) && number(p, 0x4C) > number(c, 0x4C))) {
            if (cycle)
                add_tick();
            else
                duration(c, 1, dt);
            return;
        }

        // 41357879 uses each row's own +44, unlike the first pair test.
        if ((timed || !flag(c, 2)) && !flag(p, 0)) {
            const Word old_gap = get(p, 0x44) - pt, new_gap = now - ct;
            const auto lost = as_int(old_gap - new_gap);
            if ((as_int(old_gap) >= 2 || as_int(new_gap) >= 2) && lost >= 2 && estimate != missing) {
                const auto ticks =
                    as_int(static_cast<Word>(nearest(estimate / dt)) - (old_gap - new_gap));
                duration(c, ticks, float(ticks) * dt);
                return;
            }
        }
    }
    distance_duration(c, p, owner, in, cycle, dt);
}

void update_origin_time(ResolverAnimationImages& images, const ResolverStudioModel& model) {
    const auto c = images.current;
    const auto p = images.previous;
    const auto seconds = number(c, 0x50);
    const auto inv = 1.0f / seconds;
    const auto shift = resolver_air_height_shift(images, model);
    const float x = (number(c, 0x10) - number(p, 0x10)) * inv;
    const float y = (number(c, 0x14) - number(p, 0x14)) * inv;
    const float z = (number(c, 0x18) - number(p, 0x18) - shift) * inv;
    const float speed = std::sqrt((z * z + x * x) + y * y);
    if (speed > 350) {
        const auto vx = number(p, 0x1C), vy = number(p, 0x20), vz = number(p, 0x24);
        if (speed - std::sqrt((vx * vx + vy * vy) + vz * vz) > 250)
            put(images.owner, 0x2C, get(c, 0x44));
    }
    write(images.owner, 0x20, number(c, 0x4C) - seconds);
}

// 41357A36..41357AD7. Record +02 is set on a reversal. The five-tick
// test writes only +0E and owner +3A, preserving any earlier +02 mark.
void publish_timing_flags(ResolverAnimationImages& images, float dt) {
    const auto c = images.current;
    const auto p = images.previous;
    const auto tick = get(c, 0x44);
    const auto time = number(c, 0x4C);
    const bool reversed = number(p, 0x4C) > time;
    if (reversed)
        mark(c, 2, true);
    const bool late = reversed || as_int(tick) > as_int(static_cast<Word>(nearest(time / dt)) + 5u);
    mark(images.owner, 0x3A, late);
    mark(c, 0xE, late);

    // The intervening duck-pattern stores belong to the pair producer.
    // TEST FFFFFFFD accepts zero and two after the addition of one.
    const Word adjusted = get(c, 0x40) - tick + get(p, 0x44) + 1;
    if (!(adjusted & 0xFFFFFFFDu))
        put(images.owner, 8, tick);
}

void receive_raw(Image o, Word raw) {
    put(o, 0x44, raw);
    put(o, 0x48, raw ? 0u : get(o, 0x48) + 1);
}
} // namespace

void initialize_resolver_owner_ordinary(Image o, Word token, Word index, Image proxy,
                                        Word proxy_token) {
    if (index > 64 || !token || !proxy_token)
        throw std::invalid_argument("invalid resolver owner allocation");
    require_size(o, 0, 0x156C);
    require_size(proxy, 0, 8);
    const auto clear = [&](Word begin, Word end) { std::memset(o.data() + begin, 0, end - begin); };
    // 4134D4D3..4134D54B. Preserve untouched gaps and external storage.
    clear(0, 0x41);
    put(o, 4, index);
    mark(o, 0x3E, true);
    put(o, 0x44, 0xFFFFFFFFu);
    clear(0x48, 0x54);
    clear(0x64, 0xB4);
    put(proxy, 4, 0);
    put(o, 0xA0, proxy_token);
    put(proxy, 0, token + 0xA0);

    // The full yaw ring is already zeroed by the initial C2Ch-byte fill.
    clear(0xB4, 0xD0C);
    put(o, 0xD0C, 1);
    clear(0xD10, 0xD5C);
    put(o, 0xD5C, 1);
    clear(0xD60, 0xD65);
    clear(0xD68, 0xD78);
    put(o, 0xD78, 0x4205F92Cu);
    clear(0xD7C, 0xDAD);
    clear(0xDB0, 0xDC1);
    clear(0xDC4, 0xEEC);
    write(o, 0xE7C, 1);
    write(o, 0xEAC, 1);
    put(o, 0xED4, 0x4206D2C4u); // 41B7F350, empty movement filter

    // 4134D6C5..4134D7B2. The record queue, interpolation vector and
    // worker pointer start empty. Each job has a partial initializer.
    clear(0xEE4, 0x1080);
    for (Word job : jobs) {
        clear(job, job + 0x34);
        mark(o, job + 0x31, true);
        clear(job + 0xF4, job + 0xFC);
    }
}

void receive_resolver_clock_ordinary(Image owner, Word raw, float received_time) {
    receive_raw(owner, raw);
    write(owner, 0x28, received_time);
}

float receive_resolver_clock_ordinary(ResolverAnimationImages& images, Word raw) {
    const auto owner = images.owner;
    const auto globals = images.globals;
    receive_raw(owner, raw);
    // 101E3B50. The epoch is a signed multiple of the network base,
    // staggered by the entity index. The two 256-tick wrap tests run in
    // order, so the exact half-period maps to the earlier tick.
    const auto index = integer(owner, 4);
    const auto period = integer(globals, 0x38), stagger = integer(globals, 0x3C);
    if (index < 1 || index > 64 || period <= 0 || stagger <= 0)
        throw std::invalid_argument("invalid resolver network clock");
    const auto now = get(globals, 0x1C);
    const auto quotient = as_int(now - static_cast<Word>(index % stagger)) / period;
    Word tick = static_cast<Word>(quotient) * static_cast<Word>(period) + raw;
    const Word low = now - 127, high = now + 127;
    if (as_int(tick) < as_int(low))
        tick += 256u + ((low - tick - 1) & 0xFFFFFF00u);
    if (as_int(tick) > as_int(high))
        tick -= 256u + ((tick - high - 1) & 0xFFFFFF00u);
    const auto value = float(as_int(tick)) * number(globals, 0x20);
    if (value != number(images.actor, 0x268))
        write(images.actor, 0x268, value);
    const auto received = number(images.actor, 0x268);
    write(owner, 0x28, received);
    return received;
}

void begin_resolver_timing_ordinary(ResolverAnimationImages& images, float received_time,
                                    Int server_tick, bool force_distance) {
    const auto o = images.owner;
    const auto c = images.current;
    mark(o, 0x38, force_distance);
    put(o, 0x1C, get(o, 0x24));
    write(o, 0x24, received_time);
    require_size(o, 0x39, 5);
    o[0x3B] = o[0x3A];
    o[0x3C] = o[0x3D];
    mark(o, 0x3D, false);
    mark(o, 0x39, false);
    mark(o, 0x3A, false);
    put(o, 0x50, get(o, 0x4C));
    put(o, 0x4C, static_cast<Word>(server_tick));
    write(c, 0x4C, received_time);
    put(c, 0x44, static_cast<Word>(server_tick));
    mark(c, 2, false);
    mark(c, 5, false);
    mark(c, 0, false);
}

void prepare_resolver_timing_ordinary(ResolverAnimationImages& images, const ResolverStudioModel& model,
                                      const Inputs& in) {
    const auto dt = number(images.globals, 0x20);
    if (!(dt > 0))
        throw std::invalid_argument("invalid resolver tick interval");
    if (images.previous.empty()) {
        baseline(images, in, dt);
        return;
    }
    if (in.duration_limit < 1)
        throw std::invalid_argument("invalid resolver tick limit");
    const auto o = images.owner;
    const auto c = images.current;
    const float gap = number(o, 0x24) - number(o, 0x1C);
    const auto ticks = nearest(gap / dt);
    if (ticks >= 1 && ticks <= 62)
        duration(c, ticks, gap);
    else
        duration(c, 1, dt);
    write(c, 0x58, missing);
    mark(c, 0x9C, false);
    const bool cycle = cycle_duration(c, images.previous, o, dt, in.duration_limit);
    correct_clock(images, in, cycle);
    correct_duration(images, model, in, cycle, dt);
    if (integer(c, 0x40) <= 0)
        duration(c, 1, dt);
    update_origin_time(images, model);
    publish_timing_flags(images, dt);
}

} // namespace fc
