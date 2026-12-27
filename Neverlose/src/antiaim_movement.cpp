#include "fc/antiaim_movement.hpp"

#include <cmath>
#include <limits>
#include <xmmintrin.h>

namespace fc {
namespace {

constexpr std::uint32_t speed_button = 0x20000u;

float minimum(float a, float b) {
    // MINSS takes the second operand on equality or unordered input.
    return _mm_cvtss_f32(_mm_min_ss(_mm_set_ss(a), _mm_set_ss(b)));
}

bool ordered_nonzero(float value) {
    return value < 0.0f || value > 0.0f;
}

float square_length(float x, float y) {
    return y * y + x * x;
}

float root(float value) {
    return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(value)));
}

struct Refinement {
    float half, residual;
};

Refinement refine(float square) {
    const float r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
    const float residual = (square * r) * r + (-3.0f);
    return {r * (-0.5f), residual};
}

void scale(AntiAimMovementCommand& command, float factor) {
    command.forward *= factor;
    command.side *= factor;
}

float periodic_length(const AntiAimMovementCommand& command, const AntiAimSlowWalkState& state,
                      const AntiAimRescaleInputs& inputs, AntiAimMovementEffects& effects) {
    float base = state.fallback ? state.speed : state.requested;
    const float amplitude = state.fallback ? 20.0f : 6.0f;
    if (command.buttons & speed_button)
        base = minimum(base, 0.52f * state.speed);

    const float ticks = static_cast<float>(inputs.stamp % 10000);
    const float phase = (ticks * 5.0f) * inputs.interval;
    const float whole = static_cast<float>(effects.floor_phase(static_cast<double>(phase)));
    const float distance = std::fabs((phase + (-0.5f)) - whole);
    return base - distance * amplitude;
}

__m128 pair(float x, float y) {
    return _mm_setr_ps(x, y, 0.0f, 0.0f);
}

__m128 swap_pair(const __m128& xy) {
    return _mm_shuffle_ps(xy, xy, 0xe1);
}

// 41428143 and 414281D4 refine a length first, then its reciprocal.
// The destination packs right before forward and reverses the half product.
__m128 inverse_lengths(const AntiAimMovementBasis& basis, bool destination) {
    const auto x =
        destination ? pair(basis.right_x, basis.forward_x) : pair(basis.forward_x, basis.right_x);
    const auto y =
        destination ? pair(basis.right_y, basis.forward_y) : pair(basis.forward_y, basis.right_y);
    const auto square = _mm_add_ps(_mm_mul_ps(y, y), _mm_mul_ps(x, x));
    const auto estimate = _mm_rsqrt_ps(square);
    const auto root_estimate = _mm_mul_ps(square, estimate);
    const auto half = _mm_set1_ps(-0.5f);
    const auto scaled = destination ? _mm_mul_ps(half, root_estimate) : _mm_mul_ps(root_estimate, half);
    const auto residual = _mm_add_ps(_mm_mul_ps(root_estimate, estimate), _mm_set1_ps(-3.0f));
    const auto magnitude = _mm_andnot_ps(_mm_set1_ps(-0.0f), square);
    const auto normal = _mm_cmple_ps(_mm_set1_ps(std::numeric_limits<float>::min()), magnitude);
    constexpr float epsilon = std::numeric_limits<float>::epsilon();
    const auto length =
        _mm_add_ps(_mm_and_ps(normal, _mm_mul_ps(residual, scaled)), pair(epsilon, epsilon));
    const auto inverse = _mm_rcp_ps(length);
    const auto error = _mm_sub_ps(pair(1, 1), _mm_mul_ps(length, inverse));
    return _mm_add_ps(_mm_mul_ps(error, inverse), inverse);
}

float clamp_movement(float value) {
    // The lower bound branch also takes unordered comparisons.
    if (value > 450.0f)
        return 450.0f;
    return value >= -450.0f ? value : -450.0f;
}

std::uint32_t direction(float value, std::uint32_t positive, std::uint32_t negative) {
    // UCOMISS 0,value followed by JAE falls through on unordered input.
    if (!(value <= 0.0f))
        return positive;
    return value < 0.0f ? negative : 0u;
}

} // namespace

double AntiAimMovementEffects::floor_phase(double value) {
    return std::floor(value);
}

AntiAimSlowWalkState admit_anti_aim_slow_walk(AntiAimMovementCommand& command,
                                              const AntiAimSlowWalkInputs& inputs,
                                              AntiAimMovementEffects& effects) {
    AntiAimSlowWalkState state;
    state.speed = inputs.actor_speed;
    if (inputs.object_present) {
        if (const auto limits = effects.speed_limits()) {
            const float selected = inputs.alternate_limit ? limits->alternate : limits->primary;
            state.speed = minimum(state.speed, selected);
        }
    }

    const float square = square_length(inputs.velocity_x, inputs.velocity_y);
    const bool forced = inputs.mode != 0 || (inputs.duck && !inputs.duck_blocked);
    if (forced || (inputs.slow_walk && !(command.buttons & 4u))) {
        state.requested = 0.323f * state.speed;
        command.buttons &= ~speed_button;
        state.fallback = false;
    }
    state.velocity_length = root(square);
    return state;
}

