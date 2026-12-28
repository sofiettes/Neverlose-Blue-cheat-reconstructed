#include "fc/mock.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace {
// Independent reference for the velocity added by native grenade prediction.
constexpr double inherited_speed = 1.25;

void check(bool passed, const char* message) {
    if (!passed) throw std::runtime_error(message);
}

fc::StraightThrowInput sample() {
    fc::StraightThrowInput input{};
    input.alive = input.holding_grenade = true;
    input.strength = 1.0f;
    input.throw_velocity = 750.0f;
    input.velocity = {0, 150, 0};
    input.command = {0, 0, 2};
    input.camera = {7, 45, -1};
    return input;
}

void check_angles(const fc::StraightThrowInput& input, double pitch, double yaw) {
    const auto result = fc::calculate_straight_throw(input);
    check(result.has_value(), "valid throw skipped");
    check(std::abs(result->command.pitch - pitch) < 0.0001, "pitch mismatch");
    check(std::abs(result->command.yaw - yaw) < 0.0001, "yaw mismatch");
    check(result->command.roll == input.command.roll, "command roll changed");
    check(result->override_view == input.camera, "player camera changed");
    const fc::ThrowAngles model{result->command.pitch, result->command.yaw, 0.0f};
    check(result->pre_render == (input.third_person ? input.camera : model), "incorrect model view");
}

void reference_angles() {
    // Intersect the desired launch ray with the velocity sphere centered on
    // the inherited motion. For a missed ray use its nearest tangent.
    auto input = sample();
    check_angles(input, 0.357617, -16.363198);
    input.third_person = true;
    check_angles(input, 0.357617, -16.363198);
    input.strength = 0.5f;
    check_angles(input, 0.870843, -25.640062);
    input.strength = 0.0f;
    check_angles(input, 5.615456, -68.113472);
    input.strength = -1.0f;
    input.throw_velocity = 0.0f;
    input.command = {0, 90};
    input.velocity = {10, 5, 20};
    check_angles(input, 24.299543, 104.431857);
    input = sample();
    input.command = {12, 179};
    input.velocity = {50, -120, 70};
    check_angles(input, 18.324735, 166.042483);
    input.command = {0, 179};
    input.velocity = {0, 100, 0};
    check_angles(input, 0.128253, 189.832093);
    input.command = {25, 0};
    input.strength = 0;
    input.velocity = {-90, 0, 550};
    check_angles(input, 15.844795, 0);
    input.command = {45, 90};
    input.velocity = {};
    check_angles(input, 45, 90);
    input.command = {-45, -90};
    check_angles(input, -45, -90);
    input.command = {-89, 15};
    check_angles(input, -89, 15);
    input = sample();
    input.throw_velocity = 900.0f;
    const auto capped = fc::calculate_straight_throw(input);
    input.throw_velocity = 1500.0f;
    input.strength = 2.0f;
    const auto excess = fc::calculate_straight_throw(input);
    check(capped && excess && capped->command == excess->command, "speed or strength exceeded cap");
}

constexpr double rad = std::numbers::pi / 180.0;
struct Vector { double x, y, z; };

// Reapply the native launch model in world coordinates to the output command.
// This checks the actual direction rather than just intermediate angles.
Vector launch(fc::ThrowAngles command) {
    const double pitch = (command.pitch - (90.0 - std::abs(command.pitch)) * 10 / 90) * rad;
    const double yaw = command.yaw * rad;
    return {std::cos(pitch)*std::cos(yaw), std::cos(pitch)*std::sin(yaw), -std::sin(pitch)};
}

double direction_error(const fc::StraightThrowInput& input, const fc::StraightThrowResult& result) {
    const auto target = launch(input.command);
    auto actual = launch(result.command);
    const double speed = 675.0 * (0.3 + 0.7*input.strength);
    actual.x = actual.x*speed + inherited_speed*input.velocity.x;
    actual.y = actual.y*speed + inherited_speed*input.velocity.y;
    actual.z = actual.z*speed + inherited_speed*input.velocity.z;
    const double along = actual.x*target.x + actual.y*target.y + actual.z*target.z;
    const double across = std::hypot(actual.x - along*target.x, actual.y - along*target.y,
                                     actual.z - along*target.z);
    return std::atan2(across, along) / rad;
}

Vector movement(float yaw, fc::ThrowMovement axes) {
    const double c = std::cos(yaw * rad), s = std::sin(yaw * rad);
    return {axes.forward*c + axes.side*s, axes.forward*s - axes.side*c, 0};
}

