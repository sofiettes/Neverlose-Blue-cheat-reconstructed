#include "fc/resolver_matrices.hpp"
#include "fc/resolver_animation.hpp"
#include "../src/resolver_studio_math.hpp"
#include "../src/resolver_studio_trig.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {
using namespace fc;
using U = std::uint32_t;
using I = std::int32_t;
using V = std::array<float, 3>;
using Q = std::array<float, 4>;
using Bytes = std::vector<std::byte>;

int checks = 0;

void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
    ++checks;
}

void near(float a, float b, const char* message) {
    check(std::abs(a - b) < 0.00002f, message);
}

template <class T> void put(Bytes& image, U at, const T& v) {
    std::memcpy(&image.at(at), &v, sizeof(v));
}

template <class T> T get(const Bytes& image, U at) {
    T v;
    std::memcpy(&v, &image.at(at), sizeof(v));
    return v;
}

constexpr Q identity{0, 0, 0, 1};
constexpr U bones = 0x200, seq = 0x600, anim = 0xA00, links = 0x1000;

struct Case {
    Bytes studio = Bytes(0x2000), job = Bytes(0xFC), layers = Bytes(13 * 0x38);
    Bytes bank = Bytes(3 * 48 + 2, std::byte{0xCD});
    std::array<U, 3> flags{0x100, 0x100, 0x100};
    std::array<I, 3> parents{-1, 0, 1};
    std::array<V, 3> p{};
    std::array<Q, 3> q{};
    std::array<float, 24> params{};
    ResolverMatrixModel model{{studio}, flags, parents};
    ResolverBonePose pose{p, q};
    ResolverMatrixAnimation animation{0, 0, layers, {}, {}};

    Case() {
        put(job, 0x2C, 0x7FF00);
        put(job, 0xF8, 0.25f);
        put(studio, 0x9C, 3);
        put(studio, 0xA0, bones);
        put(studio, 0xB4, 4);
        put(studio, 0xB8, anim);
        put(studio, 0xBC, 4);
        put(studio, 0xC0, seq);
        put(studio, 0x12C, 2);
        put(studio, 0x130, 0xE00);
        put(studio, 0xE0C, 1.0f);
        put(studio, 0xE20, 1.0f);
        for (U i = 0; i < 3; ++i) {
            const U b = bones + i * 0xD8;
            put(studio, b + 4, parents[i]);
            put(studio, b + 0x20, V{1, 0, 0});
            put(studio, b + 0x2C, identity);
            put(studio, b + 0x48, V{0.5f, 1, 2});
            put(studio, b + 0x54, V{0, 0, 0.7853981634f});
        }
        for (U i = 0; i < 4; ++i) {
            const U a = anim + i * 100, s = seq + i * 212, r = links + i * 0x100;
            put(studio, a + 8, 2.0f);
            put(studio, a + 0x10, 3);
            put(studio, a + 0x38, r - a);
            put(studio, r, std::uint8_t{255});
            put(studio, s + 0x3C, 0xD00 + i * 8 - s);
            put(studio, s + 0x44, 1);
            put(studio, s + 0x48, 1);
            put(studio, s + 0x4C, -1);
            put(studio, s + 0x50, -1);
            put(studio, s + 0x9C, 0xD40 + 12 * i - s);
            put(studio, 0xD00 + i * 8, static_cast<std::int16_t>(i));
            put(studio, 0xD40 + 12 * i, V{1, 1, 1});
        }
    }

    void raw(U i, std::uint16_t x) {
        const auto r = links + i * 0x100;
        put(studio, r, 0x100);
        put(studio, r + 4, x);
    }

    void run(I index = 0, float cycle = 0, float weight = 1) {
        initialize_resolver_bones(model, 0x7FF00, pose);
        accumulate_resolver_sequence_ordinary(model, 0x7FF00, params, index, cycle, weight, 0.25f,
                                              pose);
    }

    void build() { build_resolver_matrices_ordinary(job, model, pose, std::span(bank).subspan(1)); }

    float cell(U bone, U row, U col) const {
        return get<float>(bank, 1 + bone * 48 + row * 16 + col * 4);
    }
};

