#include "auto_throw.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace nl_supertoss::auto_throw {
namespace {
float Squared(Point a) noexcept { return a.x*a.x + a.y*a.y + a.z*a.z; }
float Length(Point a) noexcept { return std::sqrt(Squared(a)); }
bool Valid(Point a, float bound) noexcept {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z) &&
           std::abs(a.x) <= bound && std::abs(a.y) <= bound && std::abs(a.z) <= bound;
}

// Check in camera coordinates so strafing north and strafing east have
// the same limits. The launch difference is already in landing units.
bool CompensatedStrafe(float yaw, Point before, Point now, Point error) noexcept {
    const Point delta = now - before;
    if (!Valid(before, 2000.f) || !Valid(now, 2000.f) || Squared(delta) > 64.f*64.f ||
        std::abs(delta.z) > 4.f || std::abs(now.z) > 12.f || std::abs(error.z) > 6.f)
        return false;
    const float angle = yaw * (std::numbers::pi_v<float> / 180.f);
    const float c = std::cos(angle), s = std::sin(angle);
    const auto side = [c,s](Point v) { return c*v.y - s*v.x; };
    const float from = side(before), to = side(now);
    if ((from < -1.f && to > 1.f) || (from > 1.f && to < -1.f)) return false;
    return std::abs(to - from) >= 12.f && std::abs(c*delta.x + s*delta.y) <= 4.f &&
           std::abs(side(error)) <= 6.f;
}

// Keep the native score (including cover and armor) as the upper limit.
// Only estimate the penalty for extra separation, never award a hypothetical hit.
bool Within(const AutoThrowSettings& settings, const Prediction& hit, Point separation,
            Point drift, float uncertainty) noexcept {
    if (Squared(drift) == 0.f && uncertainty == 0.f) return true;
    const float next = Length(separation + drift) + uncertainty;
    const float growth = next * next - Squared(separation);
    if (!std::isfinite(growth)) return false;
    if (growth <= 0.f) return true;
    if (hit.aim.grenade != HE)
        return hit.value + growth <= float(settings.radius * settings.radius);
    // The legacy HE predictor attenuates blast damage by a Gaussian with
    // sigma = radius / 3. This ratio assumes exposure stays unchanged.
    constexpr float sigma = 350.f / 3.f;
    return hit.value * std::exp(-growth / (2.f * sigma * sigma)) >= settings.damage;
}
}

