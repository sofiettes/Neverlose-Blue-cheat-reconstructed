#include "fc/antiaim_owner.hpp"
#include "inverter_decision.hpp"
#include "turn16_quantization.hpp"

#include <bit>
#include <cmath>

namespace fc {
namespace {

using neverlose::recovered::normalize_rotation_pass;
using neverlose::recovered::quantize_turn16;
using neverlose::recovered::wrapped_angle_difference;

// MINSS/MAXSS choose the second operand on ties and unordered comparisons.
float lesser(float x, float y) {
    return x < y ? x : y;
}

float greater(float x, float y) {
    return x > y ? x : y;
}

float unit(float x) {
    return lesser(greater(x, 0.0f), 1.0f);
}

// 41575490 quantizes the two inputs separately. The last addition is not
// quantized or wrapped again. Crossing zero can therefore produce >360.
float approach(float target, float current, float rate) {
    const float end = quantize_turn16(target);
    const float start = quantize_turn16(current);
    const float distance = normalize_rotation_pass(end - start);
    const float step = greater(-rate, rate);
    if (distance > step)
        return start + step;
    if (!(distance >= -step))
        return start - step;
    return end;
}

float limited_speed(const AntiAimAnimation& a, float step) {
    const auto& past = a.prior_velocity;
    const auto& now = a.velocity;
    float x = now[0], y = now[1], z = now[2];
    const float dx = x - past[0], dy = y - past[1], dz = z - past[2];
    const float length = std::sqrt((dz * dz + dy * dy) + dx * dx);
    if (length > step || !(length >= -step)) {
        const float inverse = 1.0f / (length + std::numeric_limits<float>::epsilon());
        // The scalar X lane multiplies in a different order than the YZ pair.
        const float amount = (dx * step) * inverse;
        const float scale = inverse * step;
        if (length > step) {
            x = amount + past[0];
            y = scale * dy + past[1];
            z = scale * dz + past[2];
        } else {
            x = past[0] - amount;
            y = past[1] - scale * dy;
            z = past[2] - scale * dz;
        }
    }
    return lesser(std::sqrt(z * z + (x * x + y * y)), 260.0f);
}

} // namespace

bool anti_aim_use_near(float x, float y, std::span<const AntiAimUseTarget> targets) {
    for (const auto& target : targets) {
        if (!target.present || !target.active)
            continue;
        const float dx = x - target.x, dy = y - target.y;
        // JA continues only on an ordered, strictly greater squared distance.
        if (!(dy * dy + dx * dx > 3844.0f))
            return true;
    }
    return false;
}

bool anti_aim_angle_mode(const AntiAimModeInputs& in) {
    const bool low = (in.first != 1 && in.second != 2) || in.third != 0;
    const bool high = in.fourth != 0 || in.fifth != 6;
    return low && high && in.rules_flag;
}

bool limit_anti_aim_angles(AntiAimCommand& command, AntiAimAngles reference, bool mode) {
    if (!mode)
        return false;
    auto& angles = command.angles;
    const float roll = lesser(greater(angles.roll - reference.roll, -45.0f), 45.0f);
    const float yaw = normalize_rotation_pass(angles.yaw - reference.yaw);
    const float pitch =
        lesser(greater(normalize_rotation_pass(angles.pitch - reference.pitch), -89.0f), 89.0f);
    const float length = std::sqrt(pitch * pitch + (yaw * yaw + roll * roll));
    if (!(length > 29.0f))
        return false;
    const float inverse = 1.0f / length;
    angles.pitch = reference.pitch + (29.0f * pitch) * inverse;
    angles.yaw = reference.yaw + (29.0f * yaw) * inverse;
    angles.roll = (29.0f * roll) * inverse + reference.roll;
    // 41573730 wraps yaw and pitch. The final roll clamp has no wrap.
    angles.yaw = normalize_rotation_pass(angles.yaw);
    angles.pitch = lesser(greater(normalize_rotation_pass(angles.pitch), -89.0f), 89.0f);
    angles.roll = lesser(greater(angles.roll, -45.0f), 45.0f);
    command.buttons &= ~1u;
    return true;
}

void update_anti_aim_body(AntiAimBody& body, const AntiAimAnimation& a, float interval) {
    const float speed = limited_speed(a, interval * 2000.0f);
    const float maximum = a.weapon_speed ? greater(*a.weapon_speed, 0.001f) : 260.0f;
    const float duck_step = interval * 6.0f;
    float duck = lesser(greater(0.0f, a.duck_extra + a.duck_amount), 1.0f);
    const float delta = duck - a.duck;
    if (delta > duck_step)
        duck = duck_step + a.duck;
    else if (!(delta >= -duck_step))
        duck = a.duck - duck_step;
    duck = unit(duck);
    const float run = unit(speed / (0.52f * maximum));
    const float adjustment = (a.walk_run * -0.3f + -0.19999998807907104f) * run;
    float scale = 1.0f + adjustment;
    if (duck > 0) {
        const float crouch = unit(speed / (maximum * 0.34f));
        scale += (-0.5f - adjustment) * (duck * crouch);
    }
    body.maximum = a.yaw_max * scale;
    body.minimum = scale * a.yaw_min;
    body.speed = speed;

    float elapsed = a.time - body.time;
    if (elapsed < interval || elapsed > 1.0f)
        elapsed = interval;
    const float difference = wrapped_angle_difference(a.eye_yaw, body.reference);
    if (difference > body.maximum)
        body.reference = a.eye_yaw - std::fabs(body.maximum);
    else if (!(difference >= body.minimum))
        body.reference = a.eye_yaw + std::fabs(body.minimum);
    body.reference = normalize_rotation_pass(body.reference);
    body.reference = speed > 0.1f
                         ? approach(a.eye_yaw, body.reference, (a.walk_run * 20.0f + 30.0f) * elapsed)
                         : approach(a.lower_body_yaw, body.reference, elapsed * 100.0f);
    body.time = a.time;
}

std::optional<float> anti_aim_duck_height(float& saved_amount, bool active, float duck_amount,
                                          std::uint32_t window_bits, float origin_z) {
    if (active) {
        saved_amount = duck_amount;
    } else {
        if (!(saved_amount > 0))
            return std::nullopt;
        saved_amount = saved_amount < duck_amount ? 0.0f : duck_amount;
        if (!(saved_amount > 0))
            return std::nullopt;
    }
    const float x = std::bit_cast<float>(window_bits);
    const float height = (x * 36.0f - 54.0f) * (x * x) + 64.0f;
    return lesser(greater(height, 46.0f), 64.0f) + origin_z;
}

} // namespace fc
