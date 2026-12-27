#include "fc/antiaim_cadence.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <xmmintrin.h>

namespace fc {
namespace {

using State = AntiAimCadenceState;
using Inputs = AntiAimCadenceInputs;
using Effects = AntiAimCadenceEffects;
using Vec = CadenceVector;
using I = std::int32_t;
using U = std::uint32_t;

float horizontal_squared(const Vec& v) {
    return v[1] * v[1] + v[0] * v[0];
}

float squared(const Vec& v) {
    return v[2] * v[2] + (v[0] * v[0] + v[1] * v[1]);
}

float distance_squared(const Vec& a, const Vec& b) {
    return squared({a[0] - b[0], a[1] - b[1], a[2] - b[2]});
}

// One lane of the masked RSQRTPS refinement at 413C0AF1 and 413C1B18.
float refined_length(float sum) {
    if (!(std::fabs(sum) >= std::numeric_limits<float>::min()))
        return 0.0f;
    const float reciprocal = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(sum)));
    const float product = sum * reciprocal;
    return (product * reciprocal - 3.0f) * (-0.5f * product);
}

bool motion_changed(const Inputs& in, float delta) {
    const Vec& v = in.velocity;
    const Vec& w = in.saved_velocity;
    const float threshold = in.interval * 128.0f;
    const float speed = std::sqrt(horizontal_squared(v));
    if (!(speed > threshold))
        return false;

    constexpr float epsilon = std::numeric_limits<float>::epsilon();
    const float a = refined_length(horizontal_squared(v) + v[2] * v[2]) + epsilon;
    const float b = refined_length(horizontal_squared(w) + w[2] * w[2]) + epsilon;
    const float dot = (v[1] * w[1] + v[0] * w[0]) + v[2] * w[2];
    constexpr float alignment = std::bit_cast<float>(0x3F7FF605u);
    if (!(dot / (b * a) >= alignment))
        return true;
    return std::fabs(speed - (std::sqrt(horizontal_squared(w)) + delta)) > threshold;
}

// 413C3370 tries the projected pair first. Only a false result reaches
// the second call, which uses the pair translated to the saved origin.
bool transition(const Inputs& in, Effects& effects) {
    const auto t = effects.trace_inputs();
    if (!t.enabled || !t.has_subject)
        return false;
    bool different = false;
    for (std::size_t n = 0; n < 3; ++n) {
        const float a = in.origin[n];
        const float b = in.saved_origin[n];
        if (a < b || a > b)
            different = true; // UCOMISS/JNE ignores unordered
    }
    if (!different)
        return false;

    auto projected = t.local;
    auto earlier = t.local;
    Vec offset{};
    for (std::size_t n = 0; n < 3; ++n) {
        const auto shift = in.saved_origin[n] - in.origin[n];
        const auto step = in.velocity[n] * in.interval;
        if (t.has_vector)
            offset[n] = t.vector[n] * t.scale;
        for (std::size_t point = 0; point < 2; ++point) {
            projected[point][n] += step;
            earlier[point][n] += shift;
        }
    }
    return !effects.test_pair(projected, t.subject, offset) &&
           effects.test_pair(earlier, t.subject, offset);
}

bool weapon_change(const Inputs& in) {
    const auto& w = in.weapon;
    if (!w.present)
        return false;
    if ((in.buttons & 0x2000u) != 0 && w.count != -1 && w.has_info && w.capacity != w.count &&
        w.reserve > 0)
        return true;
    return in.selection > 0 && w.selected_differs;
}

bool activate(State& state, const Inputs& in, Effects& effects) {
    if (state.pending) {
        state.pending = 0;
        state.full_limit = 1;
    } else if (in.actor_flag) {
        return state.active != 0;
    } else if (in.tick_base % 100 == 0) {
        state.full_limit = 1;
    } else if (!state.active) {
        if (transition(in, effects)) {
            state.last_transition = in.counter;
            state.full_limit = 1;
        } else if (state.countdown > 0 && std::sqrt(horizontal_squared(in.velocity)) >= 2.0f) {
            state.full_limit = 1;
        } else {
            const auto elapsed = std::bit_cast<I>(in.counter - state.last_transition);
            const bool airborne = !(in.flags & 1u) && in.movement == 2;
            if (elapsed > in.rate / 3 && !airborne && !motion_changed(in, state.speed_delta) &&
                !weapon_change(in)) {
                const float advance = std::sqrt(horizontal_squared(in.velocity)) * in.interval;
                state.active =
                    static_cast<std::uint8_t>(static_cast<float>(in.limit) * advance >= 64.0f);
                return state.active != 0;
            }
        }
    }
    state.active = 1;
    return true;
}

I adjusted_limit(const Inputs& in) {
    const bool decrement = in.weapon.present && in.weapon.code == 0x40u;
    return std::bit_cast<I>(static_cast<U>(in.limit) - static_cast<U>(decrement));
}

I draw(Effects& effects, U seed, I high) {
    effects.random_seed(seed);
    return effects.random_int(0, high);
}

