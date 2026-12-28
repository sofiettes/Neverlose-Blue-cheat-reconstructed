#include "auto_throw.hpp"
#include "fc/straight_throw.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <numbers>

namespace {
using nl_supertoss::AutoThrowSettings;
using namespace nl_supertoss::auto_throw;
constexpr float tick = 1.f / 64;
constexpr float invalid = std::numeric_limits<float>::quiet_NaN();
int checks{};

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Auto Throw motion: %s\n", message);
        std::exit(1);
    }
    ++checks;
}

struct Trial {
    AutoThrowSettings settings{true, 30, 120};
    Input input{{1, 2, HE, 9.f, 0.f, 1.f, 0.f, 0.f, 0.f, 100},
                Primary, 101, 1016, true};
    Prediction hit{input.aim, 1000, 100, 3, 30.f};
    MotionFrame frame{};
    ReleaseGate gate;

    explicit Trial(int grenade = HE) {
        input.aim.grenade = hit.aim.grenade = grenade;
        auto& f = hit.flight;
        f.launch = frame.launch = {675.f, 0.f, 0.f};
        f.origin = frame.origin = {64.f, 16.f, 128.f};
        f.endpoint = {1076.5f, 16.f, -232.f};
        f.seconds = 1.5f;
        f.interval = tick;
        f.origin_known = frame.origin_known = true;
        frame.identity = 1234;
        frame.simulation = 20.f;
        frame.velocity_known = frame.time_known = true;
        target_at(grenade == HE ? 32.f : 120.f);
    }

    void target_at(float x) {
        frame.target = hit.flight.endpoint + Point{x, 0.f, 0.f};
        if (hit.aim.grenade != HE) hit.value = x * x;
    }

    void advance() {
        hit.command = input.command++;
        hit.time = input.time;
        input.time += 16;
        frame.simulation += tick;
        frame.target = frame.target + frame.velocity * tick;
        if (hit.aim.grenade != HE) {
            const auto delta = frame.target - hit.flight.endpoint;
            hit.value = delta.x*delta.x + delta.y*delta.y + delta.z*delta.z;
        }
    }

    bool evaluate() { return gate.Evaluate(settings, input, hit, true, &frame); }
};

void brief_openings() {
    // Intermittent qualifying windows matching the recent holds. Speeds
    // are from aggregate logs, the positions and scores are synthetic.
    struct Attempt { int damage; float lateral, target; };
    for (auto sample : {Attempt{35,15.2f,191.2f}, Attempt{15,266.8f,134.7f}, Attempt{15,15.2f,298.4f}}) {
        Trial t;
        t.settings.damage = sample.damage;
        t.hit.aim.vy = t.input.aim.vy = sample.lateral;
        t.frame.velocity.y = sample.target;
        t.hit.value = float(sample.damage) - 1.f;
        check(!t.evaluate() && t.gate.Last() == Decision::Threshold, "below-threshold crossing released");
        t.advance();
        t.hit.target = 0;
        check(!t.evaluate(), "lost target released");
        t.advance();
        t.hit.target = 3;
        t.hit.flight.endpoint.y += 52.f;
        t.hit.flight.collisions = 2;
        t.hit.value = float(sample.damage) + 15.f;
        t.hit.completed = t.input.time - 4;
        check(t.evaluate(), "a fresh moving HE opportunity required another qualifying tick");
        check(std::abs(t.gate.TargetSpeed() - sample.target) < .01f, "release speed missing");
    }
}

