#include "fc/resolver_history_rows.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <limits>
#include <xmmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;
using Vec = ResolverHullVector;
using Index = std::int32_t;
using Older = std::span<const View>;
using Env = ResolverRowEnvironment;
using Physics = ResolverHistoryPhysics;
constexpr Word width = 0x38, seed = 0xF04, body = 0xDDC;
constexpr auto boundary = std::numeric_limits<float>::max();

Index integer(View v, Word at) {
    return std::bit_cast<Index>(get(v, at));
}

float number(View v, Word at) {
    return std::bit_cast<float>(get(v, at));
}

void write(Image dst, Word at, float value) {
    put(dst, at, std::bit_cast<Word>(value));
}

Vec read_vec(View v, Word at) {
    return {number(v, at), number(v, at + 4), number(v, at + 8)};
}

void write_vec(Image dst, Word at, Vec value) {
    store(dst, at, value.data(), 12);
}

bool set(View v, Word at) {
    require_size(v, at, 1);
    return v[at] != std::byte{};
}

float delta(float a, float b) {
    return normalize(normalize(a) - normalize(b));
}

float dot(Vec a, Vec b) {
    return (a[0] * b[0] + a[1] * b[1]) + a[2] * b[2];
}

float length(Vec v) {
    return std::sqrt(dot(v, v));
}

float horizontal(Vec v) {
    return std::sqrt(v[0] * v[0] + v[1] * v[1]);
}

Vec multiply(Vec v, float scale) {
    for (auto& x : v)
        x *= scale;
    return v;
}

Vec add(Vec a, Vec b) {
    for (Word i = 0; i < 3; ++i)
        a[i] += b[i];
    return a;
}

Vec vertical(Vec v, float adjustment) {
    v[2] += adjustment;
    return v;
}

Vec unit(Vec v) {
    return multiply(v, 1.0f / (length(v) + std::numeric_limits<float>::epsilon()));
}

float heading(Vec v) {
    return static_cast<float>(std::atan2(double(v[1]), double(v[0]))) * 57.2957763671875f;
}

struct Speed {
    float value, inverse;
};

Speed refined(Vec v) {
    const auto q = v[0] * v[0] + v[1] * v[1];
    if (q < std::numeric_limits<float>::min())
        return {};
    const auto r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(q)));
    const auto product = q * r;
    const auto error = product * r - 3.0f;
    return {(-0.5f * product) * error, (-0.5f * r) * error};
}

void append_yaw(Image o, float angle, float change, std::byte marked) {
    const auto cursor = get(o, 0xD8);
    const auto at = 0xE0 + (cursor & 255) * 12;
    require_size(o, at, 9);
    write(o, at, angle);
    write(o, at + 4, change);
    o[at + 8] = marked;
    const auto size = get(o, 0xDC);
    if (size < 256)
        put(o, 0xDC, size + 1);
    put(o, 0xD8, cursor + 1);
}

void initial_durations(Image o, View current, Older older, Index limit) {
    Word count = 0;
    if (older.empty()) {
        put(o, 0xCE0, 2);
        count = 1;
    } else {
        if (limit < 1)
            throw std::invalid_argument("invalid history duration limit");
        const auto append = [&](View row) {
            const auto ticks = std::clamp(integer(row, 0x40), 1, limit);
            put(o, 0xCE0 + 4 * count++, static_cast<Word>(ticks));
        };
        for (const auto row : older) {
            require_size(row, 0, 12);
            if (set(row, 0) || row[0xB] != current[0xB])
                break;
            if (set(row, 4))
                continue;
            append(row);
            if (count == 10)
                break;
        }
        append(current);
    }
    put(o, 0xD0C, count);
    put(o, 0xD18, get(o, 0xCE0));
}

// 4133A0F6..4133A524. Compare the changes in the two runs, then play
// the following absolute angles relative to the same historical anchor.
Word match_turns(Image o, View current) {
    const auto count = get(o, 0xDC);
    if (count > 256)
        throw std::out_of_range("oversized resolver yaw ring");
    const auto cursor = get(o, 0xD8);
    const auto at = [&](Word i) { return 0xE0 + ((cursor - 1 - i) & 255) * 12; };
    const auto valid = [&](Word i) { return number(o, at(i)) != boundary; };
    if (count < 4 || !valid(0))
        return 0;
    Word best = 0, samples = 0;
    float error = 0;
    for (Word gap = 1; gap < count; ++gap) {
        if (gap < samples || !valid(gap) || o[at(gap) + 8] != current[4])
            continue;
        Word matches = 0;
        float cost = 0;
        for (; matches < 8 && matches < count - gap; ++matches) {
            const auto past = gap + matches;
            if (!valid(past) || set(o, at(past) + 8) || !valid(matches))
                break;
            const auto d = std::fabs(delta(number(o, at(past) + 4), number(o, at(matches) + 4)));
            if (d > 6)
                break;
            cost += d;
        }
        if (matches < 2)
            continue;
        if (matches > best) {
            if (best && cost - error > 15)
                continue;
        } else if ((matches == best && best >= 3) || cost >= error)
            continue;

        Word following = 0;
        while (following < std::min(gap, 16u)) {
            const auto i = gap - 1 - following;
            if (!valid(i) || set(o, at(i) + 8))
                break;
            ++following;
        }
        if (following < 2 || following + 1 < samples)
            continue;
        samples = following;
        best = matches;
        error = cost;
        for (Word i = 0; i < samples; ++i) {
            write(o, 0xD1C + i * 4, delta(number(o, at(gap - 1 - i)), number(o, at(gap))));
        }
        if (best == 8 || error <= 0.5f)
            break;
    }
    return samples;
}

