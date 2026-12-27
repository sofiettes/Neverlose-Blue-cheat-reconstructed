#pragma once

#include "fc/antiaim_sides.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace fc {

// Slots are ordered from one. The entity index is a separate virtual result.
struct AntiAimTargetEntity {
    std::uint32_t token{};
    bool predicate{};
    std::int32_t index{};
};

struct AntiAimTargetHistory {
    AntiAimPosition origin, velocity;
    float eye_z{};
    std::int32_t age{};
    std::uint32_t stamp{};
};

struct AntiAimTargetActor {
    AntiAimTargetEntity entity;
    AntiAimPosition origin, view_offset;
    bool blocked{}, has_record{}, dormant{};
    bool has_weapon{}, alive{}, special_weapon{};
    // Present when both the remote record and its +1C field are nonzero.
    std::optional<AntiAimPosition> remote_origin;
    std::optional<std::uint32_t> weapon_type;
    float duck{}, record_time{};
    std::uint32_t record_stamp{};
    std::span<const AntiAimTargetHistory> history; // Newest first.
};

struct AntiAimTargetPrediction {
    AntiAimPosition origin;
    float view_z{};
};

struct AntiAimTargetFrame {
    std::uint32_t stamp{}, counter{}, offset{}, tick_base{};
    std::int32_t tick_limit{}, age_limit{}, local_health{};
    std::optional<std::int32_t> latency_ms, history_gate;
    float interval{}, frame_time{};
    std::uint32_t local_token{};
    AntiAimPosition local_origin, view_offset, saved_origin;
    AntiAimPosition adjusted_eye, view_forward;
    // Two iterations at 0x412EBB41. A caller-selected count at 0x414E89CD.
    std::optional<AntiAimTargetPrediction> local_prediction;
    bool suppress_local_cache{};
};

struct AntiAimTeamPair {
    std::int32_t local{}, candidate{};
};

struct AntiAimTargetEligibility {
    std::int32_t game_type{};
    AntiAimTeamPair survival, active;
    std::optional<AntiAimTeamPair> resource_teams;
    std::int32_t teammates_are_enemies{}; // Missing variable has the same result as zero.
    std::uint8_t life_state{};
    std::optional<std::uint8_t> resource_alive;
};

// 41B70A30 and 41B6FF10 with stable dormancy and resolved resource entries.
// Refresh reads the life result on the active path only.
void resolve_anti_aim_eligibility(AntiAimTargetActor& actor, const AntiAimTargetFrame& frame,
                                  const AntiAimTargetEligibility& inputs);

struct AntiAimTargetRow {
    std::size_t slot{}; // Zero-based span position, never a borrowed actor.
    std::uint32_t token{};
    AntiAimPosition point;
    float rank{};
    bool special{}, extra{}, eligible{};
};

struct AntiAimTargetVisibility {
    float fraction{};
    bool all_solid{}, start_solid{}, hit_local{};
};

struct AntiAimTargetData {
    float f4{}, f8{};
    std::int32_t multiplier{};
};

struct AntiAimTargetHitbox {
    std::uint32_t kind{};
    AntiAimPosition minimum, maximum;
    float radius{};
    std::array<float, 12> bone{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
};

struct AntiAimTargetGeometry {
    std::int32_t count{};
    float saved_view_z{};                          // 0x424F4B80.
    std::array<AntiAimTargetHitbox, 5> hitboxes{}; // IDs 0, 6, 3, 11, 12.
};

struct AntiAimTargetCapsule {
    AntiAimPosition start, delta, minimum, maximum;
    float radius{};
};

struct AntiAimTargetRay {
    AntiAimPosition from, to, direction;
    float distance{};
    std::uint32_t kind{};
};

struct AntiAimTargetScalar {
    float value{};
    std::uint32_t context_c{};
};

class AntiAimTargetEffects {
public:
    virtual ~AntiAimTargetEffects() = default;
    virtual std::optional<AntiAimTargetPrediction> predict(std::uint32_t actor, std::int32_t ticks) = 0;
    virtual float hull_fraction(std::uint32_t actor, AntiAimPosition from, AntiAimPosition to,
                                float extent) = 0;
    virtual AntiAimTargetVisibility visibility(std::uint32_t actor, AntiAimPosition from,
                                               AntiAimPosition delta) = 0;
    // Starts a new per-row scalar context (shared by its successive samples).
    virtual std::optional<AntiAimTargetData> parameters(std::uint32_t actor) = 0;
    virtual std::optional<AntiAimTargetGeometry> geometry(std::uint32_t actor, AntiAimPosition from,
                                                          AntiAimPosition first) = 0;
    // The two native calls reset result +0 to 1 and +4..+0F to zero.
    // Return the resulting +4..+0F vector, including a zero miss if untouched.
    virtual AntiAimPosition intersect(const AntiAimTargetCapsule& query) = 0;
    virtual AntiAimTargetScalar scalar(std::uint32_t actor, const AntiAimTargetRay& ray,
                                       const AntiAimTargetData& data) = 0;
    virtual float adjust(float value, float f8, float f4, std::uint32_t kind) = 0;
    virtual AntiAimTargetEntity lookup(std::int32_t index) = 0;
};

struct AntiAimPublishedTarget {
    bool enabled{};
    std::int32_t index{-1};
    AntiAimPosition point;
};

struct AntiAimResolvedTarget {
    std::uint32_t token{};
    AntiAimPosition point;
    std::optional<AntiAimPosition> position() const noexcept;
};

// A changed stamp clears working rows only. Publication and the reset
// at 0x41301871 are separate operations.
struct AntiAimTargets {
    std::uint32_t stamp{};
    std::vector<AntiAimTargetRow> rows;
    AntiAimPublishedTarget primary, fallback;
    AntiAimPosition cached_origin;
    std::uint32_t cached_counter{}, cached_stamp{}, last_counter{}, last_target{};

    void reset() noexcept;
    void refresh(const AntiAimTargetFrame& frame, std::span<const AntiAimTargetActor> actors,
                 AntiAimTargetEffects& effects);
    // 0x412A9050 on the current rows, without publication. Supply the same
    // actor identities as refresh. The secondary caller requires prediction.
    std::optional<AntiAimTargetRow> qualify(const AntiAimTargetFrame& frame,
                                            std::span<const AntiAimTargetActor> actors,
                                            AntiAimTargetEffects& effects,
                                            bool require_prediction) const;
    AntiAimResolvedTarget read(std::int32_t max_index, AntiAimTargetEffects& effects) const;
};

struct AntiAimTargetMovement {
    AntiAimPosition velocity, alternate_origin;
    std::uint32_t saved_counter{}, counter{};
    float forward_move{};
};

// 0x419D41D0 after binding/argument dispatch. Empty means the failure pair.
std::optional<float> anti_aim_script_target(bool probe, const AntiAimTargetMovement& movement,
                                            AntiAimSideEffects& effects);

struct AntiAimRecentPoint {
    std::uint32_t command{}, saved_command{};
    std::int32_t tick_limit{};
    AntiAimPosition point, local_reference, aim_punch;
    float punch_scale{}, view_punch_pitch{};
};

// 0x413A3081. The caller has already packed the other 23 pose parameters.
void anti_aim_recent_pose(std::span<float, 24> poses, const AntiAimRecentPoint& input,
                          AntiAimSideEffects& effects);

} // namespace fc
