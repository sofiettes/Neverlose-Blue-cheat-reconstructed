#include "fc/resolver_admission.hpp"
#include "resolver_studio_fixture.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using namespace fc;
using Word = std::uint32_t;
using Bytes = std::vector<std::byte>;
using Image = std::span<std::byte>;
unsigned checks;

void check(bool pass, unsigned line) {
    ++checks;
    if (!pass) {
        std::fprintf(stderr, "admission check failed on line %u\n", line);
        throw std::runtime_error("resolver admission test failed");
    }
}

#define CHECK(x) check((x), __LINE__)

constexpr Word root = 0x42230000;
constexpr Word engine = 0x10000, clock_data = 0x16000, local = 0x30000;
constexpr Word owner = 0x40000, actor = 0x50000, state = 0x62000, layers = 0x62400;
constexpr Word table = 0x63000, current = 0x64000, previous = 0x65000, rows = 0x66000;
constexpr Word proxy = 0x67000, resource = 0x68000, settings = 0x70000, rules = 0x9A000;
constexpr Word names = 0xA0000, dict = 0xA0100, cells = 0xA0200, data = 0xA1000;
constexpr Word job = 0xA2000;

struct Fixture {
    Bytes globals = Bytes(0x300000), allocation = Bytes(0xA0000);
    ResolverReplayRegion regions[2]{{root, globals}, {engine, allocation}};
    ResolverAnimationEntity entities[3]{{}, {actor, 9}, {}};
    ResolverAdmissionWorld world{regions, entities, Image(allocation).first(0x5300), 0, 0, 0};

    Image at(Word address) {
        return address >= root ? Image(globals).subspan(address - root)
                               : Image(allocation).subspan(address - engine);
    }

    void put(Word address, Word value) { std::memcpy(at(address).data(), &value, 4); }

    void set(Word address, unsigned char value) { at(address)[0] = std::byte{value}; }

    Word get(Word address) {
        Word value;
        std::memcpy(&value, at(address).data(), 4);
        return value;
    }

    Fixture() {
        put(engine + 0x108, 6);
        put(engine + 0x388, 2);
        put(0x424AFD68, proxy);
        put(proxy, local);
        put(0x4223CA04, clock_data);
        put(clock_data + 0x18, 2);
        put(clock_data + 0x20, std::bit_cast<Word>(1.f / 64));
        put(0x424F45B4, owner);
        put(owner, actor);
        put(owner + 4, 1);
        set(owner + 0x3F, 7);
        put(actor, 0x10BFCBCC);
        put(actor + 0x64, 1);
        put(actor + 0xF4, 2);
        put(local + 0xF4, 3);
        put(actor + 0x9960, state);
        put(actor + 0x2990, layers);
        put(0x42515C80, proxy + 4);
        put(proxy + 4, resource);
        put(owner + 0xA0, proxy + 8);
        put(proxy + 8, owner + 0xA0);
        put(owner + 0xA4, table);
        put(owner + 0xA8, 4);
        put(owner + 0xAC, 7);
        put(owner + 0xB0, 2);
        put(table + 12, current);
        put(table, previous);
        put(owner + 0x1070, rows);
        put(owner + 0x1074, rows + 0x50);
        put(0x4223F428, clock_data + 0x100);
        put(clock_data + 0x26C, 55);
        put(0x424B1C98, clock_data + 0x400);
        put(clock_data + 0x478, 0xFFFFFFFEu);
        put(0x424F639C, settings);
        put(0x4223FE60, proxy + 12);
        put(proxy + 12, rules);
        put(engine + 0x52C0, names);
        put(names + 0x40, dict);
        put(dict + 0xC, cells);
        put(dict + 0x1A, 1);
        put(cells + 0x28, data);
        set(data + 0x74, 5);
        set(data + 0x13C, 7);
    }

    auto take(Word target = 1) { return admit_resolver_target(target, world); }
};

