#include "fc/resolver_world.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace fc {
namespace {

using V = ResolverHullVector;
using Planes = std::span<const ResolverWorldPlane>;
constexpr float epsilon = 0.03125f;
constexpr float huge = std::numeric_limits<float>::max();

float dot(const V& a, const V& b) {
    return (a[0] * b[0] + a[1] * b[1]) + a[2] * b[2];
}

float length_squared(const V& a) {
    return (a[2] * a[2] + a[0] * a[0]) + a[1] * a[1];
}

// 4146B100 constructs a centered Ray_t. Keep the two offset operations
// separate to reproduce rounding at large coordinates.
struct Hull {
    V from, to, delta, extents, start_offset;
    bool swept;

    explicit Hull(const ResolverHullSweep& request) {
        for (int i = 0; i < 3; ++i) {
            delta[i] = request.end[i] - request.start[i];
            extents[i] = (request.maxs[i] - request.mins[i]) * 0.5f;
            float offset = (request.maxs[i] + request.mins[i]) * 0.5f;
            from[i] = request.start[i] + offset;
            to[i] = from[i] + delta[i];
            start_offset[i] = -offset;
        }
        swept = length_squared(delta) > 0;
        if (static_cast<double>(length_squared(extents)) < 1e-6)
            throw std::invalid_argument("history world needs a non-point movement hull");
    }
};

struct Trace {
    ResolverHullHit hit{};
    float left_solid{};

    void inside(bool all, float leave) {
        hit.start_solid = true;
        if (all) {
            hit.all_solid = true;
            hit.fraction = 0;
            left_solid = 1;
        } else if (leave != 1 && leave > left_solid) {
            left_solid = leave;
            if (leave >= hit.fraction) {
                hit.fraction = 1;
                hit.surface = 0;
            }
        }
    }

