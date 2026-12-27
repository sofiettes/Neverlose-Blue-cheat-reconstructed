#include "fc/resolver.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <emmintrin.h>

namespace fc {
namespace {
using namespace resolver_image;

unsigned byte_at(View image, std::size_t offset) {
    require_size(image, offset, 1);
    return std::to_integer<unsigned>(image[offset]);
}

float scalar(View image, std::size_t offset) {
    return std::bit_cast<float>(get(image, offset));
}

Word rounded_ticks(float count) {
    // Includes CVTT's indefinite result for unordered or overflowing inputs.
    return static_cast<Word>(_mm_cvttss_si32(_mm_set_ss(count + 0.5f)));
}

bool different(float a, float b) {
    // UCOMISS followed by JNE takes neither equality nor unordered.
    return a < b || a > b;
}

float unit(float x) {
    // MAXSS(x, 0), MINSS(result, 1).
    if (!(x > 0.0f))
        return 0.0f;
    return x < 1.0f ? x : 1.0f;
}

// 41B707E0 and 413F722C..413F72B3. Keep the rounded product in
// the denominator. The second constant differs from -0.2f by one ULP.
float entry_yaw_factor(View s) {
    const auto duck = scalar(s, 0xA4);
    auto shift = scalar(s, 0x11C) * -0.3f + std::bit_cast<float>(0xBE4CCCCCu);
    shift *= unit(scalar(s, 0xF8));
    auto scale = 1.f + shift;
    if (!(duck <= 0)) {
        const auto speed = _mm_set_ss(scalar(s, 0xFC));
        const auto clamped = _mm_min_ss(_mm_max_ss(_mm_setzero_ps(), speed), _mm_set_ss(1.f));
        scale += (duck * _mm_cvtss_f32(clamped)) * (-0.5f - shift);
    }
    const auto limit = scalar(s, 0x338);
    const auto bound = limit * scale;
    if (!different(bound, 0.f))
        return 1.f;
    const auto value = _mm_set_ss(limit / bound - 1.f);
    return _mm_cvtss_f32(_mm_min_ss(_mm_max_ss(_mm_setzero_ps(), value), _mm_set_ss(1.f)));
}

Word entry_clock(const ResolverEntryClock& clock) {
    if (clock.first && clock.second && *clock.first > *clock.second) {
        const Word d = static_cast<Word>(*clock.first) - static_cast<Word>(*clock.second);
        if (std::bit_cast<std::int32_t>(d) < clock.tick_rate / 8)
            return clock.base + d;
    }
    return clock.base;
}
} // namespace

std::optional<ResolverRecordRef> take_resolver_record_ordinary(Word target, bool actor_active,
                                                               ResolverSampleEffects& e) {
    if (target > 64)
        return std::nullopt;
    const auto owner = e.read_word(0x424F45B0u + target * 4u);
    if (!owner || !e.read_byte(owner + 0x3Fu))
        return std::nullopt;
    e.write_byte(owner + 0x3Fu, 0);
    if (!e.read_word(owner) || !e.read_word(owner + 0xB0u) || !actor_active) {
        // 4133E807. Discard pending interpolation rows on a rejected target.
        const auto first = e.read_word(owner + 0x1070u);
        if (first != e.read_word(owner + 0x1074u))
            e.write_word(owner + 0x1074u, first);
        return std::nullopt;
    }
    const auto array = e.read_word(owner + 0xA4u);
    const auto mask = e.read_word(owner + 0xA8u) - 1u;
    const auto first = e.read_word(owner + 0xACu);
    return ResolverRecordRef{owner, e.read_word(array + 4u * (first & mask))};
}

ResolverPasses begin_resolver_record_ordinary(Image owner, Image record, bool third_pass,
                                              bool has_previous) {
    const bool was_third = byte_at(owner, 0x40) != 0;
    mark(owner, 0x40, third_pass);
    mark(record, 0x9D, false);
    if (!was_third && third_pass) {
        // 4133D085..4133D0AF. The transition borrows the second side's
        // five animation words and the current record's previous +A8.
        put(owner, 0x1068, get(owner, 0x1054));
        store(owner, 0x1058, owner.data() + 0x1044, 16);
        const auto yaw = get(record, 0xA8);
        put(record, 0xAC, yaw);
        put(owner, 0x1018, yaw);
    }
    const auto high = _mm_max_ss(_mm_set_ss(scalar(owner, 0x24)), _mm_set_ss(scalar(owner, 0x34)));
    put(owner, 0x34, std::bit_cast<Word>(_mm_cvtss_f32(high)));
    for (Word i = 0xF5C; i <= 0xF5E; ++i)
        mark(owner, i, false);
    ResolverYawHistory history{};
    if (has_previous) {
        history.mode1 = scalar(owner, 0x1014);
        history.mode2 = scalar(owner, 0x1010);
        if (third_pass)
            history.mode3 = scalar(owner, 0x1018);
    }
    ResolverPasses passes{};
    for (Word mode : {2u, 1u, 3u, 0u}) {
        if (mode == 3 && !third_pass)
            continue;
        auto& pass = passes.order[passes.count++];
        pass.mode = mode;
        for (Word i = 0; i < 5; ++i)
            pass.state80[i] = get(owner, 0x101C + 20 * mode + 4 * i);
        pass.seed = resolver_yaw_seed(mode, scalar(record, 0x2C), has_previous ? &history : nullptr);
    }
    return passes;
}

std::optional<float> correct_resolver_cycle_ordinary(const ResolverCycleInputs& in,
                                                     std::array<ResolverPoseSnapshot, 4>& snapshots) {
    const auto& current = in.current;
    if (!in.previous || (in.flags38 & 1u) || current.movement == 9 || in.previous->movement == 9 ||
        !different(in.rate, 0) || !different(current.cycle, 0) ||
        current.sequence != in.previous->sequence || !(current.cycle >= in.previous->cycle) ||
        !(current.cycle < std::bit_cast<float>(0x3F7FBDFEu)) || !in.animation_and_model ||
        in.activity - 985u > 1u)
        return std::nullopt;

    // 4133EFB7..4133EFD5 stores the time even for a missing parameter.
    const auto ticks = rounded_ticks(current.cycle / (in.rate * in.interval));
    const float elapsed = static_cast<float>(std::bit_cast<std::int32_t>(ticks)) * in.interval;
    if (in.parameter_enabled && in.parameter - 1u < 23u) {
        // 4206CE44/48 differ from the nearest encodings of 1.25 and -0.9.
        const float x =
            unit(elapsed * std::bit_cast<float>(0x3FA00001u) + std::bit_cast<float>(0xBF666668u));
        const float value = unit((3.0f - (x + x)) * (x * x));
        for (auto& snapshot : snapshots)
            snapshot.pose[in.parameter] = std::bit_cast<Word>(value);
    }
    return elapsed;
}

std::array<ResolverSamplePose, 4> resolver_sample_poses(const ResolverPoseInputs& in,
                                                        const ResolverPosePlan& plan) {
    std::array<ResolverSamplePose, 4> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        const auto mode = plan.swapped && (i == 1 || i == 2) ? 3 - i : i;
        const auto& snapshot = in.snapshots[mode];
        result[i].yaw = snapshot.yaw;
        for (std::size_t j = 0; j < result[i].parameters.size(); ++j)
            result[i].parameters[j] = std::bit_cast<float>(snapshot.pose[j]);
    }
    return result;
}

