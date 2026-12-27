#include "fc/resolver_motion.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <emmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;
using I = std::int32_t;
using Vec = std::array<float, 3>;
using Clips = std::array<ResolverBlendClip, 4>;
using Ref = ResolverStudioRef;
using Model = ResolverStudioModel;
using Pose = ResolverStudioPose;

float scalar(Word value) {
    return std::bit_cast<float>(value);
}

Word bits(float value) {
    return std::bit_cast<Word>(value);
}

I integer(View v, std::size_t offset) {
    return std::bit_cast<I>(get(v, offset));
}

float real(View v, std::size_t offset) {
    return scalar(get(v, offset));
}

I small(View v, std::size_t offset) {
    require_size(v, offset, 2);
    std::int16_t result;
    std::memcpy(&result, v.data() + offset, 2);
    return result;
}

template <class T, std::size_t N> const T& checked(std::span<const T, N> values, std::size_t index) {
    if (index >= values.size())
        throw std::out_of_range("resolver studio index");
    return values[index];
}

Word at(const Ref& ref, std::size_t offset) {
    return get(ref.studio, ref.offset + offset);
}

float value(const Ref& ref, std::size_t offset) {
    return scalar(at(ref, offset));
}

// 1036B600, 1024DB80 and 1036B690. Only the sequence and clip accessors
// substitute local row zero on an invalid index. Pose indices are direct.
Ref descriptor(const Model& m, std::span<const ResolverStudioIndex> table, I index, Word count_offset,
               Word stride) {
    ResolverStudioIndex source{0, index};
    if (!m.groups.empty()) {
        if (count_offset == 0xBC && static_cast<Word>(index) >= table.size())
            index = 0;
        source = checked(table, static_cast<Word>(index));
    }
    const auto v = source.group == 0 ? m.studio : checked(m.groups, source.group).studio;
    const auto count = integer(v, count_offset);
    if (source.index < 0 || source.index >= count) {
        if (count <= 0 || count_offset == 0x12C)
            throw std::out_of_range("resolver studio descriptor");
        source.index = 0;
    }
    const auto start = get(v, count_offset + 4) + static_cast<Word>(source.index) * stride;
    require_size(v, start, stride);
    return {v, source.group, source.index, start};
}

std::size_t sequence_count(const Model& m) {
    if (!m.groups.empty())
        return m.sequences.size();
    return m.studio.empty() ? 0u : static_cast<Word>(std::max(0, integer(m.studio, 0xBC)));
}

I master_pose(const Model& m, Word group, I index) {
    if (index == -1 || m.groups.empty())
        return index;
    return checked(checked(m.groups, group).poses, static_cast<Word>(index));
}

float clamped(float x) {
    return x < 0 ? 0.0f : x > 1 ? 1.0f : x;
}

// 107DE2B0. The keyed branch searches in physical parameter units. The
// uniform branch first transforms both sequence endpoints into pose space.
ResolverStudioAxis axis(const Model& m, const Ref& seq, Pose pose, Word d) {
    if (d > 1)
        throw std::out_of_range("resolver blend dimension");
    const auto local = integer(seq.studio, seq.offset + 0x4C + d * 4);
    const auto key = master_pose(m, seq.group, local);
    if (key == -1)
        return {};
    const auto p = descriptor(m, m.poses, key, 0x12C, 20);
    const auto lo = value(p, 8), hi = value(p, 12), loop = value(p, 16);
    float x = checked(pose, static_cast<Word>(key));
    if (loop != 0) {
        const float center = ((hi + lo) + loop) * 0.5f;
        x -= std::floor(((loop - center) + x) / loop) * loop;
    }
    const auto n = integer(seq.studio, seq.offset + 0x44 + d * 4);
    const auto keys = at(seq, 0xA0);
    if (!keys) {
        const float scale = 1.0f / (hi - lo);
        const float first = (value(seq, 0x54 + d * 4) - lo) * scale;
        const float last = (value(seq, 0x5C + d * 4) - lo) * scale;
        const float u = clamped((x - first) / (last - first));
        if (n <= 2)
            return {0, u};
        const auto across = static_cast<float>(n - 1) * u;
        I i = _mm_cvttss_si32(_mm_set_ss(across));
        if (i == n - 1)
            i = n - 2;
        return {i, across - static_cast<float>(i)};
    }
    const auto physical = (hi - lo) * x + lo;
    auto offset = static_cast<std::size_t>(keys) + 4u * d * at(seq, 0x44);
    I i = 0;
    for (;;) {
        const float a = value(seq, offset);
        const float u = (physical - a) / (value(seq, offset + 4) - a);
        if (!(u > 1) || n <= 2 || i >= n - 2)
            return {i, clamped(u)};
        offset += 4;
        ++i;
    }
}