void trajectories() {
    auto input = sample();
    input.movement = {210, -160};
    for (int p = -89; p <= 89; ++p) {
        input.command = {static_cast<float>(p), 179.75f, -1.0f};
        input.velocity = {};
        const auto result = fc::calculate_straight_throw(input);
        check(result && result->command == input.command, "stationary lineup changed");
        check(result->movement == input.movement, "stationary movement changed");
    }
    for (float strength : {0.0f, 0.5f, 1.0f}) {
        input.strength = strength;
        for (int p = -40; p <= 40; p += 5) {
            for (int y = -180; y <= 180; y += 5) {
                input.command = {static_cast<float>(p), static_cast<float>(y), 0};
                for (float vertical : {-40.0f, 0.0f, 40.0f}) {
                    input.velocity = {35, -65, vertical};
                    const auto result = fc::calculate_straight_throw(input);
                    check(result && direction_error(input, *result) < 0.0001, "moving throw drifted");
                    const auto before = movement(input.command.yaw, input.movement);
                    const auto after = movement(result->command.yaw, result->movement);
                    check(std::hypot(before.x - after.x, before.y - after.y) < 0.0001,
                          "correction steered the player");
                }
            }
        }
    }

    // Horizontal launch with a weak throw and more sideways drift than launch
    // speed. Compare with the geometric bound of the reachable directions.
    input = sample();
    input.command.pitch = 9;
    input.strength = 0;
    input.velocity = {0, 250, 0};
    input.movement = {450, 450};
    const auto limited = fc::calculate_straight_throw(input);
    const double minimum_error = std::acos(202.5 / (250 * inherited_speed)) / rad;
    check(limited && std::abs(direction_error(input, *limited) - minimum_error) < 0.0001,
          "missed nearest reachable direction");
    check(std::max(std::abs(limited->movement.forward), std::abs(limited->movement.side)) <= 450,
          "diagonal input exceeded axis limit");
    const auto after = movement(limited->command.yaw, limited->movement);
    check(after.x > 0 && std::abs(after.x + after.y) < 0.0001, "diagonal direction changed");

    for (float noise : {-0.001f, 0.0f, 0.001f}) {
        input.velocity = {-250, noise, 0};
        const auto result = fc::calculate_straight_throw(input);
        check(result && std::abs(result->command.yaw) < 0.001, "unstable backwards throw");
    }
    // At almost exact cancellation, avoid cancelling the last bit of
    // lateral momentum as well. There is no unique straight solution.
    input.velocity = {static_cast<float>(-202.5 / inherited_speed), 0.116f, 0};
    const auto opposing = fc::calculate_straight_throw(input).value();
    const auto residual = launch(opposing.command);
    check(residual.y * 202.5 + input.velocity.y * inherited_speed > 0.14,
          "backward correction stalled the throw");

    // A clipped pitch changes how much horizontal speed is available.
    // Check both sides of the launch circle with mirrored side velocities.
    for (float sign : {-1.0f, 1.0f}) {
        input.command.pitch = 1;
        input.velocity = {27.84f, sign * 1.044f, -157.76f};
        const auto limit = fc::calculate_straight_throw(input).value();
        check(limit.command.pitch == -89 && direction_error(input, limit) < 0.49,
              "pitch limit left an avoidable lateral error");
        input.command.pitch = 0;
        input.velocity = {116, sign * 0.116f, -141.52f};
        const auto near = fc::calculate_straight_throw(input).value();
        check(std::abs(near.command.yaw) < 3 && direction_error(input, near) < 0.21,
              "pitch limit switched to a slower trajectory");
    }
}

void underhand_strafing() {
    auto input = sample();
    input.command.pitch = 9; // Horizontal after applying the game's pitch adjustment.
    input.strength = 0;
    constexpr double impulse = 202.5;
    constexpr double threshold = impulse / inherited_speed;
    for (float sign : {-1.0f, 1.0f}) {
        input.movement = {0, -450 * sign};
        for (float forward : {-30.0f, -10.0f, 0.0f, 10.0f, 40.0f, 100.0f}) {
            double last_yaw = 0, last_heading = 0;
            for (int i = 0; i <= 2500; ++i) {
                const float speed = i / 10.0f;
                input.velocity = {forward, sign * speed, 0};
                const auto result = fc::calculate_straight_throw(input).value();
                const auto direction = launch(result.command);
                const double x = impulse * direction.x + inherited_speed * forward;
                const double y = impulse * direction.y * sign + inherited_speed * speed;
                const double heading = std::atan2(y, x) / rad;
                check(std::abs(direction.z) < 1e-6 && result.override_view == input.camera,
                      "horizontal strafe affected pitch or camera");
                check(heading > -0.0001, "overcorrected across the target");
                const auto wish = movement(result.command.yaw, result.movement);
                check(std::hypot(wish.x, wish.y - sign * 450) < 0.0001,
                      "underhand correction changed movement");
                if (forward == 0) {
                    if (speed <= threshold - 2)
                        check(heading < 0.0001, "ordinary underhand throw drifted");
                    if (speed >= threshold + 2)
                        check(std::abs(heading - std::acos(threshold / speed) / rad) < 0.0001,
                              "saturated underhand missed nearest attainable direction");
                    if (speed == threshold)
                        check(heading < 3, "too much bias near cancellation");
                    check(std::hypot(x, y) >= 20, "underhand strafe stalled the throw");
                    check(std::abs(heading - last_heading) < 0.37 &&
                          std::abs(result.command.yaw - last_yaw) < 0.26,
                          "underhand strafe snapped near cancellation");
                } else {
                    const double step = forward > 0 ? 0.42 : 1.2;
                    check(std::abs(heading - last_heading) < step &&
                          std::abs(result.command.yaw - last_yaw) < step,
                          "diagonal underhand strafe snapped near cancellation");
                }
                last_heading = heading;
                last_yaw = result.command.yaw;
            }
        }
    }

    // At higher strengths the whole lateral sweep is reachable.
    for (float power : {0.25f, 0.5f, 1.0f}) {
        input.strength = power;
        for (int i = -250; i <= 250; ++i) {
            input.velocity = {0, static_cast<float>(i), 0};
            const auto result = fc::calculate_straight_throw(input).value();
            check(direction_error(input, result) < 0.0001, "stronger throws drifted");
        }
    }
}

