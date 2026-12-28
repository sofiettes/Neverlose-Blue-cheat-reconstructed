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
    return std::isfinite(angles.pitch) && std::isfinite(angles.yaw) &&
           std::isfinite(angles.roll);
}

bool valid(const StraightThrowInput& input) noexcept {
    const auto& velocity = input.velocity;
    return input.alive && !input.noclip && input.holding_grenade &&
        valid(input.command) && valid(input.camera) &&
        std::isfinite(input.strength) && std::isfinite(input.throw_velocity) &&
        std::isfinite(input.movement.forward) && std::isfinite(input.movement.side) &&
        std::isfinite(velocity.x) && std::isfinite(velocity.y) &&
        std::isfinite(velocity.z) && std::abs(input.command.pitch) <= 90.0f;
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
struct Direction { double along, across; };

Direction compensate(double along, double across, double speed, double strength) noexcept {
    // Work in units of launch speed. Cancelling the lateral component leaves
    // sqrt(1 - b*b) of the launch available to push the grenade forward.
    const double a = along / speed, b = across / speed;
    const double available = 1.0 - b*b;
    const double forward = std::sqrt(std::max(0.0, available));
    const double remaining = a + forward;

    // A weak throw can almost stop during an ordinary strafe. Increase the
    // margin only near that limit, tapering to normal by half strength.
    // Reduce the extra margin gradually when backing up. A hard cutoff here
    // would move the snap to shallow diagonal strafes.
    const double backward = std::min(a, 0.0) / 0.10;
    const double weak = 1.0 - smooth_step(2.0 * strength);
    const double weight = weak
                        * smooth_step(2.0 * b - 1.0) / (1.0 + backward * backward);
    // At a diagonal stop the available forward speed and the inherited
    // backward speed can almost cancel. Keep the resultant off the origin
    // without broadening the pure lateral transition.
    const double opposing = smooth_step((-a - 0.2) / 0.5) * smooth_step((b - 0.48) / 0.25);
    const double minimum = 0.01 + 0.09 * weight + 0.028 * weak * opposing;
    // With forward momentum the square-root cusp shows up as a change in
    // range. Round it over more of the strafe as forward speed increases.
    const double width = 0.012 * weight + 0.08 * weak * smooth_step(a);
    if (available >= width && remaining >= std::numbers::sqrt2 * minimum)
        return {forward, -b};

    // Round the square root at the reachable boundary. Match its value
    // and slope at both ends so small changes in speed don't snap the aim.
    double root = forward;
    if (std::abs(available) < width) {
        const double t = 0.5 * (1.0 + available / width);
        root = std::sqrt(width) * t*t * (2.0 - t + 0.5 * (1.0 - t) * (1.0 - t));
    }

    // The nearest tangent gives a squared resultant speed of drift^2 - 1.
    // A reachable ray adds 2*root*(a + root). Ease into a minimum speed
    // with a matching slope, using only the inputs from this command.
    const double drift = std::hypot(a, b);
    const double contact = root * std::max(0.0, a + root);
    const double resultant2 = drift*drift - 1.0 + 2.0 * contact;
    const double floor2 = minimum * minimum;
    double cosine = (contact - 1.0) / drift;
    if (resultant2 < 2.0 * floor2) {
        const double t = std::max(0.0, resultant2) / (2.0 * floor2);
        const double eased = floor2 * (1.0 + t*t);
        cosine = (eased - 1.0 - drift*drift) / (2.0 * drift);
    }
    cosine = std::clamp(cosine, -1.0, 1.0);
    const double sine = std::sqrt(std::max(0.0, 1.0 - cosine * cosine));
    Direction solution{(a * cosine + b * sine) / drift,
                       (b * cosine - a * sine) / drift};

    // When backward travel overwhelms an underhand throw, the closest
    // tangent can flip sides near the jump apex. Broaden the fade only
    // beyond the reachable sphere, keeping ordinary walking aim intact.
    const double rear = smooth_step(-2.0 * (a + 0.5)) * smooth_step(20.0 * (drift - 1.0));
    const double cone = (0.03 + 0.70 * weak * rear) * std::min(1.0, drift);
    if (a < 0.0 && b < cone) {
        // When the remaining forward speed vanishes, cancelling even the
        // last trace of sideways motion would stall the throw completely.
        const double ordinary = -std::asin(b) * smooth_step(std::abs(remaining) / minimum);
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
        const double length = std::sqrt(x*x + y*y + z*z);
        if (length < 0.01 * speed) return -1.0;
        return (cp*x - sp*z) / length;
    };
    double best = score(c, s);
    if (best <= 0.0) return angle;
    for (int i = 0; i < 3; ++i) {
        const double x = forward + radius * c, y = left + radius * s;
        const double length = std::sqrt(x*x + y*y + z*z);
        // Project the aim error onto the tangent of the normalized trajectory.
        const double tangent = (left*c - forward*s) / length;
        const double slope = 1.0 - tangent*tangent;
        if (slope < 1e-6) break;
        const double step = std::clamp((-cp*s - best*tangent) * length / (radius*slope), -0.35, 0.35);
        if (std::abs(step) < 1e-7) break;
        const double norm = 1.0 / std::sqrt(1.0 + step*step);
        const double next_c = (c - step*s)*norm, next_s = (s + step*c)*norm;
        const double next = score(next_c, next_s);
        if (next <= best) break;
        c = next_c;
        s = next_s;
        best = next;
    }
    return std::atan2(s, c);
}

ThrowMovement preserve_movement(ThrowMovement movement, double yaw_change) noexcept {
    if (yaw_change == 0.0 || (movement.forward == 0 && movement.side == 0)) return movement;
    const double c = std::cos(yaw_change);
    const double s = std::sin(yaw_change);
    const double forward = movement.forward * c - movement.side * s;
    const double side = movement.forward * s + movement.side * c;
    // Preserve direction even if the rotated diagonal exceeds an input axis.
    const double scale = 450.0 / std::max({450.0, std::abs(forward), std::abs(side)});
    return {static_cast<float>(forward * scale), static_cast<float>(side * scale)};
}

} // namespace

