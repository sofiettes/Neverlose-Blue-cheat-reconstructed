#include "fc/resolver_pending.hpp"
#include "fc/resolver_animation.hpp"
#include "fc/resolver_history_rows.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <xmmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;
using Input = ResolverPendingInput;
constexpr Word simulation_time = 0x268;
constexpr Word active_weapon = 0x2F08;
constexpr Word last_shot = 0x33B8;
constexpr Word spawn_time = 0x103C0;
constexpr Word ground_accel_time = 0x103F0;
constexpr Word origin = resolver_client_animation_offsets.origin_copy;
constexpr Word flags = resolver_client_animation_offsets.flags;

float number(View image, Word at) {
    return std::bit_cast<float>(get(image, at));
}

// UCOMISS / JNE takes the changed branch only on an ordered mismatch.
bool changed(float a, float b) {
    return a < b || a > b;
}

View previous(const Input& in, std::size_t index) {
    if (index >= in.older.size())
        throw std::out_of_range("missing previous resolver record");
    return in.older[index];
}

// 41353723 and 41353765..4135383F. A change of actor invalidates
// accumulated evidence. The record deque survives until the spawn check.
void replace_actor(const Input& in, Word active) {
    const auto o = in.owner;
    const auto clear = [o](Word at, Word bytes) { std::memset(o.data() + at, 0, bytes); };
    mark(o, 0xD76, false);
    put(o, 0xC, 0);
    clear(0x18, 16);
    mark(o, 0x3E, in.dormant);
    mark(o, 0x3F, false);
    put(o, 0, active);
    put(o, 0x48, 0);
    std::memset(o.data() + 0x54, 0xFF, 16);
    clear(0x64, 16);
    put(o, 0x74, 0xFFFFFFFFu);
    clear(0x30, 8);
    put(o, 8, 0xFFFFFFFFu);
    put(o, 0x1074, get(o, 0x1070));
    clear(0xF5C, 3);
    clear(0xD8, 8);
    clear(0xF68, 0xA0);
    clear(0x1008, 8);
}

// 412BA660. Project deque metadata only. Older storage belongs to the caller.
void clear_records(Image o) {
    if (get(o, 0xB0)) {
        put(o, 0xAC, 0);
        put(o, 0xB0, 0);
    }
    put(o, 0xA8, 0);
    put(o, 0xA4, 0);
}

bool layers_changed(View live, View old) {
    for (Word i = 0; i < 13 * 0x38; i += 0x38) {
        for (Word at : {0x14u, 0x18u})
            if (get(live, i + at) != get(old, 0xB0 + i + at))
                return true;
        for (Word at = 0x1C; at <= 0x2C; at += 4)
            if (changed(number(live, i + at), number(old, 0xB0 + i + at)))
                return true;
    }
    return false;
}

// 4133AA80. Even identical layers can capture a new ground or shot time.
bool event_changed(const Input& in, View old) {
    if (get(in.owner, 0x44))
        return false;
    const float ground = number(in.actor, ground_accel_time);
    if (changed(number(old, 0x6C), ground) && (get(in.actor, flags) & 1) &&
        number(in.owner, 0x28) >= ground)
        return true;
    return !in.weapon.empty() && get(old, 0x3C) == get(in.actor, active_weapon) &&
           changed(number(old, 0x54), number(in.weapon, last_shot));
}

bool moved(View old, View other, Word at) {
    for (Word i = 0; i < 12; i += 4)
        if (changed(number(old, 0x10 + i), number(other, at + i)))
            return true;
    return false;
}

// 41353BC7..41353D78 and the position continuation at 4135BA16.
bool pending(const Input& in) {
    const auto o = in.owner;
    if (!get(o, 0xB0))
        return true;
    const auto old = previous(in, 0);
    if (layers_changed(in.layers, old))
        return true;
    if (!(number(o, 0x24) >= number(o, 0x1C)) || event_changed(in, old))
        return true;
    if (old[0] == std::byte{} && moved(old, in.actor, origin) && moved(old, previous(in, 1), 0x10)) {
        mark(o, 0x38, true);
        return true;
    }
    // Duplicate. Both current times roll back to the previous time.
    put(o, 0x24, get(o, 0x1C));
    put(in.actor, simulation_time, get(o, 0x1C));
    return false;
}

} // namespace