I target(const State& state, const Inputs& in, Effects& effects) {
    const auto cap = in.limit < 2 ? 1 : std::max(1, adjusted_limit(in));
    auto result = std::clamp(in.configured, 0, cap);
    if (state.reduction > 0 && !state.full_limit) {
        result = std::max(0, result - state.reduction);
        if (result == in.previous) {
            if (!result || draw(effects, state.seed, 1))
                ++result;
            else
                --result;
        }
    }
    return result;
}

bool recent(const Inputs& in) {
    const U difference = in.stamp - in.reference;
    return difference < 5u || 0u - difference < 5u;
}

// 413C1050. Force paths deliberately do not share the ordinary write
// guards, and reaching the target leaves the earlier publication intact.
void decide(State& s, const Inputs& in, std::uint8_t& published, Effects& effects) {
    if (in.override_byte || in.blocked) {
        s.countdown = 0;
        published = in.override_byte;
        if (in.override_byte)
            s.pending = 1;
        return;
    }
    if ((in.force && !in.duck && s.initial) || in.current >= in.hard_limit) {
        s.countdown = 0;
        published = 1;
        return;
    }
    if (!in.fake_lag || in.duck || !s.initial)
        return;
    if (s.blocker || (in.override_countdown && s.countdown == 0)) {
        s.active = s.full_limit = 0;
        published = 1;
        return;
    }
    if (in.limit < 2 || (in.flags & 0x40u) || in.movement == 8 || in.freeze)
        return;
    if (in.alternate) {
        s.active = 0;
        if (in.enabled)
            published = static_cast<std::uint8_t>(in.current >= in.limit);
        return;
    }
    if (!(std::sqrt(squared(in.saved_velocity)) >= 10.0f) && std::sqrt(squared(in.velocity)) >= 10.0f &&
        in.current > in.body_yaw) {
        if (in.enabled)
            published = 1;
        return;
    }
    if (!s.countdown && squared(in.velocity) >= 16.0f && recent(in)) {
        if (in.current > 0) {
            s.countdown = 2;
            s.blocker = 1;
            if (in.enabled)
                published = 1;
            return;
        }
        s.countdown = 1;
        s.active = s.full_limit = 1;
    }
    if (!activate(s, in, effects)) {
        if (distance_squared(s.origin, in.origin) > 4096.0f && in.enabled)
            published = 1;
        return;
    }
    s.target = target(s, in, effects);
    if (in.current >= s.target)
        return;
    const bool distant = !s.countdown && distance_squared(s.origin, in.origin) > 4096.0f;
    if (in.enabled)
        published = static_cast<std::uint8_t>(distant);
}

} // namespace

void resolve_anti_aim_limits(Inputs& inputs, bool first_valve, I queue_mode, bool queued, I external,
                             bool second_valve) {
    const I value = first_valve ? (queue_mode == 1 && queued ? 3 : 7) : external;
    inputs.hard_limit = value == 0 ? 59 : std::min(value, I{17});
    const I reserve = second_valve ? 1 : 2;
    inputs.limit = std::max(inputs.hard_limit, reserve) - reserve;
}

void reset_anti_aim_cadence(State& state) {
    const auto initial = state.initial;
    state = {};
    state.initial = initial;
}

void precheck_anti_aim_cadence(const State& state, const Inputs& in, std::uint8_t& published) {
    if (!state.initial && !in.override_byte && !in.blocked && in.current < adjusted_limit(in) &&
        in.enabled)
        published = 0;
}

void update_anti_aim_cadence(State& s, const Inputs& in, std::uint8_t& published, Effects& effects) {
    if (!in.current) {
        s.origin = in.saved_origin;
        s.active = s.full_limit = 0;
        s.countdown = s.countdown >= 2 ? s.countdown - 1 : 0;
        s.target = 0;
        s.seed = in.seed;
        // The signed quotient is formed before multiplying by the raw setting.
        const auto high =
            std::bit_cast<I>(static_cast<U>(in.variability / 100) * static_cast<U>(in.configured));
        s.reduction = high > 0 ? draw(effects, s.seed, high) : 0;
    }
    decide(s, in, published, effects);
    if (in.fake_lag) {
        const auto speed = refined_length(horizontal_squared(in.velocity));
        const auto saved = refined_length(horizontal_squared(in.saved_velocity));
        s.speed_delta = std::fabs(speed - saved);
    }
}

void limit_anti_aim_cadence(const Inputs& in, bool force_flag, std::uint8_t& published) {
    if ((in.current >= in.hard_limit || force_flag) && !in.blocked && in.enabled)
        published = 1;
}

void override_anti_aim_cadence(State& s, const Inputs& in, std::uint8_t local_byte, bool external_flag,
                               I allowance, std::uint8_t& published) {
    if (in.blocked || !in.enabled)
        return;
    if ((local_byte | static_cast<std::uint8_t>(external_flag)) != 1 || (s.initial && allowance > 0)) {
        published = 1;
    } else if (s.initial && !in.duck && !in.alternate && in.current < in.limit) {
        published = 0;
        s.blocker = 1;
    }
}

void finish_anti_aim_cadence(State& s, const Inputs& in, std::uint8_t published, I& previous) {
    if (!in.enabled || published) {
        previous = in.current;
        s.blocker = 0;
        ++s.consecutive;
    } else {
        s.consecutive = 0;
    }
}

} // namespace fc