void initialize_resolver_entry_ordinary(Image entry) {
    require_size(entry, 0, 0xBC);
    std::fill_n(entry.data(), 0x45, std::byte{});
    std::fill_n(entry.data() + 0x48, 0x10, std::byte{});
    std::fill_n(entry.data() + 0x5C, 0x58, std::byte{});
    put(entry, 0xB4, 0xFFFFFFFFu);
    put(entry, 0xB8, 0xFFFFFFFFu);
}

void publish_resolver_entry_ordinary(const ResolverEntryInputs& in, View owner, Image record,
                                     View previous, Image entry) {
    mark(record, 0xD, true);
    // 413F7105..413F71FE. The reader compares the alternates to +70,
    // the historical headings to +68. These are separate sources.
    const auto field = [&](Word dst, Word src) { put(entry, dst, get(record, src)); };
    for (Word i = 0; i < 12; i += 4)
        field(i, 0x10 + i);
    for (Word i = 0; i < 24; i += 4)
        field(0x24 + i, 0x7C + i);
    field(0x80, 0x38);
    field(0x94, 0x4C);
    for (Word i = 0; i < 12; i += 4)
        field(0x18 + i, 0x1C + i);
    put(entry, 0x3C, in.target);
    field(0xA0, 0x94);
    field(0x70, 0x98);
    for (Word i = 0; i < 12; i += 4)
        field(0x64 + i, 0x28 + i);
    field(0x98, 0x5C);
    put(entry, 0xB0, 0);
    field(0x40, 0x40);

    if (in.state.empty()) {
        for (Word i = 0; i < 12; i += 4)
            field(0xC + i, 0x1C + i);
        put(entry, 0x5C, 0x3F800000u);
    } else {
        for (Word i = 0; i < 12; i += 4)
            put(entry, 0xC + i, get(in.state, 0xC8 + i));
        put(entry, 0x5C, std::bit_cast<Word>(entry_yaw_factor(in.state)));
    }

    Word flags = 0;
    if (!previous.empty() && !(byte_at(previous, 0xB1) & 8u)) {
        const auto square = [&](Word i) {
            const float d = scalar(entry, i) - scalar(previous, i);
            return d * d;
        };
        if (square(8) + (square(0) + square(4)) > 4096.0f)
            flags |= 8;
    }
    flags |= byte_at(record, 4);
    if (scalar(owner, 0x30) > scalar(record, 0x4C))
        flags |= 0x1000;
    if (byte_at(record, 0x38) & 1u) {
        const float x = scalar(record, 0x1C);
        const float y = scalar(record, 0x20);
        if (std::sqrt(y * y + x * x) > 10.0f)
            flags |= static_cast<Word>(in.movement_property) << 9;
    }
    put(entry, 0xB0, flags);
    field(0x74, 0xA4);
    field(0x78, 0xA8);
    if (byte_at(record, 3))
        field(0x7C, 0xAC);

    ResolverPoseAvailability available{};
    const bool collapsed = byte_at(record, 1) != 0;
    if (in.profile_enabled) {
        available.sides = !collapsed && byte_at(owner, 0xF5C) != 0;
        available.third = available.sides && byte_at(owner, 0xF5E) != 0;
        available.alternative = byte_at(owner, 0xF5D) != 0;
    }
    publish_resolver_pose_banks(owner, entry, in.matrix_count, in.profile_enabled, collapsed,
                                available);

    // 413F7523..413F753B. A zero winner still has a set marker.
    flags = get(entry, 0xB0);
    if (byte_at(record, 0x9D)) {
        flags |= 4;
        put(entry, 0xB0, flags);
        field(0x90, 0xA0);
    }
    put(entry, 0x9C, in.pose11_bits);
    require_size(entry, 0xA7, 1);
    entry[0xA7] = static_cast<std::byte>(byte_at(record, 0xA));
    put(entry, 0x88, entry_clock(in.clock));
    put(entry, 0x84, in.stamp);
    const float scale = 1.0f / in.interval;
    const Word limit = rounded_ticks(scalar(entry, 0x94) * scale) + rounded_ticks(scale * 0.2f) - 2u;
    flags &= ~0x10u;
    if (std::bit_cast<std::int32_t>(in.stamp) > std::bit_cast<std::int32_t>(limit))
        flags |= 0x10;
    flags = (flags & ~0x800u) | (byte_at(record, 0) << 11);
    flags = (flags & ~0x100u) | (byte_at(record, 1) << 8);
    put(entry, 0xB0, flags);
}