StraightThrowInput::Velocity
launch_velocity(const StraightThrowInput& input, ThrowAngles applied) noexcept {
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr StraightThrowInput::Velocity invalid{nan, nan, nan};
    if (!valid(input) || !valid(applied) || std::abs(applied.pitch) > 90.0f) return invalid;

    const double speed = launch_speed(input);
    const double pitch = launch_pitch(applied.pitch);
    const double yaw = std::remainder(applied.yaw, 360.0) * radians;
    const double horizontal = speed * std::cos(pitch);
    const auto& v = input.velocity;
    const double x = horizontal * std::cos(yaw) + inherited_speed * v.x;
    const double y = horizontal * std::sin(yaw) + inherited_speed * v.y;
    const double z = -speed * std::sin(pitch) + inherited_speed * v.z;
    constexpr double limit = std::numeric_limits<float>::max();
    if (std::abs(x) > limit || std::abs(y) > limit || std::abs(z) > limit) return invalid;
    return {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
}

std::optional<StraightThrowResult>
calculate_straight_throw(const StraightThrowInput& input) noexcept {
    if (!valid(input)) return std::nullopt;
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
                const double turn = std::atan2(aim.across, aim.along) *
                                    (input.correction_percent / 100.0);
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
                    turn = clipped_yaw(turn, launch_pitch(command.pitch), speed, forward, left, vertical, cp, sp);
                command.yaw = static_cast<float>(input.command.yaw + turn / radians);
            }
        }
    }

    const double yaw_change = (static_cast<double>(command.yaw) - input.command.yaw) * radians;
    const ThrowAngles model{command.pitch, command.yaw, 0.0f};
    return StraightThrowResult{command, input.third_person ? input.camera : model, input.camera,
                               preserve_movement(input.movement, yaw_change)};
}

