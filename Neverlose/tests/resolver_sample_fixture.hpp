#pragma once

#include "fc/resolver_samples.hpp"
#include "fc/candidate_feedback.hpp"

#include <bit>
#include <cmath>
#include <iostream>
#include <map>
#include <vector>

namespace {
using U = std::uint32_t;
using V = fc::TargetFeedbackPointerVector;
using Vec = std::array<float, 3>;
constexpr U context = 0x10000, current = 0x20000, previous = 0x30000;
constexpr U state = 0x40000, object = 0x50000, model = 0x60000, clock_cell = 0x70000;
constexpr U profile = 0x80000, stamps = 0x90000, entry = 0xA0000, reason = 0xB0000;
constexpr U ring = context + 0xF68, index_cell = context + 0x1008, count_cell = context + 0x100C;
unsigned checks{};

void check(bool pass, const char* message) {
    ++checks;
    if (!pass)
        throw std::runtime_error(message);
}

U bits(float x) {
    return std::bit_cast<U>(x);
}

struct Failure {};

// All model and numerical responses are fixture data. The real producer
// and reader share one byte-addressed context through their state interfaces.
struct Case : fc::ResolverSampleEffects, fc::CandidateFeedbackEffects {
    fc::ResolverSampleInputs input{};
    std::map<U, std::uint8_t> bytes;
    std::vector<U> writes;
    std::vector<float> trials;
    std::vector<double> powers, angles;
    std::array<Vec, 8> vectors{};
    U fail_write{}, fail_trial{};
    bool change_inputs{};

    Case() {
        input.context = context;
        input.current = current;
        input.previous = previous;
        constexpr float yaw[]{0, 90, -90, 180};
        for (U i = 0; i < 4; ++i) {
            input.poses[i].yaw = yaw[i];
            input.poses[i].parameters[0] = static_cast<float>(i + 1);
        }
        for (auto& v : vectors)
            v[0] = 5; // exact initial residual limit of 4
        vectors[3] = {0, 0, 1};
        for (const U base : {context, current, previous, state, profile, entry})
            for (U i = 0; i < 0x1100; ++i)
                bytes[base + i] = 0;
        put(0x424F639C, profile);
        bytes[profile + 0x5EC] = 1;
        put(context, object);
        put(context + 0xC, 0xCCDDEEFF);
        put(context + 0x1010, bits(35));
        put(current + 0x2C, bits(0));
        put(current + 0x4C, bits(15));
        put(current + 0x6C, bits(15));
        put(current + 0x228, bits(1));
        for (const U base : {current, previous}) {
            bytes[base + 0x38] = 1;
            put(base + 0x1C, bits(10));
            put(base + 0x218, 9);
            put(base + 0x220, bits(1));
        }
        put(0x424F4AE8, 0x424);
        put(object + 0x424, model);
        put(0x4223CA04, clock_cell);
        put(clock_cell + 0x20, bits(1.0f / 64));
        put(0x4223F428, stamps);
        put(stamps + 0x16C, 100);
        put(state + 0xC8, bits(-2));
        put(state + 0xCC, bits(-0.0f));
        put(state + 0xEC, bits(64));
        put(state + 0x1E4, 23);
        // Reader: take the history branch with a live predicate and no
        // competing action. Fail immediately on unrelated dependencies.
        put(0x424AFD68, 0xC0000);
        put(0xC0000, object);
        put(0x424FD7A8, 0);
        put(0x424B0020, 0x200);
        put(0x4223DC24, 10);
        put(0x424F4B7C, 150);
        put(entry + 0x18, bits(3));
        bytes[entry + 0x80] = 1;
        put(entry + 0x84, 100);
        for (U offset : {0xA8u, 0xA4u, 0xB8u, 0xBCu, 0x64u})
            put(0xD0000 + offset, 0);
        put(0xD00A8, 0x20);
    }