void fresh_launch_checks() {
    int releases{}, holds{};
    for (int kind : {HE,Molotov,Incendiary})
        for (auto attack : {Primary,Secondary,Attacks})
            for (float lateral : {-215.f,0.f,215.f})
                for (float relative : {-235.f,-120.f,0.f,120.f,235.f})
                    for (int bounces : {0,2}) {
                        Trial t(kind);
                        t.hit.completed = t.input.time - 5;
                        t.hit.flight.collisions = bounces;
                        t.input.buttons = attack;
                        auto& aim = t.input.aim;
                        aim.strength = attack == Primary ? 1.f : attack == Secondary ? 0.f : .5f;
                        aim.vy = lateral;
                        t.hit.aim = aim;
                        t.frame.velocity.y = lateral + relative;
                        t.frame.target = t.hit.flight.endpoint + Point{0.f,110.f,kind == HE ? -36.f : 0.f};
                        t.hit.value = kind == HE ? 35.f : 110.f*110.f;
                        const float separation = 110.f + (7.f*tick)*relative;
                        const float predicted = 35.f*std::exp((110.f*110.f - separation*separation)*4.5f/(350.f*350.f));
                        const bool should_release = kind == HE ? predicted >= 30.f : separation <= 120.f;
                        check(t.evaluate() == should_release, "one-command movement check disagrees with expected margin");
                        if (should_release) ++releases;
                        else ++holds;
                    }
    const auto blocked = [](auto edit, Decision reason) {
        Trial t;
        t.hit.completed = t.input.time - 5;
        t.hit.value = 80.f;
        edit(t);
        check(!t.evaluate() && t.gate.Last() == reason, "invalid sample used first-command release");
    };
    blocked([](Trial& t){ t.hit.completed = t.input.time+1; }, Decision::Stale);
    blocked([](Trial& t){ t.hit.completed = t.hit.time-1; }, Decision::Stale);
    blocked([](Trial& t){ t.input.time += 29; }, Decision::Confirm);
    blocked([](Trial& t){ --t.hit.command; }, Decision::Confirm);
    blocked([](Trial& t){ t.hit.aim.correction = 50; }, Decision::Stale);
    blocked([](Trial& t){ t.hit.aim.strength = .75f; }, Decision::Power);
    blocked([](Trial& t){ t.input.aim.yaw += 2.f; }, Decision::View);
    blocked([](Trial& t){ t.settings.helper_override = true; }, Decision::Helper);
    blocked([](Trial& t){ t.frame.velocity_known = false; }, Decision::Confirm);
    blocked([](Trial& t){ t.frame.launch.x += 20.f; }, Decision::Confirm);
    blocked([](Trial& t){ t.frame.launch.x += 100.f; }, Decision::Launch);
    blocked([](Trial& t){ t.hit.flight.endpoint.x = invalid; }, Decision::Path);
    blocked([](Trial& t){ t.frame.identity = 0; }, Decision::Tracking);
    blocked([](Trial& t){ t.hit.aim.vy = -60.f; t.input.aim.vy = 60.f; }, Decision::Motion);
    std::printf("Fresh previews: %d within margin released, %d projected shortfalls held\n",releases,holds);
}

void fire_height() {
    for (int kind : {Molotov, Incendiary}) {
        for (float height : {-20.25f, -20.f, 127.75f, 128.f}) {
            for (bool fresh : {false, true}) {
                Trial t(kind);
                t.settings.radius = 175;
                t.frame.target = t.hit.flight.endpoint - Point{0.f, 0.f, height};
                t.hit.value = height * height;
                if (fresh) t.hit.completed = t.input.time - 4;
                else {
                    check(!t.evaluate(), "fire height skipped confirmation");
                    t.advance();
                }
                check(t.evaluate() == (height >= -20.f && height < 128.f),
                      "fire landing height relative to target was misclassified");
            }
        }
    }
    Trial he;
    he.hit.completed = he.input.time - 4;
    he.frame.target.z = he.hit.flight.endpoint.z + 24.f;
    check(he.evaluate(), "HE inherited the fire height limit");
}

void release_delay() {
    // At 128 units/s the first tick past 100 ms moves the target 14 units
    // at 64 Hz and 13 units at 128 Hz. Test either side of the fire radius.
    for (int rate : {64, 128}) {
        for (float extra : {0.f, .125f}) {
            Trial t(Molotov);
            t.hit.flight.interval = 1.f / rate;
            t.hit.completed = t.input.time - 4;
            t.frame.velocity.x = 128.f;
            t.target_at((rate == 64 ? 106.f : 107.f) + extra);
            check(t.evaluate() == (extra == 0.f), "release delay missed the first tick past 100 ms");
        }
    }
}

