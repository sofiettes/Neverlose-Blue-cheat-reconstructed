#pragma once

#include <optional>

namespace fc {

struct ThrowAngles {
    float pitch{}, yaw{}, roll{};
    bool operator==(const ThrowAngles&) const = default;
};

// Movement in the uncorrected command's local axes. Positive side is right.
struct ThrowMovement {
    float forward{}, side{};
    bool operator==(const ThrowMovement&) const = default;
};

// One snapshot supplied by the host. A missing player or weapon leaves the
// corresponding eligibility flag false. All angles are in degrees.
struct StraightThrowInput {
    bool alive{}, noclip{}, holding_grenade{}, third_person{};
    float strength{}, throw_velocity{};
    struct Velocity { float x{}, y{}, z{}; } velocity;
    ThrowAngles command, camera;
    ThrowMovement movement;
    // Optional monotonic presentation time. Repeat it for the same frame.
    // Core uses a steady clock when the host does not supply a timestamp.
    std::optional<double> presentation_seconds;
    // Fraction of the solved turn to apply, independent of grenade throw power.
    int correction_percent{100};
};

// Keep the first-person model orientation separate from the player's camera.
// The host can consume all three values without mutating global camera state.
struct StraightThrowResult {
    ThrowAngles command, pre_render, override_view;
    ThrowMovement movement;
    bool range_adjusted{};
};

// Stateless release solution. The command never depends on render timing.
[[nodiscard]] std::optional<StraightThrowResult>
calculate_straight_throw(const StraightThrowInput& input) noexcept;

// World velocity for the angles actually supplied to prediction or release.
// Invalid launch data yields a quiet NaN in every component.
[[nodiscard]] StraightThrowInput::Velocity
launch_velocity(const StraightThrowInput& input, ThrowAngles applied) noexcept;

// One command history per grenade. Extra render calls never advance it.
class HeldTrajectory {
public:
    void reset() noexcept { *this = {}; }
    // Sample once per distinct command, including the scheduled release.
    void observe_command(const StraightThrowInput& input, double seconds, bool airborne) noexcept;
    // Both render passes need the same phase of an alternating strafe,
    // including the launch point. Never use this for the actual command.
    [[nodiscard]] std::optional<StraightThrowInput::Velocity>
    preview_motion(const StraightThrowInput& input, double seconds, bool airborne) const noexcept;
    // Preview and release use the same attainable angle and the real velocity.
    [[nodiscard]] std::optional<StraightThrowResult>
    solve(const StraightThrowInput& input, double seconds, bool airborne) const noexcept;
private:
    using Velocity = StraightThrowInput::Velocity;
    struct Midpoint { Velocity velocity; double weight; };
    struct HorizontalSamples {
        std::optional<double> previous;
        StraightThrowInput last{};
        bool airborne{};
        double sample_time{};
        Velocity sample{}, step{};
        std::optional<Velocity> swing, center;
        bool opposite_phase{};
        bool follows(const StraightThrowInput& input, double seconds, bool air) const noexcept;
        void observe(const StraightThrowInput& input, double seconds, bool air) noexcept;
        std::optional<Midpoint> midpoint(Velocity current, double seconds) const noexcept;
    };
    HorizontalSamples commands_;
    Velocity residual_{};
};

// One instance per session. Only the relative first-person pose is filtered.
class StraightThrowPreview {
public:
    void reset() noexcept;
    void update(const StraightThrowInput& input, StraightThrowResult& result,
                double seconds) noexcept;
private:
    struct Offset {
        double pitch{}, yaw{};
        Offset operator+(Offset b) const noexcept { return {pitch + b.pitch, yaw + b.yaw}; }
        Offset operator-(Offset b) const noexcept { return {pitch - b.pitch, yaw - b.yaw}; }
        Offset operator*(double k) const noexcept { return {pitch * k, yaw * k}; }
        double length() const noexcept;
    };
    double visual_yaw(double yaw, double weight) noexcept;
    void advance(Offset target, double elapsed) noexcept;
    std::optional<double> previous_;
    double raw_yaw_{}, previous_weight_{};
    Offset last_target_, driver_, pose_;
};

} // namespace fc