Word resolver_context_ordinary(Word target, TargetFeedbackReaderEffects& e) {
    return target <= 64 ? e.read_word(0x424F45B0u + target * 4u) : 0;
}

bool resolver_time_gate_ordinary(Word owner, TargetFeedbackReaderEffects& e) {
    const auto saved = std::bit_cast<float>(e.read_word(owner + 0xF64u));
    const auto now = std::bit_cast<float>(e.read_word(e.read_word(0x4223CA04u)));
    return std::fabs(saved - now) > 5.0f;
}

std::optional<ResolverChoice> read_resolver_choice_ordinary(const ResolverReadInputs& in,
                                                            CandidateFeedbackEffects& e) {
    const auto owner = resolver_context_ordinary(in.target, e);
    if (!owner || e.read_byte(owner + 0x3E) || !e.read_word(owner) || !e.read_word(owner + 0xB0))
        return std::nullopt;
    const auto base = e.read_word(0x424B004Cu);
    if (in.ring_index >= 65)
        throw std::out_of_range("resolver ring index");
    ResolverChoice result{};
    const auto ring = base + in.ring_index * 0x10940u;
    if (in.actor_active && e.read_word(ring + 0x10)) {
        const auto table = e.read_word(ring + 4);
        const auto mask = e.read_word(ring + 8) - 1u;
        const auto index = e.read_word(ring + 0xC) & mask;
        const auto entry = e.read_word(table + index * 4u);
        result.compact =
            read_candidate_feedback_compact_cached_ordinary(entry, in.object, in.target, e);
        result.side =
            read_target_feedback_cached_ordinary(entry, in.object, in.target, in.reference, e);
    }

    // Re-query the profile after both decisions. They have separate caches.
    const auto profile = e.read_word(0x424F639Cu);
    const auto offset = e.read_byte(profile + 0x5EE) ? 0x5EDu : 0x5ECu;
    const auto alternative = e.read_byte(owner + 0xF5D);
    const auto enabled = e.read_byte(profile + offset);
    if (!alternative || !enabled)
        result.compact = 0;
    if (!e.read_byte(owner + 0xF5C))
        result.side = 0;
    else {
        if (!enabled)
            result.side = 0;
        if (!e.read_byte(owner + 0xF5E) && result.side == 3)
            result.side = 2;
    }
    return result;
}

