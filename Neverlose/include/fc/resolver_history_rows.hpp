#pragma once

#include "fc/resolver_preparation.hpp"

namespace fc {

// 4146B100 sweeps the movement hull through world geometry. These are
// independent of the later shot rays clipped against a replayed player.
using ResolverHullVector = std::array<float, 3>;

struct ResolverHullSweep {
    std::uint32_t site, actor;
    ResolverHullVector start, end, mins, maxs;
    std::uint32_t mask{0x201400Bu};
    std::uint32_t collision_group{8};
    ResolverHullVector center{}, delta{}, start_offset{}, extents{};
    bool ray{}, swept{};
};

struct ResolverHullHit {
    ResolverHullVector end;
    float fraction{1};
    ResolverHullVector normal{};
    bool start_solid{}, all_solid{};
    std::int16_t surface{};
};

class ResolverHistoryWorld {
public:
    virtual ~ResolverHistoryWorld() = default;
    virtual ResolverHullHit sweep_virtual14(const ResolverHullSweep& request) = 0;
    virtual float friction_virtual10(std::int16_t surface) = 0;
};

// Stable actor properties and console variables read by 41468BA0,
// 413515B0 and 4146B2E0. The ordinary receiver is a remote player.
struct ResolverHistoryPhysics {
    ResolverHullVector mins{}, maxs{};
    float gravity{}, jump_impulse{}, step_height{};
    float recovery{}, land_cost{}, jump_cost{}, stamina_max{};
    float stop_speed{}, friction{}, ground_accel{}, air_accel{}, air_cap{};
    float max_speed{}, modifier{}, duck_speed{}, duck{}, eye_height{}, stamina{};
    bool unlimited_jump{}, scale_weapon{}, zoomed_multi{};
    float actor_jump_speed{};
    std::optional<float> weapon_speed{};
};

struct ResolverRowEnvironment {
    float interval{};
    std::int32_t tick_rate{}, duration_limit{}; // 4223DC24 and 4223E328
    const ResolverHistoryPhysics* physics{};    // needed for moving seeds
    ResolverHistoryWorld* world{};              // only on actual hull calls
};

// 41468BA0 and 4146B2E0 for a stable remote actor. The same 110h-byte
// movement state is used for trial trajectories and expanded history rows.
void seed_resolver_movement_ordinary(std::span<std::byte> state, std::span<const std::byte> owner,
                                     std::span<const std::byte> record, std::uint32_t start_tick,
                                     const ResolverRowEnvironment& environment);
void step_resolver_movement_ordinary(std::span<std::byte> state, std::span<const std::byte> command,
                                     const ResolverRowEnvironment& environment);

// Raw +F3C/+F40/+F44 tokens name an external vector. Storage begins
// at the +F3C token and can include unused space for future growth.
struct ResolverHistoryRows {
    std::span<std::byte> owner, storage;
    std::span<const std::byte> populated() const;
};

// 41354190. Update the record's +94 and return the value for the actor.
float set_resolver_record_view_ordinary(std::span<std::byte> current);

// Record-producer slices. A boundary occupies one slot in the +E0 yaw
// ring. The ordinary update is for an admitted pair after duration fixes.
void append_resolver_yaw_boundary_ordinary(std::span<std::byte> owner);
void record_resolver_history_pair_ordinary(std::span<std::byte> owner, std::span<std::byte> current,
                                           std::span<const std::byte> previous, float interval,
                                           bool update_mark);

// 41349AA0. Older records start with the immediate predecessor, in ring
// order. Current pitch can be filtered in place. The +E0 ring is read
// as supplied, so submitting an already recorded pair does not append twice.
void seed_resolver_history_ordinary(std::span<std::byte> owner, std::span<std::byte> current,
                                    std::span<const std::span<const std::byte>> older,
                                    const ResolverRowEnvironment& environment,
                                    bool skip_worker = false);

// 41343200 takes an absolute desired count. 4135F0E0 first rounds a
// distance down to complete spans and only then requests more rows.
void expand_resolver_history_ordinary(ResolverHistoryRows rows, std::int32_t desired,
                                      const ResolverRowEnvironment& environment);
void request_resolver_history_ordinary(ResolverHistoryRows rows, std::int32_t distance,
                                       const ResolverRowEnvironment& environment);

// Combines the 413FFE80 request with the existing key publication,
// valid-row search, fallback and bank correction in 413F3AC0.
ResolverPreparationResult
prepare_resolver_entry_with_rows_ordinary(std::span<std::byte> entry, ResolverPreparationInputs inputs,
                                          ResolverHistoryRows rows,
                                          const ResolverRowEnvironment& environment);

} // namespace fc