void query() {
    Fixture f;
    CHECK(resolver_player_info_flag(0, f.world) == 0);
    CHECK(resolver_player_info_flag(1, f.world) == 5);
    CHECK(!resolver_player_is_hltv(1, f.world));
    f.set(data + 0x75, 1);
    CHECK(resolver_player_is_hltv(1, f.world));
    CHECK(resolver_player_info_flag(2, f.world) == 0);
    f.put(data, 0xFFFFFFFFu);
    f.put(data + 4, 0x02F0FFFFu);
    CHECK(resolver_player_info_flag(1, f.world) == 7);
    CHECK(!resolver_player_is_hltv(1, f.world));
    f.set(data + 0x13D, 1);
    CHECK(resolver_player_is_hltv(1, f.world));
    f.put(cells + 0x30, cells + 0x300);
    f.put(cells + 0x300, cells + 0x400);
    CHECK(resolver_player_info_flag(1, f.world) == 7);
    f.put(cells + 0x30C, 2);
    f.put(cells + 0x414, data + 0x200);
    f.set(data + 0x274, 11);
    CHECK(resolver_player_info_flag(1, f.world) == 11);
    f.put(cells + 0x414, 0);
    CHECK(resolver_player_info_flag(1, f.world) == 0);
    f.put(engine + 0x52C0, 0);
    CHECK(resolver_player_info_flag(1, f.world) == 0);
    f.put(engine + 0x388, 0);
    CHECK(resolver_player_info_flag(1, f.world) == 0);
}

void admission() {
    Fixture f;
    CHECK(!f.take(0) && !f.take(2) && !f.take(3));
    f.put(engine + 0x108, 5);
    CHECK(!f.take());
    f.put(engine + 0x108, 6);
    f.put(proxy, 0);
    CHECK(!f.take());
    f.put(proxy, local);
    f.put(actor, 0x10BC1784);
    CHECK(!f.take());
    f.put(actor, 0x10BFCBCC);
    CHECK(f.at(owner + 0x3F)[0] == std::byte{7});
    f.set(current + 6, 1);
    f.set(rules + 0x7C, 1);
    f.world.sv_legacy_desync = 1;
    auto a = f.take();
    CHECK(a && a->tokens.owner == owner && a->tokens.current == current);
    CHECK(a->previous == previous && a->query_13c == 5);
    auto& in = a->images;
    CHECK(in.owner.data() == f.at(owner).data() && in.actor.data() == f.at(actor).data());
    CHECK(in.current.data() == f.at(current).data() && in.previous.data() == f.at(previous).data());
    CHECK(in.rows.size() == 0x50 && in.rows.data() == f.at(rows).data());
    CHECK(in.stamp == 55 && in.target_count34 == -2);
    CHECK(in.layers.data() == f.at(layers).data() && in.state.data() == f.at(state).data());
    CHECK(a->policy.game_rules.data() == f.at(rules).data());
    CHECK(a->policy.local_token == local && a->policy.sv_legacy_desync == 1);
    CHECK(!f.take());
    CHECK(f.get(owner + 0x1074) == rows + 0x50);
    // The full pose caller clears admitted rows after the final snapshot.
    // Keep this synthetic actor dead to isolate pending queue consumption.
    f.set(actor + 0x9B14, 1);
    auto pose = prepare_resolver_pose_inputs(in, {}, a->policy);
    CHECK(pose.suppress_alternative && pose.third_pass && pose.flag6);
    CHECK(f.get(owner + 0x1074) == rows && in.rows.empty());
    f.put(owner + 0xB0, 1);
    f.put(owner + 0xA0, 0);
    f.set(owner + 0x3F, 1);
    f.set(current + 6, 0);
    auto single = f.take();
    CHECK(single && !single->previous && single->images.previous.empty());
    CHECK(single->images.owner.size() >= 0x8D70);
    CHECK(single->policy.settings.data() == f.at(settings).data());
    f.set(owner + 0x3F, 1);
    f.put(0x424F639C, 0);
    CHECK(f.take()->policy.settings.empty());
    f.set(owner + 0x3F, 1);
    f.regions[0].bytes = Image(f.globals).first(0x424F639C - root);
    CHECK(f.take()->policy.settings.empty());
    f.regions[0].bytes = f.globals;
    f.put(owner + 0xB0, 2);
    f.put(owner + 0xA0, proxy + 8);
    f.put(proxy + 8, proxy + 0x40);
    f.put(proxy + 0x44, table + 20);
    f.put(proxy + 0x48, 8);
    f.put(table + 20, previous + 0x100);
    f.set(owner + 0x3F, 1);
    CHECK(f.take()->previous == previous + 0x100);
}