bool HeldTrajectory::HorizontalSamples::follows(const StraightThrowInput& input,
                                                double seconds, bool air) const noexcept {
    return previous && seconds >= *previous && seconds - *previous < .040 && air == airborne &&
        input.correction_percent == last.correction_percent &&
        input.strength == last.strength && input.throw_velocity == last.throw_velocity &&
        std::abs(input.velocity.z - last.velocity.z) <= 40.f;
}

void HeldTrajectory::HorizontalSamples::observe(const StraightThrowInput& input,
                                                double seconds, bool air) noexcept {
    const bool follow = follows(input, seconds, air);
    previous = seconds;
    last = input;
    airborne = air;
    const auto& v = input.velocity;
    const float dx = v.x - sample.x, dy = v.y - sample.y;
    const float step2 = dx*dx + dy*dy;
    if (!follow || step2 > 64.f * 64.f || seconds - sample_time >= .075) {
        sample = v;
        sample_time = seconds;
        step = {};
        swing.reset();
        center.reset();
        return;
    }

    // Measure against the last distinct horizontal sample. Extra renders,
    // gravity and sub-unit noise must not consume a phase of the strafe.
    const float prior2 = step.x*step.x + step.y*step.y;
    const float noise2 = std::clamp(.05f * .05f * prior2, .5f * .5f, 1.5f * 1.5f);
    if (step2 >= noise2) {
        const float net_x = dx + step.x, net_y = dy + step.y;
        const float net2 = net_x*net_x + net_y*net_y;
        const float smaller = std::min(step2, prior2);
        const bool continuing = center.has_value();
        center.reset();
        if (net2 <= .25f * smaller) {
            // Opposite steps cancel a steady drift. The second difference
            // estimates the signed swing one sample ago. Extrapolate its
            // size by one step so shrinking oscillations stay centered.
            const Velocity amplitude{.25f*(dx - step.x), .25f*(dy - step.y), 0};
            // On the ground a brake followed by fresh acceleration can look
            // similar. Require a close return or one more alternating step.
            if (airborne || swing || net2 <= .125f * .125f * smaller) {
                const float sx = swing ? 2*amplitude.x + swing->x : amplitude.x;
                const float sy = swing ? 2*amplitude.y + swing->y : amplitude.y;
                center = Velocity{v.x - sx, v.y - sy, 0};
                // Follow the same side of this pair as its center moves.
                // Extra renders and repeated commands do not flip sides.
                opposite_phase = continuing && !opposite_phase;
            }
            swing = amplitude;
        } else {
            swing.reset();
        }
        sample = v;
        sample_time = seconds;
        step = {dx, dy, 0};
    }
}

std::optional<HeldTrajectory::Midpoint>
HeldTrajectory::HorizontalSamples::midpoint(Velocity current, double seconds) const noexcept {
    if (!center || seconds < sample_time || seconds - sample_time >= .075) return std::nullopt;
    // A render can have either phase of the last command pair. Never apply
    // a command midpoint to an unrelated velocity after a turn or stop.
    const auto near_phase = [&](float x, float y) {
        const float dx = current.x - x, dy = current.y - y;
        return dx*dx + dy*dy <= 1.5f*1.5f;
    };
    if (!near_phase(sample.x, sample.y) &&
        !near_phase(2*center->x - sample.x, 2*center->y - sample.y))
        return std::nullopt;
    // Fade the range difference after solving. Interpolating player
    // velocity first can cross the underhand stall on the way to rest.
    const double settle = smooth_step((seconds - sample_time - .022) / .053);
    return Midpoint{{center->x, center->y, current.z}, 1.0 - settle};
}

