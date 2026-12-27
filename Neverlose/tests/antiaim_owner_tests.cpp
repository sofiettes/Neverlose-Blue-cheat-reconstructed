#include "fc/antiaim_owner.hpp"
#include "fc/antiaim_cadence.hpp"
#include "fc/antiaim_feedback.hpp"
#include "fc/antiaim_movement.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace fc;
int checks = 0;

void check(bool value, int line) {
    ++checks;
    if (!value)
        throw std::runtime_error("anti-aim check failed at line " + std::to_string(line));
}

#define CHECK(value) check((value), __LINE__)

struct Fixture final : AntiAimOwnerEffects,
                       AntiAimSideEffects,
                       AntiAimHiddenEffects,
                       AntiAimCadenceEffects {
    AntiAimSettings c;
    AntiAimState s;
    AntiAimFrame f;
    AntiAimWeapon w;
    AntiAimCommand cmd;
    AntiAimHiddenTiming timing{0, 0, 0, 0, 2};
    std::array<AntiAimAngles, 3> prior{};
    std::vector<std::uint32_t> seeds;
    std::vector<int> draws, writes;
    std::vector<float> samples;
    std::size_t next_draw{}, next_sample{};
    int drops{}, histories{}, current{}, side_queries{}, refreshes{};
    bool fail{};

    Fixture() {
        c.enabled = true;
        c.yaw = AntiAimYaw::Static;
        f.stamp = 200;
        f.sequence = 150;
        f.interval = 1.0f / 64;
        f.maximum = 14;
        f.animation.yaw_max = 60;
        f.animation.yaw_min = -55;
    }

    AntiAimResult run() { return anti_aim_owner(s, cmd, c, f, w, *this); }

    std::uint8_t read_flag(AntiAimVetoFlag) override { return 0; }

    void write_published_byte(std::uint8_t x) override { writes.push_back(x); }

    bool environment_matches() override { return true; }

    void command(std::string_view x) override {
        CHECK(x == "drop");
        ++drops;
    }

    void seed(std::uint32_t value) override { seeds.push_back(value); }

    void random_seed(std::uint32_t value) override { seed(value); }

    std::int32_t random_int(std::int32_t low, std::int32_t high) override {
        const auto n = draws.at(next_draw++);
        CHECK(n >= low && n <= high);
        return n;
    }

    float random_float(float low, float high) override {
        if (fail)
            throw std::domain_error("draw failed");
        const auto x = samples.at(next_sample++);
        CHECK(low == -static_cast<float>(std::abs(c.amount)) && high == -low);
        return x;
    }

    AntiAimSideEffects& sides() override {
        ++side_queries;
        return *this;
    }

    bool reuse_yaw() override { return s.interaction; }

    void refresh_targets() override { ++refreshes; }

    std::optional<AntiAimPosition> target() override {
        if (c.freestanding)
            return std::nullopt;
        return AntiAimPosition{0, 100, 0};
    }

    AntiAimPosition local_origin() override { return {}; }

    bool nested_active() override { return false; }

    float view_offset_z() override { return 60; }

    float hull_fraction(AntiAimPosition, AntiAimPosition, float) override { return 1; }

    bool prepare_probes() override { return false; }

    std::uint32_t contents(AntiAimPosition) override { return 0; }

    AntiAimSideTrace trace(const AntiAimSideProbe&) override { return {}; }

    float radians(double y, double x) override { return static_cast<float>(std::atan2(y, x)); }

    AntiAimAngles* previous(std::uint32_t stamp) override {
        const auto i = stamp - f.sequence - 1u;
        if (fail)
            throw std::domain_error("previous failed");
        return i == 1 ? nullptr : &prior.at(static_cast<std::size_t>(i));
    }

    void finish(AntiAimAngles, AntiAimAngles&, bool historical) override {
        if (historical)
            ++histories;
        else
            ++current;
    }

    bool hidden() { return hidden_anti_aim(s, cmd, c, f, timing, *this); }

    CadenceTrace trace_inputs() override { return {}; }

    bool test_pair(const CadencePair&, const CadencePair&, const CadenceVector&) override {
        return false;
    }
};