void correction_strength() {
    auto input = sample();
    check(input.correction_percent == 100, "existing throws lost full correction by default");
    constexpr int settings[]{std::numeric_limits<int>::min(), -1, 0, 1, 50, 90, 95, 100, 101,
                             std::numeric_limits<int>::max()};
    auto solve = [&](int percent) {
        input.correction_percent = percent;
        const auto result = fc::calculate_straight_throw(input).value();
        check(result.override_view == input.camera && result.command.roll == input.command.roll,
              "correction strength changed the player camera or roll");
        check(std::abs(result.command.pitch) <= 89 && std::isfinite(result.command.yaw),
              "correction strength produced invalid angles");
        const auto before = movement(input.command.yaw, input.movement);
        const auto after = movement(result.command.yaw, result.movement);
        check(std::hypot(before.x - after.x, before.y - after.y) < 0.0001,
              "correction strength changed strafe direction or speed");
        if (percent <= 0)
            check(result.command == input.command && result.movement == input.movement,
                  "zero correction changed the command");
        return result;
    };

    // At 150 units/s an underhand throw can cancel all lateral drift.
    // At 200 the best direction is tangent to the reachable launch circle.
    // The slider scales that solved turn, including near the 162-unit/s limit.
    input.command = {9, 0, 2};
    input.strength = 0;
    input.movement = {0, -450};
    for (float lateral : {150.0f, 162.0f, 200.0f}) {
        input.velocity = {0, lateral, 0};
        const auto full = solve(100);
        const double ratio = lateral * inherited_speed / 202.5;
        if (lateral != 162)
            check(std::abs(full.command.yaw + std::asin(std::min(ratio, 1 / ratio)) / rad) < 0.0001,
                  "full correction missed the underhand solution");
        double previous_error = 180;
        for (int percent : settings) {
            const auto result = solve(percent);
            const double fraction = std::clamp(percent, 0, 100) / 100.0;
            check(std::abs(result.command.yaw - fraction * full.command.yaw) < 0.0001 &&
                  std::abs(result.command.pitch - 9) < 0.0001, "wrong partial underhand turn");
            const double error = direction_error(input, result);
            check(error <= previous_error + 0.0001, "more correction increased lateral drift");
            previous_error = error;
            if (percent >= 100)
                check(result.command == full.command && result.movement == full.movement,
                      "correction exceeded the full solution");
        }
    }

    // A turn across the yaw seam also changes elevation. Independently
    // interpolate the world launch vectors along their shorter great circle.
    input.movement = {210, -160};
    for (float power : {0.0f, 0.5f, 1.0f}) {
        input.strength = power;
        for (float sign : {-1.0f, 1.0f}) {
            input.command = {-3, sign * 179.75f, 2};
            input.velocity = {20, sign * 60, 70};
            const auto start = launch(input.command);
            const auto end = launch(solve(100).command);
            check(start.y * end.y < 0, "fixture did not cross the yaw seam");
            const double arc = std::acos(start.x * end.x + start.y * end.y + start.z * end.z);
            for (int percent : settings) {
                const double fraction = std::clamp(percent, 0, 100) / 100.0;
                const double a = std::sin((1 - fraction) * arc) / std::sin(arc);
                const double b = std::sin(fraction * arc) / std::sin(arc);
                const auto actual = launch(solve(percent).command);
                check(std::hypot(actual.x - a * start.x - b * end.x,
                                 actual.y - a * start.y - b * end.y,
                                 actual.z - a * start.z - b * end.z) < 1e-6,
                      "partial correction left the launch plane or took the long turn");
            }
            input.command.pitch = sign * 89;
            for (int percent : settings) solve(percent);
            input.velocity = {};
            for (int percent : settings) {
                const auto still = solve(percent);
                check(still.command == input.command && still.movement == input.movement,
                      "correction strength moved a stationary lineup");
            }
        }
    }
}

// Independent flat-ground first-impact check. The predictor uses the actual
// launch vector, including the movement component, at the corrected angle.
double first_impact(const fc::StraightThrowInput& input, fc::ThrowAngles command) {
    const auto d = launch(command);
    const auto speed = 675.0 * (.3 + .7*input.strength);
    const Vector v{speed*d.x + 1.25*input.velocity.x, speed*d.y + 1.25*input.velocity.y,
                   speed*d.z + 1.25*input.velocity.z};
    const auto height = 52. + 12.*input.strength + 16.*d.z;
    const auto time = (v.z + std::sqrt(v.z*v.z + 640.*height))/320.;
    return std::hypot(16.*d.x + time*v.x,16.*d.y + time*v.y);
}

fc::ThrowAngles check_path(const fc::HeldTrajectory& history, const fc::StraightThrowInput& input,
                           double now, bool air, bool unreachable_pair = false) {
    const auto solved = history.solve(input,now,air).value();
    const auto base = fc::calculate_straight_throw(input).value().command;
    const auto& cmd = solved.command;
    const auto v = fc::launch_velocity(input,cmd);
    const auto raw = fc::launch_velocity(input,base);
    const auto impulse = std::hypot(v.x-1.25*input.velocity.x, v.y-1.25*input.velocity.y,
                                    v.z-1.25*input.velocity.z);
    const auto a = launch(base), b = launch(cmd);
    check(std::abs(impulse - 675.*(.3+.7*input.strength)) < .001, "impossible throw power");
    check(cmd.roll == input.command.roll && solved.override_view == input.camera &&
          std::abs(cmd.pitch)<=89 && a.x*b.x+a.y*b.y+a.z*b.z >= std::cos((5.001-2*input.strength)*rad),
          "range adjustment moved camera or exceeded its turn limit");
    if (std::hypot(raw.x,raw.y) > 1.) {
        const double dot = double(raw.x)*v.x+double(raw.y)*v.y;
        const double allowed = unreachable_pair && input.strength<.5f ? dot*std::tan(.75*rad) : 0.;
        check(std::abs(raw.x*double(v.y)-raw.y*double(v.x)) < .001*std::hypot(raw.x,raw.y)+allowed &&
              dot > 0, "range adjustment steered the launch sideways");
    }
    const auto before = movement(input.command.yaw,input.movement);
    const auto after = movement(cmd.yaw,solved.movement);
    check(std::hypot(before.x-after.x,before.y-after.y)<.001, "range adjustment changed movement");
    return cmd;
}

