#include "fc/resolver_animation.hpp"
#include "fc/resolver_trace.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <emmintrin.h>
#include <limits>
#include <stdexcept>
#include <string>

namespace fc {
namespace {
using namespace resolver_image;
using Vector = std::array<float, 3>;

float number(Word bits) {
    return std::bit_cast<float>(bits);
}

float scalar(View v, Word offset) {
    return number(get(v, offset));
}

void write(Image v, Word offset, float f) {
    put(v, offset, std::bit_cast<Word>(f));
}

std::byte byte(View v, Word offset) {
    require_size(v, offset, 1);
    return v[offset];
}

bool flag(View v, Word offset) {
    return byte(v, offset) != std::byte{};
}

void copy(Image out, Word to, View in, Word from, Word bytes) {
    require_size(in, from, bytes);
    store(out, to, in.data() + from, bytes);
}

Vector vector(View image, Word offset) {
    return {scalar(image, offset), scalar(image, offset + 4), scalar(image, offset + 8)};
}

void write_vector(Image out, Word offset, const Vector& v) {
    store(out, offset, v.data(), 12);
}

float squared(const Vector& v) {
    return (v[0] * v[0] + v[1] * v[1]) + v[2] * v[2];
}

Vector direction(Vector v) {
    const float reciprocal = 1.0f / (std::sqrt(squared(v)) + std::numeric_limits<float>::epsilon());
    for (auto& f : v)
        f *= reciprocal;
    return v;
}

// 444BC0 with nonnegative step size. Velocity and lean share this
// vector approach, including the epsilon in the normalization.
Vector approach_vector(Vector target, const Vector& current, float step) {
    const Vector delta{target[0] - current[0], target[1] - current[1], target[2] - current[2]};
    if (std::sqrt(squared(delta)) > step) {
        const auto dir = direction(delta);
        for (std::size_t i = 0; i < target.size(); ++i)
            target[i] = dir[i] * step + current[i];
    }
    return target;
}

float unit(float x) {
    return x < 0 ? 0 : (x < 1 ? x : 1);
}

float approach(float target, float current, float speed) {
    const float d = target - current;
    if (d > speed)
        return current + speed;
    if (d < -speed)
        return current - speed;
    return target;
}

// The client uses its own remainder, without the core's nonfinite fallback.
float wrap(float angle) {
    float r = std::fmod(angle, 360.0f);
    if (r > 180)
        r -= 360;
    if (r < -180)
        r += 360;
    return r;
}

float difference(float target, float current) {
    float r = std::fmod(target - current, 360.0f);
    if (target > current) {
        if (r >= 180)
            r -= 360;
    } else if (r <= -180)
        r += 360;
    return r;
}

float quantize(float angle) {
    const auto i = _mm_cvttss_si32(_mm_set_ss(angle * number(0x43360B61u)));
    return static_cast<float>(static_cast<std::uint16_t>(i)) * (360.0f / 65536.0f);
}

// Client 86DFB0 and the inline moving path at 443AF7. There is no final
// normalization after the short-angle approach.
float approach_angle(float target, float current, float step) {
    const float goal = quantize(target);
    const float from = quantize(current);
    float distance = goal - from;
    if (distance < -180)
        distance += 360;
    else if (distance > 180)
        distance -= 360;
    const float amount = std::fabs(step);
    if (distance > amount)
        return from + amount;
    if (distance < -amount)
        return from - amount;
    return goal;
}

// 443CE6 and 86A777 use the same mixed-width conversion.
float direction_yaw(float y, float x) {
    const float theta = std::atan2(y, x);
    auto degrees = static_cast<float>(static_cast<double>(theta * 180) * 0.3183098861837907);
    if (degrees < 0)
        degrees += 360;
    return degrees;
}

// 44419F..444210. The blend and the exponent each narrow before pow.
float movement_blend(float walk, float crouch, float duck, float delta, float previous) {
    const float blend = (crouch - walk) * duck + walk;
    const float exponent = std::log(0.18f) * number(0xBFB8AA65u);
    const float factor = std::pow(blend, exponent) + 0.1f;
    return factor * delta + previous;
}

// 440520 -> 86A800, up vector (0,0,1). Only yaw is read.
float lean_angle(const Vector& v) {
    const float h2 = v[0] * v[0] + v[1] * v[1];
    if (std::sqrt(h2) > .001f)
        return std::atan2(v[1], v[0]) * 57.29578f;
    const float y = 0.f * v[2] - v[1], x = v[0] - 0.f * v[2];
    const float d2 = y * y + std::numeric_limits<float>::epsilon() + x * x;
    const float estimate = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(d2)));
    const float inv = (3 - estimate * d2 * estimate) * estimate * .5f;
    return std::atan2(-(y * inv), x * inv) * 57.29578f;
}

class StudioAnimation;

// Client addresses in this file are RVAs in the x86 player module.
class Storage {
protected:
    ResolverAnimationImages& in;
    Image a, s, layers, globals;
    const ResolverAnimationOffsets& offset;
    StudioAnimation* studio;

    explicit Storage(ResolverAnimationImages& images, StudioAnimation* loaded)
        : in(images), a(in.actor), s(in.state), layers(in.layers), globals(in.globals),
          offset(in.offsets), studio(loaded) {}

    bool bound(Word binding);
    bool stale_pose(Word index) const;
    void set_sequence(Image actor, const ResolverStudioModel* model, Word index);

    static std::array<float, 24> parameters(View actor) {
        std::array<float, 24> pose;
        require_size(actor, 0x2778, sizeof(pose));
        std::memcpy(pose.data(), actor.data() + 0x2778, sizeof(pose));
        return pose;
    }

    // 43E3F0 receives an interior actor address. Both callers supply
    // durations in the accepted [0,.4] interval.
    void start_transition(Word base, float duration) {
        mark(a, base + 0x3416, true);
        write(a, base + 0x3418, duration);
        const auto now = scalar(globals, 0x10);
        write(a, base + 0x341C, now);
        write(a, base + 0x3420, now + duration);
    }

    // 1A4190 and 7DE760, after the studio descriptor cache has been primed.
    void channel(Word binding, float value) {
        if (!bound(binding))
            return;
        const Word index = get(s, binding + 4);
        if (std::bit_cast<std::int32_t>(index) < 0)
            return;
        // 7DE886 writes a zero factor for a stale descriptor. 1A41F4
        // still stores it in the actor's slot when the index is positive.
        if (index < 24 && stale_pose(index)) {
            put(a, 0x2778 + index * 4, 0);
            return;
        }
        if (index >= 24 || index >= in.descriptors.size())
            throw std::out_of_range("missing resolver pose descriptor");
        const auto& d = in.descriptors[index];
        if (d.loop != 0) {
            const float shift = d.loop - (d.end + d.start + d.loop) * 0.5f;
            value -= std::floor((shift + value) / d.loop) * d.loop;
        }
        float factor = (value - d.start) / (d.end - d.start);
        if (factor < 0)
            factor = 0;
        if (factor > 1)
            factor = 1;
        write(a, 0x2778 + index * 4, factor);
    }
};

class Animation : Storage {
    ResolverAnimationEffects& effects;
    void reset_sequence();
    void finish_layers();

    // 1EB1C0, 1EA790 and 1EA950 for an unparented actor. Only the
    // setters update the local fields. Interpolation stores directly
    // into the two origin properties without calling these setters.
    void matrix(const Vector& angles) {
        auto transform = resolver_client_angle_matrix_ordinary(angles);
        for (Word i = 0; i < 3; ++i)
            transform[i][3] = scalar(a, 0xA0 + i * 4);
        store(a, 0x444, transform.data(), sizeof(transform));
    }

    void set_origin(const Vector& origin) {
        Word flags = get(a, 0xE8);
        if (flags & 0x800u) {
            flags &= ~0x800u;
            put(a, 0xE8, flags);
            copy(a, 0xA0, a, 0xAC, 12);
            copy(a, 0xC4, a, 0xD0, 12);
            matrix(vector(a, 0xC4));
        }
        if (origin == vector(a, 0xA0))
            return;
        if (get(a, 0x64))
            put(a, 0xE8, flags | 0x8000u);
        write_vector(a, 0xA0, origin);
        for (Word i = 0; i < 3; ++i)
            write(a, 0x450 + i * 16, origin[i]);
        write_vector(a, 0xAC, origin);
    }

    void set_angles(const Vector& angles) {
        if (angles == vector(a, 0xC4))
            return;
        write_vector(a, 0xC4, angles);
        matrix(angles);
        write_vector(a, 0xD0, angles);
    }