void use_radius() {
    Fixture t;
    t.cmd.buttons = 0x20;
    t.f.class_three = t.f.rules_property = true;
    std::array<AntiAimUseTarget, 3> rows{{{false, true}, {true, false}, {true, true, 62, 1}}};
    CHECK(!anti_aim_use_near(0, 0, {}));
    t.f.use_allowed = anti_aim_use_near(0, 0, rows);
    CHECK(!t.f.use_allowed && t.run().exit == AntiAimExit::Use);
    t.f.use_allowed = anti_aim_use_near(0, 1, rows);
    CHECK(t.f.use_allowed && t.run().exit == AntiAimExit::Angles && t.s.interaction);
    rows.back().x = std::nextafter(62.0f, 63.0f);
    CHECK(!anti_aim_use_near(0, 1, rows));
    rows.back().x = std::numeric_limits<float>::quiet_NaN();
    CHECK(anti_aim_use_near(0, 1, rows));
}

void angle_limit() {
    for (int mask = 0; mask < 64; ++mask) {
        AntiAimModeInputs mode{mask & 1,        mask & 2, mask & 4, mask & 8, (mask & 16) ? 6 : 0,
                               (mask & 32) != 0};
        const bool low = (mask & 3) ? (mask & 4) != 0 : true;
        const bool high = (mask & 24) != 16;
        CHECK(anti_aim_angle_mode(mode) == (low && high && mask >= 32));
    }
    Fixture t;
    t.f.body_mode_blocked = anti_aim_angle_mode({1, 0, 1, 0, 4, true});
    t.c.body = true;
    t.c.yaw_offset = -130;
    t.cmd.buttons = 0x801;
    CHECK(!t.run().body_decision);
    const AntiAimAngles reference{0, 170, 0};
    CHECK(!limit_anti_aim_angles(t.cmd, reference, false));
    CHECK(limit_anti_aim_angles(t.cmd, reference, true));
    CHECK(t.cmd.buttons == 0x800 && t.cmd.angles.yaw == -161);
    t.cmd = {{20, 21, 0}, 1};
    CHECK(!limit_anti_aim_angles(t.cmd, {}, true) && t.cmd.buttons == 1);
    t.cmd.angles.roll = 1;
    CHECK(limit_anti_aim_angles(t.cmd, {}, true) && !t.cmd.buttons);
    CHECK(t.cmd.angles.pitch < 20 && t.cmd.angles.yaw < 21 && t.cmd.angles.roll < 1);
    t.cmd = {{180, 0, 360}, 0xffffffffu};
    CHECK(limit_anti_aim_angles(t.cmd, {}, true));
    CHECK(t.cmd.buttons == 0xfffffffeu && t.cmd.angles.pitch > 25 && t.cmd.angles.roll > 13);
    t.cmd = {{120, 0, 120}, 1};
    CHECK(limit_anti_aim_angles(t.cmd, {82, 0, 43}, true));
    CHECK(t.cmd.angles.pitch == 89 && t.cmd.angles.roll == 45);
}

void session() {
    Fixture t;
    t.s.side = 1;
    t.s.side_yaw = t.s.saved_yaw = t.s.published_yaw = 15;
    t.s.phase = 4;
    t.s.veto = {55, 1};
    t.s.last_stamp = t.f.stamp;
    t.s.inverter_stamp = 77;
    t.s.inverter_active = true;
    t.s.saved_extended = AntiAimAngles{};
    t.s.extended_pitch = t.s.hidden_pitch = t.s.hidden_yaw = 1.0f;
    reset_anti_aim_session(t.s);
    CHECK(t.s.side == no_anti_aim_side && t.s.side_yaw == no_anti_aim_yaw);
    CHECK(!t.s.phase && !t.s.saved_yaw && t.s.published_yaw == no_anti_aim_yaw);
    CHECK(!t.s.hidden_pitch && !t.s.hidden_yaw && !t.s.saved_extended);
    CHECK(t.s.extended_pitch && t.s.inverter_active && t.s.inverter_stamp == 77);
    CHECK(!t.s.veto.stale_marker && t.s.veto.pending_stamp == 0xffffffffu &&
          t.s.last_stamp == 0xffffffffu);
}

