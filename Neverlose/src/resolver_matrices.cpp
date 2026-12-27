#include "fc/resolver_matrices.hpp"
#include "fc/resolver_ik.hpp"
#include "fc/resolver_animation.hpp"
#include "resolver_image.hpp"
#include "resolver_studio_math.hpp"
#include "resolver_studio_trig.hpp"

#include <algorithm>
#include <limits>
#include <numbers>
#include <string_view>
#include <utility>

namespace fc {
namespace {
using namespace resolver_image;
using namespace resolver_studio_math;
using Model = ResolverMatrixModel;
using Pose = ResolverBonePose;
using Index = std::int32_t;
constexpr Word limit = 128;
static_assert(sizeof(Vec) == 12 && sizeof(Quat) == 16 && sizeof(Matrix) == 48);

template <class T> T load(View bytes, Word at) {
    require_size(bytes, at, sizeof(T));
    T value;
    std::memcpy(&value, bytes.data() + at, sizeof(T));
    return value;
}

template <class T> T& checked(std::span<T> values, Word at) {
    if (at >= values.size())
        throw std::out_of_range("resolver index outside studio map");
    return values[at];
}

Word relative(View bytes, Word base, Word field, Word index = 0, Word stride = 0) {
    const auto at = static_cast<std::int64_t>(base) + load<Index>(bytes, base + field) +
                    static_cast<std::int64_t>(index) * stride;
    if (at < 0 || static_cast<std::uint64_t>(at) >= bytes.size())
        throw std::out_of_range("resolver studio offset outside image");
    return static_cast<Word>(at);
}

Word count_bones(const Model& m, Pose pose) {
    const auto n = static_cast<Word>(std::max(load<Index>(m.model.studio, 0x9C), 0));
    if (n > limit || n > pose.positions.size() || n > pose.rotations.size())
        throw std::out_of_range("resolver pose count exceeds storage");
    return n;
}

Word linear_bones(View h) {
    const auto ext = get(h, 0x190);
    return ext && get(h, ext + 0x10) ? relative(h, ext, 0x10) : 0;
}

// 415730C0. The multiplication by pi/180 is single precision.
Matrix root_transform(View job) {
    constexpr float scale = std::bit_cast<float>(0x3C8EFA35u);
    const auto trig = [](double a) {
        return std::array{static_cast<float>(std::sin(a)), static_cast<float>(std::cos(a))};
    };
    const auto [sy, cy] = trig(load<float>(job, 0x14) * scale);
    const auto [sp, cp] = trig(load<float>(job, 0x10) * scale);
    const auto [sr, cr] = trig(load<float>(job, 0x18) * scale);
    const auto [x, y, z] = load<Vec>(job, 4);
    return {{{cp * cy, cy * sr * sp - cr * sy, cr * cy * sp + sy * sr, x},
             {cp * sy, sy * sr * sp + cr * cy, cr * sy * sp - cy * sr, y},
             {-sp, cp * sr, cp * cr, z}}};
}

// 415736F0 -> 41572F10. Only column zero uses MULSD/ADDSD.
// Input quaternions are used verbatim, including non-unit inputs.
Matrix local_transform(const Vec& p, const Quat& q) {
    const auto [x, y, z, w] = q;
    const double dx = x, dy = y, dz = z, dw = w;
    const auto twice = [](auto a) { return a + a; };
    return {{{static_cast<float>(1.0 - twice(dz * dz + dy * dy)), twice(y) * x - twice(z) * w,
              twice(y * w + z * x), p[0]},
             {static_cast<float>(twice(dz * dw + dy * dx)), 1.0f - twice(z * z + x * x),
              twice(z) * y - twice(x) * w, p[1]},
             {static_cast<float>(twice(dz) * dx - twice(dy) * dw), twice(x * w + z * y),
              1.0f - twice(y * y + x * x), p[2]}}};
}

Matrix concatenate(const Matrix& parent, const Matrix& local) {
    Matrix result;
    for (Word r = 0; r < 3; ++r) {
        const auto& p = parent[r];
        for (Word c = 0; c < 4; ++c) {
            const float x = p[0] * local[0][c], y = p[1] * local[1][c];
            const float z = p[2] * local[2][c], t = c == 3 ? p[3] : 0.0f;
            result[r][c] = (r == 2 ? x + t : t + x) + (z + y);
        }
    }
    return result;
}

} // namespace

Index ResolverMatrixModel::master_bone(Word group, Index local) const {
    if (local < 0 || model.groups.empty())
        return local;
    if (!master_bones.empty())
        return checked(checked(master_bones, group), static_cast<Word>(local));
    // Hand-built views can supply just the inverse for one-to-one maps.
    const auto map = checked(local_bones, group);
    const auto it = std::find(map.begin(), map.end(), local);
    return it == map.end() ? -1 : static_cast<Index>(it - map.begin());
}

ResolverMatrixJobs resolver_matrix_jobs(View owner) {
    require_size(owner, 0xF5C, 3);
    ResolverMatrixJobs order{};
    if (owner[0xF5C] != std::byte{}) {
        order.slots[order.count++] = 2;
        order.slots[order.count++] = 1;
    }
    if (owner[0xF5E] != std::byte{})
        order.slots[order.count++] = 3;
    if (owner[0xF5D] != std::byte{})
        order.slots[order.count++] = 4;
    order.slots[order.count++] = 0;
    return order;
}

void prepare_resolver_matrix_job(Image job, Word owner_actor, Word model_token) {
    put(job, 0x24, owner_actor + 0xA6C);  // 41B69F10
    put(job, 0x28, owner_actor + 0x1670); // 41B71BB0
    mark(job, 0x31, false);
    put(job, 0x1C, model_token);
}

void finish_resolver_matrix_job(View job, ResolverMatrixCache& cache, Word model_bone_counter) {
    cache.time = load<float>(job, 0xF8);
    cache.readable |= get(job, 0x2C);
    cache.writable |= get(job, 0x2C);
    cache.counter = model_bone_counter;
}

void build_resolver_matrices_ordinary(View job, const Model& m, Pose pose, Image bank) {
    const auto root = root_transform(job);
    const Word mask = get(job, 0x2C);
    const Word count = count_bones(m, pose);
    // The reversed temporary index array is itself visited backwards.
    for (Word i = 0; i < count; ++i) {
        if (!(checked(m.flags, i) & mask))
            continue;
        const auto local = local_transform(pose.positions[i], pose.rotations[i]);
        const Index parent = checked(m.parents, i);
        if (parent < -1 || parent >= static_cast<Index>(limit))
            throw std::out_of_range("resolver bone parent outside bank");
        const auto& basis = parent == -1 ? root : load<Matrix>(bank, static_cast<Word>(parent) * 48);
        const auto result = concatenate(basis, local);
        store(bank, i * 48, &result, sizeof(result));
    }
}

void initialize_resolver_bones(const Model& m, Word mask, Pose pose) {
    const auto count = count_bones(m, pose);
    if (!count)
        return;
    const View h = m.model.studio;
    if (const auto packed = linear_bones(h)) {
        const auto q = relative(h, packed, 0x10);
        require_size(h, q, count * 16);
        std::memcpy(pose.rotations.data(), h.data() + q, count * 16);
        const auto p = relative(h, packed, 0x0C);
        require_size(h, p, count * 12);
        std::memcpy(pose.positions.data(), h.data() + p, count * 12);
        return;
    }
    for (Word i = 0; i < count; ++i) {
        if (!(checked(m.flags, i) & mask))
            continue;
        const auto bone = relative(h, 0, 0xA0, i, 0xD8);
        pose.positions[i] = load<Vec>(h, bone + 0x20);
        pose.rotations[i] = load<Quat>(h, bone + 0x2C);
    }
}

namespace {
// 1086C040 and 1086AA60 use x87 and immediately round each result.
std::array<float, 2> studio_trig(float radians) {
#if defined(_MSC_VER) && defined(_M_IX86)
    if (!(std::abs(radians) < 0x1p63f))
        throw std::domain_error("resolver studio rotation outside FSINCOS range");
    float sine, cosine;
    __asm {
        fld dword ptr [radians]
        fsincos
        fstp dword ptr [cosine]
        fstp dword ptr [sine]
    }
    return {sine, cosine};
#else
    const double a = radians;
    return {static_cast<float>(std::sin(a)), static_cast<float>(std::cos(a))};
#endif
}

float studio_atan(float ordinate, float abscissa) {
#if defined(_MSC_VER) && defined(_M_IX86)
    float angle;
    __asm {
        fld dword ptr [ordinate]
        fld dword ptr [abscissa]
        fpatan
        fstp dword ptr [angle]
    }
    return angle;
#else
    return static_cast<float>(std::atan2(static_cast<double>(ordinate), static_cast<double>(abscissa)));
#endif
}
} // namespace

namespace resolver_studio_math {
Quat euler(const Vec& radians) {
    const auto [sz, cz] = studio_trig(radians[2] * 0.5f);
    const auto [sy, cy] = studio_trig(radians[1] * 0.5f);
    const auto [sx, cx] = studio_trig(radians[0] * 0.5f);
    return {sx * cy * cz - cx * sy * sz, sx * cy * sz + cx * sy * cz, cx * cy * sz - sx * sy * cz,
            sx * sy * sz + cx * cy * cz};
}

} // namespace resolver_studio_math

namespace {
float dot(const Quat& a, const Quat& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

Quat unit(Quat q) {
    const float r = dot(q, q);
    if (r != 0.0f) {
        const float k = 1.0f / std::sqrt(r);
        for (auto& f : q)
            f *= k;
    }
    return q;
}

} // namespace

namespace resolver_studio_math {
Quat align(const Quat& a, Quat b) {
    float diff = 0, sum = 0;
    for (Word i = 0; i < 4; ++i) {
        const float d = a[i] - b[i], s = a[i] + b[i];
        diff += d * d;
        sum += s * s;
    }
    if (diff > sum)
        for (auto& f : b)
            f = -f;
    return b;
}

} // namespace resolver_studio_math

namespace {
Quat multiply(const Quat& left, const Quat& right) {
    const auto [x, y, z, w] = left;
    const auto [a, b, c, d] = align(left, right);
    return unit({x * d + y * c - z * b + w * a, y * d - x * c + z * a + w * b,
                 x * b - y * a + z * d + w * c, w * d - (x * a + y * b + z * c)});
}

Quat scaled(const Quat& q, float weight) {
    const auto [x, y, z, w] = q;
    const float r = std::min(std::sqrt(x * x + y * y + z * z), 1.0f);
    const float s = studio_sin(studio_asin(r) * weight);
    const float k = s / (r + std::numeric_limits<float>::epsilon());
    const float t = std::sqrt(std::max(1.0f - s * s, 0.0f));
    return {x * k, y * k, z * k, w < 0.0f ? -t : t};
}

} // namespace

void apply_resolver_controllers_ordinary(const Model& m, Word mask, std::span<const float> inputs,
                                         Pose pose) {
    const View h = m.model.studio;
    const Index count = load<Index>(h, 0xA4);
    for (Index i = 0; i < count; ++i) {
        const Word c = relative(h, 0, 0xA8, static_cast<Word>(i), 0x38);
        const Word bone = get(h, c);
        if (!(checked(m.flags, bone) & mask))
            continue;
        const float input = checked(inputs, get(h, c + 0x14));
        const float t = std::min(std::max(0.0f, input), 1.0f);
        const float value = (1.0f - t) * load<float>(h, c + 8) + load<float>(h, c + 12) * t;
        const Word type = get(h, c + 4) & 0x3FFFF;
        if (type <= 32 && std::has_single_bit(type)) {
            const Word axis = static_cast<Word>(std::countr_zero(type)) % 3;
            if (type < 8) {
                checked(pose.positions, bone)[axis] += value;
            } else {
                Vec angles{};
                angles[axis] = static_cast<float>(value * (std::numbers::pi / 180.0));
                auto& q = checked(pose.rotations, bone);
                q = multiply(scaled(euler(angles), 1.0f), q);
            }
        }
    }
}

namespace {

struct Bone {
    Vec p{};
    Quat q{0, 0, 0, 1};
};

struct Frame {
    std::array<Vec, limit> positions{};
    std::array<Quat, limit> rotations{};

