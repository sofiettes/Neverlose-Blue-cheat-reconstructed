#pragma once

#include "fc/resolver.hpp"
#include "fc/resolver_motion.hpp"

#include <string_view>

namespace fc {

// Actor property displacements. Defaults use the pinned x86 client.
struct ResolverAnimationOffsets {
    std::uint32_t angles;         // 42500650
    std::uint32_t velocity;       // 424B0010
    std::uint32_t velocity_copy;  // 424FDDC0
    std::uint32_t origin;         // 42500808
    std::uint32_t origin_copy;    // 424F4B24
    std::uint32_t scalar;         // 424F63D8
    std::uint32_t row_byte;       // 42500670
    std::uint32_t flags;          // 424F6398
    std::uint32_t value70;        // 424FDD74
    std::uint32_t effects;        // 42500654
    std::uint32_t update_enabled; // 425007E0
    std::uint32_t model;          // 424F4AE8
};

inline constexpr ResolverAnimationOffsets resolver_client_animation_offsets{
    0x117D0, 0x114, 0x94, 0xA0, 0x138, 0x2FBC, 0x9AE0, 0x104, 0x9ADC, 0xE8, 0x28A0, 0x2950};

struct ResolverPoseDescriptor {
    float start, end, loop; // studio pose descriptor +8, +C, +10
};

// The state, layers and globals are the resolved images for actor +9960,
// actor +2990 and [4223CA04]. Rows contain the entire 28h-stride range
// [owner+1070, owner+1074). An absent previous record or linked actor uses
// an empty span. The actor is an opponent. The studio overload can resolve
// an empty descriptors array from the model's pose table.
struct ResolverAnimationImages {
    std::span<std::byte> owner, current, actor, state, layers, globals;
    std::span<const std::byte> previous, rows, linked_pose;
    std::span<const ResolverPoseDescriptor> descriptors;
    ResolverAnimationOffsets offsets = resolver_client_animation_offsets;
    std::uint32_t stamp;
    std::int32_t target_count34;
    bool saved_angles_blocked;
    bool updating;         // 425008D4
    bool invalidate_bones; // client RVA DAC0D0
};

struct ResolverAnimationStep {
    std::uint32_t mode;
    std::size_t index;
    bool interpolated;
    bool last;
};

// Bind only lower engine behavior. All storage must stay valid and disjoint.
// Exceptions leave the reached prefix visible. The client update computes
// yaw, velocity smoothing and pose values in source.
class ResolverAnimationEffects {
public:
    virtual ~ResolverAnimationEffects() = default;

    virtual bool cache_model(std::int32_t) { return false; }

    virtual void player_info(const ResolverAnimationStep& step) = 0;
    virtual std::uint32_t weapon() = 0;
    virtual float weapon_speed(std::uint32_t weapon) = 0;
    virtual bool legacy_duck() = 0;
    virtual std::array<float, 3> estimate_velocity(const ResolverAnimationStep& step,
                                                   const ResolverAnimationImages& images) = 0;
    virtual float sequence_start(std::uint32_t sequence, std::uint32_t tag, float current) = 0;
    // Remaining model/sequence layers after the velocity stage, before
    // zero-sequence cleanup. This is also where linked pose data can change.
    virtual void advance_layers(const ResolverAnimationStep& step, ResolverAnimationImages& images) = 0;
};

// 41335700 with the C_CSPlayer +380 ordinary client target. Call after
// begin_resolver_record_ordinary, before the airborne correction and packing.
// The core restores animation state and layers after each nonbaseline pass.
// The returned array uses original mode order, before any side swap.
std::array<ResolverPoseSnapshot, 4> run_resolver_animation_passes(const ResolverPasses& passes,
                                                                  ResolverAnimationImages& images,
                                                                  ResolverAnimationEffects& effects);

// Ordinary x86 client bindings for an already loaded actor and its model.
// Entity list cells are indexed by the low half of the 32-bit handle.
struct ResolverAnimationEntity {
    std::uint32_t token, serial;
};

struct ResolverAnimationScene {
    ResolverStudioModel model, linked_model;
    std::span<const ResolverAnimationEntity> entities;
    std::span<const std::byte> active_weapon, weapon_data;
    std::string_view item_name; // resolved economic definition
    // Resolved [actor+3CC], in physical ring order, 16 bytes per entry.
    std::span<const std::byte> history;
    float last_update;                          // client RVA 5334C88
    float extrapolate_time;                     // resolved client RVA DF58C0
    bool direct_velocity;                       // engine +174 or +148
    std::int32_t playback_version = 0x7FFFFFFF; // engine +388 in direct mode
    std::int32_t animset_version{-1};           // -1 reads the loaded model key on change
    // Optional linked weapon world model. When present, its pose block is
    // selected by the two handle lookups and layer one updates its sequence.
    std::span<std::byte> linked_actor{};
};

// 4135459F..413552FB. Copy all thirteen live overlays into current+B0,
// rebind reached player and weapon model fields and record the active
// handle at +3C. Resolved handles use the scene's weapon and linked actor.
void capture_resolver_layers_ordinary(ResolverAnimationImages& images,
                                      const ResolverAnimationScene& scene);

std::array<float, 3> resolver_estimated_velocity(const ResolverAnimationImages& images,
                                                 const ResolverAnimationScene& scene);
std::array<ResolverPoseSnapshot, 4>
run_resolver_studio_animation_passes(const ResolverPasses& passes, ResolverAnimationImages& images,
                                     const ResolverAnimationScene& scene);

struct ResolverAnimationPolicy {
    std::uint32_t local_token;
    std::span<const std::byte> local, player_resource, settings, game_rules;
    std::int32_t game_type, mp_teammates_are_enemies, sv_legacy_desync;
};

bool resolver_skip_extras(const ResolverAnimationImages& images, const ResolverAnimationPolicy& policy);
bool resolver_suppress_alternative(const ResolverAnimationPolicy& policy);
std::uint32_t resolver_sequence_activity(const ResolverStudioModel& model, std::int32_t index);
ResolverCycleInputs resolver_animation_cycle(const ResolverAnimationImages& images,
                                             const ResolverStudioModel& model);

// Admitted record at 4133D050 through pose preparation at 4133F073.
// Includes both job gates. Pass the result to pack_resolver_poses.
ResolverPoseInputs prepare_resolver_pose_inputs(ResolverAnimationImages& images,
                                                const ResolverAnimationScene& scene,
                                                const ResolverAnimationPolicy& policy);

} // namespace fc
