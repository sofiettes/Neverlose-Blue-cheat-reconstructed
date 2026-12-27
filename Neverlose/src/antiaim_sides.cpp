#include "fc/antiaim_sides.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <xmmintrin.h>

namespace fc {
namespace {

using Point = AntiAimPosition;
using Score = AntiAimSideScore;
constexpr float epsilon = std::numeric_limits<float>::epsilon();
constexpr float degrees = 57.2957763671875f;

std::int32_t wrap_add(std::int32_t left, std::int32_t right) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(left) +
                                       static_cast<std::uint32_t>(right));
}

std::int32_t wrap_difference(std::int32_t high, std::int32_t low) noexcept {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(high) -
                                       static_cast<std::uint32_t>(low));
}

Point horizontal(Point from, Point to) noexcept {
    const float x = to.x - from.x;
    const float y = to.y - from.y;
    const float scale = 1.0f / (std::sqrt(y * y + x * x) + epsilon);
    return {scale * x, scale * y, 0.0f};
}

Point lateral(Point forward) noexcept {
    if (forward.x == 0.0f && forward.y == 0.0f)
        return {0.0f, -1.0f, 0.0f};
    const float scale = 1.0f / (std::sqrt(forward.y * forward.y + forward.x * forward.x) + epsilon);
    return {forward.y * scale, -forward.x * scale, 0.0f};
}

Point offset(Point base, Point axis, float amount) noexcept {
    return {base.x + amount * axis.x, base.y + amount * axis.y, base.z};
}

AntiAimSideProbe probe(Point from, Point to, std::uint32_t slot, std::uint32_t index) {
    const float x = to.x - from.x;
    const float y = to.y - from.y;
    const float z = to.z - from.z;
    const float length = std::sqrt(y * y + (z * z + x * x));
    const float scale = 1.0f / (length + epsilon);
    return {from, to, {scale * x, scale * y, scale * z}, length, slot, index};
}

// 0x41365560. The two useful lanes of RSQRTPS are the result distance and
// requested distance. The Newton step and the tiny-input mask precede division.
float refined_length(Point from, Point to) noexcept {
    const float x = to.x - from.x;
    const float y = to.y - from.y;
    const float z = to.z - from.z;
    const float square = z * z + (y * y + x * x);
    const float estimate = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(square)));
    const float product = square * estimate;
    const float length = (product * estimate - 3.0f) * (product * -0.5f);
    return std::fabs(square) >= std::numeric_limits<float>::min() ? length : 0.0f;
}

void accumulate(Score& score, const AntiAimSideProbe& ray, AntiAimSideTrace result) {
    if (result.scalar > 0.0f) {
        const auto whole = _mm_cvttss_si32(_mm_set_ss(result.scalar));
        score.total = wrap_add(score.total, whole);
    }
    const float numerator = refined_length(ray.from, result.end);
    const float denominator = refined_length(ray.from, ray.to);
    const float ratio = numerator / denominator;
    const float scaled = ratio < 1.0f ? ratio * 8.0f + 0.5f : 8.5f;
    const auto value = _mm_cvttss_si32(_mm_set_ss(scaled));
    score.sum = wrap_add(score.sum, value);
    score.peak = std::max(score.peak, value);
}

bool lower(Score a, Score b) noexcept {
    return a.total == b.total ? a.sum < b.sum : a.total < b.total;
}

} // namespace

AntiAimSideTrace trace_anti_aim_probe(const AntiAimSideProbe& ray,
                                      const AntiAimSideScalarInputs& inputs,
                                      PointScalarEffects& effects) {
    using namespace point_scalar_detail;
    const auto bits = [](float x) { return std::bit_cast<std::uint32_t>(x); };
    const auto encode = [&](Point p) { return PointScalarBits3{bits(p.x), bits(p.y), bits(p.z)}; };
    PointScalarContext context{};
    store(context, 0, inputs.target_entity);
    store(context, 4, inputs.local_entity);
    store(context, 8, inputs.parameters);
    store(context, 0x10, 4);
    context[0x18] = 1;
    context[0x1B] = 1;
    store(context, 0x24, bits(0.99f));
    store(context, 0x28, bits(ray.distance));
    store_vector(context, 0x2C, encode(ray.from));
    store_vector(context, 0x38, encode(ray.direction));
    store(context, 0x70, bits(1.0f));
    const PointScalarTarget target{bits(ray.to.x), bits(ray.to.y), bits(ray.to.z),
                                   (inputs.incoming_option & 0xFFFFFF00u) | 1u};
    const auto result = calculate_point_scalar_ordinary(context, inputs.filter, target, effects);
    const auto end = vector(context, 0x50);
    return {std::bit_cast<float>(result),
            {std::bit_cast<float>(end[0]), std::bit_cast<float>(end[1]), std::bit_cast<float>(end[2])}};
}