void confirmation() {
    for (int kind : {HE, Molotov, Incendiary}) {
        Trial t(kind);
        check(!t.evaluate(), "one preview released at the threshold");
        t.advance();
        check(t.evaluate(), "two stable previews rejected at the exact threshold");
        t.hit = {};
        check(t.evaluate(), "replay lost the committed decision");
    }
    Trial direct(Molotov);
    direct.target_at(0.f);
    check(!direct.evaluate(), "direct impact bypassed confirmation");
    direct.advance();
    check(direct.evaluate(), "coincident stationary target and impact rejected");

    Trial duplicate;
    check(!duplicate.evaluate(), "initial duplicate setup");
    check(!duplicate.evaluate(), "replaying a command counted twice");
    duplicate.advance();
    --duplicate.input.command;
    check(!duplicate.evaluate(), "fresh preview on a duplicate command counted twice");

    Trial stale;
    check(!stale.evaluate(), "initial repeated preview setup");
    const auto old = stale.hit;
    stale.advance();
    stale.hit = old;
    check(!stale.evaluate(), "new command reused the previous rendered result");

    for (bool same_slot : {false, true}) {
        Trial t;
        check(!t.evaluate(), "initial identity setup");
        t.advance();
        if (!same_slot) ++t.hit.target;
        ++t.frame.identity;
        check(!t.evaluate(), "another target inherited confirmation");
        t.advance();
        check(t.evaluate(), "new target never gained independent confirmation");
    }
}

void forecast() {
    // Mirror both the approach and the retreat to catch sign or axis bias.
    for (float side : {-1.f, 1.f}) {
        for (float radial : {-50.f, 50.f, 200.f}) {
            Trial t(Molotov);
            t.target_at(side * 116.f);
            t.frame.velocity.x = side * radial;
            check(!t.evaluate(), "moving target bypassed confirmation");
            t.advance();
            check(Qualifies(t.settings, t.hit), "target already outside native threshold");
            check(t.evaluate() == (radial < 0.f),
                  radial < 0.f ? "approaching target rejected" : "departing target released");
        }
    }
    Trial he;
    he.frame.velocity.x = 200.f;
    check(!he.evaluate(), "moving HE initial confirmation");
    he.advance();
    check(!he.evaluate(), "receding target accepted at the HE damage threshold");
}

template<class Mutate>
void reject(Mutate mutate, const char* reason) {
    Trial t;
    check(!t.evaluate(), "invalid sample setup bypassed confirmation");
    t.advance();
    mutate(t);
    check(!t.evaluate(), reason);
}

void invalidation() {
    reject([](Trial& t) { t.input.aim.vy = 120.f; }, "fresh local strafe jump ignored");
    reject([](Trial& t) {
        t.input.aim.vy = 40.f;
        t.frame.launch.y = 50.f;
    }, "launch disagreement inside raw velocity tolerance");
    reject([](Trial& t) { t.frame.launch.z -= 100.f; }, "different vertical launch");
    reject([](Trial& t) { t.frame.origin.x += 128.f; }, "different launch origin");
    reject([](Trial& t) { t.hit.flight.endpoint.x += 64.f; }, "impact jumped across target");
    reject([](Trial& t) { t.hit.flight.endpoint.z = invalid; }, "invalid endpoint");
    reject([](Trial& t) { t.hit.flight.launch.x = invalid; }, "invalid displayed launch");
    reject([](Trial& t) { t.hit.flight.origin.y = invalid; }, "invalid displayed origin");
    reject([](Trial& t) { t.frame.launch.x = invalid; }, "invalid current launch");
    reject([](Trial& t) { t.frame.origin.y = invalid; }, "invalid current origin");
    reject([](Trial& t) { t.frame.target.z = invalid; }, "invalid current target");
    reject([](Trial& t) { t.frame.velocity.x = invalid; }, "invalid measured target velocity");
    reject([](Trial& t) { t.frame.simulation = invalid; }, "invalid known simulation time");
    for (float bad : {0.f, -1.f, invalid, std::numeric_limits<float>::infinity()}) {
        reject([bad](Trial& t) { t.hit.flight.seconds = bad; }, "invalid flight time");
        reject([bad](Trial& t) { t.hit.flight.interval = bad; }, "invalid tick interval");
    }
}