void initial_angles(Image o, Image current, Older older) {
    Word count = older.empty() ? 0u : match_turns(o, current);
    if (count) {
        mark(o, 0xD64, true);
        write(o, 0xD68, normalize(number(o, 0xD1C) + number(current, 0x2C)));
    } else {
        for (std::size_t i = 0; i < older.size() && count < 2; ++i) {
            if ((i & 1u) != count || set(older[i], 4))
                continue;
            put(o, 0xD1C + count++ * 4, get(older[i], 0x2C));
        }
        if (!count || (count == 1 && !set(current, 4)))
            put(o, 0xD1C + count++ * 4, get(current, 0x2C));
        if (count == 2 && !set(current, 4) &&
            std::fabs(delta(number(o, 0xD1C), number(o, 0xD20))) < 5) {
            put(o, 0xD1C, get(current, 0x2C));
            count = 1;
        }
        put(o, 0xD68, get(o, 0xD1C));
    }
    put(o, 0xD5C, count);
    put(o, 0xD6C, get(current, 0x28));
    std::array<float, 3> pitches{number(current, 0x28)};
    Word n = 1;
    for (const auto row : older) {
        const auto pitch = number(row, 0x28);
        bool accept = true;
        for (Word i = 0; i < n; ++i)
            if (std::fabs(pitch - pitches[i]) > 1)
                accept = false;
        if (accept)
            pitches[n++] = pitch;
        if (n == 3)
            break;
    }
    float best = boundary;
    for (Word i = 0; n > 1 && i < n; ++i) {
        float sum = 0;
        for (Word j = 0; j < n; ++j)
            sum += std::fabs(pitches[i] - pitches[j]);
        if (sum < best) {
            best = sum;
            write(current, 0x28, pitches[i]);
        }
    }
}

float acceleration_scale(const Physics& p, bool ducking) {
    float scale = 1;
    if (p.weapon_speed && p.scale_weapon) {
        const auto cap = *p.weapon_speed;
        if (!ducking || (p.zoomed_multi && 0.52f * cap < 110))
            scale = std::min(0.004f * cap, 1.0f);
    }
    return ducking ? std::min(scale, 0.34f) : scale;
}

// 413515B0 with the command buttons reachable from 41349AA0.
float initial_forward(View current, View prev, Word buttons, const Env& env) {
    if (!(get(current, 0x38) & 1))
        return 0;
    const auto velocity = read_vec(current, 0x1C);
    if (prev.empty())
        return horizontal(velocity);
    if (number(current, 0x6C) < number(current, 0x4C))
        return 0;
    const auto prior = read_vec(prev, 0x1C);
    const auto speed = refined(velocity).value, old = refined(prior).value;
    const float threshold = 320 * env.interval;
    if (std::fabs(speed - old) < threshold)
        return speed;
    const auto& p = *env.physics;
    Vec remaining{};
    if (old > 0.1f) {
        const auto duration = std::clamp(integer(current, 0x40), 1, env.tick_rate / 4);
        const auto loss = env.interval * float(duration) * std::max(p.stop_speed, old) * p.friction;
        const auto after = std::max(0.0f, old - loss);
        if (after > 0.1f)
            remaining = multiply(prior, after / old);
    }
    if (std::fabs(speed - horizontal(remaining)) <= threshold)
        return 0;
    // 41338940 uses two normalized vectors and the signed speed difference.
    const auto cap = p.weapon_speed.value_or(250);
    const auto residual = add(velocity, multiply(remaining, -1));
    const auto room = cap - dot(unit(velocity), unit(residual));
    const bool ducking = (buttons & 4) || (get(current, 0x38) & 2) || number(current, 0x5C) > 0;
    const float budget = p.ground_accel * (acceleration_scale(p, ducking) * std::max(cap, 250.0f));
    const float limit = room > 0 ? std::min(room, budget * env.interval) : 0;
    return speed - old < limit * 0.95f ? speed : cap;
}

} // namespace