    // 4438E8..443BC6. The two limits are state data, not fixed angles.
    void resolve_yaw(float dt, float speed) {
        const auto eye = scalar(s, 0x78);
        float yaw = scalar(s, 0x80);
        put(s, 0x84, get(s, 0x80));
        if (yaw < -360)
            yaw = -360;
        else if (!(yaw < 360))
            yaw = 360;
        const float delta = difference(eye, yaw);
        const float transition = scalar(s, 0x11C);
        float scale = (transition * -0.3f - number(0x3E4CCCCCu)) * unit(scalar(s, 0xF8)) + 1;
        const float duck = scalar(s, 0xA4);
        if (duck > 0)
            scale += duck * unit(scalar(s, 0xFC)) * (0.5f - scale);
        const float high = scalar(s, 0x338) * scale, low = scalar(s, 0x334) * scale;
        if (delta > high)
            yaw = eye - std::fabs(high);
        else if (delta < low)
            yaw = eye + std::fabs(low);
        yaw = wrap(yaw);
        if (speed > 0.1f || std::fabs(scalar(s, 0xF0)) > 100)
            yaw = approach_angle(eye, yaw, (transition * 20 + 30) * dt);
        else
            yaw = approach_angle(scalar(a, 0x9ADC), yaw, dt * 100);
        write(s, 0x80, yaw);
    }

    void move_direction(bool started) {
        // 443CB4..444255. The angle to the velocity vector is measured
        // relative to the newly resolved yaw, then relative to old movement.
        if (scalar(s, 0xEC) > 0) {
            const auto degrees = direction_yaw(-scalar(s, 0xCC), -scalar(s, 0xC8));
            write(s, 0x8C, wrap(difference(degrees, scalar(s, 0x80))));
        }
        const float goal = scalar(s, 0x8C);
        const float delta = wrap(difference(goal, scalar(s, 0x88)));
        write(s, 0x90, delta);
        const bool begin = started && scalar(s, 0x9C) <= 0;
        if (begin) {
            write(s, 0x88, goal);
            const Word sequence = get(layers, 0x168);
            if (sequence != 0xFFFFFFFFu) {
                constexpr std::array<float, 8> directions{180, 135, 90, 45, 0, -45, -90, -135};
                for (Word i = 0; i < directions.size(); ++i) {
                    if (std::fabs(difference(goal, directions[i])) <= 22.5f) {
                        write(s, 0x98, effects.sequence_start(sequence, i + 1, scalar(s, 0x98)));
                        break;
                    }
                }
            }
        } else if (scalar(layers, 0x1A8) >= 1) {
            write(s, 0x88, goal);
            return;
        }
        if (scalar(s, 0x124) >= 1 && !flag(s, 4) && std::fabs(delta) > (begin ? 45.0f : 100.0f) &&
            flag(s, 0x108) && scalar(a, 0x9B24) <= 0) {
            start_transition(0x9B20, .3f);
        }
        if (!begin) {
            const float walk = unit(scalar(s, 0xF8)), crouch = unit(scalar(s, 0xFC));
            write(s, 0x88, wrap(movement_blend(walk, crouch, scalar(s, 0xA4), delta, scalar(s, 0x88))));
        }
    }

    void pose_channels() {
        channel(0x1E0, scalar(s, 0x88));
        float yaw = difference(scalar(s, 0x78), scalar(s, 0x80));
        const float high = scalar(s, 0x338), low = scalar(s, 0x334);
        if (yaw >= 0 && high != 0)
            yaw = yaw / high * 58;
        else if (low != 0)
            yaw = yaw / low * -58;
        channel(0x1F8, yaw);
        const float pitch = difference(scalar(s, 0x7C), 0);
        channel(0x204, pitch > 0 ? pitch / scalar(s, 0x340) * 90 : pitch / scalar(s, 0x33C) * -90);
        channel(0x1BC, scalar(s, 0xF8));
        channel(0x21C, 1 - scalar(s, 0x124) * scalar(s, 0xA4));
    }

    // 443410 and vector approach 444BC0.
    void velocity(const ResolverAnimationStep& step) {
        const float dt = scalar(s, 0x74);
        Vector target = effects.estimate_velocity(step, in);
        if (squared(target) > number(0x47BE2001u)) {
            target = direction(target);
            for (float& x : target)
                x *= 312;
        }
        write(s, 0xF0, target[2]);
        target[2] = 0;
        mark(s, 0x1AD, squared(target) > squared(vector(s, 0x15C)));
        target = approach_vector(target, vector(s, 0xC8), dt * 2000);
        write_vector(s, 0xC8, target);
        write_vector(s, 0xD4, direction(target));
        const float speed = std::min(260.0f, std::sqrt(squared(target)));
        write(s, 0xEC, speed);
        if (speed > 0)
            copy(s, 0xE0, s, 0xD4, 12);
        const Word weapon = effects.weapon();
        put(s, 0x64, weapon);
        float limit = 260;
        if (weapon)
            limit = effects.weapon_speed(weapon) > 0.001f ? effects.weapon_speed(weapon) : 0.001f;
        write(s, 0xF4, unit(speed / limit));
        write(s, 0xFC, (number(0x403C3C3Cu) / limit) * speed);
        const float walk = (number(0x3FF62763u) / limit) * speed;
        write(s, 0xF8, walk);
        if (walk >= 1)
            write(s, 0x2A4, speed);
        else if (walk < 0.5f)
            write(s, 0x2A4, approach(80, scalar(s, 0x2A4), dt * 60));
        const bool started = speed > 0 && scalar(s, 0x100) <= 0;
        if (speed > 0) {
            put(s, 0x104, 0);
            write(s, 0x100, scalar(s, 0x100) + dt);
        } else {
            put(s, 0x100, 0);
            write(s, 0x104, scalar(s, 0x104) + dt);
        }
        resolve_yaw(dt, speed);
        if (scalar(layers, 0xC8) > 0) {
            const float rate = scalar(layers, 0xD0);
            if (!(std::fabs(rate) <= 0)) {
                float cycle = dt * rate + scalar(layers, 0xD4);
                if (cycle >= 1)
                    cycle = 0.999f;
                cycle -= static_cast<float>(_mm_cvttss_si32(_mm_set_ss(cycle)));
                if (cycle < 0)
                    cycle += 1;
                else if (cycle > 1)
                    cycle -= 1;
                write(layers, 0xD4, cycle);
            }
            weight(3);
        }
        move_direction(started);
        pose_channels();
    }

    void weight(Word layer) {
        const Word pos = layer * 0x38 + 0x20;
        const float delta = scalar(layers, pos + 4);
        if (!(std::fabs(delta) <= 0))
            write(layers, pos, unit(scalar(s, 0x74) * delta + scalar(layers, pos)));
    }

    // 3E7A80 -> 43E9E0. The admitted case is a nonlocal C_CSPlayer
    // with an existing animation state and stable studio bindings.
    void client_update(const ResolverAnimationStep& step) {
        if (!flag(a, 0x9B14) || flag(a, 0x3634))
            throw std::invalid_argument("expected an opponent using the current animation state");
        if (!get(s, 0x60) || (flag(a, 0x25F) && !flag(a, 0x9AE1)))
            return;
        const auto model = static_cast<std::int16_t>(get(a, 0x258));
        if (std::bit_cast<std::int32_t>(get(s, 0x50)) != model && !effects.cache_model(model))
            throw std::invalid_argument("resolver animation model cache is cold");
        if (model <= 0)
            return;
        const float pitch = wrap(scalar(a, 0x117D0) + scalar(a, 0x119EC));
        const float time = scalar(globals, 0x10);
        if (scalar(s, 0x6C) == time || get(s, 0x70) == get(globals, 4))
            return;
        in.invalidate_bones = false;
        const float dt = std::max(0.0f, time - scalar(s, 0x6C));
        write(s, 0x74, dt);
        write(s, 0x78, wrap(scalar(a, 0x117D4)));
        write(s, 0x7C, wrap(pitch));
        copy(s, 0xB0, a, 0xA0, 12);
        const Word weapon = effects.weapon();
        put(s, 0x64, weapon);
        if (weapon != get(s, 0x68) || flag(s, 4)) {
            put(a, 0xA30, 0);
            for (Word i = 0; i < 0x2D8; i += 0x38) {
                put(layers, i + 8, 0);
                put(layers, i + 0xC, 0xFFFFFFFFu);
                put(layers, i + 0x10, 0xFFFFFFFFu);
            }
        }
        const float duck = scalar(s, 0xA4);
        float target, rate;
        if (effects.legacy_duck()) {
            target = (get(a, 0x104) & 4) ? 1.0f : scalar(s, 0xA8);
            rate = target > duck ? 3.1f : 6.0f;
        } else {
            target = unit(scalar(a, 0x2FBC) + scalar(s, 0xA8));
            rate = 6;
        }
        write(s, 0xA4, unit(approach(target, duck, dt * rate)));
        reset_sequence();
        put(a, 0xA18, 0);
        if (scalar(a, 0xA14) != 0)
            put(a, 0xA14, 0);
        velocity(step);
        effects.advance_layers(step, in);
        if (scalar(layers, 0x218) > 0 && scalar(layers, 0x21C) < 0)
            weight(9);
        finish_layers();
        for (Word layer = 0; layer < 0x2D8; layer += 0x38)
            if (!get(layers, layer + 0x18))
                put(layers, layer + 0x20, 0);
        set_angles({0, scalar(s, 0x80), 0});
        put(s, 0x68, get(s, 0x64));
        copy(s, 0xBC, s, 0xB0, 12);
        mark(s, 4, false);
        put(s, 0x6C, get(globals, 0x10));
        in.invalidate_bones = true;
        put(s, 0x70, get(globals, 4));
    }