void changing_movement() {
    Trial t;
    check(!t.evaluate(), "first sample");
    const auto initial = t.frame.simulation;
    t.advance();
    t.frame.simulation = initial;
    check(!t.evaluate() && t.gate.Last() == Decision::Tracking, "stale enemy update confirmed a throw");
    t.advance();
    check(t.evaluate(), "fresh stationary update did not recover");
    Trial risky(Incendiary);
    risky.target_at(110.f);
    risky.frame.velocity_known = false;
    for (int i = 0; i < 4; ++i) {
        check(!risky.evaluate(), "position-derived escape was ignored");
        risky.advance();
        risky.frame.target.x += 1.f;
    }
    check(risky.gate.Last() == Decision::Forecast, "missing velocity disabled displacement estimate");
    Trial fast(HE);
    fast.hit.value = 48;
    fast.frame.velocity = {150,0,0};
    for (int i = 0; i < 3; ++i) {
        check(!fast.evaluate(),"fast HE departure accepted");
        fast.advance();
    }
    check(fast.gate.Last() == Decision::Forecast, "HE forecast ignored flight time");
    Trial short_hop(Molotov);
    short_hop.target_at(35);
    short_hop.hit.flight.seconds = .25f;
    short_hop.frame.velocity = {100,0,0};
    check(!short_hop.evaluate(),"early moving fire release");
    short_hop.advance();
    check(!short_hop.evaluate(),"fast movement skipped extra confirmation");
    short_hop.advance();
    check(short_hop.evaluate(),"short fire flight treated as a long HE flight");
    for (int sign : {-1,1}) {
        Trial strafe(Molotov);
        strafe.target_at(112.f);
        strafe.input.aim.vx = strafe.hit.aim.vx = sign * 180.f;
        check(!strafe.evaluate(), "single strafe preview released");
        strafe.advance();
        check(strafe.evaluate() == (sign == 1), "strafe origin shift had the wrong sign");
    }
    Trial bank(HE);
    bank.hit.flight.collisions = 2;
    check(!bank.evaluate(),"bounce fired early");
    bank.advance();
    check(!bank.evaluate(),"bounce skipped stability check");
    bank.advance();
    check(bank.evaluate(),"unchanged bank shot never confirmed");
    Trial turn(HE);
    turn.frame.velocity.x = -65.f;
    check(!turn.evaluate(), "first turn preview");
    turn.advance();
    turn.frame.velocity.x = 65.f;
    check(!turn.evaluate(),"target reversal was ignored");
    Trial toggled;
    check(!toggled.evaluate(),"toggle setup");
    toggled.advance();
    toggled.hit.aim.correction = toggled.input.aim.correction = 0;
    check(!toggled.evaluate(), "confirmation survived a change in SuperToss");
    toggled.advance();
    check(toggled.evaluate(), "stable uncorrected launch was rejected");
}

Point lateral_launch(float speed, float strength, float forward = 0.f) {
    fc::StraightThrowInput s{};
    s.alive = s.holding_grenade = true;
    s.throw_velocity = 750.f;
    s.strength = strength;
    s.correction_percent = 100;
    s.command = s.camera = {9.f, 0.f, 0.f};
    s.velocity.y = speed;
    s.velocity.x = forward;
    const auto solved = fc::calculate_straight_throw(s);
    check(solved.has_value(), "lateral launch setup");
    const auto v = fc::launch_velocity(s, solved->command);
    return {v.x, v.y, v.z};
}

