#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace fc {

// Inputs begin after event dispatch and name resolution. Entity tokens stand
// for resolved lookups. Geometry, scalar and property results are snapshots.
struct AntiAimShotTiming {
    float last_shot_time{}, interval{};
    std::int32_t tick_base{};
};

struct AntiAimBulletFire {
    bool body_yaw{};
    std::uint32_t options{};
    std::uint32_t record_index{};                  // Zero based, unlike the owner index.
    float segment_distance{};                      // Signed distance to the finite shot segment.
    float local_pitch{}, local_yaw{};              // 41575170 direction to local origin + (0,0,32).
    float shot_pitch{}, shot_yaw{};                // Record +20, +24.
    bool shooter_present{}, shooter_predicate{};   // Index+1 lookup and virtual +278.
    std::int32_t shooter_index{}, maximum_index{}; // Virtual +28 and checked limit.
    bool parameters_present{};
    float scalar{};                          // Narrowed 4136DF20 result.
    std::optional<AntiAimShotTiming> timing; // Absent if no local active weapon.
};

struct AntiAimPlayerHurt {
    bool body_yaw{};
    std::uint32_t local{}, victim{}, attacker{};
    bool attacker_predicate{};
    std::int32_t checked_index{}, maximum_index{}, update_index{};
    // Supplied RandomInt(1,2) result. Read only on the zero-state route.
    std::optional<std::int32_t> random_draw;
};

enum class AntiAimFeedbackResult {
    Disabled,
    InvalidRecord,
    OutsideSegment,
    IneligibleEntity,
    OutsideAngles,
    MissingParameters,
    NonpositiveScalar,
    ReferenceWritten,
    SelectedWritten
};

// One receiver per session. Zero-initialized storage is an authored starting
// state. Invalid native index paths and missing required draws are unsupported.
class AntiAimFeedback {
public:
    AntiAimFeedbackResult bullet_fire(const AntiAimBulletFire& event);
    AntiAimFeedbackResult player_hurt(const AntiAimPlayerHurt& event);

    // Use frame.target_entry = feedback.selected(frame.target_index).
    // Nonpositive indices are skipped by the inverter and return zero here.
    std::uint32_t selected(std::int32_t entity_index) const;
    std::uint32_t reference(std::int32_t entity_index) const;

private:
    std::array<std::uint32_t, 65> reference_{}, selected_{};
};

} // namespace fc
