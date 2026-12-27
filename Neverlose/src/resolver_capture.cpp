#include "fc/resolver_capture.hpp"
#include "fc/resolver_interpolation.hpp"
#include "fc/resolver_timing.hpp"
#include "resolver_ring.hpp"

#include <algorithm>
#include <limits>
#include <xmmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;
using Int = std::int32_t;

float value(View v, Word at) {
    return std::bit_cast<float>(get(v, at));
}

void write(Image v, Word at, float f) {
    put(v, at, std::bit_cast<Word>(f));
}

Word octet(View v, Word at) {
    require_size(v, at, 1);
    return std::to_integer<Word>(v[at]);
}

Int layer_ticks(View c, Word rate, float dt) {
    return _mm_cvttss_si32(_mm_set_ss(value(c, rate + 4) / (value(c, rate) * dt) + 0.5f));
}

Word insert(ResolverAnimationImages& images, const ResolverCaptureStorage& storage) {
    const auto o = images.owner, c = images.current;
    require_size(o, 0xA0, 0x14);
    const auto ring = o.subspan(0xA0, 0x14);
    const auto n = ring_size(ring, 0x400000);
    if (std::min(n, 2u) > storage.retained.size())
        throw std::out_of_range("missing previous resolver records");
    images.previous = n ? storage.retained[0] : View{};
    put(o, 4, get(images.actor, 0x64));
    o[0x3B] = o[0x3A];
    o[0x3C] = o[0x3D];
    mark(o, 0x3D, false);
    mark(o, 0x39, false);
    mark(o, 0x3A, false);
    put(o, 0x50, get(o, 0x4C));
    put(o, 0x4C, images.stamp);

    require_size(c, 0, 0x388);
    const auto slot =
        insert_front(ring, storage.table, n, storage.table_allocation, storage.allocation, 0x400000);
    std::fill_n(c.begin(), 0x388, std::byte{});
    write(c, 0x58, std::numeric_limits<float>::max());
    return slot;
}

// 41353F58..413554E1. Displacements use the pinned x86 receive tables.
bool snapshot(ResolverAnimationImages& images, const ResolverAnimationScene& scene, float dt,
              ResolverHistoryPhysics& physics) {
    const auto a = images.actor, c = images.current, o = images.owner;
    const auto copy = [&](Word dst, Word src, Word n = 4) {
        require_size(a, src, n);
        store(c, dst, a.data() + src, n);
    };
    copy(0x10, 0x138, 12);
    copy(0x28, 0x117D0, 12);
    const auto pitch = value(c, 0x28) - 180.f + value(a, 0x119EC);
    const bool alternate = !(std::fabs(pitch) >= .1f);
    mark(c, 6, alternate);
    if (alternate)
        write(c, 0x28, 89.f);
    put(c, 0x4C, get(o, 0x24));
    copy(0x64, 0x103EC);
    copy(0x68, 0x103D8);
    put(c, 0x48, octet(a, 0x25C));
    copy(0x38, 0x104);
    copy(0x5C, 0x2FBC);
    copy(0x6C, 0x103F0);
    copy(0x70, 0x9ADC);
    copy(0x60, 0x2FC0);
    copy(0x34, 0x99D0);
    copy(7, 0x9975, 1);
    put(c, 0x44, images.stamp);
    copy(8, 0x9AE0, 1);
    physics.eye_height = set_resolver_record_view_ordinary(c);
    write(a, 0x110, physics.eye_height);
    copy(0x7C, 0x328, 24);
    capture_resolver_layers_ordinary(images, scene);
    mark(c, 0xA, value(c, 0x1E8) > 0 && value(c, 0x1F0) != 0 && layer_ticks(c, 0x1F0, dt) >= 2);
    put(o, 0xD0, get(o, 0xCC));
    store(o, 0xF48, c.data() + 0x10, 12);
    put(o, 0xF54, 0);
    put(o, 0xF58, 0);
    std::memcpy(physics.mins.data(), c.data() + 0x7C, 12);
    std::memcpy(physics.maxs.data(), c.data() + 0x88, 12);
    physics.max_speed = value(a, 0x3258);
    physics.modifier = value(c, 0x64);
    physics.stamina = value(c, 0x68);
    physics.duck = value(c, 0x5C);
    physics.duck_speed = value(c, 0x60);
    physics.weapon_speed.reset();
    const auto handle = get(c, 0x3C), i = handle & 0xFFFF;
    if (handle == 0xFFFFFFFF || i >= scene.entities.size() || !scene.entities[i].token ||
        scene.entities[i].serial != handle >> 16)
        return false;
    put(c, 0x54, get(scene.active_weapon, 0x33B8));
    if (scene.weapon_data.empty())
        return false;
    const auto secondary = get(scene.active_weapon, 0x3328) != 0;
    physics.weapon_speed = value(scene.weapon_data, secondary ? 0x138 : 0x134);
    if (get(scene.weapon_data, 0xC8) - 1 < 6u)
        return true;
    return (get(scene.active_weapon, 0x2FBA) & 0xFFFF) == 31;
}

