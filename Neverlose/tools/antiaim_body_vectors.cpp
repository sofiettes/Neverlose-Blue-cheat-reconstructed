#include "fc/antiaim_owner.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>

namespace {
using Vec = std::array<float, 3>;
constexpr float tick = 1.f / 64.f;

struct Row {
    fc::AntiAimBody body{999, 998, 997, 11.75f, 1.f};
    fc::AntiAimAnimation a{};
    float interval{tick};
    int weapon{}; // Absent, no descriptor, primary, alternate.
    float cap{235.25f}, primary{255.f}, alternate{138.75f};

    Row() {
        a.time = 1.25f;
        a.eye_yaw = 48.375f;
        a.lower_body_yaw = -89.75f;
        a.yaw_min = -55.f;
        a.yaw_max = 58.f;
        a.walk_run = 0.25f;
    }

    void steady(float speed) { a.prior_velocity = a.velocity = {speed, 0.f, 0.f}; }
};

void word(float value) {
    std::cout << ' ' << std::bit_cast<std::uint32_t>(value);
}

void emit(const char* group, Row row) {
    auto& a = row.a;
    auto& b = row.body;
    std::cout << group << ' ' << row.weapon;
    for (float value : {row.cap, row.primary, row.alternate, row.interval})
        word(value);
    for (float value : a.prior_velocity)
        word(value);
    for (float value : a.velocity)
        word(value);
    for (float value : {a.duck, a.duck_extra, a.duck_amount, a.walk_run, a.yaw_min, a.yaw_max, a.time,
                        a.eye_yaw, a.lower_body_yaw, b.reference, b.time})
        word(value);

    // Resolve the property boundary independently of the model. The guest
    // runs the speed helper and the caller's separate floor instruction.
    if (row.weapon == 1)
        a.weapon_speed = row.cap;
    if (row.weapon >= 2) {
        const float selected = row.weapon == 2 ? row.primary : row.alternate;
        a.weapon_speed = selected < row.cap ? selected : row.cap;
    }
    const float resolved = a.weapon_speed.value_or(260.f);
    word(resolved > 0.001f ? resolved : 0.001f);
    fc::update_anti_aim_body(b, a, row.interval);
    for (float value : {b.maximum, b.minimum, b.speed, b.reference, b.time})
        word(value);
    std::cout << '\n';
}

void velocity_cases() {
    struct Motion {
        Vec prior, current;
    };

    const Motion motions[] = {
        {{}, {31.25f, 0.f, 0.f}},
        {{}, {std::nextafter(31.25f, 0.f), 0.f, 0.f}},
        {{}, {std::nextafter(31.25f, 40.f), 0.f, 0.f}},
        {{}, {0.f, -120.f, 0.f}},
        {{}, {0.f, 0.f, 200.f}},
        {{1.25f, -3.125f, 2.5f}, {130.5f, 91.25f, -71.f}},
        {{-8.125f, -5.f, -0.5f}, {8.75f, 15.625f, 32.5f}},
        {{100.f, -200.f, 300.f}, {-40.f, 60.f, -100.f}},
        {{180.f, 120.f, 0.f}, {135.f, 220.f, 192.f}},
        {{259.99f, 0.125f, -1.5f}, {260.f, 0.25f, 2.f}},
        {{0.00001f, 0.00002f, 0.00003f}, {0.00002f, 0.00001f, 0.00001f}},
        {{}, {std::numeric_limits<float>::quiet_NaN(), 1.f, -2.f}},
    };
    for (const auto& motion : motions) {
        for (float interval : {0.f, 1.f / 128.f, tick, 0.02f, 0.2f}) {
            Row row;
            row.interval = interval;
            row.a.prior_velocity = motion.prior;
            row.a.velocity = motion.current;
            emit("velocity", row);
        }
    }
}

void speed_cases() {
    for (int weapon : {0, 1, 2, 3}) {
        for (float cap : {-20.f, 0.f, std::nextafter(0.001f, 0.f), 0.001f, std::nextafter(0.001f, 1.f),
                          125.f, 200.f, 295.f}) {
            for (float speed : {0.0002f, 35.25f, 140.f, 260.5f}) {
                Row row;
                row.cap = cap;
                row.weapon = weapon;
                row.steady(speed);
                // With no weapon the actor cap is unused. Exercise different
                // animation limits on that arm, including two zero bounds.
                if (!weapon) {
                    row.a.yaw_min = cap <= 0.f ? 0.f : -14.125f;
                    row.a.yaw_max = cap == 0.f ? 0.f : 39.25f;
                }
                row.a.duck = row.a.duck_amount = 0.625f;
                emit("speed", row);
            }
        }
    }
}

void duck_cases() {
    constexpr Vec combinations[]{
        {0.f, 0.f, -1.f},          {0.f, 0.f, 0.f},          {0.f, 0.f, 6.f * tick},
        {0.5f, -0.125f, 0.53125f}, {0.5f, 0.125f, 0.46875f}, {0.75f, 0.f, 0.25f},
        {0.75f, 0.625f, 0.625f},   {1.f, 0.f, 1.f},          {-0.25f, 0.f, 0.5f},
        {1.5f, 0.f, 0.5f},
    };
    for (const auto& [duck, extra, amount] : combinations) {
        for (float walk : {0.f, 0.625f, 1.f}) {
            for (float speed : {0.f, 44.f, 0.34f * 235.25f, 0.52f * 235.25f, 260.f}) {
                Row row;
                row.weapon = 2;
                row.steady(speed);
                row.a.duck = duck;
                row.a.duck_extra = extra;
                row.a.duck_amount = amount;
                row.a.walk_run = walk;
                emit("duck", row);
            }
        }
    }
}

void reference_cases() {
    // Eye, old reference and lower-body yaw. Include exact asymmetric bounds,
    // wrap crossings, large turns and both unwrapped final step directions.
    const Vec turns[]{
        {58.f, 0.f, -20.f},         {55.f, 110.f, 150.f},      {59.f, 0.f, 20.f},
        {54.f, 110.f, -125.f},      {180.f, 0.f, 179.f},       {-180.f, 0.f, -179.f},
        {10.f, -0.125f, 10.f},      {-10.f, 0.125f, -10.f},    {179.f, -179.f, 179.f},
        {721.25f, -1080.5f, 719.f}, {0.002f, 0.004f, -0.002f},
    };
    for (const auto& [eye, reference, lower] : turns) {
        for (float time : {-0.5f, 0.f, std::nextafter(tick, 0.f), tick, 0.125f, 1.f,
                           std::nextafter(1.f, 2.f), 12.f}) {
            for (float speed : {0.f, 0.1f, std::nextafter(0.1f, 1.f), 127.5f}) {
                Row row;
                row.steady(speed);
                row.a.eye_yaw = eye;
                row.body.reference = reference;
                row.a.lower_body_yaw = lower;
                row.body.time = 0.f;
                row.a.time = time;
                emit("reference", row);
            }
        }
    }
}
} // namespace

int main() {
    velocity_cases();
    speed_cases();
    duck_cases();
    reference_cases();
}
