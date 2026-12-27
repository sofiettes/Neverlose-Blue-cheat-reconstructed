class neverlose;
#include "supertoss_callbacks.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using nl_supertoss::CallbackContext;
using nl_supertoss::SuperTossCallbacks;
int checks{};

void check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
void angle(fc::ThrowAngles value, fc::ThrowAngles expected, const char* message) {
    check(std::abs(value.pitch - expected.pitch) < 0.0001
       && std::abs(std::remainder(value.yaw - expected.yaw, 360.0)) < 0.0001
       && std::abs(value.roll - expected.roll) < 0.0001, message);
}
fc::StraightThrowInput sample() {
    fc::StraightThrowInput input{};
    input.alive = input.holding_grenade = true;
    input.strength = 1;
    input.throw_velocity = 750;
    input.velocity = {0, 150, 0};
    input.command = {0, 0, 2};
    input.camera = {7, 45, -1};
    input.movement = {130, -240};
    return input;
}
CallbackContext context() { return {true, 17, 100, 300}; }

struct Host {
    SuperTossCallbacks callbacks;
    fc::ThrowAngles camera{7, 45, -1};
    void cancel() {
        if (auto restore = callbacks.CancelPresentation(camera)) camera = *restore;
    }
    void frame(const fc::StraightThrowInput& input, const CallbackContext& control,
               double seconds, bool native_effects = true) {
        cancel();
        const auto original = camera;
        auto patch = callbacks.BeginPresentation(input, control, camera, seconds);
        if (!patch) {
            angle(camera, original, "inactive presentation changed engine camera");
            return;
        }
        camera = patch->model;
        auto view = camera;
        if (native_effects) {
            view.pitch += 0.75f;
            view.yaw -= 0.5f;
            view.roll += 0.125f;
        }
        const auto restore = callbacks.FinishPresentation(view, camera);
        check(restore.has_value(), "presentation forgot camera ownership");
        auto expected = original;
        if (native_effects) {
            expected.pitch += 0.75f;
            expected.yaw -= 0.5f;
            expected.roll += 0.125f;
        }
        angle(restore->view, expected, "view override discarded a native camera effect");
        camera = restore->camera;
        angle(camera, original, "temporary model angle leaked into engine camera");
        check(!callbacks.PendingCamera() && !callbacks.FinishPresentation(view),
              "presentation restored a second time");
    }
};

void immediate_command() {
    auto input = sample();
    Host host;
    const auto control = context();
    for (int fps : {30, 60, 120, 240}) {
        check(!host.callbacks.Reset(host.camera), "reset returned a camera without an active patch");
        for (int i = 0; i < fps; ++i) {
            input.velocity.y = i < fps / 2 ? 150.0f : -150.0f;
            const auto raw = fc::calculate_straight_throw(input).value();
            const auto command = host.callbacks.Command(input, control);
            check(command && command->command == raw.command && command->movement == raw.movement,
                  "render smoothing delayed command or applied movement twice");
            check(command->override_view == input.camera, "command callback changed camera");
            host.frame(input, control, static_cast<double>(i) / fps);
            const auto repeated = host.callbacks.Command(input, control).value();
            check(repeated.command == command->command && repeated.movement == command->movement,
                  "command callback accumulated its own correction");
        }
    }
}

