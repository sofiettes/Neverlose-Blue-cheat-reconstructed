#include "fc/resolver_animation.hpp"
#include "resolver_studio_fixture.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace {
using namespace fc;
using Word = std::uint32_t;
using Bytes = std::vector<std::byte>;
using View = std::span<const std::byte>;
using Image = std::span<std::byte>;
unsigned checks = 0;

void check(bool pass, int line) {
    ++checks;
    if (!pass) {
        std::fprintf(stderr, "resolver animation check at %d failed\n", line);
        throw std::runtime_error("resolver animation test failure");
    }
}

#define CHECK(x) check((x), __LINE__)

Word get(View v, std::size_t offset) {
    Word n;
    std::memcpy(&n, v.data() + offset, 4);
    return n;
}

void put(Image v, std::size_t offset, Word n) {
    std::memcpy(v.data() + offset, &n, 4);
}

void write(Image v, std::size_t offset, float f) {
    put(v, offset, std::bit_cast<Word>(f));
}

float scalar(View v, std::size_t offset) {
    return std::bit_cast<float>(get(v, offset));
}

constexpr float tick = 1.f / 64;

struct Row {
    ResolverAnimationStep step;
    float time, eye, yaw, speed, origin, lower;
    Word flags, model, sequence, state98;
};

struct Fixture : ResolverAnimationEffects {
    Bytes owner = Bytes(0x1570), record = Bytes(0x388), actor = Bytes(0x11A00), state = Bytes(0x348),
          layers = Bytes(0x2D8), globals = Bytes(0x28), previous = Bytes(0x388), rows = Bytes(0x50),
          linked = Bytes(0x60);
    std::array<ResolverPoseDescriptor, 5> descriptors{
        {{-180, 180, 360}, {-58, 58, 0}, {-90, 90, 0}, {0, 1, 0}, {0, 1, 0}}};
    ResolverAnimationImages in{};
    std::vector<Row> events;
    Word infos{}, weapon_id{}, queries{}, advances{}, tags{};
    bool fail{}, legacy{};

    Fixture() {
        in.owner = owner;
        in.current = record;
        in.actor = actor;
        in.state = state;
        in.layers = layers;
        in.globals = globals;
        in.descriptors = descriptors;
        in.stamp = 8;
        in.invalidate_bones = true;
        put(owner, 0, 0xABCD);
        put(actor, 0x258, 3);
        actor[0x9B14] = std::byte{1};
        actor[0x28A0] = std::byte{3};
        put(actor, 0x28C0, 16);
        put(actor, 0xE8, 0x1500);
        put(actor, 0x2950, 222);
        put(state, 0x50, 3);
        put(state, 0x60, 0xABCD);
        write(state, 0x334, -58);
        write(state, 0x338, 58);
        write(state, 0x33C, -90);
        write(state, 0x340, 90);
        Word index = 0;
        for (auto off : {0x1E0, 0x1F8, 0x204, 0x1BC, 0x21C}) {
            state[off] = std::byte{1};
            put(state, off + 4, index++);
        }
        write(globals, 0x20, tick);
        write(globals, 0x10, -400);
        write(globals, 0x24, .125f);
        put(globals, 4, 33);
        write(record, 0x10, 500);
        put(record, 0x38, 1);
        write(record, 0x4C, tick);
        write(record, 0x70, -5);
        write(record, 0x28, 45);
        put(record, 0xC8, 717);
        put(record, 0x22C, 812);
        put(previous, 0x22C, 713);
        put(previous, 0xC8, 916);
        write(previous, 0x70, 5);
        write(rows, 4, tick);
        write(rows, 0x2C, tick * 2);
        write(rows, 0xC, 41);
        write(rows, 0x34, 42);
        write(rows, 0x18, 200);
        write(rows, 0x40, 200);
    }

    void player_info(const ResolverAnimationStep& step) override {
        CHECK(step.index == 0);
        ++infos;
    }

    Word weapon() override { return weapon_id; }

    float weapon_speed(Word id) override {
        CHECK(id == weapon_id);
        ++queries;
        return 250;
    }

    bool legacy_duck() override { return legacy; }

    std::array<float, 3> estimate_velocity(const ResolverAnimationStep&,
                                           const ResolverAnimationImages& inputs) override {
        CHECK(inputs.updating && !inputs.invalidate_bones);
        CHECK(actor[0x28A0] == std::byte{1} && get(actor, 0x28C0) == 0);
        CHECK(get(globals, 4) == get(globals, 0x1C));
        CHECK(get(globals, 4) == get(state, 0x70) + 1);
        CHECK(scalar(globals, 8) == tick && get(globals, 0x24) == 0);
        CHECK(get(actor, 0xE8) == 0x500);
        CHECK(get(actor, 0x114) == get(actor, 0x94));
        if (fail)
            throw std::runtime_error("unavailable velocity");
        return {scalar(actor, 0x94), scalar(actor, 0x98), scalar(actor, 0x9C)};
    }

    float sequence_start(Word, Word tag, float current) override {
        CHECK(tag >= 1 && tag <= 8);
        ++tags;
        return current;
    }

