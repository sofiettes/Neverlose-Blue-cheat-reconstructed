#include "fc/antiaim_movement.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <xmmintrin.h>

namespace {

using Command = fc::AntiAimMovementCommand;
using Result = fc::AntiAimRescale;
using U = std::uint32_t;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
constexpr float infinity = std::numeric_limits<float>::infinity();
constexpr U buttons = 0xc5028619u;
int checks{};

void check(bool value, const char* message) {
    ++checks;
    if (!value)
        throw std::runtime_error(message);
}

bool same(float a, float b) {
    return std::bit_cast<U>(a) == std::bit_cast<U>(b);
}

struct Effects final : fc::AntiAimMovementEffects {
    int lookups{}, floors{};
    std::optional<fc::AntiAimSpeedLimits> limits;
    double phase{};

    std::optional<fc::AntiAimSpeedLimits> speed_limits() override {
        ++lookups;
        return limits;
    }

    double floor_phase(double value) override {
        ++floors;
        phase = value;
        return AntiAimMovementEffects::floor_phase(value);
    }
};

void admission() {
    for (U mask = 0; mask < 32; ++mask) {
        Effects effects;
        fc::AntiAimSlowWalkInputs inputs;
        inputs.actor_speed = 225.0f;
        inputs.velocity_x = -3.0f;
        inputs.velocity_y = 4.0f;
        inputs.mode = mask & 1u ? -7 : 0;
        inputs.duck = (mask & 2u) != 0;
        inputs.duck_blocked = (mask & 4u) != 0;
        inputs.slow_walk = (mask & 8u) != 0;
        const U before = buttons | (mask & 16u ? 4u : 0u);
        Command command{11, -7, before};
        const auto state = fc::admit_anti_aim_slow_walk(command, inputs, effects);
        const bool admitted = (mask & 1u) || (mask & 6u) == 2u || (mask & 24u) == 8u;
        check(state.fallback != admitted && state.speed == 225 && state.velocity_length == 5,
              "admission gates and velocity");
        check(same(state.requested, admitted ? 0.323f * 225.0f : 0.0f), "requested speed");
        check(command.buttons == (admitted ? before & ~0x20000u : before), "speed button only");
        check(command.forward == 11 && command.side == -7 && !effects.lookups && !effects.floors,
              "no movement or helper effect without object");
    }

    Effects effects;
    Command command{};
    fc::AntiAimSlowWalkInputs inputs;
    inputs.actor_speed = 150;
    inputs.slow_walk = inputs.object_present = true;
    auto admit = [&] { return fc::admit_anti_aim_slow_walk(command, inputs, effects); };
    check(admit().speed == 150, "missing object data");
    effects.limits = fc::AntiAimSpeedLimits{200, 125};
    check(admit().speed == 150, "actor wins");
    inputs.alternate_limit = true;
    const auto selected = admit();
    check(selected.speed == 125 && selected.requested == 125.0f * 0.323f, "alternate wins");
    inputs.actor_speed = nan_value;
    check(admit().speed == 125, "unordered first operand");
    inputs.actor_speed = 0;
    inputs.alternate_limit = false;
    effects.limits->primary = -0.0f;
    check(same(admit().speed, -0.0f), "minimum takes second zero");
    effects.limits->primary = nan_value;
    check(std::isnan(admit().speed) && effects.lookups == 6 && !effects.floors,
          "unordered second operand and lookup count");
}

void rescale_gates() {
    for (U mask = 0; mask < 32; ++mask) {
        Effects effects;
        const fc::AntiAimSlowWalkState state{55, 0, 27, (mask & 16u) != 0};
        const fc::AntiAimRescaleInputs inputs{(mask & 1u) != 0, (mask & 2u) != 0, (mask & 4u) != 0,
                                              (mask & 8u) != 0, -10001,           0.0625f};
        Command command{60, -80, 1};
        const auto result = fc::rescale_anti_aim_movement(command, state, inputs, effects);
        const bool periodic = (mask & 9u) == 9u && (mask & 6u) != 6u;
        const auto expected = periodic         ? Result::Periodic
                              : state.fallback ? Result::Unchanged
                                               : Result::Ordinary;
        check(result == expected && command.buttons == 1, "periodic and ordinary gates");
        check(!effects.lookups && effects.floors == (periodic ? 1 : 0), "periodic call gate");
        if (periodic)
            check(effects.phase == -0.3125, "signed remainder before interval");
        const float target =
            periodic ? (state.fallback ? 51.25f : 25.875f) : (state.fallback ? 100.0f : 27.0f);
        check(std::fabs(command.forward - 0.6f * target) < 0.00002f &&
                  std::fabs(command.side + 0.8f * target) < 0.00002f,
              "periodic amplitudes");
    }
}

void rescale_edges() {
    Effects effects;
    fc::AntiAimSlowWalkState state{100, 0, 0, false};
    fc::AntiAimRescaleInputs inputs{true, false, false, true, 0, 0.015625f};
    Command command;
    auto run = [&] { return fc::rescale_anti_aim_movement(command, state, inputs, effects); };
    command = {-0.0f, nan_value};
    check(run() == Result::Unchanged && same(command.forward, -0.0f) && same(command.side, nan_value) &&
              !effects.floors,
          "zero and unordered gate");
    command = {nan_value, 2};
    check(run() == Result::Unchanged && same(command.forward, nan_value) && command.side == 2 &&
              effects.floors == 1,
          "unordered squared length");
    command = {3, -4};
    state.requested = 3;
    check(run() == Result::Zeroed && same(command.forward, 0.0f) && same(command.side, 0.0f),
          "periodic zero");
    state.requested = 1;
    command = {3, -4};
    check(run() == Result::Periodic && std::fabs(command.forward + 1.2f) < 0.000001f &&
              std::fabs(command.side - 1.6f) < 0.000001f,
          "negative requested length");
    state.fallback = true;
    command = {200, 0, buttons};
    check(run() == Result::Periodic && std::fabs(command.forward - 42) < 0.00002f &&
              command.buttons == buttons,
          "fallback speed cap precedes subtraction");
    state.fallback = false;
    state.requested = 20;
    command = {200, 0, buttons};
    check(run() == Result::Periodic && std::fabs(command.forward - 17) < 0.00002f,
          "cap retains lower request");
    inputs.periodic = false;
    command = {1.0e-30f, 0};
    check(run() == Result::Unchanged && same(command.forward, 1.0e-30f), "square rounded to zero");
    for (float v : {nan_value, -0.0f, 0.0f}) {
        state.requested = v;
        command = {1, nan_value};
        check(run() == Result::Zeroed && same(command.forward, 0) && same(command.side, 0),
              "ordinary zero or unordered speed before length test");
    }
}

void stage_changes() {
    Effects effects;
    Command command{120, 0, buttons};
    fc::AntiAimSlowWalkInputs inputs;
    inputs.actor_speed = 100;
    inputs.slow_walk = true;
    auto state = fc::admit_anti_aim_slow_walk(command, inputs, effects);
    check(!state.fallback && !(command.buttons & 0x20000u), "admission clears speed button");

    // Separate caller effects can change both the request and current command.
    state.requested = 85;
    command = {0, -150, buttons};
    fc::AntiAimRescaleInputs rescale{true, false, false, true, 10000, 0.015625f};
    check(fc::rescale_anti_aim_movement(command, state, rescale, effects) == Result::Periodic &&
              effects.phase == 0 && std::fabs(command.side + 49) < 0.00002f && command.forward == 0,
          "fresh button, pair and local request at period boundary");
    fc::update_anti_aim_legs(command, {true, 2, 0});
    check(command.buttons == ((buttons & ~0x618u) | 0x200u), "legs read current pair");
}

// Use the host estimate, with forced binary32 rounding at every product.
// The three placements of the requested length are checked independently.
float product(float a, float b) {
    volatile float result = a * b;
    return result;
}

void check_products() {
    Effects effects;
    fc::AntiAimRescaleInputs inputs{false, false, false, true, 1, 0.1f};
    fc::AntiAimSlowWalkState state{200, 0, 0, false};
    for (float length : {0.07f, 11.31f, 24.375f, 657.3f, -250.25f}) {
        state.requested = length;
        const Command initial{23.75f, -41.0625f, 1};
        const float q = product(initial.side, initial.side) + product(initial.forward, initial.forward);
        const float r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(q)));
        const float residual = product(product(q, r), r) - 3.0f;
        Command command = initial;
        inputs.periodic = false;
        const float ordinary = product(product(length, -0.5f * r), residual);
        check(fc::rescale_anti_aim_movement(command, state, inputs, effects) == Result::Ordinary &&
                  same(command.forward, product(initial.forward, ordinary)) &&
                  same(command.side, product(initial.side, ordinary)),
              "ordinary product order");