    // Both 41336428 and 41337184 clear the actor effect bit, install
    // the row time, and force a distinct previous frame before dispatch.
    void update(const ResolverAnimationStep& step, float time) {
        put(a, offset.effects, get(a, offset.effects) & ~0x1000u);
        write(globals, 0x10, time);
        write(globals, 0, time);
        const float interval = scalar(globals, 0x20);
        write(globals, 0x14, interval);
        write(globals, 8, interval);
        const Word frame = static_cast<Word>(_mm_cvttss_si32(_mm_set_ss(time / interval + 0.5f)));
        put(globals, 0x1C, frame);
        put(globals, 4, frame);
        put(globals, 0x24, 0);
        put(s, 0x70, frame - 1);
        const float old = scalar(s, 0x6C);
        if (!(time < old || time > old))
            write(s, 0x6C, time + interval);
        in.updating = true;
        const auto saved = byte(a, offset.update_enabled);
        mark(a, offset.update_enabled, true);
        client_update(step);
        a[offset.update_enabled] = saved;
        in.updating = false;
    }

    void prepare_state(Word model) {
        const auto record = in.previous.empty() ? View{in.current} : in.previous;
        put(s, 0x98, get(record, 0x22C));
        put(s, 0x9C, get(record, 0x220));
        put(s, 0x19C, get(record, 0x250));
        put(s, 0x190, get(record, 0x258));
        put(s, 0x198, get(record, 0x264));
        put(s, 0x180, get(record, 0x370));
        if (in.previous.empty()) {
            if (get(record, 0x38) & 1) {
                mark(s, 0x108, true);
                // SETB after UCOMISS 0, [record+1E8] includes unordered.
                mark(s, 0x109, !(scalar(record, 0x1E8) <= 0));
            }
            return;
        }
        copy(layers, 0, record, 0xB0, 0x2D8);
        for (Word i = 0; i < 0x2D8; i += 0x38) {
            put(layers, i + 0x18, get(in.current, i + 0xC8));
            put(layers, i + 0x30, get(in.owner, 0));
            put(layers, i + 8, model);
        }
    }

    void interpolate(Word mode) {
        const auto saved_byte = byte(a, offset.row_byte);
        const auto saved_scalar = get(a, offset.scalar);
        const auto saved_flags = get(a, offset.flags);
        const auto saved_origin = vector(a, offset.origin);
        const auto saved_copy = vector(a, offset.origin_copy);
        Word flags = (get(in.current, 0x38) & ~1u) | (get(in.previous, 0x38) & 1u);
        put(a, offset.flags, flags);
        const auto count = in.rows.size() / 0x28;
        for (std::size_t i = 0; i < count; ++i) {
            const auto row = in.rows.subspan(i * 0x28, 0x28);
            const bool last = i + 1 == count;
            if (last)
                put(in.owner, 0x84, get(s, 0x124));
            const ResolverStepContext ctx{last, in.saved_angles_blocked, scalar(globals, 0x20),
                                          in.stamp, in.target_count34};
            flags = get(a, offset.flags);
            const auto edits =
                apply_resolver_pose_step(mode, row, in.current, in.owner, flags, layers, ctx);
            put(a, offset.flags, flags);
            put(a, offset.value70, i ? get(in.current, 0x70) : get(in.previous, 0x70));
            copy(a, offset.angles, in.current, 0x28, 12);
            copy(a, offset.velocity, row, 0x18, 12);
            copy(a, offset.velocity_copy, row, 0x18, 12);
            put(a, offset.scalar, get(row, 8));
            copy(a, offset.origin, row, 0xC, 12);
            copy(a, offset.origin_copy, row, 0xC, 12);
            a[offset.row_byte] = byte(row, 0x24);
            if (edits.yaw)
                write(a, offset.angles + 4, *edits.yaw);
            if (edits.pitch)
                write(a, offset.angles, *edits.pitch);
            if (edits.animation_yaw)
                write(s, 0x80, *edits.animation_yaw);
            update({mode, i, true, last}, scalar(row, 4));
        }
        // 41336EF0. Velocities and +70 property are deliberately retained.
        write_vector(a, offset.origin, saved_origin);
        write_vector(a, offset.origin_copy, saved_copy);
        put(a, offset.flags, saved_flags);
        put(a, offset.scalar, saved_scalar);
        a[offset.row_byte] = saved_byte;
    }

    void run_pass(const ResolverPass& pass) {
        const bool multiple = !in.previous.empty() && in.rows.size() >= 0x50;
        const Word model = get(a, offset.model);
        constexpr std::array<Word, 7> cells{0x10, 0, 0x14, 8, 0x1C, 4, 0x24};
        std::array<Word, cells.size()> saved{};
        for (std::size_t i = 0; i < cells.size(); ++i)
            saved[i] = get(globals, cells[i]);
        effects.player_info({pass.mode, 0, multiple, !multiple});
        copy(a, offset.angles, in.current, 0x28, 12);
        prepare_state(model);
        if (multiple) {
            interpolate(pass.mode);
        } else {
            copy(a, offset.velocity, in.current, 0x1C, 12);
            copy(a, offset.velocity_copy, in.current, 0x1C, 12);
            if (pass.seed)
                write(s, 0x80, *pass.seed);
            put(in.owner, 0x84, get(s, 0x124));
            update({pass.mode, 0, false, true}, scalar(in.current, 0x4C));
        }
        put(a, offset.flags, get(in.current, 0x38));
        copy(a, offset.angles, in.current, 0x28, 12);
        for (std::size_t i = 0; i < cells.size(); ++i)
            put(globals, cells[i], saved[i]);
    }

    // Relevant projection of 4132CCE0. Yaw has a separate load from the
    // animation object after the state copy. The second pose is optional.
    ResolverPoseSnapshot capture() const {
        ResolverPoseSnapshot result{};
        std::memcpy(result.state80.data(), s.data() + 0x80, 20);
        result.yaw = scalar(s, 0x80);
        require_size(a, 0x2778, 96);
        std::memcpy(result.pose.data(), a.data() + 0x2778, 96);
        if (!in.linked_pose.empty()) {
            require_size(in.linked_pose, 0, 96);
            std::memcpy(result.pose.data() + 24, in.linked_pose.data(), 96);
        }
        return result;
    }

public:
    Animation(ResolverAnimationImages& images, ResolverAnimationEffects& bindings,
              StudioAnimation* loaded = nullptr)
        : Storage(images, loaded), effects(bindings) {}

    std::array<ResolverPoseSnapshot, 4> run(const ResolverPasses& passes) {
        if (passes.count != 3 && passes.count != 4)
            throw std::invalid_argument("expected three or four resolver animation passes");
        if (in.rows.size() % 0x28 != 0 ||
            in.rows.size() != get(in.owner, 0x1074) - get(in.owner, 0x1070))
            throw std::invalid_argument("invalid resolver animation row range");
        require_size(s, 0, 0x348);
        require_size(layers, 0, 0x2D8);
        require_size(in.current, 0xB0, 0x2D8);
        require_size(a, offset.row_byte, 1);
        // 4133D1B5, 4133D1EA (ordinary unparented actor).
        copy(a, offset.velocity, in.current, 0x1C, 12);
        set_origin(vector(in.current, 0x10));
        std::array<std::byte, 0x348> saved_state;
        std::array<std::byte, 0x2D8> saved_layers;
        std::memcpy(saved_state.data(), s.data(), saved_state.size());
        std::memcpy(saved_layers.data(), layers.data(), saved_layers.size());
        std::array<ResolverPoseSnapshot, 4> snapshots{};
        constexpr std::array<Word, 4> order{2, 1, 3, 0};
        for (std::size_t i = 0; i < passes.count; ++i) {
            const auto& pass = passes.order[i];
            const Word expected = i + 1 == passes.count ? 0u : order[i];
            if (pass.mode != expected)
                throw std::invalid_argument("invalid resolver animation pass order");
            store(s, 0x80, pass.state80.data(), 20);
            run_pass(pass);
            snapshots[pass.mode] = capture();
            if (pass.mode) {
                store(s, 0, saved_state.data(), saved_state.size());
                store(layers, 0, saved_layers.data(), saved_layers.size());
                if (pass.mode == 3)
                    mark(in.current, 3, true);
            }
        }
        // 4133E1A3 restores current +B0, not the pre-loop layer backup.
        copy(layers, 0, in.current, 0xB0, 0x2D8);
        return snapshots;
    }
};
} // namespace

