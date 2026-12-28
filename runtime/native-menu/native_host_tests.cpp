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

Angles Submit(Angles aim = baseline) {
    Command cmd{};
    cmd.number = ++fixture.sequence;
    cmd.angles = aim;
    cmd.forward = movement.forward;
    cmd.side = movement.side;
    cmd.up = 31;
    const auto result = fixture.switched_on && fixture.available &&
                        std::isfinite(fixture.throw_time) && fixture.throw_time > 0
        ? fc::calculate_straight_throw(fixture.input(aim, movement)) : std::nullopt;
    const auto expected = result ? result->command : aim;
    const auto axes = result ? result->movement : movement;
    check(AfterCommand(&cmd) == (expected != aim), "incorrect command camera copy decision");
    check(cmd.number == fixture.sequence && cmd.up == 31, "unrelated command fields changed");
    check(same(cmd.angles, expected), "actual command differs from solver");
    check(cmd.forward == axes.forward && cmd.side == axes.side, "command movement differs from solver");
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
    *static_cast<Velocity*>(velocity) = fc::launch_velocity(fixture.input(*camera, {}), *camera);
}

void AirStrafing() {
    constexpr Angles view{9, 0, 0};
    int state{};
    const auto predict = [&] {
        Velocity output{};
        OnPrediction(&state, nullptr, &output, &view, fixture.player, &state);
        return output;
    };
    original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
    for (float side : {-1.f, 1.f}) {
        fixture.throw_time = 0;
        fixture.airborne = true;
        for (int tick = 0; tick < 25; ++tick) {
            // Alternating air acceleration about a diagonal, through the jump apex.
            const float swing = tick % 2 ? 15.f : -15.f;
            const float drift = side > 0 ? 4.f * (tick - 12) : 0.f;
            fixture.velocity = {170 + drift + swing, side * (170 - drift - swing), 150 - 12.5f * tick};
            struct { Command cmd; unsigned buttons; } input{};
            input.cmd.number = ++fixture.sequence;
            input.cmd.angles = view;
            input.cmd.forward = 450;
            input.cmd.side = -450 * side;
            input.buttons = 1u | 2u | 8u | (side > 0 ? 512u : 1024u);
            const auto before = input;
            check(!AfterCommand(&input.cmd) && !std::memcmp(&before, &input, sizeof(input)),
                  "diagonal held input changed");
            auto center = fixture.input(view, {});
            center.velocity.x = 170 + drift;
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
                const auto shown = predict();
                if (tick >= 2)
                    check(std::hypot(shown.x - middle.x, shown.y - middle.y, shown.z - middle.z) < .1f,
                          "held diagonal preview alternated around the center of the throw");
            }
            if (tick == 11) {
                Velocity auxiliary{};
                int other_state{};
                OnPrediction(&state, nullptr, &auxiliary, &view, fixture.player, &other_state);
                const auto raw = fc::launch_velocity(fixture.input(view, {}), Solve(view));
                check(auxiliary.x == raw.x && auxiliary.y == raw.y && auxiliary.z == raw.z,
                      "an auxiliary prediction used the display filter");
            }
        }
        const auto displayed = predict();
        const auto& preview = automatic.preview;
        check(automatic.predictor == &state && preview.flight.launch.x == displayed.x &&
              preview.flight.launch.y == displayed.y && preview.flight.launch.z == displayed.z &&
              preview.aim.vx == fixture.velocity.x && preview.aim.vy == fixture.velocity.y,
              "Auto Throw lost the displayed launch or used filtered player velocity");
        automatic = {};
        original_prediction = reinterpret_cast<void*>(&FakePrediction);
        const auto edited = predict();
        check(edited.x == 11 && edited.y == 12 && edited.z == 13 && state == 77,
              "air centering overrode a script-edited launch");
        original_prediction = reinterpret_cast<void*>(&SimulateLaunch);
        fixture.throw_time = 10.1f;
        const auto exact = Submit(view);
        const auto launch = fc::launch_velocity(fixture.input(view, {}), exact);
        const auto shown = predict();
        check(shown.x == launch.x && shown.y == launch.y && shown.z == launch.z,
              "airborne preview carried into release");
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
    AirStrafing();
    ReleasePower();
    ReleaseStrafing();
    UnderhandStrafing();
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