// 41355F99..4135644A. A resumed actor supplies its own velocity. A new
// spawn starts with a zero vector even if the actor still holds velocity.
void first(ResolverAnimationImages& images, const ResolverPendingResult& pending, Int tick_rate,
           float dt) {
    const auto a = images.actor, c = images.current, s = images.state, o = images.owner;
    put(o, 0xB4, get(a, 0x9924));
    put(o, 0xB8, get(a, 0x9920));
    put(c, 0x74, get(o, 0xB4));
    put(c, 0x78, get(o, 0xB8));
    if (pending.resumed)
        store(c, 0x1C, a.data() + 0x114, 12);
    const auto x = value(c, 0x1C), y = value(c, 0x20), z = value(c, 0x24);
    const auto speed = std::sqrt((x * x + y * y) + z * z);
    if (pending.resumed) {
        const auto inverse = 1.f / (speed + std::numeric_limits<float>::epsilon());
        write(o, 0xC0, x * inverse);
        write(o, 0xC4, y * inverse);
        write(o, 0xC8, z * inverse);
    }
    if (s.empty())
        return;
    write(s, 0x6C, value(c, 0x4C) - dt);
    put(s, 0x80, get(c, 0x2C));
    if (!(get(c, 0x38) & 1) && value(c, 0x1B8) > 0 && value(c, 0x1BC) > 0) {
        write(s, 0x110, static_cast<float>(layer_ticks(c, 0x1B8, dt)) * dt);
        mark(s, 0x108, false);
        mark(s, 0x109, false);
    } else
        write(s, 0x110, 0);
    const auto distance = get(o, 0x4C) - get(o, 0x50);
    const auto ticks = std::bit_cast<Int>(distance);
    const auto gap = ticks < 0 ? 0u - distance : distance;
    if (pending.spawn_reset || std::bit_cast<Int>(gap) >= 5 * tick_rate) {
        put(s, 0xA4, get(c, 0x5C));
        put(s, 0x98, get(c, 0x22C));
        put(s, 0x9C, get(c, 0x220));
        put(s, 0x19C, get(c, 0x250));
        put(s, 0x190, get(c, 0x258));
        put(s, 0x198, get(c, 0x264));
        put(s, 0x180, get(c, 0x370));
        mark(s, 0x134, speed <= 135.2f);
        write(s, 0x11C, speed > 135.2f ? 1.f : 0.f);
        for (Word j = 0; j < 3; ++j)
            put(o, 0x1010 + 4 * j, get(c, 0x2C));
        for (Word j = 0; j < 4; ++j)
            store(o, 0x101C + 20 * j, s.data() + 0x80, 20);
    }
    store(s, 0xC8, c.data() + 0x1C, 12);
    put(o, 0x9C, get(s, 0x80));
}

void grade_prior(const ResolverAnimationImages& images, const ResolverAnimationPolicy& policy) {
    const auto o = images.owner;
    if (resolver_skip_extras(images, policy) || std::bit_cast<Int>(get(o, 0xD5C)) <= 0)
        return;
    auto prediction = value(o, 0xD1C);
    if (octet(o, 0xD64))
        prediction = normalize(prediction + value(o, 0xF2C));
    if (std::fabs(normalize(normalize(prediction) - normalize(value(images.current, 0x2C)))) < 10)
        put(o, 0x10, get(o, 0x10) + 1);
    put(o, 0x14, get(o, 0x14) + 1);
}
} // namespace

ResolverPendingResult check_resolver_pending_ordinary(ResolverPendingInput input,
                                                      const ResolverAdmissionWorld& world,
                                                      View player_resource) {
    const auto index = get(input.actor, 0x64);
    input.dormant = index != 0xFFFFFFFF && octet(input.actor, 0xED) != 0;
    if (resolver_player_is_hltv(index, world) || !resolver_actor_active(input.actor, player_resource)) {
        clear_resolver_pending_actor(input);
        return {};
    }
    return prepare_resolver_pending_ordinary(input);
}

ResolverCaptureResult capture_resolver_record_ordinary(ResolverAnimationImages& images,
                                                       const ResolverAnimationScene& scene,
                                                       const ResolverAnimationPolicy& policy,
                                                       const ResolverPendingResult& pending,
                                                       const ResolverCaptureStorage& storage) {
    if (!pending.fresh)
        throw std::invalid_argument("resolver update is not fresh");
    const auto dt = value(images.globals, 0x20);
    const auto c = images.current, o = images.owner, a = images.actor;
    const auto token = insert(images, storage);
    auto physics = storage.physics;
    const auto can_mark = snapshot(images, scene, dt, physics);
    const auto p = images.previous;
    const auto older = get(o, 0xB0) >= 3 ? storage.retained[1] : View{};
    ResolverTimingInputs timing{older, storage.duration_limit, physics.gravity, can_mark};
    timing.simulation_time_offset = 0x268;
    if (pending.resumed)
        timing.resumed_tick = std::bit_cast<Int>(get(a, 0x3440));
    if (!p.empty())
        grade_prior(images, policy);
    prepare_resolver_timing_ordinary(images, scene.model, timing);
    if (p.empty()) {
        first(images, pending, storage.tick_rate, dt);
        return {token, 0, physics};
    }
    record_resolver_history_pair_ordinary(o, c, p, dt, can_mark);
    // 4135931F tests unchanged layer seven weight with both strafe bits clear.
    const auto weight = 1.f - 5.f * dt;
    if (!octet(c, 8) && !octet(p, 8) && value(c, 0x258) == value(p, 0x258) &&
        std::fabs(value(c, 0x258) - weight) < 1.f / 256) {
        mark(c, 0xC, true);
        write(c, 0x258, weight);
    }
    put(a, 0x9924, get(o, 0xB4));
    put(a, 0x9920, get(o, 0xB8));
    View pairs;
    if (!prepare_resolver_air_velocity_ordinary(images, scene.model, physics, storage.max_velocity,
                                                storage.world, older)) {
        pairs = prepare_resolver_ground_velocity_ordinary(images, physics, storage.max_velocity,
                                                          storage.world, storage.velocity, older);
    }
    const auto appended =
        append_resolver_interpolation_ordinary(images, scene.model, policy, pairs, storage.queue);
    return {token, appended, physics};
}
} // namespace fc
