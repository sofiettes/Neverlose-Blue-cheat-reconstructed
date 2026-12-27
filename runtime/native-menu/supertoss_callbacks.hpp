#pragma once

#include "fc/straight_throw.hpp"
#include <cstdint>
#include <optional>

namespace nl_supertoss {

struct CallbackContext {
    bool enabled{};
    std::uint64_t session{}, player{}, weapon{};
    bool operator==(const CallbackContext&) const = default;
};

struct CameraPatch {
    fc::ThrowAngles model;
    fc::ThrowAngles camera;
    fc::ThrowAngles offset;
};

struct CameraRestore {
    fc::ThrowAngles view;
    fc::ThrowAngles camera;
};

// The host serializes these callbacks. Before a new original command callback,
// snapshot read, or session/player/weapon transition, it consumes CancelPresentation
// and restores the camera. Its command input is the uncorrected snapshot, and it
// applies the returned command and movement exactly once. Transition-time camera
// provenance is a host obligation. This object cannot infer whether a new camera
// value belongs to the old temporary pose or to a new native context.
class SuperTossCallbacks {
public:
    [[nodiscard]] std::optional<fc::StraightThrowResult>
    Command(const fc::StraightThrowInput&, const CallbackContext&) noexcept;

    // Cancel/restore any unfinished presentation before reading current_camera.
    // A nonempty patch transfers temporary camera ownership to this object.
    // The host applies patch.model, then consumes FinishPresentation or Cancel.
    [[nodiscard]] std::optional<CameraPatch>
    BeginPresentation(const fc::StraightThrowInput&, const CallbackContext&,
                      fc::ThrowAngles current_camera, double seconds) noexcept;

    // Call after the original view callback. Removes only our relative model
    // offset, preserving changes made by native view effects. With a current
    // camera observation, restores that camera with our offset removed. Without
    // one, returns the camera saved before the temporary model pose.
    [[nodiscard]] std::optional<CameraRestore>
    FinishPresentation(fc::ThrowAngles rendered_view,
                       std::optional<fc::ThrowAngles> current_camera = std::nullopt) noexcept;

    // These functions never discard an outstanding camera restoration.
    // In the same context, supplying the current engine camera preserves
    // changes made since the temporary pose was applied, including mouse input
    // after a skipped view. Use the no-argument saved-camera restoration before
    // a context transition if current-camera provenance is unavailable.
    [[nodiscard]] std::optional<fc::ThrowAngles>
    CancelPresentation(std::optional<fc::ThrowAngles> current_camera = std::nullopt) noexcept;
    [[nodiscard]] std::optional<fc::ThrowAngles>
    Reset(std::optional<fc::ThrowAngles> current_camera = std::nullopt) noexcept;
    [[nodiscard]] std::optional<fc::ThrowAngles> PendingCamera() const noexcept;

private:
    struct Pending {
        CameraPatch patch;
        bool adjust_view{true};
    };
    void Synchronize(const CallbackContext&, bool valid, bool third_person) noexcept;
    fc::StraightThrowPreview preview_;
    std::optional<CallbackContext> context_;
    std::optional<Pending> pending_;
};

} // namespace nl_supertoss
