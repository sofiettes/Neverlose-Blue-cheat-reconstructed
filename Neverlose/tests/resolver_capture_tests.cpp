#include "fc/resolver_capture.hpp"
#include "fc/resolver_record.hpp"
#include "fc/resolver_timing.hpp"
#include "fc/resolver_trace.hpp"
#include "resolver_studio_fixture.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using U = std::uint32_t;
using Bytes = std::vector<std::byte>;
using View = std::span<const std::byte>;
int checks{};

void check(bool pass, int line) {
    ++checks;
    if (!pass)
        throw std::runtime_error("resolver capture line " + std::to_string(line));
}

#define CHECK(x) check((x), __LINE__)

void put(Bytes& v, U at, U n) {
    std::memcpy(&v.at(at), &n, 4);
}

void f(Bytes& v, U at, float n) {
    put(v, at, std::bit_cast<U>(n));
}

U get(const Bytes& v, U at) {
    U n;
    std::memcpy(&n, &v.at(at), 4);
    return n;
}

float number(const Bytes& v, U at) {
    return std::bit_cast<float>(get(v, at));
}

constexpr float dt = 1.f / 64;

struct Fixture {
    Bytes actor = Bytes(0x11A00), owner = Bytes(0x8D70), state = Bytes(0x348), layers = Bytes(0x2D8),
          current = Bytes(0x388), prior = Bytes(0x388), globals = Bytes(0x40), table = Bytes(64),
          queue = Bytes(320), pairs = Bytes(512), weapon = Bytes(0x4000), data = Bytes(0x200);
    std::array<fc::ResolverAnimationEntity, 3> entities{{{}, {0x50000, 9}, {0x81000, 1}}};
    fc::ResolverAnimationScene scene{};
    fc::ResolverAnimationImages images{};
    fc::ResolverAnimationPolicy policy{};
    fc::ResolverCaptureStorage buffers{};
    fc::ResolverPendingInput input{};

    Fixture() {
        put(actor, 0, 0x10BFCBCC);
        put(actor, 0x64, 1);
        put(actor, 0xF4, 2);
        put(actor, 0x258, 3);
        put(actor, 0x104, 1);
        put(actor, 0x25C, 2);
        put(actor, 0x9960, 0x62000);
        put(actor, 0x2990, 0x63000);
        put(actor, 0x299C, 13);
        put(actor, 0x2950, 42);
        actor[0x9B14] = std::byte{1};
        f(actor, 0x103C0, 0.25f);
        f(actor, 0x268, 1);
        f(actor, 0x103EC, 1);
        f(actor, 0x3258, 64);
        f(actor, 0x33C, 72);
        put(state, 0x60, 0x50000);
        f(state, 0x334, -58);
        f(state, 0x338, 58);
        f(state, 0x33C, -90);
        f(state, 0x340, 90);
        f(state, 0x124, 1);
        put(owner, 0xA0, 0x10004);
        put(owner, 0x1070, 0x70000);
        put(owner, 0x1078, 0x70140);
        put(globals, 0x18, 2);
        f(globals, 0x20, dt);
        scene.entities = entities;
        scene.active_weapon = weapon;
        scene.weapon_data = data;
        scene.direct_velocity = true;
        images.owner = owner;
        images.current = current;
        images.actor = actor;
        images.state = state;
        images.layers = layers;
        images.globals = globals;
        images.stamp = 64;
        input = {owner, actor, layers, {}, 0x50000, 64, 64, dt};
        buffers = {table, 0x64000, {}, pairs, queue, 64, 16, 3500, {}, nullptr, 0x66000};
        buffers.physics.gravity = 800;
    }

    fc::ResolverCaptureResult capture() {
        const auto pending = fc::prepare_resolver_pending_ordinary(input);
        CHECK(pending.fresh);
        return fc::capture_resolver_record_ordinary(images, scene, policy, pending, buffers);
    }
};

