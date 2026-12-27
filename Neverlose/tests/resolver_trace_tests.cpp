#include "fc/resolver_trace.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <xmmintrin.h>

namespace {

using Word = std::uint32_t;
using Vec = std::array<float, 3>;
using Matrix = std::array<float, 12>;
using Image = std::vector<std::byte>;
constexpr Word entity = 0x12345678;
constexpr Word bones = 0x200, sets = 0x1000, rows = 0x1040;
unsigned checks{};

void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
    ++checks;
}

template <class T> void write(Image& bytes, Word at, T value) {
    if (at + sizeof(value) > bytes.size())
        throw std::runtime_error("invalid test field");
    std::memcpy(bytes.data() + at, &value, sizeof(value));
}

fc::ShotPairBits3 bits(Vec v) {
    return std::bit_cast<fc::ShotPairBits3>(v);
}

Vec end(const fc::ShotPairTraceResult& result) {
    return std::bit_cast<Vec>(result.endpoint);
}

fc::ShotPairTraceRequest request(Vec start = {}, Vec delta = {16, 0, 0}) {
    fc::ShotPairTraceRequest r;
    r.expected_entity = entity;
    r.ray.start = bits(start);
    r.ray.delta = bits(delta);
    r.ray.swept = static_cast<std::uint8_t>(delta != Vec{});
    return r;
}

struct Fixture {
    Image studio = Image(0x1800);
    Image matrices = Image(0x180);
    fc::ResolverTraceModel model{studio, matrices};
    Word count{};

    Fixture() {
        write(studio, 0x9C, 8u);
        write(studio, 0xA0, bones);
        write(studio, 0xB0, sets);
        write(studio, sets + 8, rows - sets);
    }

    void matrix(Word bone, Vec origin, float scale = 1) {
        write(matrices, bone * 48,
              Matrix{scale, 0, 0, origin[0], 0, scale, 0, origin[1], 0, 0, scale, origin[2]});
    }

    void add(Word group, float x, float radius = 0, Vec lo = {-1, -1, -1}, Vec hi = {1, 1, 1}) {
        const auto row = rows + count * 68;
        write(studio, row, count);
        write(studio, row + 4, group);
        write(studio, row + 8, lo);
        write(studio, row + 0x14, hi);
        write(studio, row + 0x30, radius);
        write(studio, bones + count * 216 + 0xB4, 0x40000000u);
        matrix(count, {x, 0, 0});
        write(studio, sets + 4, ++count);
    }

    fc::ShotPairTraceResult trace(const fc::ShotPairTraceRequest& r = request()) const {
        return fc::trace_resolver_player_ordinary(r, model);
    }
};

void boxes() {
    Fixture f;
    f.add(5, 9);
    auto result = f.trace();
    check(result.entity == entity && result.auxiliary_word == 5 && result.endpoint == bits({8, 0, 0}),
          "forward box trace");
    check(f.trace(request({16, 0, 0}, {-16, 0, 0})).endpoint == bits({10, 0, 0}), "reverse box");
    check(f.trace(request({0, 1.1f, 0})).entity == 0, "parallel miss");
    check(f.trace(request({0, 1, 0})).entity == entity, "parallel tangent");
    check(f.trace(request({}, {8, 0, 0})).entity == 0, "contact only at end");
    result = f.trace(request({9, 0, 0}, {}));
    check(result.entity == entity && result.endpoint == bits({9, 0, 0}), "stationary inside");
    check(f.trace(request({0, 0, 0}, {})).entity == 0, "stationary outside");
    check(f.trace(request({9, 0, -8}, {0, 0, 16})).endpoint == bits({9, 0, -1}), "Z plane");
    check(f.trace(request({9, -8, 0}, {0, 16, 0})).endpoint == bits({9, -1, 0}), "Y plane");
    write(f.studio, rows + 8, Vec{-2, -1, -1});
    write(f.studio, rows + 0x14, Vec{2, 1, 1});
    check(f.trace().endpoint == bits({7, 0, 0}), "wide box");
    write(f.studio, rows + 0x24, Vec{0, 90, 0});
    check(std::abs(end(f.trace())[0] - 8) < 0.00001f, "rotated box");
    write(f.matrices, 0, Matrix{0, -1, 0, 9, 1, 0, 0, 0, 0, 0, 1, 0});
    check(std::abs(end(f.trace())[0] - 7) < 0.00001f, "bone concatenation");
    write(f.studio, bones + 0xB4, 0x100u);
    f.model.matrices = {};
    check(f.trace().entity == 0, "masked bone must not access matrix");
    write(f.studio, bones + 0xB4, 1u);
    bool missing = false;
    try {
        (void)f.trace();
    } catch (const std::out_of_range&) {
        missing = true;
    }
    check(missing, "accessed missing matrix became a miss");
}

