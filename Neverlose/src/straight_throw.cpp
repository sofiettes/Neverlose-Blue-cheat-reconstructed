#include "fc/straight_throw.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace fc {
namespace {
constexpr double radians = std::numbers::pi / 180.0;
constexpr double inherited_speed = 1.25; // Same player velocity contribution as native prediction.

bool valid(const ThrowAngles& angles) noexcept {
    return std::isfinite(angles.pitch) && std::isfinite(angles.yaw) && std::isfinite(angles.roll);
}

bool valid(const StraightThrowInput& input) noexcept {
    const auto& velocity = input.velocity;
    return input.alive && !input.noclip && input.holding_grenade && valid(input.command) &&
           valid(input.camera) && std::isfinite(input.strength) &&
           std::isfinite(input.throw_velocity) && std::isfinite(input.movement.forward) &&
           std::isfinite(input.movement.side) && std::isfinite(velocity.x) &&
           std::isfinite(velocity.y) && std::isfinite(velocity.z) &&
           std::abs(input.command.pitch) <= 90.0f;
}

// The game's launch pitch is piecewise linear, with its kink at command pitch 0.
double launch_pitch(double pitch) noexcept {
    return (pitch - (90.0 - std::abs(pitch)) / 9.0) * radians;
}

double command_pitch(double launch) noexcept {
    const double offset = launch / radians + 10.0;
    return std::clamp(offset * (offset < 0.0 ? 9.0 / 8.0 : 9.0 / 10.0), -89.0, 89.0);
}

double smooth_step(double t) noexcept {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

double launch_speed(const StraightThrowInput& input) noexcept {
    const double strength = std::clamp<double>(input.strength, 0.0, 1.0);
    return std::clamp(input.throw_velocity * 0.9, 15.0, 750.0) * (strength * 0.7 + 0.3);
}

// Unit launch direction in the plane of the stationary aim and inherited motion.
// 'along' points down the desired trajectory, 'across' along the transverse drift.
struct Direction {
    double along, across;
};

Direction compensate(double along, double across, double speed, double strength) noexcept {
    // Work in units of launch speed. Cancelling the lateral component leaves
    // sqrt(1 - b*b) of the launch available to push the grenade forward.
    const double a = along / speed, b = across / speed;
    const double available = 1.0 - b * b;
    const double forward = std::sqrt(std::max(0.0, available));
    const double remaining = a + forward;

    // A weak throw can almost stop during an ordinary strafe. Increase the
    // margin only near that limit, tapering to normal by half strength.
    // Reduce the extra margin gradually when backing up. A hard cutoff here
    // would move the snap to shallow diagonal strafes.
    const double backward = std::min(a, 0.0) / 0.10;
    const double weight =
        (1.0 - smooth_step(2.0 * strength)) * smooth_step(2.0 * b - 1.0) / (1.0 + backward * backward);
    const double minimum = 0.01 + 0.09 * weight;
    const double width = 0.012 * weight;
    if (available >= width && remaining >= std::numbers::sqrt2 * minimum)
        return {forward, -b};

    // Round the square root at the reachable boundary. Match its value
    // and slope at both ends so small changes in speed don't snap the aim.
    double root = forward;
    if (std::abs(available) < width) {
        const double t = 0.5 * (1.0 + available / width);
        root = std::sqrt(width) * t * t * (2.0 - t + 0.5 * (1.0 - t) * (1.0 - t));
    }

    // The nearest tangent gives a squared resultant speed of drift^2 - 1.
    // A reachable ray adds 2*root*(a + root). Ease into a minimum speed
    // with a matching slope, using only the inputs from this command.
    const double drift = std::hypot(a, b);
    const double contact = root * std::max(0.0, a + root);
    const double resultant2 = drift * drift - 1.0 + 2.0 * contact;
    const double floor2 = minimum * minimum;
    double cosine = (contact - 1.0) / drift;
    if (resultant2 < 2.0 * floor2) {
        const double t = std::max(0.0, resultant2) / (2.0 * floor2);
        const double eased = floor2 * (1.0 + t * t);
        cosine = (eased - 1.0 - drift * drift) / (2.0 * drift);
    }
    cosine = std::clamp(cosine, -1.0, 1.0);
    const double sine = std::sqrt(std::max(0.0, 1.0 - cosine * cosine));
    Direction solution{(a * cosine + b * sine) / drift, (b * cosine - a * sine) / drift};

    // Almost directly backwards, the tangent can switch sides on tiny amounts
    // of lateral noise. Fade that ambiguous steering out over a narrow cone.
    const double cone = 0.03 * std::min(1.0, drift);
    if (a < 0.0 && b < cone) {
        // When the remaining forward speed vanishes, cancelling even the
        // last trace of sideways motion would stall the throw completely.
        const double ordinary = -std::asin(b) * smooth_step(remaining / minimum);
        const double tangent = std::atan2(solution.across, solution.along);
        const double angle = std::lerp(ordinary, tangent, smooth_step(b / cone));
        solution = {std::cos(angle), std::sin(angle)};
    }
    return solution;
}

// Clamping a near-vertical pitch changes the horizontal launch speed. Refine
// yaw on the legal pitch boundary, staying on the same trajectory branch.
double clipped_yaw(double angle, double limit, double speed, double forward, double left,
                   double vertical, double cp, double sp) noexcept {
    const double radius = speed * std::cos(limit);
    const double z = vertical - speed * std::sin(limit);
    double c = std::cos(angle), s = std::sin(angle);
    auto score = [&](double cosine, double sine) {
        const double x = forward + radius * cosine;
        const double y = left + radius * sine;
        const double length = std::sqrt(x * x + y * y + z * z);
        if (length < 0.01 * speed)
            return -1.0;
        return (cp * x - sp * z) / length;
    };
    double best = score(c, s);
    if (best <= 0.0)
        return angle;
    for (int i = 0; i < 3; ++i) {
        const double x = forward + radius * c, y = left + radius * s;
        const double length = std::sqrt(x * x + y * y + z * z);
        // Project the aim error onto the tangent of the normalized trajectory.
        const double tangent = (left * c - forward * s) / length;
        const double slope = 1.0 - tangent * tangent;
        if (slope < 1e-6)
            break;
        const double step =
            std::clamp((-cp * s - best * tangent) * length / (radius * slope), -0.35, 0.35);
        if (std::abs(step) < 1e-7)
            break;
        const double norm = 1.0 / std::sqrt(1.0 + step * step);
        const double next_c = (c - step * s) * norm, next_s = (s + step * c) * norm;
        const double next = score(next_c, next_s);
        if (next <= best)
            break;
        c = next_c;
        s = next_s;
        best = next;
    }
    return std::atan2(s, c);
}

ThrowMovement preserve_movement(ThrowMovement movement, double yaw_change) noexcept {
    if (yaw_change == 0.0 || (movement.forward == 0 && movement.side == 0))
        return movement;
    const double c = std::cos(yaw_change);
    const double s = std::sin(yaw_change);
    const double forward = movement.forward * c - movement.side * s;
    const double side = movement.forward * s + movement.side * c;
    // Preserve direction even if the rotated diagonal exceeds an input axis.
    const double scale = 450.0 / std::max({450.0, std::abs(forward), std::abs(side)});
    return {static_cast<float>(forward * scale), static_cast<float>(side * scale)};
}

} // namespace

StraightThrowInput::Velocity launch_velocity(const StraightThrowInput& input,
                                             ThrowAngles applied) noexcept {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr StraightThrowInput::Velocity invalid{nan, nan, nan};
    if (!valid(input) || !valid(applied) || std::abs(applied.pitch) > 90.0f)
        return invalid;

    const double speed = launch_speed(input);
    const double pitch = launch_pitch(applied.pitch);
    const double yaw = std::remainder(applied.yaw, 360.0) * radians;
    const double horizontal = speed * std::cos(pitch);
    const auto& v = input.velocity;
    const double x = horizontal * std::cos(yaw) + inherited_speed * v.x;
    const double y = horizontal * std::sin(yaw) + inherited_speed * v.y;
    const double z = -speed * std::sin(pitch) + inherited_speed * v.z;
    constexpr double limit = std::numeric_limits<float>::max();
    if (std::abs(x) > limit || std::abs(y) > limit || std::abs(z) > limit)
        return invalid;
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
}

std::optional<StraightThrowResult> calculate_straight_throw(const StraightThrowInput& input) noexcept {
    if (!valid(input))
        return std::nullopt;
    const auto& velocity = input.velocity;

    if (input.correction_percent <= 0)
        return StraightThrowResult{input.command, input.camera, input.camera, input.movement};
    auto command = input.command;
    command.pitch = std::clamp(command.pitch, -89.0f, 89.0f);
    if (velocity.x != 0 || velocity.y != 0 || velocity.z != 0) {
        const double strength = std::clamp<double>(input.strength, 0.0, 1.0);
        const double speed = launch_speed(input);
        const double pitch = launch_pitch(command.pitch);
        const double yaw = std::remainder(command.yaw, 360.0) * radians;
        const double cp = std::cos(pitch), sp = std::sin(pitch);
        const double cy = std::cos(yaw), sy = std::sin(yaw);

        // Project velocity onto the stationary throw, its left and its up axes.
        const double forward = (velocity.x * cy + velocity.y * sy) * inherited_speed;
        const double left = (velocity.y * cy - velocity.x * sy) * inherited_speed;
        const double vertical = velocity.z * inherited_speed;
        const double along = forward * cp - vertical * sp;
        const double up = forward * sp + vertical * cp;
        const double across = std::hypot(left, up);
        if (across > 1e-8 * speed) {
            Direction aim = compensate(along, across, speed, strength);
            // Scale the angular correction in the launch plane. The grenade
            // still inherits the same velocity at every slider position.
            if (input.correction_percent < 100) {
                const double turn =
                    std::atan2(aim.across, aim.along) * (input.correction_percent / 100.0);
                aim = {std::cos(turn), std::sin(turn)};
            }
            const double scale = aim.across / across;
            const double x = aim.along * cp + up * scale * sp;
            const double y = left * scale;
            const double z = -aim.along * sp + up * scale * cp;
            const double planar = std::hypot(x, y);
            const double elevation = std::atan2(-z, planar);
            command.pitch = static_cast<float>(command_pitch(elevation));
            if (planar > 1e-6) {
                double turn = std::atan2(y, x);
                if (input.correction_percent >= 100 && std::abs(command.pitch) == 89.0f)
                    turn = clipped_yaw(turn, launch_pitch(command.pitch), speed, forward, left,
                                       vertical, cp, sp);
                command.yaw = static_cast<float>(input.command.yaw + turn / radians);
            }
        }
    }

    const double yaw_change = (static_cast<double>(command.yaw) - input.command.yaw) * radians;
    const ThrowAngles model{command.pitch, command.yaw, 0.0f};
    return StraightThrowResult{command, input.third_person ? input.camera : model, input.camera,
                               preserve_movement(input.movement, yaw_change)};
}

void HeldTrajectory::track_strafe(const StraightThrowInput& input, bool follow) noexcept {
    launch_.reset();
    const auto& v = input.velocity;
    const auto& before = last_.velocity;
    const float dx = v.x - before.x, dy = v.y - before.y;
    const float step2 = dx * dx + dy * dy;
    if (!follow || step2 > 64.f * 64.f || std::abs(v.z - before.z) > 40.f ||
        v.x * v.x + v.y * v.y < step2) {
        step_ = {};
        swing_.reset();
        return;
    }

    // Observe movement updates, not render calls. A-B-A returns close to
    // the starting velocity in two steps, unlike a sustained turn or stop.
    if (step2 > 0 || v.z != before.z) {
        const float net_x = dx + step_.x, net_y = dy + step_.y;
        const float prior2 = step_.x * step_.x + step_.y * step_.y;
        if (step2 >= 1.f && net_x * net_x + net_y * net_y <= .25f * std::min(step2, prior2)) {
            // The steps are drift + 2*swing and drift - 2*swing. Their
            // difference isolates the oscillation without delaying drift.
            // Reverse the previous swing before following its new size.
            const float x = .25f * (dx - step_.x), y = .25f * (dy - step_.y);
            if (swing_) {
                swing_->x = std::lerp(-swing_->x, x, .2f);
                swing_->y = std::lerp(-swing_->y, y, .2f);
            } else {
                swing_ = Velocity{x, y, 0};
            }
        } else {
            swing_.reset();
        }
        step_ = {dx, dy, 0};
    }
    if (!swing_)
        return;
    auto display = input;
    display.velocity.x -= swing_->x;
    display.velocity.y -= swing_->y;
    if (const auto solved = calculate_straight_throw(display))
        launch_ = launch_velocity(display, solved->command);
}

ThrowAngles HeldTrajectory::update(const StraightThrowInput& input, ThrowAngles exact, double seconds,
                                   bool airborne) noexcept {
    if (!std::isfinite(seconds) || exact == input.command || std::abs(exact.pitch) >= 88.0f) {
        reset();
        return exact;
    }

    // Work in the current corrected yaw frame. The native predictor adds the
    // CURRENT player velocity, so averaging old yaw angles would steer the
    // grenade off-line during a strafe. Only ease the speed along the new ray.
    const double impulse = launch_speed(input);
    const double yaw = std::remainder(exact.yaw, 360.0) * radians;
    const double pitch = launch_pitch(exact.pitch);
    const double c = std::cos(yaw), s = std::sin(yaw);
    const double x = impulse * std::cos(pitch), z = -impulse * std::sin(pitch);
    const auto& v = input.velocity;
    const double rx = x + inherited_speed * (v.x * c + v.y * s);
    const double ry = inherited_speed * (v.y * c - v.x * s);
    const double rz = z + inherited_speed * v.z;
    const double speed = std::sqrt(rx * rx + ry * ry + rz * rz);
    const double dt = seconds - previous_.value_or(seconds);
    const bool continuous =
        previous_ && dt >= 0.0 && dt < 0.04 && speed > 1.0 && airborne == airborne_ &&
        input.correction_percent == last_.correction_percent && input.strength == last_.strength &&
        input.throw_velocity == last_.throw_velocity;
    if (airborne || airborne_)
        track_strafe(input, continuous);
    airborne_ = airborne;
    const bool follow =
        continuous && !launch_ && std::abs(input.command.pitch - last_.command.pitch) < 1.0 &&
        std::abs(std::remainder(input.command.yaw - last_.command.yaw, 360.0)) < 1.0 &&
        std::hypot(v.x - last_.velocity.x, v.y - last_.velocity.y, v.z - last_.velocity.z) < 16.0;
    previous_ = seconds;
    last_ = input;
    const double previous_speed = speed_;
    speed_ = speed;
    if (!follow)
        return exact;

    // Bound the offset in world units and relative to both the launch and
    // resultant speeds. Project back onto the fixed-speed launch sphere.
    const double alignment = std::abs((x * rx + z * rz) / (impulse * speed));
    const double limit =
        std::min({2.5, 0.012 * impulse, 0.04 * speed, 0.0045 * speed / (alignment + 0.012)});
    const double offset = std::clamp((previous_speed - speed) * std::exp(-dt / 0.007), -limit, limit);
    if (std::abs(offset) < 0.0001)
        return exact;
    const double t = offset / speed;
    const double px = x + t * rx, py = t * ry, pz = z + t * rz;
    const double horizontal = std::hypot(px, py);
    const double elevation = std::atan2(-pz, horizontal);
    if (elevation <= launch_pitch(-89.0) || elevation >= launch_pitch(89.0))
        return exact;
    speed_ += offset;
    exact.pitch = static_cast<float>(command_pitch(elevation));
    exact.yaw = static_cast<float>(exact.yaw + std::atan2(py, px) / radians);
    return exact;
}

double StraightThrowPreview::Offset::length() const noexcept {
    return std::hypot(pitch, yaw);
}

void StraightThrowPreview::reset() noexcept {
    *this = {};
}

double StraightThrowPreview::visual_yaw(double yaw, double weight) noexcept {
    const double raw = std::remainder(yaw, 360.0);
    const double previous = raw_yaw_;
    const double old_weight = previous_weight_;
    previous_weight_ = weight;
    raw_yaw_ = raw;
    if (weight == 0.0 || weight == 1.0 || old_weight == 0.0)
        return raw * weight;

    // Change pitch first. Take the short arc to neutral or full correction
    // from the previous visual target, even partway through a turn.
    double angle = last_target_.yaw;
    if (weight < old_weight)
        angle += std::remainder(-angle, 360.0) * ((old_weight - weight) / old_weight);
    else if (weight > old_weight)
        angle += std::remainder(previous - angle, 360.0) * ((weight - old_weight) / (1.0 - old_weight));

    // Express the previous yaw on the new side of the seam. At half fade
    // +179.99 and -179.99 must stay neighbours. Ease away any discrepancy
    // as the bearing approaches the front, closing every revolution at zero.
    const double start = raw - std::remainder(raw - previous, 360.0);
    const double base = raw * weight;
    if (start * raw <= 0.0)
        return base;
    const double residual = std::remainder(angle - start * weight, 360.0);
    if (std::abs(raw) >= std::abs(start))
        return base + residual;
    const double remaining = smooth_step(std::abs(raw) / 180.0) / smooth_step(std::abs(start) / 180.0);
    return base + residual * remaining;
}

void StraightThrowPreview::advance(Offset target, double elapsed) noexcept {
    // Two 20 ms stages keep the 40 ms tracking lag while smoothing the
    // velocity of the model on abrupt starts, stops and reversals.
    constexpr double tau = 0.020;
    constexpr double rate = 720.0;
    constexpr double knee = rate * tau;
    const auto change = target - last_target_;
    const auto initial_error = driver_ - last_target_;
    const bool stationary = change.pitch == 0.0 && change.yaw == 0.0;
    // Stop integrating roundoff once both stages have settled. In particular
    // a stationary lineup should recover its exact original model angles.
    if (stationary && initial_error.length() < 1e-8 && (pose_ - target).length() < 1e-8) {
        driver_ = pose_ = target;
        return;
    }
    const double t = elapsed / tau;
    const double decay = std::exp(-t);
    const double ramp = -std::expm1(-t) / t;
    const auto final_error = initial_error * decay - change * ramp;

    // Exact integration for a linearly moving target. Its driver error stays
    // on the segment between these endpoints, so both speed checks suffice.
    if (initial_error.length() <= knee && final_error.length() <= knee) {
        pose_ =
            target + (pose_ - last_target_ + initial_error * t) * decay + change * (decay - 2.0 * ramp);
        driver_ = target + final_error;
        return;
    }

    // At the speed limit, the driver moves along a straight line until it
    // enters the exponential region. Integrate both parts of the frame.
    auto follow = [&](Offset goal, double dt) {
        const auto delta = goal - driver_;
        const double distance = delta.length();
        if (distance > knee) {
            const double linear = std::min(dt, (distance - knee) / rate);
            const auto travel = delta * (rate * linear / distance);
            const double u = linear / tau;
            const auto next = driver_ + travel;
            pose_ = next + (pose_ - driver_) * std::exp(-u) + travel * (std::expm1(-u) / u);
            driver_ = next;
            dt -= linear;
        }
        if (dt > 0) {
            const double u = dt / tau;
            const double factor = std::exp(-u);
            pose_ = goal + (pose_ - goal + (driver_ - goal) * u) * factor;
            driver_ = goal + (driver_ - goal) * factor;
        }
    };
    if (stationary) {
        follow(target, elapsed);
        return;
    }

    // Only a moving, speed-limited target needs subdivision. At most 32
    // midpoint samples cover a frame, including after a long render stall.
    const int steps = std::clamp(static_cast<int>(std::ceil(elapsed * 960.0)), 1, 32);
    for (int i = 0; i < steps; ++i)
        follow(last_target_ + change * ((i + 0.5) / steps), elapsed / steps);
}

void StraightThrowPreview::update(const StraightThrowInput& input, StraightThrowResult& result,
                                  double seconds) noexcept {
    if (input.third_person) {
        reset();
        return;
    }
    const double elapsed = previous_ ? seconds - *previous_ : 0.0;
    if (!std::isfinite(seconds) || elapsed < 0.0 || elapsed > 0.25)
        reset();

    if (std::isfinite(seconds)) {
        const double pitch = static_cast<double>(result.command.pitch) - input.command.pitch;
        const double yaw = static_cast<double>(result.command.yaw) - input.command.yaw;
        const double weight = smooth_step((89.0 - std::abs(result.command.pitch)) / 6.0);

        const double desired = visual_yaw(yaw, weight);
        // Use the previous target to resolve ties near the back when the
        // visible model is still facing forward at the start of a turn.
        const double continuous = last_target_.yaw + std::remainder(desired - last_target_.yaw, 360.0);
        const double nearest = driver_.yaw + std::remainder(desired - driver_.yaw, 360.0);
        const Offset target{pitch, std::abs(continuous - driver_.yaw) < 181.0 ? continuous : nearest};

        // Skip duplicate timestamps. Drop the backlog on a hitch so one frame
        // cannot apply a whole turn of motion accumulated while rendering stalled.
        if (previous_ && elapsed > 0.0)
            advance(target, std::min(elapsed, 1.0 / 30.0));
        previous_ = seconds;
        last_target_ = target;
        // Rebase all three states together, away from the +/-180 degree seam.
        if (std::abs(pose_.yaw) > 270.0) {
            const double turn = std::copysign(360.0, pose_.yaw);
            driver_.yaw -= turn;
            pose_.yaw -= turn;
            last_target_.yaw -= turn;
        }
    }
    result.pre_render = {static_cast<float>(std::clamp(input.command.pitch + pose_.pitch, -89.0, 89.0)),
                         static_cast<float>(input.command.yaw + pose_.yaw), 0.0f};
}

} // namespace fc