    Pose view() { return {positions, rotations}; }
};

Quat blend(Quat a, Quat b, float t, bool fixed) {
    if (!fixed)
        b = align(a, b);
    for (Word j = 0; j < 4; ++j)
        a[j] = a[j] * (1.0f - t) + b[j] * t;
    return unit(a);
}

} // namespace

namespace resolver_studio_math {
Quat slerp(Quat a, Quat b, float t, bool fixed) {
    if (!fixed)
        b = align(a, b);
    const float d = dot(a, b);
    float x = 1.0f - t, y = t;
    if (1.0f + d <= 1e-6f) {
        // 107DAE68 and 1086B785 only overwrite xyz after the permutation.
        constexpr double half_pi = std::numbers::pi / 2.0;
        b = {-b[1], b[0], -b[3], b[2]};
        x = static_cast<float>(std::sin(x * half_pi));
        y = static_cast<float>(std::sin(y * half_pi));
        for (Word j = 0; j < 3; ++j)
            b[j] = x * a[j] + y * b[j];
        return b;
    } else if (1.0f - d > 1e-6f) {
        const float angle = studio_acos(d), inverse_sine = 1.0f / studio_sin(angle);
        x = studio_sin(x * angle) * inverse_sine;
        y = studio_sin(y * angle) * inverse_sine;
    }
    for (Word j = 0; j < 4; ++j)
        a[j] = x * a[j] + y * b[j];
    return a;
}

} // namespace resolver_studio_math

namespace {
float half(std::uint16_t bits) {
    const Word exp = (bits >> 10) & 31, mantissa = bits & 1023;
    const float sign = bits & 0x8000 ? -1.0f : 1.0f;
    if (exp == 31)
        return mantissa ? 0.0f : sign * 65504.0f;
    if (!exp)
        return sign * static_cast<float>(mantissa) * 0x1p-24f;
    return sign * std::bit_cast<float>(((exp + 112) << 23) | (mantissa << 13));
}

Vec vector48(View h, Word off) {
    return {half(load<std::uint16_t>(h, off)), half(load<std::uint16_t>(h, off + 2)),
            half(load<std::uint16_t>(h, off + 4))};
}

Quat unpack(float x, float y, float z, bool negative) {
    const float w = std::sqrt(1.0f - x * x - y * y - z * z);
    return {x, y, z, negative ? -w : w};
}

} // namespace

namespace resolver_studio_math {
Quat quaternion48(View h, Word off) {
    const auto [x, y, z] = load<std::array<std::uint16_t, 3>>(h, off);
    return unpack(static_cast<float>((x - 32768) / 32768.5), static_cast<float>((y - 32768) / 32768.5),
                  static_cast<float>(((z & 0x7FFF) - 16384) / 16384.5), (z & 0x8000) != 0);
}

Quat quaternion64(View h, Word off) {
    const auto q = load<std::uint64_t>(h, off);
    const auto component = [](std::uint64_t v) {
        return static_cast<float>(static_cast<Index>(v & 0x1FFFFF) - 0x100000) *
               std::bit_cast<float>(0x357FFFF8u);
    };
    return unpack(component(q), component(q >> 21), component(q >> 42), (q >> 63) != 0);
}

} // namespace resolver_studio_math

namespace {
// 107E1070 / 107E1170. The first header byte counts explicit values.
// A longer run holds the last explicit value until the next header.
std::array<float, 2> channel(View h, Word table, Word axis, Word frame, float scale, bool pair) {
    const auto rel = load<std::int16_t>(h, table + 2 * axis);
    if (rel <= 0)
        return {};
    Word p = table + static_cast<Word>(rel);
    for (;;) {
        const Word valid = load<std::uint8_t>(h, p);
        const Word total = load<std::uint8_t>(h, p + 1);
        if (!total)
            return {};
        const auto value = [&](Word j) { return load<std::int16_t>(h, p + j * 2) * scale; };
        if (valid == 1 && total == 1 && pair && p == table + static_cast<Word>(rel))
            return {value(1), value(1)};
        if (frame < total) {
            const float a = value(std::min(valid, frame + 1));
            if (!pair)
                return {a, a};
            const Word next = frame + 1 < total ? std::min(valid, frame + 2) : valid + 2;
            return {a, value(next)};
        }
        frame -= total;
        p += (valid + 1) * 2;
    }
}

Quat quaternion48s(View h, Word off) {
    const auto v = load<std::array<std::uint16_t, 3>>(h, off);
    const Word start = ((v[0] >> 15u) << 1u) + (v[1] >> 15u);
    Quat out{};
    float d = 1.0f;
    for (Word i = 0; i < 3; ++i) {
        const float u =
            static_cast<float>((v[i] & 0x7FFF) - 0x4000) * std::bit_cast<float>(0x383509E7u);
        out[(start + i) & 3] = u;
        d -= u * u;
    }
    out[(start + 3) & 3] = (v[2] & 0x8000) ? -std::sqrt(d) : std::sqrt(d);
    return out;
}

struct BoneRecord {
    View h;
    Word index, bone, linear;