std::array<ResolverPoseSnapshot, 4> run_resolver_animation_passes(const ResolverPasses& passes,
                                                                  ResolverAnimationImages& images,
                                                                  ResolverAnimationEffects& effects) {
    return Animation(images, effects).run(passes);
}

// 1ECAE0 -> 1EE520, 1EFC10. The player supplies one vector (+1D == 1)
// and the interpolation helper receives false for the non-player argument.
Vector resolver_estimated_velocity(const ResolverAnimationImages& images,
                                   const ResolverAnimationScene& scene) {
    const auto actor = images.actor;
    if (scene.direct_velocity)
        return vector(actor, 0x94);
    constexpr Word track = 0x3C4;
    const auto n = get(actor, track + 0x10) & 0xFFFF;
    if (n == 0)
        return vector(images.state, 0xC8);
    if (byte(actor, track + 0x1D) != std::byte{1})
        throw std::invalid_argument("expected one origin vector");
    const auto ring = get(actor, track + 0xC);
    const auto start = ring >> 16;
    const auto capacity = ring & 0xFFFF;
    if (n > capacity || start >= capacity)
        throw std::invalid_argument("resolver origin history ring");
    const auto address = [&](Word i) { return ((start + i) % capacity) * 16; };
    const auto time = [&](Word i) { return scalar(scene.history, address(i)); };
    const auto origin = [&](Word i) { return vector(scene.history, address(i) + 4); };
    const float delay = scalar(actor, track + 0x24);
    const float target = scalar(images.globals, 0x10) - delay;
    Word older = 0;
    while (older < n && time(older) != 0 && time(older) > target)
        ++older;
    if (older == n || time(older) == 0)
        return {};
    const bool extrapolate = older == 0;
    if (extrapolate && (n < 2 || !time(1) || delay <= 1e-6f || target < scene.last_update))
        return {};
    if (extrapolate)
        ++older;
    const Word newer = older - 1;
    const float interval = time(newer) - time(older);
    if (std::fabs(interval) < 0.0001f)
        return {};
    // 1EEF70 computes the linear derivative. 1EED80 blends two
    // derivatives after resampling the older point to the current spacing.
    const auto middle = origin(older), end = origin(newer);
    Vector speed{};
    for (Word i = 0; i < 3; ++i)
        speed[i] = (end[i] - middle[i]) * (1 / interval);
    if (extrapolate) {
        const float window = scene.extrapolate_time;
        if (window < 0)
            throw std::invalid_argument("negative extrapolation time");
        const float elapsed = std::clamp(target - time(newer), 0.f, 2 * window);
        if (elapsed > window)
            for (float& x : speed)
                x *= 1 - (elapsed - window) / window;
    } else if (interval > 0.0001f && older + 1 < n && !(get(actor, track + 0x1C) & 16)) {
        const float earlier = time(older) - time(older + 1);
        if (earlier > 0.0001f) {
            const float fraction = std::min((target - time(older)) / interval, 2.f);
            auto first = origin(older + 1);
            float span = earlier;
            if (std::fabs(interval - earlier) > 0.0001f) {
                span = time(older) - (time(older) - interval);
                for (Word i = 0; i < 3; ++i)
                    first[i] += (middle[i] - first[i]) * (1 - interval / earlier);
            }
            for (Word i = 0; i < 3; ++i) {
                const float previous = (middle[i] - first[i]) * (1 / span);
                speed[i] = (speed[i] - previous) * fraction + previous;
            }
        }
    }
    return speed;
}

namespace {
using Model = ResolverStudioModel;
using Int = std::int32_t;
using Name = std::string_view;

Int integer(View image, Word offset) {
    return std::bit_cast<Int>(get(image, offset));
}

Name label(View image, Word index) {
    require_size(image, index, 1);
    auto text = reinterpret_cast<const char*>(image.data() + index);
    auto end = static_cast<const char*>(std::memchr(text, 0, image.size() - index));
    if (!end)
        throw std::out_of_range("unterminated sequence label");
    return {text, static_cast<std::size_t>(end - text)};
}

Int count(const Model& m) {
    if (!m.groups.empty())
        return static_cast<Int>(m.sequences.size());
    return m.studio.empty() ? 0 : integer(m.studio, 0xBC);
}

// 1D82AA only refreshes loop and ground speed on a sequence change.
// Both player and world model virtual +36C reach 1D82A0. The pose
// values at 1D8593 belong to the target of that particular call.
void Storage::set_sequence(Image actor, const Model* model, Word index) {
    if (get(actor, 0x28C0) == index)
        return;
    put(actor, 0x28C0, index);
    if (!model || !get(actor, offset.model))
        return;
    const auto n = count(*model);
    if (n <= 0)
        return;
    const auto id = std::bit_cast<Int>(index);
    if (id < 0 || id >= n) {
        mark(actor, 0x270D, false);
        put(actor, 0x2704, 0);
        return;
    }
    const auto seq = resolver_sequence_ordinary(*model, id);
    mark(actor, 0x270D, (get(seq.studio, seq.offset + 12) & 1u) != 0);
    const auto pose = parameters(actor);
    const auto rate = resolver_sequence_rate_ordinary(*model, id, pose);
    const float duration = rate == 0 ? 0 : 1 / rate;
    float speed = 0;
    if (duration > 0) {
        const auto v = resolver_sequence_motion_ordinary(*model, id, pose);
        speed = std::sqrt((v[2] * v[2] + v[0] * v[0]) + v[1] * v[1]) / duration;
    }
    write(actor, 0x2704, speed);
}

// 104448B4..104448DD. Player model metadata includes the section from
// the shared animation set. Version is a decimal in both installed sets.
Int animation_version(const Model& model) {
    const auto parse = [](View h) -> std::optional<Int> {
        if (h.empty())
            return {};
        const auto size = get(h, 0x13C);
        if (!size)
            return {};
        const auto offset = get(h, 0x138);
        require_size(h, offset, size);
        const Name section(reinterpret_cast<const char*>(h.data() + offset), size);
        constexpr Name key = "animset_version";
        const auto pos = section.find(key);
        if (pos == Name::npos)
            return {};
        const auto first = section.find_first_not_of(" \t\r\n\"", pos + key.size());
        if (first == Name::npos)
            return 2;
        Int result{};
        const auto parsed = std::from_chars(section.data() + first, section.data() + size, result);
        return parsed.ec == std::errc{} ? result : 2;
    };
    if (const auto version = parse(model.studio))
        return *version;
    for (std::size_t i = 1; i < model.groups.size(); ++i)
        if (const auto version = parse(model.groups[i].studio))
            return *version;
    return 0;
}

// 109962C0 folds ASCII capitals for both sequence and pose names.
bool equal_label(Name a, Name b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? c + 32 : int(c); };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(),
                                              [&](char x, char y) { return lower(x) == lower(y); });
}

// 1D8F80 searches the master pose table in model order.
Int pose_index(std::span<const Name> names, Name query) {
    for (std::size_t i = 0; i < names.size(); ++i)
        if (equal_label(names[i], query))
            return static_cast<Int>(i);
    return -1;
}

// 1036CEA0 uses the first matching sequence label in model order.
Int lookup(const Model& m, Name name) {
    for (Int i = 0; i < count(m); ++i) {
        const auto seq = resolver_sequence_ordinary(m, i);
        const auto key = label(seq.studio, seq.offset + get(seq.studio, seq.offset + 4));
        if (equal_label(name, key))
            return i;
    }
    return -1;
}

Word resolve_entity(const ResolverAnimationScene& scene, Word handle) {
    const auto index = handle & 0xFFFF;
    if (handle == 0xFFFFFFFF || index >= scene.entities.size())
        return 0;
    const auto& cell = scene.entities[index];
    return cell.serial == (handle >> 16) ? cell.token : 0;
}

// 101D9440 -> 1019D7D0 on a stable actor and its loaded studio model.
Name player_label(const ResolverAnimationImages& images, const Model& model, Int sequence) {
    if (sequence == -1)
        return "Not Found!";
    if (!get(images.actor, images.offsets.model) || model.studio.empty())
        return "No model!";
    if (sequence < 0 || sequence >= count(model))
        return "Unknown";
    const auto seq = resolver_sequence_ordinary(model, sequence);
    return label(seq.studio, seq.offset + get(seq.studio, seq.offset + 4));
}