void delayed_strafe_preview() {
    for (int kind : {HE, Molotov, Incendiary})
        for (auto attack : {Primary, Secondary, Attacks})
            for (float sign : {-1.f, 1.f}) {
                Trial t(kind);
                t.input.buttons = attack;
                t.hit.aim.strength = t.input.aim.strength =
                    attack == Primary ? 1.f : attack == Secondary ? 0.f : .5f;
                t.target_at(32.f);
                if (kind == HE) t.hit.value = 60.f;
                t.frame.velocity.x = -20.f;
                auto sample = [&](float preview, float current) {
                    t.hit.aim.vy = preview;
                    t.input.aim.vy = current;
                    t.hit.flight.launch = lateral_launch(preview, t.hit.aim.strength);
                    t.frame.launch = lateral_launch(current, t.input.aim.strength);
                    return t.evaluate();
                };
                check(!sample(-23.f*sign, 0.f), "first strafe sample released");
                t.advance();
                check(sample(0.f, 23.f*sign), "one-tick preview lag exaggerated steady strafe acceleration");
                t.gate.Clear();
                t.advance();
                check(!sample(0.f, -23.f*sign), "reversal setup");
                t.advance();
                check(!sample(0.f, 23.f*sign), "preview hid an abrupt command reversal");
            }
}

void direct_flight_drift() {
    // A diagonal strafe with changing forward speed. A fresh preview trails
    // each command by one tick, moving the direct landing about 30 units.
    for (int kind : {HE, Molotov, Incendiary}) {
        const auto run = [kind](auto edit, float distance = 32.f, float speed = -20.f) {
            Trial t(kind);
            t.settings.damage = 35;
            if (kind == HE) t.hit.value = 60.f;
            t.frame.velocity.x = speed;
            t.input.aim.vy = t.hit.aim.vy = 100.f;
            t.input.aim.vx = 16.f;
            auto& path = t.hit.flight;
            path.launch = lateral_launch(100, 1, 0);
            path.endpoint.x = path.origin.x + path.launch.x*path.seconds;
            t.target_at(distance);
            t.frame.launch = lateral_launch(100, 1, 16);
            check(!t.evaluate(), "first drifting preview released");
            t.advance();
            t.hit.aim.vx = 16.f;
            t.input.aim.vx = 32.f;
            path.launch = t.frame.launch;
            path.endpoint.x = path.origin.x + path.launch.x*path.seconds;
            t.frame.launch = lateral_launch(100, 1, 32);
            edit(t);
            const bool released = t.evaluate();
            if (distance < 0.f || speed < -50.f)
                check(t.gate.Last() == Decision::Forecast, "drift did not reach the damage or radius check");
            return released;
        };
        check(run([](Trial&){}), "predictable high-margin landing drift held indefinitely");
        check(!run([](Trial& t){ t.hit.flight.endpoint.x -= 12; }), "unexplained drift released");
        check(!run([](Trial& t){ t.hit.flight.origin_known = false; }), "unknown origin drift released");
        check(!run([](Trial& t){ t.hit.flight.collisions = 2; }), "drifting bounce released");
        check(!run([](Trial& t){ t.hit.flight.seconds += .03f; }), "changing flight duration released");
        check(!run([](Trial& t){ t.frame.launch.z += 8.f; }), "vertical divergence released");
        check(!run([](Trial& t){ t.frame.launch.x += 10.f; }), "excess launch error released");
        check(!run([](Trial& t){ t.input.time += 35; }), "stale drifting preview released");
        check(!run([](Trial& t) {
            if (t.input.aim.grenade == HE) t.hit.value = 35.f;
        }, -80.f), "no headroom for launch drift");
        check(!run([](Trial&){}, 32.f, -78.f), "drift hid target escaping before impact");
    }
}

