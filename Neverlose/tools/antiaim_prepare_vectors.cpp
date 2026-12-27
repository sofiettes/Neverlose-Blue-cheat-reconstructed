#include "fc/antiaim_nested_prepare.hpp"

#include <array>
#include <bit>
#include <cstdint>
#include <iostream>
#include <stdexcept>

namespace {
using U = std::uint32_t;
using B = std::uint8_t;
using State = fc::AntiAimPrepareState;
using Entity = fc::PrepareEntity;
using Pair = fc::PrepareAnglePair;
constexpr U actor = 0x10010000u, stamp = 0xfffffffeu;
constexpr Pair original{0x80000000u, 0x7fc00123u}, cached{0xc2100000u, 0x41880000u};
constexpr U last = 0x00000001u;

struct Input {
    B phase{}, body{1}, mode{}, freeze{}, block{}, move{2}, duck{};
    U flags{1}, buttons{}, input{}, late{}, neighbor{};
    B enabled{}, disabled{}, guard{}, publish{1};
    U current{1}, setting{6}, limit{16}, word{0xab00u};
    std::array<U, 4> words{0, 3, 5, 2};
    U interval{0x3c800000u}, time{0xbf800000u}, speed{0x41000000u}, amount{0x3f000000u};
    std::array<U, 3> velocity{};
};

struct Nested final : fc::AntiAimNestedPrepareEffects {
    Input in;
    U output{}, window{0xdeadbeefu}, publications{};
    B active{}, published{77};

    explicit Nested(Input input) : in(input) {}

    U counter() override { return stamp; }

    void write_output_counter(U value) override { output = value; }

    B disabled_byte() override { return in.disabled; }

    void write_active_byte(B b) override { active = b; }

    B setting_selector() override { return in.phase; }

    B setting_byte(bool alt) override { return alt == (in.phase != 0) ? in.enabled : 0; }

    U command_buttons() override { return in.buttons; }

    void write_command_buttons(U value) override { in.buttons = value; }

    U original_input_buttons() override { return active ? in.late : in.input; }

    U current_entity() override { return actor; }

    U entity_neighbor_bits(U) override { return in.neighbor; }

    U entity_flags(U) override { return in.flags; }

    bool freeze_period() override { return in.freeze != 0; }

    U shared_object() override { return 1; }

    U shared_current(U) override { return in.current; }

    U last_duck_time_bits(U) override { return in.time; }

    U duck_interval_convar_bits() override { return 0x3e000000u; } // 1/8

    U interval_bits() override { return in.interval; }

    U entity_tickbase(U) override { return 64; }

    U duck_speed_bits(U) override { return in.speed; }

    U duck_amount_reference(U) override { return 2; }

    U duck_amount_bits(U) override { return in.amount; }

    B integer_setting_selector() override { return in.phase & 1; }

    U integer_setting(B index) override { return index == (in.phase & 1) ? in.setting : 0; }

    U integer_limit() override { return in.limit; }

    B publish_blocker() override { return in.guard; }

    B publish_enabled() override { return in.publish; }

    U published_object() override { return 3; }

    void write_published_byte(U, B value) override {
        published = value;
        publications = publications * 10 + value + 1;
    }

    void write_published_blocker(U, B value) override {
        in.block = value;
        publications = publications * 10 + 3;
    }
};

struct Parent final : fc::AntiAimPrepareEffects {
    Nested n;
    Pair angles{original};
    U roll{last}, forward{0x42280000u}, tail{1234};

    explicit Parent(Input input) : n(input) {}

    void nested_prepare(State& state) override { fc::prepare_anti_aim_nested(state, n.window, n); }

    B nested_active_byte() override { return n.active; }

    bool body_yaw_enabled() override { return n.in.body != 0; }

    bool mode_blocked() override { return n.in.mode != 0; }

    Entity current_entity() override { return actor; }

    U entity_flags(Entity) override { return n.in.flags; }

    bool freeze_period() override { return n.in.freeze != 0; }

    B published_state_blocker() override { return n.in.block; }

    U command_buttons() override { return n.in.buttons; }

    B movement_neighbor_byte(Entity) override { return n.in.move; }

    Pair command_angle_pair() override { return angles; }

    U command_angle_last() override { return roll; }

    fc::PreparePropertyRef velocity_reference(Entity e) override { return e + 0x300; }

    fc::PreparePropertyRef origin_reference(Entity e) override { return e + 0x400; }

    void construct_prediction(const fc::AntiAimPredictionInput& args) override {
        if (args.entity != actor || args.origin != actor + 0x400 || args.velocity != actor + 0x300 ||
            args.flags != n.in.flags || args.trailing_zero || angles != original || roll != last)
            throw std::logic_error("unexpected prediction inputs");
    }

    Pair cached_angle_pair() override { return cached; }

    U cached_angle_last() override { return 0x40400000u; }

    void write_command_angle_pair(Pair p) override { angles = p; }

    void write_command_angle_last(U value) override { roll = value; }

    void predict() override {
        if (angles != cached || roll != cached_angle_last())
            throw std::logic_error("cached angles");
        angles = {};
        roll = 0;
    }

    U prediction_velocity_first_bits() override { return n.in.velocity[0]; }

    Pair prediction_velocity_pair_bits() override { return {n.in.velocity[1], n.in.velocity[2]}; }

    B entity_ducking(Entity) override { return n.in.duck; }

    U prediction_duck_amount_bits() override { return n.in.amount; }

    void write_command_forward_bits(U value) override { forward = value; }