// Player virtual +3DC -> 10432390. A cached miss (-1) is still below
// the sequence count. A null model clears only the result, not the keys.
Int linked_sequence(Image row, Int sequence, Word token, const ResolverAnimationImages& images,
                    const ResolverAnimationScene& scene) {
    if (!token) {
        put(row, 0x10, 0xFFFFFFFFu);
        return -1;
    }
    const auto cached = integer(row, 0x10);
    if (get(row, 8) == token && integer(row, 0xC) == sequence && cached < count(scene.linked_model))
        return cached;
    put(row, 8, token);
    put(row, 0xC, static_cast<Word>(sequence));
    const auto name = player_label(images, scene.model, sequence);
    Int result = -1;
    if (get(images.actor, 0xF4) == 2) {
        std::string team(name.substr(0, 127));
        team.append("_t");
        result = lookup(scene.linked_model, Name(team).substr(0, 127));
    }
    if (result <= 0)
        result = lookup(scene.linked_model, name);
    put(row, 0x10, static_cast<Word>(result));
    return result;
}

// 19D8B0. Only the tags used by the movement and aim sequences.
Word tag_id(Name text) {
    constexpr Name starts[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    constexpr Name limits[] = {"IDLE", "WALK",    "RUN",    "CROUCHIDLE", "CROUCHWALK",
                               "IDLE", "WALKRUN", "CROUCH", "CROUCHWALK"};
    auto remove = [&](Name prefix) {
        if (!text.starts_with(prefix))
            return false;
        text.remove_prefix(prefix.size());
        return true;
    };
    if (remove("ANIMTAG_STARTCYCLE_")) {
        for (Word i = 0; i < 8; ++i)
            if (text == starts[i])
                return 1 + i;
    } else if (remove("ANIMTAG_AIMLIMIT_")) {
        bool yaw = remove("YAW");
        if (!yaw && !remove("PITCH"))
            return 0;
        bool low = remove("MIN_");
        if (!low && !remove("MAX_"))
            return 0;
        for (Word i = yaw ? 0 : 5; i < (yaw ? 5u : 9u); ++i)
            if (text == limits[i])
                return 9 + i * 2 + !low;
    }
    return 0;
}

// 19D910 / 19DA00. The former accepts only [0,1) and returns zero on miss.
float tag(const Model& model, Int sequence, Word id, float fallback) {
    if (sequence < 0 || sequence >= count(model))
        return fallback;
    const auto seq = resolver_sequence_ordinary(model, sequence);
    auto v = seq.studio;
    const Int n = integer(v, seq.offset + 0xC4);
    Word cell = seq.offset + get(v, seq.offset + 0xC0);
    for (Int i = 0; i < n; ++i, cell += 12) {
        Word candidate = get(v, cell);
        if (!candidate)
            candidate = tag_id(label(v, cell + get(v, cell + 8)));
        if (candidate == id) {
            const float value = scalar(v, cell + 4);
            if (id > 8 || (value >= 0 && value < 1))
                return value;
        }
    }
    return fallback;
}

float mix(float a, float b, float weight) {
    return (b - a) * weight + a;
}

// 1D94A0, 19CD60 and the player registrations at 19BCB4..19BCFA.
Word activity(const Model& model, Int sequence) {
    if (sequence == -1 || model.studio.empty())
        return 0xFFFFFFFFu;
    if (!count(model))
        return 0;
    const auto seq = resolver_sequence_ordinary(model, sequence);
    if (get(seq.studio, seq.offset + 0xC) & 0x1000)
        return get(seq.studio, seq.offset + 0x10);
    // 19CDA7 skips registration for an empty name. 1D952F still
    // returns the existing activity. The registry comparator at
    // 19C23D uses the same case folding as the pose descriptor search.
    const auto offset = get(seq.studio, seq.offset + 8);
    if (!offset)
        return get(seq.studio, seq.offset + 0x10);
    const auto name = label(seq.studio, seq.offset + offset);
    if (name.empty())
        return get(seq.studio, seq.offset + 0x10);
    if (equal_label(name, "ACT_CSGO_JUMP"))
        return 985;
    if (equal_label(name, "ACT_CSGO_FALL"))
        return 986;
    if (equal_label(name, "ACT_CSGO_CLIMB_LADDER"))
        return 987;
    if (equal_label(name, "ACT_CSGO_LAND_LIGHT"))
        return 988;
    if (equal_label(name, "ACT_CSGO_LAND_HEAVY"))
        return 989;
    // 19CDD6 clears the cache flag on lookup failure. 1D952F returns
    // the old activity word even on that path.
    return get(seq.studio, seq.offset + 0x10);
}

float cycle(float x) {
    x -= static_cast<float>(_mm_cvttss_si32(_mm_set_ss(x)));
    if (x < 0)
        x += 1;
    else if (x > 1)
        x -= 1;
    return x;
}

class StudioAnimation final : public ResolverAnimationEffects, Storage {
    friend class Animation;
    friend class Storage;
    const ResolverAnimationScene& scene;
    const Model& model;
    std::array<ResolverPoseDescriptor, 24> descriptors{};
    std::array<Name, 24> names{};
    const std::span<const ResolverPoseDescriptor> saved_descriptors;
    const View saved_linked;

    // 444916..444A9F. Preferred image addresses are opaque 32-bit
    // tokens. They are never dereferenced in the offline replay.
    struct Binding {
        Word token;
        Name name;
    };

    static constexpr Binding bindings[]{{0x10C1B97C, "lean_yaw"},
                                        {0x10BDB108, "speed"},
                                        {0x10C1B988, "ladder_speed"},
                                        {0x10C1B968, "ladder_yaw"},
                                        {0x10B8F2F0, "move_yaw"},
                                        {0x10C15548, "run"},
                                        {0x10B8F308, "body_yaw"},
                                        {0x10B8F2FC, "body_pitch"},
                                        {0x10BFE874, "death_yaw"},
                                        {0x10C1B974, "stand"},
                                        {0x10C1B944, "jump_fall"},
                                        {0x10C1B950, "aim_blend_stand_idle"},
                                        {0x10C1B920, "aim_blend_crouch_idle"},
                                        {0x10C1B938, "strafe_yaw"},
                                        {0x10C1B9E4, "aim_blend_stand_walk"},
                                        {0x10C1B9FC, "aim_blend_stand_run"},
                                        {0x10C1B9BC, "aim_blend_crouch_walk"},
                                        {0x10C1B9D4, "move_blend_walk"},
                                        {0x10C1B998, "move_blend_run"},
                                        {0x10C1B9A8, "move_blend_crouch"}};

    // 444B40 -> 1D8F80. A miss sets the index to -1 and leaves the
    // existing flag intact. A hit also sets the flag.
    void bind(Word off, const Binding& binding) {
        put(s, off + 8, binding.token);
        const auto index = pose_index(names, binding.name);
        put(s, off + 4, static_cast<Word>(index));
        if (index != -1)
            mark(s, off, true);
    }

    // 444770. The model system supplies the parsed version.
    bool cache_model(Int id) override {
        const auto version =
            scene.animset_version < 0 ? animation_version(model) : scene.animset_version;
        put(s, 0x344, version);
        for (Word i = 0; i < std::size(bindings); ++i) {
            if (i == 5 && version >= 2)
                continue;
            if (i >= 17 && version <= 0)
                break;
            bind(0x1B0 + i * 12, bindings[i]);
        }
        put(s, 0x50, id);
        return true;
    }

    void read_descriptors() {
        if (model.studio.empty())
            return;
        const auto n = model.groups.empty() ? get(model.studio, 0x12C) : model.poses.size();
        if (n > names.size())
            throw std::out_of_range("resolver pose count");
        for (Word i = 0; i < n; ++i) {
            ResolverStudioIndex index{0, static_cast<Int>(i)};
            if (!model.groups.empty())
                index = model.poses[i];
            if (index.group != 0 && index.group >= model.groups.size())
                throw std::out_of_range("missing resolver pose group");
            auto v = index.group ? model.groups[index.group].studio : model.studio;
            if (index.index < 0 || index.index >= integer(v, 0x12C))
                throw std::out_of_range("missing resolver pose");
            const Word pos = get(v, 0x130) + 20u * index.index;
            names[i] = label(v, pos + get(v, pos));
            descriptors[i] = {scalar(v, pos + 8), scalar(v, pos + 12), scalar(v, pos + 16)};
        }
        if (saved_descriptors.empty())
            in.descriptors = std::span(descriptors).first(n);
    }

    Word entity(Word handle) const { return resolve_entity(scene, handle); }

    Word weapon() override { return entity(get(a, 0x2F08)); }

    float weapon_speed(Word) override {
        return scalar(scene.weapon_data, get(scene.active_weapon, 0x3328) ? 0x138 : 0x134);
    }

    float sequence_start(Word sequence, Word id, float current) override {
        // 443EE5 precedes the eight direction comparisons. The client
        // asks for a tag only if this sequence actually has a tag table.
        if (count(model) <= 0)
            return current;
        const auto seq = resolver_sequence_ordinary(model, static_cast<Int>(sequence));
        if (integer(seq.studio, seq.offset + 0xC4) <= 0)
            return current;
        return tag(model, static_cast<Int>(sequence), id, 0);
    }

    bool legacy_duck() override { return scene.direct_velocity && scene.playback_version <= 0x34EA; }

    void player_info(const ResolverAnimationStep&) override {}

    Vector estimate_velocity(const ResolverAnimationStep&, const ResolverAnimationImages&) override {
        return resolver_estimated_velocity(in, scene);
    }

    // 4445F0 uses item definition identity before consulting the class.
    std::string prefix() {
        const auto token = weapon();
        put(s, 0x64, token);
        if (!token)
            return "knife";
        const auto name = scene.item_name;
        const Int type = integer(scene.weapon_data, 0xC8);
        if (name == "weapon_shield")
            return "shield";
        if (name == "weapon_mag7")
            return "rifle";
        if (name == "weapon_taser")
            return "pistol";
        if (type == 11 || name == "weapon_breachcharge" || name == "weapon_bumpmine")
            return "grenade";
        if (name == "weapon_tablet" || name == "weapon_zone_repulsor")
            return "c4";
        constexpr const char* classes[] = {"knife", "pistol", "smg",    "rifle",   "shotgun", "sniper",
                                           "heavy", "c4",     "pistol", "grenade", "knife"};
        return classes[std::clamp(type, 0, 10)];
    }

    float state(Word off) const { return scalar(s, off); }

    float dt() const { return state(0x74); }

    float parameter(Word binding) {
        if (!bound(binding))
            return 0;
        const Word index = get(s, binding + 4);
        if (index >= in.descriptors.size() || index >= 24)
            return 0;
        const auto& d = in.descriptors[index];
        return mix(d.start, d.end, scalar(a, 0x2778 + index * 4));
    }

    void set_layer(Word index, Int sequence, float rate, float weight, float position) {
        if (sequence <= 1)
            return;
        Word pos = index * 0x38;
        put(layers, pos + 0x18, sequence);
        write(layers, pos + 0x28, rate);
        write(layers, pos + 0x2C, unit(position));
        write(layers, pos + 0x20, unit(weight));
    }

    // 442FF3..4433CE. Model tags replace the limits for the *next* tick.
    void limits(Int sequence) {
        if (!get(s, 0x64))
            return;
        const auto linked = entity(get(scene.active_weapon, 0x3264));
        const auto alternate = integer(layers, 0x10);
        const bool second = linked && alternate != -1;
        if (second)
            sequence = alternate;
        if (sequence <= 0)
            return;
        const auto& source = second ? scene.linked_model : model;
        const float walk = parameter(0x258), run = parameter(0x264), crouch = parameter(0x270);
        const auto read = [&](Word id, float fallback) { return tag(source, sequence, id, fallback); };
        for (Word i = 0; i < 2; ++i) {
            const float idle = read(9 + i, i ? 58.f : -58.f);
            const float walking = read(11 + i, idle);
            const float running = read(13 + i, walking);
            const float low = read(15 + i, i ? 58.f : -58.f);
            const float low_walk = read(17 + i, low);
            const float upper = mix(mix(idle, walking, walk), running, run);
            write(s, 0x334 + i * 4, mix(upper, mix(low, low_walk, crouch), state(0xA4)));
            const float pitch = read(19 + i, i ? 90.f : -90.f);
            const float duck = read(23 + i, i ? 90.f : -90.f);
            write(s, 0x33C + i * 4,
                  mix(mix(pitch, read(21 + i, pitch), walk), mix(duck, read(25 + i, duck), crouch),
                      state(0xA4)));
        }
    }

    // 43E330. Each blend keeps separate engage and release timers.
    void transition(Word off, bool active, bool scoped) {
        if (scoped)
            put(s, off + 4, get(s, off + 12));
        const Word timer = off + (active ? 0u : 4u);
        const float elapsed = state(timer) + dt();
        write(s, timer, elapsed);
        put(s, off + (active ? 4u : 0u), 0);
        if (elapsed >= state(timer + 8))
            write(s, off + 16,
                  approach(active ? 1.f : 0.f, state(off + 16), dt() * (scoped ? 4.2f : .8f)));
    }

    void aim() {
        const float duck = state(0xA4);
        if (duck <= 0 || duck >= 1) {
            const auto scoped = flag(a, 0x9974);
            const auto running = static_cast<double>(state(0xF4)) >= .7;
            transition(0x14, flag(a, 0x9975) && !scoped && state(0xF8) > .7f && !running, scoped);
            transition(0x28, !scoped && running, scoped);
            transition(0x3C, !scoped && state(0xFC) >= .5f, scoped);
        }
        float walk = state(0x24), run = state(0x38), moving = state(0x4C);
        float stand = walk >= 1 ? 0.f : 1.f, low = moving >= 1 ? 0.f : 1.f;
        if (run >= 1)
            stand = walk = 0;
        if (duck >= 1)
            stand = walk = run = 0;
        else if (duck <= 0)
            low = moving = 0;
        walk *= 1 - duck;
        run *= 1 - duck;
        low *= duck;
        moving *= duck;
        if (low < 1 && moving < 1 && walk < 1 && run < 1)
            stand = 1;
        channel(0x234, stand);
        channel(0x258, walk);
        channel(0x264, run);
        channel(0x240, low);
        channel(0x270, moving);
        const auto sequence = lookup(model, prefix() + "_aim");
        limits(sequence);
        set_layer(0, sequence, 0, 1, 0);
    }

    float layer(Word index, Word off) const { return scalar(layers, index * 0x38 + off); }

    void set_weight(Word index, float value) { write(layers, index * 0x38 + 0x20, unit(value)); }

    void advance(Word index, bool looping = false) {
        const float rate = layer(index, 0x28);
        if (rate == 0)
            return;
        float current = layer(index, 0x2C) + dt() * rate;
        if (!looping && current >= 1)
            current = .999f;
        write(layers, index * 0x38 + 0x2C, cycle(current));
    }

    void advance_weighted(Word index) {
        if (layer(index, 0x20) <= 0)
            return;
        advance(index);
        const float delta = layer(index, 0x24);
        if (delta != 0)
            set_weight(index, layer(index, 0x20) + delta * dt());
    }

    bool linked_active() { return weapon() && entity(get(scene.active_weapon, 0x3264)); }

    // 440BC5..440CDA. The linked model has its own sequence and clock.
    void weapon_layer() {
        advance_weighted(1);
        const auto linked = scene.linked_actor;
        if (linked.empty() || !linked_active())
            return;
        const auto sequence = integer(layers, 0x48);
        const bool active = sequence > 0 && layer(1, 0x20) > 0;
        set_sequence(linked, &scene.linked_model, active ? static_cast<Word>(sequence) : 0u);
        const float position = active ? layer(1, 0x2C) : 0;
        if (std::isfinite(position) && scalar(linked, 0xA14) != position)
            write(linked, 0xA14, position);
        put(linked, 0xA18, active ? get(layers, 0x60) : 0);
    }

    static float bias(float value, float amount) {
        return std::pow(value, std::log(amount) * number(0xBFB8AA65u));
    }

    static float smooth(float x) {
        x = unit(x);
        return (3 - (x + x)) * (x * x);
    }

public:
    // 440A30 loops the clock of layer eleven. 440930 clamps the
    // cycle of layer eight and applies its weight delta.
    void advance_overlay_cycles() {
        advance(11, true);
        advance_weighted(8);
    }

    // 442740 reads fade points in cycle units.
    float fade(Word index) const {
        const auto seq = resolver_sequence_ordinary(model, integer(layers, index * 0x38 + 0x18));
        float current = layer(index, 0x2C);
        if (current >= .999f)
            current = 1;
        const float enter = scalar(seq.studio, seq.offset + 0x68);
        const float leave = scalar(seq.studio, seq.offset + 0x6C);
        float weight = 1;
        if (enter > 0 && current < enter)
            weight = smooth(current / enter);
        else if (leave < 1 && current > leave)
            weight = smooth((current - 1) / (leave - 1));
        return weight < .0015f ? 0 : weight;
    }

private:
    // 440D14..440FBB. Transition direction flips at 260 * 0.52.
    void gait() {
        float value = state(0x11C);
        if (value > 0 && value < 1)
            value = unit(value + (flag(s, 0x134) ? -2 : 2) * dt());
        if (state(0xEC) > 135.2f && byte(s, 0x134) == std::byte{1}) {
            mark(s, 0x134, false);
            value = std::max(value, .01f);
        } else if (state(0xEC) < 135.2f && !flag(s, 0x134)) {
            mark(s, 0x134, true);
            value = std::min(value, .99f);
        }
        write(s, 0x11C, value);
        if (integer(s, 0x344) < 2)
            channel(0x1EC, value);
        else {
            channel(0x27C, (1 - value) * (1 - state(0xA4)));
            channel(0x288, value * (1 - state(0xA4)));
            channel(0x294, state(0xA4));
        }
    }

    // 440FBB..441595. Layer six uses the current actor pose for both
    // queries, including the gait channels written immediately above.
    void move() {
        Int sequence = lookup(model, "move_" + prefix());
        if (sequence == -1)
            sequence = lookup(model, "move");
        float change = state(0x2AC);
        if (get(a, 0x99D0) != get(s, 0x2A8))
            change += 10;
        put(s, 0x2A8, get(a, 0x99D0));
        change = std::clamp(approach(0, change, dt() * 40), 0.f, 100.f);
        write(s, 0x2AC, change);
        float weight = mix(unit(state(0xF8)), unit(state(0xFC)), state(0xA4));
        if (weight < state(0x9C))
            weight = approach(weight, state(0x9C), (unit(change * .01f) * 18 + 2) * dt());
        const float r = wrap(state(0x88) + state(0x80) + 180) * 0.0174532924f;
        const float dot = state(0xE4) * std::sin(r) + state(0xE0) * std::cos(r);
        weight *= bias(std::fabs(dot), .2f);
        write(s, 0x9C, weight);
        weight *= state(0x124);
        weight *= std::max(.55f, 1 - layer(5, 0x20));
        float rate = 0;
        if (state(0xEC) > 0) {
            const auto pose = parameters(a);
            const float hz = resolver_sequence_rate_ordinary(model, sequence, pose);
            const auto motion = resolver_sequence_motion_ordinary(model, sequence, pose);
            const float reference = std::sqrt(squared(motion)) * (1 / (1 / hz));
            const float step = state(0xEC) / std::max(.001f, reference) * hz;
            rate = (1 - state(0x11C) * .1499999762f) * step;
        }
        write(s, 0x98, cycle(state(0x98) + dt() * rate));
        set_layer(6, sequence, dt() * rate, weight, state(0x98));
    }

    void strafe() {
        if (flag(a, 0x9AE0)) {
            if (!flag(s, 0x1A0)) {
                put(s, 0x1A4, 0);
                if (!flag(s, 4) && flag(s, 0x108) && scalar(a, 0xCF74) <= 0) {
                    // 4415E6 adds CF70 before the helper's displacements.
                    start_transition(0xCF70, .15f);
                }
            }
            mark(s, 0x1A0, true);
            write(s, 0x190, approach(1, state(0x190), dt() * 20));
            write(s, 0x198, approach(0, state(0x198), dt() * 10));
            channel(0x24C, wrap(state(0x88)));
        } else if (state(0x190) > 0) {
            write(s, 0x1A4, state(0x1A4) + dt());
            if (state(0x1A4) > .08f)
                write(s, 0x190, approach(0, state(0x190), dt() * 5));
            const auto sequence = lookup(model, "strafe");
            put(s, 0x19C, sequence);
            const auto rate = resolver_sequence_rate_ordinary(model, sequence, parameters(a));
            write(s, 0x198, unit(state(0x198) + rate * dt()));
        }
        if (state(0x190) <= 0)
            mark(s, 0x1A0, false);
    }

    // 441770..441B37. The movement mode and ground flag are sampled
    // after the strafe update, so +108 still has its previous value above.
    void ground() {
        const bool was = flag(s, 0x108);
        const bool on = (get(a, 0x104) & 1) || flag(a, 0x25E);
        const bool landed = on && !was && !flag(s, 4);
        mark(s, 0x108, on);
        mark(s, 0x120, landed);
        mark(s, 0x121, was && !on);
        if (was && !on)
            put(s, 0x114, get(s, 0xB8));
        if (landed) {
            const float distance = std::fabs(state(0x114) - state(0xB8));
            const float hit = bias(unit((distance - 12) * (1.f / 60)), .4f);
            const float time = std::clamp(bias(state(0x110), .3f), .1f, 1.f);
            write(s, 0x118, time);
            write(s, 0xA8, std::max(time, hit));
        } else
            write(s, 0xA8, approach(0, state(0xA8), dt() * 2));
        const float amount = (state(0xA4) + 1) * 8 * dt();
        write(s, 0x124, unit(approach(on ? 1.f : 0.f, state(0x124), amount)));
        write(s, 0x190, unit((1 - state(0xA4)) * state(0x190) * state(0x124)));
        set_layer(7, integer(s, 0x19C), 0, state(0x190), state(0x198));
    }

    bool ladder_sequence() const {
        const auto seq = integer(layers, 0x130);
        return activity(model, seq == -1 ? 0 : seq) == 987;
    }

    bool ladder() {
        const bool was = flag(s, 0x128);
        const bool climbing = !flag(s, 0x108) && byte(a, 0x25C) == std::byte{9};
        mark(s, 0x128, climbing);
        if (state(0x12C) <= 0 && !climbing) {
            put(s, 0x130, 0);
            return was;
        }
        const bool fast = std::fabs(state(0xF0)) > 100;
        write(s, 0x130, unit(approach(fast ? 1.f : 0.f, state(0x130), dt() * 10)));
        write(s, 0x12C, unit(approach(climbing ? 1.f : 0.f, state(0x12C), dt() * (climbing ? 5 : 10))));
        const auto normal = vector(a, 0x3240);
        float yaw = 0;
        if (normal[0] != 0 || normal[1] != 0)
            yaw = direction_yaw(normal[1], normal[0]);
        channel(0x1D4, difference(yaw, state(0x80)));
        channel(0x1C8, state(0x130));
        const float step = (state(0xB8) - state(0xC4)) * (.01f - state(0x130) * .0059999996f);
        if (ladder_sequence())
            set_weight(5, state(0x12C));
        write(layers, 0x144, cycle(step + layer(5, 0x2C)));
        if (climbing && layer(4, 0x20) > 1 - state(0x12C))
            set_weight(4, 1 - state(0x12C));
        return was && !climbing;
    }

    void air(bool left_ladder) {
        if (flag(s, 0x108)) {
            if (!flag(s, 0x109) && (flag(s, 0x120) || left_ladder)) {
                put(layers, 0x144, 0);
                mark(s, 0x109, true);
            }
            put(s, 0x110, 0);
            if (!flag(s, 0x109) || ladder_sequence())
                return;
            advance(5);
            advance(4);
            channel(0x228, 0);
            if (layer(5, 0x2C) + dt() * layer(5, 0x28) >= 1) {
                mark(s, 0x109, false);
                set_weight(5, 0);
                set_weight(4, 0);
                write(s, 0x118, 1);
                return;
            }
            set_weight(5, fade(5) * state(0x118) * std::clamp(1 - state(0xA4), .2f, 1.f));
            const float jump = layer(4, 0x20);
            if (jump > 0)
                set_weight(4, approach(0, jump, dt() * 10));
        } else if (!flag(s, 0x128)) {
            mark(s, 0x109, false);
            if (flag(s, 0x121) || left_ladder)
                put(s, 0x110, 0);
            const float elapsed = state(0x110) + dt();
            write(s, 0x110, elapsed);
            advance(4);
            const float jump = fade(4);
            if (jump > layer(4, 0x20))
                set_weight(4, jump);
            if (layer(5, 0x20) > 0)
                set_weight(5, smooth((elapsed - .2f) * -5) * layer(5, 0x20));
            channel(0x228, unit(smooth((elapsed - .72f) * 1.2500001192f)));
        }
    }

    void lean() {
        const float time = scalar(globals, 0x10);
        const float elapsed = time - state(0x158);
        if (elapsed > .025f) {
            write(s, 0x158, time);
            const float inv = 1 / std::min(elapsed, .1f);
            write(s, 0x168, (scalar(a, 0x114) - state(0x15C)) * inv);
            write(s, 0x16C, (scalar(a, 0x118) - state(0x160)) * inv);
            put(s, 0x170, 0);
            copy(s, 0x15C, a, 0x114, 12);
        }
        const auto target = approach_vector(vector(s, 0x168), vector(s, 0x174), dt() * 800);
        write_vector(s, 0x174, target);
        const auto strength = std::sqrt(squared(target)) * (1.f / 260) * state(0xF4);
        write(s, 0x180, unit(strength) * (1 - state(0x12C)));
        channel(0x1B0, wrap(state(0x80) - lean_angle(target)));
        if (integer(layers, 0x2B8) <= 0) {
            const auto sequence = lookup(model, "lean");
            if (sequence > 1) {
                // 104426CA -> +37C -> 10432500. Only -1 falls back to
                // the player model when choosing the playback rate.
                const auto token = linked_active() && !scene.linked_model.studio.empty()
                                       ? get(scene.linked_actor, offset.model)
                                       : 0;
                const auto second =
                    linked_sequence(layers.subspan(0x2A0, 0x38), sequence, token, in, scene);
                const float rate =
                    second == -1
                        ? resolver_sequence_rate_ordinary(model, sequence, parameters(a))
                        : resolver_sequence_rate_ordinary(scene.linked_model, second, parameters(a));
                set_layer(12, sequence, rate, 0, 0);
            }
        }
        set_weight(12, state(0x180));
    }

    void advance_layers(const ResolverAnimationStep&, ResolverAnimationImages&) override {
        aim();
        weapon_layer();
        gait();
        move();
        strafe();
        ground();
        air(ladder());
        advance_overlay_cycles();
    }

public:
    StudioAnimation(ResolverAnimationImages& images, const ResolverAnimationScene& scene_data)
        : Storage(images, this), scene(scene_data), model(scene_data.model),
          saved_descriptors(images.descriptors), saved_linked(images.linked_pose) {
        View linked = saved_linked;
        if (!scene.linked_actor.empty()) {
            linked = {};
            if (linked_active()) {
                require_size(scene.linked_actor, 0x2778, 96);
                linked = scene.linked_actor.subspan(0x2778, 96);
            }
        }
        read_descriptors();
        in.linked_pose = linked;
    }

    ~StudioAnimation() override {
        in.descriptors = saved_descriptors;
        in.linked_pose = saved_linked;
    }
};

bool Storage::stale_pose(Word index) const {
    if (!studio || studio->model.studio.empty())
        return false;
    const auto& model = studio->model;
    return index >= (model.groups.empty() ? get(model.studio, 0x12C) : model.poses.size());
}

bool Storage::bound(Word binding) {
    if (flag(s, binding))
        return true;
    if (!studio)
        return false;
    // 444285, 4443A7 and 444497 retry the cached string even on a
    // model-index hit. Unknown external string tokens stay unresolved.
    const auto token = get(s, binding + 8);
    for (const auto& candidate : StudioAnimation::bindings) {
        if (candidate.token != token)
            continue;
        studio->bind(binding, candidate);
        break;
    }
    return flag(s, binding);
}

void Animation::reset_sequence() {
    set_sequence(a, studio ? &studio->model : nullptr, 0);
}

void Animation::finish_layers() {
    if (!studio)
        return;
    // 43EDBC and 43EDC3 follow the conditional layer-nine fade.
    studio->advance(10);
    studio->lean();
}
} // namespace