void held_trajectory() {
    auto input = sample();
    input.command = {9,0,3};
    input.strength = 0;
    fc::HeldTrajectory line;
    // The W/S range solution must leave pure sideways cancellation alone.
    for (float sign : {-1.f,1.f}) for (int frames : {2,4,6,9}) {
        line.reset();
        for (int tick=0; tick<=60; ++tick) {
            input.velocity = {0, sign*(150+tick*.4f),0};
            const auto base = fc::calculate_straight_throw(input)->command;
            line.observe_command(input,tick/64.,false);
            for (int frame=0;frame<frames;++frame)
                check(check_path(line,input,(tick+double(frame)/frames)/64.,false)==base,
                      "pure lateral throw acquired a pitch offset");
        }
    }
    input.velocity = {130,60,0};
    line.observe_command(input,2,false);
    input.velocity.x -= 10;
    line.observe_command(input,2.01,false);
    check(line.solve(input,2.01,false)->range_adjusted, "braking had no response");
    input.strength = .5f;
    check(!line.solve(input,2.012,false)->range_adjusted,"power change retained an offset");
    input.strength = 0;
    check(!line.solve(input,2.012,true)->range_adjusted,"ground offset survived a jump");
    check(!line.solve(input,2.06,false)->range_adjusted,"stale launch offset");
    check(!line.solve(input,1.9,false)->range_adjusted,"backward clock retained history");
    input.correction_percent = 0;
    check(check_path(line,input,2.012,false)==input.command,"zero correction adjusted range");
    input.alive = false;
    check(!line.solve(input,2.012,false),"inactive player got a launch");
}

void braking_trajectory() {
    auto input = sample();
    input.command = {9,0,1};
    for (int rate : {64,128}) for (int frames : {2,4,8})
    for (float direction : {-1.f,1.f}) for (float side : {0.f,.75f}) {
        fc::HeldTrajectory line;
        double previous = 0;
        bool eased = false;
        for (int tick=0;tick<18;++tick) {
            const float speed = float(std::max(0,60-6*tick));
            input.velocity = {direction*speed,side*speed,0};
            line.observe_command(input,double(tick)/rate,false);
            const auto cmd = check_path(line,input,double(tick)/rate,false);
            const auto distance = first_impact(input,cmd);
            if (tick) check(direction*(distance-previous) <= .002,"stop bounced backwards");
            if (speed == 0) check(cmd==input.command, "stopped lineup retained a pitch offset");
            if (speed>20 && tick>0)
                eased |= direction*(distance-first_impact(input,fc::calculate_straight_throw(input)->command))>.01;
            for (int f=0; f<frames; ++f)
                check(line.solve(input,(tick+double(f)/frames)/rate,false)->command == cmd,
                      "extra render changed braking distance");
            previous = distance;
        }
        check(eased, "braking did not ease range");
    }
    for (float power : {0.f,.5f,1.f}) for (int percent : {50,100}) {
        fc::HeldTrajectory line;
        input.strength = power;
        input.correction_percent = percent;
        input.command = {-12,179.75f,2};
        input.velocity = {60,10,0};
        line.observe_command(input,0,false);
        input.command = {-11.7f,-179.75f,2};
        input.velocity = {32,6,0};
        line.observe_command(input,.004,false);
        check_path(line,input,.004,false);
        input.velocity = {-5,-2,0};
        line.observe_command(input,.008,false);
        check(!line.solve(input,.008,false)->range_adjusted,"reversal retained braking");
    }
}

void alternating_trajectory() {
    auto input = sample();
    input.movement = {210,-160};
    // Short, moving throws have less vertical speed available to steady
    // their landing distance. Check both a walk and a fast W/S alternation.
    for (bool air : {false,true}) for (int rate : {64,128})
    for (int pattern=0;pattern<4;++pattern) {
        fc::HeldTrajectory line;
        input.command = {0,0,2};
        input.strength = pattern<2 ? .5f : 0.f;
        double previous = 0;
        for (int tick=0;tick<16;++tick) {
            const float s = tick%2 ? 1.f : -1.f;
            if (pattern<2) input.velocity = {(pattern ? -1.f : 1.f)*(170+15*s),170-15*s,0};
            else if (pattern==2) input.velocity = {120+9*s,75-8*s,0};
            else input.velocity = {168+12*s,0,0};
            const double now = double(tick)/rate;
            line.observe_command(input,now,air);
            const auto shot = check_path(line,input,now,air);
            const double range = first_impact(input,shot);
            if (tick>=3) check(std::abs(range-previous)<.005,"short throw range flickered");
            check(line.solve(input,now+.8/rate,air)->command==shot,"short throw preview drifted");
            previous = range;
        }
    }
    // At 185 units/s sideways the inherited motion exceeds the entire
    // underhand impulse. Check both strafe directions and the return to
    // a reachable pair, which must keep its exact horizontal heading.
    for (float side : {-1.f,1.f}) for (bool air : {false,true})
    for (float lateral : {146.f,170.f}) {
        fc::HeldTrajectory line;
        input.strength = 0;
        input.command = {0,0,2};
        double previous = 0;
        for (int tick=0;tick<20;++tick) {
            const float swing = tick%2 ? 15.f : -15.f;
            input.velocity = {170+swing,side*(lateral-swing),0};
            line.observe_command(input,tick/128.,air);
            const auto shot = check_path(line,input,tick/128.,air,lateral==170.f && tick>=2);
            const double range = first_impact(input,shot);
            if (tick>=3 && lateral==170.f)
                check(std::abs(range-previous)<20., "fast W underhand range flickered");
            check(line.solve(input,(tick+.7)/128.,air)->command==shot,"fast underhand preview drifted");
            previous = range;
        }
    }
    input.strength = 1.f;
    for (int rate : {64,128}) for (bool air : {false,true})
    for (float sign : {-1.f,1.f}) for (float pitch : {9.f,0.f,-12.f})
    for (auto [base,amplitude] : {std::pair{0.f,1.f},{4.f,4.f},{168.f,12.f},{170.f,15.f}}) {
        fc::HeldTrajectory line;
        input.command = {pitch,0,2};
        double previous = 0;
        for (int tick=0;tick<24;++tick) {
            const float phase = tick%2 ? amplitude : -amplitude;
            input.velocity = {sign*(base+phase),base>169 ? 170-phase : 0.f,0};
            const double now = double(tick)/rate;
            line.observe_command(input,now,air);
            const auto release = check_path(line,input,now,air);
            const double range = first_impact(input,release);
            if (tick>=3) check(std::abs(range-previous)<.005,"alternating W/S range flickered");
            previous = range;
            for (int frame=0; frame<7; ++frame) {
                const auto preview = line.solve(input,now+frame/(7.*rate),air)->command;
                check(preview == release && first_impact(input,preview)==range,
                      "preview and release produced different paths");
            }
        }
        // Persisting on the same phase must ease to the raw range. Even
        // inside the fade window, the range is constant within one command.
        const auto final = first_impact(input,fc::calculate_straight_throw(input)->command);
        for (int tick=24;tick<34;++tick) {
            const double t = double(tick)/rate;
            line.observe_command(input,t,air);
            const auto cmd = line.solve(input,t,air)->command;
            const auto distance = first_impact(input,cmd);
            check(std::abs(distance-final) <= std::abs(previous-final)+.003,
                  "last phase overshot the real range");
            check(line.solve(input,t+.95/rate,air)->command == cmd,"mid-frame fade changed range");
            previous = distance;
        }
        check(previous==final,"stale midpoint survived a stop");
        input.velocity = {};
        line.observe_command(input,34./rate,air);
        check(check_path(line,input,34./rate,air)==input.command,"resting lineup moved");
    }
}

