#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace fc {

// 41335700 uses 2, 1, optionally 3, then 0. A seed is a write before
// the client animation update. Its resulting yaw can differ from the seed.
struct ResolverYawHistory {
    float mode1; // owner +1014
    float mode2; // owner +1010
    float mode3; // owner +1018
};

std::optional<float> resolver_yaw_seed(std::uint32_t mode, float record_yaw,
                                       const ResolverYawHistory* previous);

struct ResolverPoseStep {
    bool last;
    bool use_saved_angles;     // second stack flag at 41336314
    bool saved_angles_blocked; // byte 4223F42C
    bool record_flag4;
    float velocity_x, velocity_y;
    std::int32_t target_count34;
    float saved_pitch, saved_yaw; // owner +8C/+90
};

struct ResolverPoseWrites {
    std::optional<float> animation_yaw; // animation +80
    std::optional<float> pitch, yaw;    // actor angles +0/+4
};

// 41339870 for the vector walk at 41336314, with EDX = 1.
ResolverPoseWrites resolver_pose_step(std::uint32_t mode, float record_yaw,
                                      const ResolverPoseStep& step);

struct ResolverStepContext {
    bool last;                 // next row == owner +1074
    bool saved_angles_blocked; // stable 4223F42C
    float interval;            // [4223CA04] +20
    std::uint32_t stamp;       // [4223F428] +16C
    std::int32_t target_count34;
};

// 41335FC6..41336153 and 41336314. Applies the row's flag and layer
// writes, computes the two stack flags and returns the optional overrides
// to the record's angles. Inputs are stable, disjoint images.
ResolverPoseWrites apply_resolver_pose_step(std::uint32_t mode, std::span<const std::byte> row,
                                            std::span<const std::byte> record,
                                            std::span<const std::byte> owner,
                                            std::uint32_t& actor_flags, std::span<std::byte> layers,
                                            const ResolverStepContext& context);

// Values captured by 4132CCE0 after each animation update, indexed by
// original mode. The two 24-word pose blocks are at +34C and +3AC.
struct ResolverPoseSnapshot {
    float yaw;
    std::array<std::uint32_t, 48> pose;
    std::array<std::uint32_t, 5> state80;
};

struct ResolverPoseInputs {
    float record_yaw;          // +2C
    bool third_pass;           // stable owner +40. Record +3 starts clear.
    bool skip_extras;          // 41B70A30 return
    bool flag6;                // record +6
    bool suppress_alternative; // 41B71C70 return when queried
    std::array<ResolverPoseSnapshot, 4> snapshots;
};

struct ResolverPoseAvailability {
    bool sides;       // owner +F5C
    bool alternative; // owner +F5D
    bool third;       // owner +F5E
};

struct ResolverPosePlan {
    std::array<float, 4> yaw; // record +98/+A4/+A8/+AC, last only if third_pass
    bool swapped;
    bool collapsed;    // record +1
    bool third_marker; // record +3
    ResolverPoseAvailability available;
};

// Post-update ordering, angular comparisons and job gates. Snapshots use
// the data after any separate pose-parameter correction at 4133F03A.
ResolverPosePlan plan_resolver_poses(const ResolverPoseInputs& inputs);

// Writes the relevant fields of disjoint owner and record images, preserving
// disabled jobs and unknown bytes. Tokens are 32-bit addresses for job fields.
// run_resolver_matrix_jobs consumes the packed jobs after this function.
ResolverPosePlan pack_resolver_poses(const ResolverPoseInputs& inputs, std::span<std::byte> owner,
                                     std::uint32_t owner_token, std::span<std::byte> record,
                                     std::uint32_t record_token);

// 413F73DF..413F751D. Entries and completed owner banks must be disjoint.
// Count is stable across copies. Entry +B0 already holds the initial flags.
void publish_resolver_pose_banks(std::span<const std::byte> owner, std::span<std::byte> entry,
                                 std::uint32_t count, bool enabled, bool collapsed,
                                 ResolverPoseAvailability available);

} // namespace fc
