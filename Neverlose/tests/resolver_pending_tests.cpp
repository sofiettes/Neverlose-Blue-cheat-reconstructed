#include "fc/resolver_pending.hpp"
#include "fc/resolver_animation.hpp"
#include "../src/resolver_image.hpp"

#include <cstdio>
#include <limits>
#include <vector>

namespace {
using namespace fc;
using namespace fc::resolver_image;
using Bytes = std::vector<std::byte>;
int checks;

void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
    ++checks;
}

void write(Image dst, Word at, float value) {
    put(dst, at, std::bit_cast<Word>(value));
}

float read(View src, Word at) {
    return std::bit_cast<float>(get(src, at));
}

struct Fixture {
    Bytes owner = Bytes(0x1080), actor = Bytes(0x10400), layers = Bytes(13 * 0x38);
    Bytes weapon = Bytes(0x33BC), old = Bytes(0x388), prior = Bytes(0x388);
    std::array<View, 2> older{old, prior};
    ResolverPendingInput in{owner, actor, layers, older, 0x1044, 514, 64, 1.0f / 64};

    Fixture() {
        put(owner, 0, in.entity);
        put(owner, 0xC, 16);
        write(owner, 0x18, 7);
        write(owner, 0x24, 8);
        write(owner, 0x28, 8.5f);
        put(owner, 0xA0, 0xAABBCCDD);
        put(owner, 0xA4, 0x1000);
        put(owner, 0xA8, 8);
        put(owner, 0xAC, 3);
        put(owner, 0xB0, 2);
        mark(owner, 0x38, true);
        mark(owner, 0xF5F, true);
        write(actor, 0x268, 9);
        write(actor, 0x103C0, 7);
    }

    ResolverPendingResult run() {
        auto result = prepare_resolver_pending_ordinary(in);
        check((owner[0x3F] != std::byte{}) == result.fresh, "pending flag");
        check((get(owner, 0x38) & 1) == 0 || result.fresh, "movement requires a record");
        return result;
    }
};

void layer_and_time() {
    Fixture duplicate;
    put(duplicate.layers, 0x10, 123);
    put(duplicate.layers, 0x30, 456);
    write(duplicate.layers, 0x24, -0.0f);
    write(duplicate.layers, 0x2C, std::numeric_limits<float>::quiet_NaN());
    check(!duplicate.run().fresh, "unchanged layers");
    check(read(duplicate.owner, 0x24) == 8 && read(duplicate.owner, 0x1C) == 8, "duplicate owner time");
    check(read(duplicate.actor, 0x268) == 8 && read(duplicate.actor, 0x26C) == 8,
          "duplicate actor time");
    check(get(duplicate.owner, 0xC) == 16 && duplicate.owner[0xF5F] == std::byte{1},
          "duplicate retains counters");

    for (Word at = 0x14; at <= 0x2C; at += 4) {
        Fixture change;
        write(change.old, 0xB0 + 12 * 0x38 + at, 1.0f);
        auto result = change.run();
        check(result.fresh && !result.spawn_reset && !result.resumed, "last layer field");
        check(read(change.actor, 0x26C) == 8 && read(change.owner, 0x24) == 9,
              "advance simulation time");
        check(get(change.owner, 0xC) == 17 && change.owner[0xF5F] == std::byte{},
              "increment and clear flag");
    }

    Fixture backward;
    write(backward.actor, 0x268, 6);
    put(backward.owner, 0x44, 1);
    check(backward.run().fresh, "regressing simulation time precedes predicate");
}

