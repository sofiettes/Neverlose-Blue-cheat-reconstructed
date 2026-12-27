#include "fc/resolver_trace.hpp"
#include "fc/client_capsule_geometry.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace fc {
namespace {

using Word = std::uint32_t;
using Offset = std::uint64_t;
using Bytes = std::span<const std::byte>;
using Vec = std::array<float, 3>;
using Matrix = ResolverClientMatrix;

struct Ray {
    Vec start, delta;
};

struct Hit {
    float fraction{1.0f};
    Word group{};
    bool inside{};
    bool found{};
};

template <class T> T load(Bytes data, Offset offset) {
    if (offset > data.size() || data.size() - offset < sizeof(T))
        throw std::out_of_range("resolver trace field outside the supplied model");
    T value;
    std::memcpy(&value, data.data() + static_cast<std::size_t>(offset), sizeof(value));
    return value;
}

Vec subtract(const Vec& a, const Vec& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

Vec multiply(const Vec& a, float scalar) {
    return {a[0] * scalar, a[1] * scalar, a[2] * scalar};
}

Vec along(const Ray& r, float fraction) {
    return {r.start[0] + r.delta[0] * fraction, r.start[1] + r.delta[1] * fraction,
            r.start[2] + r.delta[2] * fraction};
}

Vec transform(const Matrix& m, const Vec& v) {
    Vec out;
    for (unsigned i = 0; i < 3; ++i)
        out[i] = ((m[i][0] * v[0] + m[i][1] * v[1]) + m[i][2] * v[2]) + m[i][3];
    return out;
}

Vec project(const Matrix& m, const Vec& v) {
    Vec out;
    for (unsigned i = 0; i < 3; ++i)
        out[i] = (m[1][i] * v[1] + m[0][i] * v[0]) + m[2][i] * v[2];
    return out;
}

struct Trig {
    float s, c;
};

Trig trig(float degrees) {
    const float radians = degrees * std::bit_cast<float>(0x3C8EFA35u);
    if (!(std::abs(radians) < 0x1p63f))
        throw std::domain_error("resolver hitbox rotation outside FSINCOS range");
#if defined(_MSC_VER) && defined(_M_IX86)
    float sine, cosine;
    __asm {
        fld dword ptr [radians]
        fsincos
        fstp dword ptr [cosine]
        fstp dword ptr [sine]
    }
    return {sine, cosine};
#else
    return {std::sin(radians), std::cos(radians)};
#endif
}

} // namespace

ResolverClientMatrix resolver_client_angle_matrix_ordinary(std::array<float, 3> angles) {
    const auto y = trig(angles[1]);
    const auto p = trig(angles[0]);
    const auto r = trig(angles[2]);
    return {{{p.c * y.c, (r.s * p.s) * y.c - r.c * y.s, (r.c * p.s) * y.c + r.s * y.s, 0},
             {p.c * y.s, (r.s * p.s) * y.s + r.c * y.c, (r.c * p.s) * y.s - r.s * y.c, 0},
             {-p.s, r.s * p.c, r.c * p.c, 0}}};
}

// 413FC666..413FC820. Rows zero and one add the X contribution first.
// The third row pairs Z with the translation instead. The inverse scale
// is applied after each composition, even on repeated bone indices.
Matrix compose_resolver_row_ordinary(const Matrix& left, const Matrix& right, Vec origin, float scale) {
    Matrix out;
    const bool adjust = scale > 1.0f + 0x1p-23f || scale < 1.0f - 0x1p-23f;
    const auto inverse = 1.0f / scale;
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            const float t = j == 3 ? left[i][3] : 0.0f;
            const float x = left[i][0] * right[0][j];
            const float y = left[i][1] * right[1][j];
            const float z = left[i][2] * right[2][j];
            out[i][j] = i == 2 ? (z + t) + (y + x) : (t + x) + (z + y);
        }
        if (adjust) {
            out[i][3] = (out[i][3] - origin[i]) * inverse + origin[i];
            for (unsigned j = 0; j < 3; ++j)
                out[i][j] *= inverse;
        }
    }
    return out;
}

