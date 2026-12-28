// Exercise the real callback bodies with inert data and a stand-in predictor.
// No game module is loaded and no native callbacks are installed.
#include "native_host.cpp"
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace nl_supertoss {
namespace {
using Angles = fc::ThrowAngles;
using Velocity = fc::StraightThrowInput::Velocity;
constexpr Angles baseline{7.0f, 45.0f, -1.0f};
constexpr fc::ThrowMovement movement{130, -240};
int local_player, other_player;

struct Fixture {
    bool switched_on{}, available{true}, third_person{}, alive{true}, grenade{true}, noclip{};
    const void* player{&local_player};
    uintptr_t weapon{123};
    float strength{1}, speed{750}, throw_time{10.1f};
    int grenade_id{44};
    bool pin{}, enemy{true}, airborne{};
    Velocity target_velocity{};
    bool camera_available{true};
    Angles engine_view{baseline};
    Velocity velocity{0, 150, 0};
    int reads{}, camera_calls{}, checks{}, sequence{};
    std::string log;

    fc::StraightThrowInput input(Angles angles, fc::ThrowMovement axes) const {
        fc::StraightThrowInput sample{};
        sample.command = sample.camera = angles;
        sample.alive = alive;
        sample.holding_grenade = grenade;
        sample.noclip = noclip;
        sample.third_person = third_person;
        sample.strength = strength;
        sample.throw_velocity = speed;
        sample.velocity = velocity;
        sample.movement = axes;
        return sample;
    }
} fixture;

void check(bool success, const char* message) {
    ++fixture.checks;
    if (!success) throw std::runtime_error(message);
}
bool same(const Angles& left, const Angles& right) {
    return std::memcmp(&left, &right, sizeof(Angles)) == 0;
}
}

bool NativeRuntime::Initialize() noexcept { return true; }
GameRuntime NativeRuntime::EquipmentApi() noexcept { return {}; }
void NativeRuntime::Reset() noexcept {}
std::optional<Snapshot> NativeRuntime::Read(Angles command, fc::ThrowMovement axes,
                                            const char** diagnostic, bool command_only) const {
    ++fixture.reads;
    if (!command_only) ++fixture.camera_calls;
    if (diagnostic) *diagnostic = fixture.available ? nullptr : "mock snapshot unavailable";
    if (!fixture.available) return std::nullopt;
    return Snapshot{fixture.input(command, axes), reinterpret_cast<uintptr_t>(fixture.player),
                    fixture.weapon, fixture.throw_time, fixture.grenade_id, fixture.pin, fixture.airborne};
}
bool NativeRuntime::Enemy(uintptr_t player, int index) const {
    return fixture.enemy && player == reinterpret_cast<uintptr_t>(fixture.player) && index == 2;
}
bool NativeRuntime::Motion(uintptr_t player, int index, PlayerMotion& out) const {
    if (index && !Enemy(player, index)) return false;
    out = {};
    out.identity = index ? reinterpret_cast<uintptr_t>(&other_player) : player;
    out.x = index ? 100.f : 0.f;
    out.y = index ? 100.f : 0.f;
    const auto speed = index ? fixture.target_velocity : fixture.velocity;
    out.vx = speed.x;
    out.vy = speed.y;
    out.vz = speed.z;
    out.velocity_valid = out.time_valid = out.ground_known = out.grounded = true;
    out.simulation_time = float(fixture.sequence) / 64;
    return true;
}
bool NativeRuntime::GetCamera(Angles& value) const {
    ++fixture.camera_calls;
    if (!fixture.camera_available) return false;
    value = fixture.engine_view;
    return true;
}
bool NativeRuntime::SetCamera(const Angles&) const { ++fixture.camera_calls; return false; }
bool NativeRuntime::IsThirdPerson(bool&) const { ++fixture.camera_calls; return false; }

namespace native_host {
namespace {
bool ReadSwitch() { return fixture.switched_on; }
void Collect(const char* line) {
    fixture.log += line;
    fixture.log += '\n';
}

struct Observed {
    int calls{};
    void* self{};
    void* velocity{};
    const void* player{};
    void* state{};
    bool has_angles{};
    Angles received{};
};
Observed observed;

void __fastcall FakePrediction(void* self, void*, void* velocity, const Angles* camera,
                               const void* player, void* state) {
    ++observed.calls;
    observed.self = self;
    observed.velocity = velocity;
    observed.player = player;
    observed.state = state;
    observed.has_angles = camera != nullptr;
    if (camera) observed.received = *camera;
    // An unrelated or script-edited output must pass through unchanged.
    if (velocity) *static_cast<Velocity*>(velocity) = {11, 12, 13};
    if (state) *static_cast<int*>(state) = 77;
}

// Independently project the command onto the map axes. A yaw change rotates
// the control frame, so comparing the local forward/side numbers alone would
// miss a steering error. Check both low analog input and full-speed diagonals.
struct Wish { double x, y; };
Wish PlanarWish(const Command& cmd, double speed_limit) {
    const double yaw = cmd.angles.yaw * (std::numbers::pi / 180.0);
    const double c = std::cos(yaw), s = std::sin(yaw);
    const double x = cmd.forward * c + cmd.side * s;
    const double y = cmd.forward * s - cmd.side * c;
    const double length = std::hypot(x, y);
    const double scale = length > speed_limit ? speed_limit / length : 1.0;
    return {x * scale, y * scale};
}

Angles Submit(Angles aim = baseline, fc::ThrowMovement axes = movement) {
    Command cmd{};
    cmd.number = ++fixture.sequence;
    cmd.angles = aim;
    cmd.forward = axes.forward;
    cmd.side = axes.side;
    cmd.up = 31;
    const auto before = cmd;
    auto input = fixture.input(aim, axes);
    input.correction_percent = correction::Get();
    const auto direct = fixture.switched_on && fixture.available &&
                        std::isfinite(fixture.throw_time) && fixture.throw_time > 0
        ? fc::calculate_straight_throw(input) : std::nullopt;
    const bool suppress = AfterCommand(&cmd);
    check(suppress == (cmd.angles != aim), "incorrect command camera copy decision");
    check(cmd.number == fixture.sequence && cmd.up == 31 && cmd.angles.roll == aim.roll,
          "unrelated command fields changed");
    if (!direct) {
        check(!std::memcmp(&before, &cmd, sizeof(cmd)), "inactive or held command changed");
    } else {
        check(same(cmd.angles, release.solved) && cmd.forward == release.axes.forward &&
              cmd.side == release.axes.side, "actual command differs from scheduled snapshot");
        if (!release.range_adjusted)
            check(same(cmd.angles, direct->command) && cmd.forward == direct->movement.forward &&
                  cmd.side == direct->movement.side, "unadjusted command differs from solver");
        const auto initial = PlanarWish(before, 450);
        const auto actual = PlanarWish(cmd, 450);
        check(std::hypot(actual.x-initial.x, actual.y-initial.y) < .0001,
              "scheduled adjustment changed requested map movement");
    }
    return cmd.angles;
}

void Predict(Angles raw, Angles expected, const void* player = &local_player) {
    const auto saved = raw;
    Velocity velocity{};
    int state{};
    observed = {};
    OnPrediction(&fixture, nullptr, &velocity, &raw, player, &state);
    check(observed.calls == 1, "original prediction was not invoked exactly once");
    check(observed.self == &fixture && observed.player == player &&
          observed.velocity == &velocity && observed.state == &state, "native arguments changed");
    check(observed.has_angles && same(observed.received, expected),
          "native predictor received the wrong throw angles");
    check(same(raw, saved), "native prediction modified caller-owned camera");
    check(velocity.x == 11 && velocity.y == 12 && velocity.z == 13 && state == 77,
          "native trajectory output was replaced");
}

Angles Solve(Angles raw) {
    return fc::calculate_straight_throw(fixture.input(raw, movement)).value().command;
}

void DeferredReports() {
    // Include the first prediction, first runtime activation and first
    // release. Even once-only messages would synchronously open the log.
    const auto start = fixture.log.size();
    Predict(baseline, baseline);
    fixture.throw_time = 0;
    Submit();
    Predict(baseline, Solve(baseline));
    check(fixture.log.size() == start, "first held preview logged synchronously");

    counts.next_report = 0;
    Submit();
    Predict(baseline, Solve(baseline));
    check(fixture.log.size() == start, "overdue report ran while holding");
    fixture.throw_time = 10.1f;
    const auto corrected = Submit();
    Predict(baseline, corrected);
    check(fixture.log.size() == start, "first release or preview logged synchronously");

    fixture.grenade = false;
    Submit();
    fixture.grenade = true;
    for (const char* marker : {"switch observed ON", "weapon and player bindings ready",
                              "held grenade, original movement and angles preserved",
                              "grenade release scheduled", "native trajectory returned",
                              "SuperToss totals"}) {
        check(fixture.log.find(marker, start) != std::string::npos,
              "switching weapons failed to flush a pending message");
    }
}

void ScheduledReplays() {
    fixture.strength = 0;
    fixture.throw_time = 10.1f;
    fixture.velocity = {0, 150, 0};
    Command cmd{};
    cmd.number = ++fixture.sequence;
    cmd.tick = 123;
    cmd.angles = {9, 0, 0};
    cmd.forward = movement.forward;
    cmd.side = movement.side;
    cmd.up = 31;
    const auto raw = cmd;
    const auto start = counts;
    auto expect_fresh = [&] {
        const auto expected = fc::calculate_straight_throw(
            fixture.input(cmd.angles, {cmd.forward, cmd.side})).value();
        const auto scheduled = counts.scheduled;
        check(expected.command != cmd.angles && AfterCommand(&cmd) &&
              counts.scheduled == scheduled + 1 && same(cmd.angles, expected.command) &&
              cmd.forward == expected.movement.forward && cmd.side == expected.movement.side,
              "fresh scheduled command was mistaken for a replay");
    };
    expect_fresh();
    const auto corrected = cmd;
    check(Solve(corrected.angles) != corrected.angles, "duplicate fixture lacks a second correction");
    for (int i = 0; i < 4; ++i) {
        check(AfterCommand(&cmd) && std::memcmp(&cmd, &corrected, sizeof(cmd)) == 0,
              "replaying a corrected command changed aim, movement or camera decision");
        Predict(raw.angles, corrected.angles);
        auto view = corrected.angles;
        view.roll = static_cast<float>(i);
        Predict(view, view);
    }
    check(counts.replays == start.replays + 4 && counts.already_solved == start.already_solved + 4 &&
          counts.reused == start.reused + 4 && counts.applied == start.applied + 4,
          "alternating raw and corrected previews were counted incorrectly");
    check(counts.scheduled == start.scheduled + 1 && counts.corrected == start.corrected + 1 &&
          counts.underhand == start.underhand + 1 && counts.underhand_side == start.underhand_side + 1,
          "duplicate commands inflated release counters");

    // A view that happens to match the old solution on a different throw
    // is a new starting aim. The same applies to a restored raw command.
    fixture.throw_time += 1;
    Predict(corrected.angles, Solve(corrected.angles));
    fixture.throw_time = 10.1f;
    cmd = raw;
    expect_fresh();
    cmd.number = ++fixture.sequence;
    expect_fresh();
    ++fixture.weapon;
    expect_fresh();
    check(counts.replays == start.replays + 4, "new command or weapon counted as a replay");
    fixture.strength = 1;
}

void CorrectionStrength() {
    check(correction::Get() == 100, "default correction strength changed");
    // At horizontal aim the whole correction is yaw. Keep the physical
    // underhand impulse fixed while changing only the UI percentage.
    constexpr Angles aim{9, 0, 0};
    fixture.strength = 0;
    fixture.velocity = {0, 150, 0};
    const double full_yaw = -std::asin(150.0 * 1.25 / 202.5) * 180.0 / std::numbers::pi;
    auto expected = [](Angles angles, int percent) {
        auto input = fixture.input(angles, movement);
        input.correction_percent = percent;
        return fc::calculate_straight_throw(input).value();
    };
    for (int percent : {0, 50, 95, 100}) {
        const int other = percent == 100 ? 50 : 100;
        correction::Set(other);
        fixture.throw_time = 0;
        Command cmd{};
        cmd.number = ++fixture.sequence;
        cmd.angles = aim;
        cmd.forward = movement.forward;
        cmd.side = movement.side;
        cmd.up = 31;
        const auto held = cmd;
        check(!AfterCommand(&cmd), "held slider test suppressed the camera");
        Predict(aim, expected(aim, other).command);
        correction::Set(percent);
        const auto target = expected(aim, percent);
        Predict(aim, target.command); // No intervening command tick.
        check(std::memcmp(&cmd, &held, sizeof(cmd)) == 0, "slider changed held input");

        fixture.throw_time = 10.1f;
        cmd.number = ++fixture.sequence;
        check(AfterCommand(&cmd) == (percent != 0) && same(cmd.angles, target.command) &&
              std::abs(cmd.angles.yaw - full_yaw * percent / 100.0) < 0.0001 &&
              cmd.forward == target.movement.forward && cmd.side == target.movement.side,
              "scheduled correction did not follow the slider");
        correction::Set(other);
        Predict(aim, cmd.angles);
        Predict(baseline, expected(baseline, percent).command); // Force a fresh solve after release.
    }

    fixture.switched_on = false;
    for (int percent : {0, 50, 95, 100}) {
        correction::Set(percent);
        for (float scheduled_time : {0.0f, 10.1f}) {
            fixture.throw_time = scheduled_time;
            check(Submit(aim) == aim, "slider overrode the disabled switch");
            Predict(aim, aim);
        }
    }
    correction::Set(100);
    fixture.strength = 1;
    fixture.throw_time = 10.1f;
    fixture.switched_on = true;
}

void HeldStrafing() {
    // Include button data past the command prefix. No movement, camera-copy
    // flag or button change is allowed while merely carrying or priming.
    struct Input { Command command; unsigned buttons; };
    static_assert(offsetof(Input, buttons) == 0x30);
    constexpr unsigned jump = 1u << 1, left = 1u << 9, right = 1u << 10;
    constexpr unsigned primary = 1u, secondary = 1u << 11;
    const auto start = counts;
    fixture.throw_time = 0;
    for (unsigned attack : {0u, primary, secondary, primary | secondary}) {
        fixture.strength = attack == secondary ? 0.0f : attack == (primary | secondary) ? 0.5f : 1.0f;
        for (int tick = 0; tick < 192; ++tick) {
            const float sign = tick % 2 == 0 ? -1.0f : 1.0f;
            const float vertical = static_cast<float>(24 - tick % 49) * 12.0f;
            fixture.velocity = {195, 175 * sign, vertical};
            Input input{};
            auto& cmd = input.command;
            cmd.number = ++fixture.sequence;
            cmd.tick = tick + 60;
            cmd.angles = {tick % 3 == 0 ? -87.0f : 15.0f, sign * 179.75f, 0.0f};
            cmd.direction = {1, -2, 3};
            cmd.forward = tick % 4 == 0 ? 450.0f : 0.0f;
            cmd.side = 450.0f * sign;
            cmd.up = 31.0f;
            input.buttons = attack | jump | (sign < 0 ? left : right);
            const auto before = input;
            check(!AfterCommand(&cmd), "held grenade suppressed original camera decision");
            check(std::memcmp(&before, &input, sizeof(input)) == 0,
                  "held or primed grenade changed strafe, jump, aim or button data");
            const auto predicted = Solve(before.command.angles);
            Predict(before.command.angles, predicted);
            check(std::memcmp(&before, &input, sizeof(input)) == 0,
                  "trajectory callback altered a held command");
        }
    }
    check(counts.held - start.held == 768 && counts.corrected == start.corrected &&
          counts.scheduled == start.scheduled && counts.applied > start.applied,
          "holding a grenade must allow prediction without command changes");
    // Use the same angle and velocity just before, during and after a release.
    fixture.velocity = {0, 150, 100};
    for (float strength : {0.0f, 0.5f, 1.0f}) {
        fixture.strength = strength;
        fixture.throw_time = 0;
        check(Submit() == baseline, "primed before release changed command");
        const auto predicted = Solve(baseline);
        Predict(baseline, predicted);
        fixture.throw_time = 10.1f;
        check(Submit() == predicted && predicted != baseline, "scheduled throw missed its preview");
        fixture.throw_time = 0;
        check(Submit() == baseline, "release correction persisted into recovery");
        Predict(baseline, predicted);
    }
    for (float bad : {-1.0f, std::numeric_limits<float>::infinity(),
                      std::numeric_limits<float>::quiet_NaN()}) {
        fixture.throw_time = bad;
        check(Submit() == baseline, "invalid scheduled time authorized input changes");
    }
    fixture.throw_time = 10.1f;
    fixture.strength = 1;
    fixture.velocity = {0, 150, 0};
}

void __fastcall SimulateLaunch(void*, void*, void* velocity, const Angles* camera,
                               const void*, void*) {
    ++observed.calls;
    observed.received = *camera;
    *static_cast<Velocity*>(velocity) = fc::launch_velocity(fixture.input(*camera, {}), *camera);
}

bool SameVelocity(Velocity a, Velocity b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

Velocity LocalPrediction(int& state, Angles camera) {
    const auto saved = camera;
    Velocity output{};
    observed = {};
    OnPrediction(&state, nullptr, &output, &camera, fixture.player, &state);
    check(observed.calls == 1 && same(camera, saved), "local prediction changed the camera or ran twice");
    if (fixture.throw_time == 0 && original_prediction == reinterpret_cast<void*>(&SimulateLaunch)) {
        auto display = fixture.input(saved, {});
        display.correction_percent = correction::Get();
        if (const auto motion = held_line.preview_motion(display,PresentationTime(),fixture.airborne))
            display.velocity = *motion;
        const auto expected = fc::launch_velocity(display, observed.received);
        check(SameVelocity(output, expected), "held preview changed the physical launch speed");
    }
    return output;
}

// Reconstruct the impulse and starting point from the returned world velocity.
// Compare first contact on a level plane, independently of the range solver.
double GroundDistance(Velocity launch, Velocity player) {
    const double x = launch.x - 1.25*player.x;
    const double y = launch.y - 1.25*player.y;
    const double z = launch.z - 1.25*player.z;
    const double impulse = std::hypot(x,y,z);
    check(std::abs(impulse - fixture.speed*.9*(.3+.7*fixture.strength)) < .001,
          "preview requires a different grenade power");
    const double scale = 16.0 / impulse;
    const double height = 52.0 + 12.0*fixture.strength + z*scale;
    const double t = (launch.z + std::sqrt(double(launch.z)*launch.z + 640*height))/320;
    return std::hypot(x*scale + launch.x*t, y*scale + launch.y*t);
}

void HeldBraking() {
    constexpr Angles view{9, 0, 0};
    int state{};
    original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    fixture.throw_time = 0;
    fixture.velocity = {24, 0, 0};
    Submit(view);
    const auto moving = GroundDistance(LocalPrediction(state,view), fixture.velocity);
    fixture.velocity = {12, 0, 0};
    Submit(view);
    const auto shown = LocalPrediction(state,view);
    const auto raw = fc::launch_velocity(fixture.input(view, {}), view);
    const auto eased = GroundDistance(shown, fixture.velocity);
    check(eased > GroundDistance(raw, fixture.velocity) && eased < moving,
          "braking failed to ease the range through a physical launch");
    int other{};
    Velocity auxiliary{};
    OnPrediction(&state, nullptr, &auxiliary, &view, fixture.player, &other);
    check(SameVelocity(auxiliary,shown), "braking supplied two different arcs");
    original_prediction = reinterpret_cast<void*>(&FakePrediction);
    const auto edited = LocalPrediction(state,view);
    check(edited.x == 11 && edited.y == 12 && edited.z == 13, "braking replaced a script edit");
    original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    fixture.throw_time = 10.1f;
    const auto cmd = Submit(view);
    check(SameVelocity(shown, fc::launch_velocity(fixture.input(view,{}),cmd)) &&
          SameVelocity(shown, LocalPrediction(state,view)), "braking preview differed from release");

    // An actual stop must restore the exact stationary lineup immediately.
    fixture.throw_time = 0;
    fixture.velocity = {12, 0, 0};
    Submit(view);
    fixture.velocity = {};
    Submit(view);
    check(SameVelocity(LocalPrediction(state,view),fc::launch_velocity(fixture.input(view,{}),view)),
          "stationary launch inherited braking adjustments");
    fixture.throw_time = 10.1f;
    check(Submit(view) == view, "stationary release changed view angles");
    fixture.velocity = {0, 150, 0};
    original_prediction = reinterpret_cast<void*>(&FakePrediction);
}

void AirStrafing() {
    constexpr Angles view{9, 0, 0};
    int state{};
    original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    for (float forward : {-1.f,1.f}) for (float side : {-1.f,1.f}) {
        fixture.throw_time = 0;
        fixture.airborne = true;
        for (int tick = 0; tick < 25; ++tick) {
            // Alternating air acceleration about a diagonal, through the jump apex.
            const float swing = tick % 2 ? 15.f : -15.f;
            const float drift = side > 0 ? 4.f * (tick - 12) : 0.f;
            fixture.velocity = {forward*(170 + drift + swing), side * (170 - drift - swing), 150 - 12.5f * tick};
            struct { Command cmd; unsigned buttons; } input{};
            input.cmd.number = ++fixture.sequence;
            input.cmd.angles = view;
            input.cmd.forward = 450 * forward;
            input.cmd.side = -450 * side;
            input.buttons = 1u | 2u | (forward > 0 ? 8u : 16u) | (side > 0 ? 512u : 1024u);
            const auto before = input;
            check(!AfterCommand(&input.cmd) && !std::memcmp(&before, &input, sizeof(input)),
                  "diagonal held input changed");
            auto center = fixture.input(view, {});
            center.velocity.x = forward*(170 + drift);
            center.velocity.y = side * (170 - drift);
            const auto middle = fc::launch_velocity(center, fc::calculate_straight_throw(center)->command);
            if (tick == 24) {
                // A concurrent Auto Throw check should see the displayed launch
                // and the unfiltered local motion as two separate quantities.
                automatic.command = {
                    {reinterpret_cast<uintptr_t>(fixture.player), fixture.weapon, fixture.grenade_id,
                     view.pitch, view.yaw, fixture.strength, 0, 0, 0, 100},
                    auto_throw::Primary, fixture.sequence, GetTickCount64(), true
                };
            }
            for (int frame = 0; frame < 4; ++frame) {
                const auto shown = LocalPrediction(state,view);
                if (tick >= 2) {
                    const Velocity anchored{forward*(155+drift),side*(185-drift),fixture.velocity.z};
                    check(std::abs(GroundDistance(shown,anchored) -
                                   GroundDistance(middle,center.velocity)) < .02,
                          "held diagonal preview alternated around the center of the throw");
                }
            }
            if (tick == 11) {
                Velocity auxiliary{};
                int other_state{};
                OnPrediction(&state, nullptr, &auxiliary, &view, fixture.player, &other_state);
                check(SameVelocity(auxiliary,LocalPrediction(state,view)),
                      "an auxiliary prediction split off the local line");
            }
        }
        const auto displayed = LocalPrediction(state,view);
        const auto& preview = automatic.preview;
        check(automatic.predictor == &state && preview.flight.launch.x == displayed.x &&
              preview.flight.launch.y == displayed.y && preview.flight.launch.z == displayed.z &&
              preview.aim.vx == fixture.velocity.x && preview.aim.vy == fixture.velocity.y,
              "Auto Throw lost the displayed launch or used filtered player velocity");
        automatic = {};
        original_prediction = reinterpret_cast<void*>(&FakePrediction);
        const auto edited = LocalPrediction(state,view);
        check(edited.x == 11 && edited.y == 12 && edited.z == 13 && state == 77,
              "air centering overrode a script-edited launch");
        original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
        fixture.throw_time = 10.1f;
        const auto exact = Submit(view);
        const auto launch = fc::launch_velocity(fixture.input(view, {}), exact);
        const auto shown = LocalPrediction(state,view);
        check(SameVelocity(shown, launch) && SameVelocity(displayed, launch),
              "airborne preview missed its release");
    }
    fixture.airborne = false;
    fixture.velocity = {0, 150, 0};
    original_prediction = reinterpret_cast<void*>(&FakePrediction);
}

void ReleasePower() {
    const Angles aim{9, 0, 0};
    auto sample = runtime.Read(aim, {}, nullptr, true).value();
    sample.input.velocity = {};
    sample.input.strength = .97f;
    auto_throw::Input command{};
    command.aim.pitch = aim.pitch;
    command.buttons = auto_throw::Primary;
    auto_throw::Prediction hit{};
    hit.target = 2;
    for (float interval : {1.f/64, 1.f/128}) {
        hit.flight.interval = interval;
        auto_throw::MotionFrame motion{};
        const float expected = 675.f * (.3f + .7f*(.97f + 1.3f*interval));
        check(CurrentMotion(sample, command, hit, motion) &&
              std::abs(motion.launch.x - expected) < .001f && sample.input.strength == .97f,
              "release check used displayed power or modified the input");
    }
}

void ReleaseStrafing() {
    const auto start = counts;
    fixture.throw_time = 10.1f;
    for (float strength : {0.0f, 0.5f, 1.0f}) {
        fixture.strength = strength;
        for (float side : {-450.0f, -72.0f, 0.0f, 72.0f, 450.0f}) {
            for (float forward : {-450.0f, 0.0f, 125.0f, 450.0f}) {
                for (float z : {-280.0f, -5.0f, 0.0f, 5.0f, 280.0f}) {
                    for (float yaw : {-179.95f, -90.0f, 0.0f, 103.0f, 179.95f}) {
                        for (float pitch : {-89.0f, -20.0f, 9.0f, 65.0f, 89.0f}) {
                            fixture.velocity = {140, side < 0 ? -190.0f : 190.0f, z};
                            struct { Command cmd; unsigned buttons; } input{};
                            auto& cmd = input.cmd;
                            cmd.number = ++fixture.sequence;
                            cmd.angles = {pitch, yaw, 0};
                            cmd.forward = forward;
                            cmd.side = side;
                            cmd.up = 31.0f;
                            input.buttons = 2u | (side > 0 ? 1024u : side < 0 ? 512u : 0u);
                            const auto before = input;
                            const auto changed = AfterCommand(&cmd);
                            check(changed == (cmd.angles != before.cmd.angles),
                                  "release camera decision disagrees with command");
                            check(cmd.up == before.cmd.up && input.buttons == before.buttons &&
                                  cmd.number == before.cmd.number && cmd.direction == before.cmd.direction,
                                  "release changed a button, jump, aim direction or vertical input");
                            check(std::abs(cmd.forward) <= 450 && std::abs(cmd.side) <= 450,
                                  "release exceeded the legal movement axes");
                            for (double limit : {30.0, 100.0, 250.0, 450.0}) {
                                const auto original = PlanarWish(before.cmd, limit);
                                const auto actual = PlanarWish(cmd, limit);
                                check(std::hypot(actual.x - original.x, actual.y - original.y) < 0.0001,
                                      "release changed requested direction or speed");
                            }
                        }
                    }
                }
            }
        }
    }
    check(counts.scheduled - start.scheduled == 7500 && counts.corrected > start.corrected,
          "release sweep did not exercise command correction");
    fixture.velocity = {0, 150, 0};
    fixture.strength = 1;
}

void UnderhandStrafing() {
    // At 9 degrees the launch is horizontal. Inherited sideways speed
    // equals the full underhand impulse at 162 * 1.25 = 202.5.
    constexpr Angles aim{9, 0, 0};
    constexpr unsigned jump = 1u << 1, left = 1u << 9, right = 1u << 10;
    constexpr unsigned secondary = 1u << 11;
    struct Input { Command command; unsigned buttons; };
    fixture.strength = 0;
    for (float sign : {-1.0f, 1.0f}) {
        for (int step = -32; step <= 32; ++step) {
            fixture.velocity = {0, sign * (162.0f + step / 16.0f), 0};
            fixture.throw_time = 0;
            Input input{};
            auto& cmd = input.command;
            cmd.number = ++fixture.sequence;
            cmd.angles = aim;
            cmd.side = -sign * 450.0f;
            cmd.up = 31;
            input.buttons = jump | secondary | (cmd.side > 0 ? right : left);
            const auto held = input;
            check(!AfterCommand(&cmd), "held underhand throw suppressed the camera");
            Predict(aim, Solve(aim));
            const auto preview = observed.received;
            check(std::memcmp(&input, &held, sizeof(input)) == 0,
                  "held underhand preview altered the command");

            fixture.throw_time = 10.1f;
            cmd.number = ++fixture.sequence;
            input.buttons &= ~secondary;
            const auto before = input;
            check(AfterCommand(&cmd) && !same(cmd.angles, aim) && same(cmd.angles, preview),
                  "underhand release disagreed with the held preview");
            Predict(aim, cmd.angles);
            check(input.buttons == before.buttons && cmd.up == before.command.up &&
                  cmd.number == before.command.number && cmd.direction == before.command.direction,
                  "underhand release altered jump, buttons or unrelated fields");
            check(std::abs(cmd.forward) <= 450 && std::abs(cmd.side) <= 450,
                  "underhand release exceeded movement limits");
            for (double limit : {30.0, 100.0, 250.0, 450.0}) {
                const auto initial = PlanarWish(before.command, limit);
                const auto actual = PlanarWish(cmd, limit);
                check(std::hypot(actual.x - initial.x, actual.y - initial.y) < 0.0001,
                      "underhand release changed strafe direction or speed");
            }
        }
    }
    fixture.velocity = {0, 150, 0};
    fixture.strength = 1;
}

void LocalReleasePaths() {
    constexpr Angles view{9, 0, 0};
    int state{};
    original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    for (float power : {0.f, .5f, 1.f}) for (bool air : {false,true})
    for (float forward : {-170.f,0.f,170.f}) for (float amplitude : {4.f,7.f,15.f})
    for (int phase : {0,1}) {
        fixture.throw_time = 0;
        fixture.strength = power;
        fixture.airborne = air;
        Velocity last{};
        double previous_distance = 0;
        for (int tick=0; tick<8+phase; ++tick) {
            const float swing = tick%2 ? amplitude : -amplitude;
            fixture.velocity = {forward == 0 ? 0.f : std::copysign(170-swing,forward),
                                162+swing,air ? 50.f-12.5f*tick : 0.f};
            check(Submit(view) == view, "primed diagonal strafe changed command angles");
            last = LocalPrediction(state,view);
            auto display = fixture.input(view,{});
            if (forward != 0 && tick >= 2)
                display.velocity = {std::copysign(170+amplitude,forward),162-amplitude,fixture.velocity.z};
            const auto raw = fc::launch_velocity(display,fc::calculate_straight_throw(display)->command);
            check(SameVelocity(last,fc::launch_velocity(display,observed.received)),
                  "held line changed its selected strafe phase");
            const double transverse = double(last.x)*raw.y - double(last.y)*raw.x;
            const double dot = double(last.x)*raw.x + double(last.y)*raw.y;
            // Only a diagonal underhand pair with one side beyond the
            // 162 units/s cancellation limit may spend any extra heading.
            const double tolerance = power == 0 && forward != 0 && tick >= 2
                ? dot*std::tan(.75*3.141592653589793/180.) : 0.;
            check(std::abs(transverse) < .001*std::hypot(raw.x,raw.y)+tolerance && dot >= 0,
                  "range correction exceeded the horizontal heading limit");
            if (forward == 0) {
                if (power == 0 || tick < 2)
                    check(SameVelocity(last,raw), "ordinary lateral throw picked up a range correction");
                const double distance = GroundDistance(last,fixture.velocity);
                if (power == 1 && !air && tick >= 3)
                    check(std::abs(distance-previous_distance)<.02, "alternating lateral range flickered");
                previous_distance = distance;
            }
        }
        const auto angle = observed.received;
        fixture.throw_time = 10.1f;
        const auto cmd = Submit(view);
        const auto actual = fc::launch_velocity(fixture.input(view,{}), cmd);
        if (phase == 1 || forward == 0)
            check(same(angle,cmd) && SameVelocity(last,actual),
                  "same-phase underhand or diagonal preview differed from release");
        check(SameVelocity(LocalPrediction(state,view),actual),
              "scheduled underhand or diagonal preview differed from release");
        // A later render can already have the opposite phase and a new view.
        // This throw has been scheduled and must still use its own snapshot.
        fixture.velocity.x += 30;
        fixture.velocity.y -= 30;
        check(SameVelocity(LocalPrediction(state,{-12,31,2}),actual) &&
              SameVelocity(LocalPrediction(state,cmd),actual),
              "scheduled path followed newer camera or movement data");
        original_prediction = reinterpret_cast<void*>(&FakePrediction);
        const auto edited = LocalPrediction(state,view);
        check(edited.x==11 && edited.y==12 && edited.z==13, "scheduled path replaced a script edit");
        original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    }
    fixture.airborne = false;
    fixture.strength = 1;
    fixture.velocity = {0,150,0};
    original_prediction = reinterpret_cast<void*>(&FakePrediction);
}

void AlternatingReleaseDistance() {
    int state{};
    original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    for (float forward : {-1.f,1.f}) for (float side : {-1.f,1.f})
    for (float pitch : {0.f,9.f}) for (bool air : {false,true}) for (int lag : {0,1}) {
        const Angles view{pitch,0,0};
        const fc::ThrowMovement axes{450*forward,-450*side};
        fixture.airborne = air;
        fixture.throw_time = 0;
        const auto sample = [&](int tick) {
            const float step = tick%2 ? 15.f : -15.f;
            return Velocity{forward*(170+step), side*(170-step), 0};
        };
        // Skip renders so only the command history can observe both phases.
        for (int tick=0; tick<=6; ++tick) {
            fixture.velocity = sample(tick);
            Submit(view,axes);
        }
        fixture.velocity = sample(6-lag);
        const auto held = LocalPrediction(state,view);
        const auto predicted = GroundDistance(held,sample(6));
        for (int frame=0; frame<4; ++frame)
            check(SameVelocity(held,LocalPrediction(state,view)), "extra render changed the range");

        // Schedule the opposite phase and keep the positive timer through
        // subsequent commands. Each command must retain the common distance.
        fixture.throw_time = 10.1f;
        for (int tick=7; tick<=10; ++tick) {
            fixture.velocity = sample(tick);
            const auto angle = Submit(view,axes);
            const auto raw = fc::launch_velocity(fixture.input(view,{}),Solve(view));
            const auto actual = fc::launch_velocity(fixture.input(view,{}),angle);
            check(std::abs(GroundDistance(raw,fixture.velocity)-predicted) > 3,
                  "W/S fixture lacks a meaningful range difference");
            check(std::abs(GroundDistance(actual,fixture.velocity)-predicted) < .02,
                  "alternating W/S release jumped from the held range");
            check(SameVelocity(actual,LocalPrediction(state,view)), "scheduled launch disagreed with command");
            if (tick%2 == 0)
                check(SameVelocity(actual,held), "repeated phase did not reproduce the held vector");
        }
    }
    fixture.airborne = false;
    fixture.velocity = {0,150,0};
    original_prediction = reinterpret_cast<void*>(&FakePrediction);
}

// Reconstruct the start from the angle actually seen by prediction. Inferring
// it from a replaced output velocity would hide a split at the launch point.
struct DoubleLineFlight {
    struct Point { double x, y, z; };
    Point start;
    Velocity velocity;

    double impact() const {
        const double z = velocity.z;
        return (z + std::sqrt(z*z + 640.*start.z))/320.;
    }
    Point at(double seconds) const {
        const double hit = impact();
        const double t = std::min(hit,seconds);
        Point p{start.x+velocity.x*t, start.y+velocity.y*t, start.z+velocity.z*t-160.*t*t};
        // A single flat-floor bounce is enough to expose differences in
        // contact time or speed even for two paths with equal impact range.
        if (seconds > hit) {
            const double dt = seconds-hit;
            p.x += .45*velocity.x*dt;
            p.y += .45*velocity.y*dt;
            p.z = .45*(320.*hit-velocity.z)*dt - 160.*dt*dt;
        }
        return p;
    }
    double range() const {
        const auto p = at(impact());
        return std::hypot(p.x,p.y);
    }
};

DoubleLineFlight IndependentFlight(Angles aim, Velocity body) {
    constexpr double rad = std::numbers::pi / 180.;
    const double pitch = (aim.pitch*(aim.pitch < 0.f ? 8./9. : 10./9.)-10.)*rad;
    const double yaw = aim.yaw*rad;
    const double x = std::cos(pitch)*std::cos(yaw);
    const double y = std::cos(pitch)*std::sin(yaw);
    const double z = -std::sin(pitch);
    const double power = std::clamp(.9*fixture.speed,15.,750.)*(.3+.7*fixture.strength);
    return {{16.*x,16.*y,52.+12.*fixture.strength+16.*z},
            {float(power*x+1.25*body.x),float(power*y+1.25*body.y),float(power*z+1.25*body.z)}};
}

void __fastcall DoubleLinePredictor(void*, void*, void* velocity, const Angles* camera,
                                   const void*, void*) {
    ++observed.calls;
    observed.received = *camera;
    *static_cast<Velocity*>(velocity) = IndependentFlight(*camera,fixture.velocity).velocity;
}

void DoubleLinePaths() {
    const auto saved_predictor = original_prediction;
    const auto saved_velocity = fixture.velocity;
    const auto saved_power = fixture.strength;
    const auto saved_timer = fixture.throw_time;
    const auto saved_air = fixture.airborne;
    const auto camera_calls = fixture.camera_calls;
    original_prediction = reinterpret_cast<void*>(&DoubleLinePredictor);
    constexpr Angles view{0,0,0};
    int state{}, auxiliary{};
    const auto draw = [&](bool local) {
        auto aim = view;
        observed = {};
        Velocity out{};
        OnPrediction(&state,nullptr,&out,&aim,fixture.player,local ? &state : &auxiliary);
        check(observed.calls == 1 && same(aim,view),"trajectory changed camera or ran twice");
        auto path = IndependentFlight(observed.received,fixture.velocity);
        path.velocity = out;
        return path;
    };
    const auto compare = [](const DoubleLineFlight& ref, const DoubleLineFlight& line) {
        const double hit = ref.impact();
        for (double t : {0.,.125,.75*hit,hit,hit+.125}) {
            const auto a = ref.at(t), b = line.at(t);
            check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<.02,"timed grenade paths split");
        }
    };
    for (float power : {0.f,.5f,1.f}) for (bool air : {false,true})
    for (float sign : {-1.f,1.f}) for (int parity : {0,1}) {
        ResetLocked();
        fixture.throw_time = 0;
        fixture.strength = power;
        fixture.airborne = air;
        const fc::ThrowMovement axes{450*sign,-450};
        const auto phase = [&](float step) { return Velocity{sign*(170+step),170-step,0}; };
        // A renderer can see several different movement samples before
        // the next command, even without an alternating command history.
        fixture.velocity = phase(-15);
        Submit(view,axes);
        const auto first = draw(true);
        for (float step : {0.f,15.f,4.f,-15.f}) {
            fixture.velocity = phase(step);
            if (air) fixture.velocity.z = -12.5f;
            compare(first,draw(false));
            compare(first,draw(true));
        }
        fixture.velocity = {};
        compare(IndependentFlight(view,{}),draw(true));
        ResetLocked();
        DoubleLineFlight reference{};
        for (int tick=0;tick<7+parity;++tick) {
            fixture.velocity = phase(tick%2 ? 15.f : -15.f);
            Submit(view,axes);
            if (tick==2) reference = draw(true);
            if (tick>2) compare(reference,draw(true));
        }
        const float step = parity ? 15.f : -15.f;
        const auto held = draw(true);
        // Renders between commands see the other phase or an interpolated
        // velocity. Check both invocation orders at the same camera angle.
        for (float offset : {step,-step,0.f,.5f*step,-step,step}) {
            fixture.velocity = phase(offset);
            compare(held,draw(false));
            compare(held,draw(true));
            compare(held,draw(false));
        }
        fixture.velocity = phase(-step);
        fixture.throw_time = 10.1f;
        compare(held,draw(true));
        const auto command = Submit(view,axes);
        const auto thrown = IndependentFlight(command,fixture.velocity);
        if (power >= .5f)
            check(std::abs(held.range()-thrown.range())<.02,"held range changed on release");
        for (float offset : {-step,0.f,step}) {
            fixture.velocity = phase(offset);
            const auto local = draw(true);
            const auto a = local.velocity, b = thrown.velocity;
            check(std::hypot(a.x-b.x,a.y-b.y,a.z-b.z)<.001,
                  "scheduled trajectory retained held movement");
            compare(thrown,local);
        }
    }
    check(fixture.camera_calls == camera_calls,"trajectory queried the global camera");
    original_prediction = saved_predictor;
    fixture.velocity = saved_velocity;
    fixture.strength = saved_power;
    fixture.throw_time = saved_timer;
    fixture.airborne = saved_air;
    observed = {};
    ResetLocked();
}


void LiveInputs() {
    const auto first = Submit();
    check(first != baseline, "fixture lacks lateral movement");
    Predict(baseline, first);
    for (int i = 0; i < 8; ++i) Predict(baseline, first);
    const Angles mouse{-21, 179, 2.5f};
    Predict(mouse, Solve(mouse));
    Predict({baseline.pitch, baseline.yaw, 6}, {first.pitch, first.yaw, 6});
    fixture.velocity = {0, -150, 0};
    Predict(baseline, Solve(baseline));
    const auto reversed = Submit();
    check(reversed != first, "velocity reversal had no effect in fixture");
    Predict(baseline, reversed);
    fixture.strength = 0.3f;
    Predict(baseline, Solve(baseline));
    fixture.strength = 1;
    fixture.speed = 620;
    Predict(baseline, Solve(baseline));
    fixture.speed = 750;
    fixture.velocity.z = -70;
    Predict(baseline, Solve(baseline));
    fixture.velocity = {};
    Predict(baseline, baseline);
    check(Submit() == baseline, "stationary lineup changed");
    Predict(baseline, baseline);
    fixture.velocity = {0, 150, 0};
    Predict(baseline, Solve(baseline));
    fixture.third_person = true;
    const auto third = Submit(mouse);
    Predict(mouse, third);
    fixture.third_person = false;
}

void LaunchSweep() {
    // Cover a jump, underhand and both horizontal directions at the seams.
    // Report exactly the release angle to the predictor, including frame one.
    const auto previous_size = fixture.log.size();
    for (float strength : {0.0f, 0.5f, 1.0f}) {
        fixture.strength = strength;
        for (auto v : {Velocity{}, Velocity{0, 220, 0}, Velocity{0, -220, 0},
                       Velocity{135, 80, 260}, Velocity{-120, -180, -300}}) {
            fixture.velocity = v;
            for (float pitch : {-89.0f, -40.0f, 0.0f, 55.0f, 89.0f}) {
                for (float yaw : {-179.95f, -45.0f, 0.0f, 112.5f, 179.95f}) {
                    Angles raw{pitch, yaw, 0};
                    const auto command = Submit(raw);
                    Predict(raw, command);
                    Predict(raw, command);
                }
            }
        }
    }
    check(fixture.log.size() == previous_size, "steady trajectory logged every call");
    fixture.velocity = {0, 150, 0};
}

void CheckLayoutFile(const char* path) {
    // Optional offline check. The bytes are ordinary input data, never loaded
    // as a module or called as code.
    std::ifstream stream(path, std::ios::binary);
    std::array<unsigned char, 0xAB7> bytes{};
    stream.seekg(PredictionAddress - 0x412A0000);
    stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size());
    check(stream.good(), "could not read prediction metadata");
    const auto entry = reinterpret_cast<uintptr_t>(bytes.data());
    check(PredictionLayout(entry), "supplied prediction layout rejected");
    for (size_t offset : {0u, 0x407u, 0x74Du, 0xA96u, 0xAB3u}) {
        bytes[offset] ^= 1;
        check(!PredictionLayout(entry), "changed prediction metadata accepted");
        bytes[offset] ^= 1;
    }
    std::vector<unsigned char> core(0x142000);
    stream.seekg(0);
    stream.read(reinterpret_cast<char*>(core.data()), core.size());
    const auto base = reinterpret_cast<uintptr_t>(core.data());
    check(stream.good() && ResultLayout(base), "supplied result layout rejected");
    for (size_t offset : {0x1324c0u, 0x141293u, 0x13445bu, 0x134484u, 0x133da9u, 0x13b859u, 0x13ba4du}) {
        core[offset] ^= 1;
        check(!ResultLayout(base), "changed result layout accepted");
        core[offset] ^= 1;
    }
}

void InvalidAndChangedContexts() {
    const auto corrected = Submit();
    Predict(baseline, baseline, &other_player);
    Predict(baseline, corrected);
    Predict(baseline, baseline, nullptr);
    Submit();
    ++fixture.weapon;
    Predict(baseline, baseline);
    Submit();
    fixture.player = &other_player;
    Predict(baseline, baseline, fixture.player);
    fixture.player = &local_player;
    Submit();
    last_command_time = GetTickCount64() - 500;
    Predict(baseline, baseline);

    for (bool* flag : {&fixture.available, &fixture.alive, &fixture.grenade,
                       &fixture.noclip, &fixture.switched_on}) {
        Submit();
        *flag = !*flag;
        Predict(baseline, baseline);
        check(Submit() == baseline, "ineligible command corrected");
        *flag = !*flag;
        Predict(baseline, baseline);
    }

    Submit();
    const Angles invalid{std::numeric_limits<float>::quiet_NaN(), 10, 0};
    Predict(invalid, invalid);
    Submit();
    Velocity velocity{};
    int state{};
    observed = {};
    OnPrediction(&fixture, nullptr, &velocity, nullptr, fixture.player, &state);
    check(observed.calls == 1 && !observed.has_angles && state == 77, "null angle was not forwarded");
    auto angle = baseline;
    observed = {};
    OnPrediction(&fixture, nullptr, nullptr, &angle, fixture.player, nullptr);
    check(observed.calls == 1 && !observed.velocity && !observed.state && angle == baseline,
          "null output arguments were not forwarded");
}

AutoThrowSettings options{true,30,120};
int completed{};
void __fastcall DisplayResult(void*, void*) { ++completed; }

void AutoThrowFixture() {
    using namespace auto_throw;
    struct Globals { char padding[32]{}; float interval{1.f/64}; } globals;
    auto* clock = &globals;
    const auto before_clock = clock_slot;
    clock_slot = &clock;
    struct PathPoint { int tick; Point position; };
    PathPoint path[]{{0,{0,0,50}}, {96,{100,0,0}}, {96,{100,0,0}}};
    struct TestCommand { Command cmd; unsigned buttons; unsigned sentinel; };
    struct Result {
        int launch{};
        unsigned char reserved[8]{};
        std::uint16_t type{}, pad{};
        std::uintptr_t begin{}, end{};
        unsigned char unused[72]{};
        int ticks{96}, padding{};
        float score{};
        unsigned char fatal{}, alignment[3]{};
        int target{2};
    } predicted;
    predicted.begin = reinterpret_cast<std::uintptr_t>(path);
    predicted.end = predicted.begin + sizeof(path);
    static_assert(offsetof(Result, score) == 0x68 && offsetof(Result, target) == 0x70);
    original_result = reinterpret_cast<void*>(&DisplayResult);
    auto_settings = [] { return options; };
    fixture.alive = fixture.available = fixture.grenade = fixture.enemy = true;
    fixture.noclip = false;
    fixture.player = &local_player;
    fixture.throw_time = 0;
    fixture.velocity = {0, 100, 0};
    constexpr unsigned other = 2u | 4u | 8u | 512u | (1u << 16);
    auto submit = [](unsigned action, bool released, Angles raw = baseline) {
        TestCommand sample{{}, other | action, 0xA1B2C3D4u};
        sample.cmd.number = ++fixture.sequence;
        sample.cmd.angles = raw;
        sample.cmd.forward = movement.forward;
        sample.cmd.side = movement.side;
        sample.cmd.up = 4;
        auto expected = sample;
        if (released) expected.buttons &= ~Attacks;
        check(!AfterCommand(&sample), "held Auto Throw changed camera");
        check(!std::memcmp(&sample, &expected, sizeof(sample)), "Auto Throw affected unrelated input or missed release");
    };
    auto preview = [&](float score) {
        Velocity output{};
        const auto before = completed;
        OnPrediction(&predicted, nullptr, &output, &baseline, fixture.player, &predicted);
        predicted.type = static_cast<std::uint16_t>(fixture.grenade_id);
        predicted.score = score;
        OnResult(&predicted, nullptr);
        check(completed == before + 1 && predicted.launch == 77 && predicted.score == score,
              "native trajectory output or forwarding changed");
    };
    for (bool straight : {false,true}) for (int id : {HE,Molotov,Incendiary})
        for (auto action : {Primary,Secondary,Attacks}) {
            fixture.switched_on = straight;
            fixture.throw_time = straight ? 0.f : -1.f;
            fixture.grenade_id = id;
            fixture.strength = action == Primary ? 1.f : action == Secondary ? 0.f : 0.5f;
            const float accept = id == HE ? 30.f : 14400.f;
            fixture.pin = false;
            submit(action, false);
            preview(accept);
            fixture.pin = true;
            submit(action, false);
            preview(id == HE ? 29.99f : 14401.f);
            submit(action, false);
            fixture.enemy = false;
            preview(accept);
            submit(action, false);
            fixture.enemy = true;
            predicted.end = predicted.begin;
            preview(accept);
            submit(action, false);
            predicted.end = predicted.begin + sizeof(path);
            preview(accept);
            check(automatic.result.completed >= automatic.result.time && automatic.result.completed != 0,
                  "native completion time missing");
            submit(action, true);
            check(automatic.gate.Last() == Decision::Release, "fresh qualifying preview waited for another tick");
            submit(action, true);
            fixture.pin = false;
            submit(action, false);
        }
    fixture.switched_on = false;
    fixture.throw_time = 0.f;
    fixture.pin = true;
    fixture.grenade_id = HE;
    fixture.strength = 1.f;
    submit(Primary, false);
    preview(80.f);
    options.helper_override = true;
    submit(Primary, false);
    options.helper_override = false;
    submit(Primary, false);
    preview(80.f);
    submit(Primary, false);
    fixture.pin = false;
    submit(Primary, false);
    // Both HE and fire must follow the actual screen, even if another
    // command callback changes the held angle. A real turn still invalidates it.
    constexpr Angles changed{-12.f, -124.f, 0.f};
    for (int id : {HE,Molotov,Incendiary}) {
        fixture.grenade_id = id;
        fixture.throw_time = 0;
        fixture.pin = true;
        const auto start = fixture.log.size();
        submit(Primary, false, changed);
        preview(40.f);
        fixture.engine_view = changed;
        submit(Primary, false, baseline);
        check(automatic.gate.Last() == Decision::View, "a real camera turn was ignored");
        fixture.engine_view = baseline;
        preview(40.f);
        // An unrelated display request must not destroy the valid result.
        Velocity output{};
        int foreign{};
        OnPrediction(&foreign, nullptr, &output, &changed, &other_player, &foreign);
        OnResult(&foreign, nullptr);
        submit(Primary, true, changed);
        check(automatic.gate.Last() == Decision::Release, "camera-aligned hit was rejected");
        fixture.pin = false;
        submit(Primary, false);
        check(fixture.log.size() == start, "Auto Throw wrote diagnostics during hold");
        fixture.grenade = false;
        submit(Primary, false);
        const auto line = fixture.log.substr(start);
        check(line.find("Auto Throw summary") != std::string::npos &&
              line.find("view=1 ") != std::string::npos &&
              line.find("release_ticks=1 ") != std::string::npos, "missing deferred Auto Throw decisions");
        check(line.find("speed_source=release lateral_speed=70.7 target_speed=0.0 correction_pct=0") != std::string::npos,
              "release diagnostics did not use camera-relative lateral speed");
        fixture.grenade = true;
    }
    fixture.pin = true;
    fixture.camera_available = false;
    submit(Primary, false);
    preview(40.f);
    submit(Primary, true);
    fixture.camera_available = true;
    fixture.pin = false;
    submit(Primary, false);
    // At 128 ticks/s the final simulation tick represents 0.75 seconds,
    // independent of render frequency and duplicate points at the endpoint.
    globals.interval = 1.f / 128.f;
    fixture.pin = true;
    fixture.grenade_id = HE;
    fixture.switched_on = true;
    fixture.target_velocity = {0, 180, 0};
    submit(Primary, false);
    for (int i = 0; i < 5; ++i) {
        preview(30.f);
        check(automatic.result.flight.seconds == .75f, "wrong predicted duration");
        submit(Primary, false);
    }
    check(automatic.gate.Last() == Decision::Forecast, "escaping target accepted");
    fixture.target_velocity = {};
    fixture.velocity = {0, -130, 0};
    preview(40.f);
    check(automatic.result.aim.vy == -130.f, "refreshed preview reused old player velocity");
    fixture.velocity = {0, 100, 0};
    submit(Primary, false);
    check(automatic.gate.Last() == Decision::Motion, "reversal was not detected");
    predicted.ticks = 95;
    preview(40.f);
    submit(Primary, false);
    check(automatic.gate.Last() == Decision::Waiting, "mismatched timeline accepted");
    predicted.ticks = 96;
    fixture.target_velocity = {0, -20, 0};
    preview(40.f);
    submit(Primary, true);
    check(auto_report.pin_ms >= auto_report.qualified_ms && auto_report.qualified_ms >= 0 &&
          auto_report.target_speed == 20.f && auto_report.correction_pct == 100 &&
          auto_report.invalid_paths == 1, "wrong release speed, correction, time or path capture count");
    // Distinguish time spent aiming from time waiting on an eligible preview.
    AutoReport report{};
    report.held = 4;
    Input timed{};
    timed.pin = true;
    timed.aim.correction = 100;
    timed.aim.vy = 180.f;
    MotionFrame observed_motion{};
    observed_motion.identity = 2;
    observed_motion.velocity_known = true;
    observed_motion.velocity = {60,80,0};
    timed.time = 1000;
    report.Observe(timed, false, ReleaseGate{}, {});
    timed.time = 3500;
    report.Observe(timed, true, ReleaseGate{}, observed_motion);
    timed.time = 3547;
    timed.aim.vy = -30.f;
    observed_motion.velocity = {0,-20,0};
    report.Observe(timed, true, automatic.gate, observed_motion);
    check(report.pin_ms == 2547 && report.qualified_ms == 47 && report.target_speed == 20.f,
          "elapsed time before the first eligible preview counted against release");
    timed.time += 1500;
    timed.aim.correction = 0;
    timed.aim.vy = 400.f;
    observed_motion.velocity = {0,200,0};
    report.Observe(timed, true, automatic.gate, observed_motion);
    check(report.pin_ms == 2547 && report.qualified_ms == 47 && report.qualified_wait_ms == 47 &&
          report.correction_pct == 100 && report.lateral_speed == 30.f && report.target_speed == 20.f &&
          report.peak_lateral_speed == 180.f && report.peak_target_speed == 100.f,
          "replayed command changed the initial release report");
    const auto release_start = fixture.log.size();
    report.Finish();
    const auto summary = fixture.log.substr(release_start);
    check(summary.size() <= 1024 && summary.find("qualified_ms=47 qualified_wait_ms=47 speed_source=release "
          "lateral_speed=30.0 target_speed=20.0 correction_pct=100 peak_lateral_speed=180.0 "
          "peak_target_speed=100.0") != std::string::npos, "release summary missed prior peaks");
    fixture.target_velocity = {};
    fixture.pin = false;
    submit(Primary, false);
    clock_slot = before_clock;
    auto_settings = nullptr;
}

void HeldAutoThrowDiagnostics() {
    using namespace auto_throw;
    const AutoThrowSettings settings{true,30,120};
    ReleaseGate gate;
    AutoReport report{};
    Input input{};
    input.aim = {1,2,HE,0,0,1,0,-200,0,80};
    input.pin = true;
    input.buttons = Primary;
    MotionFrame frame{};
    frame.identity = 3;
    frame.velocity_known = true;
    frame.velocity = {90,120,40};
    const auto start = fixture.log.size();
    auto hold = [&](std::uint64_t time, Decision expected) {
        report.kind = HE;
        ++report.held;
        input.time = time;
        ++input.command;
        auto_throw::Prediction hit{input.aim, time, input.command, 2, 60.f};
        hit.flight.seconds = 1.f;
        hit.flight.interval = 1.f/64;
        if (expected == Decision::Motion) hit.aim.vy += 100.f;
        if (expected == Decision::Launch) hit.flight.launch.x = 5000.f;
        const bool eligible = expected != Decision::Waiting;
        if (!eligible) hit = {};
        check(!gate.Evaluate(settings, input, hit, eligible, &frame) && gate.Last() == expected,
              "unexpected held diagnostic decision");
        report.Observe(input, eligible, gate, frame, hit.value, input.time - 7);
    };
    hold(1000, Decision::Waiting);
    hold(1500, Decision::Motion);
    check(report.lateral_speed == 200.f && report.target_speed == 150.f && report.correction_pct == 80,
          "motion rejection lost the observed horizontal speeds");
    input.aim.vy = 75.f;
    input.aim.correction = 50;
    frame.velocity = {30,40,0};
    hold(1515, Decision::Launch);
    input.aim.vy = 400.f;
    frame.velocity = {200,200,0};
    hold(1580, Decision::Waiting);
    check(fixture.log.size() == start, "unreleased diagnostics wrote during a hold");
    report.Finish();
    const auto summary = fixture.log.substr(start);
    check(summary.find("eligible_ticks=2 longest_streak=2 first_value=60.0 last_value=60.0 preview_age_ms=7") != std::string::npos,
          "unreleased summary missed qualifying command streak or damage");
    check(summary.size() <= 1024 && summary.find("pin_ms=-1 qualified_ms=-1 qualified_wait_ms=80 "
          "speed_source=last_eligible lateral_speed=75.0 target_speed=50.0 correction_pct=50 "
          "peak_lateral_speed=200.0 peak_target_speed=150.0") != std::string::npos,
          "unreleased summary missed the last eligible sample or included an unqualified speed");
    check(report.qualified_wait_ms == -1 && report.peak_lateral_speed == -1 && report.peak_target_speed == -1,
          "speed or timing peaks leaked into a different hold");
    const auto empty_start = fixture.log.size();
    hold(1700, Decision::Waiting);
    report.Finish();
    check(fixture.log.substr(empty_start).find("qualified_wait_ms=-1 speed_source=last_primed lateral_speed=400.0 "
          "target_speed=-1.0 correction_pct=50") != std::string::npos, "no-target hold lost local movement");
    frame.velocity_known = false;
    hold(1800, Decision::Motion);
    check(report.target_speed == -1.f && report.peak_target_speed == -1.f,
          "missing target velocity became a speed");
    frame.velocity_known = true;
    frame.velocity.x = std::numeric_limits<float>::quiet_NaN();
    input.aim.vx = std::numeric_limits<float>::infinity();
    input.time = 1815;
    report.Observe(input, true, gate, frame);
    check(report.lateral_speed == -1.f && report.target_speed == -1.f &&
          report.peak_lateral_speed == 400.f && report.peak_target_speed == -1.f,
          "invalid motion affected the peak or reused an earlier speed");
}

void RunFixture() {
    enabled = &ReadSwitch;
    logger = &Collect;
    original_prediction = reinterpret_cast<void*>(&FakePrediction);
    Command empty{};
    check(!AfterCommand(nullptr) && !AfterCommand(&empty) && fixture.reads == 0,
          "invalid command accessed game data");
    Submit();
    check(fixture.reads == 0, "disabled command sampled game data");
    static int hud_events{};
    hud_tick = [](const GameRuntime&, bool held) noexcept { hud_events += held ? 10 : 1; };
    struct Input { Command command; unsigned buttons; } sample{};
    sample.command.number = 1;
    for (unsigned buttons : {1u, 1u << 16, 0u}) {
        sample.buttons = buttons;
        const auto before = sample;
        check(!AfterCommand(&sample) && !std::memcmp(&before, &sample, sizeof(sample)),
              "scoreboard observer changed a command or the camera");
    }
    hud_tick = nullptr;
    check(hud_events == 12 && !fixture.reads, "scoreboard input required SuperToss or misread the key");
    fixture.switched_on = true;
    DeferredReports();
    ScheduledReplays();
    CorrectionStrength();
    HeldStrafing();
    HeldBraking();
    AirStrafing();
    ReleasePower();
    ReleaseStrafing();
    UnderhandStrafing();
    LocalReleasePaths();
    AlternatingReleaseDistance();
    DoubleLinePaths();
    LiveInputs();
    LaunchSweep();
    InvalidAndChangedContexts();
    check(fixture.camera_calls == 0, "prediction accessed the global camera");
    counts.next_report = 0;
    fixture.grenade = false;
    Submit();
    fixture.grenade = true;
    for (const char* marker : {"held grenade, original movement and angles preserved",
                              "grenade release scheduled", "native grenade prediction entered",
                              "corrected launch angle supplied to native trajectory",
                              "native trajectory returned after angle correction"}) {
        const auto first = fixture.log.find(marker);
        check(first != std::string::npos && first == fixture.log.rfind(marker),
              "missing or repeated trajectory milestone");
    }
    check(counts.reused && counts.recalculated && counts.applied == counts.reused + counts.recalculated &&
          counts.predictions > counts.applied && fixture.log.find("trajectory_updates=") != std::string::npos,
          "trajectory totals do not reflect forwarded calls");
    check(counts.held && counts.scheduled && counts.corrected <= counts.scheduled &&
          fixture.log.find("held_unchanged=") != std::string::npos &&
          fixture.log.find("scheduled=") != std::string::npos,
          "log did not distinguish carrying from releasing");
    const auto totals = fixture.log.rfind("SuperToss totals");
    check(totals != std::string::npos &&
          fixture.log.find("repeats=" + std::to_string(counts.replays), totals) != std::string::npos &&
          fixture.log.find("solved_previews=" + std::to_string(counts.already_solved), totals) != std::string::npos &&
          fixture.log.find("underhand_strafe=" + std::to_string(counts.underhand_side), totals) != std::string::npos,
          "flushed report omitted replay or underhand counts");
}
}
} // namespace native_host
} // namespace nl_supertoss

int main(int argc, char** argv) {
    try {
        nl_supertoss::native_host::RunFixture();
        nl_supertoss::native_host::AutoThrowFixture();
        nl_supertoss::native_host::HeldAutoThrowDiagnostics();
        if (argc > 1) nl_supertoss::native_host::CheckLayoutFile(argv[1]);
        std::cout << "Passed " << nl_supertoss::fixture.checks << " native host checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
