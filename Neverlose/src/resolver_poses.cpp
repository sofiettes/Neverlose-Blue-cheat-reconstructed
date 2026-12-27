#include "fc/resolver_poses.hpp"
#include "resolver_image.hpp"

#include <bit>
#include <cmath>
#include <emmintrin.h>
#include <utility>

namespace fc {
namespace {

using namespace resolver_image;

float delta(float a, float b) {
    // 41573C40 normalizes before and after the subtraction.
    return normalize(normalize(a) - normalize(b));
}

} // namespace

std::optional<float> resolver_yaw_seed(Word mode, float record_yaw,
                                       const ResolverYawHistory* previous) {
    // 41336EAB..41337065. Mode 0 bypasses this store entirely.
    if (mode == 0)
        return std::nullopt;
    float seed = record_yaw;
    switch (mode) {
        case 1:
            seed = previous ? previous->mode1 : record_yaw + 60.0f;
            break;
        case 2:
            seed = previous ? previous->mode2 : record_yaw - 60.0f;
            break;
        case 3:
            seed = previous ? previous->mode3 : record_yaw - 30.0f;
            break;
    }
    return normalize(seed);
}

template <class ReadYaw>
static ResolverPoseWrites pose_step(Word mode, ReadYaw read_yaw, const ResolverPoseStep& step) {
    // The 41336314 call has EDX = 1. Its final row bypasses all writes.
    ResolverPoseWrites out{};
    if (step.last)
        return out;
    if (step.use_saved_angles) {
        if (!step.saved_angles_blocked) {
            out.yaw = step.saved_yaw;
            out.pitch = step.saved_pitch;
        }
        return out;
    }
    if (mode == 0) {
        if (step.record_flag4)
            return out;
        const float x2 = step.velocity_x * step.velocity_x;
        const float y2 = step.velocity_y * step.velocity_y;
        // JAE skips ordered speeds >= 5. The reached write is raw.
        if (!(std::sqrt(y2 + x2) >= 5.0f) && step.target_count34 > 0)
            out.animation_yaw = read_yaw();
    } else if (mode == 3) {
        out.animation_yaw = normalize(read_yaw() - 30.0f);
    } else {
        // 41339C77 addresses the actor angle property instead of +80.
        float yaw = read_yaw();
        if (mode == 1)
            yaw += 118.0f;
        if (mode == 2)
            yaw -= 118.0f;
        out.yaw = normalize(yaw);
    }
    return out;
}

ResolverPoseWrites resolver_pose_step(Word mode, float record_yaw, const ResolverPoseStep& step) {
    return pose_step(mode, [=] { return record_yaw; }, step);
}

ResolverPoseWrites apply_resolver_pose_step(Word mode, View row, View record, View owner,
                                            Word& actor_flags, Image layers,
                                            const ResolverStepContext& context) {
    // The jump table at 4206D634 uses the unsigned row kind plus one.
    switch (get(row, 0)) {
        case 0xFFFFFFFFu:
            actor_flags = get(record, 0x38);
            break;
        case 1:
            actor_flags |= 1;
            put(layers, 0x140, get(record, 0x1F0));
            put(layers, 0x144, 0);
            break;
        case 2:
            actor_flags |= 1;
            break;
        case 3:
            actor_flags &= ~1u;
            put(layers, 0x108, get(record, 0x1B8));
            put(layers, 0x10C, 0);
            break;
    }

    ResolverPoseStep step{};
    step.last = context.last;
    step.saved_angles_blocked = context.saved_angles_blocked;
    step.target_count34 = context.target_count34;
    const auto value = [](View image, Word offset) { return std::bit_cast<float>(get(image, offset)); };
    if (context.saved_angles_blocked) {
        require_size(record, 4, 1);
        step.record_flag4 = record[4] != std::byte{0};
        step.use_saved_angles = step.record_flag4 && value(row, 4) >= value(record, 0x54);
    } else {
        // 41336110..41336137. Both products use the rounded reciprocal.
        // CVTTPS2DQ yields INT_MIN for either invalid lane, including NaNs.
        const auto times = _mm_set_ps(0, 0, value(record, 0x54), value(row, 4));
        const auto rate = _mm_set1_ps(1.0f / context.interval);
        const auto ticks = _mm_cvttps_epi32(_mm_add_ps(_mm_mul_ps(rate, times), _mm_set1_ps(0.5f)));
        step.use_saved_angles =
            _mm_cvtsi128_si32(ticks) == _mm_cvtsi128_si32(_mm_srli_si128(ticks, 4)) &&
            get(owner, 0x88) == context.stamp;
    }
    if (!step.last && step.use_saved_angles && !step.saved_angles_blocked) {
        step.saved_yaw = value(owner, 0x90);
        step.saved_pitch = value(owner, 0x8C);
    }
    if (!step.last && !step.use_saved_angles && mode == 0) {
        require_size(record, 4, 1);
        step.record_flag4 = record[4] != std::byte{0};
        if (!step.record_flag4) {
            step.velocity_x = value(record, 0x1C);
            step.velocity_y = value(record, 0x20);
        }
    }
    return pose_step(mode, [&] { return value(record, 0x2C); }, step);
}

ResolverPosePlan plan_resolver_poses(const ResolverPoseInputs& inputs) {
    ResolverPosePlan plan{};
    for (std::size_t mode = 0; mode < (inputs.third_pass ? 4u : 3u); ++mode)
        plan.yaw[mode] = inputs.snapshots[mode].yaw;

    // 4133E1C6..4133E788 swaps the snapshots as a unit. The indices
    // below are the final selector positions, even for reversed input.
    plan.swapped = !(delta(plan.yaw[1], inputs.record_yaw) >= 0.0f);
    if (plan.swapped)
        std::swap(plan.yaw[1], plan.yaw[2]);

    // 4133E910, 4133E93C and 4133E96F..4133E983. The final AND matters:
    // the third job and the two side jobs have complementary gates here.
    const float d1 = delta(plan.yaw[0], plan.yaw[1]);
    const float d2 = delta(plan.yaw[0], plan.yaw[2]);
    plan.collapsed = std::fabs(d1) < 0.1f && std::fabs(d2) < 0.1f;
    plan.third_marker = inputs.third_pass && plan.collapsed;
    if (!inputs.skip_extras) {
        plan.available.sides = !plan.collapsed;
        plan.available.third = plan.third_marker;
        plan.available.alternative = inputs.flag6 && !inputs.suppress_alternative;
    }
    return plan;
}

ResolverPosePlan pack_resolver_poses(const ResolverPoseInputs& inputs, Image owner, Word owner_token,
                                     Image record, Word record_token) {
    const auto plan = plan_resolver_poses(inputs);
    std::array<std::size_t, 4> source{0, 1, 2, 3};
    if (plan.swapped)
        std::swap(source[1], source[2]);
    mark(owner, 0xF5C, false);
    mark(owner, 0xF5D, false);
    mark(owner, 0xF5E, false);

    // 4133E78B..4133E8D6 publishes five words from each saved animation
    // state along with its current yaw to seed the next record.
    constexpr std::array<Word, 4> record_yaw{0x98, 0xA4, 0xA8, 0xAC};
    constexpr std::array<Word, 4> owner_yaw{0x9C, 0x1014, 0x1010, 0x1018};
    const std::size_t modes = inputs.third_pass ? 4u : 3u;
    for (std::size_t mode = 0; mode < modes; ++mode) {
        const auto bits = std::bit_cast<Word>(plan.yaw[mode]);
        put(record, record_yaw[mode], bits);
        put(owner, owner_yaw[mode], bits);
    }
    for (std::size_t mode = 0; mode < modes; ++mode) {
        const auto& state = inputs.snapshots[source[mode]].state80;
        store(owner, 0x101C + mode * 20, state.data(), 20);
    }
    mark(record, 1, plan.collapsed);
    mark(record, 3, plan.third_marker);

    // 4133F08E..4133F6DF. Leave the holes for later worker stores intact.
    const auto pack = [&](std::size_t slot) {
        const Word job = jobs[slot];
        const auto& snapshot = inputs.snapshots[source[slot == 4 ? 0 : slot]];
        put(owner, job + 0x20, get(owner, 0));
        put(owner, job + 0x2C, 0x7FF00);
        put(owner, job + 0x10, 0);
        put(owner, job + 0x14, std::bit_cast<Word>(snapshot.yaw));
        put(owner, job + 0x18, 0);
        for (Word i = 0; i < 12; i += 4)
            put(owner, job + 4 + i, get(record, 0x10 + i));
        store(owner, job + 0x34, snapshot.pose.data(), 0xC0);
        put(owner, job + 0xF4, record_token + 0xB0);
        if (slot == 4)
            put(owner, job + 0x64, 0); // 4133F586, pose[12]
        mark(owner, job + 0x30, false);
        put(owner, job + 0xF8, get(record, 0x4C));
        put(owner, job, owner_token + banks[slot]);
        mark(owner, job + 0x32, true);
    };
    if (plan.available.sides) {
        pack(2);
        pack(1);
        mark(owner, 0xF5C, true);
    }
    if (plan.available.third) {
        pack(3);
        mark(owner, 0xF5E, true);
    }
    if (plan.available.alternative) {
        pack(4);
        mark(owner, 0xF5D, true);
    }
    pack(0);
    return plan;
}

void publish_resolver_pose_banks(View owner, Image entry, Word count, bool enabled, bool collapsed,
                                 ResolverPoseAvailability available) {
    // Native SHL and LEA compute the low 32 bits of 48 * count.
    const Word bytes = count * 48u;
    const auto copy = [&](std::size_t slot) {
        if (bytes == 0)
            return;
        require_size(owner, banks[slot], bytes);
        store(entry, entry_banks[slot], owner.data() + banks[slot], bytes);
    };
    const auto set_flag = [&](Word mask) { put(entry, 0xB0, get(entry, 0xB0) | mask); };
    copy(0);
    if (!enabled)
        return;
    if (!collapsed && available.sides) {
        copy(1);
        copy(2);
        // 413F7496 checks F5E inside the F5C branch, independently of
        // how the earlier producer arrived at these availability bytes.
        if (available.third) {
            copy(3);
            set_flag(0x80);
        }
        set_flag(0x20);
    }
    if (available.alternative) {
        copy(4);
        set_flag(0x40);
    }
}

} // namespace fc