void airborne_trajectory() {
    auto input = sample();
    // A turn through the yaw seam and a jump must use the live aim and
    // gravity. Rendering fewer frames must not change any subsequent shot.
    for (int rate : {64,128}) for (float sign : {-1.f,1.f})
    for (float power : {0.f,.5f,1.f}) for (float pitch : {-75.f,-30.f,-13.f,0.f,9.f,50.f}) {
        fc::HeldTrajectory line, no_frames;
        input.strength = power;
        input.movement = {-130,250};
        for (int tick=0;tick<rate/2;++tick) {
            const double now = double(tick)/rate;
            const float swing = tick%2 ? 10.f : -10.f;
            input.velocity = {sign*(175+swing),165-swing,200.f-800.f*tick/rate};
            input.command = {pitch,std::remainder(179.f+float(40*now),360.f),2.f};
            line.observe_command(input,now,true);
            no_frames.observe_command(input,now,true);
            const auto shot = check_path(line,input,now,true,true);
            check(no_frames.solve(input,now,true)->command==shot, "release depended on rendering");
            for (int frame=0;frame<5;++frame) {
                auto pan = input;
                pan.command.yaw = std::remainder(input.command.yaw + .2f*frame,360.f);
                check_path(line,pan,now+frame/(5.*rate),true,true);
            }
        }
        input.velocity = {};
        line.observe_command(input,.5,false);
        check(!line.solve(input,.5,false)->range_adjusted, "landing retained air smoothing");
    }
}

void forward_and_backward_strafing() {
    using Velocity = fc::StraightThrowInput::Velocity;
    const auto length = [](Velocity v) { return std::hypot(double(v.x), double(v.y), double(v.z)); };
    const auto distance = [&](Velocity a, Velocity b) { return length({a.x-b.x,a.y-b.y,a.z-b.z}); };
    const auto launch_for = [](const auto& input) {
        return fc::launch_velocity(input, fc::calculate_straight_throw(input)->command);
    };
    auto input = sample();
    input.command = {9, 0, 0};
    input.strength = 0;
    input.velocity = {-200, -3, 0};
    const auto left = launch_for(input);
    input.velocity.y = 3;
    const auto right = launch_for(input);
    check(left.x < 0 && right.x < 0 && distance(left,right) < 1,
          "tiny backward strafe picked opposite underhand tangents");
    for (Velocity v : {Velocity{-115,105,0}, Velocity{-135,85,0}}) {
        input.velocity = v;
        check(direction_error(input, *fc::calculate_straight_throw(input)) < .001,
              "backward damping spoiled a reachable walking throw");
    }
    for (float side : {-1.f,1.f}) {
        Velocity previous{};
        for (int y=145; y<=185; ++y) {
            input.velocity = {170,side*y,0};
            const auto v = launch_for(input);
            if (y>145) check(distance(v,previous) < 5, "running underhand range snapped");
            if (y<=162) check(direction_error(input,*fc::calculate_straight_throw(input)) < .5,
                              "running underhand throw drifted");
            previous = v;
        }
    }

    // At 60 FPS the render samples can skip every second 128 Hz command.
    for (int rate : {64,128}) for (int fps : {60,144,240})
    for (float sign : {-1.f,1.f}) for (float power : {0.f,.5f,1.f}) for (int lag : {0,1}) {
        fc::HeldTrajectory line;
        input.command = {0,0,0};
        input.strength = power;
        const auto velocity = [&](int tick) {
            const float swing = tick%2 ? 15.f : -15.f;
            return Velocity{sign*(170+swing),170-swing,0};
        };
        int tick = -1;
        double now = 0, previous = 0;
        for (int frame=0; now<.5; ++frame) {
            while (tick < int(now*rate)) {
                input.velocity = velocity(++tick);
                line.observe_command(input, double(tick)/rate, true);
            }
            input.velocity = velocity(tick-lag);
            input.velocity.x += float(.35*std::sin(frame*3.1));
            input.velocity.y += float(.35*std::cos(frame*2.7));
            const auto cmd = check_path(line,input,now,true,true);
            const double shown = first_impact(input,cmd);
            if (now>.125 && power==1)
                check(std::abs(previous-shown)<.005,"air range flickered with skipped phases");
            previous = shown;
            now += (1 + .18*std::sin(1.47*frame) + .09*std::cos(.68*frame))/fps;
        }
    }
}