void seed_resolver_movement_ordinary(Image m, View o, View current, Word start_tick, const Env& env) {
    if (!env.physics || !(env.interval > 0))
        throw std::invalid_argument("missing resolver movement inputs");
    const auto& p = *env.physics;
    // 41468BA0. Only fields reached from the later movement calls are live.
    require_size(m, 0, 0x110);
    write_vec(m, 0, read_vec(current, 0x10));
    write_vec(m, 0xC, p.mins);
    write_vec(m, 0x18, p.maxs);
    write_vec(m, 0x24, read_vec(current, 0x1C));
    write_vec(m, 0x30, {});
    mark(m, 0x3C, p.unlimited_jump);
    mark(m, 0x3D, p.scale_weapon);
    const std::array properties{0.0f,           p.gravity,   p.jump_impulse, p.step_height, p.recovery,
                                p.land_cost,    p.jump_cost, p.stamina_max,  p.stop_speed,  p.friction,
                                p.ground_accel, p.air_accel, p.air_cap};
    store(m, 0x40, properties.data(), sizeof(properties));
    put(m, 0x74, start_tick);
    put(m, 0x78, get(current, 0x38));
    write(m, 0x7C, (p.gravity * 0.5f) * env.interval);
    write(m, 0x80, p.max_speed);
    put(m, 0x84, 0);
    put(m, 0x88, 0);
    const std::array state{p.modifier, p.duck_speed, p.duck, p.eye_height, p.stamina, 1.0f};
    store(m, 0x8C, state.data(), sizeof(state));
    write(m, 0xD0, 1);
    // 41B7FCA0 called by 41468CBA. Only the actor token is refreshed
    // by later movement calls.
    put(m, 0xF8, 0x4206D2C4u);
    put(m, 0xFC, get(o, 0));
    put(m, 0x100, 8);
    put(m, 0x104, 0);
    put(m, 0x108, get(o, 0));
    put(m, 0x10C, get(o, 4));
}

namespace {
void initial_movement(Image o, View current, View prev, const Env& env) {
    if (!env.physics || env.tick_rate < 4 || env.interval <= 0)
        throw std::invalid_argument("missing resolver history movement inputs");
    const auto flags = get(current, 0x38);
    const auto duck = number(current, 0x5C);
    const bool jump = !prev.empty() && !set(current, 0) &&
                      (!(flags & 1) || (!(get(prev, 0x38) & 1) && !set(current, 0xA)));
    const bool crouch = !set(o, 0x39) && !prev.empty() && duck > 0 && duck >= number(prev, 0x5C);
    mark(o, 0xD70, jump);
    o[0xD71] = o[0x39];
    mark(o, 0xD72, crouch);
    const auto velocity = read_vec(current, 0x1C);
    seed_resolver_movement_ordinary(o.subspan(body, 0x110), o, current, 0, env);

    Word buttons = (jump ? 2u : 0u) | (crouch ? 4u : 0u);
    if (set(current, 7) || get(current, 0x34) == 1)
        buttons |= 0x40000;
    put(o, 0xDA8, buttons);
    write(o, 0xD88, heading(velocity));
    write(o, 0xD9C, initial_forward(current, prev, buttons, env));
    if (!prev.empty()) {
        auto dv = add(velocity, multiply(read_vec(prev, 0x1C), -1));
        dv[2] = 0;
        write(o, 0xEFC, heading(unit(dv)));
    }
    put(o, 0xF00, get(o, 0xD88));
    mark(o, 0xD77, !(flags & 1));
    put(o, 0xEEC, 0);
    put(o, 0xEF0, get(o, 0xB4));
    put(o, 0xEF4, get(o, 0xB8));
    put(o, 0xEF8, get(current, 0x90));
}

// 41343532. Read flags before the step, then pack the updated flags after it.
void steer(Image o) {
    const bool ground = (get(o, body + 0x78) & 1) != 0;
    if (set(o, 0xD71)) {
        if (!ground)
            mark(o, 0xD71, false);
        else {
            const auto buttons = get(o, 0xDA8);
            const bool early = integer(o, 0xD14) < integer(o, 0xD18) / 2;
            put(o, 0xDA8, early ? buttons & ~4u : buttons | 4u);
        }
    }
    const bool airborne = set(o, 0xD73);
    if (ground) {
        put(o, 0xD88, get(o, 0xF00));
        if (set(o, 0xD77))
            write(o, 0xD9C, 450);
        else if (airborne)
            put(o, 0xD9C, get(o, 0xEEC));
        if (airborne)
            put(o, 0xDA0, 0);
        return;
    }
    if (!airborne)
        put(o, 0xEEC, get(o, 0xD9C));
    put(o, 0xD9C, 0);
    const auto speed = refined(read_vec(o, body + 0x24));
    const auto limit = speed.value > 0 ? std::min(speed.inverse * 845.5f, 90.0f) : 90.0f;
    const auto turn = number(o, 0xEFC);
    if (std::fabs(turn) > limit && std::fabs(turn) < 30) {
        write(o, 0xDA0, turn > 0 ? -450.0f : 450.0f);
    } else {
        const auto sign = set(o, 0xD76) ? 1.0f : -1.0f;
        write(o, 0xD88, number(o, 0xD88) + sign * limit);
        write(o, 0xDA0, sign * 450);
        o[0xD76] ^= std::byte{1};
    }
    mark(o, 0xD73, true);
}

struct Motion {
    Vec origin, velocity;
};

// Hull calls from 4146B2E0. The virtual call consumes the already selected
// actor, mask and hull. It supplies world contact data only.
class Hull {
    Image m;
    const Env& env;