std::optional<StraightThrowInput::Velocity>
HeldTrajectory::preview_motion(const StraightThrowInput& input, double seconds, bool air) const noexcept {
    const auto& history = commands_;
    const auto& v = input.velocity;
    if (!history.follows(input,seconds,air) || !valid(input) ||
        input.correction_percent <= 0 || (v.x == 0 && v.y == 0)) return std::nullopt;
    const auto& last = history.last.velocity;
    const double yaw = std::remainder(input.command.yaw,360.)*radians;
    const auto forward = [&](double vx, double vy) { return vx*std::cos(yaw)+vy*std::sin(yaw); };
    // Interpolated frames can alternate even when the movement commands
    // themselves do not. Keep one movement sample for this command while
    // letting the camera move freely. A stop or reversal is always live.
    const bool nearby = seconds-*history.previous < .024 &&
        double(v.x)*last.x+double(v.y)*last.y > 0 &&
        std::hypot(v.x-last.x,v.y-last.y) <= 48.f && std::abs(v.z-last.z) <= 16.f &&
        (v.x!=last.x || v.y!=last.y || v.z!=last.z) &&
        (std::abs(forward(last.x,last.y)) >= .01 || std::abs(forward(v.x,v.y)) >= .01);
    if (!history.center) return nearby ? std::optional{last} : std::nullopt;
    const auto& sample = history.sample;
    const auto middle = history.midpoint(sample,*history.previous);
    if (!middle || middle->weight <= 0) return std::nullopt;

    // One draw may see a whole command, another the interpolated movement
    // between commands. Accept only points on this pair's short segment.
    const double dx = 2.*(middle->velocity.x-sample.x);
    const double dy = 2.*(middle->velocity.y-sample.y);
    const double length2 = dx*dx+dy*dy;
    if (length2 < .01 || length2 > 64.*64.) return std::nullopt;
    const double x = v.x-sample.x, y = v.y-sample.y;
    const double t = std::clamp((x*dx+y*dy)/length2,0.,1.);
    if (!nearby && std::hypot(x-t*dx,y-t*dy) > 2.) return std::nullopt;
    if (std::abs(forward(sample.x,sample.y)) < .01 && std::abs(forward(dx,dy)) < .01)
        return std::nullopt;

    // A common landing distance does not imply a common arc. Trace one
    // attainable launch, including its initial offset, time and bounces.
    const double phase = history.opposite_phase ? middle->weight : 0.;
    const auto z = last.z;
    return Velocity{float(sample.x+phase*dx),float(sample.y+phase*dy),
                    std::abs(v.z-z) <= 16.f ? z : v.z};
}

void HeldTrajectory::observe_command(const StraightThrowInput& input, double seconds,
                                     bool airborne) noexcept {
    if (!std::isfinite(seconds) || input.correction_percent <= 0 || !valid(input)) {
        reset();
        return;
    }
    const auto& v = input.velocity;
    const auto& last = commands_.last;
    const double dt = seconds - commands_.previous.value_or(seconds);
    const double dx = last.velocity.x - v.x, dy = last.velocity.y - v.y;
    const double step = std::hypot(dx, dy);
    const bool braking = dx*v.x + dy*v.y >= 0;
    const bool ease = commands_.follows(input, seconds, airborne) && !commands_.center &&
        std::abs(input.command.pitch - last.command.pitch) < 1.f &&
        std::abs(std::remainder(input.command.yaw - last.command.yaw, 360.f)) < 1.f &&
        step <= (braking ? 48.0 : 16.0) && std::hypot(v.x,v.y) > 0;
    commands_.observe(input, seconds, airborne);
    if (!ease || commands_.center) {
        residual_ = {};
        return;
    }

    // Only horizontal motion contributes to the short braking/acceleration
    // tail. Apply it to the reference range, never to the native velocity.
    const double decay = std::exp(-std::max(dt,.003) / (braking ? .009 : .007));
    const double x = (residual_.x + dx)*decay, y = (residual_.y + dy)*decay;
    const double length = std::hypot(x,y);
    const double limit = braking ? 6.4 : 2.0;
    const double scale = limit / std::max(limit,length) * smooth_step(std::hypot(v.x,v.y)/20.);
    residual_ = length < .001 ? Velocity{} : Velocity{float(x*scale),float(y*scale),0};
}