Decision MotionTracker::Check(const AutoThrowSettings& settings, const Input& in,
                              const Prediction& hit, const MotionFrame& frame, bool preview_motion) noexcept {
    const auto& path = hit.flight;
    const auto reject = [this](Decision reason) { Clear(); return reason; };
    if (!(path.seconds > 0.f && path.seconds < 8.f && ValidTickInterval(path.interval)) ||
        !Valid(path.endpoint, 65536.f) || path.collisions < 0 || path.collisions > 1024)
        return reject(Decision::Path);
    if (!frame.identity || !Valid(frame.target, 65536.f) ||
        (frame.velocity_known && !Valid(frame.velocity, 2000.f)) ||
        (frame.time_known && !std::isfinite(frame.simulation))) return reject(Decision::Tracking);
    if (!Valid(frame.launch, 4000.f) || !Valid(path.launch, 4000.f) ||
        (frame.origin_known && !Valid(frame.origin, 65536.f)) ||
        (path.origin_known && !Valid(path.origin, 65536.f))) return reject(Decision::Launch);

    const auto& a = in.aim;
    const Point local{a.vx,a.vy,a.vz};
    if (!Valid(local, 2000.f)) return reject(Decision::Launch);
    const float age = float(in.time - hit.time) * .001f;
    const Point moved = frame.origin_known && path.origin_known ?
        frame.origin - path.origin : local * age;
    // Both vectors already include the same 1.25 inheritance. Applying it
    // again here would double-count the strafe with SuperToss enabled.
    const Point error = (frame.launch - path.launch) * path.seconds;
    if (Length(moved) > 20.f) return reject(Decision::Origin);
    if (Length(local) > 60.f && age > std::max(.04f, 3.f * path.interval))
        return reject(Decision::Age);
    const float error_length = Length(error);
    const bool wide = error_length > 24.f;
    const bool bounce = path.collisions > 1;
    const bool fresh_direct = !bounce && path.origin_known && frame.origin_known &&
        age <= .04f && in.command - hit.command <= 2 && std::abs(error.z) <= 6.f;
    const bool fresh_strafe = fresh_direct && a.correction == 100 && frame.velocity_known &&
        age <= .032f && in.command - hit.command <= 1;
    const Point rendered{hit.aim.vx, hit.aim.vy, hit.aim.vz};
    const bool extra_range = error_length > 36.f;
    const bool full_direct = fresh_strafe && !path.collisions && a.strength >= .99f &&
        hit.aim.strength >= .99f && (in.buttons & Attacks) == Primary;
    if (preview_motion && !(fresh_strafe && CompensatedStrafe(a.yaw, rendered, local, error)))
        return reject(Decision::Motion);
    if ((wide && !fresh_direct) || error_length > 44.f ||
        (extra_range && !(full_direct && CompensatedStrafe(a.yaw, rendered, local, error))))
        return reject(Decision::Launch);

    Point separation = frame.target - path.endpoint;
    if (a.grenade == HE) {
        separation.z += 36.f;
        if (Length(separation) > 390.f) return reject(Decision::Tracking);
    } else {
        const float height = path.endpoint.z - frame.target.z;
        if (height < -20.f || height >= 128.f || Length(separation) > settings.radius + 40.f)
            return reject(Decision::Tracking);
    }

    // The grenade leaves on the first simulation tick after the throw timer.
    const float delay = (std::floor(.1f / path.interval) + 1.f) * path.interval;
    // A just-completed trace already accounts for this aim and all of its
    // bounces. Comparing it to a different aim can discard the only hit.
    // For a matching launch, check movement over button-up latency only.
    const bool recent = hit.completed && in.time - hit.completed <= 32 &&
        in.time - hit.time <= 47 && in.command - hit.command <= 1;
    if (recent && !wide && !preview_motion && frame.velocity_known) {
        const Point horizontal{frame.velocity.x, frame.velocity.y, 0.f};
        const Point offset = moved + local * delay + (bounce ? Point{} : error);
        const float spread = (bounce ? 1.f : .2f) * error_length;
        if (!Within(settings, hit, separation, horizontal * delay - offset, spread))
            return reject(Decision::Forecast);
        target_speed_ = Length(horizontal);
        return Decision::Release;
    }

    const auto& old = previous_;
    const bool same = old.command && old.target == hit.target && frame.identity == sample_.identity &&
        old.aim.player == a.player && old.aim.weapon == a.weapon && old.aim.grenade == a.grenade &&
        old.aim.correction == a.correction && std::abs(old.aim.strength - a.strength) < .04f &&
        hit.time >= old.time && hit.time - old.time <= 90 && hit.command >= old.command &&
        hit.command - old.command <= 6 && in.command >= command_ && in.command - command_ <= 6;
    if (same && (hit.command == old.command || in.command == command_)) return Decision::Confirm;
    const auto remember = [&] {
        previous_ = hit;
        command_ = in.command;
        command_velocity_ = local;
        sample_ = frame;
    };
    if (!same) {
        remember();
        consistent_ = 1;
        return Decision::Confirm;
    }

    const float dt = (in.command - command_) * path.interval;
    const Point shift = path.endpoint - old.flight.endpoint;
    const float jump = Length(shift);
    const float duration_change = std::abs(path.seconds - old.flight.seconds);
    const bool drifting = jump > 14.f + std::min(12.f, Length(local)*dt);
    // Compare command velocity with command velocity, separately from
    // the render sample. A true reversal can yield identical launch speeds.
    const Point dv = local - command_velocity_;
    const bool accelerating = Length(dv) > 42.f || std::abs(dv.z) > 30.f;
    if (accelerating && !(fresh_strafe && CompensatedStrafe(a.yaw, command_velocity_, local,
            (frame.launch - sample_.launch) * path.seconds)))
        return reject(Decision::Acceleration);
    const bool compensated = preview_motion || accelerating || extra_range;
    // At equal flight times gravity cancels in the difference. Only allow
    // extra drift when two traces agree with the predicted translation.
    const auto translated = [&] {
        if (!fresh_direct || jump > 44.f || std::abs(shift.z) > 6.f || duration_change > .001f ||
            !old.flight.origin_known || !sample_.origin_known) return false;
        const Point flight_change = (path.launch - old.flight.launch) * path.seconds;
        if (jump > 36.f && !(full_direct && CompensatedStrafe(a.yaw,
            {old.aim.vx, old.aim.vy, old.aim.vz}, rendered, flight_change))) return false;
        const Point expected = path.origin - old.flight.origin + flight_change;
        return Length(shift - expected) <= 5.f;
    };
    if (duration_change > .085f || path.collisions != old.flight.collisions ||
        ((wide || drifting || compensated) && !translated())) {
        remember();
        consistent_ = 1;
        return Decision::Path;
    }
    const Point step = frame.target - sample_.target;
    const float elapsed = frame.time_known && sample_.time_known ?
        frame.simulation - sample_.simulation : dt;
    if (elapsed < 0.f || elapsed > .2f || Length(step) > 12.f + 400.f*std::max(dt, elapsed))
        return reject(Decision::Tracking);
    // Choked or duplicated opponent snapshots cannot supply independent
    // evidence of a stop, even if a new path arrived on every render.
    if (frame.time_known && sample_.time_known && frame.simulation > 0.f && elapsed == 0.f)
        return Decision::Tracking;
    Point target_speed = frame.velocity;
    if (!frame.velocity_known) {
        // A repeated simulation update is not evidence that a player stopped.
        if (elapsed < .003f) return Decision::Tracking;
        target_speed = step * (1.f / elapsed);
    } else if (elapsed >= .003f && Length(step) > .1f) {
        const auto measured = step * (1.f / elapsed);
        if (Length(measured) > 500.f) return reject(Decision::Tracking);
        // Remote velocity can be zero or out of date between updates.
        if (Length(target_speed) < 5.f && Length(measured) > 10.f) target_speed = measured;
        else if (Length(target_speed - measured) < 65.f)
            target_speed = target_speed * .75f + measured * .25f;
        else return reject(Decision::Tracking);
    }
    if (frame.airborne || std::abs(target_speed.z) > 120.f || Length(target_speed) > 420.f)
        return reject(Decision::Tracking);
    if (sample_.velocity_known && frame.velocity_known && Length(frame.velocity - sample_.velocity) > 80.f)
        return reject(Decision::Tracking);
    target_speed.z = 0.f;
    remember();
    consistent_ = std::min(consistent_ + 1, 4);
    if (consistent_ < 3 && (!frame.velocity_known || bounce || Length(target_speed) > 80.f))
        return Decision::Confirm;

    // Model the short button-up to launch delay separately from travel.
    // Check both continuing movement and braking soon after the release.
    // For bounces and wider drift, charge the full launch difference as
    // uncertainty in both forecasts. Never use it to improve the score.
    const float flight = path.seconds + delay;
    const bool use_margin = wide || drifting || compensated;
    const bool uncertain = bounce || use_margin;
    const Point offset = moved + local * delay + (uncertain ? Point{} : error);
    const float uncertainty = (uncertain ? error_length : .20f*error_length) +
        std::min(8.f, .08f*Length(dv)) + std::min(10.f, .04f*Length(target_speed));
    if (use_margin && !Within(settings, hit, separation, {}, uncertainty))
        return Decision::Forecast;
    for (float horizon : {std::min(flight, .18f), flight}) {
        if (!Within(settings, hit, separation, target_speed * horizon - offset, uncertainty))
            return Decision::Forecast;
    }
    target_speed_ = Length(target_speed);
    return Decision::Release;
}
}