void jobs() {
    Bytes owner(0xF60);
    auto order = resolver_matrix_jobs(owner);
    check(order.count == 1 && order.slots[0] == 0, "primary only");
    owner[0xF5C] = owner[0xF5D] = owner[0xF5E] = std::byte{1};
    order = resolver_matrix_jobs(owner);
    check(order.count == 5 && order.slots == std::array<U, 5>{2, 1, 3, 4, 0}, "job order");
    Case c;
    c.job[0x31] = c.job[0x32] = std::byte{1};
    prepare_resolver_matrix_job(c.job, 0x1000, 0x4321);
    check(get<U>(c.job, 0x24) == 0x1A6C && get<U>(c.job, 0x28) == 0x2670, "pose buffers");
    check(get<U>(c.job, 0x1C) == 0x4321 && get<U>(c.job, 0x30) == 0x10000, "job refresh");
    ResolverMatrixCache cache{0, 2, 8, 17};
    finish_resolver_matrix_job(c.job, cache, 18);
    check(cache.readable == 0x7FF02 && cache.writable == 0x7FF08 && cache.counter == 18 &&
              cache.time == 0.25f,
          "cache publication");
}

void studio_math() {
    using namespace fc::resolver_studio_math;
    // Each input differs by one ulp under the host's default float
    // implementation. The expected bits come from the client x86 calls.
    const auto f = [](U bits) { return std::bit_cast<float>(bits); };
    const auto bits = [](float x) { return std::bit_cast<U>(x); };
    check(bits(studio_acos(f(0x3F1640D7))) == 0x3F718BBC, "10AFF392 cosine inverse");
    check(bits(studio_asin(f(0x3E046267))) == 0x3E04C186, "10AFF76F sine inverse");
    check(bits(studio_sin(f(0x3EAF7A6F))) == 0x3EAC101F, "10B018EE sine");
    const Q other{f(0x3F4F4490), 0, 0, f(0x3F1640D7)};
    const Q q = slerp(identity, other, 0.375f);
    check(q == Q{f(0x3EB16728), 0, 0, f(0x3F702446)}, "1086B510 spherical interpolation");
}

void transforms() {
    Case c;
    initialize_resolver_bones(c.model, 0x100, c.pose);
    put(c.job, 4, V{10, 20, -7});
    put(c.job, 0x14, 90.0f);
    c.build();
    near(c.cell(0, 0, 3), 10, "root origin");
    near(c.cell(2, 1, 3), 23, "parent chain rotated");
    near(c.cell(2, 2, 3), -7, "parent chain height");
    check(c.bank.front() == std::byte{0xCD} && c.bank.back() == std::byte{0xCD}, "unaligned bounds");

    c.flags[0] = 0;
    c.p[0] = {99, 99, 99};
    initialize_resolver_bones(c.model, 0x100, c.pose);
    check(c.p[0][0] == 99, "unpacked initialization respects mask");
    put(c.job, 0x14, 0.0f);
    c.build();
    near(c.cell(1, 1, 3), 22, "masked parent read from bank");
    c.parents = {-1, -1, 1};
    c.q[1] = {0, 0, 1, 1};
    c.build();
    near(c.cell(1, 0, 0), -1, "preserve non-unit quaternion");
    near(c.cell(2, 1, 3), 22, "local rotation applies to child");
    c.q[1] = {0.01f, 0.75f, 0.3f, 0.2f};
    c.build();
    const double y = c.q[1][1], z = c.q[1][2];
    check(c.cell(1, 0, 0) == static_cast<float>(1 - 2 * (z * z + y * y)), "binary64 first column");
    c.parents[2] = 128;
    bool caught = false;
    try {
        c.build();
    } catch (const std::out_of_range&) {
        caught = true;
    }
    check(caught, "parent bound");
}

void controls() {
    Case c;
    c.flags[0] = 0;
    put(c.studio, 0x190, 0x1400);
    put(c.studio, 0x1410, 0x20);
    put(c.studio, 0x142C, 0x80);
    put(c.studio, 0x1430, 0xC0);
    put(c.studio, 0x14A0, V{1, 2, 3});
    put(c.studio, 0x14E0, identity);
    put(c.studio, 0x14F0, identity);
    initialize_resolver_bones(c.model, 0x100, c.pose);
    check(c.p[0] == V{1, 2, 3} && c.q[0] == identity, "linear bones ignore mask");
    put(c.studio, 0xA4, 3);
    put(c.studio, 0xA8, 0x1500);
    for (U i = 0; i < 3; ++i) {
        const U at = 0x1500 + i * 0x38;
        put(c.studio, at, i ? 1 : 0);
        put(c.studio, at + 4, i == 2 ? 32 : 2);
        put(c.studio, at + 12, i == 2 ? 90.0f : 20.0f);
        put(c.studio, at + 0x14, i);
    }
    const std::array<float, 3> ct{1, 0.4f, 4};
    apply_resolver_controllers_ordinary(c.model, 0x100, ct, c.pose);
    near(c.p[0][1], 2, "masked controller");
    near(c.p[1][1], 8, "position controller");
    near(c.q[1][2], 0.7071068f, "rotation controller");
    near(c.q[1][3], 0.7071068f, "clamped rotation");
}