    ResolverHullHit sweep(Word site, Vec start, Vec end) const {
        if (!env.world)
            throw std::invalid_argument("missing resolver history world");
        ResolverHullSweep q{site, get(m, 0xFC), start, end, read_vec(m, 0xC), read_vec(m, 0x18)};
        q.collision_group = get(m, 0x100);
        for (Word i = 0; i < 3; ++i) {
            q.delta[i] = end[i] - start[i];
            q.extents[i] = (q.maxs[i] - q.mins[i]) * 0.5f;
            const auto offset = (q.maxs[i] + q.mins[i]) * 0.5f;
            q.center[i] = start[i] + offset;
            q.start_offset[i] = -offset;
        }
        const auto square = [](Vec v) { return (v[2] * v[2] + v[0] * v[0]) + v[1] * v[1]; };
        q.ray = static_cast<double>(square(q.extents)) < 1e-6;
        q.swept = square(q.delta) != 0;
        return env.world->sweep_virtual14(q);
    }

    static bool solid(const ResolverHullHit& h) { return h.start_solid || h.all_solid; }

public:
    Hull(Image state, const Env& e) : m(state), env(e) {}

    std::optional<ResolverHullHit> support(Word site, Vec origin) const {
        auto h = sweep(site, origin, vertical(origin, -2));
        if ((h.fraction < 1 || solid(h)) && h.normal[2] >= number(m, 0x40))
            return h;
        return {};
    }

    float material(const ResolverHullHit& h) const {
        return std::min(1.0f, env.world->friction_virtual10(h.surface) * 1.25f);
    }

    Motion slide(Motion move, std::array<Word, 3> sites) {
        auto& [pos, velocity] = move;
        if (length(velocity) == 0)
            return move;
        float dt = env.interval;
        for (auto site : sites) {
            const auto h = sweep(site, pos, add(pos, multiply(velocity, dt)));
            pos = h.end;
            if (h.fraction == 1 || site == sites.back())
                break;
            mark(m, 0x8A, true);
            velocity = add(velocity, multiply(h.normal, -dot(velocity, h.normal)));
            const auto residue = dot(velocity, h.normal);
            if (residue < 0)
                velocity = add(velocity, multiply(h.normal, -residue));
            // Both clips scale the original interval.
            dt = (1 - h.fraction) * env.interval;
        }
        return move;
    }