void held_line_timing() {
    for (int rate : {64,128}) for (int fps : {60,144,240})
    for (bool air : {false,true}) for (float sign : {-1.f,1.f})
    for (float power : {0.f,.5f,1.f}) {
        auto input = sample();
        input.strength = power;
        input.command = {0,0,0};
        fc::HeldTrajectory line;
        int tick = -1;
        for (int frame=0; frame<fps/2; ++frame) {
            const double now = double(frame)/fps;
            while (tick < int(now*rate)) {
                ++tick;
                const float s = tick%2 ? 15.f : -15.f;
                input.velocity = {sign*(170+s),170-s,air ? 150.f-800.f*tick/rate : 0.f};
                line.observe_command(input,double(tick)/rate,air);
            }
            if (tick<2) continue;
            for (float step : {15.f,-15.f,0.f,7.5f}) {
                auto render = input;
                render.velocity = {sign*(170+step),170-step,input.velocity.z+(air ? 6.f : 0.f)};
                const auto motion = line.preview_motion(render,now,air);
                check(motion && motion->x==sign*155 && motion->y==185 && motion->z==input.velocity.z,
                      "render rate changed the strafe phase or froze vertical motion");
                render.velocity = *motion;
                render.command.yaw = 5.f;
                const auto turn = line.solve(render,now,air)->command;
                render.command.yaw = 0.f;
                check(turn!=line.solve(render,now,air)->command, "held arc froze a mouse turn");
            }
        }
        const double end = double(tick)/rate;
        auto next = input;
        next.velocity = {};
        check(!line.preview_motion(next,end,air),"a stop kept the moving arc");
        check(!line.preview_motion(input,end,!air),"a landing retained the airborne arc");
        check(!line.preview_motion(input,end+.05,air),"a stale command anchored the preview");
        next = input;
        next.strength = power==0 ? 1.f : 0.f;
        check(!line.preview_motion(next,end,air),"a power change reused a strafe phase");
        for (int i=1;i<=12;++i) line.observe_command(input,end+double(i)/rate,air);
        check(!line.preview_motion(input,end+12./rate,air),"a finished strafe kept the old arc");
    }
}

void presentation() {
    fc::MockEngine engine;
    fc::MockScripts scripts;
    fc::RecordingRenderer renderer;
    fc::Core core(engine, scripts, renderer);
    core.initialize();
    auto input = sample();
    input.velocity.y = 75; // stay within the exponential region for the analytic check
    input.movement = {50, 140};
    const auto raw = fc::calculate_straight_throw(input).value();
    for (int fps : {30, 60, 64, 120, 128, 144, 240}) {
        core.set_straight_throw(true);
        for (int frame = 0; frame <= fps; ++frame) {
            const double time = static_cast<double>(frame) / fps;
            input.presentation_seconds = time;
            const auto view = core.straight_throw(input).value();
            const double t = time / 0.020;
            const double weight = 1 - (1 + t) * std::exp(-t);
            check(std::abs(view.pre_render.yaw - raw.command.yaw * weight) < 0.0001 &&
                  std::abs(view.pre_render.pitch - raw.command.pitch * weight) < 0.0001,
                  "preview response depends on frame rate");
            check(view.command == raw.command && view.movement == raw.movement,
                  "smoothing delayed the release or movement");
            check(view.override_view == input.camera, "smoothing changed camera");
            check(core.straight_throw(input)->pre_render == view.pre_render,
                  "duplicate presentation advanced the filter");
        }
        core.set_straight_throw(false);
    }

    core.set_straight_throw(true);
    input.presentation_seconds = 0;
    check(core.straight_throw(input).has_value(), "initial preview missing");
    input.presentation_seconds = 0.04;
    const auto left = core.straight_throw(input).value();
    input.velocity.y = -150;
    input.presentation_seconds = 0.045;
    const auto right = core.straight_throw(input).value();
    check(left.command.yaw < 0 && right.command.yaw > 0 && right.pre_render.yaw < 0,
          "direction reversal snapped the preview or delayed the command");
    input.command.yaw = 120;
    const auto turn = core.straight_throw(input).value();
    check(std::abs(turn.pre_render.yaw - right.pre_render.yaw - 120) < 0.0001,
          "turning input was smoothed");

    input = sample();
    input.presentation_seconds = 2.0;
    auto neutral = [&] {
        const auto view = core.straight_throw(input).value();
        check(view.pre_render.pitch == input.command.pitch && view.pre_render.yaw == input.command.yaw,
              "previous preview leaked across reset");
        *input.presentation_seconds += 0.02;
        check(core.straight_throw(input)->pre_render.yaw < 0, "preview never resumed");
    };
    neutral(); // long pause
    input.presentation_seconds = 0.0;
    neutral(); // time moved backwards
    input.third_person = true;
    const auto third = core.straight_throw(input).value();
    check(third.pre_render == input.camera && third.override_view == input.camera, "third person changed");
    input.third_person = false;
    neutral();
    input.holding_grenade = false;
    check(!core.straight_throw(input), "used stale weapon");
    input.holding_grenade = true;
    neutral();
    core.reset_device();
    neutral();
    core.set_straight_throw(false);
    core.set_straight_throw(true);
    neutral();
    input.presentation_seconds = std::numeric_limits<double>::quiet_NaN();
    check(core.straight_throw(input)->command == fc::calculate_straight_throw(input)->command,
          "invalid clock affected release");
    input.presentation_seconds = 5.0;
    neutral();

    // The correction passes through vertical here. Raw yaw reverses while
    // the orientation of the first-person model should stay steady.
    input.command = {-75, 0, 0};
    const auto aim = launch(input.command);
    const auto pole = static_cast<float>(675.0 * aim.x / (aim.z * inherited_speed));
    for (int i = 0; i < 60; ++i) {
        input.presentation_seconds = 10.0 + i / 60.0;
        input.velocity = {pole + (i % 2 == 0 ? -0.05f : 0.05f), 0, 0};
        const auto view = core.straight_throw(input).value();
        check((std::abs(view.command.yaw) > 90) == (i % 2 != 0), "pole fixture missed vertical");
        check(std::abs(view.pre_render.yaw) < 0.001, "vertical throw spun the model");
        check(view.override_view == input.camera, "vertical throw moved the camera");
    }

    // Compare the same 100 ms of a large correction at multiple frame rates,
    // including the frame that crosses from linear into exponential motion.
    input = sample();
    input.strength = 0;
    double reference = 0;
    for (int fps : {30, 60, 120, 240}) {
        core.reset_device();
        double last = 0;
        for (int frame = 0; frame <= fps / 10; ++frame) {
            input.presentation_seconds = static_cast<double>(frame) / fps;
            const auto view = core.straight_throw(input).value();
            check(std::abs(view.pre_render.yaw - last) <= 720.0 / fps + 0.0001,
                  "preview exceeded turn rate");
            last = view.pre_render.yaw;
        }
        if (fps == 30) reference = last;
        check(std::abs(last - reference) < 0.0001, "rate-limited preview varied with frame rate");
    }

    input = sample();
    input.command.yaw = 179;
    input.presentation_seconds = 12.0;
    check(core.straight_throw(input).has_value(), "wrap preview missing");
    input.presentation_seconds = 12.1;
    const double before = core.straight_throw(input)->pre_render.yaw;
    input.command.yaw = -179;
    const double after = core.straight_throw(input)->pre_render.yaw;
    check(std::abs(std::remainder(after - before, 360.0) - 2.0) < 0.0001,
          "crossing the yaw boundary interrupted camera motion");
    core.shutdown();
}