    void advance_layers(const ResolverAnimationStep& step, ResolverAnimationImages&) override {
        events.push_back({step, scalar(globals, 0x10), scalar(state, 0x78), scalar(state, 0x80),
                          scalar(state, 0xEC), scalar(state, 0xB0), scalar(actor, 0x9ADC),
                          get(actor, 0x104), get(layers, 8), get(layers, 0x18), get(state, 0x98)});
        ++advances;
    }

    auto run(bool third = false) {
        if (!in.rows.empty()) {
            put(owner, 0x1070, 0x10000);
            put(owner, 0x1074, 0x10000 + static_cast<Word>(in.rows.size()));
        }
        const auto passes = begin_resolver_record_ordinary(owner, record, third, !in.previous.empty());
        return run_resolver_animation_passes(passes, in, *this);
    }
};

void single() {
    Fixture f;
    const auto clock = f.globals;
    f.in.linked_pose = f.linked;
    put(f.linked, 0x5C, 0xAABBCCDD);
    write(f.actor, 0x119EC, 9);
    const auto shots = f.run(true);
    CHECK(f.infos == 4 && f.advances == 4);
    CHECK(f.events[0].step.mode == 2 && f.events[1].step.mode == 1);
    CHECK(f.events[2].step.mode == 3 && f.events[3].step.mode == 0);
    CHECK(shots[1].yaw == 56.434326171875f);
    CHECK(shots[2].yaw == 303.565673828125f);
    CHECK(shots[3].yaw == 331.5643310546875f);
    CHECK(shots[0].yaw == 0);
    for (const auto& shot : shots) {
        CHECK(shot.state80[0] == std::bit_cast<Word>(shot.yaw));
        CHECK(shot.pose[47] == 0xAABBCCDD);
        CHECK(std::bit_cast<float>(shot.pose[2]) == 0.8f);
    }
    CHECK(std::bit_cast<float>(shots[1].pose[1]) < 0.02f);
    CHECK(std::bit_cast<float>(shots[2].pose[1]) > 0.98f);
    CHECK(f.globals == clock && !f.in.updating && f.in.invalidate_bones);
    CHECK(f.actor[0x28A0] == std::byte{3});
    CHECK(get(f.layers, 0x18) == 717 && f.record[3] == std::byte{1});
    CHECK(scalar(f.state, 0x6C) == tick && get(f.state, 0x70) == 1);
    CHECK(get(f.state, 0x98) == 812 && scalar(f.state, 0xB0) == 500);
    ResolverPoseInputs inputs{0, true, false, false, false, shots};
    const auto plan = pack_resolver_poses(inputs, f.owner, 0x10000, f.record, 0x20000);
    CHECK(!plan.swapped && !plan.collapsed);
    CHECK(get(f.owner, 0x128C) == shots[1].state80[0]);
    CHECK(get(f.owner, 0x1190) == shots[2].state80[0]);
    CHECK(get(f.owner, 0x12B0) == shots[1].pose[1]);
}

void multiple() {
    Fixture f;
    f.in.previous = f.previous;
    f.in.rows = f.rows;
    f.actor[0x9AE0] = std::byte{9};
    const auto shots = f.run();
    CHECK(f.infos == 3 && f.advances == 6);
    CHECK(f.events[0].eye == -118 && f.events[2].eye == 118 && f.events[4].eye == 0);
    for (const auto& event : f.events) {
        const auto last = event.step.index == 1;
        CHECK(event.step.last == last && event.step.interpolated);
        CHECK(event.time == (last ? tick * 2 : tick));
        CHECK(event.speed == (last ? 62.5f : 31.25f));
        CHECK(event.origin == (last ? 42 : 41));
        CHECK(event.lower == (last ? -5 : 5));
        CHECK(event.model == 222 && event.sequence == 717 && event.state98 == 713);
        CHECK(event.flags == 0);
        if (last)
            CHECK(event.eye == 0);
    }
    CHECK(scalar(f.actor, 0xA0) == 500 && scalar(f.actor, 0x94) == 200);
    CHECK(f.actor[0x9AE0] == std::byte{9} && get(f.actor, 0x104) == 1);
    CHECK(f.tags == 3 && scalar(f.state, 0xEC) == 62.5f);
    CHECK(shots[1].yaw != shots[2].yaw);
}

