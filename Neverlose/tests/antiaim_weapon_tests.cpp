#include "fc/antiaim_weapon.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {

int checks{};

void check(bool value, const char* message) {
    ++checks;
    if (!value)
        throw std::runtime_error(message);
}

void throw_window() {
    fc::AntiAimWeaponInputs inputs;
    constexpr float interval = 1.0f / 64.0f;
    constexpr float boundary = 1.0f + 2.0f * interval;
    constexpr float infinity = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    auto matches = [&](float throw_time) {
        inputs.throw_time = throw_time;
        return fc::anti_aim_throw_result_one(inputs, 0, 64, interval);
    };
    check(matches(std::nextafter(boundary, 0.0f)), "one ULP inside");
    check(!matches(boundary), "strict two-tick comparison");
    check(!matches(std::nextafter(boundary, infinity)), "one ULP outside");
    check(matches(1.0f) && matches(0.25f), "current and past throw");
    for (float value : {0.0f, -0.0f, -1.0f, infinity, -infinity, nan})
        check(!matches(value), "invalid throw time");
    inputs.throw_time = 16777218.0f;
    check(!fc::anti_aim_throw_result_one(inputs, 1, 16777217, 1.0f),
          "tick base is converted to binary32 before multiplication");
    inputs.throw_time = 0.01f;
    check(fc::anti_aim_throw_result_one(inputs, 1, -1, interval), "signed tick base near zero");
    check(!fc::anti_aim_throw_result_one(inputs, 1, -2, interval), "negative tick outside window");
    check(!fc::anti_aim_throw_result_one(inputs, 1, 64, nan), "unordered final comparison");
}

void button_filter() {
    fc::AntiAimWeaponInputs inputs;
    inputs.throw_time = 1.0f;
    for (unsigned pin = 0; pin < 256; ++pin) {
        inputs.pin_pulled = static_cast<std::uint8_t>(pin);
        for (const auto buttons : {0u, 1u, 0x800u, 0x801u, 0xfffff7feu}) {
            const bool attack = buttons == 1 || buttons == 0x800 || buttons == 0x801;
            check(fc::anti_aim_throw_result_one(inputs, buttons, 1, 1.0f) == (pin == 0 || attack),
                  "either attack bit or pin byte clear");
        }
    }
}

void snapshot() {
    fc::AntiAimWeapon weapon;
    fc::AntiAimWeaponInputs inputs;
    fc::AntiAimCommand command;
    fc::AntiAimFrame frame;
    const std::array<fc::AntiAimHistoryRow, 150> history{};
    weapon.history = history;
    weapon.tick_base = 64;
    weapon.timed_result = 4;
    weapon.timing_enabled = true;
    frame.interval = 1.0f / 64.0f;
    frame.original_buttons = 1;
    inputs.pin_pulled = 3;
    inputs.throw_time = 1.0f;
    inputs.category = 9;
    auto resolve = [&] { fc::resolve_anti_aim_weapon(weapon, inputs, command, frame); };
    resolve();
    check(!weapon.category_nine && weapon.timed_result == 4, "missing weapon preserves snapshot");
    weapon.present = true;
    weapon.data_present = false;
    resolve();
    check(!weapon.category_nine && weapon.timed_result == 4, "absent descriptor");
    weapon.data_present = true;
    resolve();
    check(weapon.category_nine && !weapon.timed_result, "current buttons take precedence");
    command.buttons = 0x800;
    resolve();
    check(weapon.timed_result == 1, "category nine sets owner result");
    for (const int category : {-1, 0, 8, 9}) {
        inputs.category = category;
        for (const unsigned code : {0x1fu, 0x31u, 0x40u, 0x11fu}) {
            inputs.item_definition = static_cast<std::uint16_t>(code);
            for (const unsigned flag : {0u, 1u, 255u}) {
                inputs.in_reload = static_cast<std::uint8_t>(flag);
                resolve();
                check(weapon.helper_block == (flag != 0), "fixed byte blocker");
                check(weapon.item_31 == (code == 31) && weapon.item_64 == (code == 64),
                      "full item word and decimal item names");
                check(weapon.category_zero == (category == 0) &&
                          weapon.category_nine == (category == 9),
                      "descriptor category");
                check(weapon.secondary_accepted == (category == 0 && code != 31),
                      "secondary predicate excludes separate item 64 exception");
                check(weapon.timed_result == (category == 9 ? 1 : 0), "category change clears result");
            }
        }
    }
    check(weapon.history.data() == history.data() && weapon.history.size() == history.size() &&
              weapon.tick_base == 64 && weapon.timing_enabled,
          "unrelated snapshot fields preserved");
}

} // namespace

int main() {
    try {
        throw_window();
        button_filter();
        snapshot();
        std::cout << checks << " anti-aim weapon checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Check " << checks << " failed at " << error.what() << '\n';
        return 1;
    }
}
