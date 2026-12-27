// Authored event snapshots for replay_antiaim_feedback.py.
#include "fc/antiaim_feedback.hpp"
#include "inverter_decision.hpp"

#include <bit>
#include <cstdio>
#include <limits>
#include <map>
#include <optional>
#include <stdexcept>
#include <vector>

namespace {
using namespace fc;
namespace recovered = neverlose::recovered;
using U = std::uint32_t;
using I = std::int32_t;
using Words = std::vector<U>;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();

U bits(float x) {
    return std::bit_cast<U>(x);
}

// Integer keys for the existing recovered decision. No key is a host pointer.
struct Decision final : recovered::InverterDecisionData {
    std::map<U, U> values;

    U word(U key) override { return values.at(key); }

    std::uint8_t byte(U key) override { return static_cast<std::uint8_t>(word(key)); }

    void random_seed(U) override { throw std::logic_error("unexpected decision seed"); }

    I random_int(I, I) override { throw std::logic_error("unexpected decision draw"); }
};

struct Selection {
    U options{8}, primary{1}, side{}, mode{1}, freestanding{}, request{}, selector{};
    float cached{};
    std::optional<I> lookup{};
};

void emit(const char* tag, const Words& inputs, const AntiAimFeedback& feedback, I entity,
          AntiAimFeedbackResult result, Selection s) {
    constexpr U context = 0x1000, config = 0x2000;
    const auto selected = feedback.selected(entity);
    const I lookup = s.lookup.value_or(entity);
    Decision adapter;
    adapter.values = {
        {context, s.side},
        {context + 4, bits(s.cached)},
        {context + 0x40, s.request ? 17u : 16u},
        {context + 0x44, s.request == 2},
        {0x424F4B18, 17},
        {0x424F639C, config},
        {0x424B1C9D, s.primary},
        {0x4223BEF4, static_cast<U>(lookup)},
        {context + 0x1A4 + 4 * static_cast<U>(lookup), feedback.selected(lookup)},
        {config + 0x16E9C, s.selector},
        {config + 0x16E94, s.selector ? s.options ^ 8u : s.options},
        {config + 0x16E98, s.selector ? s.options : s.options ^ 8u},
        {config + 0x16FA4, 0},
        {config + 0x16F9C, s.mode},
        {config + 0x17286, 0},
        {config + 0x17284, s.freestanding},
        {config + 0x170A6, 0},
        {config + 0x170A4, s.freestanding},
    };
    const auto decision = recovered::inverter_decision(adapter, context, 0.f);
    std::printf("%s", tag);
    for (U word : inputs)
        std::printf(" %u", word);
    std::printf(" | %u %u %u %u %u %u %u %u %u | %u %u %u %u %u\n", s.options, s.primary, s.side,
                s.mode, s.freestanding, s.request, s.selector, bits(s.cached), static_cast<U>(lookup),
                static_cast<U>(result), feedback.reference(entity), selected,
                static_cast<U>(decision.route), bits(decision.value));
}

AntiAimBulletFire fire_event(U record) {
    AntiAimBulletFire event{};
    event.body_yaw = event.shooter_present = event.shooter_predicate = true;
    event.options = 8;
    event.record_index = record;
    event.shooter_index = record == 0 ? 64 : 1;
    event.maximum_index = 64;
    event.parameters_present = true;
    event.scalar = 1.f;
    return event;
}

AntiAimFeedback initial(U record, U reference, U selected) {
    AntiAimFeedback feedback;
    auto e = fire_event(record);
    for (U i = 0; i < selected; ++i)
        feedback.bullet_fire(e);
    e.timing = AntiAimShotTiming{1.f, 1.f / 64.f, 64};
    for (U i = 0; i < reference; ++i)
        feedback.bullet_fire(e);
    return feedback;
}

void fire(const AntiAimBulletFire& e, U reference = 0, U selected = 0, Selection s = {}) {
    const auto index = e.record_index < 64 ? e.record_index : 0u;
    auto feedback = initial(index, reference, selected);
    const auto result = feedback.bullet_fire(e);
    const auto t = e.timing.value_or(AntiAimShotTiming{});
    emit("fire",
         {reference, selected, e.body_yaw, e.options, e.record_index, bits(e.segment_distance),
          bits(e.local_pitch), bits(e.local_yaw), bits(e.shot_pitch), bits(e.shot_yaw),
          e.shooter_present, e.shooter_predicate, static_cast<U>(e.shooter_index), e.parameters_present,
          bits(e.scalar), e.timing.has_value(), bits(t.last_shot_time), bits(t.interval),
          static_cast<U>(t.tick_base)},
         feedback, static_cast<I>(index + 1), result, s);
}

void hurt(const AntiAimPlayerHurt& e, U reference = 0, U selected = 0, Selection s = {}) {
    auto feedback = initial(static_cast<U>(e.update_index - 1), reference, selected);
    const auto result = feedback.player_hurt(e);
    emit("hurt",
         {reference, selected, e.body_yaw, e.victim, e.attacker, e.attacker_predicate,
          static_cast<U>(e.checked_index), static_cast<U>(e.update_index),
          static_cast<U>(e.random_draw.value_or(0))},
         feedback, e.update_index, result, s);
}

void events() {
    for (U i = 0; i < 64; ++i) {
        Selection s{};
        s.selector = i & 1;
        s.side = (i >> 1) & 1;
        auto e = fire_event(i);
        fire(e, i % 3, (i + 1) % 3, s);
        e.timing = AntiAimShotTiming{1.f, 1.f / 64.f, 64};
        fire(e, i % 3, (i + 1) % 3, s);
        hurt({true, 5, 5, 7, true, e.shooter_index, 64, static_cast<I>(i + 1),
              static_cast<I>((i & 1) + 1)},
             0, 0, s);
    }
    const AntiAimPlayerHurt h{true, 5, 5, 7, true, 64, 64, 3, 2};
    for (U r = 0; r <= 2; ++r)
        for (U k = 0; k <= 2; ++k)
            hurt(h, r, k, Selection{0});
    auto bad = h;
    bad.body_yaw = false;
    hurt(bad);
    bad = h;
    bad.victim = 0;
    hurt(bad);
    bad = h;
    bad.victim = 9;
    hurt(bad);
    bad = h;
    bad.attacker = 0;
    hurt(bad);
    bad = h;
    bad.attacker_predicate = false;
    hurt(bad);

    const auto base = fire_event(18);
    auto e = base;
    e.body_yaw = false;
    fire(e);
    e = base;
    e.options = 7;
    fire(e);
    fire(fire_event(64));
    fire(fire_event(0xFFFFFFFFu));
    e = base;
    e.shooter_present = false;
    fire(e);
    e = base;
    e.shooter_predicate = false;
    fire(e);
    e = base;
    e.parameters_present = false;
    fire(e);
    const float inf = std::numeric_limits<float>::infinity();
    for (float x : {44.999f, 45.f, -45.f, -45.001f, 405.f, -721.f, nan_value, inf}) {
        e = base;
        e.segment_distance = x;
        fire(e);
        e = base;
        e.local_pitch = x + 1.f;
        e.shot_pitch = 1.f;
        fire(e);
        e = base;
        e.local_yaw = 1.f;
        e.shot_yaw = x + 1.f;
        fire(e);
    }
    for (float x : {0.f, -1.f, inf, nan_value}) {
        e = base;
        e.scalar = x;
        fire(e);
    }
    for (float t : {0.75f, 0.75001f, 0.74999f, 1.25f, 1.24999f, 1.25001f, nan_value}) {
        e = base;
        e.timing = AntiAimShotTiming{t, 1.f / 64.f, 64};
        fire(e, 2, 1);
    }
    auto timed = base;
    timed.timing = AntiAimShotTiming{-1.f, 1.f / 64.f, -64};
    fire(timed, 1, 2);
    for (I lookup : {-1, 0, 64}) {
        Selection s{};
        s.lookup = lookup;
        fire(base, 0, 0, s);
    }
    for (U side : {0u, 1u}) {
        for (U request : {1u, 2u})
            fire(base, 0, side, Selection{8, 1, side, 1, 0, request});
        for (U mode : {1u, 2u}) {
            fire(base, 0, side, Selection{8, 0, side, mode});
            fire(base, 0, side, Selection{0, 1, side, mode});
            for (float f : {0.f, std::numeric_limits<float>::max(), nan_value})
                fire(timed, 0, 0, Selection{8, 1, side, mode, 1, 0, side, f});
        }
    }
}
} // namespace

int main() {
    events();
}