void repeated_time() {
    Fixture f;
    f.rows.resize(3 * 0x28);
    f.in.previous = f.previous;
    f.in.rows = f.rows;
    write(f.record, 0x2C, 45);
    write(f.record, 0x54, tick);
    put(f.record, 0x38, 0x101);
    put(f.owner, 0x88, 8);
    write(f.owner, 0x90, 137);
    write(f.owner, 0x8C, 11);
    put(f.rows, 0, 2);
    put(f.rows, 0x28, 3);
    write(f.rows, 0x2C, tick);
    put(f.rows, 0x50, 0xFFFFFFFFu);
    write(f.rows, 0x54, 2 * tick);
    write(f.rows, 0x5C, 43);
    write(f.rows, 0x68, 200);
    write(f.actor, 0x138, 71);
    f.run(true);
    CHECK(f.events.size() == 12);
    for (Word i = 0; i < 12; i += 3) {
        const auto& first = f.events[i];
        const auto& repeated = f.events[i + 1];
        const auto& last = f.events[i + 2];
        CHECK(first.time == tick && repeated.time == tick && last.time == 2 * tick);
        CHECK(first.speed == 31.25f && repeated.speed == 31.25f && last.speed == 62.5f);
        CHECK(first.lower == 5 && repeated.lower == -5 && last.lower == -5);
        CHECK(first.eye == 137 && repeated.eye == 137 && last.eye == 45);
        CHECK(first.flags == 0x101 && repeated.flags == 0x100 && last.flags == 0x101);
        CHECK(first.origin == 41 && repeated.origin == 42 && last.origin == 43);
    }
    CHECK(scalar(f.actor, 0xAC) == 500 && scalar(f.actor, 0xA0) == 500);
    CHECK(scalar(f.actor, 0x138) == 71 && scalar(f.actor, 0x450) == 43);
}

void gates() {
    Fixture f;
    f.in.previous = f.previous;
    f.in.rows = View(f.rows).first(40);
    write(f.owner, 0x1014, 10);
    write(f.owner, 0x1010, -10);
    f.weapon_id = 12;
    f.legacy = true;
    put(f.actor, 0x104, 5);
    put(f.record, 0x38, 5);
    const auto shots = f.run();
    CHECK(shots[1].yaw == 8.43505859375f && shots[2].yaw == 351.56494140625f);
    CHECK(f.events[0].model == 0 && f.queries == 6);
    CHECK(scalar(f.state, 0xA4) == tick * 3.1f);
    Fixture equal;
    write(equal.state, 0x6C, tick);
    CHECK(equal.run()[1].yaw == 57.996826171875f);
    CHECK(scalar(equal.state, 0x74) == 0);
    Fixture fast;
    write(fast.record, 0x4C, 1);
    write(fast.record, 0x1C, 600);
    write(fast.record, 0x24, 800);
    fast.run();
    CHECK(std::fabs(scalar(fast.state, 0xF0) - 249.6f) < 0.001f);
    CHECK(std::fabs(scalar(fast.state, 0xEC) - 187.2f) < 0.001f);
    Fixture dead;
    dead.actor[0x25F] = std::byte{1};
    CHECK(dead.run()[1].yaw == 60 && dead.advances == 0);
    Fixture fail;
    fail.fail = true;
    bool caught = false;
    try {
        fail.run();
    } catch (const std::runtime_error&) {
        caught = true;
    }
    CHECK(caught && fail.in.updating && !fail.in.invalidate_bones);
    CHECK(fail.actor[0x28A0] == std::byte{1} && scalar(fail.globals, 0x10) == tick);
}

void velocity_history() {
    Fixture f;
    Bytes samples(3 * 16);
    ResolverAnimationScene scene{};
    scene.history = samples;
    scene.extrapolate_time = .25f;
    const auto estimate = [&] { return resolver_estimated_velocity(f.in, scene); };
    write(f.state, 0xC8, 19);
    CHECK(estimate()[0] == 19);
    write(f.actor, 0x94, 47);
    scene.direct_velocity = true;
    CHECK(estimate()[0] == 47);
    scene.direct_velocity = false;
    put(f.actor, 0x3D0, 0x20003);
    put(f.actor, 0x3D4, 3);
    f.actor[0x3E1] = std::byte{1};
    write(f.actor, 0x3E8, .25f);
    // Physical order middle, oldest, newest. Old slope 2, new slope 20.
    write(samples, 0, 3);
    write(samples, 4, 4);
    write(samples, 16, 1);
    write(samples, 20, 0);
    write(samples, 32, 4);
    write(samples, 36, 24);
    write(samples, 44, 10);
    write(f.globals, 0x10, 3.75f);
    auto v = estimate();
    CHECK(v[0] == 11 && v[1] == 0 && v[2] == 5);
    f.actor[0x3E0] = std::byte{16};
    CHECK(estimate()[0] == 20);
    write(f.globals, 0x10, 4.5f);
    CHECK(estimate()[0] == 20);
    write(f.globals, 0x10, 4.625f);
    CHECK(estimate()[0] == 10);
    scene.last_update = 5;
    CHECK(estimate()[0] == 0);
    scene.last_update = 0;
    write(f.globals, 0x10, 5);
    CHECK(estimate()[0] == 0);
    write(f.globals, 0x10, .5f);
    CHECK(estimate()[0] == 0);
    put(f.actor, 0x3D4, 4);
    bool caught = false;
    try {
        (void)estimate();
    } catch (const std::invalid_argument&) {
        caught = true;
    }
    CHECK(caught);
}

struct ActorModel : Fixture {
    TrialStudio model;
    Bytes gun = Bytes(0x332C), data = Bytes(0x13C);
    ResolverAnimationScene scene{};
    ResolverAnimationEntity entities[3]{{}, {0x4444, 17}, {0x5555, 23}};

