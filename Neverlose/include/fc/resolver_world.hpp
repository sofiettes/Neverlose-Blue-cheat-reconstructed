#pragma once

#include "fc/resolver_history_rows.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace fc {

// Outward unit plane, inside iff dot(position, normal) <= distance.
// Surface fields are the signed physics indices the trace reports at +40.
struct ResolverWorldPlane {
    ResolverHullVector normal;
    float distance;
    std::int16_t surface{};
};

struct ResolverWorldBox {
    ResolverHullVector mins, maxs;
    std::array<std::int16_t, 6> surfaces{}; // -X, -Y, -Z, +X, +Y, +Z
};

struct ResolverWorldBrush {
    std::uint32_t contents;
    std::variant<std::span<const ResolverWorldPlane>, ResolverWorldBox> shape;
};

struct ResolverBoxStudio {
    std::uint32_t contents;
    std::int16_t surface;
};

// SOLID_BBOX with no hull callback or parent transform. Bounds are local
// to origin. Supply resolved tokens in the same space as the sweep actor.
// For prefiltered lists the default fields describe an ordinary unrelated box.
struct ResolverEntityBox {
    ResolverHullVector origin, mins, maxs;
    std::optional<ResolverBoxStudio> studio{};
    bool has_entity{true}; // client entity returned by slot +1C
    bool static_prop{};
    std::uint32_t token{}, owner{};
    std::int32_t collision_group{};
    std::uint8_t move_type{};
    std::int32_t translucency_type{};
};

// Non-owning inputs. Supply each visited brush once in engine traversal
// order, retaining the original side order for ordinary convex brushes.
// Entity boxes follow in partition enumeration order. The actor owner
// is resolved for the current player. Zero denotes no valid owner.
// Friction entries are unscaled and slot zero is the default material.
class ResolverBrushWorld final : public ResolverHistoryWorld {
public:
    ResolverBrushWorld(std::span<const ResolverWorldBrush> brushes,
                       std::span<const float> friction,
                       std::span<const ResolverEntityBox> entities = {},
                       std::uint32_t actor_owner = 0)
        : brushes_(brushes), friction_(friction), entities_(entities), actor_owner_(actor_owner) {}

    ResolverHullHit sweep_virtual14(const ResolverHullSweep& request) override;
    float friction_virtual10(std::int16_t surface) override;
private:
    std::span<const ResolverWorldBrush> brushes_;
    std::span<const float> friction_;
    std::span<const ResolverEntityBox> entities_;
    std::uint32_t actor_owner_;
};

} // namespace fc