void gates() {
    Fixture t;
    t.c.enabled = false;
    t.s.veto.pending_stamp = t.f.sequence;
    t.f.writable = true;
    CHECK(t.run().exit == AntiAimExit::Disabled && t.writes.empty());
    t.c.enabled = true;
    CHECK(t.run().exit == AntiAimExit::PendingDrop && t.writes.at(0) == 1);
    ++t.f.sequence;
    t.f.movement = 8;
    t.f.initial_reference = 32;
    CHECK(t.run().exit == AntiAimExit::Blocked && t.s.body.reference == 32);
    CHECK(t.drops == 1 && t.s.veto.stale_marker == 1);
    t.f.movement = 0;
    t.f.frozen = true;
    t.f.clock_base = 100;
    t.f.clock_rate = 3;
    t.f.freeze_end = 102 * t.f.interval;
    CHECK(t.run().exit == AntiAimExit::Blocked);
    t.f.clock_base++;
    CHECK(t.run().exit == AntiAimExit::Angles);
    t.f.movement = 9;
    t.cmd.buttons = 0x618 | 4;
    t.c.pitch = AntiAimPitch::Down;
    CHECK(t.run().exit == AntiAimExit::Movement && t.writes.back() == 0);
    t.f.count = t.f.maximum;
    CHECK(t.run().exit == AntiAimExit::Angles && t.cmd.buttons == 4);
    t.cmd.buttons = 32;
    CHECK(t.run().exit == AntiAimExit::Use);
    t.f.class_three = t.f.use_allowed = t.f.rules_property = true;
    t.s.pitch = {t.f.stamp, 11};
    t.c.yaw_offset = -87;
    CHECK(t.run().exit == AntiAimExit::Angles && t.cmd.angles.pitch == 89);
    CHECK(t.s.saved_yaw == -87 && t.s.interaction);
    t.c.yaw_offset = 42;
    CHECK(t.run().exit == AntiAimExit::SavedYaw && t.cmd.angles.yaw == -87);
    t.c.extended = true;
    CHECK(t.run().exit == AntiAimExit::Angles && t.s.saved_extended->yaw == -87);
    CHECK(t.cmd.angles.yaw == 42);
}

void history() {
    Fixture t;
    t.w.present = true;
    t.w.count = 1;
    t.cmd.buttons = 0x800;
    CHECK(t.run().exit == AntiAimExit::Angles);
    t.w.item_64 = true;
    t.w.pitch_shift_enabled = true;
    t.cmd.angles = {52, 541, 0};
    CHECK(t.run().exit == AntiAimExit::Attack);
    CHECK(t.cmd.angles.pitch == -668 && t.cmd.angles.yaw == -179);
    t.w.category_nine = true;
    std::array<AntiAimHistoryRow, 150> ring{};
    t.w.history = ring;
    t.f.writable = true;
    t.w.timed_result = 1;
    CHECK(t.run().exit == AntiAimExit::Angles);
    ring[50] = {50, 1, false};
    CHECK(t.run().exit == AntiAimExit::Weapon && t.writes.back() == 0);
    ring[47] = {197, 0, false};
    CHECK(t.run().exit == AntiAimExit::Angles);
    ring[48] = {198, 1, false};
    t.f.external_count = 1;
    t.w.timing_enabled = t.w.timing_allowed = true;
    t.w.timing_stamp = t.f.stamp;
    t.w.predicted_tick = 65;
    CHECK(t.run().exit == AntiAimExit::Weapon && t.writes.back() == 0);
    t.w.predicted_tick++;
    CHECK(t.run().exit == AntiAimExit::Weapon && t.writes.back() == 1);
    CHECK(t.cmd.buttons == 0);
    ring[49] = {199, 0, true};
    CHECK(t.run().forced);
}