void events() {
    Fixture ground;
    write(ground.actor, 0x103F0, 8.5f);
    check(!ground.run().fresh, "airborne gate");
    put(ground.actor, 0x104, 1);
    put(ground.owner, 0x44, 1);
    check(!ground.run().fresh, "owner event block");
    put(ground.owner, 0x44, 0);
    write(ground.actor, 0x103F0, 8.75f);
    check(!ground.run().fresh, "ground event after ceiling");
    write(ground.actor, 0x103F0, 8.5f);
    check(ground.run().fresh, "ground event at ceiling");

    Fixture shot;
    put(shot.actor, 0x2F08, 0x20101);
    put(shot.old, 0x3C, 0x20101);
    write(shot.weapon, 0x33B8, 9.0f);
    check(!shot.run().fresh, "unresolved current weapon");
    shot.in.weapon = shot.weapon;
    put(shot.old, 0x3C, 0x10101);
    check(!shot.run().fresh, "serial changed");
    put(shot.old, 0x3C, 0x20101);
    write(shot.old, 0x54, 9.0f);
    check(!shot.run().fresh, "repeat weapon event");
    write(shot.old, 0x54, 8.0f);
    check(shot.run().fresh, "changed shot time ignores ground ceiling");
}

void positions() {
    Fixture f;
    write(f.actor, 0x140, 50);
    check(!f.run().fresh, "previous two positions coincide");
    write(f.prior, 0x10, -5);
    mark(f.old, 0, true);
    check(!f.run().fresh, "first-record gate");
    mark(f.old, 0, false);
    check(f.run().fresh && f.owner[0x38] == std::byte{1}, "two distinct transitions");
    auto prior_time = read(f.owner, 0x1C);
    write(f.actor, 0x268, 12);
    check(!prepare_resolver_pending_ordinary(f.in).fresh && get(f.owner, 0xC) == 17 &&
              read(f.owner, 0x1C) == prior_time,
          "already pending stays untouched");
}

void reset() {
    Fixture f;
    put(f.owner, 0, 0x99);
    put(f.owner, 0x1070, 0x200);
    put(f.owner, 0x1074, 0x228);
    put(f.owner, 0x100C, 8);
    put(f.owner, 0xD8, 17);
    put(f.owner, 0x10, 31);
    put(f.owner, 0xAC, 4);
    put(f.layers, 0x14, 3);
    mark(f.owner, 0x3F, true);
    mark(f.owner, 0xD76, true);
    std::memset(f.owner.data() + 0xF68, 0xCD, 0xA0);
    auto result = f.run();
    check(result.fresh && result.spawn_reset && !result.resumed, "new actor");
    check(get(f.owner, 0) == f.in.entity && get(f.owner, 0xC) == 1, "new identity");
    check(get(f.owner, 0x1074) == 0x200 && !get(f.owner, 0xD8), "clear retained caches");
    check(!get(f.owner, 0x10) && get(f.owner, 8) == 0xFFFFFFFFu && get(f.owner, 0x60) == 0xFFFFFFFFu &&
              get(f.owner, 0x74) == 0xFFFFFFFFu,
          "replacement sentinels");
    check(f.owner[0xD76] == std::byte{} && !get(f.owner, 0xF68) && !get(f.owner, 0x1004) &&
              !get(f.owner, 0x100C),
          "sample clear");
    check(read(f.owner, 0x18) == 7 && !get(f.owner, 0xB0) && !get(f.owner, 0xAC) &&
              !get(f.owner, 0xA4) && !get(f.owner, 0xA8) && get(f.owner, 0xA0) == 0xAABBCCDD,
          "empty record deque preserves proxy");
}

void inactive() {
    Fixture same;
    put(same.owner, 0x10, 7);
    put(same.owner, 0x14, 8);
    mark(same.owner, 0x3F, true);
    same.in.dormant = true;
    clear_resolver_pending_actor(same.in);
    check(!get(same.owner, 0) && !get(same.owner, 0xC) && same.owner[0x3E] == std::byte{1} &&
              same.owner[0x3F] == std::byte{},
          "inactive clears target and pending state");
    check(get(same.owner, 0x10) == 7 && get(same.owner, 0x14) == 8,
          "same concrete actor retains counters");
    put(same.owner, 0xC, 41);
    clear_resolver_pending_actor(same.in);
    check(get(same.owner, 0xC) == 41 && !get(same.owner, 0x10) && !get(same.owner, 0x14),
          "already inactive clears only counters on mismatch");
    Fixture other;
    put(other.owner, 0x10, 3);
    ++other.in.entity;
    clear_resolver_pending_actor(other.in);
    check(!get(other.owner, 0x10) && !get(other.owner, 0), "different inactive actor");
}

