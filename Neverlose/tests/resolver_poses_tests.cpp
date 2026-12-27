#include "fc/resolver_poses.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

using Word = std::uint32_t;
using Bytes = std::vector<std::byte>;
using namespace fc;
constexpr std::byte untouched{0xCC};
unsigned checks = 0;

void check(bool pass, int line) {
    ++checks;
    if (!pass) {
        std::fprintf(stderr, "resolver pose check failed at line %d\n", line);
        throw std::runtime_error("resolver pose test failure");
    }
}
#define CHECK(expr) check((expr), __LINE__)

Word read(const Bytes& data, std::size_t offset) {
    Word value;
    std::memcpy(&value, data.data() + offset, sizeof(value));
    return value;
}

void write(Bytes& data, std::size_t offset, Word value) {
    std::memcpy(data.data() + offset, &value, sizeof(value));
}

void seeds() {
    CHECK(!resolver_yaw_seed(0, 170, nullptr));
    CHECK(resolver_yaw_seed(1, 170, nullptr) == -130);
    CHECK(resolver_yaw_seed(2, -170, nullptr) == 130);
    CHECK(resolver_yaw_seed(3, -170, nullptr) == 160);
    CHECK(resolver_yaw_seed(1, 120, nullptr) == 180);
    CHECK(resolver_yaw_seed(2, -120, nullptr) == -180);
    CHECK(resolver_yaw_seed(5, 550, nullptr) == -170);
    ResolverYawHistory history{181, -181, 1085};
    CHECK(!resolver_yaw_seed(0, 99, &history));
    CHECK(resolver_yaw_seed(1, 99, &history) == -179);
    CHECK(resolver_yaw_seed(2, 99, &history) == 179);
    CHECK(resolver_yaw_seed(3, 99, &history) == 5);
    history = {-360, std::numeric_limits<float>::quiet_NaN(),
              -std::numeric_limits<float>::infinity()};
    CHECK(std::signbit(resolver_yaw_seed(1, 0, &history).value()));
    CHECK(std::bit_cast<Word>(resolver_yaw_seed(2, 0, &history).value()) == 0);
    CHECK(std::bit_cast<Word>(resolver_yaw_seed(3, 0, &history).value()) == 0);
}

void steps() {
    ResolverPoseStep step{};
    step.target_count34 = 1;
    step.velocity_x = 3;
    step.velocity_y = 4;
    CHECK(!resolver_pose_step(0, 450, step).animation_yaw);
    step.velocity_y = 3;
    CHECK(resolver_pose_step(0, 450, step).animation_yaw == 450);
    step.record_flag4 = true;
    CHECK(!resolver_pose_step(0, 450, step).animation_yaw);
    step.record_flag4 = false;
    step.velocity_x = std::numeric_limits<float>::quiet_NaN();
    CHECK(resolver_pose_step(0, -80, step).animation_yaw == -80);
    step.target_count34 = -1;
    CHECK(!resolver_pose_step(0, -80, step).animation_yaw);
    auto writes = resolver_pose_step(1, 100, step);
    CHECK(!writes.animation_yaw && !writes.pitch && writes.yaw == -142);
    writes = resolver_pose_step(2, -100, step);
    CHECK(!writes.animation_yaw && !writes.pitch && writes.yaw == 142);
    writes = resolver_pose_step(3, -170, step);
    CHECK(writes.animation_yaw == 160 && !writes.pitch && !writes.yaw);
    step.use_saved_angles = true;
    step.saved_pitch = 93;
    step.saved_yaw = 380;
    for (Word mode = 0; mode < 4; ++mode) {
        step.last = false;
        step.saved_angles_blocked = false;
        writes = resolver_pose_step(mode, 15, step);
        CHECK(!writes.animation_yaw && writes.pitch == 93 && writes.yaw == 380);
        step.saved_angles_blocked = true;
        writes = resolver_pose_step(mode, 15, step);
        CHECK(!writes.animation_yaw && !writes.pitch && !writes.yaw);
        step.saved_angles_blocked = false;
        step.last = true;
        writes = resolver_pose_step(mode, 15, step);
        CHECK(!writes.animation_yaw && !writes.pitch && !writes.yaw);
    }
}