    ActorModel() {
        model.bytes.resize(0x1800);
        auto& m = model.bytes;
        const auto text = [&](Word base, Word off, const char* name, Word field = 0) {
            put(m, base + field, off - base);
            std::memcpy(m.data() + off, name, std::strlen(name) + 1);
        };
        // Model pose names and descriptors for the cold-cache pass.
        put(m, 0x12C, 11);
        const auto pose = [&](Word index, const char* name, float low, float high) {
            const auto param = model.param + index * 20;
            text(param, 0x1400 + index * 32, name);
            write(m, param + 8, low);
            write(m, param + 12, high);
        };
        pose(0, "move_yaw", -180, 180);
        pose(1, "body_yaw", -60, 60);
        pose(2, "body_pitch", -90, 90);
        pose(3, "move_blend_walk", 0, 1);
        pose(4, "move_blend_run", 0, 1);
        pose(5, "move_blend_crouch", 0, 1);
        pose(6, "aim_blend_stand_walk", 0, 1);
        pose(7, "lean_yaw", -180, 180);
        pose(8, "jump_fall", 0, 1);
        pose(9, "ladder_speed", 0, 1);
        pose(10, "ladder_yaw", -180, 180);
        put(m, 0xBC, 5);
        put(m, 0xC0, 0xC00);
        constexpr const char* names[]{"idle", "strafe", "move", "rifle_aim", "lean"};
        // Constant four units of movement and four cycles a second.
        for (Word i = 0; i < 5; ++i) {
            auto seq = 0xC00 + i * 0xD4;
            std::memcpy(m.data() + seq, m.data() + model.seq + 0xD4, 0xD4);
            put(m, seq + 4, 0x1100 + i * 16 - seq);
            std::memcpy(m.data() + 0x1100 + i * 16, names[i], std::strlen(names[i]) + 1);
            put(m, seq + 0x3C, 0x1170 - seq);
        }
        put(m, 0x1170, 3);
        constexpr Word move = 0xC00 + 2 * 0xD4, aim = 0xC00 + 3 * 0xD4;
        put(m, move + 0xC0, 0x1180 - move);
        put(m, move + 0xC4, 2);
        put(m, 0x1180, 1);
        write(m, 0x1184, 1);
        write(m, 0x1190, .25f);
        text(0x118C, 0x1208, "ANIMTAG_STARTCYCLE_N", 8);
        put(m, aim + 0xC0, 0x11A0 - aim);
        put(m, aim + 0xC4, 4);
        put(m, 0x11A0, 9);
        write(m, 0x11A4, -50);
        put(m, 0x11AC, 10);
        write(m, 0x11B0, 50);
        write(m, 0x11BC, 40);
        text(0x11B8, 0x1248, "ANIMTAG_AIMLIMIT_YAWMAX_WALK", 8);
        put(m, 0x11C4, 20);
        write(m, 0x11C8, 80);
        scene.entities = entities;
        scene.model.studio = m;
        scene.animset_version = 2;
        scene.active_weapon = gun;
        scene.weapon_data = data;
        scene.item_name = "weapon_ak47";
        scene.direct_velocity = true;
        put(data, 0xC8, 3);
        write(data, 0x134, 200);
        write(data, 0x138, 100);
        put(actor, 0x2F08, 0x110001);
        put(actor, 0x104, 1);
        put(actor, 0x299C, 13);
        put(state, 0x50, 0);
        write(state, 0x124, 1);
        put(layers, 0x168, 2);
        put(record, 0x22C, 0);
        write(record, 0x1C, 64);
        write(record, 0x4C, 1.f / 16);
        in.descriptors = {};
    }

    auto animate() {
        const auto passes = begin_resolver_record_ordinary(owner, record, false, !in.previous.empty());
        return run_resolver_studio_animation_passes(passes, in, scene);
    }
};