namespace {

// Client 1086A2B0. The order of the three products in the concatenation
// differs from the later point transform.
Matrix orient(const Matrix& bone, Vec angles) {
    const auto rotation = resolver_client_angle_matrix_ordinary(angles);
    Matrix out;
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            const auto zy = bone[i][2] * rotation[2][j] + bone[i][1] * rotation[1][j];
            out[i][j] = (zy + bone[i][0] * rotation[0][j]) + (j == 3 ? bone[i][3] : 0.0f);
        }
    }
    return out;
}

// 107DF3F3..641. The client transforms both the ray and the matrix around
// the render origin. Recreating the scaled end then subtracting the new
// start preserves the extra binary32 rounding.
void rescale(Ray& ray, Matrix& matrix, const Vec& origin, float scale) {
    if (!(scale < 1.0f - 0x1p-23f || scale > 1.0f + 0x1p-23f))
        return;
    const float inverse = 1.0f / scale;
    for (unsigned i = 0; i < 3; ++i) {
        auto& row = matrix[i];
        row[3] = origin[i] + (row[3] - origin[i]) * inverse;
        for (unsigned j = 0; j < 3; ++j)
            row[j] *= inverse;
        ray.start[i] = origin[i] + (ray.start[i] - origin[i]) * inverse;
        ray.delta[i] = (ray.delta[i] * inverse + ray.start[i]) - ray.start[i];
    }
}

// Both 107DE900 and 414F3C90 shorten the ray to this group's previous
// fraction before 10876D60. A relative hit at the end cannot replace it.
bool capsule(Hit& current, const Ray& ray, Vec a, Vec b, float radius) {
    const std::array<float, 6> endpoints{a[0], a[1], a[2], b[0], b[1], b[2]};
    ClientCapsuleResult result{};
    result[2] = 0x80;
    result[3] = 0x3F;
    trace_client_capsule_ordinary(result, std::bit_cast<ShotPairBits3>(ray.start),
                                  std::bit_cast<ShotPairBits3>(multiply(ray.delta, current.fraction)),
                                  std::bit_cast<std::array<Word, 6>>(endpoints),
                                  std::bit_cast<Word>(radius));
    float relative;
    std::memcpy(&relative, result.data(), sizeof(relative));
    if (!(relative < 1.0f))
        return false;
    current.fraction *= relative;
    if (result[0x20])
        current.inside = true;
    return true;
}

// 1028EA30 and 1028EB60. For these callers the plane tolerance is zero.
bool planes(Hit& current, Vec start, Vec delta, Vec lo, Vec hi) {
    float enter = -1.0f, leave = 1.0f;
    bool inside = true;
    for (unsigned face = 0; face < 6; ++face) {
        const auto i = face % 3;
        const float a = face < 3 ? lo[i] - start[i] : start[i] - hi[i];
        const float b = face < 3 ? a - delta[i] : delta[i] + a;
        if (a > 0 && b > 0)
            return false;
        if (a <= 0 && b <= 0)
            continue;
        if (a > 0)
            inside = false;
        if (a > b) {
            const float ratio = (a > 0 ? a : 0.0f) / (a - b);
            if (ratio > enter)
                enter = ratio;
        } else {
            const float ratio = a / (a - b);
            if (ratio < leave)
                leave = ratio;
        }
    }
    if (leave > enter && enter >= 0)
        current.fraction *= enter;
    else if (inside)
        current.fraction = 0;
    else
        return false;
    current.inside = inside;
    return true;
}

bool box(Hit& current, const Ray& ray, const Matrix& m, Vec lo, Vec hi) {
    // 107DEB31..EEAD tests the shortened segment against the three local
    // axes and three cross axes before running the plane walk.
    const auto center = multiply({lo[0] + hi[0], lo[1] + hi[1], lo[2] + hi[2]}, 0.5f);
    const auto extents = subtract(hi, center);
    const auto half = multiply(ray.delta, current.fraction * 0.5f);
    const auto offset = subtract(along({ray.start, half}, 1.0f), transform(m, center));
    const auto local_half = project(m, half);
    const auto local_offset = project(m, offset);
    for (unsigned i = 0; i < 3; ++i)
        if (std::abs(local_offset[i]) > extents[i] + std::abs(local_half[i]))
            return false;
    const Vec cross{half[1] * offset[2] - half[2] * offset[1],
                    half[2] * offset[0] - half[0] * offset[2],
                    half[0] * offset[1] - half[1] * offset[0]};
    const auto local_cross = project(m, cross);
    for (unsigned i = 0; i < 3; ++i) {
        const auto j = (i + 1) % 3, k = (i + 2) % 3;
        const auto radius = std::abs(local_half[j]) * extents[k] + std::abs(local_half[k]) * extents[j];
        if (std::abs(local_cross[i]) > (radius > 0.01f ? radius : 0.01f))
            return false;
    }
    const Vec translation{m[0][3], m[1][3], m[2][3]};
    return planes(current, project(m, subtract(ray.start, translation)), multiply(local_half, 2.0f), lo,
                  hi);
}

