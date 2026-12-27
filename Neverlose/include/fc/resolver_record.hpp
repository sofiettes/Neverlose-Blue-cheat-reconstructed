#pragma once

#include "fc/resolver_studio.hpp"
#include "fc/resolver_history_rows.hpp"
#include "fc/resolver_replay.hpp"

namespace fc {

// 414CE300 creates the two objects before the first animation pass.
// These tokens stand for successful caller-owned allocations and are
// consumed only if the corresponding object does not already exist.
struct ResolverRecordStorage {
    ResolverRecordRef tokens;
    const ResolverStudioStorage& player;
    const ResolverStudioStorage* secondary{};
    std::span<std::byte> actor_bank{};
    std::uint32_t bone_counter{};
    std::uint32_t new_ik{}, new_merge_cache{};
    std::uint8_t query_13c{}; // actor info obtained before simulation
    bool triangular{true};
    // When preparing historical replay, run the worker's history seed
    // before its matrix jobs. Older records start with the predecessor.
    const ResolverRowEnvironment* history{};
    std::span<const std::span<const std::byte>> older{};
};

struct ResolverRecordOutput {
    ResolverPosePlan poses;
    std::optional<std::uint32_t> sample;
    std::uint32_t completed_banks;
};

// One admitted record with resolved engine data. The loaded storage
// supplies the studio views to both simulation and job execution.
// The worker and score run serially here. No callback supplies a pose,
// sample error, animation clip, IK solution or matrix result.
ResolverRecordOutput run_resolver_record_ordinary(ResolverAnimationImages& images,
                                                  ResolverAnimationScene scene,
                                                  const ResolverAnimationPolicy& policy,
                                                  const ResolverRecordStorage& storage);

// Target-specific 14h deque header and pointer table at the start of
// [424B004C] + target * 10940h. Each region starts at a slot token.
// The two allocation tokens are consumed only on growth and on a null
// slot respectively. Storage, including discarded slots, stays caller-owned.
struct ResolverEntryRing {
    std::span<std::byte> header, table;
    std::span<const ResolverReplayRegion> slots;
    std::uint32_t table_allocation{}, allocation{};
};

// 413F6DE0..413F7633. Images name the stable actor and newest record.
// Supply the +30 time window when virtual +34 or 42241C4C enables
// history, otherwise nullopt. Returns the new slot token on publication.
// A rejected record can still have shortened the retained history.
std::optional<std::uint32_t> publish_resolver_record_ordinary(const ResolverAnimationImages& images,
                                                              const ResolverAnimationPolicy& policy,
                                                              ResolverEntryRing ring,
                                                              const ResolverEntryClock& clock,
                                                              std::optional<float> history_window);

} // namespace fc