void studio() {
    ActorModel f;
    const auto shots = f.animate();
    CHECK(f.in.descriptors.empty());
    CHECK(get(f.state, 0x50) == 3 && get(f.state, 0x344) == 2);
    CHECK(get(f.state, 0x64) == 0x4444 && scalar(f.state, 0xF4) == .32f);
    CHECK(scalar(f.state, 0x334) == -50 && scalar(f.state, 0x338) == 50);
    CHECK(scalar(f.state, 0x340) == 80);
    CHECK(scalar(f.state, 0x98) == .25f); // start .25, plus one full cycle
    CHECK(scalar(f.state, 0x174) == 50);
    CHECK(scalar(f.state, 0x180) > .06f && scalar(f.state, 0x180) < .062f);
    CHECK(std::bit_cast<float>(shots[0].pose[2]) == .75f);
    CHECK(std::bit_cast<float>(shots[0].pose[3]) == 1);
    CHECK(std::bit_cast<float>(shots[0].pose[4]) == 0);
    CHECK(std::bit_cast<float>(shots[0].pose[7]) == .5f);
    CHECK(shots[1].pose[7] != shots[2].pose[7]);
    ActorModel gun;
    put(gun.gun, 0x3328, 1);
    gun.actor[0x9975] = std::byte{1};
    gun.scene.item_name = "weapon_mag7";
    put(gun.data, 0xC8, 4);
    const auto alt = gun.animate();
    CHECK(scalar(gun.state, 0xF4) == .64f);
    CHECK(std::bit_cast<float>(alt[0].pose[6]) == .05f);
    CHECK(scalar(gun.state, 0x338) == 49.5f);
    ActorModel stale;
    stale.entities[1].serial++;
    stale.animate();
    CHECK(get(stale.state, 0x64) == 0);
    CHECK(scalar(stale.state, 0xF4) == 64.f / 260);
    CHECK(scalar(stale.state, 0x338) == 58);
    ActorModel airborne;
    put(airborne.actor, 0x104, 0);
    put(airborne.record, 0x38, 0);
    write(airborne.record, 0x4C, 1.12f);
    auto falling = airborne.animate();
    CHECK(scalar(airborne.state, 0x124) == 0);
    CHECK(std::fabs(std::bit_cast<float>(falling[0].pose[8]) - .5f) < 1e-5f);
    ActorModel climbing;
    put(climbing.actor, 0x104, 0);
    put(climbing.record, 0x38, 0);
    climbing.actor[0x25C] = std::byte{9};
    write(climbing.actor, 0x3244, 1);
    write(climbing.record, 0x24, 150);
    auto ladder = climbing.animate();
    CHECK(scalar(climbing.state, 0x12C) == .3125f);
    CHECK(std::bit_cast<float>(ladder[0].pose[9]) == .625f);
    CHECK(std::bit_cast<float>(ladder[0].pose[10]) == .75f);
    ActorModel rows;
    rows.in.previous = rows.previous;
    rows.in.rows = rows.rows;
    put(rows.owner, 0x1074, 0x50);
    rows.animate();
    CHECK(scalar(rows.state, 0xEC) == 62.5f);
    CHECK(scalar(rows.state, 0x110) == 2 * tick);
    CHECK(scalar(rows.state, 0x340) == 80);
    CHECK(scalar(rows.actor, 0x2780) == .78125f);
    ActorModel linked;
    Bytes world(0x2954);
    put(world, 0x2950, 333);
    linked.scene.linked_actor = world;
    linked.scene.linked_model = linked.scene.model;
    linked.scene.playback_version = 0x34EA;
    put(linked.actor, 0x104, 5);
    put(linked.record, 0x38, 5);
    put(linked.gun, 0x3264, 0x170002);
    put(linked.state, 0x68, 0x4444);
    put(linked.layers, 0x10, 0xFFFFFFFFu);
    put(linked.layers, 0x48, 3);
    put(linked.model.bytes, 0xC00 + 3 * 0xD4 + 12, 1);
    write(linked.layers, 0x58, 1);
    write(linked.layers, 0x60, 2);
    write(linked.layers, 0x64, .25f);
    write(world, 0x2778, .375f);
    const auto world_shots = linked.animate();
    CHECK(scalar(linked.state, 0xA4) == 3.1f / 16);
    CHECK(get(world, 0x28C0) == 3 && scalar(world, 0xA14) == .375f);
    CHECK(scalar(world, 0x2704) == 16 && world[0x270D] == std::byte{1});
    CHECK(scalar(world, 0xA18) == 2 && linked.in.linked_pose.empty());
    CHECK(std::bit_cast<float>(world_shots[1].pose[24]) == .375f);
    write(linked.record, 0x4C, 2.f / 16);
    linked.animate();
    CHECK(get(world, 0x28C0) == 0 && world[0x270D] == std::byte{});
    CHECK(get(world, 0xA14) == 0 && get(world, 0xA18) == 0);
    linked.entities[2].serial++;
    CHECK(linked.animate()[0].pose[24] == 0);
}

void movement_start() {
    constexpr Word move = 0xC00 + 2 * 0xD4;
    ActorModel empty;
    write(empty.record, 0x22C, .625f);
    put(empty.model.bytes, move + 0xC4, 0);
    empty.animate();
    // At 10443EE5 a sequence without tags retains its movement cycle.
    // The following movement step adds one whole cycle.
    CHECK(scalar(empty.state, 0x98) == .625f);
    ActorModel missing;
    write(missing.record, 0x22C, .625f);
    put(missing.model.bytes, move + 0xC4, 1);
    missing.animate();
    // With a nonempty tag table, the only N tag is outside [0,1).
    CHECK(scalar(missing.state, 0x98) == 0);
}

void pose_bindings() {
    ActorModel model;
    std::memcpy(model.model.bytes.data() + 0x1440, "BODY_PITCH", 11);
    auto shots = model.animate();
    CHECK(get(model.state, 0x208) == 2 && std::bit_cast<float>(shots[0].pose[2]) == .75f);
    CHECK(get(model.state, 0x20C) == 0x10B8F2FC && get(model.state, 0x1B8) == 0x10C1B97C);
    CHECK(get(model.state, 0x1F4) == 0); // animset 2 skips the legacy run binding
    // Same-model retry at 10444495 uses the saved name token.
    model.state[0x204] = std::byte{};
    put(model.state, 0x208, 0xFFFFFFFFu);
    write(model.record, 0x4C, 2.f / 16);
    write(model.record, 0x28, 20);
    shots = model.animate();
    CHECK(model.state[0x204] == std::byte{1} && get(model.state, 0x208) == 2);
    CHECK(std::bit_cast<float>(shots[0].pose[2]) == .625f);
    // A cached physical slot can outlive its studio descriptor.
    put(model.state, 0x208, 20);
    write(model.actor, 0x2778 + 20 * 4, .75f);
    write(model.record, 0x4C, 3.f / 16);
    shots = model.animate();
    CHECK(shots[0].pose[20] == 0 && get(model.state, 0x208) == 20);
}