std::uint32_t choose_anti_aim_side(const AntiAimSideScores& scores, std::int32_t& maximum) noexcept {
    const auto& [a, b, center] = scores;
    if (a.total == b.total && a.peak == b.peak)
        return no_anti_aim_side;
    const auto [low, high] = std::minmax({a.total, b.total, center.total});
    const auto [min_peak, max_peak] = std::minmax({a.peak, b.peak, center.peak});
    maximum = high;
    if (low != 0 || high == 0) {
        if (min_peak > 3)
            return no_anti_aim_side;
        if (wrap_difference(high, low) <= 5 && wrap_difference(max_peak, min_peak) <= 2)
            return no_anti_aim_side;
    }
    // When the center and exactly one lateral total are zero, take that
    // lateral direction unconditionally, even if the center's sum is lower.
    if (center.total == 0 && (a.total == 0) != (b.total == 0))
        return a.total == 0 ? 0u : 1u;
    const auto selected = lower(b, a) ? 1u : 0u;
    return lower(center, scores[selected]) ? 2u : selected;
}

bool anti_aim_target_yaw(float& yaw, bool toward, AntiAimSideEffects& effects) {
    const auto target = effects.target();
    if (!target)
        return false;
    const Point local = effects.local_origin();
    const auto v = toward ? horizontal(local, *target) : horizontal(*target, local);
    yaw = effects.radians(v.y, v.x) * degrees;
    return true;
}

bool anti_aim_probe_sides(Point local, Point target, Point& direction, std::int32_t* maximum,
                          std::uint32_t* side, AntiAimSideEffects& effects) {
    if (side)
        *side = no_anti_aim_side;
    if (!effects.prepare_probes())
        return false;
    const auto forward = horizontal(local, target);
    const auto axis = lateral(forward);
    const std::array<Point, 3> axes{{axis, {-axis.x, -axis.y, -0.0f}, {-forward.x, -forward.y, -0.0f}}};

    struct Pair {
        std::uint32_t slot;
        float from, to;
    };

    constexpr std::array<Pair, 11> pairs{{{0, 12, 0},
                                          {1, -12, 0},
                                          {2, 0, 0},
                                          {0, 22, 0},
                                          {1, -22, 0},
                                          {0, 22, 50},
                                          {1, -22, 50},
                                          {2, 0, 50},
                                          {0, 22, -50},
                                          {1, -22, -50},
                                          {2, 0, -50}}};
    AntiAimSideScores scores{};
    std::int32_t discard{};
    auto& output = maximum ? *maximum : discard;
    for (std::uint32_t i = 0; i < pairs.size(); ++i) {
        if (i == 5 && side) {
            const auto selected = choose_anti_aim_side(scores, output);
            if (selected != no_anti_aim_side)
                *side = selected;
        }
        const auto [slot, from_offset, to_offset] = pairs[i];
        auto start = from_offset == 0 ? local : offset(local, axis, from_offset);
        const auto end = to_offset == 0 ? target : offset(target, axis, to_offset);
        if ((effects.contents(start) & 1u) != 0) {
            if (i < 5 || slot == 2 || scores[slot].sum == 0)
                continue;
            start = offset(local, axes[slot], 10.0f);
            start.z = local.z + 10.0f * axes[slot].z;
        }
        const auto ray = probe(start, end, slot, i);
        accumulate(scores[slot], ray, effects.trace(ray));
    }
    const auto selected = choose_anti_aim_side(scores, output);
    if (selected == no_anti_aim_side)
        return false;
    direction = axes[selected];
    return true;
}

bool anti_aim_freestanding(std::uint32_t& side, float& cached_yaw, AntiAimSideEffects& effects) {
    return anti_aim_freestanding(side, cached_yaw, effects.reuse_yaw(), effects);
}

bool anti_aim_freestanding(std::uint32_t& side, float& cached_yaw, bool reuse_yaw,
                           AntiAimSideEffects& effects) {
    if (reuse_yaw)
        return !std::isnan(cached_yaw) && cached_yaw != no_anti_aim_yaw;
    effects.refresh_targets();
    const auto target = effects.target();
    if (!target)
        return false;
    auto local = effects.local_origin();
    auto start = local;
    start.z += 46.0f;
    local.z += effects.nested_active() ? 68.0f : effects.view_offset_z() + 4.0f;
    const auto fraction = effects.hull_fraction(start, local, 2.0f);
    if (fraction < 1.0f) {
        local = {fraction * (local.x - start.x) + start.x, fraction * (local.y - start.y) + start.y,
                 fraction * (local.z - start.z) + start.z};
    }
    Point direction{};
    std::int32_t maximum{};
    if (!anti_aim_probe_sides(local, *target, direction, &maximum, &side, effects)) {
        if (maximum > 0)
            cached_yaw = no_anti_aim_yaw;
        return false;
    }
    cached_yaw = 0.0f;
    if (direction.x != 0.0f || direction.y != 0.0f)
        cached_yaw = effects.radians(direction.y, direction.x) * degrees;
    return true;
}

} // namespace fc
