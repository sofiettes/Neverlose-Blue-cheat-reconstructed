#include "fc/antiaim_targets.hpp"
#include "fc/antiaim_weapon.hpp"

#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>

namespace {

// Each line contains its synthetic inputs followed by the model's observations.
// Floats travel as unsigned binary32 words, including signed zero and NaN.
fc::AntiAimWeapon resolve(fc::AntiAimWeaponInputs inputs, std::uint32_t buttons = 0,
                          std::int32_t ticks = 0, float interval = 0.f) {
    fc::AntiAimWeapon weapon{};
    weapon.present = weapon.data_present = true;
    weapon.tick_base = ticks;
    fc::AntiAimCommand command{};
    command.buttons = buttons;
    fc::AntiAimFrame frame{};
    frame.interval = interval;
    fc::resolve_anti_aim_weapon(weapon, inputs, command, frame);
    return weapon;
}

void predicates() {
    for (const int item : {0, 0x1e, 0x1f, 0x3f, 0x40, 0x11f, 0x140, 0xffff}) {
        for (const int category : {-1, 0, 1, 8, 256}) {
            const auto w = resolve({static_cast<std::uint16_t>(item), category});
            std::cout << "W " << item << ' ' << category << ' ' << w.secondary_accepted
                      << ' ' << (w.secondary_accepted || w.item_64) << '\n';
        }
    }
    for (int reload = 0; reload < 256; ++reload) {
        const auto w = resolve({1, 1, static_cast<std::uint8_t>(reload)});
        std::cout << "R " << reload << ' ' << w.helper_block << '\n';
    }
}

void grenade(int pin, std::uint32_t buttons, std::int32_t ticks, float interval,
             float time, int held, int extra) {
    const auto w = resolve({0x2b, 9, 0, static_cast<std::uint8_t>(pin), time},
                           buttons, ticks, interval);
    // Held and extra only distinguish return values outside the projection.
    std::cout << "G " << pin << ' ' << buttons << ' ' << ticks << ' '
              << std::bit_cast<std::uint32_t>(interval) << ' '
              << std::bit_cast<std::uint32_t>(time) << ' ' << held << ' ' << extra
              << ' ' << w.timed_result << '\n';
}

void grenades() {
    constexpr float inf = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float boundary = 66.f / 64.f;
    for (const int pin : {0, 1, 255}) {
        for (const auto buttons : {0u, 1u, 0x800u, 0x801u, 0xfffff7feu, 0xffffffffu}) {
            for (float time : {-inf, -1.f, -0.f, 0.f, 0.125f, 1.f, std::nextafter(boundary, 0.f),
                               boundary, std::nextafter(boundary, inf), 2.f, inf, nan}) {
                grenade(pin, buttons, 64, 1.f / 64.f, time, 0, 0);
            }
        }
    }
    grenade(0, 0, 64, 1.f / 64.f, 0.f, 1, 0);
    grenade(0, 0, 64, 1.f / 64.f, 0.f, 1, 1);
    for (int ticks : {-65, -1, 0, 1, 64, 16777217, 16777219, 2147483647}) {
        for (float interval : {-1.f / 64.f, 0.f, 1.f / 128.f, 0.015f, inf, nan}) {
            grenade(0, 1, ticks, interval, 0.25f, 0, 0);
        }
    }
    grenade(0, 1, 16777217, 1.f, 16777218.f, 0, 0);
    grenade(0, 1, 16777219, 1.f, 16777220.f, 0, 0);
}

void eligibility(int local, bool dormant, int mode, int resource, int policy, int variant) {
    constexpr fc::AntiAimTeamPair pairs[] = {{-1, -1}, {2, 2}, {2, 258}, {0, -1}};
    constexpr std::uint8_t states[] = {0, 1, 2, 255};
    constexpr int policies[] = {0, 0, -1, 256}; // First entry is an absent variable.
    fc::AntiAimTargetFrame frame{};
    frame.local_token = static_cast<std::uint32_t>(local);
    fc::AntiAimTargetActor actor{};
    actor.entity.token = 1;
    actor.dormant = dormant;
    fc::AntiAimTargetEligibility in{};
    in.game_type = mode;
    in.survival = pairs[variant];
    in.active = pairs[(variant + 1) % 4];
    const auto teams = pairs[(variant + 3) % 4];
    const auto alive = states[(variant + 2) % 4];
    if (resource == 2) {
        in.resource_teams = teams;
        in.resource_alive = alive;
    }
    in.life_state = states[variant];
    in.teammates_are_enemies = policies[policy];
    fc::resolve_anti_aim_eligibility(actor, frame, in);
    std::cout << "E " << local << ' ' << dormant << ' ' << mode << ' '
              << in.survival.local << ' ' << in.survival.candidate << ' '
              << in.active.local << ' ' << in.active.candidate << ' '
              << resource << ' ' << teams.local << ' ' << teams.candidate << ' '
              << (policy != 0) << ' ' << in.teammates_are_enemies << ' '
              << +in.life_state << ' ' << +alive << ' ' << actor.blocked << ' '
              << actor.alive << '\n';
}

} // namespace

int main() {
    predicates();
    grenades();
    for (bool dormant : {false, true}) {
        for (int local : {0, 1}) eligibility(local, dormant, 6, 2, 2, 0);
        for (int mode : {6, 262})
            for (int resource : {0, 1, 2})
                for (int policy : {0, 1, 2, 3})
                    for (int variant : {0, 1, 2, 3})
                        eligibility(2, dormant, mode, resource, policy, variant);
    }
}
