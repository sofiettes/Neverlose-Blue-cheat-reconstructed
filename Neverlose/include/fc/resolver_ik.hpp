#pragma once

#include "fc/resolver_matrices.hpp"
#include <vector>

namespace fc {

// Studio IK links in parent-to-tip order. Only three-link chains are
// consumed at 107EB330. The two lock weights have distinct meanings.
struct ResolverIKLock {
    std::array<std::uint32_t, 3> bones;
    std::array<float, 3> position, middle, bend;
    std::array<float, 4> rotation;
    float position_weight, local_rotation_weight;
    std::uint32_t flags;
};

using ResolverSequenceLocks = std::vector<ResolverIKLock>;

struct ResolverIKRule {
    std::uint32_t chain;
    std::int32_t relative_bone;
    std::array<float, 3> offset;
    std::array<float, 4> rotation;
    float weight;
    bool release;
};

struct ResolverIKContext {
    std::uint32_t mask;
    std::vector<ResolverIKRule> rules{};
};

// Private local space for nested sequence locks, even with no actor IK.
ResolverSequenceLocks capture_resolver_locks(const ResolverMatrixModel& model, ResolverBonePose pose,
                                             const ResolverStudioRef& sequence, std::uint32_t mask);
void restore_resolver_locks(const ResolverMatrixModel& model, ResolverBonePose pose,
                            const ResolverSequenceLocks& locks);

// Per-job state. Initialize once before accumulation using job +2C.
// The ordinary legacy opponent model uses self and release dependencies.
void add_resolver_ik_rules(ResolverIKContext& context, const ResolverMatrixModel& model,
                           ResolverStudioPose parameters, std::int32_t sequence, float cycle,
                           float weight, float time);
void solve_resolver_ik_ordinary(const ResolverIKContext& context, const ResolverMatrixModel& model,
                                ResolverBonePose pose, std::span<const std::byte> job);

// 107E7560 as called directly on the second set of entry matrices.
void adjust_resolver_chain_ordinary(std::span<std::byte> bank, std::array<std::uint32_t, 3> indices,
                                    std::array<float, 3> target);

} // namespace fc