void moving_preview() {
    fc::StraightThrowPreview preview;
    auto input = sample();
    input.movement = {125, -235};
    auto frame = [&](double seconds) {
        const auto raw = fc::calculate_straight_throw(input).value();
        auto result = raw;
        preview.update(input, result, seconds);
        check(result.command == raw.command && result.movement == raw.movement &&
              result.override_view == input.camera, "preview changed release or camera");
        return result.pre_render;
    };

    // Choose the lateral velocity that requires a constant 180 degree/s yaw
    // ramp. The response has a closed form until the driver hits its rate limit.
    input.command.pitch = 9;
    auto ramp = [&](double t) {
        input.velocity = {0, static_cast<float>(675.0 / inherited_speed * std::sin(180.0 * t * rad)), 0};
        const auto pose = frame(t);
        const double expected = -180.0 * (t - 0.04 + (t + 0.04) * std::exp(-t / 0.020));
        check(std::abs(pose.yaw - expected) < 0.0001, "moving preview changed with frame spacing");
    };
    for (int fps : {30, 60, 120, 240}) {
        preview.reset();
        for (int i = 0; i <= fps / 5; ++i) ramp(static_cast<double>(i) / fps);
    }
    preview.reset();
    for (double t : {0.0, .003, .032, .046, .078, .094, .116, .140, .149, .181, .200}) ramp(t);

    // At half of the vertical fade, the two commands straddle the yaw seam.
    // The tiny side-speed noise must not become a 180 degree target swing.
    input.command.pitch = -75;
    const auto axis = launch(input.command);
    const auto halfway = launch({-86, 180, 0});
    const auto seam_speed = static_cast<float>(
        (axis.x * halfway.z / axis.z - halfway.x) * 675.0 / inherited_speed);
    for (float sign : {-1.0f, 1.0f}) {
        preview.reset();
        double previous = 0;
        for (int i = 0; i < 180; ++i) {
            input.velocity = {seam_speed, sign * (i < 60 || i % 2 == 0 ? 0.001f : -0.001f), 0};
            const double yaw = frame(i / 60.0).yaw;
            if (i >= 60) check(std::abs(yaw - previous) < 0.001, "pole fade amplified yaw noise");
            previous = yaw;
        }
    }

    // Drive the solved launch through three complete revolutions at several
    // elevations. Generate player velocity from the forward launch equation.
    auto steer = [&](float pitch, float yaw) {
        const auto desired = launch({pitch, yaw, 0});
        input.velocity = {static_cast<float>((axis.x - desired.x)*675 / inherited_speed),
                          static_cast<float>((axis.y - desired.y)*675 / inherited_speed),
                          static_cast<float>((axis.z - desired.z)*675 / inherited_speed)};
    };
    for (float pitch : {-87.0f, -86.0f, -85.0f, -82.0f}) {
        for (float sign : {-1.0f, 1.0f}) {
            preview.reset();
            double previous = 0;
            for (int i = 0; i <= 840; ++i) {
                steer(pitch, sign * 1.5f * static_cast<float>(std::min(i, 720)));
                const double yaw = frame(i / 120.0).yaw;
                check(std::abs(std::remainder(yaw - previous, 360.0)) < 6.001,
                      "turn discontinuity during pole sweep");
                previous = yaw;
            }
            check(std::abs(previous) < 0.001, "pole sweep retained an extra turn");
        }
    }

    // Stop partway through a turn, then leave the fade in either direction.
    // A delayed half-turn at the endpoint would exceed the expected travel.
    for (float stop : {180.1f, 185.0f, 220.0f, 270.0f, 330.0f}) {
        for (float sign : {-1.0f, 1.0f}) {
            for (float pitch : {-85.0f, -87.0f}) {
                preview.reset();
                double previous = 0, travel = 0;
                for (int i = 0; i < 480; ++i) {
                    const float progress = std::clamp((i - 240) / 120.0f, 0.0f, 1.0f);
                    steer(pitch + (pitch == -85 ? -4 : 4) * progress,
                          sign * std::min(stop, 1.5f * static_cast<float>(i)));
                    const double yaw = frame(i / 120.0).yaw;
                    if (i > 240) {
                        const double step = std::abs(std::remainder(yaw - previous, 360.0));
                        check(step < 2.1, "pitch change spun the model at the end of the fade");
                        travel += step;
                    }
                    previous = yaw;
                }
                const double expected = pitch == -85 ? 0 : sign * (stop - 360.0);
                check(travel < 180 && std::abs(std::remainder(previous - expected, 360.0)) < 0.001,
                      "preview took the long way out of the fade");
            }
        }
    }

    // Large diagonal moves share one turn-rate budget. One delayed frame
    // must not replay all the elapsed motion or put it on the next frame.
    input = sample();
    input.strength = 0;
    input.velocity = {0, 150, 100};
    for (double stall : {0.05, 0.1, 0.2, 0.25}) {
        preview.reset();
        const auto first = frame(0.0);
        const auto second = frame(stall);
        const auto third = frame(stall + 1.0 / 240);
        check(std::hypot(second.pitch - first.pitch, second.yaw - first.yaw) <= 24.0001,
              "hitch caused a jump");
        check(std::hypot(third.pitch - second.pitch, third.yaw - second.yaw) <= 3.0001,
              "hitch left a backlog");
    }

    // Reversals, braking and changing strength with nonuniform presentation ticks.
    preview.reset();
    double now = 0.0;
    auto previous = frame(now);
    for (int i = 0; i < 1200; ++i) {
        const double dt = 1.0 / (30 + (i * 37) % 211);
        now += dt;
        input.velocity = {45, i % 59 < 30 ? -175.0f : 175.0f, i % 2 ? -140.0f : 140.0f};
        input.strength = (i % 3) * 0.5f;
        const auto current = frame(now);
        const double distance = std::hypot(current.pitch - previous.pitch,
                                           std::remainder(current.yaw - previous.yaw, 360.0));
        check(distance <= 720.0 * dt + 0.0001, "combined preview turn rate exceeded");
        check(frame(now) == current, "duplicate frame moved an active filter");
        previous = current;
    }
    input.velocity = {};
    for (int i = 1; i <= 90; ++i) previous = frame(now + i / 120.0);
    check(previous.pitch == input.command.pitch && previous.yaw == input.command.yaw,
          "model did not settle at rest");
}