void weapon_times() {
    Fixture t;
    t.w.present = true;
    t.w.item_64 = true;
    t.w.count = 1;
    t.w.attack_tick = 64;
    t.w.ready_time = 1.0f;
    t.w.state_d0 = true;
    t.cmd.buttons = 0x801;
    CHECK(t.run().exit == AntiAimExit::Angles);
    ++t.w.attack_tick;
    CHECK(t.run().exit == AntiAimExit::Attack);
    t.cmd.buttons = 0x800;
    CHECK(t.run().exit == AntiAimExit::Angles);
    t.w.state_d0 = false;
    CHECK(t.run().exit == AntiAimExit::Attack);
    t.w.secondary_time = std::numeric_limits<float>::quiet_NaN();
    CHECK(t.run().exit == AntiAimExit::Angles);
    t.w.item_64 = false;
    t.cmd.buttons = 1;
    t.w.actor_count = 1;
    CHECK(t.run().exit == AntiAimExit::Angles);
    t.w.info_ec = true;
    CHECK(t.run().exit == AntiAimExit::Attack);
    t.w.timed_byte = true;
    CHECK(t.run().exit == AntiAimExit::Angles);
    t.cmd.buttons = 0;
    t.w.timed_count = 1;
    t.w.timed_time = 1;
    t.w.tick_base = 64;
    CHECK(t.run().exit == AntiAimExit::Attack);
}

void duck_height() {
    float saved = 0;
    const auto mid = std::bit_cast<std::uint32_t>(0.5f);
    CHECK(!anti_aim_duck_height(saved, false, 1, mid, 100));
    CHECK(anti_aim_duck_height(saved, true, 0, mid, 100) == 155);
    CHECK(anti_aim_duck_height(saved, true, 1, 0, 10) == 74);
    CHECK(anti_aim_duck_height(saved, false, 0.75f, 0x3f800000u, 10) == 56);
    CHECK(saved == 0.75f);
    CHECK(!anti_aim_duck_height(saved, false, 0.8f, mid, 10) && saved == 0);
    CHECK(anti_aim_duck_height(saved, true, 1, 0x7fc00000u, 0) == 46);
}

void modes() {
    Fixture t;
    t.c.pitch = AntiAimPitch::FakeDown;
    t.c.yaw = AntiAimYaw::Backward;
    t.f.pitch_adjustment = 2;
    t.cmd.angles.yaw = 10;
    t.c.yaw_offset = -5;
    t.run();
    CHECK(t.cmd.angles.pitch == -542 && t.cmd.angles.yaw == -175);
    t.c.pitch = AntiAimPitch::FakeUp;
    t.c.at_target = true;
    t.run();
    CHECK(t.cmd.angles.pitch == 538 && std::fabs(t.cmd.angles.yaw + 95) < 0.001f);
    t.f.restrict_angles = true;
    t.c.yaw = AntiAimYaw::Static;
    t.c.amount = 40;
    t.c.modifier = AntiAimModifier::Center;
    t.run();
    CHECK(t.cmd.angles.pitch == -89 && t.cmd.angles.yaw == -25);
    t.s.pitch = {t.f.stamp, 78};
    t.run();
    CHECK(t.cmd.angles.pitch == 78 && t.cmd.angles.yaw == 15);
    t.f.count = 1;
    t.c.modifier = AntiAimModifier::Offset;
    t.run();
    CHECK(t.s.phase == 4 && t.cmd.angles.yaw == 35);
    t.s.phase = 5;
    t.run();
    CHECK(t.cmd.angles.yaw == -5);
    t.s.modifier = {t.f.stamp, 55};
    t.c.freestanding = t.c.disable_modifiers = true;
    t.s.side_yaw = 35;
    t.run();
    CHECK(t.cmd.angles.yaw == 35 && t.refreshes == 1);
    t.f.interaction_property = true;
    t.run();
    CHECK(t.cmd.angles.yaw == 35 && t.refreshes == 1);
    t.f.interaction_property = false;
    t.f.target_valid = t.c.avoid_backstab = true;
    t.f.backstab_delta = {{-10, 0}};
    t.run();
    CHECK(std::fabs(t.cmd.angles.yaw + 125) < 0.001f);
    t.f.backstab_delta.reset();
    t.s.side_yaw = no_anti_aim_yaw;
    t.run();
    CHECK(t.cmd.angles.yaw == 50);
    t.s.modifier = {};
    t.c.modifier = AntiAimModifier::Spin;
    t.s.phase = 16;
    t.s.inverter_stamp = t.f.stamp;
    t.s.inverter_request = true;
    t.run();
    CHECK(t.cmd.angles.yaw == -10 && t.s.inverter_active);
    t.s.phase = 0xffffffffu;
    t.f.count = 0;
    t.run();
    CHECK(t.s.phase == 0);
}