// Constant yaw, one command of render lag. The input and the preview use
// independent solutions, so a change in strafe speed also changes range.
void compensated_motion() {
    for (int kind : {HE, Molotov, Incendiary}) for (float sign : {-1.f, 1.f}) {
        const auto run = [=](float start, float middle, float end, unsigned action, auto edit,
                             float radial = -16.f) {
            Trial t(kind);
            t.settings.damage = 35;
            t.input.buttons = action;
            const float power = action == Primary ? 1.f : action == Secondary ? 0.f : .5f;
            t.input.aim.strength = t.hit.aim.strength = power;
            auto& path = t.hit.flight;
            t.frame.velocity.x = radial;
            t.hit.value = 76.f;
            auto sample = [&](float preview, float current, bool first) {
                t.hit.aim.vy = preview * sign;
                t.input.aim.vy = current * sign;
                path.launch = lateral_launch(t.hit.aim.vy, power);
                path.endpoint.x = path.origin.x + path.launch.x*path.seconds;
                t.frame.launch = lateral_launch(t.input.aim.vy, power);
                if (first) t.target_at(-10.f);
                else if (kind != HE) {
                    const float x = t.frame.target.x - path.endpoint.x;
                    t.hit.value = x*x;
                }
                edit(t, first);
                check(Qualifies(t.settings, t.hit), "compensated case lost native threshold");
                return t.evaluate();
            };
            check(!sample(start, middle, true), "one strafe preview released");
            t.advance();
            return sample(middle, end, false);
        };
        const auto unchanged = [](Trial&, bool) {};
        check(run(0, 56, 112, Primary, unchanged), "full correction blocked a consistent lateral acceleration");
        check(run(56, 56, 112, Primary, unchanged), "compensated second command blocked by raw speed");
        check(run(146, 194, 242, Primary, unchanged), "along-ray range change with ample margin blocked");
        check(run(0, 50, 50, Secondary, unchanged), "short compensated underhand never confirmed");
        check(run(0, 50, 50, Attacks, unchanged), "compensated mixed throw never confirmed");
        check(!run(0, 56, 112, Secondary, unchanged), "underhand range collapse released");
        check(!run(-28, -28, 28, Primary, unchanged), "equal launch speeds masked a reversal");
        check(!run(0, 0, 80, Primary, unchanged), "large speed discontinuity accepted");
        check(!run(0, 56, 112, Primary, [](Trial& t, bool) {
            if (t.input.aim.grenade == HE) t.hit.value = 52.f;
        }, -78.f), "escaping enemy accepted under compensation");
        check(!run(0, 56, 112, Primary, [](Trial& t, bool) {
            t.input.aim.correction = t.hit.aim.correction = 0;
        }), "uncorrected movement used SuperToss tolerance");
        for (auto mutate : {+[](Trial& t){ t.input.aim.vx += 12.f; },
                            +[](Trial& t){ t.input.aim.vz += 12.f; },
                            +[](Trial& t){ t.frame.launch.y += 8.f; },
                            +[](Trial& t){ t.hit.aim.vx = invalid; },
                            +[](Trial& t){ t.frame.origin_known = false; },
                            +[](Trial& t){ t.input.time += 25; },
                            +[](Trial& t){ t.hit.flight.endpoint.x += 12.f; }}) {
            check(!run(0, 56, 112, Primary, [=](Trial& t, bool first){ if (!first) mutate(t); }),
                  "unsafe preview accepted as compensated movement");
        }
        check(!run(146, 194, 242, Primary, [](Trial& t, bool) {
            t.hit.flight.collisions = 1;
        }), "extra range applied after collision");
        check(!run(146, 194, 242, Primary, [](Trial& t, bool first) {
            if (t.input.aim.grenade == HE) t.hit.value = 35.f;
            else if (first) t.target_at(62.f);
        }), "extra range spent threshold margin twice");
    }
}