void active() {
    Fixture f;
    auto reject = [&] {
        f.set(owner + 0x3F, 1);
        f.put(owner + 0x1074, rows + 0x28);
        CHECK(!f.take());
        CHECK(f.at(owner + 0x3F)[0] == std::byte{} && f.get(owner + 0x1074) == rows);
    };
    f.put(owner, 0);
    reject();
    f.put(owner, actor);
    f.put(owner + 0xB0, 0);
    reject();
    f.put(owner + 0xB0, 1);
    f.set(actor + 0x25F, 1);
    reject();
    f.set(actor + 0xED, 1);
    reject();
    f.put(proxy + 4, 0);
    reject();
    f.put(proxy + 4, resource);
    f.set(resource + 0x1141, 1);
    f.set(owner + 0x3F, 1);
    auto a = f.take();
    CHECK(a && a->policy.player_resource.data() == f.at(resource).data());
    f.put(actor + 0x64, 0xFFFFFFFFu);
    CHECK(!resolver_actor_active(f.at(actor), f.at(resource)));
    f.set(actor + 0x25F, 0);
    CHECK(resolver_actor_active(f.at(actor), {}));
    f.put(actor + 0x64, 1);
    f.set(owner + 0x3F, 1);
    f.put(owner + 0x1074, rows + 1);
    bool caught = false;
    try {
        (void)f.take();
    } catch (const std::invalid_argument&) {
        caught = true;
    }
    CHECK(caught && f.at(owner + 0x3F)[0] == std::byte{});
}

struct Probe : ResolverHistoryWorld {
    ResolverHullSweep swept{};
    ResolverHullHit hit{};
    Word calls{};

    ResolverHullHit sweep_virtual14(const ResolverHullSweep& request) override {
        ++calls;
        swept = request;
        return hit;
    }

    float friction_virtual10(std::int16_t) override {
        throw std::runtime_error("unexpected friction request");
    }
};