    U tail_counter() override { return stamp; }

    void write_tail_counter(U value) override { tail = value; }
};

void emit(const Input& i) {
    Parent p(i);
    auto& n = p.n;
    State s{i.phase, 99, 99, static_cast<std::uint16_t>(i.word), i.words};
    const auto outcome = fc::prepare_anti_aim_ordinary(s, p);
    if (p.angles != original || p.roll != last)
        throw std::logic_error("angle restoration");
    std::cout << +i.phase << ' ' << +i.body << ' ' << +i.mode << ' ' << +i.freeze << ' ' << +i.block
              << ' ' << +i.move << ' ' << +i.duck << ' ' << i.flags << ' ' << i.buttons << ' '
              << i.input << ' ' << i.late << ' ' << i.neighbor << ' ' << +i.enabled << ' '
              << +i.disabled << ' ' << +i.guard << ' ' << +i.publish << ' ' << i.current << ' '
              << i.setting << ' ' << i.limit << ' ' << i.word;
    for (U v : i.words)
        std::cout << ' ' << v;
    std::cout << ' ' << i.interval << ' ' << i.time << ' ' << i.speed << ' ' << i.amount;
    for (U v : i.velocity)
        std::cout << ' ' << v;
    std::cout << ' ' << static_cast<int>(outcome) << ' ' << +s.phase_byte << ' ' << +s.eligible_byte
              << ' ' << +s.applied_byte << ' ' << s.clear_word28;
    for (U v : s.clear_words30)
        std::cout << ' ' << v;
    std::cout << ' ' << n.window << ' ' << +n.active << ' ' << n.output << ' ' << n.in.buttons << ' '
              << +n.published << ' ' << +n.in.block << ' ' << n.publications << ' ' << p.forward << ' '
              << p.tail << '\n';
}

void parent_cases() {
    for (int phase = 0; phase < 256; ++phase) {
        Input i;
        i.phase = static_cast<B>(phase);
        i.flags = phase % 3 == 1 ? 3 : 1;
        i.duck = phase % 3 == 2 ? 255 : 0;
        i.amount = std::bit_cast<U>(phase / 255.f);
        emit(i);
    }
    emit(Input{.body = 0});
    emit(Input{.mode = 1});
    emit(Input{.block = 1});
    emit(Input{.move = 8});
    for (U b : {2u, 8u, 16u, 32u, 512u, 1024u, 0xfffff9c5u})
        emit(Input{.buttons = b});
    for (U v : {0x3fffffffu, 0x40000000u, 0x40000001u, 0x7f800000u, 0x7fc12345u}) {
        emit(Input{.velocity = {v, 0, 0}});
        emit(Input{.velocity = {0, 0, v}});
    }
    emit(Input{.velocity = {0x3f800000u, 0x3f800000u, 0x3fb504f3u}});
}

void nested_cases() {
    emit(Input{.enabled = 1, .disabled = 1});
    emit(Input{.freeze = 1, .enabled = 1});
    emit(Input{.flags = 0x41, .enabled = 1});
    emit(Input{.flags = 0, .enabled = 1});
    for (U b : {2u, 4u}) {
        emit(Input{.input = b, .enabled = 1});
        emit(Input{.buttons = 2, .neighbor = b, .enabled = 1});
    }
    for (U neighbor : {0u, 4u})
        for (U current : {13u, 14u})
            for (U word : {0u, 0xab00u})
                emit(Input{
                    .late = 4, .neighbor = neighbor, .enabled = 1, .current = current, .word = word});
    for (U time : {0x3f5fffffu, 0x3f600000u, 0x3f600002u})
        for (U speed : {0x40ffffffu, 0x41000000u})
            emit(Input{.enabled = 1, .time = time, .speed = speed});
    for (U mode : {1u, 2u, 3u, 4u})
        for (U current : {1u, 6u, 0x80000000u})
            for (U remaining : {0u, 2u, 0xffffffffu})
                emit(Input{.phase = 3,
                           .enabled = 1,
                           .current = current,
                           .words = {mode, remaining, remaining, remaining}});
    for (U count : {10u, 14u, 17u, 0xffffffffu})
        for (U current : {0u, 12u, 0x80000000u})
            for (U amount : {0u, 0x3f000000u, 0x3f800000u, 0x7fc00000u})
                emit(Input{.enabled = 1, .current = current, .setting = count, .amount = amount});
    emit(Input{.enabled = 1, .setting = 10, .word = 1, .interval = 0});
    emit(Input{.enabled = 1, .setting = 14, .word = 1, .interval = 0x7fc00000u});

    // The ten stop positions from the nested unit fixture, with the parent
    // observing the blocker written during initialization.
    constexpr U intervals[]{0x3c639b45u, 0x3c3a3444u, 0x3c1da598u, 0x3c088b54u, 0x3bf0f9d3u,
                            0x3bd7be98u, 0x3bc319c6u, 0x3bb22079u, 0x3ba3e7d1u, 0x3951b717u};
    for (U interval : intervals) {
        const auto amount = std::bit_cast<U>(1.f - 8.f * std::bit_cast<float>(interval));
        for (int gate : {0, 1, 2})
            emit(Input{.enabled = 1,
                       .guard = static_cast<B>(gate == 1),
                       .publish = static_cast<B>(gate != 2),
                       .setting = interval == intervals[9] ? 1u : 9u,
                       .interval = interval,
                       .amount = amount});
    }
}
} // namespace

int main() {
    parent_cases();
    nested_cases();
}
