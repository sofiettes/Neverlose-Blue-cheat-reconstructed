#include "fc/antiaim_feedback.hpp"
#include "fc/antiaim_owner.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {
using namespace fc;
using Result = AntiAimFeedbackResult;
constexpr auto selected = Result::SelectedWritten;
constexpr auto reference = Result::ReferenceWritten;
constexpr float nan_value = std::numeric_limits<float>::quiet_NaN();
int checks{};

void check(bool value, int line) {
    ++checks;
    if (!value) {
        std::fprintf(stderr, "anti-aim feedback check failed at %d\n", line);
        throw std::runtime_error("anti-aim feedback test");
    }
}

#define CHECK(expression) check((expression), __LINE__)

template <class Error, class Fn> void unsupported(Fn fn) {
    try {
        fn();
    } catch (const Error&) {
        CHECK(true);
        return;
    }
    CHECK(false);
}

AntiAimBulletFire fire() {
    AntiAimBulletFire event;
    event.body_yaw = true;
    event.options = 8;
    event.shooter_present = event.shooter_predicate = true;
    event.shooter_index = 1;
    event.maximum_index = 64;
    event.parameters_present = true;
    event.scalar = 1;
    return event;
}

AntiAimPlayerHurt hurt() {
    return {true, 5, 5, 7, true, 1, 64, 1, std::nullopt};
}

void fire_gates() {
    AntiAimFeedback data;
    auto e = fire();
    e.body_yaw = false;
    CHECK(data.bullet_fire(e) == Result::Disabled);
    e.body_yaw = true;
    e.options = ~8u;
    CHECK(data.bullet_fire(e) == Result::Disabled);
    e.options |= 8;
    for (const auto i : {64u, 65u, 0xFFFFFFFFu}) {
        e.record_index = i;
        CHECK(data.bullet_fire(e) == Result::InvalidRecord);
    }
    e = fire();
    for (float limit : {-45.0f, 45.0f}) {
        e.segment_distance = limit;
        CHECK(data.bullet_fire(e) == Result::OutsideSegment);
    }
    e.segment_distance = std::nextafter(-45.0f, 0.0f);
    e.shooter_present = false;
    CHECK(data.bullet_fire(e) == Result::IneligibleEntity);
    e.shooter_present = true;
    e.shooter_predicate = false;
    CHECK(data.bullet_fire(e) == Result::IneligibleEntity);
    e.shooter_predicate = true;
    for (const auto i : {-1, 0, 65}) {
        e.shooter_index = i;
        unsupported<std::out_of_range>([&] { data.bullet_fire(e); });
    }
    for (float angle : {-405.0f, -45.0f, 45.0f, 315.0f, 405.0f}) {
        e = fire();
        e.local_pitch = angle;
        CHECK(data.bullet_fire(e) == Result::OutsideAngles);
        e.local_pitch = 0;
        e.shot_yaw = angle;
        CHECK(data.bullet_fire(e) == Result::OutsideAngles);
    }
    e = fire();
    e.parameters_present = false;
    CHECK(data.bullet_fire(e) == Result::MissingParameters);
    e.parameters_present = true;
    for (float scalar : {-1.0f, -0.0f, 0.0f, nan_value}) {
        e.scalar = scalar;
        CHECK(data.bullet_fire(e) == Result::NonpositiveScalar);
    }
    CHECK(data.selected(1) == 0 && data.reference(1) == 0);
    e = fire();
    e.segment_distance = nan_value;
    e.local_pitch = nan_value;
    e.local_yaw = -175;
    e.shot_yaw = 171;
    CHECK(data.bullet_fire(e) == selected);
    CHECK(data.selected(1) == 1);
}

void timing_and_indices() {
    auto e = fire();
    AntiAimFeedback data;
    for (int i = 1; i <= 64; ++i) {
        e.record_index = static_cast<std::uint32_t>(i - 1);
        e.shooter_index = 65 - i; // First index is checked, never used for storage.
        e.timing.reset();
        CHECK(data.selected(i) == 0 && data.reference(i) == 0);
        CHECK(data.bullet_fire(e) == selected);
        CHECK(data.selected(i) == 1);
        e.timing = AntiAimShotTiming{2.25f, 0.5f, 4};
        CHECK(data.bullet_fire(e) == selected);
        CHECK(data.selected(i) == 2);
        e.timing->last_shot_time = std::nextafter(2.25f, 2.0f);
        CHECK(data.bullet_fire(e) == reference);
        CHECK(data.reference(i) == 1 && data.selected(i) == 2);
        e.timing->last_shot_time = nan_value;
        CHECK(data.bullet_fire(e) == reference);
        CHECK(data.reference(i) == 2);
        e.timing->last_shot_time = 1.75f;
        CHECK(data.bullet_fire(e) == selected);
        CHECK(data.selected(i) == 1 && data.reference(i) == 2);
    }
    CHECK(data.selected(0) == 0 && data.selected(-1) == 0);
    unsupported<std::out_of_range>([&] { data.selected(65); });
    unsupported<std::out_of_range>([&] { data.reference(65); });
}

void hurt_gates() {
    AntiAimFeedback data;
    auto e = hurt();
    e.body_yaw = false;
    CHECK(data.player_hurt(e) == Result::Disabled);
    e = hurt();
    e.attacker = 0;
    CHECK(data.player_hurt(e) == Result::IneligibleEntity);
    e = hurt();
    e.victim = 9;
    CHECK(data.player_hurt(e) == Result::IneligibleEntity);
    e.victim = e.local = 0;
    CHECK(data.player_hurt(e) == Result::IneligibleEntity);
    e = hurt();
    e.attacker_predicate = false;
    CHECK(data.player_hurt(e) == Result::IneligibleEntity);
    for (int i : {-1, 0, 65}) {
        e = hurt();
        e.checked_index = i;
        unsupported<std::out_of_range>([&] { data.player_hurt(e); });
        e = hurt();
        e.update_index = i;
        unsupported<std::out_of_range>([&] { data.player_hurt(e); });
    }
    e = hurt();
    unsupported<std::invalid_argument>([&] { data.player_hurt(e); });
    e.random_draw = 0;
    unsupported<std::invalid_argument>([&] { data.player_hurt(e); });
    CHECK(data.selected(1) == 0);
    e.update_index = 64;
    e.random_draw = 2;
    CHECK(data.player_hurt(e) == selected);
    CHECK(data.selected(64) == 2 && data.selected(1) == 0);
    e.random_draw.reset();
    CHECK(data.player_hurt(e) == selected);
    CHECK(data.selected(64) == 1);
}

void join_events() {
    AntiAimFeedback session;
    const auto event = hurt();
    auto shot = fire();
    shot.timing = AntiAimShotTiming{0, 0.125f, -1};
    CHECK(session.bullet_fire(shot) == reference);
    CHECK(session.reference(1) == 1 && session.selected(1) == 0);
    CHECK(session.player_hurt(event) == selected); // No RNG needed with a reference.
    CHECK(session.selected(1) == 1);
    CHECK(session.player_hurt(event) == selected);
    CHECK(session.selected(1) == 1);
    CHECK(session.bullet_fire(shot) == reference);
    CHECK(session.player_hurt(event) == selected);
    AntiAimFrame frame;
    frame.target_index = 1;
    frame.target_entry = session.selected(frame.target_index);
    CHECK(frame.target_entry == 2);
    CHECK(AntiAimFeedback{}.selected(frame.target_index) == 0);
}
} // namespace

int main() {
    fire_gates();
    timing_and_indices();
    hurt_gates();
    join_events();
    std::printf("anti-aim feedback passed %d checks\n", checks);
}
