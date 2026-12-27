#include "fc/resolver_admission.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <limits>
#include <vector>
#include <xmmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;
using Int = std::int32_t;

std::uint8_t octet(View v, Word offset) {
    require_size(v, offset, 1);
    return std::to_integer<std::uint8_t>(v[offset]);
}

bool dormant(View actor) {
    // 101EA770 on the network subobject at actor+8.
    return get(actor, 0x64) != 0xFFFFFFFFu && octet(actor, 0xED);
}

float number(View v, Word at) {
    return std::bit_cast<float>(get(v, at));
}

void write(Image dst, Word at, float value) {
    put(dst, at, std::bit_cast<Word>(value));
}

using Vec = ResolverHullVector;

Vec vector_at(View v, Word at) {
    return {number(v, at), number(v, at + 4), number(v, at + 8)};
}

float horizontal(Vec v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1]);
}

void publish_velocity(Image c, Vec v, float max_velocity) {
    // 4135A391..4135A52D discards the whole vector on one invalid
    // component, then clamps each lane to +/-abs(sv_maxvelocity).
    if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]))
        v = {};
    const auto bound = std::fabs(max_velocity);
    for (auto& f : v) {
        if (f > bound)
            f = bound;
        if (f < -bound)
            f = -bound;
    }
    store(c, 0x1C, v.data(), 12);
}

bool crouch_sequence(const ResolverStudioModel& model, Int index) {
    const auto seq = resolver_sequence_ordinary(model, index);
    const auto offset = seq.offset + get(seq.studio, seq.offset + 4);
    require_size(seq.studio, offset, 1);
    const auto text = reinterpret_cast<const char*>(seq.studio.data() + offset);
    const auto end = static_cast<const char*>(std::memchr(text, 0, seq.studio.size() - offset));
    if (!end)
        throw std::invalid_argument("unterminated crouch sequence");
    return std::string_view(text, end - text).find("crouch") != std::string_view::npos;
}

// 41356A57..41356C54 and 41359B31..41359BB2. The same offset is
// subtracted from the position delta or added to the traced floor.
float height_shift(View c, View p, const ResolverStudioModel& model, bool jump, Int index) {
    const auto duck = number(c, 0x5C), old = number(p, 0x5C);
    if (duck != old && (duck == 0 || duck == 1)) {
        const auto flags = get(c, 0x38), before = get(p, 0x38);
        if (!(before & 1)) {
            if ((flags ^ before) & 2)
                return flags & 2 ? 9.f : -9.f;
        } else if (jump) {
            if (crouch_sequence(model, index))
                return duck == 0 ? -9.f : 0.f;
            return duck == 1 ? 9.f : 0.f;
        }
    } else if (old == 1 && duck == 1) {
        const auto speed = number(p, 0x60);
        if (speed > 2 && speed - number(c, 0x60) > 3.2f)
            return 9.f;
    }
    return 0.f;
}

// 41358742..41358B04. Only a turn with a positive dot product at
// or below cos(5 degrees) projects another half turn into the heading.
void turn_velocity(ResolverHullVector& v, View previous) {
    const float x = number(previous, 0x1C), y = number(previous, 0x20);
    const float old = std::sqrt(x * x + y * y), square = v[0] * v[0] + v[1] * v[1];
    if (!(old > 1 && square >= std::numeric_limits<float>::min()))
        return;
    const auto r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
    const auto factor = (square * r) * r - 3;
    const auto speed = (-0.5f * (square * r)) * factor, inverse = (-0.5f * r) * factor;
    const float a = x * (1.f / old), b = y * (1.f / old);
    const float u = v[0] * inverse, w = v[1] * inverse;
    const auto dot = a * u + b * w;
    if (!(dot > 0 && dot <= 0.9961947202682495f))
        return;
    const auto heading = [](float dx, float dy) {
        return static_cast<float>(std::atan2(double(dy), double(dx))) * 57.2957763671875f;
    };
    const auto now = heading(u, w);
    const double radians =
        normalize(now + 0.5f * normalize(now - heading(a, b))) * 0.01745329238474369f;
    v[0] = static_cast<float>(std::cos(radians)) * speed;
    v[1] = static_cast<float>(std::sin(radians)) * speed;
}