    template <class T> T read(Word direct, Word packed) const {
        const auto at = linear ? relative(h, linear, packed, index, sizeof(T)) : bone + direct;
        return load<T>(h, at);
    }

    Bone rest() const { return {read<Vec>(0x20, 0x0C), read<Quat>(0x2C, 0x10)}; }
};

// 107E11F0 / 107E1580. Record flags are independent of clip flags.
Bone decode_record(const BoneRecord& b, Word record, Word frame, float fraction) {
    const View h = b.h;
    const Word f = load<std::uint8_t>(h, record + 1);
    const bool pair = fraction > 0.001f;
    const bool delta = (f & 0x10) != 0;
    Bone result = delta ? Bone{} : b.rest();
    if (f & 2)
        result.q = quaternion48(h, record + 4);
    else if (f & 0x20)
        result.q = quaternion64(h, record + 4);
    else if (f & 8) {
        Vec a = delta ? Vec{} : b.read<Vec>(0x3C, 0x14);
        Vec next = a;
        const auto scale = b.read<Vec>(0x54, 0x20);
        for (Word j = 0; j < 3; ++j) {
            const auto v = channel(h, record + 4, j, frame, scale[j], pair);
            a[j] += v[0];
            next[j] += v[1];
        }
        result.q = euler(a);
        if (pair && a != next)
            result.q = blend(result.q, euler(next), fraction, false);
        if (!delta && (b.read<Word>(0xA0, 4) & 0x100000))
            result.q = align(b.read<Quat>(0x90, 0x24), result.q);
    }
    if (f & 1) {
        result.p = vector48(h, record + 4 + ((f & 2) ? 6 : 0) + ((f & 0x20) ? 8 : 0));
    } else if (f & 4) {
        const auto scale = b.read<Vec>(0x48, 0x1C);
        const auto table = record + 4 + ((f & 8) ? 6 : 0);
        for (Word j = 0; j < 3; ++j) {
            const auto v = channel(h, table, j, frame, scale[j], pair);
            result.p[j] += pair ? (1.0f - fraction) * v[0] + fraction * v[1] : v[0];
        }
    }
    return result;
}

// 107E26C0 and 107E2A20. Constant fields and per-frame fields have
// independent cursors. Even a skipped bone consumes its encoded channels.
struct FrameStream {
    View h;
    Word flags, fixed, varying, stride;