void capture_resolver_layers_ordinary(ResolverAnimationImages& images,
                                      const ResolverAnimationScene& scene) {
    const auto c = images.current;
    copy(c, 0xB0, images.layers, 0, 0x2D8);
    const auto handle = get(images.actor, 0x2F08);
    if (resolve_entity(scene, handle)) {
        const auto linked = resolve_entity(scene, get(scene.active_weapon, 0x3264));
        const auto player = get(images.owner, 0);
        const auto model = get(images.actor, images.offsets.model);
        for (Word i = 0; i < 13; ++i) {
            const auto row = c.subspan(0xB0 + i * 0x38, 0x38);
            put(row, 0x30, player);
            put(row, 8, model);
            const auto sequence = integer(row, 0x18);
            if (!linked || sequence < 2 || scalar(row, 0x20) <= 0)
                continue;
            const auto token = get(scene.linked_actor, images.offsets.model);
            linked_sequence(row, sequence, token, images, scene);
        }
    }
    put(c, 0x3C, handle);
}

std::array<ResolverPoseSnapshot, 4>
run_resolver_studio_animation_passes(const ResolverPasses& passes, ResolverAnimationImages& images,
                                     const ResolverAnimationScene& scene) {
    StudioAnimation effects(images, scene);
    return Animation(images, effects, &effects).run(passes);
}