    void enter(float fraction, const V& normal, std::int16_t surface) {
        if (fraction < hit.fraction) {
            hit.fraction = fraction;
            hit.normal = normal;
            hit.surface = surface;
        }
    }
};

// engine 101DEFF0. The position test uses closed boundaries and no bias.
void stationary(const Hull& hull, const ResolverWorldBrush& brush, Trace& trace) {
    if (const auto* box = std::get_if<ResolverWorldBox>(&brush.shape)) {
        for (int i = 0; i < 3; ++i) {
            float lo = hull.from[i] - hull.extents[i];
            float hi = hull.from[i] + hull.extents[i];
            if (lo > box->maxs[i] || hi < box->mins[i])
                return;
        }
    } else {
        const auto sides = std::get<Planes>(brush.shape);
        if (sides.empty())
            return;
        for (const auto& side : sides) {
            V support;
            for (int i = 0; i < 3; ++i)
                support[i] = side.normal[i] < 0 ? hull.extents[i] : -hull.extents[i];
            float distance = side.distance - dot(support, side.normal);
            if (dot(hull.from, side.normal) - distance > 0)
                return;
        }
    }
    trace.inside(true, 1);
}

// engine 101E4260. Equal entry times keep the earlier side.
void clip_planes(const Hull& hull, Planes sides, Trace& trace) {
    if (sides.empty())
        return;
    float enter = -99999.0f, leave = 1;
    const ResolverWorldPlane* first = nullptr;
    bool outside = false, gets_out = false;
    for (const auto& side : sides) {
        const V& n = side.normal;
        const V& e = hull.extents;
        float reach = (std::abs(n[0] * e[0]) + std::abs(n[1] * e[1])) + std::abs(n[2] * e[2]);
        float distance = side.distance + reach;
        float from = dot(hull.from, n) - distance;
        float to = dot(hull.to, n) - distance;
        if (from > 0) {
            outside = true;
            if (to > 0)
                return;
        } else {
            if (to <= 0)
                continue;
            gets_out = true;
        }

        if (from > to) {
            float fraction = std::max(from - epsilon, 0.0f) / (from - to);
            if (fraction > enter) {
                enter = fraction;
                first = &side;
            }
        } else {
            leave = std::min((from + epsilon) / (from - to), leave);
        }
    }

    if (!outside) {
        trace.inside(!gets_out, leave);
    } else if (first && leave > enter) {
        trace.enter(enter, first->normal, first->surface);
    }
}

// engine 101DE140. The packed box path first tests the unbiased intervals.
// Only crossing axes participate in the second, expanded interval test.
void clip_box(const Hull& hull, const ResolverWorldBox& box, Trace& trace) {
    bool outside = false;
    float first = 0, last = 1;
    float enter = -huge, leave = 1;
    int face = -1;
    for (int i = 0; i < 3; ++i) {
        float lo = (box.mins[i] - hull.from[i]) - hull.extents[i];
        float hi = (box.maxs[i] - hull.from[i]) + hull.extents[i];
        float delta = hull.delta[i];
        bool below = lo > 0, above = hi < 0;
        bool ends_below = delta < lo, ends_above = hi < delta;
        if ((below && ends_below) || (above && ends_above))
            return;
        outside |= below || above;
        if (below == ends_below && above == ends_above)
            continue;

        float inv = delta == 0 ? huge : 1.0f / delta;
        float a = lo * inv, b = hi * inv;
        first = std::max(first, std::min(a, b));
        last = std::min(last, std::max(a, b));
        a = (lo - epsilon) * inv;
        b = (hi + epsilon) * inv;
        float near_time = std::min(a, b);
        if (near_time >= enter) {
            enter = near_time;
            face = a <= b ? i : i + 3;
        }
        leave = std::min(leave, std::max(a, b));
    }

    enter = std::max(enter, 0.0f);
    if (last < first || leave < enter)
        return;
    if (!outside) {
        trace.inside(leave >= 1, leave);
    } else if (face >= 0) {
        V normal{};
        normal[face % 3] = face < 3 ? -1.0f : 1.0f;
        trace.enter(enter, normal, box.surfaces[face]);
    }
}

// 101DF960 and 101DE7E0 convert back to hull origins using the delta
// of the particular ray that produced this contact.
void finish_position(const Hull& hull, ResolverHullHit& hit) {
    for (int i = 0; i < 3; ++i) {
        float origin = hull.from[i] + hull.start_offset[i];
        hit.end[i] = origin + hull.delta[i] * hit.fraction;
    }
}

// 41B7F430 delegates the entity and contents to client 103792B0.
// The filter at movement state +F8 always uses group 8 and no callback.
bool movement_box(const ResolverEntityBox& box, const ResolverHullSweep& request,
                  std::uint32_t actor_owner) {
    // Engine 1020E18D skips slot zero for props in trace mode zero.
    if (box.static_prop)
        return true;
    if (!box.has_entity)
        return false;
    if (request.collision_group != 8)
        throw std::invalid_argument("unsupported resolver movement collision group");

    // 10379200. Solid type 2 always takes the 02000000 contents test.
    if (!(request.mask & 0x02000000u))
        return false;
    if (!(request.mask & 2) && box.translucency_type == 1)
        return false;
    if (!(request.mask & 0x4000) && box.move_type == 7)
        return false;

    // 103791B0 rejects identity and either direction of direct ownership.
    if (request.actor && (request.actor == box.token || request.actor == box.owner ||
                          (actor_owner && actor_owner == box.token)))
        return false;

    // The base +2B4 method (101ADF00) can only veto group 1, which
    // the group-8 pair also rejects. Specialize 104122C0 -> 102C5480
    // to the actual movement group after sorting the two arguments.
    switch (box.collision_group) {
        case 11: // C_CSGameRules
        case 17:
        case 1:
        case 2:
        case 3: // C_GameRules
        case 10:
        case 12:
        case 13:
        case 14:
        case 16:
        case 21:
            return false;
        default:
            return true;
    }
}

// 1020DFF5..1020E24E. All candidates use the same shortened segment,
// including candidates tested after an earlier entity hit.
void clip_entities(Hull hull, std::span<const ResolverEntityBox> entities,
                   const ResolverHullSweep& request, std::uint32_t actor_owner,
                   ResolverHullHit& saved) {
    const float world_fraction = saved.fraction;
    saved.fraction = 1;
    for (int i = 0; i < 3; ++i) {
        hull.to[i] = hull.from[i] + hull.delta[i] * world_fraction;
        hull.delta[i] = world_fraction == 0 ? 0 : hull.to[i] - hull.from[i];
    }
    for (const auto& entity : entities) {
        if (!movement_box(entity, request, actor_owner))
            continue;
        if (entity.studio && !(entity.studio->contents & request.mask))
            continue;

        ResolverWorldBox bounds{};
        for (int i = 0; i < 3; ++i) {
            bounds.mins[i] = entity.origin[i] + entity.mins[i];
            bounds.maxs[i] = entity.origin[i] + entity.maxs[i];
        }
        Trace candidate;
        clip_box(hull, bounds, candidate);
        auto& hit = candidate.hit;
        // 101DE88A zeros fraction on any initial overlap, even on escape.
        if (hit.start_solid)
            hit.fraction = 0;
        // 1020B670 retains the earlier contact on equal outside entries.
        // The hull epilogue discards the start position and exit fraction.
        if (!hit.start_solid && !hit.all_solid && hit.fraction >= saved.fraction)
            continue;
        hit.start_solid |= saved.start_solid;
        if (entity.studio)
            hit.surface = entity.studio->surface;
        finish_position(hull, hit);
        saved = hit;
        if (saved.all_solid)
            break;
    }
    saved.fraction *= world_fraction;
}

} // namespace

ResolverHullHit ResolverBrushWorld::sweep_virtual14(const ResolverHullSweep& request) {
    const Hull hull(request);
    Trace trace;
    for (const auto& brush : brushes_) {
        if ((brush.contents & request.mask) == 0)
            continue;
        if (!hull.swept)
            stationary(hull, brush, trace);
        else if (const auto* box = std::get_if<ResolverWorldBox>(&brush.shape))
            clip_box(hull, *box, trace);
        else
            clip_planes(hull, std::get<Planes>(brush.shape), trace);
        if (trace.hit.fraction == 0)
            break;
    }

    finish_position(hull, trace.hit);
    if (!trace.hit.start_solid && !entities_.empty())
        clip_entities(hull, entities_, request, actor_owner_, trace.hit);
    return trace.hit;
}

float ResolverBrushWorld::friction_virtual10(std::int16_t surface) {
    if (friction_.empty())
        throw std::invalid_argument("missing default surface friction");
    if (surface < 0 || surface > 0x7f || static_cast<std::size_t>(surface) >= friction_.size())
        return friction_[0];
    return friction_[surface];
}

} // namespace fc