void queued() {
    Fixture f;
    Bytes history(16 * 16);
    std::byte event{1};
    f.in.tick = 512;
    put(f.actor, 0x3E0, 0x102);
    put(f.actor, 0x3D0, 16);
    put(f.actor, 0x3D4, 16 << 16);
    check(!update_resolver_origin_history_ordinary(f.in, event, history, 8) && event == std::byte{1},
          "event awaits pending actor");
    mark(f.owner, 0x3F, true);
    put(f.actor, 0x3E0, 0x106);
    check(update_resolver_origin_history_ordinary(f.in, event, history, 8) && event == std::byte{} &&
              get(f.actor, 0x3D0) == 16,
          "excluded origin track still consumes event");
    put(f.actor, 0x3E0, 0x102);
    check(!update_resolver_origin_history_ordinary(f.in, event, history, 8), "no event");

    auto latch = [&](float sim, float now) {
        event = std::byte{1};
        write(f.actor, 0x268, sim);
        check(update_resolver_origin_history_ordinary(f.in, event, history, now) &&
                  event == std::byte{} && read(f.actor, 0x268) == sim,
              "consume and restore");
        return (get(f.actor, 0x3D0) >> 16) * 16;
    };
    write(f.actor, 0xAC, 17);
    write(f.actor, 0x138, 82);
    auto at = latch(8 - 4.0f / 64, 8);
    check(at == 15 * 16 && read(history, at) == 8 - 4.0f / 64 && read(history, at + 4) == 17,
          "four ticks and registered origin");
    write(f.actor, 0xAC, 19);
    at = latch(8 - 4.5f / 64, 8);
    check(at == 14 * 16 && read(history, at) == 8, "temporary rounded five-tick stamp");
    write(f.actor, 0x3E8, 0.03125f);
    Bytes globals(0x20);
    write(globals, 0x10, 8);
    ResolverAnimationImages images{};
    images.actor = f.actor;
    images.globals = globals;
    ResolverAnimationScene scene{};
    scene.history = history;
    check(resolver_estimated_velocity(images, scene)[0] == 32, "writer to velocity reader");
    write(f.actor, 0xAC, 21);
    at = latch(8.00001f, 8);
    check(at == 14 * 16 && read(history, at + 4) == 21, "near-equal stamp replaces front");
    at = latch(8 - 2.0f / 64, 8);
    check(at == 14 * 16 && read(history, at) == 8 - 2.0f / 64, "rewind discards future");
    mark(f.actor, 0x2EE, true);
    at = latch(8, 8.125f);
    check(read(history, at) == 8.125f, "actor current-time override");
    mark(f.actor, 0x2EE, false);
    f.in.tick = 0;
    at = latch(0, 8.25f);
    check(read(history, at) == 8.25f, "zero stamp fallback");
}