ResolverPendingResult prepare_resolver_pending_ordinary(const ResolverPendingInput& in) {
    using namespace resolver_image;
    const auto o = in.owner;
    if (!in.entity)
        throw std::invalid_argument("missing active resolver actor");
    require_size(o, 0, 0xF60);
    if (get(o, 0) != in.entity) {
        require_size(o, 0, 0x1078);
        put(o, 0x10, 0);
        put(o, 0x14, 0);
        replace_actor(in, in.entity);
    }
    if (o[0x3F] != std::byte{})
        return {};

    mark(o, 0x38, false);
    put(o, 0x1C, get(o, 0x24));
    put(in.actor, simulation_time + 4, get(o, 0x1C));
    put(o, 0x24, get(in.actor, simulation_time));
    if (in.dormant || !changed(number(o, 0x24), 0.0f)) {
        mark(o, 0x3E, true);
    } else {
        mark(o, 0x3F, pending(in));
    }
    if (o[0x3F] == std::byte{}) {
        if (o[0x3E] != std::byte{})
            put(o, 0x4C, static_cast<Word>(in.tick));
        return {};
    }

    put(o, 0xC, get(o, 0xC) + 1);
    mark(o, 0xF5F, false);
    const bool reset = changed(number(o, 0x18), number(in.actor, spawn_time));
    if (reset) {
        put(o, 0x18, get(in.actor, spawn_time));
        clear_records(o);
    }
    const bool resumed = o[0x3E] != std::byte{};
    if (resumed) {
        const auto start = std::bit_cast<std::int32_t>(static_cast<Word>(in.tick) - 2);
        put(o, 0x30, std::bit_cast<Word>(float(start) * in.interval));
        clear_records(o);
        mark(o, 0x3E, false);
        append_resolver_yaw_boundary_ordinary(o);
    } else {
        // 41353AFC..41353BC5 and 41353E40. Only the oldest slots drop.
        if (in.tick_rate < 0)
            throw std::invalid_argument("negative resolver tick rate");
        const auto limit = static_cast<Word>(in.tick_rate);
        if (get(o, 0xB0) > limit) {
            if (!limit)
                put(o, 0xAC, 0);
            put(o, 0xB0, limit);
        }
    }
    return {true, reset, resumed};
}

void clear_resolver_pending_actor(const ResolverPendingInput& in) {
    using namespace resolver_image;
    const auto prior = get(in.owner, 0);
    require_size(in.owner, 0, prior ? 0x1078 : 0x18);
    if (prior != in.entity) {
        put(in.owner, 0x10, 0);
        put(in.owner, 0x14, 0);
    }
    if (prior)
        replace_actor(in, 0);
}

namespace {
// client 101EF900 -> 101EFA10 with front insertion enabled. The ordinary
// +3C4 track holds one Vector bound to actor +AC by 101E56EF.
void insert_origin(Image actor, Image history, float sample, float now, Word allocation) {
    constexpr Word track = 0x3C4, width = 16;
    constexpr Word mask = 0xFFFF;
    const auto ring = get(actor, track + 0xC), sizes = get(actor, track + 0x10);
    Word capacity = ring & mask, head = ring >> 16;
    Word count = sizes & mask, increment = sizes >> 16;
    if (actor[track + 0x1D] != std::byte{1})
        throw std::invalid_argument("expected one origin vector");
    if (count > capacity || (head && head >= capacity))
        throw std::invalid_argument("resolver origin history ring");
    require_size(history, 0, capacity * width);
    const auto time = [&](Word i) { return number(history, ((head + i) % capacity) * width); };
    while (count && time(0) + 0.0001f > sample) {
        head = (head + 1) % capacity;
        --count;
    }

    // 101F0A40 adds the rounded *requested capacity* to the old one.
    // On growth every old physical slot is copied in logical order.
    if (count == capacity) {
        if (!increment)
            throw std::invalid_argument("zero origin history increment");
        const auto next = capacity + ((count + increment) / increment) * increment;
        if (next > mask)
            throw std::out_of_range("resolver origin history capacity");
        require_size(history, 0, next * width);
        std::rotate(history.begin(), history.begin() + head * width,
                    history.begin() + capacity * width);
        capacity = next;
        head = 0;
        if (allocation)
            put(actor, track + 8, allocation);
    }

    head = head ? head - 1 : capacity - 1;
    ++count;
    put(history, head * width, std::bit_cast<Word>(sample));
    store(history, head * width + 4, actor.data() + 0xAC, 12);

    // 101EF8A0 removes expired entries. 101F0770 keeps up to three
    // older samples starting at the first one below the tighter cutoff.
    const auto target = now - number(actor, track + 0x24);
    while (count && !(time(count - 1) > target - 0.5f))
        --count;
    for (Word i = 0; i < count; ++i) {
        if (target - 0.05f > time(i)) {
            count = std::min(count, i + 3);
            break;
        }
    }
    put(actor, track + 0xC, capacity | (head << 16));
    put(actor, track + 0x10, count | (increment << 16));
}
} // namespace

bool update_resolver_origin_history_ordinary(const ResolverPendingInput& in, std::byte& event,
                                             std::span<std::byte> history, float current_time,
                                             std::uint32_t allocation) {
    using namespace resolver_image;
    if (event == std::byte{})
        return false;
    require_size(in.owner, 0x3F, 1);
    if (in.owner[0x3F] == std::byte{})
        return false;
    require_size(in.actor, 0, 0x3EC);
    const auto type = get(in.actor, 0x3E0);
    if ((type & 2) && !(type & 4)) {
        // 413538A2..413538EC. Keep the temporary simulation time local.
        // 413532C1 restores the exact original word after the client call.
        const auto sim = number(in.actor, simulation_time);
        const auto tick_time = float(in.tick) * in.interval;
        const auto elapsed = (tick_time - sim) / in.interval + 0.5f;
        const auto delta = _mm_cvtt_ss2si(_mm_set_ss(elapsed));
        float stamp = delta >= 5 ? tick_time : sim;
        // The player's +1F8 method at 1019C7A0 returns false.
        if (in.actor[0x2EE] != std::byte{} || stamp == 0)
            stamp = current_time;
        insert_origin(in.actor, history, stamp, current_time, allocation);
    }
    event = std::byte{};
    return true;
}

} // namespace fc
