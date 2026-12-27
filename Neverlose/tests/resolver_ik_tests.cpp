#include "fc/resolver_ik.hpp"
#include "resolver_studio_fixture.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
int checks{};

void test(bool condition) {
    ++checks;
    if (!condition)
        throw std::runtime_error("resolver IK check " + std::to_string(checks));
}

using Vec = std::array<float, 3>;
using Quat = std::array<float, 4>;
using U = std::uint32_t;

struct Arm : TrialStudio {
    std::array<U, 4> flags{1, 1, 1, 1};
    std::array<int, 4> parents{-1, 0, 1, 2};
    std::array<Vec, 4> p{{{}, {}, {1, 1, 0}, {1, -1, 0}}};
    std::array<Quat, 4> q{};
    std::array<float, 24> params{};
    std::array<std::byte, 0xFC> job{};
    fc::ResolverIKContext ctx{1};

    fc::ResolverMatrixModel model() { return {{bytes}, flags, parents}; }

    fc::ResolverBonePose pose() { return {p, q}; }

    void rules(float w) { fc::add_resolver_ik_rules(ctx, model(), params, 0, 0, w, 0); }

    void solve() { fc::solve_resolver_ik_ordinary(ctx, model(), pose(), job); }

    void tip(float x, float y) {
        std::array<float, 48> bank{};
        fc::build_resolver_matrices_ordinary(job, model(), pose(),
                                             std::as_writable_bytes(std::span(bank)));
        test(std::abs(bank[39] - x) < 0.0001f);
        test(std::abs(bank[43] - y) < 0.0001f);
        test(std::abs(bank[47]) < 0.0001f);
    }

    Arm() {
        bytes.resize(0x1200);
        q.fill({0, 0, 0, 1});
        job[0x2C] = std::byte{1};
        put(0x9C, 4);
        put(0x11C, 1);
        put(0x120, 0xA00);
        put(0xA08, 3);
        put(0xA0C, 16);
        for (U i = 0; i < 3; ++i)
            put(0xA10 + 28 * i, i + 1);
        put(seq + 0xA4, 1);
        put(seq + 0xA8, 0xB00 - seq);
        f(0xB04, 1);
        put(seq + 0x90, 1);
        for (U i = 0; i < 4; ++i) {
            const U clip = anim + 100 * i, rule = 0xC00 + 256 * i;
            put(clip + 0x10, 1);
            put(clip + 0x3C, 1);
            put(clip + 0x40, rule - clip);
            put(rule + 4, 1);
            put(rule + 0x3C, 152);
            f(rule + 0x54, 1);
            f(rule + 0x58, 1);
            const U err = rule + 152;
            f(err, 0.25f);
            f(err + 4, 0.5f);
            put(err + 24, (40 << 16) | 36);
            put(err + 36, ((i + 1) << 16) | 0x101);
            put(err + 40, (2 << 16) | 0x101);
        }
    }
};

void run() {
    Arm a;
    a.tip(2, 0);
    a.params[0] = a.params[1] = 0.5f;
    a.rules(1);
    test(a.ctx.rules.size() == 1 && a.ctx.rules[0].offset[0] == 0.625f);
    a.solve();
    a.tip(0.625f, 1);
    Arm b;
    b.rules(0.5f);
    b.put(0xC04, 4);
    b.rules(0.5f);
    test(b.ctx.rules.size() == 2 && b.ctx.rules.back().release);
    b.solve();
    b.tip(1.5625f, 0.25f);
    b.rules(1);
    test(b.ctx.rules.empty());
    b.flags[3] = 0;
    b.put(0xC04, 1);
    b.rules(1);
    test(b.ctx.rules.empty());
    b.flags[3] = 1;
    b.flags[0] = 0;
    b.rules(1);
    test(b.ctx.rules.empty());
    Arm c;
    const auto seq = fc::resolver_sequence_ordinary(c.model().model, 0);
    const auto locked = fc::capture_resolver_locks(c.model(), c.pose(), seq, 1);
    test(locked.size() == 1 && locked.front().position[0] == 2);
    c.q[1] = {0, 0, 0.38268343f, 0.92387953f};
    c.tip(1.414214f, 1.414214f);
    fc::restore_resolver_locks(c.model(), c.pose(), locked);
    c.tip(2, 0);
    test(fc::capture_resolver_locks(c.model(), c.pose(), seq, 2).empty());
    // 107DA110 builds the parent first. (0.1 + 0.2) + 1 and
    // 0.1 + (0.2 + 1) differ by one float ulp here.
    Arm ordered;
    ordered.p[1][0] = 0.1f;
    ordered.p[2][0] = 0.2f;
    ordered.q[3][3] = -1;
    ordered.f(0xA14, 1);
    const auto captured = fc::capture_resolver_locks(ordered.model(), ordered.pose(), seq, 1);
    test(captured.front().position[0] == 1.3f);
    test(captured.front().rotation == Quat{0, 0, 0, 1});
    test(captured.front().middle == Vec{} && captured.front().bend == Vec{1, 0, 0});
    // At 107E7AC7 a too-close target uses the old tip direction.
    std::array<float, 36> bank{};
    for (U i : {0, 12, 24})
        bank[i] = bank[i + 5] = bank[i + 10] = 1;
    bank[15] = bank[19] = 1;
    bank[27] = 2;
    fc::adjust_resolver_chain_ordinary(std::as_writable_bytes(std::span(bank)), {0, 1, 2}, {});
    test(bank[27] > 0.21f && bank[27] < 0.22f && bank[31] == 0);
    // At a half turn the two squared distances at 107E8B21 tie in
    // binary32 even though the direct dot product is slightly negative.
    Arm turn;
    turn.params[0] = 0.5f;
    constexpr U error = 0xD00 + 152;
    turn.f(error + 20, 3.14159265359f);
    turn.put(error + 32, 44 << 16);
    turn.put(error + 44, 0x10101);
    turn.rules(1);
    test(turn.ctx.rules.size() == 1 && turn.ctx.rules[0].rotation[2] > 0.7f);
    Arm diagonal;
    diagonal.q[3] = {0.08032193f, 0.9638632f, 0.2409658f, 0.08032193f};
    const auto held = fc::capture_resolver_locks(diagonal.model(), diagonal.pose(), seq, 1);
    // 10869BB3 subtracts xx before zz, then 10869C75 normalizes.
    test(std::bit_cast<U>(held.front().rotation[1]) == 0x3F76BFBDu);
    Arm d;
    d.p[2] = d.p[3] = {1, 0, 0};
    d.rules(1);
    d.solve();
    d.tip(2, 0);
    d.put(0xA10 + 56, 22);
    bool caught = false;
    try {
        d.rules(1);
    } catch (const std::out_of_range&) {
        caught = true;
    }
    test(caught);
}
} // namespace

int main() {
    run();
    std::cout << checks << " resolver IK checks passed\n";
}
