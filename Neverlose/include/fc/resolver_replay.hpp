#pragma once

#include "fc/resolver_history.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace fc {
struct ResolverPreparationInputs;

// Each token addresses a byte in exactly one caller-owned region. The
// 32-bit addresses are never converted into native pointers.
struct ResolverReplayRegion {
    std::uint32_t address;
    std::span<std::byte> bytes;
};

struct ResolverReplayInteger {
    std::uint32_t receiver;
    std::uint32_t value; // virtual +34
};

enum class ResolverReplayRoute {
    resolver_rows, // 415A1F00 uses the player's prepared 40h-byte rows
    legacy_client  // 101D7F90 walks the original studio set
};

struct ResolverReplayStorage {
    std::span<const ResolverReplayRegion> regions;
    bool environment_matches;
    std::span<const ResolverReplayInteger> integers{};
    std::optional<std::uint32_t> time_bits{}; // virtual +30 after FSTP32
    // Optional free range within a mapped region. Growing a history or
    // hitbox vector consumes space and changes its three tokens.
    std::uint32_t free_begin{}, free_end{};
    ResolverReplayRoute route{ResolverReplayRoute::resolver_rows};
    ResolverReplayFeedback feedback{};
    bool absolute_queries_enabled{true}; // client 10DACC0F
    // A ring replacement may remove the captured +184 sentinel. The
    // resulting 413F3AC0 call then uses these stable preparation inputs.
    const ResolverPreparationInputs* preparation{};
};

// Build correction indices, hierarchy bits and trace rows from the active studio
// set (41352C0A -> 414F45B0). Call once when loading a new model or set.
// Skip this when regions already contain the captured transform rows.
void prepare_resolver_replay_rows_ordinary(ShotPairEntity entity, ResolverReplayStorage& storage);

// Pure collision-property checks at 101B0EA0 and 1028CDEC. The surrounding
// bounds mode at +2A is independent of the solid type at +22.
bool resolver_angle_changes_bounds_ordinary(std::uint16_t flags, std::uint8_t type, std::uint8_t mode);
float resolver_bounds_radius_ordinary(std::array<float, 3> minimum, std::array<float, 3> maximum);

// Trace the pose already in the supplied player image. On the resolver route
// +C in the row descriptor selects prepared or per-trace row composition.
ShotPairTraceResult trace_resolver_replay_ordinary(const ShotPairTraceRequest& request,
                                                   ResolverReplayStorage& storage);

// 414C1978..414C2BE9 including every candidate replay and player trace.
// Assumes an ordinary unparented player, initialized property offsets and
// disjoint images. The engine's clock and virtual integer results are stable.
// Missing data throws. As in the original, restoration is on normal return
// after publication, not a rollback of history, masks or prior writes.
std::optional<ResolverHistoryResult> update_resolver_replay_ordinary(const ResolverHistoryInput& input,
                                                                     ResolverReplayStorage& storage);

} // namespace fc