        inputs.periodic = true; // phase exactly 0.5, so there is no subtraction
        command = initial;
        const auto result = fc::rescale_anti_aim_movement(command, state, inputs, effects);
        const float periodic = product(length, product(-0.5f * r, residual));
        float x = product(initial.forward, periodic);
        float y = product(initial.side, periodic);
        if (std::fabs(length) > 100) {
            check(result == Result::Limited, "growth requires a second write");
            const float q2 = product(y, y) + product(x, x);
            const float r2 = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(q2)));
            const float corrected =
                product(product(-0.5f * r2, std::sqrt(q)), product(product(q2, r2), r2) - 3.0f);
            x = product(x, corrected);
            y = product(y, corrected);
        } else {
            check(result == Result::Periodic, "shrink writes once");
        }
        check(same(command.forward, x) && same(command.side, y), "periodic product order");
    }
}

void correction_gates() {
    fc::AntiAimCorrectionInputs inputs;
    inputs.source_basis = {1, 0, 0, -1};
    inputs.destination_basis = {0, 1, 1, 0};
    for (U mask = 0; mask < 32; ++mask) {
        inputs.destination = {mask & 1u ? 5.0f : nan_value, mask & 2u ? 90.0f : -0.0f,
                              mask & 4u ? 2.0f : 0.0f};
        inputs.first_mode = (mask & 8u) ? 8 : 9;
        inputs.second_mode = (mask & 16u) ? 9 : 8;
        Command command{120, -40, buttons};
        const bool admitted = mask > 0 && mask < 8;
        check(fc::correct_anti_aim_movement(command, inputs) == admitted && command.buttons == buttons,
              "angle comparison and independent mode reads");
        check(std::fabs(command.forward - (admitted ? 40 : 120)) < 0.00005f &&
                  std::fabs(command.side - (admitted ? 120 : -40)) < 0.00005f,
              "quarter turn");
    }

    inputs.first_mode = inputs.second_mode = 2;
    Command command{nan_value, -0.0f, buttons};
    check(!fc::correct_anti_aim_movement(command, inputs) && same(command.forward, nan_value) &&
              same(command.side, -0.0f),
          "unordered and zero movement bypass");
    command = {1, 0, buttons};
    inputs.destination_basis = {};
    check(fc::correct_anti_aim_movement(command, inputs) && command.forward == -450 &&
              command.side == -450,
          "singular zero basis reaches unordered low clamps");
    inputs.destination_basis = inputs.source_basis;
    command = {nan_value, 2, buttons};
    check(fc::correct_anti_aim_movement(command, inputs) && command.forward == -450 &&
              command.side == -450,
          "one ordered nonzero component admits unordered pair");
}

