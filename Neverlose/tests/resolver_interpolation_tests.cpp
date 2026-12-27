#include "fc/resolver_interpolation.hpp"
#include "resolver_studio_fixture.hpp"

#include <iostream>
#include <stdexcept>

namespace {
int checks{};
using U = std::uint32_t;

void check(bool pass) {
    ++checks;
    if (!pass)
        throw std::runtime_error("interpolation failure");
}

struct Queue {
    TrialStudio owner, c, p, tick, model, pairs;
    std::array<std::byte, 240> rows{};
    fc::ResolverAnimationImages images{};

    Queue() {
        owner.bytes.resize(0x1080);
        images.owner = owner.bytes;
        images.current = c.bytes;
        images.previous = p.bytes;
        images.globals = tick.bytes;
        owner.put(0x1070, 0x5000);
        owner.put(0x1074, 0x5000);
        owner.put(0x1078, 0x5000 + 240);
        owner.f(0x20, 1);
        tick.f(0x20, 1.0f / 64);
        c.put(0x40, 4);
        c.f(0x4C, 1 + 4.f / 64);
        c.f(0x10, 12);
        c.f(0x1C, 64);
        c.f(0x5C, 1);
        c.put(0xC, 1);
        model.put(model.seq + 12, 0x1000);
    }

    U run(U n = 0) {
        owner.put(0xD0, 24 * n);
        return fc::append_resolver_interpolation_ordinary(images, {model.bytes}, {},
                                                          std::span(pairs.bytes).first(n * 24), rows);
    }

    U word(U row, U offset) {
        U v;
        std::memcpy(&v, rows.data() + row * 40 + offset, 4);
        return v;
    }

    float number(U i, U off) { return std::bit_cast<float>(word(i, off)); }
};

void run() {
    Queue q;
    check(q.run() == 4 && q.images.rows.size() == 160);
    for (U i = 0; i < 4; ++i) {
        check(q.number(i, 12) == 3.f * (i + 1));
        check(q.number(i, 24) == 16.f * (i + 1));
        check(q.number(i, 8) == .25f * (i + 1));
        check(q.number(i, 4) == 1 + (i + 1) / 64.f);
        check(q.word(i, 0) == (i == 3 ? 0xFFFFFFFFu : 0));
        check(q.word(i, 36) == (i == 3 ? 0u : 1u));
    }
    bool failed = false;
    try {
        q.run();
    } catch (const std::out_of_range&) {
        failed = true;
    }
    check(failed);
    Queue h;
    h.pairs.f(0, 123);
    h.pairs.f(12, 45);
    h.run(3);
    check(h.number(0, 24) == 0 && h.number(1, 24) == 123 && h.number(1, 12) == 45);
    Queue still;
    still.c.f(0x10, 0);
    still.c.f(0x1C, 0);
    still.c.put(0x38, 1);
    still.c.f(0x6C, 1);
    still.run();
    for (U i = 0; i < 4; ++i)
        check(still.number(i, 24) == (i & 1 ? -1.1f : 1.1f));
    Queue jump;
    jump.model.put(jump.model.seq + 0x10, 985);
    jump.model.put(jump.model.seq + 4, 0xB00 - jump.model.seq);
    std::memcpy(jump.model.bytes.data() + 0xB00, "jump_crouch", 12);
    jump.c.f(0x1B8, 1);
    jump.c.f(0x1BC, 3.f / 64);
    jump.p.f(0x1BC, .8f);
    jump.run();
    check(jump.word(0, 0) == 2 && jump.word(1, 0) == 3);
    check(jump.number(0, 8) == .55f && jump.number(1, 8) == .5f);
    Queue snap;
    snap.model.put(snap.model.seq + 0x10, 985);
    snap.model.put(snap.model.seq + 4, 0xB00 - snap.model.seq);
    std::memcpy(snap.model.bytes.data() + 0xB00, "jump_crouch", 12);
    snap.c.f(0x1B8, 1);
    snap.c.f(0x1BC, 3.f / 64);
    snap.p.f(0x1BC, .8f);
    snap.c.f(0x5C, 0);
    snap.p.f(0x5C, 1);
    snap.run();
    check(snap.number(0, 8) == 1 && snap.number(1, 8) == 1 && snap.number(2, 8) == 0);
    // At time zero a jump three ticks in the past computes a snap
    // tick of -1. Increment enable is separate from the tick value.
    snap.owner.put(0x1074, 0x5000);
    snap.owner.f(0x20, -4.f / 64);
    snap.c.f(0x4C, 0);
    snap.run();
    check(snap.number(0, 8) == 1 && snap.number(1, 8) == 0 && snap.number(2, 8) == 0);
    Queue unordered;
    unordered.c.put(0x5C, 0x7FC00001);
    unordered.p.f(0x5C, .125f);
    unordered.run();
    check(unordered.number(0, 8) == .125f && unordered.word(3, 8) == 0x7FC00001);
    Queue weight;
    weight.c.put(0x38, 1);
    weight.c.f(0x10, 0);
    weight.c.f(0x1C, 0);
    weight.c.put(0x228, 0x7FC00001);
    weight.p.f(0x228, .5f);
    weight.run();
    check(weight.number(0, 24) == 0 && weight.number(3, 24) == 0);
    Queue origin;
    origin.c.put(0x38, 1);
    origin.c.f(0x10, 0);
    origin.pairs.f(0, 100);
    origin.p.put(0x14, 0x7FC00001);
    origin.c.f(0x1C, 0);
    origin.c.f(0x6C, 1);
    origin.run(4);
    check(origin.number(0, 24) == 1.1f && origin.number(1, 24) == -1.1f);
    Queue land;
    land.c.put(0x38, 1);
    land.c.f(0x1E8, .75f);
    land.c.f(0x1F0, 2);
    land.c.f(0x1F4, 4.f / 64);
    land.model.put(land.model.seq + 0x10, 989);
    land.run();
    check(land.word(2, 0) == 1);
    land.owner.put(0x1074, 0x5000);
    land.p.put(0x1E8, 0x7FC00001);
    land.run();
    check(land.word(2, 0) == 1);
    Queue skip;
    skip.c.put(0x40, 1);
    check(!skip.run() && skip.images.rows.empty());
}
}

int main() {
    try {
        run();
    } catch (const std::exception& e) {
        std::cerr << checks << " before " << e.what() << '\n';
        return 1;
    }
    std::cout << checks << " interpolation checks passed\n";
}