float probe_jump(const ResolverAnimationImages& images, const ResolverHistoryPhysics& physics,
                 ResolverHistoryWorld& world, float shift, float time, float interval) {
    const auto c = images.current;
    const ResolverHullVector origin{number(c, 0x10), number(c, 0x14), number(c, 0x18)};
    auto end = origin;
    const auto distance = physics.jump_impulse * time + (-0.5f * physics.gravity) * (time * time);
    end[2] -= std::fabs(distance);
    ResolverHullSweep request{0x413592C3,   get(images.owner, 0), origin,    end,
                              physics.mins, physics.maxs,         0x0200400B};
    request.delta[2] = -std::fabs(distance);
    request.swept = distance * distance != 0;
    for (Word i = 0; i < 3; ++i) {
        const auto offset = (physics.maxs[i] + physics.mins[i]) * 0.5f;
        request.center[i] = origin[i] + offset;
        request.start_offset[i] = -offset;
        request.extents[i] = (physics.maxs[i] - physics.mins[i]) * 0.5f;
    }
    const auto& e = request.extents;
    request.ray = static_cast<double>((e[1] * e[1] + e[2] * e[2]) + e[0] * e[0]) < 1e-6;
    const auto hit = world.sweep_virtual14(request);
    if ((hit.fraction < 1 || hit.all_solid || hit.start_solid) && hit.normal[2] >= 0.7f) {
        const auto gravity = physics.gravity * time;
        const auto first = (origin[2] - (shift + hit.end[2])) / time + 0.5f * gravity;
        const auto last = first - gravity;
        return last < first ? last : first;
    }
    return physics.jump_impulse - ((interval + interval) + time) * physics.gravity;
}

// 41357C4A..41357CFB. A continuing turn retains the last straight
// direction, with the time limit applied separately by 413594E4.
void update_direction(Image owner, View c, View p, View older, Vec displacement) {
    if (!(number(c, 0x228) > 0.0005f))
        return;
    constexpr float epsilon = std::numeric_limits<float>::epsilon();
    const auto scale = 1.f / (horizontal(displacement) + epsilon);
    const Vec direction{displacement[0] * scale, displacement[1] * scale, 0};
    if (!older.empty() && number(p, 0x228) >= 0.001f && number(older, 0x228) >= 0.001f) {
        const Vec prior{number(p, 0x10) - number(older, 0x10), number(p, 0x14) - number(older, 0x14),
                        0};
        const auto dot = direction[0] * prior[0] + direction[1] * prior[1];
        if (!(dot / (horizontal(prior) + epsilon) >= 0.9998477101325989f))
            return;
    }
    store(owner, 0xC0, direction.data(), 12);
    put(owner, 0xBC, get(c, 0x4C));
}

class Table {
    const ResolverAdmissionWorld& world;

public:
    explicit Table(const ResolverAdmissionWorld& source) : world(source) {}

    Image try_image(Word address) const {
        for (const auto& region : world.regions) {
            if (address < region.address)
                continue;
            const auto displacement = address - region.address;
            if (displacement < region.bytes.size())
                return region.bytes.subspan(displacement);
        }
        return {};
    }

    Image image(Word address) const {
        const auto out = try_image(address);
        if (out.empty())
            throw std::out_of_range("unmapped resolver admission address");
        return out;
    }

    Image bytes(Word address, Word count) const {
        if (!count)
            return {};
        auto out = image(address);
        require_size(out, 0, count);
        return out.first(count);
    }

    Word read(Word address) const { return get(image(address), 0); }