void actor_transforms() {
    ActorModel model;
    put(model.actor, 0x64, 2);
    put(model.actor, 0xE8, 0x1800);
    write(model.actor, 0xD4, 17);
    write(model.actor, 0x138, 5000);
    write(model.record, 0x14, 12);
    write(model.record, 0x18, 36);
    write(model.record, 0x2C, 90);
    put(model.model.bytes, 0xC00 + 12, 1);
    const auto shots = model.animate();
    CHECK(scalar(model.actor, 0xAC) == 500 && scalar(model.actor, 0xB0) == 12);
    CHECK(scalar(model.actor, 0xB4) == 36 && scalar(model.actor, 0x138) == 5000);
    CHECK(scalar(model.actor, 0xD4) == shots[0].yaw && scalar(model.actor, 0xC8) == shots[0].yaw);
    CHECK(get(model.actor, 0xE8) == 0x8000);
    CHECK(scalar(model.actor, 0x450) == 500 && scalar(model.actor, 0x460) == 12);
    CHECK(scalar(model.actor, 0x470) == 36 && scalar(model.actor, 0x46C) == 1);
    CHECK(std::fabs(scalar(model.actor, 0x444) - std::cos(shots[0].yaw * .0174532924f)) < .000001f);
    CHECK(scalar(model.actor, 0x2704) == 16 && model.actor[0x270D] == std::byte{1});
    // Absolute position and sequence are unchanged on the next record.
    write(model.actor, 0xAC, 45);
    write(model.actor, 0x2704, 37);
    write(model.record, 0x4C, 2.f / 16);
    model.animate();
    CHECK(scalar(model.actor, 0xAC) == 45 && scalar(model.actor, 0x2704) == 37);
}

void strafe_transition() {
    ActorModel f;
    f.actor[0x9AE0] = std::byte{1};
    f.actor[0xCF72] = std::byte{0x59};
    f.animate();
    CHECK(f.actor[0x10386] == std::byte{1} && scalar(f.actor, 0x10388) == .15f);
    CHECK(scalar(f.actor, 0x1038C) == 1.f / 16 && scalar(f.actor, 0x10390) == 1.f / 16 + .15f);
    CHECK(f.actor[0xCF72] == std::byte{0x59} && get(f.actor, 0xCF74) == 0);
    CHECK(f.state[0x1A0] == std::byte{1});
    // The test at 104415D5 reads the previous transition's timer.
    // A positive value blocks this activation before the helper call.
    write(f.actor, 0xCF74, 1);
    write(f.record, 0x4C, 2.f / 16);
    f.state[0x1A0] = std::byte{};
    f.animate();
    CHECK(scalar(f.actor, 0x1038C) == 1.f / 16);
    write(f.actor, 0xCF74, 0);
    write(f.record, 0x4C, 3.f / 16);
    f.state[0x1A0] = std::byte{};
    f.animate();
    CHECK(scalar(f.actor, 0x1038C) == 3.f / 16);
}