void current_mouse_and_duplicate_frames() {
    auto input = sample();
    const auto control = context();
    Host host;
    host.frame(input, control, 0);
    const auto original = host.camera;
    const auto first = host.callbacks.BeginPresentation(input, control, host.camera, .04);
    check(first.has_value(), "preview did not start");
    host.camera = first->model;
    const auto initial_restore = host.callbacks.FinishPresentation(host.camera, host.camera).value();
    host.camera = initial_restore.camera;
    const auto repeated = host.callbacks.BeginPresentation(input, control, host.camera, .04);
    check(repeated.has_value(), "duplicate preview disappeared");
    angle(repeated->model, first->model, "same timestamp advanced the preview");
    host.camera = repeated->model;
    host.cancel();
    host.camera.pitch += 5;
    host.camera.yaw += 80;
    const auto moved = host.callbacks.BeginPresentation(input, control, host.camera, .04);
    check(moved.has_value(), "new camera input removed the relative pose");
    angle(moved->offset, first->offset, "mouse input changed the relative filter at the same timestamp");
    angle({moved->model.pitch - first->model.pitch, moved->model.yaw - first->model.yaw, 0},
          {5, 80, 0}, "mouse input was smoothed");
    host.camera = moved->model;
    const auto restore = host.callbacks.FinishPresentation(host.camera, host.camera).value();
    host.camera = restore.camera;
    angle(host.camera, {original.pitch + 5, original.yaw + 80, original.roll}, "mouse turn was lost after preview");
}

void skipped_override() {
    auto input = sample();
    const auto control = context();
    Host host;
    host.frame(input, control, 0);
    const auto original = host.camera;
    const auto patch = host.callbacks.BeginPresentation(input, control, host.camera, .04).value();
    host.camera = patch.model;
    check(!host.callbacks.BeginPresentation(input, control, host.camera, .05),
          "second Begin replaced an outstanding restore obligation");
    angle(*host.callbacks.PendingCamera(), original, "duplicate Begin overwrote the original camera");

    // The original view callback never ran, then the next input changed angles.
    host.camera.pitch += 2;
    host.camera.yaw -= 20;
    host.camera.roll += 0.25f;
    host.cancel();
    angle(host.camera, {original.pitch + 2, original.yaw - 20, original.roll + .25f},
          "recovering a skipped override lost fresh mouse input");
    check(!host.callbacks.PendingCamera(), "cancel left a stale camera owner");
    host.frame(input, control, .06);
    (void)host.callbacks.BeginPresentation(input, control, host.camera, .08).value();
    const auto reset = host.callbacks.Reset();
    check(reset.has_value() && !host.callbacks.PendingCamera(), "reset discarded an outstanding camera");
}

void pending_disable_restore() {
    auto input = sample();
    auto control = context();
    SuperTossCallbacks callbacks;
    (void)callbacks.BeginPresentation(input, control, input.camera, 0);
    const auto patch = callbacks.BeginPresentation(input, control, input.camera, .04).value();
    control.enabled = false;
    check(!callbacks.Command(input, control), "disabled pending callback returned a release correction");
    angle(*callbacks.PendingCamera(), input.camera, "disable lost the outstanding original camera");
    const auto restore = callbacks.CancelPresentation();
    check(restore.has_value(), "disable dropped camera ownership before restoration");
    angle(*restore, input.camera, "disable could not restore without a new camera observation");
    check(!callbacks.PendingCamera(), "disable cancellation retained camera ownership");

    // Follow the host protocol for a new identity. Restore the outstanding old
    // pose before acquiring or processing the new native command/camera input.
    control.enabled = true;
    (void)callbacks.BeginPresentation(input, control, input.camera, .05);
    (void)callbacks.BeginPresentation(input, control, input.camera, .09).value();
    const auto old_camera = callbacks.CancelPresentation().value();
    angle(old_camera, input.camera, "host transition could not restore the old camera");
    ++control.session;
    input.camera = {-5, -120, 0};
    check(callbacks.Command(input, control).has_value(), "new session delayed release");
    check(!callbacks.BeginPresentation(input, control, input.camera, .1), "new session inherited presentation pose");

    (void)patch;
}

void native_camera_changes() {
    auto input = sample();
    const auto control = context();
    SuperTossCallbacks callbacks;
    (void)callbacks.BeginPresentation(input, control, input.camera, 0);
    const auto patch = callbacks.BeginPresentation(input, control, input.camera, .04).value();
    auto engine_camera = patch.model;
    engine_camera.pitch += 1;
    engine_camera.yaw += 12;
    auto view = engine_camera;
    view.pitch += .75f;
    view.yaw -= .5f;
    view.roll += .125f;
    const auto restore = callbacks.FinishPresentation(view, engine_camera).value();
    auto expected = input.camera;
    expected.pitch += 1;
    expected.yaw += 12;
    angle(restore.camera, expected, "view finish discarded fresh engine camera input");
    expected.pitch += .75f;
    expected.yaw -= .5f;
    expected.roll += .125f;
    angle(restore.view, expected, "view finish discarded fresh input or native view effects");
}