void ring_growth() {
    Fixture f;
    f.in.tick = 512;
    mark(f.owner, 0x3F, true);
    put(f.actor, 0x3E0, 0x102);
    put(f.actor, 0x3D0, 0x10002);
    put(f.actor, 0x3D4, 0x20002);
    write(f.actor, 0x268, 8);
    Bytes history(6 * 16);
    write(history, 0, 7.875f);
    write(history, 16, 7.9375f);
    std::byte event{1};
    bool caught = false;
    try {
        update_resolver_origin_history_ordinary(f.in, event, Image{history}.first(32), 8);
    } catch (const std::out_of_range&) {
        caught = true;
    }
    check(caught && event == std::byte{1} && get(f.actor, 0x3D0) == 0x10002,
          "full history needs spare room");
    check(update_resolver_origin_history_ordinary(f.in, event, history, 8, 0xFF00),
          "full history grows");
    check(get(f.actor, 0x3CC) == 0xFF00 && get(f.actor, 0x3D0) == 0x50006 &&
              get(f.actor, 0x3D4) == 0x20003,
          "rounded increment and wrapped head");
    check(read(history, 0) == 7.9375f && read(history, 16) == 7.875f && read(history, 80) == 8,
          "wrapped slots linearized");
    for (int i = 1; i <= 2; ++i) {
        event = std::byte{1};
        write(f.actor, 0x268, 8 + i / 16.0f);
        update_resolver_origin_history_ordinary(f.in, event, history, 8 + i / 16.0f);
    }
    check(get(f.actor, 0x3D4) == 0x20004, "three samples beyond 50ms");
    event = std::byte{1};
    write(f.actor, 0x268, 8.625f);
    update_resolver_origin_history_ordinary(f.in, event, history, 8.625f);
    check(get(f.actor, 0x3D4) == 0x20001, "exact half-second boundary expires");
}

void lifetime() {
    Fixture first;
    put(first.owner, 0xB0, 0);
    first.in.layers = {};
    first.in.older = {};
    check(first.run().fresh, "first record admits without layer reads");

    Fixture changed;
    write(changed.actor, 0x103C0, 8);
    check(!changed.run().fresh && read(changed.owner, 0x18) == 7, "deferred spawn check");
    put(changed.layers, 0x14, 3);
    check(changed.run().spawn_reset && !get(changed.owner, 0xB0), "spawn change releases old records");

    Fixture resume;
    resume.in.dormant = true;
    check(!resume.run().fresh && resume.owner[0x3E] == std::byte{1} && get(resume.owner, 0x4C) == 514,
          "dormant tick");
    put(resume.owner, 0xD8, 257);
    put(resume.owner, 0xDC, 256);
    resume.in.dormant = false;
    write(resume.actor, 0x268, 10);
    put(resume.layers, 0x18, 12);
    auto result = resume.run();
    check(result.fresh && result.resumed && !result.spawn_reset, "resume");
    check(read(resume.owner, 0x30) == 8 && !get(resume.owner, 0xB0) &&
              resume.owner[0x3E] == std::byte{},
          "resume anchor and clear");
    check(get(resume.owner, 0xD8) == 258 && get(resume.owner, 0xDC) == 256 &&
              get(resume.owner, 0xEC) == 0x7F7FFFFF && get(resume.owner, 0xF0) == 0x7F7FFFFF,
          "resume yaw boundary");

    Fixture zero;
    write(zero.actor, 0x268, 0);
    check(!zero.run().fresh && get(zero.owner, 0x4C) == 514, "zero simulation time");
    write(zero.actor, 0x268, 10);
    write(zero.actor, 0x103C0, 9);
    put(zero.layers, 0x18, 12);
    result = zero.run();
    check(result.fresh && result.spawn_reset && result.resumed && get(zero.owner, 0xD8) == 1,
          "spawn change and resume on one record");

    Fixture trim;
    put(trim.layers, 0x18, 12);
    trim.in.tick_rate = 1;
    check(trim.run().fresh && get(trim.owner, 0xB0) == 1 && get(trim.owner, 0xAC) == 3,
          "drop oldest and keep first index");

    Fixture batch;
    put(batch.layers, 0x18, 9);
    put(batch.owner, 0xB0, 80);
    put(batch.owner, 0xA8, 128);
    check(batch.run().fresh && get(batch.owner, 0xB0) == 64 && get(batch.owner, 0xAC) == 3,
          "batch trimming preserves the retained head");
}
} // namespace

int main() {
    try {
        layer_and_time();
        events();
        positions();
        reset();
        inactive();
        queued();
        ring_growth();
        lifetime();
        std::printf("resolver pending: %d checks passed\n", checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "resolver pending after %d checks: %s\n", checks, e.what());
        return 1;
    }
}