    Word indirect(Word address) const {
        const auto cell = read(address);
        return cell ? read(cell) : 0;
    }

    Word local() const {
        if (get(world.engine_state, 0x108) != 6)
            return 0;
        const Word token = indirect(0x424AFD68);
        if (token && token <= 0x2FFFF)
            throw std::invalid_argument("unsupported low resolver local pointer");
        return token;
    }

    Int maximum() const { return std::bit_cast<Int>(read(read(0x4223CA04) + 0x18)); }

    Word owner(Word target, Int limit) const {
        if (!target || limit <= 0 || target > static_cast<Word>(limit) || target >= 0x2000)
            return 0;
        if (target >= world.entities.size())
            throw std::out_of_range("missing client entity slot");
        const Word actor = world.entities[target].token;
        if (!actor)
            return 0;
        // 1026D970 returns the entity, then +278 in C_CSPlayer is
        // 100B6E40. Only the pinned player class is admitted here.
        if (read(actor) != world.client_base + 0xBFCBCC)
            return 0;
        const Word index = read(actor + 0x64);
        if (!index || index > static_cast<Word>(limit))
            throw std::invalid_argument("invalid resolver network index");
        return read(0x424F45B0 + target * 4);
    }

    View resource() const {
        const auto token = indirect(0x42515C80);
        return token ? image(token) : View{};
    }
};
} // namespace

bool resolver_actor_active(View actor, View player_resource) {
    if (!dormant(actor))
        return octet(actor, 0x25F) == 0;
    if (player_resource.empty())
        return false;
    const Word index = get(actor, 0x64);
    if (index > 64)
        throw std::out_of_range("invalid player resource index");
    return octet(player_resource, 0x1140 + index) != 0;
}

static std::uint8_t info_byte(Word actor_index, const ResolverAdmissionWorld& world, Word column) {
    // VEngineClient014 +20 -> 100B6680. A failed query zeroes all 158h
    // bytes. Projection of the two flags read by the two resolver stages.
    const auto index = actor_index - 1;
    if (std::bit_cast<Int>(index) < 0 ||
        std::bit_cast<Int>(index) >= std::bit_cast<Int>(get(world.engine_state, 0x388)))
        return 0;
    const auto table = get(world.engine_state, 0x52C0);
    if (!table)
        return 0;
    const Table t(world);
    // 10274380 -> 10271AC0, 10274320 -> 10271CF0. Use the most
    // recent history row when present, otherwise the inline data pointer.
    const auto dict = t.read(table + 0x40);
    std::uint16_t size;
    const auto count = t.bytes(dict + 0x1A, 2);
    std::memcpy(&size, count.data(), 2);
    if (index >= size)
        return 0;
    auto cell = t.read(dict + 0xC) + index * 0x34 + 0x20;
    const Word history = t.read(cell + 0x10);
    if (history) {
        const auto rows = t.read(history + 0xC);
        if (rows)
            cell = t.read(history) + 12 * (rows - 1);
    }
    const auto data = t.read(cell + 8);
    if (!data)
        return 0;
    // 100B9560 reverses a 64-bit tag. The new form copies 158h bytes
    // when the result is FFFFFFFFFFFFF002. The old form expands +74.
    const bool current = t.read(data) == 0xFFFFFFFFu && t.read(data + 4) == 0x02F0FFFFu;
    return octet(t.image(data), (current ? 0x13C : 0x74) + column);
}

std::uint8_t resolver_player_info_flag(Word actor_index, const ResolverAdmissionWorld& world) {
    return info_byte(actor_index, world, 0);
}

bool resolver_player_is_hltv(Word actor_index, const ResolverAdmissionWorld& world) {
    return info_byte(actor_index, world, 1) != 0;
}