    void put(U address, U value) {
        for (U i = 0; i < 4; ++i)
            bytes[address + i] = static_cast<std::uint8_t>(value >> (i * 8));
    }

    U read_word(U address) override {
        U value = 0;
        for (U i = 0; i < 4; ++i)
            value |= U(bytes.at(address + i)) << (i * 8);
        return value;
    }

    std::uint8_t read_byte(U address) override { return bytes.at(address); }

    void write_word(U address, U value) override {
        if (fail_write == address)
            throw Failure{};
        writes.push_back(address);
        put(address, value);
    }

    void write_byte(U address, std::uint8_t value) override {
        writes.push_back(address);
        bytes[address] = value;
    }

    std::optional<U> run() { return fc::select_resolver_sample_ordinary(input, *this); }

    U read(float facing) {
        put(entry + 0x68, bits(facing));
        return fc::read_target_feedback_reader_ordinary(entry, object, 3, 0, reason, *this);
    }

    U state_41b70930(U actor) override {
        check(actor == object, "wrong actor");
        return state;
    }

    float sequence_41b65a10(U actor, U data, U sequence) override {
        check(actor == object && data == model && sequence == 9, "sequence arguments");
        if (change_inputs)
            put(current + 0x218, 10);
        return 2;
    }

    void vector_41b74940(U actor, U data, U sequence, std::array<float, 24>& parameters,
                         Vec& output) override {
        const auto i = trials.size();
        check(actor == object && data == model && sequence == (change_inputs ? 10u : 9u),
              "vector arguments");
        check(output == Vec{}, "uncleared vector scratch");
        check(parameters[0] == (i % 2 ? -1.0f : static_cast<float>(i / 2 + 1)),
              "trial should reuse first vector's block but reload between poses");
        parameters[0] = -1;
        trials.push_back(parameters[23]);
        if (fail_trial == i + 1)
            throw Failure{};
        if (change_inputs && i == 5)
            put(current + 0x2C, bits(-135));
        output = vectors.at(i);
    }

    std::uint16_t classify_float_bits(U value) override {
        return std::isfinite(std::bit_cast<float>(value)) ? 0 : 1;
    }

    U fmod_return_bits(double x, double y) override {
        return bits(static_cast<float>(std::fmod(x, y)));
    }

    U atan2_return_bits(double y, double x) override {
        return bits(static_cast<float>(std::atan2(y, x)));
    }

    U power_return_bits(double base, double exponent) override {
        check(exponent == 0.4306747615337371826171875, "power exponent");
        powers.push_back(base);
        return bits(0.5f);
    }

    double acos_return(double value) override {
        angles.push_back(value);
        return std::acos(value);
    }

    std::uint8_t query_41b72a10_byte_13c(U) override { throw Failure{}; }

    U prescreen_414793d0_return_bits(fc::CandidateResultRecord&, U) override { throw Failure{}; }

    U peb_object() override { return 0xD0000; }

    std::int32_t tls_epoch() override { return 0; }

    fc::TargetFeedbackQueryResult query_virtual20(U, U) override { return {}; }

    U context_41343b20(U target) override {
        check(target == 3, "reader target");
        return context;
    }

    std::uint8_t predicate_413353e0(U token, U) override {
        check(token == context, "reader context");
        return 1;
    }

    U entity_413130e0(U) override { return 0xE0000; }

    void update_413fd8f0(U, U, U, U) override {}

    U owner_base() override { throw Failure{}; }

    std::uint8_t gate_41b71c70() override { throw Failure{}; }

    U selection_41348a60(U, U, U) override { throw Failure{}; }

    void collect_414c3840(U, V&, U, U) override { throw Failure{}; }

    void release_41da7be5(U, U) override { throw Failure{}; }

    void grow_insert_412f0f50(V&, U, U) override { throw Failure{}; }

    void append_41335240(V&, fc::TargetFeedbackWordSource) override { throw Failure{}; }

    void destroy_412a25c0(V&) override { throw Failure{}; }
};
} // namespace