    Motion walk(Motion move) {
        const auto [start, velocity] = move;
        const auto h = sweep(0x4146CBAA, start, add(start, multiply(velocity, env.interval)));
        const auto step = number(m, 0x4C), limit = number(m, 0x40);
        const bool blocked = h.fraction != 1;
        if (!blocked)
            move.origin = h.end;
        else {
            const auto flat = slide(move, {0x4146CE4A, 0x4146CF63, 0x4146D075});
            const auto rise = sweep(0x4146D167, start, vertical(vertical(start, 1.0f / 32), step));
            if (!solid(rise))
                move.origin = rise.end;
            move = slide(move, {0x4146D257, 0x4146D376, 0x4146D48E});
            const auto down = vertical(vertical(move.origin, -1.0f / 32), -step);
            const auto fall = sweep(0x4146D4F8, move.origin, down);
            if (!solid(fall))
                move.origin = fall.end;
            const auto distance = [&](Vec point) {
                const auto x = point[0] - start[0], y = point[1] - start[1];
                return x * x + y * y;
            };
            if (fall.normal[2] < limit || distance(flat.origin) > distance(move.origin))
                move = flat;
            else
                move.velocity[2] = flat.velocity[2];
        }
        const auto pos = move.origin;
        const auto up = sweep(blocked ? 0x4146D671 : 0x4146CC7A, pos, vertical(pos, 2));
        const auto hit = sweep(blocked ? 0x4146D6B5 : 0x4146CCC7, up.end, vertical(pos, -step));
        if (hit.fraction > 0 && hit.fraction < 1 && !hit.start_solid && hit.normal[2] >= limit &&
            std::fabs(pos[2] - hit.end[2]) > 1.0f / 64)
            move.origin = hit.end;
        return move;
    }
};

float stamina_scale(float value) {
    return std::clamp(1.0f - 0.01f * value, 0.0f, 1.0f);
}

// 4146B8CC..4146BC97. Duck changes also affect the origin while airborne.
bool adjust_duck(Image m, Motion& move, Word& flags, bool press, float dt) {
    const auto old_speed = number(m, 0x90);
    const auto approach = 3 * dt;
    const float speed =
        std::fabs(8 - old_speed) <= approach ? 8 : old_speed + std::copysign(approach, 8 - old_speed);
    write(m, 0x90, speed);
    const bool slow = set(m, 0x88), ground = (flags & 1) != 0;
    auto d = number(m, 0x94);
    const bool changing = press ? d < 1 : d > 0;
    const auto height = [&] { return (d * d * 18.0f) * (d + d - 3.0f) + 64; };
    if (press && changing) {
        const auto rate = slow ? 0.320000022649765f : 0.8f;
        d = std::min(d + rate * speed * dt, 1.0f);
        if ((d >= 1 || !ground) && !(flags & 2)) {
            d = 1;
            write(m, 0x98, 46);
            flags |= 6;
            if (!ground)
                move.origin[2] += 9;
        } else {
            if (d < 1 && ground)
                write(m, 0x98, height());
            if (d >= 0.1f)
                flags |= 4;
        }
    } else if (changing) {
        const float rate = std::max(speed, 1.5f) * (slow ? 0.4f : 1.0f);
        d = std::max(0.0f, d - rate * dt);
        if (d == 0 || !ground) {
            if (!ground)
                move.origin[2] -= 9;
            d = 0;
            write(m, 0x98, 64);
        } else
            write(m, 0x98, height());
        if (d <= 0.75f)
            flags &= ~6u;
    }
    if (!d)
        flags &= ~4u;
    write(m, 0x94, d);
    return changing || press || (flags & 2);
}

Vec desired_velocity(Image m, Motion& move, View command, Word& flags, float dt) {
    float maximum = number(m, 0x80);
    if (flags & 1)
        maximum *= number(m, 0x8C);
    const auto stamina = number(m, 0x9C);
    if (stamina > 0) {
        const auto scale = stamina_scale(stamina);
        maximum *= scale * scale;
        write(m, 0x9C, std::max(0.0f, stamina - number(m, 0x50) * dt));
    }
    auto axes = read_vec(command, 0x24);
    const auto square = dot(axes, axes);
    if (square > maximum * maximum) {
        const auto r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
        axes = multiply(axes, (maximum * (-0.5f * r)) * ((square * r) * r - 3));
    }
    const bool duck = (get(command, 0x30) & 4) != 0;
    const auto scaled = adjust_duck(m, move, flags, duck, dt);
    mark(m, 0x89, scaled);
    if (scaled) {
        const float factor = 1 - number(m, 0x94) * 0.6599999666213989f;
        axes = multiply(axes, factor);
        maximum *= factor;
    }
    write_vec(m, 0x30, axes);
    write(m, 0x84, maximum);
    // Seeded commands have zero pitch and roll, so the two horizontal
    // vectors at 41574070 need no extra flattening.
    const double radians = number(command, 0x10) * std::bit_cast<float>(0x3C8EFA35u);
    const float c = float(std::cos(radians)), s = float(std::sin(radians));
    return {c * axes[0] + s * axes[1], s * axes[0] - c * axes[1], 0};
}

void jump(Image m, Vec& v, Word& flags, const Physics& p) {
    const float limit = 1.1f * p.actor_jump_speed;
    if (!set(m, 0x3C) && limit > 0 && length(v) > limit)
        v = multiply(v, limit / length(v));
    flags &= ~1u;
    const float old = v[2], stamina = number(m, 0x9C);
    v[2] = ((flags & 6) ? -0.0f : old) + number(m, 0x48);
    if (stamina > 0)
        v[2] *= stamina_scale(stamina);
    v[2] -= number(m, 0x7C);
    const auto cost = (v[2] - old) * number(m, 0x58);
    write(m, 0x9C, std::clamp(stamina + cost, 0.0f, number(m, 0x5C)));
}

Vec accelerate(View m, Vec velocity, Vec wish, bool ground, bool ducking, const Env& env) {
    const auto dt = env.interval, maximum = number(m, 0x84);
    if (ground) {
        velocity[2] = 0;
        const float speed = horizontal(velocity);
        if (speed > 0.1f) {
            const auto loss = std::max(speed, number(m, 0x60)) * number(m, 0x64) * dt;
            velocity = multiply(velocity, std::max(0.0f, speed - loss) / speed);
        } else
            velocity = {};
    }
    const auto magnitude = horizontal(wish);
    const auto denominator = ground ? std::max(1.0f, magnitude) : magnitude > 0 ? magnitude : 1.0f;
    const auto direction = multiply(wish, 1.0f / denominator);
    const auto wanted = std::min(magnitude, maximum);
    const auto room = (ground ? wanted : std::min(number(m, 0x70), wanted)) - dot(velocity, direction);
    if (room > 0) {
        const auto rate = ground ? acceleration_scale(*env.physics, ducking) *
                                       std::max(250.0f, wanted) * number(m, 0x68)
                                 : wanted * number(m, 0x6C);
        const auto gain = std::min(room, rate * dt * number(m, 0xA0));
        velocity = add(velocity, multiply(direction, gain));
    }
    if (ground) {
        const auto speed = horizontal(velocity);
        if (speed > maximum)
            velocity = multiply(velocity, maximum / speed);
        if (horizontal(velocity) < 1)
            return {};
    }
    return velocity;
}

} // namespace