std::optional<ResolverAdmittedTarget> admit_resolver_target(Word target,
                                                            const ResolverAdmissionWorld& world) {
    const Table t(world);
    const Word local = t.local();
    if (!local)
        return std::nullopt;
    const Word owner_token = t.owner(target, t.maximum());
    if (!owner_token)
        return std::nullopt;
    const auto owner = t.image(owner_token);
    if (!octet(owner, 0x3F))
        return std::nullopt;
    mark(owner, 0x3F, false);
    const Word player = get(owner, 0);
    const Word count = player ? get(owner, 0xB0) : 0;
    const auto actor = count ? t.image(player) : Image{};
    const auto resource = count && dormant(actor) ? t.resource() : View{};
    if (!count || !resolver_actor_active(actor, resource)) {
        const Word start = get(owner, 0x1070);
        if (get(owner, 0x1074) != start)
            put(owner, 0x1074, start);
        return std::nullopt;
    }

    // The current slot uses the owner directly. 4133D143..D15B loads
    // the previous slot's ring descriptor via the additional proxy.
    const auto first = get(owner, 0xAC);
    const Word current = t.read(get(owner, 0xA4) + (first & (get(owner, 0xA8) - 1)) * 4);
    ResolverAdmittedTarget result{};
    result.tokens = {owner_token, current};
    result.query_13c = resolver_player_info_flag(get(actor, 0x64), world);
    if (count >= 2) {
        const Word ring = t.read(get(owner, 0xA0));
        result.previous = t.read(t.read(ring + 4) + ((first + 1) & (t.read(ring + 8) - 1)) * 4);
    }
    auto& images = result.images;
    images.actor = actor;
    images.owner = owner;
    images.current = t.image(current);
    if (result.previous)
        images.previous = t.image(result.previous);
    images.state = t.bytes(get(actor, 0x9960), 0x348);
    images.layers = t.bytes(get(actor, 0x2990), 0x2D8);
    images.globals = t.image(t.read(0x4223CA04));
    const Word begin = get(owner, 0x1070);
    const Word length = get(owner, 0x1074) - begin;
    if (length % 0x28)
        throw std::invalid_argument("partial resolver interpolation row");
    images.rows = t.bytes(begin, length);
    // Sample publication at 41340423 reads the stamp even without
    // intermediate rows. Narrow admission-only captures may omit it.
    if (const auto cell = t.try_image(0x4223F428); cell.size() >= sizeof(Word)) {
        const auto clock = t.try_image(get(cell, 0) + 0x16C);
        if (clock.size() >= sizeof(Word))
            images.stamp = get(clock, 0);
    }
    if (result.previous && length >= 0x50) {
        images.saved_angles_blocked = octet(t.image(0x4223F42C), 0) != 0;
        if (!images.saved_angles_blocked)
            images.stamp = t.read(t.read(0x4223F428) + 0x16C);
        const auto address = t.read(0x424B1C98) + 0x44 * get(owner, 4) + 0x34;
        images.target_count34 = std::bit_cast<Int>(t.read(address));
    }
    auto& policy = result.policy;
    policy.local_token = local;
    policy.local = t.image(local);
    policy.player_resource = resource;
    policy.game_type = world.game_type;
    policy.mp_teammates_are_enemies = world.mp_teammates_are_enemies;
    policy.sv_legacy_desync = world.sv_legacy_desync;
    // Scoring consumes settings+5EE even on single-pose records. A capture
    // of admission alone can omit that mapping when extras aren't needed.
    if (const auto cell = t.try_image(0x424F639C); cell.size() >= sizeof(Word)) {
        if (const auto token = get(cell, 0))
            policy.settings = t.try_image(token);
    }
    if (octet(images.current, 6) && !resolver_skip_extras(images, policy)) {
        if (!resolver_suppress_alternative(policy)) {
            const Word rules = t.indirect(0x4223FE60);
            if (rules)
                policy.game_rules = t.image(rules);
        }
    }
    return result;
}