namespace {
// Use a level floor solely to choose a stable W/S range. The native
// predictor still traces the actual starting position, terrain and bounces.
// Rotate the impulse in the vertical plane of the real horizontal flight.
// This preserves both throw power and the transverse velocity cancellation.
struct RangeArc {
    double speed, height, dx, dy, horizontal, vertical;
    double along, up, side;
    static constexpr double offset = 16.0, gravity = 320.0;
    struct Turn { double along, up; };

    RangeArc(const StraightThrowInput& input, ThrowAngles command) noexcept {
        speed = launch_speed(input);
        height = 64.0 + 12.0*(std::clamp<double>(input.strength,0,1)-1.0);
        const double yaw = std::remainder(command.yaw,360.) * radians;
        const double pitch = launch_pitch(command.pitch);
        const double x = speed*std::cos(pitch)*std::cos(yaw);
        const double y = speed*std::cos(pitch)*std::sin(yaw);
        const double vx = x + inherited_speed*input.velocity.x;
        const double vy = y + inherited_speed*input.velocity.y;
        horizontal = std::hypot(vx,vy);
        dx = horizontal > 0 ? vx/horizontal : 1;
        dy = horizontal > 0 ? vy/horizontal : 0;
        along = x*dx + y*dy;
        side = y*dx - x*dy;
        up = -speed*std::sin(pitch);
        vertical = up + inherited_speed*input.velocity.z;
    }

    Turn rotate(double angle) const noexcept {
        const double c = std::cos(angle), s = std::sin(angle);
        return {along*c - up*s, up*c + along*s};
    }

    double range(double angle = 0) const noexcept {
        const auto turn = rotate(angle);
        const double z = vertical + (turn.up-up);
        const double h = height + offset*turn.up/speed;
        const double time = (z + std::sqrt(z*z + 2*gravity*h)) / gravity;
        const double forward = horizontal + (turn.along-along);
        return std::hypot(forward*time + offset*turn.along/speed, offset*side/speed);
    }

    struct Limits { double angle, low, high; };
    Limits limits(double max_turn) const noexcept {
        // Bound both the physical turn and its effect on a weak resultant.
        // Taper near a range maximum instead of jumping to the high arc.
        const double base = range();
        // The fixed transverse component can consume most of an underhand
        // impulse. Bound the 3D turn by its chord length and stay inside
        // a small interval on the remaining circle.
        const double radius = std::hypot(along,up);
        if (radius < .001 || horizontal < 1.) return {0,base,base};
        const double chord = 2*std::min(speed,std::hypot(horizontal,vertical)) *
                             std::sin(.5*max_turn);
        double angle = 2*std::asin(std::min(std::sin(6*radians),.5*std::min(chord,.25*horizontal)/radius));
        const double sensitivity = std::abs(range(.005)-range(-.005))/.01;
        angle *= smooth_step(sensitivity/std::max(40.0, .35*base));
        const double a = range(-angle), b = range(angle);
        return {angle,std::min({a,b,base}),std::max({a,b,base})};
    }