void rotated_strafe_sweep() {
    int allowed{}, withheld{};
    for (float interval : {tick, tick/2})
        for (int kind : {HE, Molotov, Incendiary})
            for (float yaw : {-179.f,-95.f,0.f,37.f,90.f,179.f})
                for (float sign : {-1.f,1.f})
                    for (float initial : {0.f,146.f})
                        for (float speed : {-12.f,76.f}) {
                            Trial t(kind);
                            t.settings.damage = 35;
                            auto& path = t.hit.flight;
                            path.interval = interval;
                            const float angle = yaw * std::numbers::pi_v<float>/180.f;
                            const Point front{std::cos(angle),std::sin(angle),0};
                            const Point side{-front.y,front.x,0};
                            t.frame.velocity = front * speed;
                            const Point center{0,0,kind == HE ? 36.f : 0.f};
                            const auto score = [kind](Point delta) {
                                const float d2 = delta.x*delta.x + delta.y*delta.y;
                                return kind == HE ? 70.f * std::exp(-.5f*d2*9.f/(350.f*350.f)) : d2;
                            };
                            const auto update = [&](Aim& a, float vy) {
                                a.yaw = yaw;
                                a.vx = side.x*vy;
                                a.vy = side.y*vy;
                                fc::StraightThrowInput s{};
                                s.alive = s.holding_grenade = true;
                                s.strength = 1.f;
                                s.throw_velocity = 750.f;
                                s.velocity = {a.vx,a.vy,0};
                                s.command = s.camera = {9.f,yaw,0.f};
                                const auto solved = fc::calculate_straight_throw(s);
                                check(solved.has_value(), "rotated strafe solve");
                                const auto v = fc::launch_velocity(s, solved->command);
                                return Point{v.x,v.y,v.z};
                            };
                            for (int i=0; i<2; ++i) {
                                const float step = initial ? 48.f : 56.f;
                                const float preview = (initial + i*step)*sign;
                                const float current = preview + sign*step;
                                path.launch = update(t.hit.aim, preview);
                                t.frame.launch = update(t.input.aim, current);
                                path.origin = t.frame.origin;
                                t.frame.origin = path.origin + side*(current*interval);
                                path.endpoint = path.origin + path.launch*path.seconds - Point{0,0,360};
                                if (!i) t.frame.target = path.endpoint - center;
                                t.hit.value = score(t.frame.target + center - path.endpoint);
                                check(Qualifies(t.settings, t.hit), "rotated sweep missing initial candidate");
                                const bool released = t.evaluate();
                                if (!i) {
                                    check(!released, "rotated single sample released");
                                    t.hit.command = t.input.command++;
                                    t.hit.time = t.input.time;
                                    t.input.time += interval < .01f ? 8 : 16;
                                    t.frame.simulation += interval;
                                    t.frame.target = t.frame.target + t.frame.velocity*interval;
                                    continue;
                                }
                                // Independent horizontal range at full correction.
                                const float inherited = 1.25f * current;
                                const float net = std::sqrt(675.f*675.f - inherited*inherited);
                                const float delay = interval == tick ? 7.f/64 : 13.f/128;
                                const Point landing = t.frame.origin + front*(net*path.seconds) + side*(current*delay);
                                bool safe = true;
                                for (float horizon : {.18f,path.seconds+delay}) {
                                    const float result = score(t.frame.target + t.frame.velocity*horizon - landing);
                                    safe &= kind == HE ? result >= 35.f : result <= 120.f*120.f;
                                }
                                check(safe == (speed < 0.f), "rotated reference did not separate hit and miss");
                                check(released == safe, "rotated strafe decision disagrees with independent range");
                                if (released) ++allowed;
                                else ++withheld;
                            }
                        }
    std::printf("Rotated strafe sweep: %d within range released, %d escapes withheld\n",allowed,withheld);
}