float resolver_air_height_shift(const ResolverAnimationImages& images,
                                const ResolverStudioModel& model) {
    const auto c = images.current;
    const auto p = images.previous;
    if (p.empty() || (get(c, 0x38) & 1))
        return 0;
    const auto index = std::bit_cast<Int>(get(c, 0x1A8));
    const auto jump =
        number(c, 0x1BC) < number(p, 0x1BC) && resolver_sequence_activity(model, index) == 985;
    return height_shift(c, p, model, jump, index);
}

bool prepare_resolver_air_velocity_ordinary(ResolverAnimationImages& images,
                                            const ResolverStudioModel& model,
                                            const ResolverHistoryPhysics& physics, float max_velocity,
                                            ResolverHistoryWorld* world, View older) {
    const auto c = images.current;
    const auto p = images.previous;
    if (p.empty() || (get(c, 0x38) & 1))
        return false;
    put(images.owner, 0xD0, get(images.owner, 0xCC));
    const auto index = std::bit_cast<Int>(get(c, 0x1A8));
    const auto cycle = number(c, 0x1BC);
    const bool jump = cycle < number(p, 0x1BC) && resolver_sequence_activity(model, index) == 985;
    const auto shift = height_shift(c, p, model, jump, index);
    const float dz = number(c, 0x18) - number(p, 0x18) - shift;
    const Vec displacement{number(c, 0x10) - number(p, 0x10), number(c, 0x14) - number(p, 0x14), dz};
    update_direction(images.owner, c, p, older, displacement);
    const auto elapsed = number(c, 0x50), inverse = 1.f / elapsed;
    Vec v{displacement[0] * inverse, displacement[1] * inverse, dz * inverse};
    const bool multiple = std::bit_cast<Int>(get(c, 0x40)) >= 2;
    if (multiple)
        turn_velocity(v, p);
    if (multiple && jump) {
        const auto interval = number(images.globals, 0x20);
        const auto ticks = _mm_cvttss_si32(_mm_set_ss(cycle / (number(c, 0x1B8) * interval) + 0.5f));
        const auto time = interval * static_cast<float>(ticks < 2 ? 1 : ticks);
        if (get(p, 0x38) & 1) {
            const auto speed = dz / time + (-0.5f * time) * physics.gravity;
            v[2] = speed < physics.jump_impulse ? speed : physics.jump_impulse;
        } else {
            if (!world)
                throw std::invalid_argument("missing resolver jump hull world");
            v[2] = probe_jump(images, physics, *world, shift, time, interval);
        }
    } else {
        v[2] += (-0.5f * physics.gravity) * elapsed;
        if (multiple && !(v[2] < physics.jump_impulse))
            v[2] = physics.jump_impulse;
    }
    publish_velocity(c, v, max_velocity);
    return true;
}