std::optional<Word> apply_resolver_choice_ordinary(ResolverChoice choice, Image owner,
                                                   const std::array<float, 3>& origin,
                                                   const std::array<float, 3>& record_origin,
                                                   std::span<const Word> bone_flags, Image output) {
    const auto matches = [&] {
        for (Word i = 0; i < 3; ++i)
            if (different(scalar(owner, 0xF48 + 4 * i), origin[i]))
                return false;
        return get(owner, 0xF54) == choice.side && get(owner, 0xF58) == choice.compact;
    };
    if (matches())
        return std::nullopt;

    const Word slot = choice.compact == 1 ? 4 : choice.side <= 3 ? choice.side : 0;
    if (output.size() % 48 != 0 || output.size() > 0x1800)
        throw std::out_of_range("resolver output must fit one matrix bank");
    if (!output.empty()) {
        require_size(owner, banks[slot], output.size());
        store(output, 0, owner.data() + banks[slot], output.size());
    }
    put(owner, 0xF54, choice.side);
    put(owner, 0xF58, choice.compact);
    store(owner, 0xF48, origin.data(), 12);

    // 41575580 compares all three origins before subtracting. A moved
    // bone keeps rotation and changes only its three translation cells.
    if (different(record_origin[0], origin[0]) || different(record_origin[1], origin[1]) ||
        different(record_origin[2], origin[2])) {
        for (std::size_t i = 0; i < output.size() / 48; ++i) {
            if (i >= bone_flags.size())
                throw std::out_of_range("missing resolver bone flags");
            if (!(bone_flags[i] & 0x7FF00u))
                continue;
            for (Word j = 0; j < 3; ++j) {
                const auto offset = 48 * i + 12 + 16 * j;
                const float delta = origin[j] - record_origin[j];
                put(output, offset, std::bit_cast<Word>(scalar(output, offset) + delta));
            }
        }
    }
    return slot;
}

