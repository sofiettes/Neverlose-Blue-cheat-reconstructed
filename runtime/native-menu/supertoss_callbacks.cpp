#include "supertoss_callbacks.hpp"
#include <algorithm>
#include <cmath>

namespace nl_supertoss {
namespace {
bool finite(fc::ThrowAngles angles) noexcept {
    return std::isfinite(angles.pitch) && std::isfinite(angles.yaw)
        && std::isfinite(angles.roll);
}
}

void SuperTossCallbacks::Synchronize(const CallbackContext& context, bool valid,
                                   bool third_person) noexcept {
    if (!valid || third_person || !context_ || *context_ != context) {
        preview_.reset();
        if (pending_) pending_->adjust_view = false;
    }
    if (valid) context_ = context;
    else context_.reset();
}

std::optional<fc::StraightThrowResult>
SuperTossCallbacks::Command(const fc::StraightThrowInput& input,
                           const CallbackContext& context) noexcept {
    auto result = context.enabled ? fc::calculate_straight_throw(input) : std::nullopt;
    Synchronize(context, result.has_value(), input.third_person);
    return result;
}

std::optional<CameraPatch>
SuperTossCallbacks::BeginPresentation(const fc::StraightThrowInput& input,
                                     const CallbackContext& context,
                                     fc::ThrowAngles current_camera,
                                     double seconds) noexcept {
    auto snapshot = input;
    snapshot.camera = current_camera;
    auto result = context.enabled ? fc::calculate_straight_throw(snapshot) : std::nullopt;
    Synchronize(context, result.has_value(), input.third_person);
    // Keep ownership of any prior temporary camera until it has actually been
    // returned to the host. A repeated Begin cannot overwrite that obligation.
    if (pending_ || !result || input.third_person || !finite(current_camera)) return std::nullopt;

    preview_.update(snapshot, *result, seconds);
    const double pitch = result->pre_render.pitch - static_cast<double>(input.command.pitch);
    const double yaw = std::remainder(result->pre_render.yaw - static_cast<double>(input.command.yaw), 360.0);
    if (pitch == 0 && yaw == 0) return std::nullopt;
    const fc::ThrowAngles model{
        pitch == 0 ? current_camera.pitch
                   : static_cast<float>(std::clamp(current_camera.pitch + pitch, -89.0, 89.0)),
        static_cast<float>(std::remainder(current_camera.yaw + yaw, 360.0)),
        current_camera.roll};
    const fc::ThrowAngles applied{
        model.pitch - current_camera.pitch,
        static_cast<float>(std::remainder(static_cast<double>(model.yaw) - current_camera.yaw, 360.0)), 0};
    if (applied.pitch == 0 && applied.yaw == 0) return std::nullopt;
    CameraPatch patch{model, current_camera, applied};
    pending_ = Pending{patch, true};
    return patch;
}

std::optional<CameraRestore>
SuperTossCallbacks::FinishPresentation(fc::ThrowAngles rendered_view,
                                     std::optional<fc::ThrowAngles> current_camera) noexcept {
    if (!pending_) return std::nullopt;
    const auto pending = *pending_;
    const auto camera = *CancelPresentation(current_camera);
    if (pending.adjust_view && finite(rendered_view)) {
        rendered_view.pitch -= pending.patch.offset.pitch;
        rendered_view.yaw -= pending.patch.offset.yaw;
    }
    return CameraRestore{rendered_view, camera};
}

std::optional<fc::ThrowAngles>
SuperTossCallbacks::CancelPresentation(std::optional<fc::ThrowAngles> current_camera) noexcept {
    if (!pending_) return std::nullopt;
    auto camera = pending_->patch.camera;
    if (current_camera && finite(*current_camera)) {
        camera = *current_camera;
        if (pending_->adjust_view) {
            camera.pitch -= pending_->patch.offset.pitch;
            camera.yaw -= pending_->patch.offset.yaw;
        }
    }
    pending_.reset();
    return camera;
}

std::optional<fc::ThrowAngles>
SuperTossCallbacks::Reset(std::optional<fc::ThrowAngles> current_camera) noexcept {
    preview_.reset();
    context_.reset();
    return CancelPresentation(current_camera);
}

std::optional<fc::ThrowAngles> SuperTossCallbacks::PendingCamera() const noexcept {
    return pending_ ? std::optional{pending_->patch.camera} : std::nullopt;
}

} // namespace nl_supertoss