void capsules() {
    Fixture f;
    f.add(3, 10, 2, {0, 0, -4}, {0, 0, 4});
    auto result = f.trace();
    check(result.entity == entity && result.auxiliary_word == 3 &&
              std::abs(end(result)[0] - 8) < 0.00001f,
          "capsule side");
    check(f.trace(request({0, 3, 0})).entity == 0, "capsule miss");
    result = f.trace(request({10, 0, 10}, {0, 0, -12}));
    check(result.entity == entity && std::abs(end(result)[2] - 6) < 0.00001f, "capsule cap");
    write(f.studio, rows + 8, Vec{});
    write(f.studio, rows + 0x14, Vec{});
    check(f.trace().endpoint == bits({8, 0, 0}), "degenerate sphere");
    check(f.trace(request({}, {8, 0, 0})).entity == 0, "sphere at fraction one");
    f.add(3, 5, 1, {}, {});
    check(f.trace().endpoint == bits({4, 0, 0}), "shortened sphere ray within one category");
    f.add(3, 3);
    check(f.trace().endpoint == bits({2, 0, 0}), "box after shortened sphere ray");
}

void categories() {
    // Independent ordering for the two-row cases, with group 1 discarded
    // only when it is behind group 2 or 3. Other rows share their fraction.
    constexpr std::array<int, 10> rank{5, 0, 2, 1, 4, 4, 6, 6, 3, 5};
    for (Word first = 0; first < 10; ++first) {
        for (Word second = 0; second < 10; ++second) {
            Fixture f;
            f.add(first, 9);
            f.add(second, 5);
            const bool replace =
                rank[second] <= rank[first] || (first == 1 && (second == 2 || second == 3));
            const auto result = f.trace();
            check(result.entity == entity && result.auxiliary_word == (replace ? second : first),
                  "seven-category precedence");
            check(result.endpoint == bits({replace ? 4.0f : 8.0f, 0, 0}), "category fraction");
        }
    }
    Fixture tied;
    tied.add(1, 9);
    tied.add(2, 9);
    tied.add(3, 9);
    check(tied.trace().auxiliary_word == 1, "equal fractions retain first category");
    Fixture shared;
    shared.add(5, 9);
    shared.add(4, 9);
    check(shared.trace().auxiliary_word == 5, "equal within shared category");
    Fixture multiple;
    multiple.add(1, 13);
    multiple.add(2, 5);
    multiple.add(3, 15);
    check(multiple.trace().auxiliary_word == 3, "discard first then select in table order");
}

