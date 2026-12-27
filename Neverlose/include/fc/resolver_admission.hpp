#pragma once

#include "fc/resolver_animation.hpp"
#include "fc/resolver_history_rows.hpp"
#include "fc/resolver_replay.hpp"

namespace fc {

// Stable copies of the tables used by 4133CB50. Core globals use the mapped
// addresses in RESOLVER_ANIMATION.md. Regions also cover the indirect player,
// record and queue tokens. No address is converted to a native pointer.
struct ResolverAdmissionWorld {
    std::span<const ResolverReplayRegion> regions;
    std::span<const ResolverAnimationEntity> entities; // resolved entity list by index
    std::span<const std::byte> engine_state;           // engine [59F19C]
    std::int32_t game_type, mp_teammates_are_enemies, sv_legacy_desync;
    std::uint32_t client_base = 0x10000000u;
};

struct ResolverAdmittedTarget {
    ResolverRecordRef tokens;
    std::uint32_t previous;
    std::uint8_t query_13c;
    ResolverAnimationImages images;
    ResolverAnimationPolicy policy;
};

// 41B6FF10 and the byte of the engine +20 query consumed at 4133F75C.
bool resolver_actor_active(std::span<const std::byte> actor,
                           std::span<const std::byte> player_resource);
std::uint8_t resolver_player_info_flag(std::uint32_t actor_index, const ResolverAdmissionWorld& world);
// The adjacent is-hltv byte reaches 4135373B during record creation.
bool resolver_player_is_hltv(std::uint32_t actor_index, const ResolverAdmissionWorld& world);

// One target of the 1..maxclients pass. A pending owner is consumed even
// if the actor or ring then fails. Returned spans borrow the input regions.
std::optional<ResolverAdmittedTarget> admit_resolver_target(std::uint32_t target,
                                                            const ResolverAdmissionWorld& world);

// Subtract this correction from current.z - previous.z at 41356A57.
float resolver_air_height_shift(const ResolverAnimationImages& images,
                                const ResolverStudioModel& model);

// 413556B1..4135A52D, airborne velocity slice only. Call after duration
// (+40 and +50) has been resolved and before appending interpolation rows.
// Physics supplies gravity, jump impulse and the actor's current collision
// bounds. Only a multi-tick airborne jump from midair needs a world.
// Returns false without writing for grounded current or absent previous.
bool prepare_resolver_air_velocity_ordinary(ResolverAnimationImages& images,
                                            const ResolverStudioModel& model,
                                            const ResolverHistoryPhysics& physics, float max_velocity,
                                            ResolverHistoryWorld* world,
                                            std::span<const std::byte> older = {});

// Same velocity stage for a grounded current record. Pass storage at
// owner +CC and, when available, the record before the predecessor.
// Returns the populated prefix to pass to append_resolver_interpolation_ordinary.
std::span<const std::byte> prepare_resolver_ground_velocity_ordinary(
    ResolverAnimationImages& images, const ResolverHistoryPhysics& physics, float max_velocity,
    ResolverHistoryWorld* world, std::span<std::byte> history, std::span<const std::byte> older = {});

// External effects of the second loop, for existing queued work only.
class ResolverQueuedJobEffects {
public:
    virtual ~ResolverQueuedJobEffects() = default;
    virtual void wait(std::uint32_t queue, std::uint32_t job, std::uint32_t count, bool wait_all,
                      std::uint32_t timeout) = 0;
    virtual void release(std::uint32_t job) = 0;
};

void finish_resolver_jobs(const ResolverAdmissionWorld& world, ResolverQueuedJobEffects& effects);

} // namespace fc