void lifecycle() {
    constexpr auto key = "misc.straight_throw";
    fc::MockEngine engine;
    fc::MockScripts scripts;
    fc::RecordingRenderer renderer;
    fc::Core core(engine, scripts, renderer);
    fc::ConfigDocument profile;
    profile.fields["setting.text"] = "existing";
    profile.fields["future"] = std::string("a\0b", 3);
    const auto encoded = profile.serialize();
    auto input = sample();
    core.initialize(encoded);
    core.render();
    check(!renderer.switches.at(key) && !core.straight_throw(input), "must default off");
    check(core.save() == encoded, "default changed an existing profile");

    renderer.switch_input = [](const fc::MenuSwitch& control, bool checked) {
        check(control.tab == "Miscellaneous" && control.section == "Main" &&
              control.group == "Movement" && control.label == "Straight Throw", "wrong menu location");
        return !checked;
    };
    core.render();
    renderer.switch_input = {};
    check(core.straight_throw_enabled() && core.straight_throw(input), "toggle did not activate");
    core.reset_device();
    check(renderer.switches.at(key), "device reset lost switch");
    const auto saved = core.save();
    profile.fields[key] = "1";
    check(saved == profile.serialize(), "switch edit changed unrelated fields");
    core.shutdown();
    core.initialize(saved);
    check(core.straight_throw_enabled(), "reload lost switch");
    check(core.straight_throw(input).has_value(), "reload lost throw");

    input.holding_grenade = false;
    check(!core.straight_throw(input), "stale correction after weapon switch");
    input = sample();
    input.alive = false;
    check(!core.straight_throw(input), "corrected a dead player");
    input = sample();
    input.noclip = true;
    check(!core.straight_throw(input), "corrected in noclip");
    input = sample();
    input.velocity.x = std::numeric_limits<float>::quiet_NaN();
    check(!core.straight_throw(input), "accepted invalid velocity");
    input = sample();
    input.command.pitch = std::numeric_limits<float>::infinity();
    check(!core.straight_throw(input), "accepted invalid angle");
    input = sample();
    core.set_straight_throw(false);
    check(!core.straight_throw(input), "stale correction after disabling");
    core.shutdown();
    profile.fields[key] = "invalid";
    bool rejected = false;
    try { core.initialize(profile.serialize()); }
    catch (const std::invalid_argument&) { rejected = true; }
    check(rejected && !core.active() && !scripts.live, "bad switch value reached adapters");

    fc::ConfigDocument full;
    auto& text = full.fields["setting.text"];
    text.assign(fc::ConfigDocument::max_bytes - 64, 'x');
    text.append(fc::ConfigDocument::max_bytes - full.serialize().size(), 'x');
    const auto at_limit = full.serialize();
    core.initialize(at_limit);
    rejected = false;
    try { core.set_straight_throw(true); }
    catch (const std::length_error&) { rejected = true; }
    check(rejected && !core.straight_throw_enabled() && core.save() == at_limit,
          "out-of-budget switch edit changed profile");
    core.shutdown();

    core.initialize();
    renderer.switch_input = [&](const fc::MenuSwitch&, bool) {
        core.shutdown();
        core.initialize();
        return true;
    };
    core.render();
    check(!core.straight_throw_enabled(), "old render changed a new session");
    check(scripts.events.empty(), "native feature dispatched a script event");
    core.shutdown();
}
}

int main() {
    try {
        reference_angles();
        trajectories();
        underhand_strafing();
        correction_strength();
        held_trajectory();
        braking_trajectory();
        alternating_trajectory();
        airborne_trajectory();
        forward_and_backward_strafing();
        held_line_timing();
        presentation();
        moving_preview();
        lifecycle();
        std::cout << "Straight Throw trajectory, movement, preview, menu and profile checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
