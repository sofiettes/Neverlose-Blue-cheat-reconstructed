#pragma once

#include "fc/resolver_motion.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace fc {
struct ResolverIKContext;
struct ResolverAnimationEntity;

struct ResolverMatrixModel {
    ResolverStudioModel model;
    std::span<const std::uint32_t> flags;  // CStudioHdr +30
    std::span<const std::int32_t> parents; // CStudioHdr +44
    // Each included group's master-to-local bone indices, including group 0.
    std::span<const std::span<const std::int32_t>> local_bones{};
    bool triangular{true}; // anim_3wayblend at 10076260, 107E4735
    // Group +18 maps every local alias back to the same master. The
    // reverse table at +04 retains only the last alias for weights.
    std::span<const std::span<const std::int32_t>> master_bones{};
    std::int32_t master_bone(std::uint32_t group, std::int32_t local) const;
};

struct ResolverBonePose {
    std::span<std::array<float, 3>> positions;
    std::span<std::array<float, 4>> rotations; // x, y, z, w
};

struct ResolverMatrixJobs {
    std::array<std::uint32_t, 5> slots{};
    std::uint32_t count{};
};

// The jobs live in owner, indexed by selector slot. Prepare each job before
// consuming it. model_token denotes the refreshed actor field at 414C6123.
ResolverMatrixJobs resolver_matrix_jobs(std::span<const std::byte> owner);
void prepare_resolver_matrix_job(std::span<std::byte> job, std::uint32_t owner_actor,
                                 std::uint32_t model_token);

struct ResolverMatrixCache {
    float time;
    std::uint32_t readable, writable, counter;
};

void finish_resolver_matrix_job(std::span<const std::byte> job, ResolverMatrixCache& cache,
                                std::uint32_t model_bone_counter);

// 414C6660 / 414C71AC and 414C87BC / 414C93BC.
void initialize_resolver_bones(const ResolverMatrixModel& model, std::uint32_t mask,
                               ResolverBonePose pose);
void apply_resolver_controllers_ordinary(const ResolverMatrixModel& model, std::uint32_t mask,
                                         std::span<const float> inputs, ResolverBonePose pose);

// 107E4F70, loaded studio clips. Time is the job's +F8.
void accumulate_resolver_sequence_ordinary(const ResolverMatrixModel& model, std::uint32_t mask,
                                           ResolverStudioPose parameters, std::int32_t sequence,
                                           float cycle, float weight, float time, ResolverBonePose pose,
                                           ResolverIKContext* ik = nullptr);

struct ResolverMatrixAnimation {
    std::int32_t sequence;
    float cycle;
    std::span<const std::byte> layers; // job +F4, thirteen rows of 0x38
    std::span<const std::uint16_t> autoplay;
    std::span<const float> controllers;
    ResolverIKContext* ik{};
};

// Primary-only route (414CC370 returned zero) up through the controllers.
// Apply the IK stage here when the actor has an IK context.
void animate_resolver_bones_ordinary(std::span<const std::byte> job, const ResolverMatrixModel& model,
                                     const ResolverMatrixAnimation& animation, ResolverBonePose pose);

// 414CC370 resolves the two actor handles, followed model and merge cache.
// The cache is stable over the job. Empty pairs also suppress pose remapping.
struct ResolverMatrixMerge {
    ResolverMatrixModel secondary;
    std::span<const std::array<std::uint16_t, 2>> pairs; // cache +80 {secondary, primary}
    std::span<const std::int32_t> pose_indices;          // cache +20, -1 if absent
    std::span<const std::uint16_t> ik_bones;             // cache +A0
};

// Each image is the stable entity reached by the preceding handle lookup.
bool resolver_matrix_merge_available(std::span<const std::byte> actor,
                                     std::span<const ResolverAnimationEntity> entities,
                                     std::span<const std::byte> active_weapon,
                                     std::span<const std::byte> world_model);

struct ResolverMergeCache {
    std::vector<std::uint32_t> primary_flags, secondary_flags;
    std::vector<std::array<std::uint16_t, 2>> pairs;
    std::array<std::int32_t, 24> pose_indices;
    std::array<std::uint16_t, 256> ik_bones;

    // Both results borrow this cache and the supplied model's studio data.
    ResolverMatrixModel primary(ResolverMatrixModel model) const;
    ResolverMatrixMerge view(ResolverMatrixModel secondary) const;
};

ResolverMergeCache build_resolver_merge_cache(const ResolverMatrixModel& primary,
                                              const ResolverMatrixModel& secondary);

// 414CC370 succeeded. Writes remapped parameters in the job at +94.
void animate_resolver_merged_bones_ordinary(std::span<std::byte> job, const ResolverMatrixModel& model,
                                            const ResolverMatrixAnimation& animation,
                                            const ResolverMatrixMerge& merge, ResolverBonePose pose);

// 414C93D2..414C97C0. job starts at +00. bank is the existing destination
// addressed by job +00. Masked-out rows retain their original bytes.
void build_resolver_matrices_ordinary(std::span<const std::byte> job, const ResolverMatrixModel& model,
                                      ResolverBonePose pose, std::span<std::byte> bank);

} // namespace fc
