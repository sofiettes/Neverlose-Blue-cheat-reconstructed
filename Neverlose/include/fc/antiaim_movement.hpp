#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace fc {

// Each stage receives a fresh, stable snapshot. Only the two horizontal
// components and button word are projected from the command.
struct AntiAimMovementCommand {
    float forward{}, side{}; // +24, +28
    std::uint32_t buttons{}; // +30
};

struct AntiAimSpeedLimits {
    float primary{}, alternate{}; // +134, +138
};

struct AntiAimMovementEffects {
    virtual ~AntiAimMovementEffects() = default;
    virtual std::optional<AntiAimSpeedLimits> speed_limits() = 0; // 41B68FE0
    virtual double floor_phase(double value);                     // 42030F40
};

struct AntiAimSlowWalkInputs {
    float actor_speed{};                      // property indexed by 425007FC
    float velocity_x{}, velocity_y{};         // pair indexed by 424B0010
    bool object_present{}, alternate_limit{}; // argument, property at 42500358
    std::int32_t mode{};                      // 42502BC8
    bool duck{}, duck_blocked{};              // 425009E9, 425030A0
    bool slow_walk{};                         // selected +17C34 or +17C35
};

struct AntiAimSlowWalkState {
    float speed{};           // +10
    float velocity_length{}; // +30
    float requested{};       // +60
    bool fallback{true};     // low byte of +80
};

struct AntiAimRescaleInputs {
    bool periodic{};                // 42241E10
    bool blocked{}, paired_block{}; // 424B1C9C, 42502BE8
    bool body_yaw{};                // selected +16A84 or +16A85
    std::int32_t stamp{};           // 424F4B18 interpreted as signed
    float interval{};               // [4223CA04]+20
};

enum class AntiAimRescale { Unchanged, Zeroed, Ordinary, Periodic, Limited };

// Only the horizontal components of the first two 41574070 outputs
// participate. The caller supplies one basis for each angle triple.
struct AntiAimMovementBasis {
    float forward_x{}, forward_y{}, right_x{}, right_y{};
};

// 41574070, horizontal lanes only. Uses host sine and cosine.
AntiAimMovementBasis anti_aim_movement_basis(const std::array<float, 3>& angles);

struct AntiAimCorrectionInputs {
    std::array<float, 3> source{}, destination{};
    std::uint8_t first_mode{}, second_mode{}; // separate 41B70940 results
    AntiAimMovementBasis source_basis{}, destination_basis{};
};

struct AntiAimLegInputs {
    bool actor_present{};
    std::uint8_t movement{};     // byte from 41B70940
    std::int32_t mode{};         // +17D24 indexed by +17D2C
    std::int32_t count{};        // [4223F428]+4D30
    bool enabled{}, published{}; // 425007F0, byte through [424FDD5C]+2C
};

// 4141DDFD. The caller supplies any intervening changes to state and
// command before reaching 41420BAF. Rescale reports the pair writes only.
AntiAimSlowWalkState admit_anti_aim_slow_walk(AntiAimMovementCommand& command,
                                              const AntiAimSlowWalkInputs& inputs,
                                              AntiAimMovementEffects& effects);
AntiAimRescale rescale_anti_aim_movement(AntiAimMovementCommand& command,
                                         const AntiAimSlowWalkState& state,
                                         const AntiAimRescaleInputs& inputs,
                                         AntiAimMovementEffects& effects);

// 41427FA0 returns here as a write indicator, even if the pair is unchanged.
bool correct_anti_aim_movement(AntiAimMovementCommand& command, const AntiAimCorrectionInputs& inputs);

// 41428C40 uses the corrected command pair, independently of slow walk.
void update_anti_aim_legs(AntiAimMovementCommand& command, const AntiAimLegInputs& inputs);

} // namespace fc