void channels() {
    Case c;
    put(c.studio, links, 0xC00);
    put(c.studio, links + 8, std::int16_t{12});
    put(c.studio, links + 10, std::int16_t{16});
    put(c.studio, links + 16, std::array<std::int16_t, 4>{0x303, 0, 2, 4});
    put(c.studio, links + 26, std::array<std::int16_t, 5>{0x201, 4, 0x101, 12, 0});
    c.run(0, 0.25f);
    near(c.q[0][2], 0.38268343f, "interpolated Euler orientation");
    near(c.p[0][0], 3, "held value");
    c.run(0, 0.75f);
    near(c.p[0][0], 5, "RLE span boundary");
    put(c.studio, seq + 12, 1);
    c.run(0, -0.25f);
    near(c.p[0][0], 5, "loop wraps negative cycle");
    c.run(0, 1.0f);
    near(c.q[0][3], 1, "loop wraps final frame");
    put(c.studio, seq + 12, 0);
    put(c.studio, links, 0x2100);
    put(c.studio, links + 4, (std::uint64_t{1} << 62) | (std::uint64_t{1} << 41) | 0x100000);
    put(c.studio, links + 12, std::array<std::uint16_t, 3>{0x4200, 0xC000, 1});
    c.run();
    check(c.q[0] == identity && c.p[0] == V{3, -2, 0x1p-24f}, "quaternion64 and half vector");
    put(c.studio, links, 0x200);
    put(c.studio, links + 4, std::array<std::uint16_t, 3>{0x8000, 0x8000, 0x6000});
    c.run();
    near(c.q[0][2], 8192.0f / 16384.5f, "quaternion48");
    put(c.studio, anim + 0x34, 1);
    bool rejected = false;
    try {
        c.run();
    } catch (const std::domain_error&) {
        rejected = true;
    }
    check(rejected, "external block explicit");
}

void blending() {
    Case c;
    c.raw(0, 0x4000);
    c.raw(1, 0x4400);
    c.raw(2, 0x4600);
    c.raw(3, 0x4900);
    put(c.studio, 0xD00, std::array<std::int16_t, 4>{0, 1, 2, 3});
    for (U i = 0; i < 2; ++i) {
        put(c.studio, seq + 0x44 + 4 * i, 2);
        put(c.studio, seq + 0x4C + 4 * i, i);
        put(c.studio, seq + 0x5C + 4 * i, 1.0f);
    }
    c.params[0] = 0.75f;
    c.params[1] = 0.25f;
    c.run();
    near(c.p[0][0], 5, "triangle selects corners 0,1,3");
    c.model.triangular = false;
    c.run();
    near(c.p[0][0], 4.875f, "bilinear blend");
    c.run(0, 0, 0.5f);
    near(c.p[0][0], 2.9375f, "sequence weight");
    put(c.studio, seq + 212 + 12, 0x14);
    put(c.studio, anim + 100 + 12, 4);
    put(c.studio, 0xD40 + 12, 0.5f);
    c.run(1, 0, 0.5f);
    near(c.p[0][0], 2, "weighted additive clip");
    put(c.studio, seq + 424 + 12, 0x20000);
    c.run(2);
    near(c.p[0][0], 6, "world and local blend");

    const U s = seq + 636;
    put(c.studio, s + 0x94, 1);
    put(c.studio, s + 0x98, 0x1C00 - s);
    put(c.studio, 0x1C00, 2);
    put(c.studio, 0x1C04, 0x4040);
    put(c.studio, 0x1C10, 1.0f);
    c.run(3);
    near(c.p[0][0], 6.625f, "pose-driven recursive layer with smoothstep");
}

void included() {
    Case root, group;
    group.raw(0, 0x4600);
    const std::array<I, 1> identity_map{0};
    const std::array<ResolverStudioGroup, 2> groups{
        {{root.studio, {}, {}, {}}, {group.studio, identity_map, identity_map, {}}}};
    const std::array<ResolverStudioIndex, 1> indices{{{1, 0}}};
    const std::array<I, 3> local{1, -1, 0};
    const std::array<std::span<const I>, 2> maps{{{}, local}};
    root.model.model = {root.studio, groups, indices, indices, {}};
    root.model.local_bones = maps;
    root.run();
    check(root.p[2] == V{6, 0, 0}, "included local zero maps to master two");
    check(root.p[1] == V{1, 0, 0}, "unmapped bone preserves previous value");
    put(group.studio, 0xD40, 0.5f);
    root.run();
    near(root.p[2][0], 3.5f, "included sequence weight uses local index");
}