// 4133D116 -> 41B70A30. +24 and +28 are relative to the network
// subobject at actor+8. Its own +5C and +E5 are actor+64 and +ED.
bool resolver_skip_extras(const ResolverAnimationImages& images,
                          const ResolverAnimationPolicy& policy) {
    if (!policy.local_token)
        return false;
    if (policy.local_token == get(images.owner, 0))
        return true;
    const auto actor = images.actor;
    if (policy.game_type == 6) {
        const auto team = get(policy.local, 0x10410);
        return team != 0xFFFFFFFFu && team == get(actor, 0x10410);
    }
    const auto index = get(actor, 0x64);
    if (index != 0xFFFFFFFFu && flag(actor, 0xED)) {
        if (policy.player_resource.empty())
            return false;
        const auto team = [&](Word id) {
            if (id > 64)
                throw std::out_of_range("invalid player resource index");
            return get(policy.player_resource, 0xF38 + id * 4);
        };
        const auto other = team(get(policy.local, 0x64));
        if (other != team(index))
            return false;
    } else if (get(policy.local, 0xF4) != get(actor, 0xF4))
        return false;
    return policy.mp_teammates_are_enemies == 0;
}

bool resolver_suppress_alternative(const ResolverAnimationPolicy& policy) {
    const bool alternate = flag(policy.settings, 0x296D6);
    if (flag(policy.settings, alternate ? 0x296D5 : 0x296D4))
        return true;
    return !policy.game_rules.empty() && flag(policy.game_rules, 0x7C);
}