void invalid_and_identity_changes() {
    const auto base = sample();
    const auto control = context();
    for (int variation = 0; variation < 10; ++variation) {
        SuperTossCallbacks callbacks;
        (void)callbacks.BeginPresentation(base, control, base.camera, 0);
        const auto patch = callbacks.BeginPresentation(base, control, base.camera, .04);
        check(patch.has_value(), "reset fixture did not create an outstanding model pose");
        auto input = base;
        auto changed = control;
        switch (variation) {
        case 0: changed.enabled = false; break;
        case 1: input.alive = false; break;
        case 2: input.noclip = true; break;
        case 3: input.holding_grenade = false; break;
        case 4: input.strength = std::numeric_limits<float>::quiet_NaN(); break;
        case 5: input.command.yaw = std::numeric_limits<float>::infinity(); break;
        case 6: ++changed.session; break;
        case 7: ++changed.player; break;
        case 8: ++changed.weapon; break;
        case 9: input.third_person = true; break;
        }
        const auto result = callbacks.Command(input, changed);
        check(result.has_value() == (variation >= 6), "eligibility changed command release semantics");
        const fc::ThrowAngles new_camera{-10, -70, 0};
        const fc::ThrowAngles new_view{-9, -72, 1};
        const auto restore = callbacks.FinishPresentation(new_view, new_camera).value();
        angle(restore.view, new_view, "previous context altered the new view");
        angle(restore.camera, new_camera, "previous context restored camera from an old map or weapon");
        check(!callbacks.BeginPresentation(base, control, base.camera, 1), "preview carried pose across a reset");
    }

    SuperTossCallbacks callbacks;
    auto input = base;
    input.third_person = true;
    const auto third = callbacks.Command(input, control);
    check(third && third->pre_render == input.camera, "third person changed release/model semantics");
    check(!callbacks.BeginPresentation(input, control, input.camera, 0), "third person acquired camera ownership");
    input.third_person = false;
    (void)callbacks.BeginPresentation(input, control, input.camera, .01);
    (void)callbacks.BeginPresentation(input, control, input.camera, .05).value();
    (void)callbacks.CancelPresentation();
    check(!callbacks.BeginPresentation(input, control, input.camera, std::numeric_limits<double>::quiet_NaN()),
          "invalid presentation clock retained a pose");
    check(!callbacks.BeginPresentation(input, control, input.camera, .1), "invalid clock leaked timing state");
}

void stationary_and_limits() {
    Host host;
    auto input = sample();
    const auto control = context();
    input.velocity = {};
    input.command = {-45, 179, 2};
    input.camera = {100, 540, -1};
    const auto command = host.callbacks.Command(input, control).value();
    check(command.command == input.command && command.movement == input.movement, "stationary lineup changed");
    for (int i = 0; i < 10; ++i)
        check(!host.callbacks.BeginPresentation(input, control, input.camera, i / 120.0),
              "stationary lineup moved the model or clamped an unrelated camera angle");
    input = sample();
    host.camera = {88.9f, -179, 3};
    for (int i = 0; i <= 30; ++i) host.frame(input, control, 1.0 + i / 120.0);
    angle(host.camera, {88.9f, -179, 3}, "clipped model or wrapped yaw leaked into camera");
}
}

int main() {
    try {
        immediate_command();
        current_mouse_and_duplicate_frames();
        skipped_override();
        pending_disable_restore();
        native_camera_changes();
        invalid_and_identity_changes();
        stationary_and_limits();
        std::cout << "Passed " << checks << " SuperToss callback checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