void step_gates() {
    Bytes row(40), record(0x200), owner(0x94), layers(0x148, untouched);
    ResolverStepContext context{false, false, 1.0f / 64.0f, 11, 1};
    Word flags = 0xA0;
    write(record, 0x38, 0xBE);
    write(record, 0x1F0, 0x1234);
    write(record, 0x1B8, 0x4321);
    write(record, 0x2C, std::bit_cast<Word>(20.0f));
    write(owner, 0x88, 11);
    write(owner, 0x8C, std::bit_cast<Word>(10.0f));
    write(owner, 0x90, std::bit_cast<Word>(-10.0f));
    const auto apply = [&](Word kind, float time) {
        write(row, 0, kind);
        write(row, 4, std::bit_cast<Word>(time));
        return apply_resolver_pose_step(1, row, record, owner, flags, layers, context);
    };
    const auto half = context.interval * 0.5f;
    auto edits = apply(0xFFFFFFFFu, 0);
    CHECK(flags == 0xBE && edits.pitch == 10 && edits.yaw == -10);
    edits = apply(1, half);
    CHECK(flags == 0xBF && !edits.pitch && edits.yaw == 138);
    CHECK(read(layers, 0x140) == 0x1234 && read(layers, 0x144) == 0);
    edits = apply(3, -half);
    CHECK(flags == 0xBE && edits.yaw == -10);
    CHECK(read(layers, 0x108) == 0x4321 && read(layers, 0x10C) == 0);
    context.stamp = 12;
    CHECK(apply(2, 0).yaw == 138 && flags == 0xBF);
    context.saved_angles_blocked = true;
    CHECK(apply(0, 0).yaw == 138);
    record[4] = std::byte{1};
    CHECK(!apply(4, 0).yaw && flags == 0xBF);
    CHECK(apply(0, -half).yaw == 138);
    const auto nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(apply(0, nan).yaw == 138);
    context.saved_angles_blocked = false;
    context.stamp = 11;
    write(record, 0x54, std::bit_cast<Word>(nan));
    CHECK(apply(0, nan).yaw == -10);
    CHECK(apply(0, 0).yaw == 138);
    context.last = true;
    CHECK(!apply(3, 0).yaw && flags == 0xBE);
    // At 413398A9 a final row returns before the +2C read.
    context.saved_angles_blocked = true;
    record.resize(5);
    record[4] = std::byte{};
    CHECK(!apply(0, 0).yaw);
    context.last = false;
    // At speed 5 the ordinary mode-zero exit precedes the yaw load.
    record.resize(0x24);
    write(record, 0x1C, std::bit_cast<Word>(5.0f));
    CHECK(!apply_resolver_pose_step(0, row, record, owner, flags, layers, context).animation_yaw);
}

void ordering() {
    ResolverPoseInputs in{};
    in.record_yaw = -175;
    in.snapshots[1].yaw = 175;
    in.snapshots[2].yaw = -170;
    auto plan = plan_resolver_poses(in);
    CHECK(plan.swapped && plan.yaw[1] == -170 && plan.yaw[2] == 175);
    in.record_yaw = 175;
    in.snapshots[1].yaw = -175;
    CHECK(!plan_resolver_poses(in).swapped);
    in.record_yaw = 0;
    in.snapshots[1].yaw = 180;
    CHECK(!plan_resolver_poses(in).swapped);
    in.snapshots[1].yaw = -180;
    CHECK(plan_resolver_poses(in).swapped);
    in.third_pass = true;
    in.snapshots[1].yaw = 0.1f;
    in.snapshots[2].yaw = 0;
    CHECK(!plan_resolver_poses(in).collapsed);
    in.snapshots[1].yaw = std::nextafter(0.1f, 0.0f);
    plan = plan_resolver_poses(in);
    CHECK(plan.collapsed && plan.third_marker);
    CHECK(!plan.available.sides && plan.available.third);
    in.snapshots[2].yaw = -0.1f;
    CHECK(!plan_resolver_poses(in).collapsed);
    in.snapshots[2].yaw = std::numeric_limits<float>::infinity();
    CHECK(plan_resolver_poses(in).collapsed);
}