void correction_limits() {
    fc::AntiAimCorrectionInputs inputs;
    inputs.destination[2] = 4;
    inputs.source_basis = inputs.destination_basis = {1, 0, 0, -1};

    struct Case {
        float x, y, expected_x, expected_y;
    };

    const Case cases[] = {{900, -450, 450, -225},
                          {300, -900, 150, -450},
                          {-800, 800, -450, 450},
                          {-900, 0, -450, 0},
                          {0, 900, 0, 450}};
    for (const auto& test : cases) {
        Command command{test.x, test.y, buttons};
        check(fc::correct_anti_aim_movement(command, inputs) && command.buttons == buttons &&
                  std::fabs(command.forward - test.expected_x) < 0.0001f &&
                  std::fabs(command.side - test.expected_y) < 0.0001f,
              "proportional movement cap");
    }
}

// A scalar reference for the two low packed lanes, including the masked
// subnormal length and the second estimate after epsilon is added.
float axis_scale(float x, float y) {
    const float q = product(y, y) + product(x, x);
    float length = 0;
    if (q >= std::numeric_limits<float>::min()) {
        const float estimate = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(q)));
        const float approx = product(q, estimate);
        length = product(product(approx, estimate) - 3.0f, -0.5f * approx);
    }
    length += std::numeric_limits<float>::epsilon();
    const float r = _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(length)));
    return product(1.0f - product(length, r), r) + r;
}

