#include "auto_throw.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace nl_supertoss::auto_throw {
namespace {
float TargetStrength(unsigned buttons) noexcept {
    const unsigned attack = buttons & Attacks;
    return attack == Primary ? 1.f : attack == Secondary ? 0.f : .5f;
}
}

float ReleaseStrength(float current, unsigned buttons, float interval) noexcept {
    if (!(current >= 0.f && current <= 1.f)) return std::numeric_limits<float>::quiet_NaN();
    if (!(buttons & Attacks) || !ValidTickInterval(interval)) return current;
    const float step = 1.3f * interval;
    return std::clamp(TargetStrength(buttons), current - step, current + step);
}

bool EnabledFor(const AutoThrowSettings& settings, int grenade) noexcept {
    if (!settings.enabled) return false;
    if (grenade == HE) return settings.damage > 0 && settings.damage <= 100;
    return (grenade == Incendiary || grenade == Molotov) &&
           settings.radius > 0 && settings.radius <= 175;
}

bool Qualifies(const AutoThrowSettings& settings, const Prediction& hit) noexcept {
    if (!EnabledFor(settings, hit.aim.grenade) || settings.helper_override ||
        hit.target < 1 || hit.target > 64 || !std::isfinite(hit.value) || hit.value < 0) return false;
    if (hit.aim.grenade == HE) return hit.value >= settings.damage;
    // 175 squared is also the engine's no-nearby-target sentinel.
    return hit.value < 175.f * 175.f && hit.value <= settings.radius * settings.radius;
}

namespace {
Decision CheckPreview(const Input& in, const Prediction& hit) noexcept {
    const auto& a = in.aim;
    const auto& b = hit.aim;
    if (!hit.time || in.time < hit.time || in.time - hit.time > 90 ||
        (hit.completed && (hit.completed < hit.time || hit.completed > in.time)) ||
        hit.command <= 0 || hit.command > in.command || in.command - hit.command > 6 ||
        a.weapon != b.weapon || a.player != b.player || a.grenade != b.grenade ||
        a.correction != b.correction) return Decision::Stale;
    const float power = TargetStrength(in.buttons);
    // Wait for right-click and mixed throws to settle. Never use a preview
    // from a different power, a fast turn, or the other side of a jump.
    const float dx = a.vx - b.vx, dy = a.vy - b.vy, dz = a.vz - b.vz;
    if (!(std::abs(a.strength - power) <= 0.04f && std::abs(a.strength - b.strength) <= 0.025f))
        return Decision::Power;
    if (!(std::abs(a.pitch - b.pitch) <= 1.f && std::abs(std::remainder(a.yaw - b.yaw, 360.f)) <= 1.f))
        return Decision::View;
    if (!(dx*dx + dy*dy + dz*dz <= 48.f * 48.f)) return Decision::Motion;
    return Decision::Release;
}
}

bool ReleaseGate::Evaluate(const AutoThrowSettings& settings, const Input& in,
                           const Prediction& hit, bool enemy, const MotionFrame* frame) noexcept {
    const auto& aim = in.aim;
    if (!aim.player || !aim.weapon || in.command <= 0 || !EnabledFor(settings, aim.grenade) ||
        !in.pin || in.scheduled) {
        Clear();
        return false;
    }
    if (aim.player != player_ || aim.weapon != weapon_ || in.command < last_command_) {
        Clear();
        player_ = aim.player;
        weapon_ = aim.weapon;
    }
    last_command_ = in.command;
    if (settings.helper_override || in.excluded) excluded_ = true;
    // Replayed commands and the short pin-to-release interval must keep the
    // same button state even if the native line disappears after the decision.
    if (excluded_) last_ = Decision::Helper;
    else if (!(in.buttons & Attacks)) last_ = Decision::Idle;
    else if (released_) last_ = Decision::Release;
    else if (!hit.command) last_ = Decision::Waiting;
    else if (hit.target < 1 || hit.target > 64) last_ = Decision::NoTarget;
    else if (!Qualifies(settings, hit)) last_ = Decision::Threshold;
    else if (!enemy) last_ = Decision::Enemy;
    else last_ = CheckPreview(in, hit);
    // A real launch solution can verify that SuperToss compensated a
    // lateral change. A score without a motion frame gets no exception.
    const bool check_strafe = last_ == Decision::Motion && aim.correction == 100;
    if (!released_ && frame && (last_ == Decision::Release || check_strafe))
        last_ = tracker_.Check(settings, in, hit, *frame, check_strafe);
    else if (!released_)
        tracker_.Clear();
    if (last_ == Decision::Release) released_ = true;
    return last_ == Decision::Release;
}
}