void capture_resolver_shot_ordinary(const ResolverShotInputs& in,
                                    const CandidateResultRecord& candidate, View entry, Image shot,
                                    Image row) {
    require_size(shot, 0, 0xF19A);
    require_size(entry, 0, 0xF0C0);
    require_size(row, 0, 0x48);
    const auto source = std::as_bytes(std::span(candidate));
    const auto reason = get(source, 0xE4);
    const auto side = get(source, 0xDC);
    const auto compact = get(source, 0xE0);
    // 414B8A83 and 414B8B49..414B8B90. Reset both override words and
    // their validity bytes on construction, even when reusing storage.
    put(shot, 0x2C, 0);
    shot[0x94] = shot[0x95] = std::byte{};
    std::fill_n(shot.data() + 0xF190, 10, std::byte{});
    store(shot, 0, in.shot_origin.data(), 12);
    put(shot, 0x1C, in.sequence);
    put(shot, 0x20, in.sequence);
    put(shot, 0x24, in.stamp);
    store(shot, 0xC, in.destination.data(), 12);
    put(shot, 0x18, in.target);
    // Replay compares the auxiliary word and selects the nearest impact
    // using the candidate point carried through +250 and +260.
    put(shot, 0xA4, get(source, 0x8C));
    store(shot, 0xB4, source.data() + 0x7C, 12);
    // The overlapping 8-byte writes at 414BA2B6/BE cover 13 bytes.
    put(shot, 0xC0, reason);
    put(shot, 0xC4, compact);
    put(shot, 0xC8, side);
    shot[0xCC] = source[0x95];
    store(shot, 0xD0, entry.data(), 0xF0C0);
    put(shot, 0x184, 0x7FFFFFFFu);

    std::fill_n(row.data(), 0x48, std::byte{});
    put(row, 0, in.target);
    put(row, 4, in.stamp);
    put(row, 8, in.sequence);
    put(row, 0xC, side);
    put(row, 0x10, compact);
    const Word flags = get(shot, 0x180);
    mark(row, 0x18, (flags & 1u) != 0);
    mark(row, 0x19, !(get(shot, 0x150) & 1u));
    const float vx = scalar(shot, 0xE8);
    const float vy = scalar(shot, 0xEC);
    mark(row, 0x1A, std::sqrt(vy * vy + vx * vx) >= 2.0f);
    mark(row, 0x1B, (flags & 0x20u) != 0);
    mark(row, 0x1C, (flags & 0x40u) != 0);

    // 414BA59E..414BA758. Round the direction before scaling and
    // normalize the two differences individually, using +68 and +60.
    const float dx = in.local_origin[0] - scalar(entry, 0);
    const float dy = in.local_origin[1] - scalar(entry, 4);
    const double radians = std::atan2(static_cast<double>(dy), static_cast<double>(dx));
    const float heading = static_cast<float>(radians) * std::bit_cast<float>(0x42652EE0u);
    const auto relative = [&](Word offset) {
        return std::bit_cast<Word>(resolver_image::normalize(scalar(shot, offset) - heading));
    };
    put(row, 0x20, relative(0x138));
    put(row, 0x24, relative(0x130));
    const auto action = get(shot, 0x118);
    mark(row, 0x34, action != 0);
    put(row, 0x38, action);
}

} // namespace fc
