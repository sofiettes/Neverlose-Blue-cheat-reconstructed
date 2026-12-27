#include "fc/antiaim_weapon.hpp"

namespace fc {

bool anti_aim_secondary_accepted(std::uint16_t item_definition, std::int32_t category) {
    return item_definition != 0x1fu && category == 0;
}

bool anti_aim_throw_result_one(const AntiAimWeaponInputs& inputs, std::uint32_t buttons,
                               std::int32_t tick_base, float interval) {
    if (!(buttons & 0x801u) && inputs.pin_pulled != 0)
        return false;
    if (!(inputs.throw_time > 0.0f))
        return false;

    // Keep the CVTSI2SS and each binary32 rounding boundary. Equality at
    // exactly two ticks before the throw falls through to a different status.
    const float time = interval * static_cast<float>(tick_base);
    const float delta = time - inputs.throw_time;
    return delta > interval * -2.0f;
}

void resolve_anti_aim_weapon(AntiAimWeapon& weapon, const AntiAimWeaponInputs& inputs,
                             const AntiAimCommand& command, const AntiAimFrame& frame) {
    if (!weapon.present || !weapon.data_present)
        return;

    weapon.category_nine = inputs.category == 9;
    weapon.category_zero = inputs.category == 0;
    weapon.item_31 = inputs.item_definition == 0x1fu;
    weapon.item_64 = inputs.item_definition == 0x40u;
    weapon.secondary_accepted = anti_aim_secondary_accepted(inputs.item_definition, inputs.category);
    weapon.helper_block = inputs.in_reload != 0;
    weapon.timed_result =
        weapon.category_nine &&
                anti_aim_throw_result_one(inputs, command.buttons, weapon.tick_base, frame.interval)
            ? 1
            : 0;
}

} // namespace fc
