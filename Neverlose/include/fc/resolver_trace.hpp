#pragma once

#include "fc/shot_pair_selection.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace fc {

// Client 1086AA60 is used both by the absolute-angle setter and each
// oriented studio hitbox. The translation column starts at zero.
using ResolverClientMatrix = std::array<std::array<float, 4>, 3>;
ResolverClientMatrix resolver_client_angle_matrix_ordinary(std::array<float, 3> angles);

// 413FC5C6..413FC825. Compose one precomputed row into its replay bone,
// including the inverse model scale about the snapshot origin.
ResolverClientMatrix compose_resolver_row_ordinary(const ResolverClientMatrix& bone,
                                                   const ResolverClientMatrix& row,
                                                   std::array<float, 3> origin, float scale);

// 414F32A0 / 414F3C90. The ray and matrix have already been scaled by
// the replay caller. A miss leaves the previous category fraction intact.
std::optional<float> clip_resolver_hitbox_ordinary(const ShotPairRay& ray,
                                                   const ResolverClientMatrix& matrix,
                                                   std::span<const std::byte> hitbox,
                                                   float previous_fraction);

struct ResolverTraceBounds {
    std::array<float, 3> origin{};
    std::array<float, 3> minimum{}, maximum{};
};

struct ResolverTraceModel {
    // The studio header is the inner object reached through entity +2950.
    // Matrices are the 48-byte rows in the selected replay bank after setup.
    std::span<const std::byte> studio;
    std::span<const std::byte> matrices;
    std::uint32_t hitbox_set{};    // entity +9FC
    float scale{1.0f};             // entity +274C
    std::array<float, 3> origin{}; // renderable virtual +04
    std::uint32_t scale_mode{};    // entity +2750
    // Ordinary solid type 2 when no studio set is available. The engine
    // never tries these bounds after a completed set test, even on a miss.
    std::optional<ResolverTraceBounds> bounds{};
    std::uint8_t solid_type{2};  // collision +22 via 1028CBB0
    std::uint16_t solid_flags{}; // collision +20 via 101EF570
};

// EngineTraceClient004 +0C for a resolved player and the point rays emitted
// by 414BAD30 and 414BE620. Returns the endpoint, hitgroup and entity words
// read by those callers. The model inputs are local immutable images.
// Incomplete model data and unsupported ray shapes throw. Requires strict
// binary32 arithmetic, nearest-even, masked exceptions and gradual underflow.
ShotPairTraceResult trace_resolver_player_ordinary(const ShotPairTraceRequest& request,
                                                   const ResolverTraceModel& model);

} // namespace fc