void capture_layers() {
    ActorModel f, other;
    Bytes world(0x2954);
    put(world, 0x2950, 333);
    f.scene.linked_actor = world;
    f.scene.linked_model = other.scene.model;
    put(f.gun, 0x3264, 0x170002);
    put(f.actor, 0xF4, 2);
    const auto rename = [](ActorModel& actor, Word index, const char* name) {
        std::memcpy(actor.model.bytes.data() + 0x1100 + index * 16, name, std::strlen(name) + 1);
    };
    rename(f, 2, "MoVe");
    rename(other, 4, "MOVE_T");
    for (Word i = 0; i < 13; ++i) {
        const auto row = Image(f.layers).subspan(i * 0x38, 0x38);
        put(row, 8, 333);
        put(row, 0xC, 11);
        put(row, 0x10, 0x1234);
        put(row, 0x18, 2);
        write(row, 0x20, 1);
        put(row, 0x30, 0x9999);
        put(row, 0x34, i + 42);
    }
    put(f.layers, 0x18, 1);
    write(f.layers, 0x38 + 0x20, 0);
    write(f.layers, 2 * 0x38 + 0x20, -1);
    put(f.layers, 3 * 0x38 + 0x18, 99);
    const auto row = [&](Word i, Word off) { return get(f.record, 0xB0 + i * 0x38 + off); };
    const auto capture = [&] { capture_resolver_layers_ordinary(f.in, f.scene); };
    const auto initial = f.layers;
    f.entities[1].serial++;
    capture();
    CHECK(f.layers == initial && std::memcmp(initial.data(), f.record.data() + 0xB0, 0x2D8) == 0);
    CHECK(get(f.record, 0x3C) == 0x110001);
    f.entities[1].serial--;
    f.entities[2].serial++;
    capture();
    for (Word i = 0; i < 13; ++i) {
        CHECK(row(i, 8) == 222 && row(i, 0x30) == 0xABCD);
        CHECK(row(i, 0xC) == 11 && row(i, 0x10) == 0x1234 && row(i, 0x34) == i + 42);
    }
    f.entities[2].serial--;
    capture();
    CHECK(f.layers == initial);
    for (Word i = 0; i < 3; ++i)
        CHECK(row(i, 8) == 222 && row(i, 0xC) == 11 && row(i, 0x10) == 0x1234);
    CHECK(row(3, 8) == 333 && row(3, 0xC) == 99 && row(3, 0x10) == 0xFFFFFFFFu);
    for (Word i = 4; i < 13; ++i)
        CHECK(row(i, 8) == 333 && row(i, 0xC) == 2 && row(i, 0x10) == 4);
    put(f.actor, 0xF4, 3);
    capture();
    CHECK(row(4, 0x10) == 2);
    put(f.actor, 0xF4, 2);
    rename(other, 0, "move_t");
    capture();
    CHECK(row(4, 0x10) == 2); // team-specific index zero falls through
    rename(other, 0, "idle");
    put(world, 0x2950, 222);
    const auto at = 4 * 0x38u;
    put(f.layers, at + 0xC, 2);
    put(f.layers, at + 0x10, 1);
    capture();
    CHECK(row(4, 0x10) == 1); // matching in-range hit
    put(f.layers, at + 0x10, 0xFFFFFFFFu);
    capture();
    CHECK(row(4, 0x10) == 0xFFFFFFFFu); // cached miss
    put(f.layers, at + 0x10, 5);
    capture();
    CHECK(row(4, 0x10) == 4); // index equal to sequence count is stale
    put(f.layers, at + 0x10, 1);
    put(f.layers, at + 0xC, 3);
    capture();
    CHECK(row(4, 0x10) == 4 && row(4, 0xC) == 2);
    put(world, 0x2950, 0);
    capture();
    CHECK(row(4, 8) == 222 && row(4, 0xC) == 3 && row(4, 0x10) == 0xFFFFFFFFu);
    put(world, 0x2950, 333);
    rename(other, 4, "idle");
    rename(other, 2, "still");
    rename(other, 0, "move");
    capture();
    CHECK(row(4, 0x10) == 0);
    put(f.actor, 0x2F08, 0xFFFFFFFFu);
    capture();
    CHECK(get(f.record, 0x3C) == 0xFFFFFFFFu);
    CHECK(std::memcmp(f.layers.data(), f.record.data() + 0xB0, 0x2D8) == 0);
}

void lean_cache() {
    ActorModel f, other;
    Bytes world(0x2954);
    put(world, 0x2950, 333);
    f.scene.linked_actor = world;
    f.scene.linked_model = other.scene.model;
    put(f.gun, 0x3264, 0x170002);
    put(f.state, 0x68, 0x4444);
    // A missing label is unreachable with a cached result, but the
    // lookup after invalidating that result must visit the bad offset.
    put(other.model.bytes, 0xC04, 0x70000000);
    const auto run = [&](Word token) {
        put(f.layers, 0x10, 0xFFFFFFFFu);
        put(f.layers, 0x2A8, token);
        put(f.layers, 0x2AC, 4);
        put(f.layers, 0x2B0, 2);
        put(f.layers, 0x2B8, 0);
        f.animate();
    };
    run(333);
    CHECK(scalar(f.state, 0x180) > 0);
    write(f.record, 0x4C, 2.f / 16);
    write(f.layers, 0x218, .75f);
    write(f.layers, 0x21C, -2);
    write(f.layers, 0x258, 4);
    bool caught = false;
    try {
        run(222);
    } catch (const std::out_of_range&) {
        caught = true;
    }
    CHECK(caught);
    // 1043EDB5 updates layer 9 before layer 10 and the failed lean lookup.
    CHECK(scalar(f.layers, 0x218) == .625f);
    CHECK(scalar(f.layers, 0x25C) == .25f);
}

