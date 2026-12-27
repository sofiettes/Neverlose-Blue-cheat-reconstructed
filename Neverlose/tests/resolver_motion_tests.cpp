#include "fc/resolver_motion.hpp"
#include "resolver_studio_fixture.hpp"
#include "resolver_sample_fixture.hpp"
#include <limits>

namespace {
using namespace fc;
using Params = std::array<float, 24>;

void blend_tests() {
    TrialStudio t;
    Params p{0.25f, 0.5f};
    const ResolverStudioModel m{t.bytes};
    const auto clips = resolver_sequence_blend_ordinary(m, 0, p);
    for (U i = 0; i < clips.size(); ++i) {
        check(clips[i].index == static_cast<int>(i) && clips[i].offset == t.anim + 100 * i,
              "clip address");
        check(clips[i].weight == (i % 2 ? 0.125f : 0.375f), "bilinear weights");
    }
    check(resolver_sequence_rate_ordinary(m, 0, p) == 2.25f, "weighted rate");
    check(resolver_sequence_motion_ordinary(m, 0, p) == Vec{2.25f}, "weighted vector");
    check(resolver_sequence_motion_ordinary(m, 1, p) == Vec{4}, "unused pose axes");
    check(resolver_sequence_motion_ordinary(m, 2, p) == Vec{} &&
              resolver_sequence_motion_ordinary(m, -1, p) == Vec{},
          "invalid sequence");
    t.put(t.anim + 16, 1);
    check(resolver_sequence_rate_ordinary(m, 0, p) == 1.875f, "one frame ignored");
    t.put(t.seq + 0x44, 3);
    p[0] = 1;
    auto x = resolver_blend_axis_ordinary(m, 0, p, 0);
    check(x.index == 1 && x.fraction == 1, "last uniform cell");
    t.put(t.seq + 0xA0, 0x1D0);
    t.f(t.seq + 0x1D4, 0.25f);
    t.f(t.seq + 0x1D8, 1);
    p[0] = 0.625f;
    x = resolver_blend_axis_ordinary(m, 0, p, 0);
    check(x.index == 1 && x.fraction == 0.5f, "uneven keys");
    p[0] = 0.25f;
    x = resolver_blend_axis_ordinary(m, 0, p, 0);
    check(!x.index && x.fraction == 1, "equality retains previous key");
    t.f(t.param + 16, 1);
    p[0] = -0.375f;
    x = resolver_blend_axis_ordinary(m, 0, p, 0);
    check(x.index == 1 && x.fraction == 0.5f, "looped axis");
}

void segments() {
    TrialStudio t;
    ResolverStudioModel m{t.bytes};
    t.put(t.anim + 20, 2);
    t.put(t.motion, 5);
    t.f(t.motion + 32, -3);
    t.f(t.motion + 36, 4);
    t.put(t.motion + 44, 15);
    t.f(t.motion + 44 + 8, 2);
    t.f(t.motion + 44 + 12, 6);
    t.f(t.motion + 44 + 28, -1);
    check(resolver_sequence_motion_ordinary(m, 0, Params{}) == Vec{-3, 4, -1.5f}, "second segment");
    t.put(t.anim + 16, 17);
    t.f(t.motion + 44 + 36, 5);
    check(resolver_sequence_motion_ordinary(m, 0, Params{}) == Vec{0, 5, 0}, "past final segment");
    t.put(t.anim + 20, 0);
    check(resolver_sequence_motion_ordinary(m, 0, Params{}) == Vec{}, "no movement");
}

void layers_and_groups() {
    TrialStudio t;
    ResolverStudioModel m{t.bytes};
    t.put(t.seq + 0x94, 1);
    t.put(t.seq + 0x98, 0x1E0);
    t.put(t.seq + 0x1E0, 1);
    t.put(t.seq + 0x1E4, 0x4040);
    t.f(t.seq + 0x1F0, 1);
    Params p{0.25f};
    constexpr float expected = 1.25f + 2.75f * 0.15625f;
    check(resolver_sequence_rate_ordinary(m, 0, p) == expected, "pose layer rate");
    check(resolver_sequence_motion_ordinary(m, 0, p) == Vec{expected}, "pose layer motion");
    t.put(t.seq + 0x1E4, 0x5040);
    check(resolver_sequence_rate_ordinary(m, 0, p) == 1.25f, "local layer excluded");
    t.put(t.seq + 0x1E4, 0x4000);
    t.put(t.anim + 300 + 20, 0);
    check(resolver_sequence_motion_ordinary(m, 0, p) == Vec{1.25f}, "motionless layer ignored");
    t.put(t.anim + 300 + 20, 1);
    const int seq[]{1, 0}, anim[]{1, 2, 3, 0}, pose[]{1, 0};
    const ResolverStudioGroup groups[]{{}, {t.bytes, seq, anim, pose}};
    const ResolverStudioIndex seqs[]{{1, 1}, {1, 0}}, clips[]{{1, 3}, {1, 0}, {1, 1}, {1, 2}};
    const ResolverStudioModel vm{t.bytes, groups, seqs, clips, seqs};
    p = {0, 0.25f};
    check(resolver_sequence_motion_ordinary(vm, 1, p) == Vec{1.9375f}, "included movement and layer");
    check(resolver_sequence_rate_ordinary(vm, 1, p) == 1.9375f, "included rate");
    bool threw = false;
    try {
        (void)resolver_sequence_rate_ordinary({std::span(t.bytes).first(0x350)}, 0, p);
    } catch (const std::out_of_range&) {
        threw = true;
    }
    check(threw, "invalid clip treated as missing");
}

struct StudioCase : ResolverStudioSamples {
    Case storage;