void packing() {
    ResolverPoseInputs in{};
    for (Word mode = 0; mode < 4; ++mode) {
        auto& snapshot = in.snapshots[mode];
        for (Word i = 0; i < 48; ++i) snapshot.pose[i] = 1000 + mode * 100 + i;
        for (Word i = 0; i < 5; ++i) snapshot.state80[i] = 2000 + mode * 10 + i;
    }
    in.snapshots[3].yaw = -30;
    for (Word flags = 0; flags < 32; ++flags) {
        const bool collapsed = (flags & 1) != 0;
        in.third_pass = (flags & 2) != 0;
        in.flag6 = (flags & 4) != 0;
        in.skip_extras = (flags & 8) != 0;
        in.suppress_alternative = (flags & 16) != 0;
        in.snapshots[1].yaw = collapsed ? 0.0f : -40.0f;
        in.snapshots[2].yaw = collapsed ? 0.0f : 20.0f;
        Bytes owner(0x1570, untouched), record(0xB0, untouched);
        write(owner, 0, 123);
        write(record, 0x10, 1234);
        write(record, 0x14, 5678);
        write(record, 0x18, 9012);
        write(record, 0x4C, 3456);
        const auto plan = pack_resolver_poses(in, owner, 0x10000, record, 0x20000);
        const bool sides = !collapsed && !in.skip_extras;
        const bool third = collapsed && in.third_pass && !in.skip_extras;
        const bool alt = in.flag6 && !in.skip_extras && !in.suppress_alternative;
        CHECK(plan.collapsed == collapsed && plan.swapped == !collapsed);
        CHECK(record[1] == std::byte{collapsed});
        CHECK(record[3] == std::byte{collapsed && in.third_pass});
        CHECK(owner[0xF5C] == std::byte{sides});
        CHECK(owner[0xF5D] == std::byte{alt});
        CHECK(owner[0xF5E] == std::byte{third});
        CHECK(read(record, 0xA4) == read(owner, 0x1014));
        CHECK(read(record, 0xA8) == read(owner, 0x1010));
        CHECK(read(record, 0xAC) == read(owner, 0x1018));
        CHECK(read(owner, 0x1018) == (in.third_pass ? std::bit_cast<Word>(-30.0f) : 0xCCCCCCCCu));
        CHECK(read(owner, 0x1030) == (collapsed ? 2010u : 2020u));
        CHECK(read(owner, 0x1054) == (collapsed ? 2024u : 2014u));
        const auto verify = [&](Word job, Word target, Word mode, bool made) {
            if (!made) {
                CHECK(std::all_of(owner.begin() + job, owner.begin() + job + 0xFC,
                                  [](std::byte b) { return b == untouched; }));
                return;
            }
            CHECK(read(owner, job) == target);
            CHECK(read(owner, job + 4) == 1234);
            CHECK(read(owner, job + 8) == 5678);
            CHECK(read(owner, job + 12) == 9012);
            CHECK(read(owner, job + 0x10) == 0 && read(owner, job + 0x18) == 0);
            CHECK(read(owner, job + 0x14) == std::bit_cast<Word>(in.snapshots[mode].yaw));
            CHECK(read(owner, job + 0x20) == 123);
            CHECK(read(owner, job + 0x2C) == 0x7FF00);
            CHECK(read(owner, job + 0x30) == 0xCC01CC00u);
            for (Word i = 0; i < 48; ++i) {
                const Word expected = job == 0x1470 && i == 12 ? 0 : in.snapshots[mode].pose[i];
                CHECK(read(owner, job + 0x34 + 4 * i) == expected);
            }
            CHECK(read(owner, job + 0xF4) == 0x200B0);
            CHECK(read(owner, job + 0xF8) == 3456);
        };
        verify(0x1080, 0x11570, 0, true);
        verify(0x117C, 0x14570, 1, sides);
        verify(0x1278, 0x12D70, 2, sides);
        verify(0x1374, 0x15D70, 3, third);
        verify(0x1470, 0x17570, 0, alt);
    }
}

void publication() {
    Bytes owner(0x8D70, untouched);
    for (Word i = 0; i < 5; ++i)
        std::fill_n(owner.data() + 0x1570 + i * 0x1800, 0x1800, static_cast<std::byte>(10 + i));
    for (Word flags = 0; flags < 32; ++flags) {
        const bool enabled = (flags & 1) != 0;
        const bool collapsed = (flags & 2) != 0;
        const ResolverPoseAvailability avail{(flags & 4) != 0, (flags & 8) != 0, (flags & 16) != 0};
        const bool sides = enabled && !collapsed && avail.sides;
        const bool third = sides && avail.third;
        const bool alt = enabled && avail.alternative;
        Bytes entry(0x78C0, untouched);
        write(entry, 0xB0, 0x1201);
        publish_resolver_pose_banks(owner, entry, 2, enabled, collapsed, avail);
        CHECK(read(entry, 0xB0) == (0x1201u | (sides ? 32u : 0u) |
                                   (alt ? 64u : 0u) | (third ? 128u : 0u)));
        const auto verify = [&](Word offset, Word value, bool made) {
            CHECK(entry[offset] == (made ? static_cast<std::byte>(value) : untouched));
            CHECK(entry[offset + 95] == entry[offset]);
            CHECK(entry[offset + 96] == untouched);
        };
        verify(0xC0, 10, true);
        verify(0x18C0, 12, sides);
        verify(0x30C0, 11, sides);
        verify(0x48C0, 13, third);
        verify(0x60C0, 14, alt);
    }
    Bytes entry(0x78C0, untouched);
    write(entry, 0xB0, 1);
    // The second side copy fails. The first side survives without bit 20.
    bool threw = false;
    try {
        publish_resolver_pose_banks(std::span(owner).first(0x4570), entry, 128,
                                    true, false, {true, true, true});
    } catch (const std::out_of_range&) {
        threw = true;
    }
    CHECK(threw && read(entry, 0xB0) == 1);
    CHECK(entry[0x48BF] == std::byte{11} && entry[0x18C0] == untouched);
    publish_resolver_pose_banks({}, entry, 0, true, false, {true, true, true});
    CHECK(read(entry, 0xB0) == 0xE1 && entry[0x18C0] == untouched);
}

} // namespace

int main() {
    seeds();
    steps();
    step_gates();
    ordering();
    packing();
    publication();
    std::printf("resolver poses: %u checks passed\n", checks);
}