void policy_and_cycle() {
    ActorModel f;
    Bytes local(0x10414), resource(0x103C), settings(0x296D7), rules(0x7D);
    ResolverAnimationPolicy policy{};
    CHECK(!resolver_skip_extras(f.in, policy));
    policy.local_token = 0xABCD;
    CHECK(resolver_skip_extras(f.in, policy));
    policy.local_token = 0xBCDE;
    policy.local = local;
    put(local, 0xF4, 2);
    put(f.actor, 0xF4, 2);
    CHECK(resolver_skip_extras(f.in, policy));
    policy.mp_teammates_are_enemies = 1;
    CHECK(!resolver_skip_extras(f.in, policy));
    policy.game_type = 6;
    put(local, 0x10410, 0xFFFFFFFFu);
    put(f.actor, 0x10410, 0xFFFFFFFFu);
    CHECK(!resolver_skip_extras(f.in, policy));
    put(local, 0x10410, 4);
    put(f.actor, 0x10410, 4);
    CHECK(resolver_skip_extras(f.in, policy));
    policy.game_type = policy.mp_teammates_are_enemies = 0;
    f.actor[0xED] = std::byte{1};
    put(local, 0x64, 3);
    put(f.actor, 0x64, 64);
    CHECK(!resolver_skip_extras(f.in, policy));
    policy.player_resource = resource;
    put(resource, 0xF38 + 12, 3);
    put(resource, 0xF38 + 256, 3);
    CHECK(resolver_skip_extras(f.in, policy));
    put(resource, 0xF38 + 256, 2);
    CHECK(!resolver_skip_extras(f.in, policy));
    put(f.actor, 0x64, 0xFFFFFFFFu);
    CHECK(resolver_skip_extras(f.in, policy));
    put(f.actor, 0xF4, 3);
    policy.settings = settings;
    settings[0x296D4] = std::byte{1};
    CHECK(resolver_suppress_alternative(policy));
    settings[0x296D6] = std::byte{2};
    CHECK(!resolver_suppress_alternative(policy));
    policy.game_rules = rules;
    rules[0x7C] = std::byte{1};
    CHECK(resolver_suppress_alternative(policy));
    rules[0x7C] = std::byte{};
    policy.sv_legacy_desync = 1;
    f.in.previous = f.previous;
    write(f.owner, 0x1014, 50);
    write(f.owner, 0x1010, -50);
    put(f.record, 0x38, 0);
    put(f.actor, 0x104, 0);
    put(f.record, 0x1A8, 2);
    put(f.previous, 0x1A8, 2);
    write(f.record, 0x1B8, .5f);
    write(f.record, 0x1BC, .5f);
    write(f.previous, 0x1BC, .375f);
    f.record[6] = std::byte{1};
    f.owner[0x3B] = f.owner[0x3C] = std::byte{1};
    constexpr Word seq = 0xC00 + 2 * 0xD4;
    f.model.put(seq + 8, 0x12A0 - seq);
    constexpr char jump[] = "ACT_CSGO_JUMP";
    std::memcpy(f.model.bytes.data() + 0x12A0, jump, sizeof(jump));
    auto inputs = prepare_resolver_pose_inputs(f.in, f.scene, policy);
    CHECK(f.owner[0x3D] == std::byte{1} && inputs.third_pass && inputs.flag6);
    CHECK(!inputs.skip_extras && !inputs.suppress_alternative);
    CHECK(scalar(f.state, 0x110) == 1);
    for (const auto& shot : inputs.snapshots)
        CHECK(std::fabs(std::bit_cast<float>(shot.pose[8]) - .28175f) < .00001f);
    const auto plan = pack_resolver_poses(inputs, f.owner, 1, f.record, 2);
    CHECK(plan.available.alternative && plan.available.sides);
    auto cycle = resolver_animation_cycle(f.in, f.scene.model);
    CHECK(cycle.activity == 985 && cycle.parameter == 8);
    constexpr char fall[] = "act_csgo_fall";
    std::memcpy(f.model.bytes.data() + 0x12A0, fall, sizeof(fall));
    CHECK(resolver_animation_cycle(f.in, f.scene.model).activity == 986);
    f.model.put(seq + 16, 989);
    constexpr char unknown[] = "ACT_UNKNOWN";
    std::memcpy(f.model.bytes.data() + 0x12A0, unknown, sizeof(unknown));
    CHECK(resolver_animation_cycle(f.in, f.scene.model).activity == 989);
    f.model.put(seq + 8, 0);
    CHECK(resolver_animation_cycle(f.in, f.scene.model).activity == 989);
    f.model.put(seq + 12, 0x1000);
    f.model.put(seq + 16, 986);
    CHECK(resolver_animation_cycle(f.in, f.scene.model).activity == 986);
    put(f.actor, 0x2950, 0);
    CHECK(!resolver_animation_cycle(f.in, f.scene.model).animation_and_model);
    // Unreached lookups must not inspect missing model or state data.
    put(f.actor, 0x2950, 222);
    put(f.record, 0x38, 1);
    auto short_model = f.scene.model;
    short_model.studio = short_model.studio.first(1);
    CHECK(!resolver_animation_cycle(f.in, short_model).animation_and_model);
    put(f.record, 0x38, 0);
    write(f.record, 0x1BC, .125f);
    CHECK(!resolver_animation_cycle(f.in, short_model).animation_and_model);
    write(f.record, 0x1BC, .5f);
    f.in.state = f.in.state.first(0x114);
    f.model.put(seq + 16, 989);
    CHECK(resolver_animation_cycle(f.in, f.scene.model).activity == 989);
}
}

int main() {
    single();
    multiple();
    repeated_time();
    gates();
    velocity_history();
    studio();
    movement_start();
    pose_bindings();
    actor_transforms();
    strafe_transition();
    capture_layers();
    lean_cache();
    policy_and_cycle();
    std::printf("resolver animation %u checks passed\n", checks);
}