void correction_products() {
    fc::AntiAimCorrectionInputs inputs;
    inputs.destination[1] = -52;
    inputs.destination_basis = {0.35f, -0.73f, -0.51f, -0.27f};
    const auto& d = inputs.destination_basis;
    const float f = axis_scale(d.forward_x, d.forward_y);
    const float r = axis_scale(d.right_x, d.right_y);
    const float a = d.forward_x * f, b = d.right_x * r;
    const float c = d.forward_y * f, e = d.right_y * r;
    const float inverse = 1.0f / (product(a, e) - product(c, b));
    for (float scale : {1.0f, 0.001f, 1.0e-7f, 1.0e-20f, 0.0f}) {
        inputs.source_basis = {0.87f * scale, 0.042f * scale, 0.06f, -0.43f};
        const auto& s = inputs.source_basis;
        const float sf = axis_scale(s.forward_x, s.forward_y);
        const float sr = axis_scale(s.right_x, s.right_y);
        for (float side : {18.25f, -19.7f, 100.0f, -201.43f}) {
            Command command{77.123f, side, buttons};
            const float x = product(product(s.forward_x, command.forward), sf) +
                            product(product(side, s.right_x), sr);
            const float y = product(product(s.right_y, side), sr) +
                            product(product(command.forward, s.forward_y), sf);
            float expected_x = product(inverse, product(x, e) - product(y, b));
            float expected_y = product(inverse, product(y, a) - product(x, c));
            if (std::fabs(expected_y) > std::fabs(expected_x))
                expected_x = product(expected_y, expected_x) / expected_y;
            else
                expected_y = product(expected_y, expected_x) / expected_x;
            check(fc::correct_anti_aim_movement(command, inputs) && same(command.forward, expected_x) &&
                      same(command.side, expected_y),
                  "packed basis scales, projection and in-range dominant product order");
        }
    }
}

void legs() {
    for (U mask = 0; mask < 16; ++mask) {
        for (int count : {-1, 0, 1}) {
            for (int mode : {-1, 0, 1, 2, 3}) {
                fc::AntiAimLegInputs inputs;
                inputs.actor_present = (mask & 1u) != 0;
                inputs.movement = (mask & 2u) ? 9 : 2;
                inputs.enabled = (mask & 4u) != 0;
                inputs.published = (mask & 8u) != 0;
                inputs.count = count;
                inputs.mode = mode;
                Command command{1, -2, buttons};
                fc::update_anti_aim_legs(command, inputs);
                U expected = buttons;
                if ((mask & 3u) == 1u) {
                    expected &= ~0x618u;
                    if (!mode)
                        expected |= 0x208u;
                    if (mode == 1 && (count <= 0 || (mask & 12u) == 4u))
                        expected |= 0x410u;
                }
                check(command.buttons == expected, "leg movement clear and gate order");
            }
        }
    }

    struct Lane {
        float value;
        U forward, side;
    };

    const Lane cases[] = {{0, 0, 0},
                          {-0.0f, 0, 0},
                          {1, 8, 0x400},
                          {-1, 16, 0x200},
                          {infinity, 8, 0x400},
                          {-infinity, 16, 0x200},
                          {nan_value, 8, 0x400}};
    for (const auto& x : cases) {
        for (const auto& y : cases) {
            for (int mode : {0, 1}) {
                Command command{x.value, y.value, buttons};
                fc::update_anti_aim_legs(command, {true, 2, mode});
                U directions = x.forward | y.side;
                if (mode == 1)
                    directions = ((directions & 0x208u) << 1) | ((directions & 0x410u) >> 1);
                check(command.buttons == ((buttons & ~0x618u) | directions) &&
                          same(command.forward, x.value) && same(command.side, y.value),
                      "leg masks and unchanged pair");
            }
        }
    }
}

} // namespace

int main() {
    try {
        admission();
        rescale_gates();
        rescale_edges();
        stage_changes();
        check_products();
        correction_gates();
        correction_limits();
        correction_products();
        legs();
        std::cout << checks << " anti-aim movement checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Check " << checks << " failed at " << error.what() << '\n';
        return 1;
    }
}
