// Authored inputs and outputs for differential replay. No original data dependency.
#include "fc/antiaim_owner.hpp"
#include <bit>
#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
using namespace fc;
using U = std::uint32_t;

U bits(float x) {
    return std::bit_cast<U>(x);
}

struct Draws final : AntiAimOwnerEffects {
    int draw{}, samples{}, seed_count{}, integers{};
    U sum{}, bounds{};

    std::uint8_t read_flag(AntiAimVetoFlag) override { return 0; }

    void write_published_byte(std::uint8_t) override {}

    bool environment_matches() override { throw std::logic_error("unexpected pending check"); }

    void command(std::string_view) override { throw std::logic_error("unexpected command"); }

    AntiAimSideEffects& sides() override { throw std::logic_error("unexpected probe"); }

    void seed(U value) override {
        ++seed_count;
        sum = sum * 257u + value;
    }

    int random_int(int low, int high) override {
        if (low != 0 || high < 1)
            throw std::logic_error("unexpected draw range");
        ++integers;
        bounds = bounds * 257u + static_cast<U>(high);
        return draw % (high + 1);
    }

    float random_float(float, float) override {
        constexpr std::array<float, 6> values{-7, 9, 3, 5, -12, 1};
        return values.at(static_cast<std::size_t>(samples++));
    }
};

template <class... Values> void emit(Values... values) {
    ((std::cout << values << ' '), ...);
    std::cout << '\n';
}

void one(int id, int pitch, int yaw, int mode, int phase, int draw, int body, int options, int requests,
         int count, int offset, int absolute, int speed, int gate, AntiAimState* chain = nullptr,
         int step = -1, int history = -1) {
    AntiAimCommand cmd{{15.f, 12.f, -4.f}, 0};
    AntiAimSettings c;
    c.enabled = true;
    c.pitch = static_cast<AntiAimPitch>(pitch);
    c.yaw = static_cast<AntiAimYaw>(yaw);
    c.modifier = static_cast<AntiAimModifier>(mode);
    c.amount = (id & 1) ? 41 : -57;
    c.yaw_offset = offset;
    c.body = body != 0;
    c.inverter = (id & 2) != 0;
    c.options = static_cast<U>(options);
    c.left = (id & 4) ? 28 : 60;
    c.right = (id & 8) ? 37 : 60;
    AntiAimState initial;
    auto& s = chain ? *chain : initial;
    if (step <= 0) {
        s.phase = static_cast<U>(phase);
        s.saved_yaw = 53.f;
    }
    AntiAimFrame f;
    f.stamp = 321;
    f.sequence = 105;
    f.maximum = 14;
    f.interval = 1.f / 64;
    f.count = count;
    f.writable = true;
    f.original_yaw = cmd.angles.yaw;
    f.restrict_angles = (id & 16) != 0;
    f.pitch_adjustment = 2.25f;
    f.target_valid = true;
    f.target_index = 9;
    f.target_entry = static_cast<U>(id % 3);
    f.animation.absolute_yaw = static_cast<float>(absolute);
    f.animation.velocity[0] = static_cast<float>(speed);
    f.animation.walk_run = .25f;
    f.animation.duck_amount = .625f;
    f.animation.yaw_min = -55;
    f.animation.yaw_max = 58;
    f.animation.eye_yaw = 42;
    f.animation.lower_body_yaw = -75;
    f.animation.time = 1.25f;
    if (chain) {
        f.stamp += static_cast<U>(step);
        f.sequence += static_cast<U>(step / 4);
        f.animation.time += static_cast<float>(step) * f.interval;
    }
    if (requests & 1) {
        s.inverter_stamp = f.stamp;
        s.inverter_request = (id & 1) != 0;
    }
    if (requests & 2)
        s.limit = {f.stamp, 24.5f};
    if (requests & 4)
        s.modifier = {f.stamp, 31.25f};
    if (requests & 8)
        s.pitch = {f.stamp, -34.5f};
    switch (gate) {
        case 1:
            f.command_present = false;
            break;
        case 2:
            f.disabled = true;
            break;
        case 3:
            c.enabled = false;
            break;
        case 4:
            f.movement = 8;
            break;
        case 5:
            f.flag_40 = true;
            break;
        case 6:
            f.frozen = true;
            f.freeze_end = 10;
            break;
        case 7:
            f.animation_present = false;
            break;
        case 8:
            f.movement = 9;
            cmd.buttons = 0x618;
            break;
        case 9:
            cmd.buttons = 0x20;
            break;
        case 10:
            f.interaction_property = true;
            break;
        case 11:
            f.interaction_property = s.interaction = true;
            break;
        case 12:
            f.interaction_property = s.interaction = c.extended = true;
            break;
        case 13:
            f.publication_blocked = true;
            break;
        case 14:
            f.forced = true;
            break;
        case 15:
            f.published = 0;
            break;
        case 16:
            s.veto.pending_stamp = f.sequence;
            f.published = 0;
            break;
        case 17:
            s.random_stamp = f.sequence;
            s.random_offset = 16;
            break;
        case 18:
            f.original_buttons = 0x618;
            break;
        case 19:
            f.writable = false;
            break;
    }
    Draws d;
    d.draw = draw;
    AntiAimWeapon weapon;
    std::array<AntiAimHistoryRow, 150> ring{};
    if (history >= 279) {
        const auto n = history - 279;
        weapon.present = true;
        weapon.count = n & 1 ? 6 : 0;
        weapon.tick_base = 64;
        weapon.timed_byte = (n & 2) != 0;
        weapon.timed_count = n & 4 ? 2 : 0;
        constexpr float times[]{0.875f, 1.f, 1.125f, 0.f};
        weapon.timed_time = times[(n >> 3) & 3];
        weapon.pitch_shift_enabled = (n & 32) != 0;
        f.restrict_angles = (n & 64) != 0;
        // A non-secondary weapon ignores button 0x800.
        cmd.buttons = n & 128 ? 0x800u : 0u;
    } else if (history >= 0) {
        const auto mask = history <= 150 ? 0 : history - 151;
        const auto age = history <= 150 ? history : 1 + mask % 7;
        const bool marked = history <= 150 || (mask & 1);
        const auto time = static_cast<float>(62 + mask % 4) / 64;
        if (age) {
            const auto stamp = f.stamp - static_cast<U>(age);
            ring[stamp % 150] = {stamp, time, marked};
            if (age < 150)
                ring[(stamp - 1) % 150] = {stamp - 1, 0, !marked};
        }
        weapon.history = ring;
        weapon.present = weapon.category_nine = weapon.timing_enabled = true;
        weapon.timing_stamp = f.stamp + static_cast<U>((mask & 4) != 0);
        weapon.ignore_stamp = (mask & 8) != 0;
        weapon.timing_allowed = (mask & 16) == 0;
        weapon.predicted_tick = 65;
        weapon.timed_result = (mask & 32) ? 1 : 2;
        f.external_count = 1;
        f.writable = (mask & 64) == 0;
        f.published = 7;
        cmd.buttons = (mask & 2) ? 0x805 : 4;
    }
    const auto r = anti_aim_owner(s, cmd, c, f, weapon, d);
    const auto ext = s.saved_extended.value_or(AntiAimAngles{});
    emit(id, pitch, yaw, mode, phase, draw, body, options, requests, count, offset, absolute, speed,
         gate, c.amount, c.inverter, c.left, c.right, f.restrict_angles, f.target_entry, step, history,
         bits(cmd.angles.pitch), bits(cmd.angles.yaw), bits(cmd.angles.roll), cmd.buttons, s.phase,
         s.last_stamp, s.inverter_active, s.interaction, bits(s.saved_yaw), bits(s.body.maximum),
         bits(s.body.minimum), bits(s.body.speed), bits(s.body.reference), bits(s.body.time),
         static_cast<int>(r.published), r.forced, s.saved_extended.has_value(), bits(ext.pitch),
         bits(ext.yaw), bits(ext.roll), d.seed_count, d.sum, d.integers, d.bounds, d.samples,
         s.random_stamp, bits(s.random_offset),
         r.exit == AntiAimExit::Weapon   ? 1
         : r.exit == AntiAimExit::Attack ? 2
                                         : 0);
}
} // namespace