void rotation_sign() {
    Case c;
    put(c.studio, links, 0x200);
    put(c.studio, links + 4, std::array<std::uint16_t, 3>{0x8000, 0x8000, 0xC000});
    c.run(0, 0, 0.25f);
    near(c.q[0][3], -1, "sample sets hemisphere in complementary slerp");
    c.flags[0] |= 0x100000;
    c.run(0, 0, 0.5f);
    near(c.q[0][2], -0.7071068f, "fixed orientation antipode rotation");
    near(c.q[0][3], 0, "antipode preserves fourth permutation component");
}

void pivot_and_world() {
    Case c;
    put(c.studio, seq + 12, 0x40000);
    put(c.studio, seq + 0xC8, 1);
    put(c.studio, links, 0x301);
    put(c.studio, links + 4, std::array<std::uint16_t, 3>{0x8000, 0x8000, 0x6000});
    put(c.studio, links + 10, std::uint16_t{0x4200});
    c.run();
    const float z = 8192.0f / 16384.5f;
    near(c.p[0][0], 3.0f + 1.0f - 2.0f * z * z, "pivot translated and rotated root x");
    near(c.p[0][1], 2.0f * z * std::sqrt(1.0f - z * z), "pivot translated and rotated root y");
    near(c.q[0][2], z, "pivot orientation");
    put(c.studio, seq + 12, 0x4000);
    c.run(0, 0, 0.5f);
    near(c.p[0][0], 1, "world blend preserves root translation");
    near(c.p[1][0], 2, "world blend interpolates child translation");
    near(c.q[1][2], std::sin(0.5f * std::asin(z)), "world blend returns to parent space");
}

void pipeline() {
    Case c;
    c.raw(0, 0x4000);
    c.raw(1, 0x4400);
    c.raw(2, 0x4600);
    put(c.layers, 0x14, 2);
    put(c.layers, 0x20, 1.0f);
    put(c.layers, 2 * 0x38 + 0x14, 0xFF);
    put(c.layers, 2 * 0x38 + 0x18, 1);
    put(c.layers, 2 * 0x38 + 0x20, 1.0f);
    animate_resolver_bones_ordinary(c.job, c.model, c.animation, c.pose);
    c.build();
    near(c.cell(2, 0, 3), 6, "order occupancy uses physical row at selected order");
    put(c.studio, seq + 424 + 12, 8);
    const std::array<std::uint16_t, 2> auto_ids{2, 1};
    c.animation.autoplay = auto_ids;
    animate_resolver_bones_ordinary(c.job, c.model, c.animation, c.pose);
    near(c.p[0][0], 6, "autoplay flag filter");
}

void merged() {
    Case primary, other;
    primary.raw(0, 0x4000);
    primary.raw(2, 0x4400);
    other.raw(1, 0x4800);
    other.flags = {0x40000, 0, 0};
    const std::array<std::array<std::uint16_t, 2>, 2> pairs{{{0, 1}, {1, 0}}};
    std::array<I, 24> remap{};
    remap.fill(-1);
    remap[0] = 1;
    const ResolverMatrixMerge merge{other.model, pairs, remap, {}};
    put(primary.job, 0x34, 0.75f);
    put(primary.job, 0x94, 17.0f);
    put(other.studio, 0xE20, 0.5f);
    put(primary.layers, 0x10, 1);
    put(primary.layers, 0x18, 2);
    put(primary.layers, 0x20, 0.5f);
    put(primary.layers, 12 * 0x38 + 0x18, 2);
    put(primary.layers, 12 * 0x38 + 0x20, 1.0f);
    const auto run = [&] {
        animate_resolver_merged_bones_ordinary(primary.job, primary.model, primary.animation, merge,
                                               primary.pose);
    };
    run();
    near(primary.p[1][0], 4.5f, "merged secondary bone with incoming pose");
    near(primary.p[0][0], 2, "masked pair unchanged and twelfth index skipped");
    near(get<float>(primary.job, 0x94), 17, "unmapped parameter preserved");
    near(get<float>(primary.job, 0x98), 1.5f, "mapped parameter unclamped");
    put(other.studio, 0xE24, 0.5f);
    primary.job[0x33] = std::byte{1};
    run();
    near(get<float>(primary.job, 0x98), 0.5f, "wrapped secondary parameter");
    near(primary.p[0][0], 4, "thirteenth row primary fallback");
}