    Bone sample(Word i, Bone value, float t, bool active) {
        const Word f = load<std::uint8_t>(h, flags + i);
        const auto rotation = [&](Word at) {
            return (f & 0x0A) ? quaternion48(h, at) : quaternion48s(h, at);
        };
        if (f & 0x88) {
            if (active) {
                value.q = rotation(varying);
                if (t > 0)
                    value.q = blend(value.q, rotation(varying + stride), t, false);
            }
            varying += 6;
        } else if (f & 0x42) {
            if (active)
                value.q = rotation(fixed);
            fixed += 6;
        }
        const auto translation = [&](Word at) { return (f & 5) ? vector48(h, at) : load<Vec>(h, at); };
        if (f & 0x14) {
            if (active) {
                value.p = translation(varying);
                if (t > 0) {
                    const auto next = translation(varying + stride);
                    for (Word j = 0; j < 3; ++j)
                        value.p[j] = value.p[j] * (1.0f - t) + next[j] * t;
                }
            }
            varying += (f & 4) ? 6 : 12;
        } else if (f & 0x21) {
            if (active)
                value.p = translation(fixed);
            fixed += (f & 1) ? 6 : 12;
        }
        return value;
    }
};

// 1036A950 for resident clips and sections. No attempt to call the model
// cache or synthesize records from absent on-demand animation blocks.
Word clip_data(const ResolverStudioRef& clip, Word& frame, Word count) {
    const View h = clip.studio;
    const Word anim = clip.offset, width = get(h, anim + 0x54);
    Word at = anim + 0x34;
    if (width) {
        Word section = frame / width;
        if (count > width && frame == count - 1) {
            frame = 0;
            section = count / width + 1;
        } else {
            frame %= width;
        }
        at = relative(h, anim, 0x50, section, 8);
    }
    const auto block = load<Index>(h, at);
    if (block == -1) {
        if (get(h, anim + 0x5C))
            throw std::domain_error("resolver zero-frame fallback required");
        return 0;
    }
    if (block)
        throw std::domain_error("resolver external animation block required");
    return relative(h, anim, at + 4 - anim);
}

Index local_bone(const Model& m, Word group, Word bone) {
    if (m.model.groups.empty())
        return static_cast<Index>(bone);
    return checked(checked(m.local_bones, group), bone);
}

float sequence_weight(const Model& m, const ResolverStudioRef& seq, Word i) {
    const Index j = local_bone(m, seq.group, i);
    if (j < 0)
        return 0;
    return load<float>(seq.studio, relative(seq.studio, seq.offset, 0x9C, static_cast<Word>(j), 4));
}

struct Sequence {
    const Model& m;
    Word mask;
    ResolverStudioPose params;
    float time;
    Index index;
    ResolverStudioRef seq;
    Word n;
    Word flags;
    ResolverIKContext* ik;

    bool active(Word i) const { return (checked(m.flags, i) & mask) && sequence_weight(m, seq, i) > 0; }

