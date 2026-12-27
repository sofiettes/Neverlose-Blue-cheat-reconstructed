#pragma once

#include "fc/resolver_animation.hpp"

#include <optional>

namespace fc {

// 4134D4A0 on successful caller-owned allocations. The owner is 8D70h
// bytes and the ring proxy is eight bytes. Tokens are 32-bit image values.
// The actor is assigned after construction. Matrix storage remains intact.
void initialize_resolver_owner_ordinary(std::span<std::byte> owner, std::uint32_t owner_token,
                                        std::uint32_t index, std::span<std::byte> proxy,
                                        std::uint32_t proxy_token);

// 415BC420 for an admitted remote player. Supply either the already
// received actor time or the globals for the loaded client's 101E3B50.
void receive_resolver_clock_ordinary(std::span<std::byte> owner, std::uint32_t raw,
                                     float received_time);
float receive_resolver_clock_ordinary(ResolverAnimationImages& images, std::uint32_t raw);

struct ResolverTimingInputs {
    std::span<const std::byte> older{}; // predecessor of images.previous, if present
    std::int32_t duration_limit{};      // 4223E328
    float gravity{};
    bool update_mark{}; // 41356117 for the first record
    // First record after the +3E reset only. The resolved actor tick comes
    // from [424B03D4]. A regular first record retains its received time.
    std::optional<std::int32_t> resumed_tick{};
    // If bound, mirror simulation time corrections to actor+[425008C0].
    std::optional<std::uint32_t> simulation_time_offset{};
};

// Optional initial writes for a fresh admitted update. When restoring a
// captured owner already at 413556B1, call prepare directly. force_distance
// is the positive owner +38 case at 4135BAC7.
void begin_resolver_timing_ordinary(ResolverAnimationImages& images, float received_time,
                                    std::int32_t server_tick, bool force_distance = false);

// 41356089..4135612C and 41356C73..41357AD7. Resolves +40/+50 in place
// and publishes owner +08/+3A and current +02/+0E timing flags.
// Run before velocity reconstruction, interpolation and history seeding.
// The interval comes from globals+20. The record's +44 contains the stable
// server tick. Owner +1C/+24/+28/+44 and the loaded layers must be current.
void prepare_resolver_timing_ordinary(ResolverAnimationImages& images, const ResolverStudioModel& model,
                                      const ResolverTimingInputs& inputs);

} // namespace fc