AntiAimRescale rescale_anti_aim_movement(AntiAimMovementCommand& command,
                                         const AntiAimSlowWalkState& state,
                                         const AntiAimRescaleInputs& inputs,
                                         AntiAimMovementEffects& effects) {
    if (!ordered_nonzero(command.forward) && !ordered_nonzero(command.side))
        return AntiAimRescale::Unchanged;

    const bool periodic =
        inputs.periodic && !(inputs.blocked && inputs.paired_block) && inputs.body_yaw;
    if (!periodic && state.fallback)
        return AntiAimRescale::Unchanged;

    const float length = periodic ? periodic_length(command, state, inputs, effects) : state.requested;
    if (!ordered_nonzero(length)) {
        command.forward = command.side = 0.0f;
        return AntiAimRescale::Zeroed;
    }
    const float square = square_length(command.forward, command.side);
    if (!(square > 0.0f))
        return AntiAimRescale::Unchanged;

    // The ordinary and periodic products round at different points.
    const auto first = refine(square);
    if (!periodic) {
        scale(command, (length * first.half) * first.residual);
        return AntiAimRescale::Ordinary;
    }
    scale(command, length * (first.half * first.residual));
    const float next = square_length(command.forward, command.side);
    if (!(next > square))
        return AntiAimRescale::Periodic;

    // 41420DFC targets the original length using the already scaled pair.
    const auto second = refine(next);
    scale(command, (second.half * root(square)) * second.residual);
    return AntiAimRescale::Limited;
}

AntiAimMovementBasis anti_aim_movement_basis(const std::array<float, 3>& angles) {
    // Each multiply rounds to a float before widening for the math calls.
    constexpr float radians = 0.01745329238474369f;
    const double pitch = angles[0] * radians;
    const double yaw = angles[1] * radians;
    const double roll = radians * angles[2];
    const float sp = static_cast<float>(std::sin(pitch));
    const float cp = static_cast<float>(std::cos(pitch));
    const float sy = static_cast<float>(std::sin(yaw));
    const float cy = static_cast<float>(std::cos(yaw));
    const float sr = static_cast<float>(std::sin(roll));
    const float cr = static_cast<float>(std::cos(roll));
    const float tilt = sp * -sr;
    return {cp * cy, cp * sy, cr * sy + tilt * cy, tilt * sy - cr * cy};
}

bool correct_anti_aim_movement(AntiAimMovementCommand& command, const AntiAimCorrectionInputs& inputs) {
    bool changed = false;
    for (std::size_t i = 0; i < inputs.source.size(); ++i) {
        if (inputs.source[i] < inputs.destination[i] || inputs.source[i] > inputs.destination[i]) {
            changed = true;
            break;
        }
    }
    if (!changed || (!ordered_nonzero(command.forward) && !ordered_nonzero(command.side)) ||
        inputs.first_mode == 8 || inputs.second_mode == 9)
        return false;

    const auto& src = inputs.source_basis;
    const auto& dst = inputs.destination_basis;
    const auto source_scale = inverse_lengths(src, false);
    const auto dest_scale = inverse_lengths(dst, true);
    const auto off_diagonal = _mm_mul_ps(pair(dst.right_x, dst.forward_y), dest_scale);
    const auto diagonal = _mm_mul_ps(pair(dst.right_y, dst.forward_x), dest_scale);

    // Multiply the source axes by the command before applying their scales.
    const auto movement = pair(command.forward, command.side);
    const auto direct = _mm_mul_ps(pair(src.forward_x, src.right_y), movement);
    const auto cross = _mm_mul_ps(swap_pair(movement), pair(src.right_x, src.forward_y));
    const auto world =
        _mm_add_ps(_mm_mul_ps(direct, source_scale), _mm_mul_ps(cross, swap_pair(source_scale)));
    const auto numerator =
        _mm_sub_ps(_mm_mul_ps(world, diagonal), _mm_mul_ps(swap_pair(world), off_diagonal));
    const auto determinant = _mm_sub_ss(_mm_mul_ss(swap_pair(diagonal), diagonal),
                                        _mm_mul_ss(swap_pair(off_diagonal), off_diagonal));
    const auto inverse = _mm_div_ss(_mm_set_ss(1.0f), determinant);
    const auto result = _mm_mul_ps(_mm_shuffle_ps(inverse, inverse, 0), numerator);
    float forward = _mm_cvtss_f32(result);
    float side = _mm_cvtss_f32(swap_pair(result));

    // Even an in-range dominant component triggers the multiply and divide.
    if (ordered_nonzero(forward) && ordered_nonzero(side)) {
        if (std::fabs(side) > std::fabs(forward)) {
            const float capped = clamp_movement(side);
            forward = (capped * forward) / side;
            side = capped;
        } else {
            const float capped = clamp_movement(forward);
            side = (side * capped) / forward;
            forward = capped;
        }
    }
    command.forward = clamp_movement(forward);
    command.side = clamp_movement(side);
    return true;
}

void update_anti_aim_legs(AntiAimMovementCommand& command, const AntiAimLegInputs& inputs) {
    if (!inputs.actor_present || inputs.movement == 9)
        return;

    command.buttons &= ~0x618u;
    if (inputs.mode == 0) {
        command.buttons |= direction(command.forward, 0x08u, 0x10u);
        command.buttons |= direction(command.side, 0x400u, 0x200u);
    } else if (inputs.mode == 1 && (inputs.count <= 0 || (inputs.enabled && !inputs.published))) {
        command.buttons |= direction(command.forward, 0x10u, 0x08u);
        command.buttons |= direction(command.side, 0x200u, 0x400u);
    }
}

} // namespace fc