// 107DF33D switch table 107DF84C. The seven 5C-byte records retain
// separate fractions. Their final priority does not sort by distance.
unsigned category(Word group) {
    switch (group) {
        case 1:
            return 0;
        case 3:
            return 1;
        case 2:
            return 2;
        case 8:
            return 3;
        case 4:
        case 5:
            return 4;
        case 6:
        case 7:
            return 6;
        default:
            return 5;
    }
}

Hit studio_trace(const ResolverTraceModel& model, Ray ray, Word mask, Offset set, Word count) {
    const auto studio = model.studio;
    const auto bones = load<Word>(studio, 0xA0);
    const auto rows = set + load<Word>(studio, set + 8);
    const auto scale = model.scale_mode && load<Word>(studio, 0x9C) != 1 ? 1.0f : model.scale;
    std::array<Hit, 7> groups{};
    for (Word i = 0; i < count; ++i) {
        const auto row = rows + Offset{i} * 0x44;
        const auto bone = load<Word>(studio, row);
        const auto contents = load<Word>(studio, bones + Offset{bone} * 0xD8 + 0xB4);
        if (!(contents & mask))
            continue;
        if (bone >= 256)
            throw std::out_of_range("resolver bone outside matrix pointer array");
        const auto group = load<Word>(studio, row + 4);
        auto& hit = groups[category(group)];
        const auto base = load<Matrix>(model.matrices, Offset{bone} * 0x30);
        auto matrix = orient(base, load<Vec>(studio, row + 0x24));
        auto scaled = ray;
        rescale(scaled, matrix, model.origin, scale);
        const auto lo = load<Vec>(studio, row + 8);
        const auto hi = load<Vec>(studio, row + 0x14);
        const auto radius = load<float>(studio, row + 0x30);
        const bool improved =
            radius > 0 ? capsule(hit, scaled, transform(matrix, lo), transform(matrix, hi), radius)
                       : box(hit, scaled, matrix, lo, hi);
        if (improved) {
            hit.found = true;
            hit.group = group;
        }
    }
    if (groups[0].fraction > groups[1].fraction || groups[0].fraction > groups[2].fraction)
        groups[0].found = false;
    for (const auto& hit : groups)
        if (hit.found)
            return hit;
    return {};
}

// Engine 1020B105 and 101DE510. First intersect the unpadded box. Only
// axes crossed by the segment take part in the second, padded interval.
Hit bounds_trace(const ResolverTraceBounds& bounds, const Ray& ray) {
    constexpr float maximum = std::numeric_limits<float>::max();
    float enter = 0, leave = 1, padded_enter = 0, padded_leave = 1;
    bool inside = true;
    for (unsigned i = 0; i < 3; ++i) {
        const auto lo = (bounds.origin[i] + bounds.minimum[i]) - ray.start[i];
        const auto hi = (bounds.origin[i] + bounds.maximum[i]) - ray.start[i];
        const auto d = ray.delta[i];
        if ((lo > 0 && lo > d) || (hi < 0 && hi < d))
            return {};
        if (lo > 0 || hi < 0)
            inside = false;
        if ((lo > d) == (lo > 0) && (hi < d) == (hi < 0))
            continue;
        const auto inverse = d == 0 ? maximum : 1.0f / d;
        const auto a = lo * inverse, b = hi * inverse;
        enter = std::max(enter, std::min(a, b));
        leave = std::min(leave, std::max(a, b));
        const auto pa = (lo - 0.03125f) * inverse, pb = (hi + 0.03125f) * inverse;
        padded_enter = std::max(padded_enter, std::min(pa, pb));
        padded_leave = std::min(padded_leave, std::max(pa, pb));
    }
    if (enter > leave || padded_enter > padded_leave)
        return {};
    return {inside ? 0.0f : padded_enter, 0, inside, true};
}

} // namespace