    explicit StudioCase(const ResolverStudioModel& studio) : ResolverStudioSamples(model, studio) {
        storage.put(object + 0x9960, state);
        for (U i = 0; i < 24; ++i)
            storage.put(object + 0x2778 + 4 * i, 0);
        storage.put(object + 0x2778, bits(1));
        storage.put(state + 0x1E4, 0);
        storage.put(state + 0xEC, bits(80));
        storage.put(current + 0x218, 0);
        storage.put(previous + 0x218, 0);
    }

    U read_word(U a) override { return storage.read_word(a); }

    std::uint8_t read_byte(U a) override { return storage.read_byte(a); }

    void write_word(U a, U v) override { storage.write_word(a, v); }

    void write_byte(U a, std::uint8_t v) override { storage.write_byte(a, v); }
};

void score() {
    TrialStudio t;
    StudioCase c({t.bytes});
    check(c.fmod_return_bits(-720., 360.) == 0x80000000u,
          "negative whole turns retain the sign of zero");
    check(c.fmod_return_bits(0x1p65, 360.) == bits(32.f) &&
              c.fmod_return_bits(-0x1p65, 360.) == bits(-32.f),
          "large whole angle remainder");
    check(c.fmod_return_bits(-std::numeric_limits<float>::max(), 360.) == 0x80000000u,
          "partial remainders preserve negative zero");
    check(c.atan2_return_bits(-0., -1.) == 0xC0490FDBu, "heading on the lower side of the branch cut");
    check(c.power_return_bits(1., 0.4306747615337371826171875) == bits(1), "unit power");
    check(c.power_return_bits(std::numeric_limits<double>::infinity(), 0.4306747615337371826171875) ==
              0x7F800000u,
          "positive weight with a zero speed blend");
    check(c.acos_return(1.) == 0. && bits(static_cast<float>(c.acos_return(-1.))) == 0x40490FDBu,
          "angle endpoints");
#if defined(_MSC_VER) && defined(_M_IX86)
    check(std::bit_cast<std::uint64_t>(c.acos_return(.5)) == 0x3FF0C152382D7365ull,
          "original x87 rounding before narrowing the turn");
#endif
    check(c.sequence_41b65a10(object, model, 0) == 2, "actor pose drives sequence rate");
    check(select_resolver_sample_ordinary(c.storage.input, c) == 1u,
          "computed movement selects first side");
    check(c.read_word(current + 0xA0) == 1 && c.read_word(ring + 8) == 1, "published winner");
    c.storage.input.poses[1].parameters[1] = 1;
    check(select_resolver_sample_ordinary(c.storage.input, c) == 2u, "different pose changes side");
    c.storage.put(state + 0xEC, bits(96));
    check(select_resolver_sample_ordinary(c.storage.input, c) == 0u,
          "baseline matches predicted length");
    check(c.storage.trials.empty(), "no fixture vectors");
}
} // namespace

int main() {
    try {
        blend_tests();
        segments();
        layers_and_groups();
        score();
        std::cout << checks << " resolver motion checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << "motion failed at " << checks << " " << e.what() << '\n';
        return 1;
    }
}