void random_modes() {
    Fixture t;
    t.c.modifier = AntiAimModifier::Random;
    t.c.amount = -180;
    t.draws = {5, 4};
    t.samples = {179, 2, 45, -90, 130, -40};
    t.s.random_offset = 170;
    t.run();
    CHECK(t.cmd.angles.yaw == 2 && t.next_sample == 6);
    t.run();
    CHECK(t.cmd.angles.yaw == 2 && t.next_draw == 1);
    ++t.f.sequence;
    t.run();
    CHECK(t.cmd.angles.yaw == 0 && t.next_sample == 6);
    ++t.f.sequence;
    t.samples.insert(t.samples.end(), {55, -55, 55, 20, -40, 0});
    t.draws.push_back(90);
    t.run();
    CHECK(t.cmd.angles.yaw == 55 && t.next_sample == 12);
    t.fail = true;
    ++t.f.sequence;
    t.draws.push_back(5);
    try {
        t.run();
        CHECK(false);
    } catch (const std::domain_error&) {
    }
    CHECK(t.s.random_stamp == t.f.sequence && t.s.random_offset == 55);
    t.c.amount = 0;
    ++t.f.sequence;
    t.run();
    CHECK(t.cmd.angles.yaw == 0 && t.next_draw == 4);

    for (const int width : {3, 5}) {
        Fixture p;
        p.c.modifier = width == 3 ? AntiAimModifier::ThreeWay : AntiAimModifier::FiveWay;
        p.c.amount = 80;
        p.f.count = 1;
        std::array<int, 5> reference{0, 1, 2, 3, 4};
        int row = 0;
        do {
            for (int i = 0; i < width; ++i) {
                p.draws.push_back(row);
                p.s.phase = static_cast<std::uint32_t>(width * 7 + i);
                p.run();
                const int slot = reference[static_cast<std::size_t>(i)];
                CHECK(p.cmd.angles.yaw == static_cast<float>(40 - slot * (80 / (width - 1))));
                CHECK(p.seeds.back() == 7);
            }
            ++row;
        } while (std::next_permutation(reference.begin(), reference.begin() + width));
        CHECK(row == (width == 3 ? 6 : 120));
    }
}

