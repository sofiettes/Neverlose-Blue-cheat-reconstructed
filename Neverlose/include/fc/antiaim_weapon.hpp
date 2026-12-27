#pragma once

#include "fc/antiaim_owner.hpp"

namespace fc {

// Resolved properties of a single weapon and its descriptor. No ABI layout.
struct AntiAimWeaponInputs {
    std::uint16_t item_definition{}; // property offset at 424B0028
    std::int32_t category{};         // descriptor +C8
    std::uint8_t in_reload{};        // CBaseCombatWeapon.m_bInReload at +32B5
    std::uint8_t pin_pulled{};       // property offset at 42501884
    float throw_time{};              // property offset at 42502B4C
};

// 41B6DDC0. On the ordinary path the descriptor exists if the item test passes.
// The owner's separate code 0x40 exception does not change this predicate.
bool anti_aim_secondary_accepted(std::uint16_t item_definition, std::int32_t category);

// 4136700C..11 observes only whether 41B75D10 returns 1.
bool anti_aim_throw_result_one(const AntiAimWeaponInputs& inputs, std::uint32_t buttons,
                               std::int32_t tick_base, float interval);

// Supply present, data_present and tick_base on the existing snapshot first.
// For a resolved weapon, timed_result receives 1 for a match and 0 for every
// nonmatch. Other users of the full grenade status need a separate model.
void resolve_anti_aim_weapon(AntiAimWeapon& weapon, const AntiAimWeaponInputs& inputs,
                             const AntiAimCommand& command, const AntiAimFrame& frame);

} // namespace fc