void fresh() {
    for (U kind : {0u, 1u, 6u, 7u, 9u}) {
        Fixture t;
        f(t.actor, 0x117D0, 178);
        f(t.actor, 0x119EC, kind == 0 ? 1.9f : 2);
        f(t.actor, 0x117D4, 30);
        f(t.actor, 0x2FBC, 0.5f);
        f(t.actor, 0x114, 90);
        f(t.actor, 0x103F0, 0.625f);
        put(t.actor, 0x2F08, 0x10002);
        f(t.weapon, 0x33B8, 1);
        put(t.weapon, 0x3328, 1);
        put(t.weapon, 0x2FBA, kind == 9 ? 31 : 42);
        put(t.data, 0xC8, kind);
        f(t.data, 0x138, 173);
        f(t.layers, 0x1E8 - 0xB0, 0.2f);
        f(t.layers, 0x1F0 - 0xB0, 1);
        f(t.layers, 0x1F4 - 0xB0, dt * 1.5f);
        const auto result = t.capture();
        CHECK(result.current == 0x64000 && !result.appended);
        CHECK(result.physics.eye_height == 55 && result.physics.weapon_speed == 173);
        CHECK(result.physics.maxs[2] == 72 && result.physics.max_speed == 64);
        CHECK(t.current[0] == std::byte{1});
        CHECK(t.current[4] == std::byte(kind == 1 || kind == 6 || kind == 9));
        CHECK(t.current[6] == std::byte(kind != 0));
        CHECK(t.current[10] == std::byte{1});
        CHECK(number(t.current, 0x28) == (kind == 0 ? 178.f : 89.f));
        CHECK(get(t.current, 0x48) == 2 && number(t.current, 0x6C) == .625f);
        CHECK(number(t.current, 0x1C) == 0 && number(t.actor, 0x110) == 55);
        CHECK(get(t.owner, 0xB0) == 1 && get(t.owner, 0xAC) == 7 && get(t.owner, 0xA8) == 8);
        CHECK(get(t.table, 28) == result.current);
        CHECK(number(t.state, 0x80) == 30 && number(t.state, 0xA4) == .5f);
        CHECK(number(t.state, 0x6C) == 1 - dt && number(t.owner, 0x9C) == 30);
        for (U j = 0; j < 4; ++j)
            CHECK(number(t.owner, 0x101C + 20 * j) == 30);
        CHECK(get(t.current, 0xE0) == 0x50000 && get(t.layers, 0x30) == 0);
    }
}

void resumed() {
    Fixture t;
    put(t.owner, 0, 0x50000);
    t.owner[0x3E] = std::byte{1};
    put(t.actor, 0x104, 0);
    put(t.actor, 0x3440, 49);
    f(t.actor, 0x114, 90);
    f(t.actor, 0x118, 120);
    f(t.layers, 0x1B8 - 0xB0, 2);
    f(t.layers, 0x1BC - 0xB0, dt * 7);
    put(t.state, 0x108, 0xFFFFFFFFu);
    t.capture();
    CHECK(number(t.actor, 0x268) == 0.75f && number(t.current, 0x4C) == .75f);
    CHECK(number(t.state, 0xC8) == 90 && number(t.state, 0xCC) == 120);
    CHECK(number(t.state, 0x110) == dt * 4 && get(t.state, 0x108) == 0xFFFF0000);
    CHECK(number(t.state, 0x11C) == 1 && t.state[0x134] == std::byte{});
    CHECK(std::fabs(number(t.owner, 0xC0) - .6f) < 1e-6f);
    CHECK(std::fabs(number(t.owner, 0xC4) - .8f) < 1e-6f);
    CHECK(get(t.owner, 0xDC) == 1);
}