// 4146B2E0 on a stable remote player with the generated button set.
// The first floor probe and a later landing sample materials independently.
void step_resolver_movement_ordinary(Image m, View command, const Env& env) {
    if (!env.physics)
        throw std::invalid_argument("missing resolver movement properties");
    if (!get(m, 0x108))
        return;
    Hull hull(m, env);
    auto flags = get(m, 0x78);
    const bool was_ground = (flags & 1) != 0;
    Motion move{read_vec(m, 0), read_vec(m, 0x24)};
    const auto incoming = move.velocity[2];
    const auto surface = [](float z) { return z > 0 && z <= 140 ? 0.25f : 1.0f; };
    put(m, 0xFC, get(m, 0x108));
    if (!set(m, 0x8B)) {
        mark(m, 0x8B, true);
        const auto floor = was_ground ? hull.support(0x4146B723, move.origin) : std::nullopt;
        write(m, 0xA0, floor ? hull.material(*floor) : was_ground ? 1.0f : surface(incoming));
    }
    const auto wish = desired_velocity(m, move, command, flags, env.interval);
    const auto buttons = get(command, 0x30);
    move.velocity[2] -= number(m, 0x7C);
    if ((buttons & 2) && (flags & 1))
        jump(m, move.velocity, flags, *env.physics);
    const bool ground = (flags & 1) != 0;
    const bool ducking = (buttons & 4) || (flags & 2) || number(m, 0x94) > 0;
    move.velocity = accelerate(m, move.velocity, wish, ground, ducking, env);
    if (!ground)
        move = hull.slide(move, {0x4146BF6B, 0x4146C084, 0x4146C196});
    else if (horizontal(move.velocity) >= 1)
        move = hull.walk(move);

    if (const auto floor = hull.support(0x4146CA12, move.origin)) {
        if (!was_ground) {
            write(m, 0xA0, hull.material(*floor));
            const float stamina = number(m, 0x9C) - incoming * number(m, 0x54);
            write(m, 0x9C, std::clamp(stamina, 0.0f, number(m, 0x5C)));
        }
        flags |= 1;
        move.velocity[2] = 0;
        const auto modifier = number(m, 0x8C);
        if (modifier < 1)
            write(m, 0x8C, std::clamp(modifier + env.interval * 0.4f, 0.0f, 1.0f));
    } else {
        flags &= ~1u;
        if (move.velocity[2] > 0 && move.velocity[2] <= 140)
            write(m, 0xA0, 0.25f);
        move.velocity[2] -= number(m, 0x7C);
    }
    put(m, 0x74, get(m, 0x74) + 1);
    put(m, 0x78, flags);
    write_vec(m, 0, move.origin);
    write_vec(m, 0x24, move.velocity);
}