void air_velocity() {
    TrialStudio c, p, globals, model, container;
    container.put(0, actor);
    container.put(0xCC, 0x81000);
    container.put(0xD0, 0x81030);
    c.f(0x228, 1);
    c.f(0x4C, 1);
    c.f(0x10, 10);
    c.f(0x14, 3);
    c.f(0x18, 60);
    c.put(0x40, 4);
    c.f(0x50, 4.f / 64);
    c.f(0x1B8, 1);
    c.f(0x1BC, 3.f / 64);
    p.f(0x10, 8);
    p.f(0x18, 55);
    p.f(0x1BC, .8f);
    globals.f(0x20, 1.f / 64);
    model.put(model.seq + 0xC, 0x1000);
    model.put(model.seq + 0x10, 985);
    ResolverAnimationImages in{};
    in.owner = container.bytes;
    in.current = c.bytes;
    in.globals = globals.bytes;
    ResolverHistoryPhysics physics{};
    physics.mins = {-16, -16, 0};
    physics.maxs = {16, 16, 72};
    physics.gravity = 800;
    physics.jump_impulse = 300;
    Probe probe;
    auto apply = [&](float bound = 3500.f, ResolverHistoryWorld* world = nullptr) {
        return prepare_resolver_air_velocity_ordinary(in, {model.bytes}, physics, bound, world);
    };
    auto velocity = [&](Word i = 2) {
        float result;
        std::memcpy(&result, c.bytes.data() + 0x1C + 4 * i, 4);
        return result;
    };
    c.f(0x24, 999);
    CHECK(!apply() && velocity() == 999);
    in.previous = p.bytes;
    c.put(0x38, 1);
    CHECK(!apply() && velocity() == 999);
    c.put(0x38, 0);
    bool caught = false;
    try {
        (void)apply();
    } catch (const std::invalid_argument&) {
        caught = true;
    }
    CHECK(caught && velocity() == 999);
    CHECK(apply(3500, &probe));
    CHECK(std::memcmp(container.bytes.data() + 0xD0, container.bytes.data() + 0xCC, 4) == 0);
    CHECK(std::memcmp(container.bytes.data() + 0xBC, c.bytes.data() + 0x4C, 4) == 0);
    CHECK(probe.calls == 1 && probe.swept.site == 0x413592C3);
    CHECK(probe.swept.actor == actor && probe.swept.mask == 0x0200400B);
    CHECK(probe.swept.mins == physics.mins && probe.swept.maxs == physics.maxs);
    CHECK((probe.swept.center == ResolverHullVector{10, 3, 96}));
    CHECK((probe.swept.extents == ResolverHullVector{16, 16, 36}));
    CHECK(probe.swept.delta[2] == -13.18359375f && probe.swept.start_offset[2] == -36);
    CHECK(probe.swept.swept && !probe.swept.ray && probe.swept.collision_group == 8);
    CHECK((probe.swept.start == ResolverHullVector{10, 3, 60}));
    CHECK((probe.swept.end == ResolverHullVector{10, 3, 46.81640625f}));
    CHECK(velocity(0) == 32 && velocity(1) == 48 && velocity() == 237.5f);
    probe.hit.end[2] = 54;
    probe.hit.normal[2] = .7f;
    probe.hit.fraction = .5f;
    CHECK(apply(3500, &probe) && velocity() == 109.25f);
    probe.hit.normal[2] = .699f;
    CHECK(apply(3500, &probe) && velocity() == 237.5f);
    probe.hit.normal[2] = 1;
    probe.hit.fraction = 1;
    CHECK(apply(3500, &probe) && velocity() == 237.5f);
    probe.hit.start_solid = true;
    CHECK(apply(3500, &probe) && velocity() == 109.25f);
    probe.hit.start_solid = false;
    probe.hit.all_solid = true;
    c.f(0x5C, 1);
    c.put(0x38, 2);
    CHECK(resolver_air_height_shift(in, {model.bytes}) == 9.f);
    CHECK(apply(3500, &probe) && velocity() == -82.75f);
    c.put(0x38, 0);
    c.f(0x5C, 0);
    p.put(0x38, 2);
    p.f(0x5C, 1);
    CHECK(resolver_air_height_shift(in, {model.bytes}) == -9.f);
    CHECK(apply(3500, &probe) && velocity() == 301.25f);
    c.f(0x5C, 1);
    p.f(0x60, 6);
    CHECK(apply(3500, &probe) && velocity() == -82.75f);
    p.f(0x60, 0);
    c.f(0x1B8, 0);
    CHECK(apply(-80, &probe) && velocity() == 80 && probe.swept.end[2] == 55.41015625f);
    c.f(0x1B8, 1);
    p.put(0x38, 1);
    c.f(0x5C, 0);
    model.put(model.seq + 4, 0xB00 - model.seq);
    std::memcpy(model.bytes.data() + 0xB00, "jump_crouch", 12);
    CHECK(apply() && velocity() > 279.9f && velocity() < 280.f);
    c.f(0x5C, 1);
    p.f(0x5C, 0);
    std::memcpy(model.bytes.data() + 0xB00, "jump", 5);
    CHECK(apply() && velocity() < -104.f && velocity() > -105.f);
    c.f(0x5C, 0);
    p.put(0x38, 0);
    model.put(model.seq + 0x10, 986);
    CHECK(apply() && velocity() == 55);
    p.f(0x18, 0);
    CHECK(apply() && velocity() == 300);
    c.put(0x40, 1);
    CHECK(apply() && velocity() == 935);
    c.put(0x40, 4);
    model.put(model.seq + 0x10, 985);
    p.f(0x1BC, 3.f / 64);
    p.f(0x1C, 64);
    c.f(0x14, 2);
    CHECK(apply() && std::fabs(velocity(0) - 17.3183f) < .001f);
    CHECK(std::fabs(velocity(1) - 41.81f) < .001f);
    c.f(0x14, 0);
    CHECK(apply(30) && velocity(0) == 30 && velocity(1) == 0 && velocity() == 30);
    c.f(0x10, std::numeric_limits<float>::quiet_NaN());
    CHECK(apply() && velocity(0) == 0 && velocity(1) == 0 && velocity() == 0);
}