int main() {
    int id = 0;
    for (int p = 0; p < 4; ++p)
        for (int y = 0; y < 3; ++y)
            for (int m = 0; m < 7; ++m)
                for (int i = 0; i < 4; ++i)
                    one(id++, p, y, m, i, 3 + i, 0, 0, 0, i, 145, 0, 0, 0);
    for (int mask = 0; mask < 16; ++mask)
        for (int opts = 0; opts < 16; ++opts)
            one(id++, 3, 1, 4, opts, opts, 1, opts, mask, opts % 5, -127 + mask * 15, opts * 24 - 180,
                opts % 3 == 0 ? 0 : 240, 0);
    for (int gate = 1; gate <= 19; ++gate)
        for (const auto count : {0, 3, 14})
            one(id++, 2, 1, 3, 4, 17, 1, 0, 0, count, -120, 25, 0, gate);
    for (int width : {3, 5})
        for (int rank = 0; rank < (width == 3 ? 6 : 120); ++rank)
            for (int column = 0; column < width; ++column)
                one(id++, 0, 2, width == 3 ? 5 : 6, column, rank, 0, 0, 0, 1, 0, 0, 0, 0);

    // Keep phase, timestamps, interaction and animation state over successive calls.
    AntiAimState chain;
    for (int step = 0; step < 256; ++step) {
        const int gate = step % 17 < 3 ? 10 : step % 23 == 0 ? 2 : 0;
        const int mode = step < 96 ? 3 : (step / 7) % 7;
        one(id++, step % 4, 1 + step % 2, mode, 6, step % 101, 1, (step / 5) % 16,
            step % 11 == 2 ? 15 : 0, step % 4, step % 301 - 150, (step * 13) % 360 - 180,
            (step * 19) % 281, gate, &chain, step);
    }
    for (int h = 0; h <= 150; ++h)
        one(id++, 1, 1, 0, 0, 0, 0, 0, 0, 0, -17, 0, 0, 0, nullptr, -1, h);
    for (int mask = 0; mask < 128; ++mask)
        for (const int count : {0, 3, 14})
            one(id++, 1, 1, 0, 0, 0, 0, 0, 0, count, -17, 0, 0, 0, nullptr, -1, mask + 151);
    for (int n = 0; n < 256; ++n)
        one(id++, 1, 1, 0, 0, 0, 0, 0, 0, 0, -17, 0, 0, 0, nullptr, -1, n + 279);
}