Clips blend(const Model& m, const Ref& seq, Pose pose) {
    const auto x = axis(m, seq, pose, 0), y = axis(m, seq, pose, 1);
    const auto nx = integer(seq.studio, seq.offset + 0x44);
    const auto ny = integer(seq.studio, seq.offset + 0x48);
    if (nx < 1 || ny < 1 || x.index < 0 || y.index < 0)
        throw std::out_of_range("invalid resolver blend grid");
    Clips result{};
    for (Word i = 0; i < 4; ++i) {
        const auto col = std::min(nx - 1, x.index + static_cast<I>(i & 1));
        const auto row = std::min(ny - 1, y.index + static_cast<I>(i >> 1));
        const auto id = static_cast<std::size_t>(row) * nx + col;
        auto clip = small(seq.studio, seq.offset + at(seq, 0x3C) + 2 * id);
        if (!m.groups.empty())
            clip = checked(checked(m.groups, seq.group).animations, static_cast<Word>(clip));
        const auto wx = (i & 1) ? x.fraction : 1 - x.fraction;
        const auto wy = (i & 2) ? y.fraction : 1 - y.fraction;
        result[i] = {descriptor(m, m.animations, clip, 0xB4, 100), wx * wy};
    }
    return result;
}

float rate(const Clips& clips) {
    float hz = 0;
    for (const auto& clip : clips) {
        if (!(clip.weight > 0))
            continue;
        const auto frames = integer(clip.studio, clip.offset + 16);
        if (frames > 1)
            hz += (value(clip, 8) / static_cast<float>(frames - 1)) * clip.weight;
    }
    return hz;
}

struct Position {
    Vec point{};
    float yaw{};
};

// 107E0100. Each finished segment supplies an absolute endpoint. The active
// segment uses an integral of linearly varying speed, even at the last frame.
Position position(const Ref& clip, float cycle) {
    Position out;
    float previous = 0;
    const auto frame = static_cast<float>(integer(clip.studio, clip.offset + 16) - 1) * cycle;
    const auto count = integer(clip.studio, clip.offset + 0x14);
    for (I i = 0; i < count; ++i) {
        const auto row = at(clip, 0x18) + 44u * i;
        const auto end = static_cast<float>(integer(clip.studio, clip.offset + row));
        if (end >= frame) {
            const float t = (frame - previous) / (end - previous);
            const float initial = value(clip, row + 8);
            const float length = ((value(clip, row + 12) - initial) * 0.5f * t + initial) * t;
            for (Word j = 0; j < 3; ++j)
                out.point[j] += value(clip, row + 20 + 4 * j) * length;
            out.yaw = value(clip, row + 16) * t + (1 - t) * out.yaw;
            break;
        }
        for (Word j = 0; j < 3; ++j)
            out.point[j] = value(clip, row + 32 + 4 * j);
        out.yaw = value(clip, row + 16);
        previous = end;
    }
    return out;
}

Vec movement(const Clips& clips, bool& moved) {
    Vec out{};
    moved = false;
    for (const auto& clip : clips) {
        if (clip.weight == 0 || !at(clip, 0x14))
            continue;
        moved = true;
        const auto a = position(clip, 0), b = position(clip, 1);
        const float radians = -a.yaw * scalar(0x3C8EFA35u);
        float s, c;
#if defined(_MSC_VER) && defined(_M_IX86)
        // Client 107E031E stores the pair directly as two binary32 words.
        if (!(std::fabs(radians) < 0x1p63f))
            throw std::domain_error("movement rotation outside FSINCOS range");
        __asm {
            fld dword ptr [radians]
            fsincos
            fstp dword ptr [c]
            fstp dword ptr [s]
        }
#else
        s = static_cast<float>(std::sin(static_cast<double>(radians)));
        c = static_cast<float>(std::cos(static_cast<double>(radians)));
#endif
        const auto x = b.point[0] - a.point[0], y = b.point[1] - a.point[1];
        out[0] += (x * c - y * s) * clip.weight;
        out[1] += (y * c + x * s) * clip.weight;
        out[2] += (b.point[2] - a.point[2]) * clip.weight;
    }
    return out;
}

// Both 107DFCC0 and 107E0370 mix only the directly referenced sequence.
// The animation weight at +9C belongs to the parent sequence.
template <class Mix> void layers(const Model& m, const Ref& seq, Pose pose, Mix mix) {
    const auto count = integer(seq.studio, seq.offset + 0x94);
    for (I i = 0; i < count; ++i) {
        const auto layer = seq.offset + at(seq, 0x98) + 24u * i;
        const auto flags = get(seq.studio, layer + 4);
        if ((flags & 0x1000) || !(flags & 0x4000) || real(seq.studio, layer + 8) != 0 ||
            real(seq.studio, layer + 20) != 0)
            continue;
        auto index = small(seq.studio, layer);
        if (!m.groups.empty())
            index = checked(checked(m.groups, seq.group).sequences, static_cast<Word>(index));
        const auto sub = resolver_sequence_ordinary(m, index);
        const auto key = master_pose(m, sub.group, small(seq.studio, layer + 2));
        if (key == -1)
            continue;
        const auto p = descriptor(m, m.poses, key, 0x12C, 20);
        const auto lo = value(p, 8);
        const auto x = (value(p, 12) - lo) * checked(pose, static_cast<Word>(key)) + lo;
        const auto first = real(seq.studio, layer + 12);
        float w = (x - first) / (real(seq.studio, layer + 16) - first);
        w = w < 0 ? 0 : w < 1 ? w : 1;
        if (flags & 0x40) {
            const auto square = w * w;
            w = square * 3 - square * 2 * w;
        }
        w *= value(seq, at(seq, 0x9C));
        if (w != 0)
            mix(blend(m, sub, pose), w);
    }
}
} // namespace