Word resolver_sequence_activity(const ResolverStudioModel& model, Int index) {
    return activity(model, index);
}

ResolverCycleInputs resolver_animation_cycle(const ResolverAnimationImages& images,
                                             const ResolverStudioModel& model) {
    // 4133E986..4133E9FC. The cycle arithmetic accepts externally
    // supplied inputs too, so it checks these gates again. Stop before
    // resolving a model or a binding on the ignored paths.
    ResolverCycleInputs inputs{};
    if (images.previous.empty())
        return inputs;
    auto& current = inputs.current;
    auto& previous = inputs.previous.emplace();
    inputs.flags38 = get(images.current, 0x38);
    if (inputs.flags38 & 1u)
        return inputs;
    current.movement = get(images.current, 0x48);
    if (current.movement == 9)
        return inputs;
    previous.movement = get(images.previous, 0x48);
    if (previous.movement == 9)
        return inputs;
    inputs.rate = scalar(images.current, 0x1B8);
    if (!(inputs.rate > 0 || inputs.rate < 0))
        return inputs;
    current.cycle = scalar(images.current, 0x1BC);
    if (!(current.cycle > 0 || current.cycle < 0))
        return inputs;
    current.sequence = get(images.current, 0x1A8);
    previous.sequence = get(images.previous, 0x1A8);
    if (current.sequence != previous.sequence)
        return inputs;
    previous.cycle = scalar(images.previous, 0x1BC);
    if (!(current.cycle >= previous.cycle) || current.cycle >= number(0x3F7FBDFEu))
        return inputs;
    inputs.animation_and_model =
        !images.state.empty() && get(images.actor, images.offsets.model) && !model.studio.empty();
    if (!inputs.animation_and_model)
        return inputs;
    inputs.activity = activity(model, static_cast<Int>(current.sequence));
    if (inputs.activity - 985u > 1u)
        return inputs;
    inputs.interval = scalar(images.globals, 0x20);
    inputs.parameter_enabled = flag(images.state, 0x228);
    if (inputs.parameter_enabled)
        inputs.parameter = get(images.state, 0x22C);
    return inputs;
}

ResolverPoseInputs prepare_resolver_pose_inputs(ResolverAnimationImages& images,
                                                const ResolverAnimationScene& scene,
                                                const ResolverAnimationPolicy& policy) {
    const auto owner = images.owner;
    const bool previous = !images.previous.empty();
    const bool third = policy.sv_legacy_desync != 0;
    const auto passes = begin_resolver_record_ordinary(owner, images.current, third, previous);
    const bool skip = resolver_skip_extras(images, policy);
    if (flag(images.current, 2) || !(scalar(owner, 0x24) >= scalar(owner, 0x34)) ||
        (previous && !flag(owner, 0x3A) && flag(owner, 0x3B) && flag(owner, 0x3C)))
        mark(owner, 0x3D, true);
    auto shots = run_resolver_studio_animation_passes(passes, images, scene);
    // 4133E8DE..4133E8EC. The accepted record consumes the row range
    // after the last snapshot, even if its side jobs will be suppressed.
    const auto first = get(owner, 0x1070);
    if (get(owner, 0x1074) != first)
        put(owner, 0x1074, first);
    images.rows = {};
    const auto inputs = resolver_animation_cycle(images, scene.model);
    if (const auto elapsed = correct_resolver_cycle_ordinary(inputs, shots))
        write(images.state, 0x110, *elapsed);
    const bool extra = flag(images.current, 6);
    const bool suppress = !skip && extra && resolver_suppress_alternative(policy);
    return {scalar(images.current, 0x2C), third, skip, extra, suppress, shots};
}
} // namespace fc
