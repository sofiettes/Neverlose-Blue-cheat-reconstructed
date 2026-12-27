#pragma once

#include "fc/resolver_matrices.hpp"

#include <optional>

namespace fc {

// Correction fields of the 48h-byte per-player record at 424B34C8.
struct ResolverCorrectionBones {
    bool active{};
    std::int32_t head{-1}, spine{-1};
    std::array<std::int32_t, 2> ankles{-1, -1};
    std::array<std::uint32_t, 4> weighted{};
};

// 41352470, ordinary loaded studio model. Parent indices come from the
// active header wrapper. +16C addresses sorted byte indices. Bone names
// are relative to each D8h-byte row.
ResolverCorrectionBones resolver_correction_bones_ordinary(const ResolverMatrixModel& model);

struct ResolverPreparationActor {
    bool active{};                 // resolved actor and virtual +278
    std::uint32_t flags{};         // [424F6398]
    float view_height{};           // [424B03D0] +8
    float previous_height{};       // [42500658]
    float height_change_time{};    // [425008D0]
    std::array<float, 3> angles{}; // [42500650]
    bool local{};
    std::uint32_t local_property{};
    bool engine_virtual174{};
    std::array<float, 3> local_angles{}; // [424FDD7C]
};

struct ResolverPreparationContext {
    std::span<const std::byte> owner;          // 41343B20 result
    std::span<const std::byte> newest;         // first +A4 ring row when +B0 != 0
    std::span<const std::byte> history;        // +F3C..+F40, after any 41343200 expansion
    std::uint32_t base_tick{}, offset_ticks{}; // 424F4B7C, 424B1C74
    std::uint32_t floor_tick{};                // target slot +10930
    std::optional<bool> index_override{};      // feedback slot +9 if +8 set
    std::int32_t local_index{};                // engine virtual +30 otherwise
    bool use_entry_height{};                   // 413F6DB0
};

struct ResolverPreparationInputs {
    ResolverMatrixModel model;
    ResolverPreparationActor actor;
    std::int32_t clock_tick{}; // 414F2D80 result
    float interval{};
    std::optional<float> actor_time{}; // explicit time option only on fallback
    std::optional<ResolverPreparationContext> context{};
    std::optional<ResolverCorrectionBones> bones{}; // otherwise derive from model
    bool suppressed{};                              // stable 41B8AD90
};

enum class ResolverPreparationResult { unchanged, history, actor };

// 413F3AC0 before capture_resolver_shot_ordinary. Operates in place on the
// published F0C0h-byte entry. The five source banks remain unchanged.
ResolverPreparationResult prepare_resolver_entry_ordinary(std::span<std::byte> entry,
                                                          const ResolverPreparationInputs& inputs);

// 414B53F0 rebuilds secondary banks from a candidate context record.
// This pass does not consult or replace the entry cache markers.
void correct_resolver_shot_record_ordinary(std::span<std::byte> entry,
                                           std::span<const std::byte> record, float time,
                                           bool use_entry_height, const ResolverMatrixModel& model,
                                           const ResolverCorrectionBones& bones);

} // namespace fc