void scale_and_bounds() {
    Fixture f;
    f.add(6, 8);
    f.matrix(0, {8, 0, 0}, 2);
    f.model.scale = 2;
    f.model.origin = {4, 0, 0};
    check(f.trace().endpoint == bits({6, 0, 0}), "model scale");
    f.model.scale_mode = 1;
    check(f.trace().endpoint == bits({7.5f, 0, 0}), "scale mode with multiple bones");
    write(f.studio, 0x9C, 1u);
    check(f.trace().endpoint == bits({6, 0, 0}), "one-bone scale mode");
    f.model.bounds = fc::ResolverTraceBounds{{5, 0, 0}, {-1, -1, -1}, {1, 1, 1}};
    f.matrix(0, {30, 0, 0});
    check(f.trace().entity == 0, "studio miss must not retry bounds");
    f.model.hitbox_set = 1;
    const auto hit = f.trace();
    check(hit.entity == entity && hit.auxiliary_word == 0 && hit.endpoint == bits({3.96875f, 0, 0}),
          "empty set uses padded bounds");
    f.model.studio = {};
    f.model.solid_flags = 1;
    check(f.trace().entity == 0, "custom point test consumes the fallback");
    f.model.solid_flags = 2;
    check(f.trace().entity == entity, "custom hull flag does not affect a point ray");
    f.model.solid_flags = 0;
    f.model.solid_type = 0;
    check(f.trace().entity == 0, "non-solid misses without an active model");
    f.model.solid_type = 2;
    check(f.trace(request({}, {3.99f, 0, 0})).entity == 0, "padding never admits an initial miss");
    check(f.trace(request({5, 0, 0})).endpoint == bits({5, 0, 0}), "start inside bounds");
    check(f.trace(request({16, 0, 0}, {-16, 0, 0})).endpoint == bits({6.03125f, 0, 0}),
          "negative bounds");
    check(f.trace(request({5, -0.0f, 0}, {16, -1, 0})).endpoint == bits({5, 0, 0}),
          "inside bounds copies start with zero offset");
    check(f.trace(request({10, -0.0f, 0}, {16, -0.0f, 0})).endpoint == bits({26, 0, 0}),
          "engine miss uses offset start");
    f.model.bounds.reset();
    bool missing = false;
    try {
        (void)f.trace();
    } catch (const std::invalid_argument&) {
        missing = true;
    }
    check(missing, "missing model and bounds became a miss");
    Fixture custom;
    custom.add(1, 5);
    custom.model.solid_type = 5;
    check(!custom.trace().entity, "custom solid without ray flag skips studio");
    custom.model.solid_flags = 1;
    check(custom.trace().entity == entity, "custom solid bit zero forwards to studio");
}

struct Selection final : fc::ShotPairSelectionEffects {
    Fixture f;
    unsigned traced{};

    Selection() { f.add(1, 0); }

    Word shot_flags180() override { return 0xE0; }

    Word impact_z_bits() override { return 0; }

    Word shot_origin_z_bits() override { return 0; }

    fc::ShotPairBits2 impact_xy_bits() override { return {impact_x_bits(), 0}; }

    fc::ShotPairBits2 shot_origin_xy_bits() override { return {}; }

    void apply_pair(const fc::ShotPairApplyInput& a) override {
        constexpr std::array<float, 5> centers{25, 13, 9, 10, 11};
        const auto slot = a.pair[1] == 1 ? 4 : a.pair[0];
        f.matrix(0, {centers.at(slot), 0, 0});
    }

    bool environment_matches() override { return true; }

    fc::ShotPairTraceResult trace(const fc::ShotPairTraceRequest& r) override {
        ++traced;
        return f.trace(r);
    }

    Word impact_x_bits() override { return std::bit_cast<Word>(10.0f); }

    fc::ShotPairBits2 impact_yz_bits() override { return {}; }

    Word shot_auxiliary_match_word() override { return 1; }
};

void joined_selection() {
    Selection e;
    fc::ShotPairSelectionOutputs out{};
    fc::select_shot_pair_ordinary(out, entity, e);
    check(e.traced == 5 && out.result == fc::ShotPairBits2{0, 4} && out.distance_bits == 0 &&
              out.auxiliary_word == 1,
          "extended selector real trace join");
    const auto at_end = e.f.trace(request({}, {10, 0, 0}));
    check(!at_end.entity && at_end.endpoint == bits({10, 0, 0}),
          "same bank direct ray ends at surface");
}

} // namespace

int main() {
    const auto saved = _mm_getcsr();
    _mm_setcsr((saved | 0x1F80u) & ~(0x6000u | 0x8000u | 0x40u | 0x3Fu));
    try {
        boxes();
        capsules();
        categories();
        scale_and_bounds();
        joined_selection();
        _mm_setcsr(saved);
        std::cout << checks << " resolver trace checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        _mm_setcsr(saved);
        std::cerr << "After " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