std::optional<float> clip_resolver_hitbox_ordinary(const ShotPairRay& input,
                                                   const ResolverClientMatrix& m,
                                                   std::span<const std::byte> hitbox,
                                                   float previous_fraction) {
    const Ray ray{std::bit_cast<Vec>(input.start), std::bit_cast<Vec>(input.delta)};
    Hit hit{previous_fraction};
    const auto lo = load<Vec>(hitbox, 8);
    const auto hi = load<Vec>(hitbox, 0x14);
    const auto radius = load<float>(hitbox, 0x30);
    if (radius <= 0) {
        const Vec translation{m[0][3], m[1][3], m[2][3]};
        const auto start = project(m, subtract(ray.start, translation));
        const auto half = multiply(project(m, ray.delta), 0.5f * previous_fraction);
        if (!planes(hit, start, multiply(half, 2.0f), lo, hi))
            return {};
    } else {
        // 414F3D7B..3DDC packs low XYZ and high X into the first SIMD
        // result. The translation joins the Z and X products respectively.
        Vec a, b;
        for (unsigned i = 0; i < 3; ++i) {
            a[i] = (m[i][3] + m[i][2] * lo[2]) + (m[i][0] * lo[0] + m[i][1] * lo[1]);
            b[i] = (m[i][3] + m[i][0] * hi[0]) + (m[i][2] * hi[2] + m[i][1] * hi[1]);
        }
        if (!capsule(hit, ray, a, b, radius))
            return {};
    }
    return hit.fraction;
}

ShotPairTraceResult trace_resolver_player_ordinary(const ShotPairTraceRequest& request,
                                                   const ResolverTraceModel& model) {
    const auto& input = request.ray;
    if (input.is_ray != 1 || input.transform_token || input.extents != ShotPairBits3{} ||
        input.start_offset != ShotPairBits3{} || request.mask != 0x4600400Bu ||
        !request.expected_entity)
        throw std::invalid_argument("unsupported resolver trace request");
    const Ray ray{std::bit_cast<Vec>(input.start), std::bit_cast<Vec>(input.delta)};
    // 1020B3D1 and 102093EA both add the zero start offset. That addition
    // matters for a negative-zero start. 101DE88A copies the adjusted start
    // on a bounds start-solid rather than evaluating delta times zero.
    Vec start, end;
    for (unsigned i = 0; i < 3; ++i) {
        start[i] = ray.start[i] + 0.0f;
        end[i] = start[i] + ray.delta[i];
    }
    const ShotPairTraceResult miss{std::bit_cast<ShotPairBits3>(end), 0u, 0u};
    // 1020B5E6 consumes the custom-test path even when 101D7F00 returns
    // false. The client's point-ray dispatcher enters +D0 only for bit 0.
    const bool custom = (model.solid_flags & 1u) != 0;
    if (model.solid_type == 5 && !custom)
        return miss;
    Offset set{};
    std::int32_t count{};
    if (!model.studio.empty()) {
        set = load<Word>(model.studio, 0xB0) + Offset{model.hitbox_set} * 12;
        count = load<std::int32_t>(model.studio, set + 4);
        if (count < 0)
            throw std::invalid_argument("negative studio hitbox count");
    }
    Hit hit;
    if (count) {
        hit = studio_trace(model, ray, request.mask, set, static_cast<Word>(count));
    } else {
        if (custom || model.solid_type != 2)
            return miss;
        if (!model.bounds)
            throw std::invalid_argument("missing resolver model and collision bounds");
        hit = bounds_trace(*model.bounds, ray);
    }
    if (!hit.found || !(hit.fraction < 1.0f || hit.inside))
        return miss;
    const auto endpoint = count        ? along(ray, hit.fraction)
                          : hit.inside ? start
                                       : along({start, ray.delta}, hit.fraction);
    return {std::bit_cast<ShotPairBits3>(endpoint), hit.group, request.expected_entity};
}

} // namespace fc