ResolverStudioRef resolver_sequence_ordinary(const Model& m, I index) {
    return descriptor(m, m.sequences, index, 0xBC, 212);
}

ResolverStudioAxis resolver_blend_axis_ordinary(const Model& m, I sequence, Pose pose, Word d) {
    return axis(m, resolver_sequence_ordinary(m, sequence), pose, d);
}

Clips resolver_sequence_blend_ordinary(const Model& m, I sequence, Pose pose) {
    if (static_cast<Word>(sequence) >= sequence_count(m))
        return {};
    return blend(m, resolver_sequence_ordinary(m, sequence), pose);
}

float resolver_sequence_rate_ordinary(const Model& m, I sequence, Pose pose) {
    if (m.studio.empty())
        return 0;
    const auto seq = resolver_sequence_ordinary(m, sequence);
    auto result = rate(resolver_sequence_blend_ordinary(m, sequence, pose));
    layers(m, seq, pose, [&](const Clips& clips, float weight) {
        const float sub = rate(clips);
        if (sub != 0)
            result += (sub - result) * weight;
    });
    return result;
}

Vec resolver_sequence_motion_ordinary(const Model& m, I sequence, Pose pose) {
    if (static_cast<Word>(sequence) >= sequence_count(m))
        return {};
    if (m.groups.empty() && get(m.studio, 0x150))
        throw UnsupportedResolverSamplePath("missing loaded virtual studio groups");
    const auto seq = resolver_sequence_ordinary(m, sequence);
    bool moved;
    auto result = movement(blend(m, seq, pose), moved);
    layers(m, seq, pose, [&](const Clips& clips, float weight) {
        const auto sub = movement(clips, moved);
        if (moved)
            for (Word j = 0; j < 3; ++j)
                result[j] += (sub[j] - result[j]) * weight;
    });
    return result;
}

ResolverStudioSamples::ResolverStudioSamples(Word token, const Model& model)
    : token_(token), model_(model) {
}

Word ResolverStudioSamples::state_41b70930(Word actor) {
    return read_word(actor + 0x9960);
}

float ResolverStudioSamples::sequence_41b65a10(Word actor, Word token, Word sequence) {
    if (token != token_)
        throw UnsupportedResolverSamplePath("unbound resolver studio");
    std::array<float, 24> pose{};
    for (Word i = 0; i < pose.size(); ++i)
        pose[i] = scalar(read_word(actor + 0x2778 + i * 4));
    return resolver_sequence_rate_ordinary(model_, std::bit_cast<I>(sequence), pose);
}

void ResolverStudioSamples::vector_41b74940(Word, Word token, Word sequence,
                                            std::array<float, 24>& parameters, Vec& output) {
    output = {};
    if (token != token_)
        throw UnsupportedResolverSamplePath("unbound resolver studio");
    output = resolver_sequence_motion_ordinary(model_, std::bit_cast<I>(sequence), parameters);
}

std::uint16_t ResolverStudioSamples::classify_float_bits(Word x) {
    const auto exponent = x & 0x7F800000u;
    if (exponent == 0x7F800000u)
        return (x & 0x7FFFFFu) ? 2 : 1;
    return exponent ? 0xFFFF : (x & 0x7FFFFFu) ? 0xFFFE : 0;
}

Word ResolverStudioSamples::fmod_return_bits(double x, double y) {
    return bits(static_cast<float>(std::fmod(x, y)));
}

Word ResolverStudioSamples::atan2_return_bits(double y, double x) {
    return bits(static_cast<float>(std::atan2(y, x)));
}

Word ResolverStudioSamples::power_return_bits(double x, double y) {
    return bits(static_cast<float>(std::pow(x, y)));
}

double ResolverStudioSamples::acos_return(double value) {
#if defined(_MSC_VER) && defined(_M_IX86)
    // The pinned CRT's 42047673..42047681 path forms the ordinate
    // in 53-bit precision and uses FPATAN. The caller saves all 64
    // result bits before converting both turns to binary32 together.
    if (std::fabs(value) <= 1.0) {
        const double ordinate = std::sqrt((1.0 + value) * (1.0 - value));
        double result;
        __asm {
            fld qword ptr [ordinate]
            fld qword ptr [value]
            fpatan
            fstp qword ptr [result]
        }
        return result;
    }
#endif
    return std::acos(value);
}
} // namespace fc