namespace {
// 41359CE8 multiplies each axis by the corresponding component of
// owner+C0. 413470EA copies these eight pairs from 4206CF20 in order.
constexpr std::array<float, 2> directions[]{{0, 1},  {-1, 1}, {-1, 0}, {-1, -1},
                                            {0, -1}, {1, -1}, {1, 0},  {1, 1}};
using Pair = std::array<float, 6>;
static_assert(sizeof(Pair) == 0x18);

void save_pairs(Image owner, Image history, const std::vector<Pair>& pairs) {
    const auto begin = get(owner, 0xCC);
    const auto capacity = get(owner, 0xD4) - begin;
    if (pairs.size() > capacity / sizeof(Pair))
        throw std::out_of_range("resolver velocity history needs more space");
    const auto size = static_cast<Word>(pairs.size() * sizeof(Pair));
    store(history, 0, pairs.data(), size);
    put(owner, 0xD0, begin + size);
}

// 4135954A..4135A305. Keep the winning prefix, which can finish
// before the target tick. The last interpolation row uses the record.
bool match_ground_path(ResolverAnimationImages& images, const ResolverRowEnvironment& env,
                       Image history, Vec& velocity) {
    const auto o = images.owner, c = images.current;
    const auto p = images.previous;
    const float rate = 1.f / env.interval;
    const auto tick = [&](float t) { return _mm_cvttss_si32(_mm_set_ss(t * rate + 0.5f)); };
    const auto start = tick(number(o, 0x20));
    const auto end = tick(number(c, 0x4C)), stop = tick(number(c, 0x6C));
    const auto count = std::bit_cast<Int>(get(c, 0x40));
    const auto delays = std::bit_cast<Int>(Word(stop) - Word(start));
    const auto pattern = octet(c, 0xB);
    if (!get(o, 0))
        throw std::invalid_argument("missing resolver movement actor");
    std::array<std::byte, 0x110> state{};
    seed_resolver_movement_ordinary(state, o, p, Word(start), env);
    put(state, 0x94, get(p, 0x5C));
    std::array<std::byte, 0x64> command{};
    if (get(c, 0x34) == 2 || (end >= stop && start < stop))
        write(command, 0x24, 450.f);
    Word buttons = !pattern && (get(c, 0x38) & 6) ? 4u : 0u;
    if (octet(c, 7) || get(c, 0x34) == 1)
        buttons |= 0x20000;
    put(command, 0x30, buttons);
    const auto seed = state;
    const auto original = command;
    const Vec change{velocity[0] - number(p, 0x1C), velocity[1] - number(p, 0x20), 0};
    const auto inverse = 1.f / (horizontal(change) + std::numeric_limits<float>::epsilon());
    const auto goal = vector_at(c, 0x10);
    std::vector<Pair> pairs;
    pairs.reserve(std::clamp(count, 1, 64));
    constexpr float limit = 0.000625f;
    float best = std::numeric_limits<float>::max();
    Vec selected{};
    for (const auto& axes : directions) {
        const float x = axes[0] * number(o, 0xC0), y = axes[1] * number(o, 0xC4);
        if (!((x * change[0] + y * change[1]) * inverse >= -0.5f))
            continue;
        const auto yaw = static_cast<float>(std::atan2(double(y), double(x))) * 57.2957763671875f;
        write(command, 0x10, yaw);
        for (Int delay = 1; delay <= delays; ++delay) {
            bool alternate = (pattern & 1) != 0, stopped = false;
            const auto forward = get(command, 0x24);
            put(command, 0x24, 0);
            Int steps = 0;
            for (;;) {
                if (alternate) {
                    if (!(get(state, 0x78) & 1))
                        alternate = false;
                    else {
                        const auto flags = get(command, 0x30);
                        put(command, 0x30, steps < count / 2 ? flags & ~4u : flags | 4u);
                    }
                }
                if (++steps >= delay && !stopped)
                    put(command, 0x24, forward);
                step_resolver_movement_ordinary(state, command, env);
                const auto pos = vector_at(state, 0), v = vector_at(state, 0x24);
                pairs.push_back({v[0], v[1], v[2], pos[0], pos[1], pos[2]});
                const auto dx = pos[0] - goal[0], dy = pos[1] - goal[1], dz = pos[2] - goal[2];
                const auto error = (dx * dx + dy * dy) + dz * dz;
                if (error < best) {
                    if (error <= limit)
                        save_pairs(o, history, pairs);
                    selected = v;
                    best = error;
                }
                const auto now = std::bit_cast<Int>(get(state, 0x74));
                if (now >= end)
                    break;
                if (now >= stop) {
                    stopped = true;
                    put(command, 0x24, 0);
                }
            }
            // 4135A230 branches straight to the next axis for a normal
            // command. Only the repeated delay branch restores the seed,
            // including the command's original (zero) heading.
            if (!pattern || delay == count)
                break;
            pairs.clear();
            state = seed;
            command = original;
        }
    }
    if (best > limit)
        return false;
    velocity = selected;
    mark(c, 5, true);
    return true;
}

// 4135A30B. Fractional weights set the correction flag. At either
// endpoint the layer imposes a one-sided limit without setting it.
void layer_speed(Image c, Vec& velocity, float maximum) {
    const auto speed = horizontal(velocity);
    if (!(speed > 0))
        return;
    const auto weight = number(c, 0x338);
    const auto target = (weight * (-0.3500003516674042f) + 0.9000003337860107f) * maximum;
    if (weight > 0 && weight < 1)
        mark(c, 5, true);
    else if (weight >= 1 ? target >= speed : target <= speed)
        return;
    const auto scale = target / speed;
    velocity[0] *= scale;
    velocity[1] *= scale;
}
} // namespace