void body() {
    Fixture t;
    t.c.body = true;
    t.c.options = 6;
    t.draws = {0, 1};
    t.c.left = t.c.right = 60;
    t.f.writable = true;
    t.f.animation.absolute_yaw = 30;
    auto r = t.run();
    CHECK(r.body_decision && r.body_write && !r.published);
    CHECK(t.cmd.angles.yaw == -120 && t.s.inverter_active);
    CHECK(t.seeds.size() == 2 && t.seeds[0] == 150 && t.seeds[1] == 150);
    CHECK(t.writes.size() == 2);
    t.c.options = 8;
    t.f.target_index = 1;
    t.f.target_entry = 1;
    t.f.target_valid = true;
    t.f.count = 3;
    r = t.run();
    CHECK(!r.published && r.body_write && t.s.inverter_active);
    CHECK(t.cmd.angles.yaw == 124);
    t.f.animation.absolute_yaw = 60;
    r = t.run();
    CHECK(r.published && !r.body_write);
    t.s.limit = {t.f.stamp, 10};
    t.f.animation.absolute_yaw = 10;
    CHECK(t.run().published);
    t.f.published = false;
    CHECK(t.run().body_write && t.cmd.angles.yaw == 10);
    t.f.forced = true;
    CHECK(!t.run().body_decision);
    t.f.forced = false;
    t.f.count = t.f.maximum;
    CHECK(!t.run().body_decision);
    t.f.count = 1;
    t.s.limit = {};
    t.c.options = 0;
    t.f.restrict_angles = true;
    t.f.animation.absolute_yaw = -20;
    CHECK(t.run().body_decision && t.cmd.angles.yaw == -119);
    t.f.body_mode_blocked = true;
    CHECK(!t.run().body_decision);

    AntiAimBody b;
    auto a = t.f.animation;
    a.lower_body_yaw = 90;
    update_anti_aim_body(b, a, 0.015625f);
    CHECK(b.maximum == 60 && b.minimum == -55 && b.speed == 0 && b.reference == 1.5625f);
    a.velocity[0] = 100;
    a.eye_yaw = 25;
    a.time = 0.125f;
    update_anti_aim_body(b, a, 0.015625f);
    CHECK(std::fabs(b.speed - 31.25f) < 0.0001f && b.maximum < 60 && b.maximum > 57);
    CHECK(std::fabs(b.reference - 5.31f) < 0.01f);
    a.velocity[0] = 120;
    a.prior_velocity = a.velocity;
    a.walk_run = 0.5f;
    a.yaw_max = 58;
    update_anti_aim_body(b, a, 0.015625f);
    CHECK(b.maximum == 39.98225021362305f);
    a.velocity[0] = 400;
    a.prior_velocity = a.velocity;
    a.duck = a.duck_amount = 1;
    update_anti_aim_body(b, a, 0.015625f);
    // At full duck the two separately rounded terms sum to the float below 0.5.
    CHECK(b.speed == 260 && b.maximum == 28.999998092651367f && b.minimum == -27.499998092651367f);
}

