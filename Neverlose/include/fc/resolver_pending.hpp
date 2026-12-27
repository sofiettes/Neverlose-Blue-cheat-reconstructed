#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace fc {

// 41353707. Active remote actor with a resolved entity token. The live
// layer array contains 13 contiguous rows. Older views are newest first.
// An empty weapon view means the actor's current handle did not resolve.
struct ResolverPendingInput {
    std::span<std::byte> owner, actor;
    std::span<const std::byte> layers;
    std::span<const std::span<const std::byte>> older;
    std::uint32_t entity;
    std::int32_t tick, tick_rate;
    float interval;
    std::span<const std::byte> weapon{};
    bool dormant{};
};

struct ResolverPendingResult {
    bool fresh{}, spawn_reset{}, resumed{};
};

// A fresh result reaches 41353D9F with the retained count at owner +B0.
// An existing pending record, dormant actor or duplicate returns false
// in fresh. No new record storage is allocated here.
ResolverPendingResult prepare_resolver_pending_ordinary(const ResolverPendingInput& input);

// 4135373B. The actor token identifies the concrete but inactive target.
void clear_resolver_pending_actor(const ResolverPendingInput& input);

// 41353857. Invoke after capture or on an already queued actor. The event
// byte is the actor's slot at 4250080C. The writable history backs +3CC in
// physical order, including spare space for logical growth. current_time
// is globals +10. Returns true when the event was consumed.
bool update_resolver_origin_history_ordinary(const ResolverPendingInput& input, std::byte& event,
                                             std::span<std::byte> history, float current_time,
                                             std::uint32_t allocation = 0);

} // namespace fc
