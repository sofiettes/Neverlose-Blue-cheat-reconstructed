// Authored inputs and expected observations for replay_antiaim_gates.py.
#include "fc/antiaim_owner.hpp"

#include <bit>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <stdexcept>

namespace {
using namespace fc;
using U = std::uint32_t;
using I = std::int32_t;

U bits(float x) {
    return std::bit_cast<U>(x);
}

void modes() {
    // Third value of each list differs from the comparison constant above bit 7.
    for (I a : {1, 0, 257})
        for (I b : {2, 0, 258})
            for (I c : {0, 1, -256})
                for (I d : {0, -1, 256})
                    for (I e : {6, 0, 262})
                        for (bool rules : {false, true}) {
                            const bool result = anti_aim_angle_mode({a, b, c, d, e, rules});
                            std::printf("mode %d %d %d %d %d %d | %d\n", a, b, c, d, e, rules, result);
                        }
}

void radius(float x, float y, std::initializer_list<AntiAimUseTarget> targets, I empty_count = 0) {
    const auto count = targets.size() == 0 ? empty_count : static_cast<I>(targets.size());
    const bool result = anti_aim_use_near(x, y, {targets.begin(), targets.size()});
    std::printf("radius %u %u %d", bits(x), bits(y), count);
    for (const auto& t : targets)
        std::printf(" %d %d %u %u", t.present, t.active, bits(t.x), bits(t.y));
    std::printf(" | %d\n", result);
}

void distances() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    radius(3, 5, {});
    radius(3, 5, {}, -1);
    radius(3, 5, {}, std::numeric_limits<I>::min());
    constexpr AntiAimUseTarget missing{}, inactive{true, false, 3, 5};
    constexpr AntiAimUseTarget far{true, true, 66, 5}, hit{true, true, 65, 5};
    radius(3, 5, {missing, inactive, far});
    radius(3, 5, {inactive, missing, far, hit, far});
    radius(3, 5, {hit, missing, hit});
    radius(3, 5, {{true, true, -59, 5}});
    radius(3, 5, {{true, true, 3, -57}});
    radius(3, 5, {{true, true, 47, 49}});
    radius(3, 5, {{true, true, 46, 49}});
    radius(3, 5, {{true, false, nan, 5}, {true, true, inf, 5}});
    radius(nan, 5, {hit});
    radius(inf, 5, {{true, true, inf, 5}});
    for (float value :
         {0.f, 61.f, std::nextafter(62.f, 0.f), 62.f, std::nextafter(62.f, 63.f), 63.f, inf, nan}) {
        radius(0, 0, {{true, true, value, 0}});
        radius(0, 0, {{true, true, 0, -value}});
    }
}

[[noreturn]] void unexpected() {
    throw std::logic_error("unexpected owner callback");
}

struct Effects final : AntiAimOwnerEffects, AntiAimSideEffects {
    std::uint8_t read_flag(AntiAimVetoFlag) override { return 0; }

    void write_published_byte(std::uint8_t) override {}

    bool environment_matches() override { unexpected(); }

    void command(std::string_view) override { unexpected(); }

    void seed(U) override { unexpected(); }

    I random_int(I, I) override { unexpected(); }

    float random_float(float, float) override { unexpected(); }

    AntiAimSideEffects& sides() override { return *this; }

    bool reuse_yaw() override { unexpected(); }

    void refresh_targets() override { unexpected(); }

    std::optional<AntiAimPosition> target() override { unexpected(); }

    AntiAimPosition local_origin() override { unexpected(); }

    bool nested_active() override { unexpected(); }

    float view_offset_z() override { unexpected(); }

    float hull_fraction(AntiAimPosition, AntiAimPosition, float) override { unexpected(); }

    bool prepare_probes() override { unexpected(); }

    U contents(AntiAimPosition) override { unexpected(); }

    AntiAimSideTrace trace(const AntiAimSideProbe&) override { unexpected(); }

    U calls{}, y_word{}, x_word{};

    float radians(double y, double x) override {
        ++calls;
        y_word = bits(static_cast<float>(y));
        x_word = bits(static_cast<float>(x));
        return static_cast<float>(std::atan2(y, x));
    }
};

// Failure stages supply the externally resolved target availability to the
// owner. The guest observes each individual actor and weapon check instead.
void backstab(int stage, AntiAimYaw yaw, float lx, float ly, float tx, float ty) {
    AntiAimCommand cmd{{15.f, -49.f, -4.f}, 0};
    AntiAimSettings settings{};
    settings.enabled = true;
    settings.yaw = yaw;
    settings.yaw_offset = 17;
    settings.avoid_backstab = stage != 1;
    AntiAimState state{};
    AntiAimFrame frame{};
    frame.stamp = 321;
    frame.sequence = 105;
    frame.count = 1;
    frame.maximum = 14;
    frame.interval = 1.f / 64;
    frame.original_yaw = cmd.angles.yaw;
    frame.target_valid = stage != 2;
    frame.target_index = 9;
    if (stage < 3)
        frame.backstab_delta = std::array{tx - lx, ty - ly};
    Effects effects;
    const auto result = anti_aim_owner(state, cmd, settings, frame, {}, effects);
    if (result.exit != AntiAimExit::Angles)
        throw std::logic_error("owner did not reach yaw");
    std::printf("backstab %d %d %u %u %u %u | %u %u %u %u\n", stage, static_cast<int>(yaw), bits(lx),
                bits(ly), bits(tx), bits(ty), effects.calls, effects.y_word, effects.x_word,
                bits(cmd.angles.yaw));
}

void directions() {
    for (auto yaw : {AntiAimYaw::Backward, AntiAimYaw::Static}) {
        for (int stage = 0; stage <= 8; ++stage)
            backstab(stage, yaw, 17, -8, 24, 90);
        for (float x : {-3.f, 0.f, 3.f})
            for (float y : {-4.f, 0.f, 4.f})
                backstab(0, yaw, 31, 27, 31 + x, 27 + y);
        backstab(0, yaw, -411.25f, 4.875f, 901.125f, -71.5f);
        backstab(0, yaw, -16777216.f, 16777216.f, 1.f, -3.f);
    }
}
} // namespace

int main() {
    modes();
    distances();
    directions();
}