    void sample(const ResolverStudioRef& clip, float cycle, Pose out) const;
    bool combine(float cycle, Pose out) const;
    void layers(Pose out, bool local, float cycle, float weight, Word depth) const;
    void accumulate(Pose out, float cycle, float weight, Word depth) const;
};

void Sequence::sample(const ResolverStudioRef& clip, float cycle, Pose out) const {
    const View h = clip.studio;
    const Word anim = clip.offset, clip_flags = get(h, anim + 0xC);
    const auto count = get(h, anim + 0x10);
    if (!count || count > 0x7FFFFFFF)
        throw std::out_of_range("invalid resolver clip length");
    const float frame_value = cycle * static_cast<float>(count - 1);
    if (!(frame_value >= 0.0f && frame_value < 2147483648.0f))
        throw std::out_of_range("invalid resolver animation cycle");
    Word frame = static_cast<Word>(frame_value);
    const float fraction = frame_value - static_cast<float>(frame);
    Word p = clip_data(clip, frame, count);
    if (get(h, anim + 0x48))
        throw std::domain_error("resolver local hierarchy required");
    const bool delta = (clip_flags & 4) != 0;
    const Word linear = linear_bones(h);
    const Word seq_linear = m.model.groups.empty() ? 0 : linear_bones(seq.studio);
    std::array<Index, 256> master;
    master.fill(-1);
    const bool aliases = !m.model.groups.empty() && !m.master_bones.empty();
    if (aliases) {
        const auto forward = checked(m.master_bones, clip.group);
        if (forward.size() > master.size())
            throw std::out_of_range("resolver bone map too large");
        for (Word j = 0; j < forward.size(); ++j) {
            const auto i = forward[j];
            if (i < 0)
                continue;
            if (static_cast<Word>(i) >= n)
                throw std::out_of_range("resolver master outside pose");
            if (active(i))
                master[j] = i;
        }
    }
    for (Word i = 0; i < n; ++i) {
        if (!active(i))
            continue;
        if (!aliases) {
            const auto j = local_bone(m, clip.group, i);
            if (j >= 0)
                master.at(static_cast<Word>(j)) = static_cast<Index>(i);
        }
        Bone rest{};
        if (!delta) {
            const auto k = static_cast<Word>(local_bone(m, seq.group, i));
            const Word b = relative(seq.studio, 0, 0xA0, k, 0xD8);
            rest = BoneRecord{seq.studio, k, b, seq_linear}.rest();
        }
        out.positions[i] = rest.p;
        out.rotations[i] = rest.q;
    }
    if (!p)
        return;
    if (clip_flags & 0x40) {
        const auto stride = get(h, p + 8);
        FrameStream stream{h, p + 0x18, relative(h, p, 0), relative(h, p, 4, frame, stride), stride};
        const Word bones = get(h, 0x9C);
        if (bones > master.size())
            throw std::out_of_range("invalid resolver frame count");
        for (Word i = 0; i < bones; ++i) {
            const auto j = master[i];
            Bone initial{};
            if (j >= 0)
                initial = {out.positions[j], out.rotations[j]};
            const Bone result = stream.sample(i, initial, fraction, j >= 0);
            if (j < 0)
                continue;
            out.positions[j] = result.p;
            out.rotations[j] = result.q;
        }
        return;
    }
    for (Word step = 0; step < master.size(); ++step) {
        const Word i = load<std::uint8_t>(h, p);
        if (i == 255)
            return;
        const auto j = master[i];
        if (j >= 0) {
            const Word b = relative(h, 0, 0xA0, i, 0xD8);
            const auto result = decode_record({h, i, b, linear}, p, frame, fraction);
            out.positions[j] = result.p;
            out.rotations[j] = result.q;
        }
        const auto next = load<std::int16_t>(h, p + 2);
        if (next == 0)
            return;
        if (next < 0)
            throw std::out_of_range("invalid resolver animation link");
        p += static_cast<Word>(next);
    }
    throw std::out_of_range("too many resolver animation records");
}

Word parameter_index(const ResolverStudioModel& model, Word group, Index index) {
    if (model.groups.empty() || index < 0)
        return static_cast<Word>(index);
    return static_cast<Word>(checked(checked(model.groups, group).poses, static_cast<Word>(index)));
}

float parameter(ResolverStudioPose pose, Word index) {
    if (index == 0xFFFFFFFFu)
        return 0;
    if (index >= pose.size())
        throw std::out_of_range("invalid resolver pose parameter");
    return pose[index];
}

float real_time_cycle(const ResolverStudioModel& m, Index index, ResolverStudioPose params,
                      float time) {
    const auto t = resolver_sequence_rate_ordinary(m, index, params) * time;
    return t - std::trunc(t);
}

bool Sequence::combine(float cycle, Pose out) const {
    if (flags & 0x100)
        cycle = real_time_cycle(m.model, index, params, time);
    else if (flags & 0x80) {
        const auto axis = load<Index>(seq.studio, seq.offset + 0xB4);
        cycle = parameter(params, parameter_index(m.model, seq.group, axis));
    } else if (cycle < 0 || cycle >= 1) {
        if (flags & 1) {
            cycle -= std::trunc(cycle);
            if (cycle < 0)
                cycle += 1;
        } else
            cycle = std::clamp(cycle, 0.0f, 1.0f);
    }

    const auto clips = resolver_sequence_blend_ordinary(m.model, index, params);
    const auto ax = resolver_blend_axis_ordinary(m.model, index, params, 0);
    const auto ay = resolver_blend_axis_ordinary(m.model, index, params, 1);
    const float x = ax.fraction, y = ay.fraction;
    const auto empty = [&](Word c) { return (get(clips[c].studio, clips[c].offset + 12) & 32) != 0; };
    const auto mix = [&](Pose a, Pose b, float t) {
        if (t <= 0)
            return;
        for (Word i = 0; i < n; ++i) {
            if (!active(i))
                continue;
            if (t >= 1) {
                a.positions[i] = b.positions[i];
                a.rotations[i] = b.rotations[i];
                continue;
            }
            const bool fixed = (checked(m.flags, i) & 0x100000) != 0;
            a.rotations[i] = blend(a.rotations[i], b.rotations[i], t, fixed);
            for (Word k = 0; k < 3; ++k)
                a.positions[i][k] = a.positions[i][k] * (1.0f - t) + b.positions[i][k] * t;
        }
    };
    Frame scratch{};
    const auto add = [&](Pose a, Word c, float t) {
        sample(clips[c], cycle, scratch.view());
        mix(a, scratch.view(), t);
    };

    // 107E42C1 uses double thresholds. The one-dimensional empty-clip
    // shortcut at 107E459C/107E45FB is specific to the bottom edge.
    const bool xl = x < 0.001, xh = x > 0.999, yl = y < 0.001, yh = y > 0.999;
    if (xl || xh) {
        const Word c = xh ? 1 : 0;
        if (yl && empty(c))
            return false;
        sample(clips[yh ? c + 2 : c], cycle, out);
        if (!yl && !yh)
            add(out, c + 2, y);
    } else if (yl || yh) {
        const Word c = yh ? 2 : 0;
        if (yl && (empty(1) || empty(0))) {
            const Word chosen = empty(1) ? 0 : 1;
            sample(clips[chosen], cycle, out);
            const float scale = chosen ? x : 1.0f - x;
            for (Word i = 0; i < n; ++i) {
                if (!active(i))
                    continue;
                auto& q = out.rotations[i];
                q = blend(q, {0, 0, 0, 1}, 1.0f - scale, false);
                for (auto& f : out.positions[i])
                    f *= scale;
            }
        } else {
            sample(clips[c], cycle, out);
            add(out, c + 1, x);
        }
    } else if (m.triangular) {
        // 107E3F90 alternates the diagonal with cell parity.
        struct Triangle {
            Word a, b, c;
            float u, v;
        };

        Triangle tri;
        if (((ax.index + ay.index) & 1) == 0) {
            tri = x > y ? Triangle{0, 1, 3, 1.0f - x, x - y} : Triangle{3, 2, 0, x, y - x};
        } else {
            tri = x + y > 1 ? Triangle{1, 3, 2, 1.0f - y, x + y - 1.0f}
                            : Triangle{2, 0, 1, y, 1.0f - x - y};
        }
        if (tri.v < 0.001f)
            tri.v = 0;
        const float w = 1.0f - tri.u - tri.v;
        sample(clips[tri.a], cycle, out);
        if (tri.v < 0.001)
            add(out, tri.c, w / (tri.u + w));
        else {
            add(out, tri.b, tri.v / (tri.u + tri.v));
            add(out, tri.c, w);
        }
    } else {
        Frame top{};
        sample(clips[0], cycle, out);
        add(out, 1, x);
        sample(clips[2], cycle, top.view());
        add(top.view(), 3, x);
        mix(out, top.view(), y);
    }
    return true;
}

} // namespace

namespace resolver_studio_math {
// 107DA110 and the inline conversion in 1086C280 use the client's float
// basis. The core's final 41572F10 uses a different evaluation order.
Matrix studio_transform(const Vec& p, const Quat& q) {
    const auto [x, y, z, w] = q;
    const float xx = (x + x) * x, yy = (y + y) * y, zz = (z + z) * z;
    const float xy = (x + x) * y, xz = (x + x) * z, yz = (y + y) * z;
    const float wx = (w + w) * x, wy = (w + w) * y, wz = (w + w) * z;
    return {{{1.0f - yy - zz, xy - wz, wy + xz, p[0]},
             {xy + wz, 1.0f - xx - zz, yz - wx, p[1]},
             {xz - wy, wx + yz, 1.0f - xx - yy, p[2]}}};
}

Matrix studio_concat(const Matrix& a, const Matrix& b) {
    Matrix c{};
    for (Word i = 0; i < 3; ++i) {
        for (Word j = 0; j < 4; ++j) {
            const float dot3 = a[i][2] * b[2][j] + a[i][1] * b[1][j] + a[i][0] * b[0][j];
            c[i][j] = dot3 + (j == 3 ? a[i][3] : 0.0f);
        }
    }
    return c;
}

// 107E8F95 -> 1086AA60, followed by the three origin stores.
Matrix studio_root(const Vec& p, const Vec& degrees) {
    constexpr float rad = std::bit_cast<float>(0x3C8EFA35u);
    const auto [sy, cy] = studio_trig(degrees[1] * rad);
    const auto [sp, cp] = studio_trig(degrees[0] * rad);
    const auto [sr, cr] = studio_trig(degrees[2] * rad);
    return {{{cp * cy, sr * sp * cy - cr * sy, cr * sp * cy + sr * sy, p[0]},
             {cp * sy, sr * sp * sy + cr * cy, cr * sp * sy - sr * cy, p[1]},
             {-sp, sr * cp, cr * cp, p[2]}}};
}

Quat matrix_rotation(const Matrix& a) {
    const float trace = a[0][0] + a[1][1] + a[2][2] + 1.0f;
    if (trace > std::bit_cast<float>(0x3F800001u))
        return unit({a[2][1] - a[1][2], a[0][2] - a[2][0], a[1][0] - a[0][1], trace});
    const Word i = a[0][0] > a[1][1] && a[0][0] > a[2][2] ? 0 : (a[1][1] > a[2][2] ? 1 : 2);
    const Word j = (i + 1) % 3, k = (i + 2) % 3;
    Quat q{};
    // 10869BB3 subtracts xx before zz in the Y-dominant case.
    const Word first = std::min(j, k), second = std::max(j, k);
    q[i] = 1.0f + a[i][i] - a[first][first] - a[second][second];
    q[j] = a[i][j] + a[j][i];
    q[k] = a[i][k] + a[k][i];
    q[3] = a[k][j] - a[j][k];
    return unit(q);
}

Matrix inverse(const Matrix& a) {
    Matrix result{};
    for (Word i = 0; i < 3; ++i) {
        for (Word j = 0; j < 3; ++j)
            result[i][j] = a[j][i];
        result[i][3] = -(a[0][3] * a[0][i] + a[1][3] * a[1][i] + a[2][3] * a[2][i]);
    }
    return result;
}

// 1086C280 -> 10869CC0 -> degrees -> radians, then the caller converts
// back to degrees before 1086AA60. Keep the extra roundings.
Matrix studio_angle_transform(const Vec& p, const Quat& q) {
    constexpr float deg = std::bit_cast<float>(0x42652EE1u);
    constexpr float rad = std::bit_cast<float>(0x3C8EFA35u);
    const auto m = studio_transform(p, q);
    const float horizontal = std::sqrt(m[1][0] * m[1][0] + m[0][0] * m[0][0]);
    const auto angle = [](float y, float x) { return studio_atan(y, x) * deg * rad * deg; };
    const bool vertical = horizontal <= 0.001f;
    return studio_root(p, {angle(-m[2][0], horizontal),
                           vertical ? angle(-m[0][1], m[1][1]) : angle(m[1][0], m[0][0]),
                           vertical ? 0.0f : angle(m[2][1], m[2][2])});
}

} // namespace resolver_studio_math

namespace {
// 107DA2F0. First build both source chains, then convert the blended
// orientation back to the space of the already blended parent.
void world_blend(const Sequence& s, Pose out, Pose src, float weight) {
    std::array<Matrix, limit> a{}, b{}, mixed{};
    std::array<float, limit> weights{};
    for (Word i = 0; i < s.n; ++i) {
        const Index parent = checked(s.m.parents, i);
        if (parent < -1 || parent >= static_cast<Index>(i))
            throw std::out_of_range("invalid resolver blend hierarchy");
        const auto p = static_cast<Word>(parent);
        const auto chain = [&](Pose pose, const auto& world) {
            const auto v = studio_transform(pose.positions[i], pose.rotations[i]);
            return parent == -1 ? v : studio_concat(world[p], v);
        };
        a[i] = chain(out, a);
        b[i] = chain(src, b);
        mixed[i] = a[i];
        if (!(checked(s.m.flags, i) & s.mask) || local_bone(s.m, s.seq.group, i) < 0)
            continue;
        const float t = weight * sequence_weight(s.m, s.seq, i);
        weights[i] = t;
        if (!(t > 0) && (parent < 0 || !(weights[p] > 0)))
            continue;
        const auto q = slerp(matrix_rotation(a[i]), matrix_rotation(b[i]), t, false);
        mixed[i] = studio_angle_transform({a[i][0][3], a[i][1][3], a[i][2][3]}, q);
        if (parent < 0) {
            out.rotations[i] = matrix_rotation(mixed[i]);
        } else {
            out.rotations[i] = matrix_rotation(studio_concat(inverse(mixed[p]), mixed[i]));
            for (Word j = 0; j < 3; ++j) {
                auto& v = out.positions[i][j];
                v += (src.positions[i][j] - v) * t;
            }
        }
    }
}

float clamped(float t) {
    return t < 0 ? 0.0f : t < 1 ? t : 1.0f;
}

float smooth(float t, Word flags) {
    if (!(flags & 0x40))
        return t;
    const auto square = t * t;
    return clamped(square * 3.0f - square * 2.0f * t);
}

std::pair<View, Word> pose_descriptor(const ResolverStudioModel& model, Word key) {
    View h = model.studio;
    Word i = key;
    if (!model.groups.empty()) {
        const auto remap = checked(model.poses, key);
        h = checked(model.groups, remap.group).studio;
        i = static_cast<Word>(remap.index);
    }
    return {h, relative(h, 0, 0x130, i, 20)};
}

Vec pose_range(const ResolverStudioModel& model, Word key) {
    const auto [h, at] = pose_descriptor(model, key);
    return load<Vec>(h, at + 8);
}

float pose_value(const ResolverStudioModel& model, ResolverStudioPose params, Word key) {
    const auto [low, high, loop] = pose_range(model, key);
    return (high - low) * parameter(params, key) + low;
}

bool valid_sequence(const ResolverStudioModel& model, Index index) {
    const Word count = model.groups.empty() ? get(model.studio, 0xBC) : model.sequences.size();
    return index >= 0 && static_cast<Word>(index) < count;
}

void Sequence::layers(Pose out, bool local, float cycle, float weight, Word depth) const {
    const auto h = seq.studio;
    const auto count = load<Index>(h, seq.offset + 0x94);
    for (Index i = 0; i < count; ++i) {
        const auto row = relative(h, seq.offset, 0x98, static_cast<Word>(i), 24);
        const auto f = get(h, row + 4);
        if (((f & 0x1000) != 0) != local)
            continue;
        Index child = load<std::int16_t>(h, row);
        if (!m.model.groups.empty())
            child = checked(checked(m.model.groups, seq.group).sequences, static_cast<Word>(child));
        if (!valid_sequence(m.model, child))
            continue;
        const auto sub = resolver_sequence_ordinary(m.model, child);
        const auto [start, peak, tail, end] = load<std::array<float, 4>>(h, row + 8);
        const bool driven = !local && (f & 0x4000);
        float t = cycle, w = weight, at = cycle;
        if (driven && (start != end || start == 0)) {
            const auto key = parameter_index(m.model, sub.group, load<std::int16_t>(h, row + 2));
            if (key == 0xFFFFFFFFu && start == end)
                continue;
            t = key == 0xFFFFFFFFu ? 0.0f : pose_value(m.model, params, key);
        }
        if (start != end) {
            if (t < start || t >= end)
                continue;
            float k = 1;
            if (t < peak && start != peak)
                k = (t - start) / (peak - start);
            else if (t > tail && end != tail)
                k = (end - t) / (end - tail);
            k = smooth(k, f);
            if ((f & 0x80) && t > tail) {
                const auto a = k * weight;
                w = a / (1.0f - weight + a);
            } else
                w = (f & 0x200) || local ? k : k * weight;
            if (!driven)
                at = (cycle - start) / (end - start);
        } else if (driven && start == 0) {
            w *= smooth(clamped((t - peak) / (tail - peak)), f);
        }
        const Sequence next{m, mask, params, time, child, sub, n, get(sub.studio, sub.offset + 12), ik};
        next.accumulate(out, at, w, depth + 1);
    }
}

void Sequence::accumulate(Pose out, float cycle, float weight, Word depth) const {
    if (depth >= 32)
        throw std::out_of_range("cyclic resolver layer hierarchy");
    const auto w = clamped(weight);
    const bool locked = get(seq.studio, seq.offset + 0xA4) != 0;
    ResolverSequenceLocks locks;
    if (locked)
        locks = capture_resolver_locks(m, out, seq, mask);
    Frame src{};
    if (flags & 0x60200)
        initialize_resolver_bones(m, mask, src.view());
    if (combine(cycle, src.view())) {
        if (flags & 0x40000) {
            const Index pivot = load<Index>(seq.studio, seq.offset + 0xC8);
            if (pivot > 0) {
                Word i = static_cast<Word>(pivot);
                if (!m.model.groups.empty()) {
                    // 107E51C3 passes local animation zero to 1024DC00.
                    const auto first = checked(checked(m.model.groups, seq.group).animations, 0);
                    const auto group = checked(m.model.animations, static_cast<Word>(first)).group;
                    i = static_cast<Word>(m.master_bone(group, pivot));
                }
                if (i >= n)
                    throw std::out_of_range("invalid resolver root transform bone");
                const auto a = studio_angle_transform(src.positions[i], src.rotations[i]);
                const auto b = studio_angle_transform(out.positions[0], out.rotations[0]);
                const auto c = studio_concat(a, b);
                src.rotations[0] = matrix_rotation(c);
                src.positions[0] = {c[0][3], c[1][3], c[2][3]};
            }
        }
        if (flags & 0x200)
            layers(src.view(), true, cycle, 1, depth);
        if (w > 0 && (flags & 0x24000))
            world_blend(*this, out, src.view(), w);
        if (w > 0 && !(flags & 0x4000)) {
            for (Word i = 0; i < n; ++i) {
                if (!(checked(m.flags, i) & mask))
                    continue;
                const auto t = sequence_weight(m, seq, i) * w;
                if (!(t > 0))
                    continue;
                auto& q = out.rotations[i];
                auto& p = out.positions[i];
                if (flags & 4) {
                    const auto delta = scaled(src.rotations[i], t);
                    q = flags & 0x10 ? multiply(q, delta) : multiply(delta, q);
                    for (Word k = 0; k < 3; ++k)
                        p[k] += src.positions[i][k] * t;
                } else {
                    // ECX points to the sampled orientation. The factor
                    // passed to 1086B510 is the complementary weight.
                    q = slerp(src.rotations[i], q, 1.0f - t, (m.flags[i] & 0x100000) != 0);
                    for (Word k = 0; k < 3; ++k)
                        p[k] = p[k] * (1.0f - t) + src.positions[i][k] * t;
                }
            }
        }
    }
    if (ik)
        add_resolver_ik_rules(*ik, m, params, index, cycle, w, time);
    layers(out, false, cycle, w, depth);
    if (locked)
        restore_resolver_locks(m, out, locks);
}

} // namespace

void accumulate_resolver_sequence_ordinary(const Model& m, Word mask, ResolverStudioPose params,
                                           Index index, float cycle, float weight, float time,
                                           Pose pose, ResolverIKContext* ik) {
    if (!valid_sequence(m.model, index))
        return;
    const auto seq = resolver_sequence_ordinary(m.model, index);
    Sequence{m, mask, params, time, index, seq, count_bones(m, pose), get(seq.studio, seq.offset + 12),
             ik}
        .accumulate(pose, cycle, weight, 0);
}

namespace {
template <class Run> void ordered_layers(const ResolverMatrixAnimation& a, const Run& run) {
    // 414C88A6..414C89FB. The first loop stores ordinals by order. The
    // second loop only tests occupancy and reads the row at that order.
    std::array<bool, 13> occupied{};
    for (Word i = 0; i < 13; ++i) {
        const auto row = i * 0x38;
        if (0.0f >= load<float>(a.layers, row + 0x20))
            continue;
        const auto slot = get(a.layers, row + 0x14);
        if (slot < 13)
            occupied[slot] = true;
    }
    for (Word i = 0; i < 13; ++i) {
        if (!occupied[i])
            continue;
        const auto row = i * 0x38;
        run(load<Index>(a.layers, row + 0x18), load<float>(a.layers, row + 0x2C),
            load<float>(a.layers, row + 0x20));
    }
}

// 414CCBA0 calls 41B737F0 for each mapped parameter. That helper wraps
// cyclic values before division. It does not clamp the resulting fraction.
void remap_parameters(Image job, const Model& m, const ResolverMatrixMerge& merge,
                      ResolverStudioPose params) {
    if (merge.pairs.empty())
        return;
    for (Word i = 0; i < 24; ++i) {
        const auto key = checked(merge.pose_indices, i);
        if (key == -1)
            continue;
        if (key < 0 || key >= 24)
            throw std::out_of_range("invalid resolver merge parameter");
        const auto destination = static_cast<Word>(key);
        float v = pose_value(m.model, params, i);
        const auto [low, high, loop] = pose_range(merge.secondary.model, destination);
        if (loop != 0) {
            const auto offset = (high + low + loop) * -0.5f;
            v -= loop * std::floor((loop + v + offset) / loop);
        }
        put(job, 0x94 + 4 * destination, std::bit_cast<Word>((v - low) / (high - low)));
    }
}

void copy_rules(ResolverIKContext& dest, const ResolverIKContext& source,
                std::span<const std::uint16_t> ik_bones) {
    // 107ECA41..CA82 empties the receiving chains before the copy.
    dest.rules.clear();
    for (auto rule : source.rules) {
        if (!rule.release) {
            const auto bone = checked(ik_bones, static_cast<Word>(rule.relative_bone));
            if (bone >= 256)
                continue;
            rule.relative_bone = bone;
        }
        dest.rules.push_back(rule);
    }
}

template <class Run>
void merged_layers(Image job, const Model& m, const ResolverMatrixAnimation& a,
                   const ResolverMatrixMerge& merge, Pose pose, ResolverStudioPose params, float time,
                   const Run& run) {
    constexpr Word mask = 0x40000;
    const auto& secondary = merge.secondary;
    remap_parameters(job, m, merge, params);
    const auto mapped = load<std::array<float, 24>>(job, 0x94);
    Frame overlay{};
    ResolverIKContext context{mask};
    initialize_resolver_bones(secondary, mask, overlay.view());
    const Word count = job[0x33] == std::byte{} ? 12 : 13;
    for (Word i = 0; i < count; ++i) {
        const auto row = i * 0x38;
        const auto sequence = load<Index>(a.layers, row + 0x18);
        if (sequence < 2)
            continue;
        const auto weight = load<float>(a.layers, row + 0x20);
        if (0.0f >= weight)
            continue;
        const auto alt = load<Index>(a.layers, row + 0x10);
        const auto cycle = load<float>(a.layers, row + 0x2C);
        if (alt <= 0 || alt >= load<Index>(secondary.model.studio, 0xBC)) {
            run(sequence, cycle, weight);
            continue;
        }
        for (const auto& [dest, src] : merge.pairs) {
            if (!(checked(secondary.flags, dest) & mask))
                continue;
            overlay.positions.at(dest) = checked(pose.positions, src);
            overlay.rotations.at(dest) = checked(pose.rotations, src);
        }
        if (a.ik)
            add_resolver_ik_rules(*a.ik, m, params, sequence, cycle, weight, time);
        accumulate_resolver_sequence_ordinary(secondary, mask, mapped, alt, cycle, weight, time,
                                              overlay.view(), &context);
        for (const auto& [src, dest] : merge.pairs) {
            if (!(checked(secondary.flags, src) & mask))
                continue;
            checked(pose.positions, dest) = overlay.positions.at(src);
            checked(pose.rotations, dest) = overlay.rotations.at(src);
        }
        if (a.ik)
            copy_rules(*a.ik, context, merge.ik_bones);
    }
}

void animate(Image writable, View job, const Model& m, const ResolverMatrixAnimation& a, Pose pose,
             const ResolverMatrixMerge* merge) {
    const Word mask = get(job, 0x2C);
    const auto params = load<std::array<float, 24>>(job, 0x34);
    const auto time = load<float>(job, 0xF8);
    initialize_resolver_bones(m, mask, pose);
    const auto run = [&](Index index, float cycle, float weight) {
        accumulate_resolver_sequence_ordinary(m, mask, params, index, cycle, weight, time, pose, a.ik);
    };
    // Both initial calls (414C670C, 414C7258) explicitly pass null IK.
    accumulate_resolver_sequence_ordinary(m, mask, params, a.sequence, a.cycle, 1, time, pose);
    if (merge)
        merged_layers(writable, m, a, *merge, pose, params, time, run);
    else
        ordered_layers(a, run);

    // Autoplay uses a separate context at 414C8062 / 414C8C6C if the
    // outer IK field was populated, and null at 414C81EB / 414C8DEB otherwise.
    ResolverIKContext autoplay{mask};
    for (const Index index : a.autoplay) {
        if (!valid_sequence(m.model, index))
            continue;
        const auto seq = resolver_sequence_ordinary(m.model, index);
        if (!(get(seq.studio, seq.offset + 12) & 8))
            continue;
        const auto cycle = real_time_cycle(m.model, index, params, time);
        accumulate_resolver_sequence_ordinary(m, mask, params, index, cycle, 1, time, pose,
                                              a.ik ? &autoplay : nullptr);
    }
    apply_resolver_controllers_ordinary(m, mask, a.controllers, pose);
}
} // namespace

void animate_resolver_bones_ordinary(View job, const Model& m, const ResolverMatrixAnimation& a,
                                     Pose pose) {
    animate({}, job, m, a, pose, nullptr);
}

void animate_resolver_merged_bones_ordinary(Image job, const Model& m, const ResolverMatrixAnimation& a,
                                            const ResolverMatrixMerge& merge, Pose pose) {
    animate(job, job, m, a, pose, &merge);
}

bool resolver_matrix_merge_available(View actor, std::span<const ResolverAnimationEntity> entities,
                                     View active_weapon, View world_model) {
    const auto resolve = [&](Word handle) {
        const auto i = handle & 0xFFFF;
        if (handle == 0xFFFFFFFF || i >= entities.size())
            return Word{};
        const auto cell = entities[i];
        return cell.serial == (handle >> 16) ? cell.token : Word{};
    };
    return get(actor, 0x9960) && resolve(get(actor, 0x2F08)) && resolve(get(active_weapon, 0x3264)) &&
           get(world_model, 0x2950) && get(world_model, 0x2910);
}

namespace {
std::string_view studio_name(View h, Word entry) {
    const Word at = relative(h, entry, 0);
    const auto begin = reinterpret_cast<const char*>(h.data() + at);
    const auto end = static_cast<const char*>(std::memchr(begin, 0, h.size() - at));
    if (!end)
        throw std::out_of_range("unterminated resolver studio name");
    return {begin, static_cast<std::size_t>(end - begin)};
}

// 107E0A00 searches the sorted byte indices in the model. Its comparison
// at 109962C0 folds only ASCII uppercase letters.
Index find_bone(View h, std::string_view target) {
    const auto fold = [](unsigned char ch) { return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch; };
    const auto compare = [&](std::string_view name) {
        for (std::size_t j = 0; j < std::min(target.size(), name.size()); ++j) {
            const int d = fold(name[j]) - fold(target[j]);
            if (d)
                return d;
        }
        return name.size() == target.size() ? 0 : name.size() < target.size() ? -1 : 1;
    };
    const Word table = get(h, 0x16C);
    Index low = 0, high = load<Index>(h, 0x9C) - 1;
    while (low <= high) {
        const auto k = (low + high) / 2;
        const auto bone = load<std::uint8_t>(h, table + static_cast<Word>(k));
        const int cmp = compare(studio_name(h, relative(h, 0, 0xA0, bone, 0xD8)));
        if (!cmp)
            return bone;
        if (cmp < 0)
            low = k + 1;
        else
            high = k - 1;
    }
    return -1;
}

void mark_parents(const Model& m, std::vector<Word>& flags, Word i) {
    if (flags.at(i) & 0x40000)
        return;
    for (Word links = 0; links < limit; ++links) {
        flags.at(i) |= 0x40000;
        const auto parent = checked(m.parents, i);
        if (parent == -1)
            return;
        i = static_cast<Word>(parent);
    }
    throw std::out_of_range("cyclic resolver bone hierarchy");
}

Word pose_count(const ResolverStudioModel& m) {
    const Word n = m.groups.empty() ? get(m.studio, 0x12C) : static_cast<Word>(m.poses.size());
    return std::min(n, Word{24});
}
} // namespace

ResolverMergeCache build_resolver_merge_cache(const Model& primary, const Model& secondary) {
    const auto h = primary.model.studio, v = secondary.model.studio;
    const Word n = get(h, 0x9C), count = get(v, 0x9C);
    if (n > limit || count > limit || n > primary.flags.size() || count > secondary.flags.size())
        throw std::out_of_range("invalid resolver merge bone count");
    ResolverMergeCache cache{};
    cache.primary_flags.assign(primary.flags.begin(), primary.flags.end());
    cache.secondary_flags.assign(secondary.flags.begin(), secondary.flags.end());
    cache.pose_indices.fill(-1);
    cache.ik_bones.fill(0xFFFF);
    for (Word i = 0; i < count; ++i) {
        const auto target = studio_name(v, relative(v, 0, 0xA0, i, 0xD8));
        const auto bone = find_bone(h, target);
        if (bone < 0)
            continue;
        const auto match = static_cast<std::uint16_t>(bone);
        cache.ik_bones[i] = match;
        cache.pairs.push_back({static_cast<std::uint16_t>(i), match});
        mark_parents(primary, cache.primary_flags, match);
        mark_parents(secondary, cache.secondary_flags, i);
    }
    for (Word i = 0; i < pose_count(primary.model); ++i) {
        const auto [a, x] = pose_descriptor(primary.model, i);
        const auto name = studio_name(a, x);
        for (Word j = 0; j < pose_count(secondary.model); ++j) {
            const auto [b, y] = pose_descriptor(secondary.model, j);
            if (name == studio_name(b, y)) {
                cache.pose_indices[i] = static_cast<Index>(j);
                break;
            }
        }
    }
    return cache;
}

ResolverMatrixModel ResolverMergeCache::primary(Model model) const {
    model.flags = primary_flags;
    return model;
}

ResolverMatrixMerge ResolverMergeCache::view(Model secondary) const {
    secondary.flags = secondary_flags;
    return {secondary, pairs, pose_indices, ik_bones};
}

} // namespace fc
