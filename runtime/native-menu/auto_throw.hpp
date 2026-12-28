#pragma once
#include <cstdint>

namespace nl_supertoss {
struct AutoThrowSettings {
    bool enabled{};
    int damage{30};
    int radius{120};
    bool helper_override{};
};

namespace auto_throw {
constexpr unsigned Primary = 1u, Secondary = 1u << 11, Attacks = Primary | Secondary;
constexpr int HE = 44, Molotov = 46, Incendiary = 48;
constexpr bool ValidTickInterval(float interval) noexcept {
    return interval >= .003f && interval <= .05f;
}
// One tick of strength adjustment before release, for launch prediction only.
float ReleaseStrength(float current, unsigned buttons, float interval) noexcept;
struct Aim {
    std::uintptr_t player{}, weapon{};
    int grenade{};
    float pitch{}, yaw{}, strength{};
    float vx{}, vy{}, vz{};
    int correction{};
};
struct Input {
    Aim aim{};
    unsigned buttons{};
    int command{};
    std::uint64_t time{};
    bool pin{}, scheduled{}, excluded{};
};
struct Point {
    float x{}, y{}, z{};
    Point operator-(Point b) const noexcept { return {x-b.x,y-b.y,z-b.z}; }
    Point operator+(Point b) const noexcept { return {x+b.x,y+b.y,z+b.z}; }
    Point operator*(float s) const noexcept { return {x*s,y*s,z*s}; }
};
struct Flight {
    Point endpoint{}, launch{}, origin{};
    float seconds{}, interval{};
    int collisions{};
    bool origin_known{};
};
struct Prediction {
    Aim aim{};
    std::uint64_t time{};
    int command{}, target{};
    // The native value is HE damage or squared fire distance, by weapon.
    float value{};
    Flight flight{};
    std::uint64_t completed{}; // actual render completion, separate from the source command
};
struct MotionFrame {
    Point launch{}, origin{}, target{}, velocity{};
    std::uintptr_t identity{};
    float simulation{};
    bool origin_known{}, velocity_known{}, time_known{}, airborne{};
};
enum class Decision : unsigned {
    Idle, Helper, Waiting, NoTarget, Threshold, Enemy, Stale, Power, View, Motion,
    Confirm, Path, Launch, Origin, Age, Acceleration, Tracking, Forecast, Release, Count
};

class MotionTracker {
public:
    Decision Check(const AutoThrowSettings&, const Input&, const Prediction&,
                   const MotionFrame&, bool preview_motion) noexcept;
    float TargetSpeed() const noexcept { return target_speed_; }
    void Clear() noexcept { *this = {}; }
private:
    Prediction previous_{};
    MotionFrame sample_{};
    Point command_velocity_{};
    float target_speed_{};
    int command_{};
    int consistent_{};
};

class ReleaseGate {
public:
    // Called after the normal command and script callbacks have finished.
    // Only the two throw inputs may be cleared, never asserted.
    bool Evaluate(const AutoThrowSettings& settings, const Input& input,
                  const Prediction& prediction, bool eligible_enemy,
                  const MotionFrame* frame = nullptr) noexcept;
    Decision Last() const noexcept { return last_; }
    float TargetSpeed() const noexcept { return tracker_.TargetSpeed(); }
    void Clear() noexcept { *this = {}; }
private:
    std::uintptr_t player_{}, weapon_{};
    int last_command_{};
    bool released_{}, excluded_{};
    Decision last_{Decision::Idle};
    MotionTracker tracker_{};
};
bool EnabledFor(const AutoThrowSettings&, int grenade) noexcept;
bool Qualifies(const AutoThrowSettings&, const Prediction&) noexcept;
}
}