void consumers() {
    Fixture t;
    t.c.extended = t.c.hidden = true;
    t.s.extended_pitch = 270.0f;
    t.s.extended_yaw = 350.0f;
    t.c.extended_roll = 30;
    AntiAimExtendedInputs inputs{15, -20, false, 0x20, true, true};
    auto extended = [&]() { return extended_anti_aim(t.s, t.c, t.f, inputs); };
    auto out = extended();
    CHECK(out && out->pitch == -89 && out->yaw == -10 && out->roll == 30);
    inputs.alternate = true;
    out = extended();
    CHECK(out && out->yaw == -10 && out->roll == -30);
    t.s.extended_yaw.reset();
    CHECK(extended()->yaw == -20);
    t.f.class_three = t.f.use_allowed = true;
    inputs.buttons = 0;
    CHECK(extended()->pitch == -89);
    inputs.buttons = 0x20;
    t.s.extended_roll = 17.0f;
    out = extended();
    CHECK(out && out->pitch == 89 && out->roll == 17);
    t.s.saved_extended = AntiAimAngles{10, 25, 30};
    out = extended();
    CHECK(out && out->pitch == 10 && out->yaw == 25 && out->roll == 30);
    t.f.external_count = 1;
    CHECK(!extended());
    t.f.publication_blocked = true;
    CHECK(extended().has_value());
    t.f.writable = true;
    t.f.published = 0;
    CHECK(!extended());
    t.f.published = 1;
    t.f.external_count = 0;
    t.f.publication_blocked = false;
    t.s.hidden_yaw = 90.0f;
    t.s.hidden_pitch = -200.0f;
    CHECK(!t.hidden());
    t.f.count = 3;
    t.s.last_stamp = t.f.stamp;
    t.f.writable = true;
    t.timing.first = 1;
    CHECK(!t.hidden() && t.s.hidden_yaw && t.s.hidden_pitch && t.writes.empty());
    t.timing.counter = 1;
    t.prior[2] = {35, -120, 0};
    t.cmd.angles = {52, -150, 8};
    CHECK(t.hidden());
    CHECK(t.histories == 2 && t.current == 1 && t.s.hidden_index == 0);
    CHECK(t.writes == std::vector<int>({0, 0, 0, 1}));
    CHECK(t.prior[2].pitch == 35 && t.prior[2].yaw == 150);
    CHECK(t.cmd.angles.pitch == 160 && t.cmd.angles.yaw == 120);
    CHECK(!t.s.hidden_pitch && !t.s.hidden_yaw && t.s.extended_roll);
    for (float expected : {0.0f, -45.0f, -90.0f, -180.0f, 135.0f, 90.0f, 45.0f, 0.0f}) {
        t.cmd.angles.yaw = 0;
        CHECK(t.hidden() && t.cmd.angles.yaw == expected);
    }
    t.fail = true;
    t.s.hidden_yaw = 10.0f;
    t.s.hidden_pitch = 20.0f;
    try {
        t.hidden();
        CHECK(false);
    } catch (const std::domain_error&) {
    }
    CHECK(!t.s.hidden_yaw && t.s.hidden_pitch);
    reset_anti_aim_overrides(t.s, 1);
    CHECK(t.s.hidden_pitch && t.s.extended_pitch);
    reset_anti_aim_overrides(t.s, 0);
    CHECK(!t.s.hidden_pitch && !t.s.extended_pitch && !t.s.extended_yaw && !t.s.extended_roll &&
          !t.s.saved_extended);
}

void cadence_join() {
    Fixture t;
    AntiAimCadenceState cadence;
    AntiAimCadenceInputs in;
    in.current = 1;
    in.limit = 12;
    in.hard_limit = 15;
    in.enabled = true;
    in.body_yaw = 1;
    std::uint8_t published = 1;
    precheck_anti_aim_cadence(cadence, in, published);
    update_anti_aim_cadence(cadence, in, published, t);
    t.c.body = true;
    t.c.right = 30;
    t.f.animation.absolute_yaw = -30;
    t.f.count = in.current;
    t.f.maximum = in.limit;
    t.f.writable = in.enabled;
    t.f.published = published;
    t.f.forced = cadence.blocker != 0;
    const auto result = t.run();
    CHECK(result.body_decision && result.body_write && t.cmd.angles.yaw == -30);
    published = static_cast<std::uint8_t>(result.published);
    AntiAimMovementCommand movement{100, -50, t.cmd.buttons | 0x400u};
    AntiAimCorrectionInputs correction{};
    correction.destination = {t.cmd.angles.pitch, t.cmd.angles.yaw, t.cmd.angles.roll};
    correction.source_basis = anti_aim_movement_basis(correction.source);
    correction.destination_basis = anti_aim_movement_basis(correction.destination);
    const auto tilted = anti_aim_movement_basis({30, 0, 30});
    CHECK(std::fabs(tilted.forward_x - 0.8660254f) < 0.00001f);
    CHECK(std::fabs(tilted.right_x + 0.25f) < 0.00001f);
    CHECK(std::fabs(tilted.right_y + 0.8660254f) < 0.00001f);
    CHECK(correct_anti_aim_movement(movement, correction));
    CHECK(std::fabs(movement.forward - 61.60254f) < 0.001f);
    CHECK(std::fabs(movement.side + 93.30127f) < 0.001f);
    update_anti_aim_legs(movement, {true, t.f.movement, 1, t.f.count, t.f.writable, published != 0});
    CHECK(movement.buttons == 0x410u);
    limit_anti_aim_cadence(in, true, published);
    finish_anti_aim_cadence(cadence, in, published, in.previous);
    CHECK(published && in.previous == 1 && cadence.consecutive == 1);
}

