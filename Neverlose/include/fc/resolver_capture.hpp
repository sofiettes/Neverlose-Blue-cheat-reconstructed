#pragma once

#include "fc/resolver_admission.hpp"
#include "fc/resolver_pending.hpp"

namespace fc {

// 41353707. Resolve the 13D player-info flag and active/dormant gates
// before testing a potential new record. Pass the resolved player resource
// for a dormant target. Inputs already known to be active remote players
// can use prepare_resolver_pending_ordinary directly.
ResolverPendingResult check_resolver_pending_ordinary(ResolverPendingInput input,
                                                      const ResolverAdmissionWorld& world,
                                                      std::span<const std::byte> player_resource = {});

// Fresh record storage at 41353D9F. The ring table backs owner +A4.
// A new slot can use an allocation token. Existing slots keep their token.
// retained is newest first, beginning with the record preceding current.
// The table can include spare space for logical growth at 413444E0.
struct ResolverCaptureStorage {
    std::span<std::byte> table;
    std::uint32_t allocation;
    std::span<const std::span<const std::byte>> retained;
    std::span<std::byte> velocity, queue;
    std::int32_t tick_rate, duration_limit;
    float max_velocity;
    ResolverHistoryPhysics physics;
    ResolverHistoryWorld* world{};
    std::uint32_t table_allocation{}; // replacement table token on growth
};

struct ResolverCaptureResult {
    std::uint32_t current, appended;
    ResolverHistoryPhysics physics;
};

// For a fresh result of prepare_resolver_pending_ordinary. The actor,
// weapon, overlays, model, globals and state use the pinned x86 layout.
// images.stamp supplies the server tick. The output record is images.current.
// This leaves the pending flag set for admit_resolver_target to consume.
ResolverCaptureResult capture_resolver_record_ordinary(ResolverAnimationImages& images,
                                                       const ResolverAnimationScene& scene,
                                                       const ResolverAnimationPolicy& policy,
                                                       const ResolverPendingResult& pending,
                                                       const ResolverCaptureStorage& storage);

} // namespace fc