struct Floor : ResolverHistoryWorld {
    Word seeds{}, steps{};

    float friction_virtual10(std::int16_t surface) override {
        CHECK(surface == 17);
        ++seeds;
        return 1;
    }

    ResolverHullHit sweep_virtual14(const ResolverHullSweep& q) override {
        if (q.actor != actor || q.mask != 0x201400Bu || q.collision_group != 8)
            throw std::runtime_error("unexpected prediction hull");
        if (q.site == 0x4146CA12)
            ++steps;
        if (q.site == 0x4146B723 || q.site == 0x4146CA12)
            return {q.start, 0, {0, 0, 1}, false, false, 17};
        return {q.end};
    }
};

struct Ground {
    TrialStudio c, p, g, o;
    Bytes history = Bytes(24 * 10);
    ResolverAnimationImages in{};
    ResolverHistoryPhysics physics{};
    Floor floor;
    static constexpr float step = 62.5f / 64;

    Ground() {
        o.put(0, actor);
        o.put(4, 1);
        o.f(0xC0, 0);
        o.put(0xCC, 0x81000);
        o.put(0xD0, 0x81018);
        o.put(0xD4, 0x810F0);
        o.f(0x24, 4.f / 64);
        g.f(0x20, 1.f / 64);
        c.f(0x10, 6 * step);
        c.f(0x228, 1);
        c.put(0x38, 1);
        p.put(0x38, 1);
        c.put(0x40, 4);
        c.f(0x4C, 4.f / 64);
        c.f(0x6C, 4.f / 64);
        c.f(0x50, 4.f / 64);
        in.current = c.bytes;
        in.previous = p.bytes;
        in.globals = g.bytes;
        in.owner = o.bytes;
        physics.max_speed = 250;
        physics.modifier = 1;
        physics.ground_accel = 16;
        physics.duck_speed = 8;
        physics.mins = {-16, -16, 0};
        physics.maxs = {16, 16, 72};
    }

    auto apply(std::span<const std::byte> older = {}) {
        return prepare_resolver_ground_velocity_ordinary(in, physics, 3500, &floor, history, older);
    }

    float value(std::span<const std::byte> src, Word at) {
        float result;
        std::memcpy(&result, src.data() + at, 4);
        return result;
    }

    float velocity(Word i = 0) { return value(c.bytes, 0x1C + i * 4); }

    Word end() { return std::bit_cast<Word>(value(o.bytes, 0xD0)); }
};

