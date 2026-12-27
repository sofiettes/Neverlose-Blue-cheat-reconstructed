#include "fc/resolver_record.hpp"
#include "fc/resolver_interpolation.hpp"
#include "fc/resolver_preparation.hpp"
#include "fc/resolver_trace.hpp"
#include "fc/resolver_world.hpp"
#include "resolver_studio_fixture.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
int checks{};

void check(bool ok, const char* message) {
    ++checks;
    if (!ok)
        throw std::runtime_error(message);
}

using U = std::uint32_t;
using Bytes = std::vector<std::byte>;
using Vec = std::array<float, 3>;

U get(const Bytes& b, U pos) {
    U n;
    std::memcpy(&n, &b.at(pos), 4);
    return n;
}

void put(Bytes& b, U pos, U n) {
    std::memcpy(&b.at(pos), &n, 4);
}

void f(Bytes& b, U pos, float v) {
    put(b, pos, std::bit_cast<U>(v));
}

float number(const Bytes& b, U pos) {
    return std::bit_cast<float>(get(b, pos));
}

void publication() {
    Bytes actor(0x9B00), owner(0x8D70), current(0x388), globals(0x28), settings(0x600);
    Bytes header(0x14), table(64), entry(0xF0C0, std::byte{0xA5});
    Bytes newest(0xBC), middle(0xBC), oldest(0xBC);
    const std::array<fc::ResolverReplayRegion, 4> slots{
        {{0x10000, newest}, {0x20000, middle}, {0x30000, oldest}, {0x40000, entry}}};
    fc::ResolverEntryRing ring{header, table, slots, 0x50000, 0x40000};
    fc::ResolverAnimationImages images{};
    images.owner = owner;
    images.current = current;
    images.actor = actor;
    images.globals = globals;
    images.stamp = 640;
    fc::ResolverAnimationPolicy policy{};
    policy.settings = settings;
    const auto publish = [&](std::optional<float> window) {
        return fc::publish_resolver_record_ordinary(images, policy, ring, {}, window);
    };
    put(actor, 0x64, 65);
    put(owner, 0xB0, 1);
    check(!publish({}), "out-of-range target");
    put(actor, 0x64, 64);
    put(owner, 0xB0, 0);
    check(!publish({}), "no current record");
    put(owner, 0xB0, 1);
    put(owner, 0x4C, 640);
    put(owner, 0xF5C, 1);
    settings[0x5EE] = settings[0x5ED] = std::byte{1};
    f(globals, 0x20, 1.f / 64);
    f(owner, 0x24, 10);
    f(newest, 0x94, 10);
    f(middle, 0x94, 9);
    f(oldest, 0x94, 8.5f);
    put(header, 0, 0x1700);
    put(header, 4, 0x60000);
    put(header, 8, 8);
    put(header, 12, 7);
    put(header, 16, 3);
    put(table, 28, 0x10000);
    put(table, 0, 0x20000);
    put(table, 4, 0x30000);
    put(table, 24, 0x40000);
    ring.allocation = 0;
    check(!publish(.25f) && get(header, 16) == 2 && get(header, 12) == 7 && current[0xD] == std::byte{},
          "truncated cutoff, prune wrapped tail before duplicate check");
    f(owner, 0x24, 11);
    current[2] = std::byte{1};
    check(!publish(.25f) && get(header, 16) == 2, "history excludes marked record");
    images.stamp = 768;
    current[2] = std::byte{};
    f(current, 0x10, 65);
    check(publish(.25f) == 0x40000u && get(header, 16) == 3 && get(header, 12) == 6,
          "exhausted scan keeps all, reuses physical slot");
    check(get(entry, 0x58) == 0xA5A5A5A5 && (get(entry, 0xB0) & 0x28) == 0x28,
          "retained hole, previous displacement and alternate profile byte");
    current[0xD] = std::byte{};
    put(owner, 0x4C, 768);
    check(!publish({}) && current[0xD] == std::byte{} && get(header, 16) == 3,
          "same stamp, history off");
    put(owner, 0x4C, 769);
    current[2] = std::byte{1};
    ring.allocation = 0x40000;
    check(publish({}) == 0x40000u && get(header, 0) == 0x1700 && get(header, 4) == 0x50000 &&
              get(header, 12) == 7 && get(header, 16) == 1 && get(table, 24) == 0 &&
              !(get(entry, 0xB0) & 8),
          "history off releases map, accepts marked record, discards previous");
    current[2] = std::byte{};
    put(header, 12, 3);
    put(header, 16, 7);
    for (U j = 0; j < 8; ++j)
        put(table, j * 4, 0x20000);
    put(table, 12, 0x10000);
    put(table, 0, 0x30000);
    put(table, 8, 0);
    check(publish(8.f) == 0x40000u && get(header, 8) == 16 && get(header, 12) == 2 &&
              get(header, 16) == 8 && get(table, 0) == 0 && get(table, 32) == 0x30000 &&
              get(table, 8) == 0x40000,
          "wrapped map growth");
}