// Constant-speed scenarios with an independent, one-dimensional landing
// calculation. Every starting position qualifies on the old snapshot alone.
void crossing_sweep() {
    int escaping{}, steady{};
    for (float interval : {1.f/64,1.f/128})
        for (int kind : {HE,Molotov,Incendiary})
            for (float seconds : {.25f,.75f,1.5f})
                for (float x : {-90.f,-45.f,0.f,45.f,90.f})
                    for (float speed : {-185.f,-70.f,0.f,70.f,185.f})
                        for (float strafe : {-160.f,0.f,160.f}) {
                            Trial t(kind);
                            t.hit.flight.interval = interval;
                            t.hit.flight.seconds = seconds;
                            t.input.aim.vx = t.hit.aim.vx = strafe;
                            t.frame.velocity.x = speed;
                            bool released{};
                            for (int step=0; step<4 && !released; ++step) {
                                const float distance = x + step * speed * interval;
                                t.target_at(distance);
                                if (kind == HE) {
                                    t.frame.target.z -= 36.f;
                                    t.hit.value = 99.f * std::exp(-.5f*std::pow(distance*3.f/350.f,2.f));
                                }
                                check(Qualifies(t.settings,t.hit), "sweep expected a native candidate");
                                released = t.evaluate();
                                const float delay = interval == tick ? 7.f/64 : 13.f/128;
                                const float future = distance + speed * (seconds + delay) - strafe * delay;
                                const float damage = 99.f * std::exp(-.5f*std::pow(future*3.f/350.f,2.f));
                                const bool escaped = kind == HE ? damage < 30.f : std::abs(future)>120.f;
                                if (escaped) {
                                    ++escaping;
                                    check(!released,"predicted miss accepted in constant-speed sweep");
                                }
                                t.hit.command = t.input.command++;
                                t.hit.time = t.input.time;
                                t.input.time += interval < .01f ? 8 : 16;
                                t.frame.simulation += interval;
                            }
                            if (speed == 0.f) {
                                ++steady;
                                check(released,"steady safe throw never released");
                            }
                        }
    check(escaping > 0 && steady > 0, "empty sweep");
    std::printf("Synthetic sweep: %d escaping commands withheld, %d steady throws released\n",escaping,steady);
}

void launch_model() {
    fc::StraightThrowInput input{};
    input.alive = input.holding_grenade = true;
    input.throw_velocity = 750.f;
    // Command pitch 9 degrees gives a horizontal launch. In a pure strafe
    // the required turn has an independent, closed-form solution.
    input.command = input.camera = {9.f, 0.f, 0.f};
    for (float strength : {0.f, 0.5f, 1.f})
        for (float lateral : {-100.f, 100.f})
            for (int correction : {0, 50, 100}) {
                input.strength = strength;
                input.velocity = {0.f, lateral, 0.f};
                input.correction_percent = correction;
                const auto solve = fc::calculate_straight_throw(input);
                check(solve.has_value(), "valid lateral throw rejected");
                const auto u = fc::launch_velocity(input, solve->command);
                const double speed = 675.0 * (0.3 + strength * 0.7);
                const double inherited = lateral * 1.25;
                const double turn = -std::asin(inherited / speed) * correction / 100.0;
                check(std::abs(u.x - speed * std::cos(turn)) < 0.001 &&
                      std::abs(u.y - (speed * std::sin(turn) + inherited)) < 0.001 &&
                      std::abs(u.z) < 0.001, "incorrect net velocity of a solved lateral throw");
            }

    input.velocity = {12.f, 0.f, -40.f};
    input.strength = 1.f;
    const auto displayed = fc::launch_velocity(input, {0.f, 450.f, 0.f});
    const double pitch = -10.0 * std::numbers::pi / 180.0;
    check(std::abs(displayed.x - 15.f) < 0.001 &&
          std::abs(displayed.y - 675.0 * std::cos(pitch)) < 0.001 &&
          std::abs(displayed.z + 675.0 * std::sin(pitch) + 50.0) < 0.001,
          "displayed angles were ignored or corrected twice");
    const auto all_invalid = [](auto u) {
        return std::isnan(u.x) && std::isnan(u.y) && std::isnan(u.z);
    };
    check(all_invalid(fc::launch_velocity(input, {0.f, invalid, 0.f})), "invalid applied yaw");
    input.velocity.z = invalid;
    check(all_invalid(fc::launch_velocity(input, input.command)), "invalid inherited velocity");
}
}

int main() {
    brief_openings();
    fresh_launch_checks();
    fire_height();
    release_delay();
    confirmation();
    forecast();
    invalidation();
    changing_movement();
    delayed_strafe_preview();
    direct_flight_drift();
    compensated_motion();
    rotated_strafe_sweep();
    crossing_sweep();
    launch_model();
    std::printf("Passed %d motion and launch checks\n", checks);
}