void ground_velocity() {
    Ground a;
    const auto selected = a.apply();
    CHECK(selected.data() == a.history.data() && selected.size() == 72 && a.end() == 0x81048);
    CHECK(a.velocity() == 187.5f && a.velocity(1) == 0 && a.velocity(2) == 0);
    CHECK(a.c.bytes[5] == std::byte{1});
    CHECK(a.floor.seeds == 1 && a.floor.steps == 8);
    CHECK(a.value(a.o.bytes, 0xBC) == 4.f / 64 && a.value(a.o.bytes, 0xC0) == 1);
    for (Word i = 0; i < 3; ++i) {
        CHECK(a.value(selected, 24 * i) == 62.5f * (i + 1));
        CHECK(a.value(selected, 24 * i + 12) == Ground::step * ((i + 1) * (i + 2) / 2));
    }
    Ground inside;
    inside.c.f(0x10, 6 * Ground::step + 0.0249f);
    CHECK(inside.apply().size() == 72);
    Ground outside;
    outside.c.f(0x10, 6 * Ground::step + 0.0251f);
    outside.c.f(0x338, .5f);
    CHECK(outside.apply().empty() && outside.end() == 0x81000);
    CHECK(std::fabs(outside.velocity() - 181.25f) < .001f && outside.c.bytes[5] == std::byte{1});
    Ground small;
    small.o.put(0xD4, 0x81018);
    bool caught = false;
    try {
        (void)small.apply();
    } catch (const std::out_of_range&) {
        caught = true;
    }
    CHECK(caught && small.end() == 0x81000);
    Ground no_motion;
    no_motion.c.f(0x228, 0);
    CHECK(no_motion.apply().empty() && no_motion.velocity() == 0 && !no_motion.floor.steps);
    no_motion.c.f(0x58, std::numeric_limits<float>::max());
    no_motion.o.f(0x24, 6);
    CHECK(no_motion.apply().empty() && !no_motion.floor.steps);
    CHECK(std::fabs(no_motion.velocity() - 225.f) < .001f && no_motion.c.bytes[5] == std::byte{});
    Ground single;
    single.c.put(0x40, 1);
    single.c.f(0x50, 1.f / 64);
    single.c.f(0x18, 1);
    CHECK(single.apply().empty() && single.velocity() == 375 && single.velocity(2) == 64);
    Ground landed;
    landed.p.put(0x38, 0);
    landed.c.f(0x338, 1);
    landed.physics.weapon_speed = 100.f;
    CHECK(landed.apply().empty() && landed.floor.steps == 0);
    CHECK(std::fabs(landed.velocity() - 55.f) < .001f && landed.c.bytes[5] == std::byte{});
    Ground near_cap;
    near_cap.c.f(0x10, 52.f / 16);
    near_cap.physics.weapon_speed = 100.f;
    near_cap.c.bytes[7] = std::byte{1};
    CHECK(near_cap.apply().empty() && near_cap.floor.steps == 0);
    Ground turn;
    TrialStudio older;
    older.f(0x228, 1);
    older.f(0x14, -1);
    turn.p.f(0x228, 1);
    turn.o.f(0xBC, -6);
    CHECK(turn.apply(older.bytes).empty() && turn.floor.steps == 0);
    CHECK(turn.value(turn.o.bytes, 0xBC) == -6 && turn.value(turn.o.bytes, 0xC0) == 0);
    Ground alternate;
    alternate.c.bytes[0xB] = std::byte{1};
    (void)alternate.apply();
    CHECK(alternate.floor.seeds > 1 && alternate.floor.steps > 8);
    Ground stop;
    stop.c.f(0x6C, 1.f / 64);
    stop.c.f(0x10, 4 * Ground::step);
    CHECK(stop.apply().size() == 96 && stop.velocity() == 62.5f);
    stop.c.f(0x6C, 0);
    CHECK(stop.apply().empty() && stop.end() == 0x81000);
}

struct Effects : ResolverQueuedJobEffects {
    Fixture f;
    Word waits{}, releases{};
    bool fail{};

    void wait(Word queue, Word token, Word count, bool all, Word timeout) override {
        CHECK(queue == 0xFF1000 && token == job && count == 1 && all);
        CHECK(timeout == 0xFFFFFFFFu && !releases);
        ++waits;
    }

    void release(Word token) override {
        CHECK(token == job && f.get(owner + 0x107C) == job);
        if (fail)
            throw std::runtime_error("incomplete release");
        ++releases;
    }
};

void jobs() {
    Effects e;
    auto& f = e.f;
    f.put(0x425008FC, 0xFF1000);
    f.put(owner + 0x107C, job);
    finish_resolver_jobs(f.world, e);
    CHECK(f.get(owner + 0x107C) == job && e.releases == 0);
    for (Word status : {0u, 1u, 2u, 3u, 4u, 5u, 0xFFFFFFFFu}) {
        f.set(0x425007F2, 1);
        f.put(owner + 0x107C, job);
        f.put(job + 12, status);
        e.waits = e.releases = 0;
        finish_resolver_jobs(f.world, e);
        CHECK(e.waits == static_cast<Word>(status == 1 || status == 2 || status == 4));
        CHECK(e.releases == 1 && f.get(owner + 0x107C) == 0);
        CHECK(f.at(0x425007F2)[0] == std::byte{} && f.get(owner + 0x1074) == rows + 0x50);
    }
    f.set(0x425007F2, 1);
    f.put(owner + 0x107C, job);
    e.fail = true;
    bool caught = false;
    try {
        finish_resolver_jobs(f.world, e);
    } catch (const std::runtime_error&) {
        caught = true;
    }
    CHECK(caught && f.get(owner + 0x107C) == job && f.at(0x425007F2)[0] == std::byte{1});
}
}

int main() {
    query();
    admission();
    active();
    air_velocity();
    ground_velocity();
    jobs();
    std::printf("resolver admission %u checks passed\n", checks);
}