void record(bool bot, bool interpolate = false, bool teammate = false) {
    MovingTrialStudio h;
    fc::ResolverStudioStorage studio(h.bytes);
    Bytes owner(0x8D70), actor(0x11A00), current(0x388), previous(0x388), bank(48), state(0x348),
        layers(0x2D8), globals(0x28), settings(0x600), entry(0xF0C0);
    fc::ResolverAnimationImages images{};
    images.owner = owner;
    images.current = current;
    images.actor = actor;
    images.state = state;
    images.layers = layers;
    images.globals = globals;
    images.previous = previous;
    images.stamp = 48;
    put(owner, 0, 0x1234);
    put(actor, 0x258, 3);
    put(actor, 0x2950, 42);
    put(actor, 0x9960, 0x38000);
    put(actor, 0x299C, 13);
    put(actor, 0x104, 1);
    put(actor, 0x28C0, 123);
    actor[0x9B14] = std::byte{1};
    put(state, 0x60, 0x1234);
    f(state, 0x334, -58);
    f(state, 0x338, 58);
    f(state, 0x33C, -90);
    f(state, 0x340, 90);
    f(state, 0x124, 1);
    f(owner, 0x1014, 60);
    f(owner, 0x1010, -60);
    f(globals, 0x20, 1.0f / 64);
    f(current, 0x1C, 64);
    f(current, 0x4C, 0.0625f);
    f(current, 0x228, .4f);
    put(current, 0x40, 1);
    put(current, 0x38, 1);
    put(previous, 0x38, 1);
    settings[0x5EC] = std::byte{1};
    fc::ResolverAnimationPolicy policy{};
    policy.settings = settings;
    Bytes local(0x100);
    if (teammate) {
        policy.local_token = 0x4567;
        policy.local = local;
        put(local, 0xF4, 2);
        put(actor, 0xF4, 2);
        put(owner, 0xD5C, 0x1234);
        put(owner, 0xF40, 0x4567);
    }
    fc::ResolverAnimationScene scene{};
    scene.direct_velocity = true;
    fc::ResolverRecordStorage storage{{0x10000, 0x20000}, studio};
    storage.actor_bank = bank;
    storage.bone_counter = 73;
    storage.new_ik = 0x30000;
    storage.query_13c = bot;
    Bytes rows(160), history(512);
    fc::ResolverHistoryPhysics physics{};
    const std::array<float, 1> friction{1};
    const std::array<fc::ResolverWorldBrush, 1> brushes{
        {{1, fc::ResolverWorldBox{{-100, -100, -10}, {100, 100, 0}}}}};
    fc::ResolverBrushWorld world(brushes, friction);
    fc::ResolverRowEnvironment env{1.f / 64, 64, 16, &physics, &world};
    const std::array<std::span<const std::byte>, 1> older{previous};
    if (teammate)
        storage.history = &env;
    if (interpolate) {
        physics.mins = {-16, -16, 0};
        physics.maxs = {16, 16, 72};
        physics.max_speed = 250;
        physics.gravity = 800;
        physics.step_height = 18;
        physics.modifier = 1;
        physics.eye_height = 64;
        physics.ground_accel = 6;
        physics.air_accel = 12;
        physics.air_cap = 30;
        put(owner, 0xB0, 2);
        put(owner, 0x1078, 160);
        put(current, 0x40, 4);
        put(previous, 0x40, 2);
        current[5] = std::byte{1};
        check(fc::append_resolver_interpolation_ordinary(images, studio.view().model, policy, {},
                                                         rows) == 4,
              "interpolation before admission");
        storage.history = &env;
        storage.older = older;
    }
    const auto result = fc::run_resolver_record_ordinary(images, scene, policy, storage);
    check(get(state, 0x344) == 2, "model metadata");
    check(get(actor, 0x2670) == 0x30000 && get(actor, 0x2690) == 73, "worker cache");
    if (teammate) {
        check(result.completed_banks == 1 && !result.sample, "related actor gets baseline only");
        check(get(owner, 0xD5C) == 0x1234 && get(owner, 0xF40) == 0x4567,
              "relation stops history before clearing either buffer");
        return;
    }
    check(get(actor, 0x28C0) == 0 && number(actor, 0xA6C) == 6, "animated actor locals");
    check(result.poses.available.sides && result.completed_banks == 3, "side jobs");
    check(result.sample.has_value() != bot, "scorer gate");
    check(get(owner, 0x100C) == (bot ? 0u : 1u), "history count");
    if (result.sample) {
        check(get(owner, 0xF6C) == 48 && get(owner, 0xF70) == *result.sample, "sample stamp");
        check(current[0x9D] == std::byte{1} && get(current, 0xA0) == *result.sample, "winner");
    }
    check(!std::memcmp(bank.data(), owner.data() + 0x1570, 48), "baseline cache");
    fc::initialize_resolver_entry_ordinary(entry);
    fc::publish_resolver_entry_ordinary({1, 1, true, 0, 48, 1.f / 64}, owner, current, {}, entry);
    fc::ResolverPreparationInputs prepare{};
    prepare.model = studio.view();
    prepare.actor.active = true;
    prepare.interval = 1.f / 64;
    check(fc::prepare_resolver_entry_ordinary(entry, prepare) == fc::ResolverPreparationResult::actor,
          "secondary bank preparation");
    fc::ShotPairTraceRequest ray;
    ray.expected_entity = 0x1234;
    ray.ray.delta = std::bit_cast<fc::ShotPairBits3>(Vec{12, 0, 0});
    ray.ray.swept = 1;
    const auto hit = [&](U offset) {
        return fc::trace_resolver_player_ordinary(
            ray, {h.bytes, std::span(entry).subspan(offset + 0x7800, 48)});
    };
    check(hit(0xC0).auxiliary_word == 5, "baseline contact");
    check(!hit(0x18C0).entity && !hit(0x30C0).entity, "lateral banks");
    if (interpolate) {
        check(get(owner, 0x1074) == get(owner, 0x1070), "queue consumed");
        fc::ResolverHistoryRows cache{owner, history};
        fc::expand_resolver_history_ordinary(cache, 3, env);
        check(cache.populated().size() == 3 * 0x38 && std::isfinite(number(history, 4)),
              "world sweeps");
    }
}
} // namespace

int main() {
    try {
        publication();
        record(false);
        record(true);
        record(false, true);
        record(false, false, true);
    } catch (const std::exception& e) {
        std::cerr << checks << " passed before " << e.what() << '\n';
        return 1;
    }
    std::cout << checks << " resolver record checks passed\n";
}