    // At very low power the sideways correction can consume almost the
    // whole throw. If the two ranges still cannot meet, spend the remaining
    // turn budget on pitch. Bound extra horizontal deflection to 0.75
    // degrees, including when a small resultant magnifies the angle.
    void settle(const StraightThrowInput& input, StraightThrowResult& result,
                double delta, double remaining, double percent) const noexcept {
        if (remaining < 1e-6 || std::abs(delta) < .001 || horizontal < 1.) return;
        const double planar = std::hypot(along,side);
        const double tolerance = std::tan(.75*radians*percent);
        const double limit = std::min(.2*horizontal,
            tolerance*horizontal*planar/(std::abs(side)+tolerance*std::abs(along)));
        // The change in horizontal speed over this tilt is bounded by
        // |up| * tilt + speed * tilt^2 / 2. Turning toward level only
        // needs the linear bound until the original elevation is mirrored.
        const double root = std::sqrt(up*up + 2*speed*limit);
        double cap = 2*limit/(root+std::abs(up));
        if (delta*up < 0.) cap = std::max(cap,std::min(limit/std::abs(up),2*std::abs(up)/speed));
        const double budget = std::min(remaining,cap);
        const double pitch = launch_pitch(result.command.pitch);
        auto at = [&](double tilt) {
            auto shot = result.command;
            shot.pitch = static_cast<float>(command_pitch(pitch-tilt));
            return shot;
        };
        double start = 0, end = std::copysign(budget,delta);
        const double base = range();
        const double gain = RangeArc(input,at(end)).range()-base;
        if (delta*gain <= 0.) return;
        if (std::abs(gain)>std::abs(delta)) {
            for (int i=0;i<13;++i) {
                const double mid = .5*(start+end);
                if ((RangeArc(input,at(mid)).range()-base < delta) == (delta>0)) start = mid;
                else end = mid;
            }
        }
        result.command = at(end);
        result.range_adjusted = true;
        if (!input.third_person) result.pre_render.pitch = result.command.pitch;
    }

    void aim(const StraightThrowInput& input, StraightThrowResult& result,
             double target, double limit) const noexcept {
        const double initial = range();
        if (std::abs(target-initial) < .001 || limit < 1e-7) return;
        const bool higher = target > initial;
        double end = range(limit) > range(-limit) ? limit : -limit;
        if (!higher) end = -end;
        double start = 0;
        if ((range(end)-initial)*(target-initial) <= 0) return;
        // Search only the small local interval. The target is clamped
        // to what this phase can attain before doing any angle conversion.
        for (int i=0; i<16; ++i) {
            const double mid = .5*(start+end);
            if ((range(mid) < target) == higher) start = mid;
            else end = mid;
        }
        const auto turn = rotate(.5*(start+end));
        const double x = turn.along*dx - side*dy, y = turn.along*dy + side*dx;
        const double elevation = std::atan2(-turn.up,std::hypot(x,y));
        if (elevation <= launch_pitch(-89) || elevation >= launch_pitch(89)) return;
        const double yaw = std::atan2(y,x)/radians;
        const double delta = std::remainder(yaw-input.command.yaw,360.);
        result.command.pitch = static_cast<float>(command_pitch(elevation));
        result.command.yaw = static_cast<float>(input.command.yaw + delta);
        result.range_adjusted = true;
        result.movement = preserve_movement(input.movement,
            (double(result.command.yaw)-input.command.yaw)*radians);
        if (!input.third_person) result.pre_render = {result.command.pitch,result.command.yaw,0};
    }
};
} // namespace