namespace {
// Both loops use the current yaw for the row that ends a span. Advance
// the two independent counters only for the next row.
bool advance(Image o) {
    put(o, 0xD14, get(o, 0xD14) + 1);
    if (integer(o, 0xD14) < integer(o, 0xD18))
        return false;
    const auto count = get(o, 0xD0C), n = get(o, 0xD5C);
    if (!count || count > 11 || !n || n > 16)
        throw std::invalid_argument("invalid history cycle");
    put(o, 0xD14, 0);
    const auto group = get(o, 0xD10) + 1;
    put(o, 0xD10, group);
    put(o, 0xD18, get(o, 0xCE0 + 4 * (group % count)));
    const auto yaw = get(o, 0xD60) + 1;
    put(o, 0xD60, yaw);
    const auto angle = number(o, 0xD1C + 4 * (yaw % n));
    write(o, 0xD68, set(o, 0xD64) ? normalize(angle + number(o, seed + 0x28)) : angle);
    return true;
}

void moving_row(Image o, Image row, float& time, const Env& env) {
    steer(o);
    auto m = o.subspan(body, 0x110);
    step_resolver_movement_ordinary(m, o.subspan(0xD78, 0x64), env);
    time += env.interval;
    const auto flags = get(m, 0x78);
    const float h = (flags & 2) ? 54.0f : 72.0f;
    const float previous = number(o, 0xEF8);
    if (previous < h || previous > h) {
        write(o, 0xEF0, time);
        write(o, 0xEF4, previous + number(m, 8));
        write(o, 0xEF8, h);
    }
    mark(row, 0, (flags & 1) != 0);
    store(row, 4, m.data(), 12);
    store(row, 0x10, m.data() + 0x24, 12);
    write(row, 0x1C, time);
    put(row, 0x20, get(o, 0xEF8));
    put(row, 0x24, get(m, 0x98));
    store(row, 0x28, o.data() + 0xD68, 8);
    store(row, 0x30, o.data() + 0xEF0, 8);
    mark(row, 1, advance(o));
}

// 4135F454..4135F494 restarts from interval zero even when extending
// an existing vector. A full cycle can be consumed in one division.
Index complete_spans(View o, Index distance) {
    const auto count = get(o, 0xD0C);
    if (!count || count > 11)
        throw std::invalid_argument("invalid resolver span count");
    std::array<Index, 11> durations{};
    std::int64_t period = 0;
    for (Word i = 0; i < count; ++i) {
        durations[i] = std::max(1, integer(o, 0xCE0 + i * 4));
        period += durations[i];
    }
    if (period <= 0)
        throw std::invalid_argument("empty resolver period");
    auto left = distance % period;
    for (Word i = 0; i < count && left >= durations[i]; ++i)
        left -= durations[i];
    return distance - static_cast<Index>(left);
}
} // namespace

View ResolverHistoryRows::populated() const {
    const auto base = get(owner, 0xF3C);
    const auto size = get(owner, 0xF40) - base;
    const auto capacity = get(owner, 0xF44) - base;
    if (size % width || capacity % width || size > capacity || capacity > storage.size())
        throw std::out_of_range("invalid resolver history vector");
    return storage.first(size);
}

void append_resolver_yaw_boundary_ordinary(Image owner) {
    append_yaw(owner, boundary, boundary, std::byte{});
}

float set_resolver_record_view_ordinary(Image current) {
    const auto duck = number(current, 0x5C);
    const float view = std::clamp((duck * 36.0f - 54.0f) * (duck * duck) + 64.0f, 46.0f, 64.0f);
    write(current, 0x94, view);
    return view;
}

void record_resolver_history_pair_ordinary(Image o, Image current, View prev, float interval,
                                           bool update_mark) {
    // 41357A8A..41357C31, positive pattern writer and changed hull.
    require_size(current, 0, 0x94);
    require_size(prev, 0, 0x94);
    const auto duck = number(current, 0x5C);
    if (integer(current, 0x40) >= 5 && duck > 0 && duck < 1 && number(current, 0x60) >= 8 &&
        (get(current, 0x38) & 1)) {
        mark(o, 0x39, true);
        mark(current, 0xB, true);
    }
    for (Word at = 0x7C; at <= 0x90; at += 4) {
        if (number(current, at) == number(prev, at))
            continue;
        write(o, 0xB4, number(o, 0x20) + interval);
        write(o, 0xB8, number(prev, 0x90) + number(current, 0x18));
        break;
    }
    put(current, 0x74, get(o, 0xB4));
    put(current, 0x78, get(o, 0xB8));
    if (update_mark) {
        const auto stamp = number(current, 0x54);
        mark(current, 4, number(o, 0x20) < stamp && stamp <= number(current, 0x4C));
    }
    const auto yaw = number(current, 0x2C);
    append_yaw(o, yaw, delta(yaw, number(prev, 0x2C)), current[4]);
}