void cache() {
    Bytes actor(0x9964), weapon(0x3268), world(0x2954);
    std::array<ResolverAnimationEntity, 3> entities{{{}, {0x70, 5}, {0x80, 3}}};
    check(!resolver_matrix_merge_available(actor, {}, {}, {}), "null state short circuit");
    put(actor, 0x9960, 0x100);
    put(actor, 0x2F08, 0x50001);
    put(weapon, 0x3264, 0x30002);
    put(world, 0x2950, 0x120);
    check(!resolver_matrix_merge_available(actor, entities, weapon, world), "cache pointer absent");
    put(world, 0x2910, 0x200);
    check(resolver_matrix_merge_available(actor, entities, weapon, world), "resolved merge path");
    entities[1].serial = 7;
    check(!resolver_matrix_merge_available(actor, entities, {}, {}), "stale weapon handle");
    entities[1].serial = 5;
    entities[2].serial = 6;
    check(!resolver_matrix_merge_available(actor, entities, weapon, {}), "stale world handle");

    Case primary, other;
    put(primary.studio, 0x16C, 0x1800);
    put(primary.studio, 0x1800, std::array<std::uint8_t, 3>{2, 1, 0});
    for (U i = 0; i < 3; ++i) {
        const auto b = bones + i * 0xD8;
        put(primary.studio, b, 0x1810 + 2 * i - b);
        put(other.studio, b, 0x1810 + 2 * i - b);
    }
    put(primary.studio, 0x1810, "C\0B\0A");
    put(other.studio, 0x1810, "x\0a\0b");
    put(primary.studio, 0xE00, 0x18);
    put(primary.studio, 0xE18, "p");
    put(other.studio, 0xE00, 0x18);
    put(other.studio, 0xE18, "P");
    put(other.studio, 0xE14, 0x24);
    put(other.studio, 0xE38, "p");
    const auto built = build_resolver_merge_cache(primary.model, other.model);
    const auto view = built.view(other.model);
    check(view.pairs.size() == 2 && view.pairs[0] == std::array<std::uint16_t, 2>{1, 2} &&
              view.pairs[1] == std::array<std::uint16_t, 2>{2, 1},
          "sorted case-insensitive bone names");
    check(view.pose_indices[0] == 1, "pose names use exact case");
    check(view.ik_bones[0] == 65535 && view.ik_bones[1] == 2, "IK remapping");
    check(view.secondary.flags[0] == 0x40100 && built.primary(primary.model).flags[0] == 0x40100,
          "both parent chains marked");
}

void packed_and_sections() {
    Case c;
    put(c.studio, anim + 0xC, 0x40);
    put(c.studio, links, 0x40);
    put(c.studio, links + 4, 0x80);
    put(c.studio, links + 8, 12);
    put(c.studio, links + 0x18, std::array<std::uint8_t, 3>{0x20, 0x10, 1});
    put(c.studio, links + 0x40, V{21, 22, 23});
    put(c.studio, links + 0x4C, std::uint16_t{0x4000});
    put(c.studio, links + 0x80, V{10, 11, 12});
    put(c.studio, links + 0x8C, V{20, 21, 22});
    c.flags[0] = 0;
    c.run(0, 0.25f);
    check(c.p[1] == V{15, 16, 17}, "interleaved frame channel");
    check(c.p[2] == V{2, 0, 0}, "masked constant still advances cursor");
    put(c.studio, anim + 0xC, 0);
    put(c.studio, anim + 0x50, 0x1C00 - anim);
    put(c.studio, anim + 0x54, 2);
    put(c.studio, 0x1C00 + 16 + 4, links + 0x100 - anim);
    c.raw(1, 0x4200);
    c.flags[0] = 0x100;
    c.run(0, 1);
    near(c.p[0][0], 3, "final frame selects extra section");
}

} // namespace

int main() {
    try {
        jobs();
        studio_math();
        transforms();
        controls();
        channels();
        blending();
        included();
        rotation_sign();
        pivot_and_world();
        pipeline();
        merged();
        cache();
        packed_and_sections();
        std::printf("resolver matrices passed %d checks\n", checks);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "resolver matrix check failed at %d: %s\n", checks, e.what());
        return 1;
    }
}