std::optional<StraightThrowResult>
HeldTrajectory::solve(const StraightThrowInput& input, double seconds, bool airborne) const noexcept {
    auto result = calculate_straight_throw(input);
    if (!result || input.correction_percent <= 0 || std::abs(result->command.pitch) >= 88 ||
        !commands_.follows(input,seconds,airborne)) return result;

    const auto& v = input.velocity;
    if (v.x == 0 && v.y == 0) return result;
    // Sample the fade on the command clock. Every render of one movement
    // sample sees the same solution, even at the end of an alternation.
    const auto middle = commands_.midpoint(v,*commands_.previous);
    auto reference = input;
    if (middle) {
        reference.velocity = middle->velocity;
    } else {
        const auto& last = commands_.last.velocity;
        if ((residual_.x == 0 && residual_.y == 0) ||
            std::hypot(v.x-last.x,v.y-last.y) > 1.5f) return result;
        reference.velocity = {v.x+residual_.x, v.y+residual_.y, v.z};
    }

    // Keep ordinary lateral movement unchanged. A detected alternation
    // can still affect range while the forward velocity stays constant.
    const double yaw = std::remainder(input.command.yaw,360.)*radians;
    const double forward = v.x*std::cos(yaw) + v.y*std::sin(yaw);
    const double base_forward = reference.velocity.x*std::cos(yaw) + reference.velocity.y*std::sin(yaw);
    if (!middle && std::abs(forward-base_forward) < 1e-4) return result;
    // At low power preserve pure lateral throws near cancellation. Fade
    // this exception over a few units/s so rounding noise cannot toggle it.
    const double fore_aft = std::abs(base_forward) + std::abs(forward-base_forward);
    const double weight = std::lerp(smooth_step(fore_aft/8.),1.,smooth_step(2*input.strength));
    if (weight == 0) return result;
    const auto center = calculate_straight_throw(reference);
    if (!center) return result;
    const RangeArc arc(input,result->command);
    const double percent = std::min(1.0,input.correction_percent/100.);
    // At low power the same small turn changes vertical speed much less.
    // Allow up to five degrees underhand, tapering to three at full power.
    const double max_turn = (5.-2.*std::clamp<double>(input.strength,0,1))*radians*percent;
    const auto bounds = arc.limits(max_turn);
    double target = RangeArc(reference,center->command).range();
    double extra = 0, fade = 0;
    if (middle) {
        // Both phases must aim for the same attainable distance. Near
        // cancellation the midpoint itself can have almost zero range.
        auto opposite = input;
        opposite.velocity = {2*reference.velocity.x-v.x,2*reference.velocity.y-v.y,v.z};
        const auto other = calculate_straight_throw(opposite);
        if (!other) return result;
        const RangeArc phase(opposite,other->command);
        const auto alternate = phase.limits(max_turn);
        const double low = std::max(bounds.low,alternate.low);
        const double high = std::min(bounds.high,alternate.high);
        target = std::lerp(.5*(arc.range()+phase.range()),target,smooth_step(2*input.strength));
        if (opposite.velocity.x == 0 && opposite.velocity.y == 0) target = phase.range();
        target = low <= high ? std::clamp(target,low,high) : .5*(low+high);
        if (low > high && input.strength < .5f) {
            // Keep the exact heading whenever both sides can cancel drift.
            // Only a genuinely unreachable strafe may use the last bit of pitch.
            const auto lateral = [&](Velocity motion) {
                return std::abs(motion.y*std::cos(yaw) - motion.x*std::sin(yaw));
            };
            const double transverse = inherited_speed*std::max(lateral(v),lateral(opposite.velocity))/arc.speed;
            const double weak = 1.-smooth_step(2.*input.strength);
            extra = target-std::clamp(target,bounds.low,bounds.high);
            fade = middle->weight*weight*weak*smooth_step((transverse-1.)/.10);
        }
        target = std::lerp(arc.range(),target,middle->weight);
    }
    target = std::lerp(arc.range(),std::clamp(target,bounds.low,bounds.high),weight);
    arc.aim(input,*result,target,bounds.angle);
    if (std::abs(extra)*fade > .001) {
        const RangeArc current(input,result->command);
        const double chord = std::hypot(current.along-arc.along,current.up-arc.up);
        const double used = 2*std::asin(std::min(1.,.5*chord/arc.speed));
        current.settle(input,*result,extra*fade,(max_turn-used)*fade,percent*fade);
    }
    return result;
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
    if (weight == 0.0 || weight == 1.0 || old_weight == 0.0) return raw * weight;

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
    if (start * raw <= 0.0) return base;
    const double residual = std::remainder(angle - start * weight, 360.0);
    if (std::abs(raw) >= std::abs(start)) return base + residual;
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
        pose_ = target + (pose_ - last_target_ + initial_error * t) * decay
                       + change * (decay - 2.0 * ramp);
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
    if (!std::isfinite(seconds) || elapsed < 0.0 || elapsed > 0.25) reset();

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
        if (previous_ && elapsed > 0.0) advance(target, std::min(elapsed, 1.0 / 30.0));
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
    result.pre_render = {
        static_cast<float>(std::clamp(input.command.pitch + pose_.pitch, -89.0, 89.0)),
        static_cast<float>(input.command.yaw + pose_.yaw), 0.0f};
}

} // namespace fc