void seed_resolver_history_ordinary(Image o, Image current, Older older, const Env& env,
                                    bool skip_worker) {
    if (skip_worker)
        return;
    require_size(o, 0, 0xF48);
    require_size(current, 0, 0x98);
    put(o, 0xF40, get(o, 0xF3C));
    put(o, 0xD5C, 0);
    put(o, 0xD60, 0);
    mark(o, 0xD64, false);
    std::memset(o.data() + 0xD0C, 0, 16);
    std::memset(o.data() + 0xD70, 0, 8);
    std::memset(o.data() + 0xEFC, 0, 8);
    std::memset(o.data() + 0xD7C, 0, 0x45);
    std::memset(o.data() + 0xDC4, 0, 0x18);
    initial_durations(o, current, older, env.duration_limit);
    initial_angles(o, current, older);

    const bool ground = (get(current, 0x38) & 1) != 0;
    mark(o, 0xD75, ground);
    mark(o, seed, ground);
    mark(o, seed + 1, false);
    store(o, seed + 4, current.data() + 0x10, 0x18);
    put(o, seed + 0x1C, get(current, 0x4C));
    store(o, seed + 0x20, current.data() + 0x90, 8);
    put(o, seed + 0x28, get(current, 0x2C));
    put(o, seed + 0x2C, get(current, 0x28));
    store(o, seed + 0x30, o.data() + 0xB4, 8);
    const auto duck = number(current, 0x5C);
    if (length(read_vec(current, 0x1C)) <= 1 && (duck == 0 || duck == 1)) {
        mark(o, 0xD74, true);
        return;
    }
    initial_movement(o, current, older.empty() ? View{} : older[0], env);
}

void expand_resolver_history_ordinary(ResolverHistoryRows rows, Index desired, const Env& env) {
    auto o = rows.owner;
    const auto old = rows.populated();
    const auto limit = std::bit_cast<Index>(static_cast<Word>(env.tick_rate) * 5u);
    const auto target = std::min(desired, limit);
    if (target <= static_cast<Index>(old.size() / width))
        return;
    if (env.interval <= 0)
        throw std::invalid_argument("invalid resolver row interval");
    const auto n = static_cast<Word>(target);
    const auto base = get(o, 0xF3C);
    const auto capacity = (get(o, 0xF44) - base) / width;
    if (n > capacity) {
        const auto grown = std::max(n, capacity + capacity / 2);
        if (grown >= 0x4924924 || grown > rows.storage.size() / width)
            throw std::out_of_range("insufficient resolver history storage");
        put(o, 0xF44, base + width * grown);
    }
    float time = old.empty() ? number(o, seed + 0x1C)
                             : number(old, static_cast<Word>(old.size()) - width + 0x1C);
    std::memset(rows.storage.data() + old.size(), 0, n * width - old.size());
    put(o, 0xF40, base + n * width);

    const bool stationary = set(o, 0xD74);
    // 4134335C sets AH, and 413433D1 goes directly to 4134335E on a
    // short phase. This byte persists only within one static expansion.
    auto validity = o[seed + 1];
    for (std::size_t at = old.size(); at < n * width; at += width) {
        auto row = rows.storage.subspan(at, width);
        if (!stationary) {
            moving_row(o, row, time, env);
            continue;
        }
        time += env.interval;
        row[0] = o[seed];
        store(row, 4, o.data() + seed + 4, 0x18);
        write(row, 0x1C, time);
        store(row, 0x20, o.data() + seed + 0x20, 8);
        put(row, 0x28, get(o, 0xD68));
        store(row, 0x2C, o.data() + seed + 0x2C, 12);
        if (advance(o))
            validity = std::byte{1};
        row[1] = validity;
    }
}

void request_resolver_history_ordinary(ResolverHistoryRows rows, Index distance, const Env& env) {
    auto o = rows.owner;
    put(o, 0xEE4, get(o, 0));
    if (distance <= 0 || integer(o, 0xD0C) <= 0)
        return;
    if (rows.populated().size() / width < static_cast<Word>(distance))
        expand_resolver_history_ordinary(rows, complete_spans(o, distance), env);
}

ResolverPreparationResult prepare_resolver_entry_with_rows_ordinary(Image entry,
                                                                    ResolverPreparationInputs inputs,
                                                                    ResolverHistoryRows rows,
                                                                    const Env& env) {
    if (inputs.context && !inputs.suppressed && get(entry, 0xB4) != 0x7FFFFFFFu &&
        get(entry, 0x3C) < 65 && inputs.actor.active) {
        auto& c = *inputs.context;
        c.owner = rows.owner;
        c.history = {};
        const auto target = std::max(std::bit_cast<Index>(c.base_tick + c.offset_ticks),
                                     std::bit_cast<Index>(c.floor_tick));
        const auto current = get(c.owner, 0x4C);
        if (integer(entry, 0xB4) != target || get(entry, 0xB8) != current) {
            const bool retain = c.index_override.value_or(c.local_index < integer(entry, 0x3C));
            const auto distance = std::bit_cast<Index>(static_cast<Word>(target) - current - !retain);
            if (distance >= 0)
                request_resolver_history_ordinary(rows, distance, env);
            if (distance > 0 && integer(c.owner, 0xD0C) > 0)
                c.history = rows.populated();
        }
    }
    return prepare_resolver_entry_ordinary(entry, inputs);
}

} // namespace fc