void ring_growth() {
    Fixture t;
    put(t.owner, 0, 0x50000);
    put(t.owner, 0xA8, 8);
    put(t.owner, 0xAC, 3);
    put(t.owner, 0xB0, 7);
    put(t.owner, 0x44, 1);
    f(t.owner, 0x24, 1);
    f(t.owner, 0x1C, 1 - dt);
    f(t.prior, 0x4C, 1 - dt);
    put(t.prior, 0x38, 1);
    std::array<View, 2> records{t.prior, t.prior};
    t.buffers.retained = records;
    for (U j = 0; j < 8; ++j)
        put(t.table, j * 4, 100 + j);
    const auto fresh = fc::capture_resolver_record_ordinary(t.images, t.scene, t.policy,
                                                            {true, false, false}, t.buffers);
    CHECK(fresh.current == 0x64000 && !fresh.appended);
    CHECK(get(t.owner, 0xAC) == 2 && get(t.owner, 0xA8) == 16 && get(t.owner, 0xB0) == 8);
    for (U j = 0; j < 16; ++j) {
        const auto expected = j == 2 ? fresh.current : j >= 3 && j <= 10 ? 100 + (j & 7) : 0u;
        CHECK(get(t.table, 4 * j) == expected);
    }
}

void joined() {
    Fixture t;
    MovingTrialStudio h;
    fc::ResolverStudioStorage studio(h.bytes);
    t.scene.model = studio.view().model;
    Bytes settings(0x600), local(0x200), client(0x200), engine(0x400), core(0x300000), bank(48),
        proxy(12), feedback(0x100);
    put(local, 0xF4, 3);
    put(proxy, 0, 0x30000);
    fc::initialize_resolver_owner_ordinary(t.owner, 0x40000, 1, std::span(proxy).subspan(4), 0x10004);
    put(t.owner, 0, 0x50000);
    put(t.owner, 0x1070, 0x70000);
    put(t.owner, 0x1074, 0x70000);
    put(t.owner, 0x1078, 0x70140);
    put(t.actor, 0x3440, 65);
    f(t.actor, 0x114, 64);
    put(t.globals, 0x38, 100);
    put(t.globals, 0x3C, 32);
    put(t.globals, 0x1C, 64);
    CHECK(fc::receive_resolver_clock_ordinary(t.images, 64) == 1.f);
    put(core, 0x424AFD68 - 0x42230000, 0x10000);
    put(core, 0x4223CA04 - 0x42230000, 0x16000);
    put(core, 0x424F45B4 - 0x42230000, 0x40000);
    put(core, 0x4223F428 - 0x42230000, 0x17000);
    put(core, 0x424B1C98 - 0x42230000, 0x18000);
    put(core, 0x424F639C - 0x42230000, 0x19000);
    put(engine, 0x108, 6);
    put(client, 0x16C, 64);
    fc::ResolverReplayRegion memory[]{{0x42230000, core},   {0x10000, proxy},    {0x16000, t.globals},
                                      {0x17000, client},    {0x18000, feedback}, {0x19000, settings},
                                      {0x30000, local},     {0x40000, t.owner},  {0x50000, t.actor},
                                      {0x62000, t.state},   {0x63000, t.layers}, {0x64000, t.prior},
                                      {0x65000, t.current}, {0x66000, t.table},  {0x70000, t.queue}};
    const fc::ResolverAdmissionWorld world{memory, t.entities, engine, 0, 0, 0};
    t.images.current = t.prior;
    f(t.layers, 0x258 - 0xB0, .92f);
    f(t.layers, 0x228 - 0xB0, .4f);
    t.capture();
    auto one = fc::admit_resolver_target(1, world);
    CHECK(one && one->tokens.current == 0x64000 && !one->previous);
    CHECK(!fc::admit_resolver_target(1, world));
    fc::ResolverRecordStorage initial{one->tokens, studio};
    initial.new_ik = 0x79000;
    const auto first = fc::run_resolver_record_ordinary(one->images, t.scene, one->policy, initial);
    CHECK(first.completed_banks == 3 && !first.sample);
    std::array<View, 1> retained{t.prior};
    t.input.older = retained;
    t.buffers.retained = retained;
    t.buffers.allocation = 0x65000;
    t.images.current = t.current;
    t.input.tick = 100;
    t.images.stamp = 100;
    put(client, 0x16C, 100);
    f(t.actor, 0x138, 4);
    put(t.globals, 0x1C, 68);
    CHECK(fc::receive_resolver_clock_ordinary(t.images, 68) == 1 + dt * 4);
    f(t.actor, 0x103F0, 1 + dt * 4);
    f(t.actor, 0x33C, 70);
    f(t.layers, 0x22C - 0xB0, .3f);
    settings[0x5EC] = std::byte{1};
    put(t.owner, 0xD5C, 1);
    f(t.owner, 0xD1C, 357);
    const auto result = t.capture();
    CHECK(result.current == 0x65000 && result.appended == 4);
    CHECK(t.current[12] == std::byte{1} && number(t.current, 0x258) == 1 - 5 * dt);
    CHECK(t.queue[0x24] == std::byte{1} && t.queue[3 * 40 + 0x24] == std::byte{0});
    CHECK(number(t.actor, 0x9924) == 1 + dt && number(t.actor, 0x9920) == 72);
    CHECK(get(t.owner, 0x10) == 1 && get(t.owner, 0x14) == 1);
    CHECK(number(t.current, 0x1C) == 64 && number(t.queue, 12) == 1);
    CHECK(get(t.owner, 0x1074) == 0x700A0);
    CHECK(number(t.owner, 0xF48) == 4 && get(t.owner, 0xF54) == 0);
    auto two = fc::admit_resolver_target(1, world);
    CHECK(two && two->previous == 0x64000 && two->images.rows.size() == 160);
    CHECK(two->images.stamp == 100);
    fc::ResolverRecordStorage storage{two->tokens, studio};
    storage.actor_bank = bank;
    storage.new_ik = 0x79000;
    storage.query_13c = two->query_13c;
    const auto done = fc::run_resolver_record_ordinary(two->images, t.scene, two->policy, storage);
    CHECK(done.completed_banks >= 1 && get(t.owner, 0x1074) == 0x70000);
    CHECK(done.sample && get(t.owner, 0x100C) == 1);
    CHECK(std::isfinite(number(bank, 12)) && !std::memcmp(bank.data(), t.owner.data() + 0x1570, 48));
    Bytes entry(0xF0C0), header(20), table(32);
    put(t.actor, 0x2920, 1);
    const std::array<fc::ResolverReplayRegion, 1> slots{{{0x81000, entry}}};
    CHECK(fc::publish_resolver_record_ordinary(two->images, two->policy,
                                               {header, table, slots, 0x80000, 0x81000},
                                               {101, 64, 5, 4}, std::nullopt) == 0x81000u);
    CHECK(get(entry, 0x88) == 102 && get(entry, 0x9C) == get(t.actor, 0x27A4));
    CHECK(get(entry, 0xC) == get(t.state, 0xC8) && get(entry, 0x3C) == 1);
    CHECK((get(entry, 0xB0) & 4) && get(entry, 0x90) == *done.sample);
    fc::ResolverPreparationInputs prepare{};
    prepare.model = studio.view();
    prepare.actor.active = true;
    prepare.interval = dt;
    CHECK(fc::prepare_resolver_entry_ordinary(entry, prepare) == fc::ResolverPreparationResult::actor);
    fc::ShotPairTraceRequest ray;
    ray.expected_entity = 0x50000;
    ray.ray.delta = std::bit_cast<fc::ShotPairBits3>(std::array<float, 3>{16, 0, 0});
    ray.ray.swept = 1;
    const auto hit =
        fc::trace_resolver_player_ordinary(ray, {h.bytes, std::span(entry).subspan(0x78C0, 48)});
    CHECK(hit.entity == ray.expected_entity && hit.auxiliary_word == 5);
    t.actor[0x25F] = std::byte{1};
    CHECK(!fc::check_resolver_pending_ordinary(t.input, world).fresh);
    CHECK(!get(t.owner, 0) && !get(t.owner, 0xC));
}
} // namespace

int main() {
    try {
        fresh();
        resumed();
        ring_growth();
        joined();
    } catch (const std::exception& e) {
        std::cerr << checks << " checks before " << e.what() << '\n';
        return 1;
    }
    std::cout << checks << " resolver capture checks passed\n";
}