View prepare_resolver_ground_velocity_ordinary(ResolverAnimationImages& images,
                                               const ResolverHistoryPhysics& physics,
                                               float max_velocity, ResolverHistoryWorld* world,
                                               Image history, View older) {
    const auto c = images.current, o = images.owner;
    const auto p = images.previous;
    const auto flags = get(c, 0x38);
    if (!(flags & 1) || p.empty())
        return {};
    const auto base = get(o, 0xCC);
    put(o, 0xD0, base);
    const Vec delta{number(c, 0x10) - number(p, 0x10), number(c, 0x14) - number(p, 0x14),
                    number(c, 0x18) - number(p, 0x18)};
    update_direction(o, c, p, older, delta);
    const float inverse = 1.f / number(c, 0x50);
    Vec v{delta[0] * inverse, delta[1] * inverse, delta[2] * inverse};
    const bool multiple = std::bit_cast<Int>(get(c, 0x40)) >= 2;
    if (delta[0] != 0 || delta[1] != 0 || delta[2] != 0) {
        if (number(c, 0x228) == 0 && number(c, 0x58) != std::numeric_limits<float>::max())
            v = {};
        else if (multiple) {
            turn_velocity(v, p);
            v[2] = 0;
            auto maximum = physics.max_speed;
            if (physics.weapon_speed && *physics.weapon_speed > 1)
                maximum = std::min(maximum, *physics.weapon_speed);
            auto expected = maximum;
            if (physics.weapon_speed) {
                if (flags & 6)
                    expected *= 0.34f;
                else if (octet(c, 7))
                    expected *= 0.52f;
            }
            const auto speed = horizontal(v);
            bool matched = false;
            if ((get(p, 0x38) & 1) && number(o, 0x24) - number(o, 0xBC) <= 5 && speed >= 1 &&
                std::fabs(speed - expected) > 2) {
                const ResolverRowEnvironment env{number(images.globals, 0x20), 0, 0, &physics, world};
                matched = match_ground_path(images, env, history, v);
            }
            if (!matched)
                layer_speed(c, v, maximum);
        }
    }
    publish_velocity(c, v, max_velocity);
    return history.first(get(o, 0xD0) - base);
}

void finish_resolver_jobs(const ResolverAdmissionWorld& world, ResolverQueuedJobEffects& effects) {
    const Table t(world);
    if (!t.local())
        return;
    const auto pending = t.image(0x425007F2);
    if (!octet(pending, 0))
        return;
    // 413408DB..41340CF2. A completed job also releases its reference.
    const Int limit = t.maximum();
    for (Int target = 1; target <= limit; ++target) {
        const auto owner = t.owner(target, limit);
        if (!owner)
            continue;
        const auto cell = t.image(owner + 0x107C);
        const auto job = get(cell, 0);
        if (!job)
            continue;
        const auto state = t.read(job + 0xC);
        if (state <= 4 && ((0x16u >> state) & 1))
            effects.wait(t.read(0x425008FC), job, 1, true, 0xFFFFFFFFu);
        effects.release(job);
        put(cell, 0, 0);
    }
    mark(pending, 0, false);
}
} // namespace fc