void feedback_join() {
    Fixture t;
    t.c.body = true;
    t.c.options = 8;
    t.f.target_valid = true;
    t.f.target_index = 64;
    t.f.writable = true;
    AntiAimFeedback feedback;
    AntiAimPlayerHurt hit{true, 1, 1, 2, true, 64, 64, 64, 1};
    CHECK(feedback.player_hurt(hit) == AntiAimFeedbackResult::SelectedWritten);
    t.f.target_entry = feedback.selected(t.f.target_index);
    CHECK(t.run().body_write && t.s.inverter_active && t.cmd.angles.yaw == 110);
    hit.random_draw.reset();
    CHECK(feedback.player_hurt(hit) == AntiAimFeedbackResult::SelectedWritten);
    t.f.target_entry = feedback.selected(t.f.target_index);
    CHECK(t.run().body_write && !t.s.inverter_active && t.cmd.angles.yaw == -120);
    t.f.target_index = 65;
    try {
        t.run();
        CHECK(false);
    } catch (const std::out_of_range&) {
    }
    t.s.inverter_stamp = t.f.stamp;
    t.s.inverter_request = true;
    CHECK(t.run().body_write && t.s.inverter_active);
}

void drop_and_cache() {
    Fixture t;
    t.c.yaw_offset = -70;
    t.run();
    AntiAimDropInputs drop{};
    drop.actor = true;
    CHECK(!record_anti_aim_drop(t.s, t.f, drop, "Drop"));
    CHECK(!record_anti_aim_drop(t.s, t.f, drop, std::string_view("x\0drop", 6)));
    drop.weapon = drop.item_49 = drop.data_present = drop.category_zero = true;
    CHECK(!record_anti_aim_drop(t.s, t.f, drop, "drop"));
    drop.first_query = true;
    CHECK(!record_anti_aim_drop(t.s, t.f, drop, "drop"));
    drop.third_query = true;
    CHECK(record_anti_aim_drop(t.s, t.f, drop, "predrop"));
    CHECK(t.s.veto.pending_stamp == t.f.sequence && t.run().exit == AntiAimExit::PendingDrop);
    ++t.f.sequence;
    CHECK(t.run().exit == AntiAimExit::Angles && t.s.veto.stale_marker);
    CHECK(!record_anti_aim_drop(t.s, t.f, drop, "drop") && !t.s.veto.stale_marker);

    struct Yaw : AntiAimYawEffects {
        AntiAimAngles original{15, 5, 6}, other{}, observed{};
        int reads{};
        bool switch_object{};

        AntiAimAngles& actor_angles() override {
            return (++reads == 2 && switch_object) ? other : original;
        }

        void invoke() override { observed = original; }
    } backend;

    t.f.writable = true;
    t.f.published = 0;
    save_anti_aim_yaw(t.s, t.f, t.cmd);
    with_anti_aim_yaw(t.s, backend);
    CHECK(!backend.reads && backend.observed.yaw == 5);
    t.f.published = 0xff;
    save_anti_aim_yaw(t.s, t.f, t.cmd);
    with_anti_aim_yaw(t.s, backend);
    CHECK(backend.reads == 2 && backend.observed.yaw == -70 && backend.observed.pitch == 0);
    CHECK(backend.original.yaw == 5 && backend.original.roll == 6);
    backend.reads = 0;
    backend.switch_object = true;
    with_anti_aim_yaw(t.s, backend);
    CHECK(backend.original.yaw == 5 && backend.other.yaw == -70);
}
} // namespace

int main() {
    try {
        use_radius();
        angle_limit();
        session();
        gates();
        history();
        weapon_times();
        duck_height();
        modes();
        random_modes();
        body();
        consumers();
        cadence_join();
        feedback_join();
        drop_and_cache();
        std::cout << checks << " owner checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
