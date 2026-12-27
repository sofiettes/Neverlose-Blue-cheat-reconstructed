#include "fc/candidate_entry_state.hpp"
#include "fc/resolver.hpp"
#include "fc/resolver_trace.hpp"
#include "projection_output_cases.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cfenv>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <string>
#include <vector>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
using Frame = fc::CandidateCollectionCallFrame;
unsigned checks{};

U bits(float x) {
    return std::bit_cast<U>(x);
}

float number(U x) {
    return std::bit_cast<float>(x);
}

void check(bool x, const char* why) {
    ++checks;
    if (!x)
        throw std::runtime_error(why);
}

template <class F> void unsupported(F f, const char* why) {
    bool seen = false;
    try {
        f();
    } catch (const fc::UnsupportedCandidateEntryStatePath&) {
        seen = true;
    }
    check(seen, why);
}

struct Failure {};

struct Case final : fc::CandidateStorageEffects,
                    fc::CandidateEntryCollectionEffects,
                    fc::CandidateEntryStateEffects {
    static constexpr U actor = 0x100000, other = 0x110000, out = 0x200000, local_cell = 0x300000,
                       timing = 0x400000, matrices = 0x500000, state = 0x600000, peb = 0x700000,
                       engine = 0x800000, table = 0x810000, metadata_outer = 0xA00000, model = 0xA10000,
                       masks = 0xA20000;
    std::map<U, std::vector<std::uint8_t>> regions;
    std::map<U, U> operands;
    std::vector<std::string> events;
    std::vector<std::array<U, 3>> virtuals;
    std::vector<std::array<U, 3>> frame_calls;
    std::vector<std::array<U, 4>> format_calls;
    std::vector<std::pair<char, double>> trig_calls;
    U epoch{}, index{}, convar_result{};
    std::uint8_t engine_result{1};
    unsigned epochs{}, peb_reads{}, engine_calls{}, index_calls{}, convar_calls{};
    std::function<void(U)> on_operand;
    std::function<void()> on_engine, on_index, on_trig, on_format, on_epoch;

    Case() {
        map(0x42230000u, 0x300000u);
        map(actor, 0x400);
        map(other, 0x400);
        map(out, 0x40, 0xA6);
        map(local_cell, 4);
        map(timing, 0x100);
        map(matrices, 0x4000);
        map(state, 0x40, 0xB5);
        map(peb, 0x1000);
        map(engine, 4);
        map(table, 0x200);
        map(0x820000u, 0x100);
        map(0x9000000u, 0x20000, 0xC7);
        map(metadata_outer, 0x100);
        map(model, 0x400);
        map(masks, 0x400);
        put(0x42518540u, 7);
        put(0x4223CA04u, timing);
        put(timing + 0x10, bits(2));
        put(timing + 0x20, bits(0.015625f));
        put(0x424F6398u, 0x100);
        putb(actor + 0x100, 0xFF);
        putb(other + 0x100, 0xFE);
        put(0x424B03D0u, 0x104);
        put(actor + 0x10C, bits(3));
        put(other + 0x10C, bits(30));
        put(0x42500658u, 0x110);
        put(actor + 0x110, bits(4));
        put(other + 0x110, bits(40));
        put(0x425008D0u, 0x114);
        put(actor + 0x114, bits(5));
        put(other + 0x114, bits(50));
        put(0x424F4B24u, 0x120);
        xyz(actor + 0x120, 6, 7, 8);
        xyz(other + 0x120, 60, 70, 80);
        put(0x425006E8u, 0x130);
        put(actor + 0x14C, bits(9));
        put(other + 0x14C, bits(90));
        put(0x42500650u, 0x150);
        xyz(actor + 0x150, 10, 11, 12);
        xyz(other + 0x150, 100, 110, 120);
        put(0x424FDD7Cu, 0x160);
        xyz(actor + 0x160, 13, 14, 15);
        xyz(other + 0x160, 130, 140, 150);
        put(0x42506C8Cu, 0x170);
        put(0x424AFD68u, local_cell);
        put(peb + 0xA8, 0x20);
        put(engine, table);
        put(table + 0x174, 0x12345678u);
        put(actor + 8, 0x820000u);
        put(other + 8, 0x820000u);
        put(0x820028u, 0xABCDEF12u);
        operands.emplace(0x41B664BCu, engine);
        operands.emplace(0x41B6DBE5u, 0xD00001u);
        operands.emplace(0x41B6DC3Du, 0xD00001u);
    }

    void map(U token, U count, std::uint8_t seed = 0) {
        regions.emplace(token, std::vector<std::uint8_t>(count, seed));
    }

    std::span<std::uint8_t> bind_bytes(U token, U count) override {
        auto it = regions.upper_bound(token);
        if (it == regions.begin())
            throw fc::UnsupportedCandidateEntryStatePath("missing fixture bytes");
        --it;
        const U delta = token - it->first;
        if (delta > it->second.size() || count > it->second.size() - delta)
            throw fc::UnsupportedCandidateEntryStatePath("missing fixture bytes");
        return {it->second.data() + delta, count};
    }

    U get(U token) {
        U value;
        const auto b = bind_bytes(token, 4);
        std::memcpy(&value, b.data(), 4);
        return value;
    }

    void put(U token, U value) {
        const auto b = bind_bytes(token, 4);
        std::memcpy(b.data(), &value, 4);
    }

    std::uint8_t getb(U token) { return bind_bytes(token, 1)[0]; }

    void putb(U token, std::uint8_t value) { bind_bytes(token, 1)[0] = value; }

    void xyz(U token, float x, float y, float z) {
        put(token, bits(x));
        put(token + 4, bits(y));
        put(token + 8, bits(z));
    }

    void matrix(U index_value, float x, float y, float z) {
        const U p = matrices + index_value * 48u;
        const auto b = bind_bytes(p, 48);
        std::fill(b.begin(), b.end(), std::uint8_t{0});
        put(p, bits(1));
        put(p + 0x14, bits(1));
        put(p + 0x28, bits(1));
        put(p + 0xC, bits(x));
        put(p + 0x1C, bits(y));
        put(p + 0x2C, bits(z));
    }

    std::vector<std::uint8_t> snapshot(U token, U count) {
        const auto b = bind_bytes(token, count);
        return {b.begin(), b.end()};
    }

    U allocate_41da7b7c(U) override { throw Failure{}; }

    void copy_4200c9a0(U, U, U) override { throw Failure{}; }

    void dispose_41da7be5(U, U) override { throw Failure{}; }

    void dispose_aligned_41da7bf3(U, U, U) override { throw Failure{}; }

    Frame frame_for_call(U callee, U site, U parent) override {
        frame_calls.push_back({callee, site, parent});
        if (callee == 0x41574070u)
            return {parent - 0x9Cu, 0};
        if (callee == 0x107E7560u) {
            const U argument_base = parent - 0x14u;
            const U bp = (argument_base - 8u) & ~15u;
            return {bp - 0x50u, bp};
        }
        if (callee == 0x107E7780u) {
            const U argument_base = parent - 0x1Cu;
            const U bp = (argument_base - 8u) & ~15u;
            return {bp - 0xD0u, bp};
        }
        if (callee == 0x107E73A0u) {
            const U bp = parent - 0x10u;
            return {bp, bp};
        }
        throw fc::UnsupportedCandidateEntryStatePath("unknown actual frame site");
    }

    U thread_epoch(U tls) override {
        check(tls == 7, "actual TLS input index");
        ++epochs;
        const U saved = epoch;
        if (on_epoch)
            on_epoch();
        return saved;
    }

    U peb_object() override {
        ++peb_reads;
        return peb;
    }

    U actor_index_virtual28(U) override { throw Failure{}; }

    U integer_virtual34(U) override { throw Failure{}; }

    U float_virtual30_return_bits(U) override { throw Failure{}; }

    U context_41343b20(U) override { throw Failure{}; }

    U history_index_413341e0(U, U) override { throw Failure{}; }

    U history_4135f0e0(U, U) override { throw Failure{}; }

    U fallback_414f2d80_eax() override { throw Failure{}; }

    void format_41bc0660(U a, U b, U c, U d) override {
        format_calls.push_back({a, b, c, d});
        events.emplace_back("format");
        if (on_format)
            on_format();
    }

    void fill_4200cf20(U, std::uint8_t, U) override { throw Failure{}; }

    U instruction_operand_word(U cell) override {
        events.emplace_back("operand");
        if (on_operand)
            on_operand(cell);
        const auto found = operands.find(cell);
        if (found == operands.end())
            throw fc::UnsupportedCandidateEntryStatePath("missing actual wrapper operand");
        return found->second;
    }

    U actor_index_virtual28_from_target(U receiver, U vtable, U target) override {
        ++index_calls;
        virtuals.push_back({receiver, vtable, target});
        events.emplace_back("index");
        const U saved = index;
        if (on_index)
            on_index();
        return saved;
    }

    U convar_integer_virtual34_from_target(U receiver, U vtable, U target) override {
        ++convar_calls;
        virtuals.push_back({receiver, vtable, target});
        events.emplace_back("convar");
        return convar_result;
    }

    std::uint8_t engine_virtual174_al_from_target(U receiver, U vtable, U target) override {
        ++engine_calls;
        virtuals.push_back({receiver, vtable, target});
        events.emplace_back("engine");
        const auto saved = engine_result;
        if (on_engine)
            on_engine();
        return saved;
    }

    U sin_420338d0_binary32(double angle) override {
        trig_calls.emplace_back('s', angle);
        if (on_trig)
            on_trig();
        return bits(static_cast<float>(std::sin(angle)));
    }

    U cos_42030390_binary32(double angle) override {
        trig_calls.emplace_back('c', angle);
        if (on_trig)
            on_trig();
        return bits(static_cast<float>(std::cos(angle)));
    }

    Frame state_frame() const { return {0x9001000u, 0x90010C0u}; }

    Frame process_frame() const { return {0x9001000u, 0x9001150u}; }

    U construct(U raw_option = 1, U time = 0x3F800000u) {
        return fc::construct_candidate_entry_state_ordinary(out, actor, time, raw_option, state_frame(),
                                                            *this, *this, *this);
    }

    void process_inputs(U count = 3) {
        put(0x424F4AE8u, 0x180);
        put(actor + 0x180, metadata_outer);
        put(metadata_outer, model);
        put(metadata_outer + 0x30, masks);
        put(model + 0x9C, count);
        putb(0x424B34C8u, 1);
        put(0x424B34CCu, 0);
        put(0x424B34D4u, 0);
        put(0x424B34D8u, 1);
        const auto bytes = bind_bytes(state, 0x30);
        std::fill(bytes.begin(), bytes.end(), std::uint8_t{0});
        put(state + 4, bits(1));
        for (U i = 0; i < 256; ++i) {
            matrix(i, 0, 0, float(10 + i * 10));
            put(masks + i * 4u, 0x7FF00u);
        }
    }

    U process(U mask = 0x7FF00u) {
        return fc::process_candidate_entry_matrices_return_bits_ordinary(
            actor, matrices, mask, state, process_frame(), *this, *this, *this);
    }
};

void state_fields_and_baseline() {
    Case c;
    check(c.construct() == Case::out, "state constructor EAX output");
    check(c.getb(Case::out) == 1 && c.getb(Case::out + 1) == 0xA6 && c.getb(Case::out + 2) == 0xA6 &&
              c.getb(Case::out + 3) == 0xA6,
          "state byte mask and retained padding");
    const std::array<float, 11> expected{1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    for (U i = 0; i < expected.size(); ++i)
        check(c.get(Case::out + 4 + i * 4u) == bits(expected[i]), "state field provenance");
    check(c.epochs == 5 && c.peb_reads == 0 && c.engine_calls == 0 && c.events.empty(),
          "nonlocal state path leaves unneeded bindings lazy");
    Case raw;
    raw.construct(0x12340000u, bits(99));
    check(raw.get(Case::out + 4) == bits(2), "only option lowbyte selects native time");
    raw.construct(0xAABBCC02u, 0x7FC12345u);
    check(raw.get(Case::out + 4) == 0x7FC12345u, "raw nonzero option keeps supplied NaN bits");
    Case engine;
    engine.put(Case::local_cell, Case::actor);
    engine.engine_result = 0;
    engine.construct();
    check(engine.get(Case::out + 0x24) == bits(13) && engine.get(Case::out + 0x2C) == bits(15),
          "actual engine AL0 selects alternate orientation property");
    check(engine.peb_reads == 1 && engine.engine_calls == 1 && engine.epochs == 6 &&
              engine.virtuals.back() == std::array<U, 3>{Case::engine, Case::table, 0x12345678u},
          "source-bound interface target and supplied spoof block");
    Case cached;
    cached.put(Case::local_cell, Case::actor);
    cached.on_engine = [&] { cached.put(cached.state_frame().frame_pointer + 8, Case::other); };
    cached.construct();
    check(cached.get(Case::out + 0x24) == bits(10),
          "actor register retained across actual engine call");
    Case missing;
    missing.put(Case::local_cell, Case::actor);
    missing.operands.clear();
    unsupported([&] { missing.construct(); }, "missing surviving interface operand fails at MOV");
    check(missing.get(Case::out + 0x20) == bits(9) && missing.get(Case::out + 0x24) == 0 &&
              missing.get(missing.state_frame().stack_base) == 0x20u && missing.engine_calls == 0,
          "missing operand retains earlier state/PEB-frame stores without captured-address fallback");
    Case prefix;
    const U alias = 0x425006F4u;
    unsupported(
        [&] {
            fc::construct_candidate_entry_state_ordinary(alias, Case::actor, bits(1), 1,
                                                         prefix.state_frame(), prefix, prefix, prefix);
        },
        "cached epoch sees second property guard after actual output alias store");
    check(prefix.get(alias + 8) == bits(3) && prefix.get(alias + 0xC) == 0 && prefix.epochs == 2,
          "property failure prefix and shared epoch reuse");
}

void analytic_matrix_corrections() {
    Case c;
    c.process_inputs();
    check(c.process() == 1, "ordinary matrix correction success raw EAX");
    for (U i = 0; i < 3; ++i)
        check(c.get(Case::matrices + i * 48u + 0x2C) == bits(float(10 + i * 10) - 14),
              "literal vertical correction subtracts14");
    check(c.trig_calls.size() == 6 && c.index_calls == 1 && c.engine_calls == 0 &&
              c.events == std::vector<std::string>({"index"}),
          "real angle/processing dependency calls only");
    Case masked;
    masked.process_inputs();
    masked.put(Case::masks + 4, 0);
    const auto untouched = masked.snapshot(Case::matrices + 48, 48);
    masked.process();
    check(masked.snapshot(Case::matrices + 48, 48) == untouched &&
              masked.get(Case::matrices + 0x2C) == bits(-4),
          "live matrix mask skips exact record");
    Case edge;
    edge.process_inputs();
    edge.put(Case::matrices + 0x2C, bits(26));
    const auto original = edge.snapshot(Case::matrices, 144);
    check(edge.process() == 0 && edge.snapshot(Case::matrices, 144) == original,
          "squared correction900 boundary rejects before output writes");
    Case large;
    large.process_inputs(129);
    large.process();
    check(large.get(Case::matrices + 128u * 48u + 0x2C) == bits(1276),
          "nonflagged129th matrix is ordinary, no invented global128 bound");
    Case terminal;
    terminal.process_inputs(129);
    terminal.putb(Case::state, 1);
    unsupported([&] { terminal.process(); }, "flagged selected128-bit index terminal");
    check(terminal.get(Case::matrices + 127u * 48u + 0x2C) == bits(1266) &&
              terminal.get(Case::matrices + 128u * 48u + 0x2C) == bits(1290),
          "index terminal preserves128 earlier translations");
    Case skipped;
    skipped.process_inputs(129);
    skipped.putb(Case::state, 1);
    skipped.put(Case::masks + 128u * 4u, 0);
    check((skipped.process() & 0xFFu) == 1 &&
              skipped.get(Case::matrices + 128u * 48u + 0x2C) == bits(1290),
          "masked128th index never consumes bank terminal");
    Case interpolation;
    interpolation.process_inputs();
    interpolation.putb(Case::state, 1);
    interpolation.put(0x424B34D4u, 1);
    interpolation.put(0x424B34D8u, 2);
    interpolation.put(0x424B34E0u, 7);
    interpolation.process();
    check(interpolation.get(Case::matrices + 0x2C) == bits(-4) &&
              interpolation.get(Case::matrices + 48 + 0x2C) == bits(6) &&
              interpolation.get(Case::matrices + 96 + 0x2C) == 0x41C33333u,
          "flag-bank native interpolation and binary32 rounding golden");
}

void weighted_height_boundaries() {
    // Same inputs as the independent resolver preparation fixture.
    Case rounded;
    rounded.process_inputs(4);
    rounded.putb(Case::state, 1);
    rounded.put(Case::state + 0x20, bits(70));
    rounded.put(0x424B34D4u, 2);
    rounded.put(0x424B34D8u, 3);
    rounded.put(0x424B34E0u, 2);
    rounded.matrix(0, 0, 0, 67);
    rounded.matrix(1, 0, 0, 10);
    rounded.matrix(2, 0, 0, 0);
    rounded.matrix(3, 0, 0, 0);
    check(rounded.process() == 1, "weighted correction reaches the return");
    check(rounded.get(Case::matrices + 0x2C) == bits(66), "one unit of full vertical correction");
    check(rounded.get(Case::matrices + 48 + 0x2C) == 0x411DD9CBu,
          "weight uses the rounded reciprocal of 67");

    Case equal;
    equal.process_inputs(7);
    equal.putb(Case::state, 1);
    equal.put(Case::state + 0x20, bits(72));
    equal.put(0x424B34D4u, 2);
    equal.put(0x424B34D8u, 3);
    equal.put(0x424B34E0u, 0x70);
    equal.matrix(0, 0, 0, 70);
    equal.matrix(2, 0, 0, 70);
    equal.matrix(3, 0, 0, 72);
    for (U i = 4; i < 7; ++i)
        equal.matrix(i, 0, 0, float(67 + i));
    check(equal.process() == 1, "equal head and lower ankle reach the comparison");
    check(equal.get(Case::matrices + 4 * 48 + 0x2C) == bits(71),
          "below the step leaves the original height");
    check(equal.get(Case::matrices + 5 * 48 + 0x2C) == bits(70),
          "exactly at the step takes full weight");
    check(equal.get(Case::matrices + 6 * 48 + 0x2C) == bits(71), "above the step takes full weight");
}

void origin_matrix_corrections() {
    // The origin caller at 414C9823 supplies 100h. Zero angles give the
    // second angle vector (0,-1,0), isolating the projection in Y.
    constexpr U mask = 0x100u;
    for (float sign : {-1.0f, 1.0f}) {
        Case c;
        c.process_inputs();
        c.put(Case::state + 0x20, bits(4));
        c.matrix(0, 0, sign * 5, 0);
        c.put(Case::masks, mask);
        c.put(Case::masks + 4, 0x200u);
        const auto untouched = c.snapshot(Case::matrices + 48, 48);
        check(c.process(mask) == 1, "origin projection reaches matrix processing");
        const U expected = sign < 0 ? 0xC03FFFFFu : 0x403FFFFFu;
        check(c.get(Case::matrices + 0x1C) == expected,
              "signed projection includes the denominator epsilon");
        check(c.get(Case::matrices + 0x2C) == 0, "pure Y projection leaves height at zero");
        check(c.snapshot(Case::matrices + 48, 48) == untouched,
              "bit nine alone does not match the origin mask");
    }
    Case horizontal;
    horizontal.process_inputs();
    horizontal.put(Case::state + 0x20, bits(4));
    horizontal.matrix(0, 16, 0, 0);
    horizontal.process(mask);
    check(horizontal.get(Case::matrices + 0xC) == bits(11),
          "horizontal radius is limited independently of projection");
    Case vertical;
    vertical.process_inputs();
    vertical.put(Case::state + 4, bits(0.125f));
    vertical.put(Case::state + 0xC, bits(8));
    vertical.put(Case::state + 0x20, bits(16));
    vertical.put(Case::masks, 0x200u);
    vertical.put(Case::masks + 4, mask);
    // The reference is still read from row zero. H=8+(16-8)*0.625=13.
    // Its ten-unit input gives delta 10-(13-4)=1 for each selected row.
    vertical.process(mask);
    check(vertical.get(Case::matrices + 0x2C) == bits(10),
          "unselected reference translation is retained");
    check(vertical.get(Case::matrices + 48 + 0x2C) == bits(19),
          "selected height uses the interpolated reference");
    Case small;
    small.process_inputs();
    small.put(Case::state + 0x20, bits(4));
    small.matrix(0, 0, 0, 0.001f);
    const auto original = small.snapshot(Case::matrices, 144);
    check(small.process(mask) == 0 && small.snapshot(Case::matrices, 144) == original,
          "the exact component tolerance returns before correction");
}

// The choice path joins at 4134F37A even on a hit. Follow it through
// 4134F75C with one stable matrix destination. Stop before the two observers.
void resolver_correction_after_choice() {
    constexpr std::array<float, 3> origin{0, 0, 2}, record_origin{0, 0, 1};
    constexpr U bank = 0x4570u, count = 3, bytes = count * 48u;
    for (const bool select_reference : {false, true}) {
        Case c;
        c.process_inputs(count);
        c.putb(Case::actor + 0x100, 0xFE); // ordinary subtraction, no weighted rows
        c.put(Case::actor + 0x114, bits(0));
        c.put(Case::actor + 0x14C, bits(11));
        c.put(Case::timing + 0x24, bits(0.5f));
        const std::array<U, count> flags{select_reference ? 0x100u : 0x80u, 0x40000u, 0x80000u};
        for (U i = 0; i < count; ++i)
            c.put(Case::masks + 4 * i, flags[i]);
        std::vector<std::byte> owner(0x8D70);
        auto output = std::as_writable_bytes(c.bind_bytes(Case::matrices, bytes));
        std::copy(output.begin(), output.end(), owner.begin() + bank);
        const auto initial = owner;
        std::fill(output.begin(), output.end(), std::byte{0xCC});
        const auto correct = [&](U compact, bool copied, float before, float after, bool moved) {
            const auto prior = c.snapshot(Case::matrices, bytes);
            const auto slot = fc::apply_resolver_choice_ordinary({2, compact}, owner, origin,
                                                                 record_origin, flags, output);
            check(copied ? slot == 2u : !slot,
                  "choice stage selected the wrong bank or repeated a copy");
            if (!copied)
                check(c.snapshot(Case::matrices, bytes) == prior,
                      "hit changed output before correction");
            check(c.get(Case::matrices + 48 + 0x2C) == bits(before),
                  "unexpected row before second correction");
            const float interval = number(c.get(Case::timing + 0x20));
            const float time = interval * number(c.get(Case::timing + 0x24)) + (1.0f - interval);
            const auto state = fc::construct_candidate_entry_state_ordinary(
                Case::state, Case::actor, bits(time), 0xA6A6A601u, c.state_frame(), c, c, c);
            check(state == Case::state && c.get(state + 4) == bits(0.9921875f) &&
                      c.get(state + 0x20) == bits(11),
                  "supplied time or actor height lost");
            check(c.get(state + 0x14) == bits(6) && c.get(state + 0x24) == bits(10),
                  "missing constructor triples");
            // Frame +54 and +44 are state +24 and +14 respectively.
            c.xyz(state + 0x24, 0, 0, 0);
            c.xyz(state + 0x14, origin[0], origin[1], origin[2]);
            const auto key = owner;
            const auto changed = c.process(0x7FF00u);
            check((changed & 0xFFu) == (moved ? 1u : 0u), "unexpected processor result after choice");
            check(key == owner && std::equal(initial.begin() + bank, initial.begin() + bank + bytes,
                                             owner.begin() + bank),
                  "second correction reached owner state or source matrices");
            const float expected[]{select_reference ? 9.0f : 10.0f, after, 30.0f};
            for (U row = 0; row < count; ++row)
                for (U col = 0; col < 12; ++col) {
                    const float value = col == 11 ? expected[row] : (col % 5 == 0 ? 1.0f : 0.0f);
                    check(c.get(Case::matrices + 48 * row + 4 * col) == bits(value),
                          "wrong corrected cell after choice");
                }
        };
        // Height limit = 2+11-4 = 9. A selected reference reaches the
        // limit on the first pass. An excluded one stays at 10.
        correct(0, true, 21, select_reference ? 19.0f : 20.0f, true);
        correct(0, false, select_reference ? 19.0f : 20.0f, 19, !select_reference);
        correct(0, false, 19, select_reference ? 19.0f : 18.0f, !select_reference);
        correct(0x101, true, 21, select_reference ? 19.0f : 20.0f, true);
    }
}

void projection_output_rows() {
    for (const auto& row : projection_output::examples) {
        Case c;
        c.process_inputs(4);
        c.put(0x424B34D4u, 2);
        c.put(0x424B34D8u, 3);
        c.put(Case::state + 8, bits(row.eye[2]));
        c.xyz(Case::state + 0x14, row.eye[0], row.eye[1], 0);
        c.put(Case::state + 0x20, bits(row.height));
        c.xyz(Case::state + 0x24, row.angles[0], row.angles[1], row.angles[2]);
        c.matrix(0, row.reference[0], row.reference[1], row.reference[2]);
        for (U i = 0; i < 4; ++i)
            c.put(Case::masks + 4 * i, i == 1 ? 0x100u : 0x80u);
        auto expected = c.snapshot(Case::matrices, 4 * 48);
        for (U i = 0; i < 3; ++i)
            std::memcpy(expected.data() + 48 + 12 + 16 * i, &row.expected[i], sizeof(U));
        check(c.process() == static_cast<U>(row.admitted),
              "projection acceptance through both distance checks");
        check(c.snapshot(Case::matrices, 4 * 48) == expected,
              "projection affects only the selected translation");
    }
}

void projection_basis_from_angles() {
    using Triple = std::array<float, 3>;
    const Frame frame{0x9001004u, 0};
    // The local client matrix stores left in column one. Compare right
    // numerically, since negating an exact cancellation can change zero's sign.
    const auto compare = [&](Triple degrees) {
        Case c;
        c.xyz(Case::actor + c.get(0x42500650u), degrees[0], degrees[1], degrees[2]);
        const U input = c.construct() + 0x24;
        check(c.get(input + 8) == bits(degrees[2]), "ordinary state retains the supplied roll");
        fc::candidate_entry_angle_vectors_ordinary(input, Case::state, Case::state + 0x10,
                                                   Case::state + 0x20, frame, c, c);
        std::vector<std::pair<char, double>> expected;
        for (float angle : degrees) {
            const float radians = angle * number(0x3C8EFA35u);
            expected.emplace_back('s', radians);
            expected.emplace_back('c', radians);
        }
        check(c.trig_calls == expected,
              "pitch, yaw and roll reach each core callback as widened binary32");
        const auto matrix = fc::resolver_client_angle_matrix_ordinary(degrees);
        Triple right{}, from_matrix{};
        for (U i = 0; i < 3; ++i) {
            right[i] = number(c.get(Case::state + 0x10 + 4 * i));
            from_matrix[i] = -matrix[i][1];
            check(number(c.get(Case::state + 4 * i)) == matrix[i][0], "forward column");
            check(right[i] == from_matrix[i], "negated left column");
            check(number(c.get(Case::state + 0x20 + 4 * i)) == matrix[i][2], "up column");
        }
        return std::pair{right, from_matrix};
    };
    const auto zero = compare({0, 0, 0});
    check(bits(zero.first[0]) == 0 && bits(zero.second[0]) == 0x80000000u,
          "negating the zero-angle matrix column changes the X zero sign");
    compare({20, -35, 15});
    compare({90, 45, -30});
    const auto cutoff = [&](Triple degrees, Triple point, Triple origin, std::array<U, 3> axis,
                            U core_word, U client_word) {
        const auto [a, b] = compare(degrees);
        for (U i = 0; i < 3; ++i)
            check(bits(a[i]) == axis[i] && bits(b[i]) == axis[i], "shared nonzero right component");
        const float core = ((point[2] * a[2] + point[0] * a[0]) + point[1] * a[1]) -
                           ((origin[2] * a[2] + origin[1] * a[1]) + origin[0] * a[0]);
        const float client = ((point[0] * b[0] + point[1] * b[1]) + point[2] * b[2]) -
                             ((origin[1] * b[1] + origin[0] * b[0]) + origin[2] * b[2]);
        check(bits(core) == core_word && bits(client) == client_word,
              "projection order at three units");
        check((std::abs(core) > 3.0f) != (std::abs(client) > 3.0f),
              "strict projection outcomes differ");
    };
    const Triple vertical{0, 0, 64};
    const std::array<U, 3> symmetric{0x3F1CC470u, 0xBF1CC470u, 0xBF000000u};
    cutoff({0, 45, 30}, {-6, -6, 58}, vertical, symmetric, 0x40400008u, 0x40400000u);
    cutoff({5, 14, 5}, {-9, -5, 61}, vertical, {0x3E6F3CECu, 0xBF77EBC2u, 0xBDB1D0D3u}, 0x40400000u,
           0x40400001u);
    cutoff({0, 45, 30}, vertical, {6, 6, 58}, symmetric, 0xC0400008u, 0xC0400000u);
}

void angle_vectors_and_captured_targets() {
    Case c;
    c.xyz(Case::actor + 0x200, 0, 0, 0);
    const Frame frame{0x9001004u, 0};
    fc::candidate_entry_angle_vectors_ordinary(Case::actor + 0x200, Case::out, Case::out + 0x10,
                                               Case::out + 0x20, frame, c, c);
    const std::array<float, 9> expected{1, 0, 0, 0, -1, 0, 0, 0, 1};
    for (U output = 0; output < 3; ++output)
        for (U lane = 0; lane < 3; ++lane)
            check(number(c.get(Case::out + output * 0x10u + lane * 4u)) == expected[output * 3u + lane],
                  "zero-angle analytic three-vector basis");
    check(c.get(Case::out + 8) == 0x80000000u && c.trig_calls.size() == 6,
          "angle basis literal negative zero and actual six CRT calls");
    Case live;
    live.xyz(Case::actor + 0x200, 0, 0, 0);
    live.on_trig = [&] {
        if (live.trig_calls.size() == 1) {
            live.put(Case::actor + 0x204, bits(90));
            live.put(frame.stack_base + 0x90, Case::other);
        }
    };
    const auto retained = live.snapshot(Case::other, 12);
    fc::candidate_entry_angle_vectors_ordinary(Case::actor + 0x200, Case::out, Case::out + 0x10,
                                               Case::out + 0x20, frame, live, live);
    const float rounded_radians = 90.0f * number(0x3C8EFA35u);
    check(live.trig_calls[2].second == double(rounded_radians),
          "later angle pointee read and binary32 multiply precede CRT widening");
    check(std::abs(number(live.get(Case::out + 4)) - 1.0f) < 0.000001f &&
              live.snapshot(Case::other, 12) == retained,
          "cached output pointer remains original after actual CRT changes argument cell");
    Case target;
    target.process_inputs();
    const auto pf = target.process_frame();
    target.put(0x424F4AE8u, 0);
    target.put(Case::actor + 8, pf.stack_base + 0x110u);
    target.on_format = [&] {
        target.put(0x424F4AE8u, 0x180);
        target.put(pf.stack_base + 0x138, 0x11223344u);
    };
    target.on_index = [&] {
        check(target.get(pf.stack_base + 0x138) == 0xFFFFFFFFu,
              "native store really changed loaded target cell before call");
    };
    target.process();
    check(target.virtuals.front() ==
              std::array<U, 3>{Case::actor + 8, pf.stack_base + 0x110u, 0x11223344u},
          "actual index call retains target loaded before frame store");
}

float distance(Case& c, U a, U b) {
    const double dx = double(number(c.get(Case::matrices + a * 48u + 0xC))) -
                      number(c.get(Case::matrices + b * 48u + 0xC));
    const double dy = double(number(c.get(Case::matrices + a * 48u + 0x1C))) -
                      number(c.get(Case::matrices + b * 48u + 0x1C));
    const double dz = double(number(c.get(Case::matrices + a * 48u + 0x2C))) -
                      number(c.get(Case::matrices + b * 48u + 0x2C));
    return static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz));
}

fc::CandidateEntryClientFrame standalone_client_frame() {
    return {{0x9000FB0u, 0x9001000u}, 0x9001008u};
}

void client_chain_math() {
    Case c;
    c.matrix(0, 0, 0, 0);
    c.matrix(1, 1, 1, 0);
    c.matrix(2, 2, 0, 0);
    c.xyz(Case::actor + 0x200, 1, 0, 0);
    const auto result = fc::adjust_candidate_entry_chain_return_bits_ordinary(
        0, 1, 2, Case::actor + 0x200, Case::matrices, standalone_client_frame(), c, c);
    check((result & 0xFFu) == 1,
          "actual full client chain solver succeeds for bent equal-length chain");
    check(std::abs(distance(c, 0, 1) - std::sqrt(2.0f)) < 0.0005f &&
              std::abs(distance(c, 1, 2) - std::sqrt(2.0f)) < 0.0005f,
          "independent analytic chain segment lengths retained");
    check(c.get(Case::matrices + 96 + 0xC) == bits(1) && c.get(Case::matrices + 96 + 0x1C) == bits(0) &&
              c.get(Case::matrices + 96 + 0x2C) == bits(0),
          "actual solver places terminal matrix at target");
    check(c.get(Case::matrices + 0xC) == bits(0) && c.get(Case::matrices + 0x1C) == bits(0) &&
              c.get(Case::matrices + 0x2C) == bits(0),
          "root matrix translation retained by chain basis update");
    for (U bone = 0; bone < 2; ++bone) {
        std::array<std::array<double, 3>, 3> columns{};
        for (U col = 0; col < 3; ++col)
            for (U row = 0; row < 3; ++row)
                columns[col][row] = number(c.get(Case::matrices + bone * 48u + row * 16u + col * 4u));
        for (U col = 0; col < 3; ++col) {
            double square = 0;
            for (const auto value : columns[col])
                square += value * value;
            check(std::abs(square - 1) < 0.001, "client corrected basis has unit columns");
        }
        for (U a = 0; a < 3; ++a)
            for (U b = a + 1; b < 3; ++b) {
                double dot = 0;
                for (U n = 0; n < 3; ++n)
                    dot += columns[a][n] * columns[b][n];
                check(std::abs(dot) < 0.001, "client corrected basis has orthogonal columns");
            }
    }
    check(c.trig_calls.empty() && c.virtuals.empty() && c.events.empty(),
          "complete client arithmetic needs no fabricated runtime math result");
    Case zero;
    zero.matrix(0, 0, 0, 0);
    zero.matrix(1, 0, 0, 0);
    zero.matrix(2, 2, 0, 0);
    zero.xyz(Case::actor + 0x200, 1, 0, 0);
    const auto before = zero.snapshot(Case::matrices, 144);
    check((fc::adjust_candidate_entry_chain_return_bits_ordinary(
               0, 1, 2, Case::actor + 0x200, Case::matrices, standalone_client_frame(), zero, zero) &
           0xFFu) == 0 &&
              zero.snapshot(Case::matrices, 144) == before,
          "zero-length client miss retains every matrix byte");
    Case straight;
    straight.matrix(0, 0, 0, 0);
    straight.matrix(1, 1, 0, 0);
    straight.matrix(2, 2, 0, 0);
    straight.xyz(Case::actor + 0x200, 1, 0, 0);
    const auto unchanged = straight.snapshot(Case::matrices, 144);
    check((fc::adjust_candidate_entry_chain_return_bits_ordinary(
               0, 1, 2, Case::actor + 0x200, Case::matrices, standalone_client_frame(), straight,
               straight) &
           0xFFu) == 0 &&
              straight.snapshot(Case::matrices, 144) == unchanged,
          "literal binary64 near-straight threshold rejects before writes");
    Case alias;
    alias.matrix(0, 0, 0, 0);
    alias.matrix(1, 1, 1, 0);
    alias.matrix(2, 2, 0, 0);
    check((fc::adjust_candidate_entry_chain_return_bits_ordinary(
               0, 1, 2, Case::matrices + 0xC, Case::matrices, standalone_client_frame(), alias, alias) &
           0xFFu) == 1,
          "client target aliases matrix basis bytes");
    check(alias.get(Case::matrices + 96 + 0xC) == bits(0) &&
              alias.get(Case::matrices + 96 + 0x1C) == bits(0) &&
              alias.get(Case::matrices + 96 + 0x2C) == bits(1),
          "client uses captured target before overlapping basis updates");
}

void state_diagnostics_and_failure_prefixes() {
    const std::array<std::array<U, 2>, 3> fields{
        {{0x42500658u, 0x110}, {0x425008D0u, 0x114}, {0x425006E8u, 0x130}}};
    for (const auto& field : fields) {
        Case c;
        c.put(field[0], 0);
        c.on_format = [&] {
            c.put(field[0], field[1]);
            c.put(c.state_frame().frame_pointer + 8, Case::other);
        };
        c.construct();
        check(c.format_calls.size() == 1, "actual state diagnostic path consumed once");
        check(c.get(Case::out + 0xC) == bits(4) && c.get(Case::out + 0x10) == bits(5) &&
                  c.get(Case::out + 0x20) == bits(9) && c.get(Case::out + 0x24) == bits(10),
              "diagnostic retains actor read before actual formatter mutation");
        const auto format = c.bind_bytes(c.format_calls[0][0], 16);
        check(std::string(reinterpret_cast<const char*>(format.data())) == "%s %s %s is 0\n",
              "actual diagnostic decoded format text");
    }
    Case alternative;
    alternative.put(Case::local_cell, Case::actor);
    alternative.engine_result = 0;
    alternative.put(0x424FDD7Cu, 0);
    alternative.on_engine = [&] {
        alternative.put(alternative.state_frame().frame_pointer + 8, Case::other);
    };
    alternative.on_format = [&] {
        alternative.put(0x424FDD7Cu, 0x160);
        alternative.put(alternative.state_frame().frame_pointer + 8, Case::actor);
    };
    alternative.construct();
    check(alternative.format_calls.size() == 1 && alternative.get(Case::out + 0x24) == bits(130) &&
              alternative.get(Case::out + 0x2C) == bits(150),
          "alternative diagnostic reloads actor before formatter and retains it afterward");
    Case failed;
    failed.put(0x42500658u, 0);
    failed.on_format = [] { throw Failure{}; };
    bool threw = false;
    try {
        failed.construct();
    } catch (const Failure&) {
        threw = true;
    }
    check(threw && failed.getb(Case::out) == 1 && failed.get(Case::out + 4) == bits(1) &&
              failed.get(Case::out + 8) == bits(3) && failed.get(Case::out + 0xC) == 0,
          "actual diagnostic failure retains exact constructor prefix");
    Case invalid;
    invalid.process_inputs();
    invalid.index = 65;
    const auto before = invalid.snapshot(Case::matrices, 144);
    unsupported([&] { invalid.process(); }, "actual index65 takes opaque successor");
    check(invalid.index_calls == 1 && invalid.trig_calls.empty() &&
              invalid.snapshot(Case::matrices, 144) == before &&
              invalid.get(invalid.process_frame().stack_base + 0x138) == 0xFFFFFFFFu,
          "index failure retains pre-call frame store without matrix writes");
    for (U count : {0u, 0xFFFFFFFFu, 0x80000000u}) {
        Case c;
        c.process_inputs(count);
        const auto original = c.snapshot(Case::matrices, 144);
        check((c.process() & 0xFFu) == 1 && c.snapshot(Case::matrices, 144) == original,
              "signed nonpositive matrix count takes ordinary no-loop success");
    }
    Case excessive;
    excessive.process_inputs(257);
    const auto original = excessive.snapshot(Case::matrices, 144);
    unsupported([&] { excessive.process(); }, "signed count257 opaque boundary");
    check(excessive.snapshot(Case::matrices, 144) == original, "count boundary precedes matrix writes");
    Case suppressed;
    suppressed.put(0x42508430u, Case::engine);
    suppressed.put(Case::table + 0x34, 0xAABBCCDDu);
    suppressed.convar_result = 0xFF000000u;
    const auto retained = suppressed.snapshot(Case::matrices, 144);
    check(suppressed.process() == 0 &&
              suppressed.virtuals.front() == std::array<U, 3>{Case::engine, Case::table, 0xAABBCCDDu} &&
              suppressed.epochs == 0 && suppressed.index_calls == 0 &&
              suppressed.snapshot(Case::matrices, 144) == retained,
          "full nonzero convar EAX suppresses before metadata and matrix access");
}

void real_processor_client_tail() {
    const auto setup = [](Case& c) {
        c.process_inputs();
        c.matrix(0, 0, 0, 0);
        c.matrix(1, 1, 1, 0);
        c.matrix(2, 2, 0, 0);
        c.put(Case::state + 0x20, bits(3));
        c.putb(Case::state, 1);
        c.put(0x424B34D4u, 2);
        c.put(0x424B34D8u, 3);
        c.put(Case::model + 0x11C, 1);
        c.put(Case::model + 0x120, 0x200);
        c.put(Case::model + 0x20C, 0x40);
        c.put(Case::model + 0x240, 0);
        c.put(Case::model + 0x25C, 1);
        c.put(Case::model + 0x278, 2);
    };
    Case c;
    setup(c);
    check((c.process() & 0xFFu) == 1, "real processor/special-record/client solver tail succeeds");
    check(std::count_if(c.frame_calls.begin(), c.frame_calls.end(),
                        [](const auto& x) { return x[0] == 0x107E7560u; }) == 1 &&
              std::count_if(c.frame_calls.begin(), c.frame_calls.end(),
                            [](const auto& x) { return x[0] == 0x107E7780u; }) == 1,
          "processor directly calls actual matched client graph");
    check(c.get(Case::matrices + 0x2C) == bits(-1) && c.get(Case::matrices + 96 + 0xC) == bits(2) &&
              c.get(Case::matrices + 96 + 0x1C) == bits(0) &&
              c.get(Case::matrices + 96 + 0x2C) == bits(0),
          "processor translation and retained special target connect through actual client math");
    check(std::abs(distance(c, 0, 1) - std::sqrt(2.0f)) < 0.0005f &&
              std::abs(distance(c, 1, 2) - std::sqrt(3.0f)) < 0.0005f,
          "connected client solve preserves independently measured post-correction segment lengths");
    check(c.get(c.process_frame().stack_base + 0x40) == 0xD00001u,
          "surviving signature operand retained in native frame spill");
    check(c.get(c.process_frame().stack_base + 0x2C) == (Case::masks | 1u),
          "selected record flag keeps native mask-pointer high24 bits");
    Case second;
    setup(second);
    second.put(0x424B34D4u, 3);
    second.put(0x424B34D8u, 2);
    second.operands.erase(0x41B6DBE5u);
    check(second.process() == 0xA10201u,
          "second special record retains row-pointer high24 bits in final EAX");
    check(second.get(second.process_frame().stack_base + 0x8C) == (Case::masks | 1u) &&
              second.get(Case::matrices + 96 + 0xC) == bits(2) &&
              std::count_if(second.frame_calls.begin(), second.frame_calls.end(),
                            [](const auto& x) { return x[1] == 0x41B6DC7Cu; }) == 1,
          "second real client call uses its own surviving operand while first remains lazy");
    Case missing;
    setup(missing);
    missing.operands.erase(0x41B6DBE5u);
    unsupported([&] { missing.process(); },
                "missing actual client signature token fails at surviving MOV");
    check(missing.get(Case::matrices + 0x2C) == bits(-1) &&
              missing.get(Case::matrices + 48 + 0x2C) == bits(-1) &&
              missing.get(Case::matrices + 96 + 0x2C) == bits(0) &&
              std::none_of(missing.frame_calls.begin(), missing.frame_calls.end(),
                           [](const auto& x) { return x[0] == 0x107E7560u; }),
          "missing signature leaves preceding ordinary translations, no client success fallback");
}

void directional_angle_storage() {
    struct Storage final : fc::CandidateStorageEffects {
        Case& source;
        unsigned reads{}, writes{};

        explicit Storage(Case& value) : source(value) {}

        std::span<std::uint8_t> bind_bytes(U, U) override {
            throw std::runtime_error("angle source bypassed directional storage");
        }

        std::span<const std::uint8_t> read_bytes(U token, U count) override {
            ++reads;
            if (std::uint64_t(token) < std::uint64_t(Case::out) + 0x2Cu &&
                std::uint64_t(token) + count > Case::out)
                throw std::runtime_error("angle source read write-only output bytes");
            return source.bind_bytes(token, count);
        }

        void write_bytes(U token, std::span<const std::uint8_t> captured) override {
            const auto target = source.bind_bytes(token, static_cast<U>(captured.size()));
            std::memmove(target.data(), captured.data(), captured.size());
            ++writes;
        }

        U allocate_41da7b7c(U) override { throw std::runtime_error("unexpected angle allocator"); }

        void copy_4200c9a0(U, U, U) override { throw std::runtime_error("unexpected angle copy"); }

        void dispose_41da7be5(U, U) override { throw std::runtime_error("unexpected angle disposal"); }

        void dispose_aligned_41da7bf3(U, U, U) override {
            throw std::runtime_error("unexpected angle aligned disposal");
        }
    };

    const Frame frame{0x9001004u, 0};
    Case c;
    c.xyz(Case::actor + 0x200, 0, 0, 0);
    Storage storage(c);
    fc::candidate_entry_angle_vectors_ordinary(Case::actor + 0x200, Case::out, Case::out + 0x10,
                                               Case::out + 0x20, frame, storage, c);
    const std::array<float, 9> expected{1, 0, 0, 0, -1, 0, 0, 0, 1};
    for (U output = 0; output < 3; ++output)
        for (U lane = 0; lane < 3; ++lane)
            check(
                number(c.get(Case::out + output * 0x10u + lane * 4u)) == expected[output * 3u + lane],
                "directional source writes the analytic angle basis without reading unknown output bytes");
    check(storage.reads > 0 && storage.writes > 0 && c.trig_calls.size() == 6,
          "real angle policy uses directional storage across all six actual CRT calls");
    Case failed;
    failed.xyz(Case::actor + 0x200, 0, 0, 0);
    Storage partial(failed);
    failed.on_trig = [&] {
        if (failed.trig_calls.size() == 3)
            throw Failure{};
    };
    const auto original = failed.snapshot(Case::out, 0x30);
    bool caught = false;
    try {
        fc::candidate_entry_angle_vectors_ordinary(Case::actor + 0x200, Case::out, Case::out + 0x10,
                                                   Case::out + 0x20, frame, partial, failed);
    } catch (const Failure&) {
        caught = true;
    }
    check(
        caught && failed.trig_calls.size() == 3 && failed.snapshot(Case::out, 0x30) == original &&
            failed.get(frame.stack_base + 0x18) == bits(0) &&
            failed.get(frame.stack_base + 0x1C) == bits(1) &&
            failed.get(frame.stack_base + 8) == 0xC7C7C7C7u,
        "directional writes retain the two completed CRT results and leave unreached output after actual failure");
}

void analytic_client_grid() {
    const auto rotate = [](std::array<float, 3> v, U permutation) {
        std::array<float, 3> out{};
        for (U n = 0; n < 3; ++n)
            out[(n + permutation) % 3u] = v[n];
        return out;
    };
    for (U permutation = 0; permutation < 3; ++permutation)
        for (float scale : {0.25f, 1.0f, 4.0f})
            for (float reach : {1.0f, 1.5f}) {
                Case c;
                const std::array<float, 3> origin{3, -5, 7};
                const std::array<std::array<float, 3>, 3> points{{{0, 0, 0}, {1, 1, 0}, {2, 0, 0}}};
                for (U index = 0; index < 3; ++index) {
                    auto p = rotate(points[index], permutation);
                    for (U n = 0; n < 3; ++n)
                        p[n] = p[n] * scale + origin[n];
                    c.matrix(index, p[0], p[1], p[2]);
                    for (U row = 0; row < 3; ++row)
                        for (U column = 0; column < 3; ++column)
                            c.put(Case::matrices + index * 48u + row * 16u + column * 4u,
                                  bits(row == (column + permutation) % 3u ? 1.0f : 0.0f));
                }
                auto target = rotate({reach, 0, 0}, permutation);
                for (U n = 0; n < 3; ++n)
                    target[n] = target[n] * scale + origin[n];
                c.xyz(Case::actor + 0x200, target[0], target[1], target[2]);
                check((fc::adjust_candidate_entry_chain_return_bits_ordinary(
                           0, 1, 2, Case::actor + 0x200, Case::matrices, standalone_client_frame(), c,
                           c) &
                       0xFFu) == 1,
                      "translated/scaled/axis-permuted client chain succeeds");
                check(std::abs(distance(c, 0, 1) - scale * std::sqrt(2.0f)) < 0.002f * scale &&
                          std::abs(distance(c, 1, 2) - scale * std::sqrt(2.0f)) < 0.002f * scale,
                      "independent analytic grid retains both chain lengths");
                for (U n = 0; n < 3; ++n) {
                    check(std::abs(number(c.get(Case::matrices + 96 + 0xC + n * 16u)) - target[n]) <
                              0.00001f * scale,
                          "analytic grid reaches target XYZ");
                    check(c.get(Case::matrices + 0xC + n * 16u) == bits(origin[n]),
                          "analytic grid retains translated root XYZ");
                }
            }
}

void floating_boundaries_and_actual_throws() {
    Case raw;
    raw.construct(1, 0x7F801234u);
    check(raw.get(Case::out + 4) == 0x7F801234u,
          "MOVSS state time preserves signaling NaN payload without invented x87 conversion");
    Case nan;
    nan.process_inputs();
    nan.put(Case::state + 4, 0x7FC12345u);
    nan.put(Case::state + 0xC, bits(1));
    check((nan.process() & 0xFFu) == 1 && nan.get(Case::matrices + 0x2C) == bits(-4),
          "NaN interpolation uses literal MAXSS/MINSS source order yielding factor1");
    Case unordered;
    unordered.process_inputs();
    unordered.put(Case::matrices + 0xC, 0x7FC12345u);
    check((unordered.process() & 0xFFu) == 1 && std::isnan(number(unordered.get(Case::matrices + 0xC))),
          "unordered squared correction continues native matrix path");
    Case target_nan;
    target_nan.matrix(0, 0, 0, 0);
    target_nan.matrix(1, 1, 1, 0);
    target_nan.matrix(2, 2, 0, 0);
    target_nan.xyz(Case::actor + 0x200, 1, 0, 0);
    target_nan.put(Case::actor + 0x200, 0x7FC12345u);
    const auto retained = target_nan.snapshot(Case::matrices, 144);
    check((fc::adjust_candidate_entry_chain_return_bits_ordinary(
               0, 1, 2, Case::actor + 0x200, Case::matrices, standalone_client_frame(), target_nan,
               target_nan) &
           0xFFu) == 0 &&
              target_nan.snapshot(Case::matrices, 144) == retained,
          "client unordered constraints reject before basis output stores");
    Case threshold;
    threshold.matrix(0, 0, 0, 0);
    threshold.matrix(1, 1, number(0x3CA3D765u), 0);
    threshold.matrix(2, 2, 0, 0);
    threshold.xyz(Case::actor + 0x200, 1, 0, 0);
    const auto before = threshold.snapshot(Case::matrices, 144);
    const auto frame = standalone_client_frame();
    check((fc::adjust_candidate_entry_chain_return_bits_ordinary(
               0, 1, 2, Case::actor + 0x200, Case::matrices, frame, threshold, threshold) &
           0xFFu) == 0 &&
              threshold.snapshot(Case::matrices, 144) == before,
          "binary64 triangle threshold rejects where rounded binary32 comparison would tie");
    check(threshold.get(frame.native.frame_pointer - 0x40) == 0x3F80068Eu,
          "native length golden before widened threshold");
    // sum=2.0004000663757324; multiplied in binary64 by.9998 gives
    //1.9999999863624573, while binary32 rounding would produce2 exactly.
    const double widened_threshold = double(number(0x4000068Eu)) * 0.9998;
    check(widened_threshold < 2.0 && static_cast<float>(widened_threshold) == 2.0f,
          "independent widened threshold golden distinguishes comparison width");
    for (U angle : {1u, 0x80000001u}) {
        Case c;
        c.xyz(Case::actor + 0x200, 0, 0, 0);
        c.put(Case::actor + 0x200, angle);
        fc::candidate_entry_angle_vectors_ordinary(Case::actor + 0x200, Case::out, Case::out + 0x10,
                                                   Case::out + 0x20, {0x9001004u, 0}, c, c);
        check(std::bit_cast<std::uint64_t>(c.trig_calls[0].second) ==
                  (angle >> 31 ? 0x8000000000000000ull : 0ull),
              "subnormal angle rounds to signed zero in binary32 before CRT widening");
    }
    Case engine;
    engine.put(Case::local_cell, Case::actor);
    engine.on_engine = [] { throw Failure{}; };
    bool engine_threw = false;
    try {
        engine.construct();
    } catch (const Failure&) {
        engine_threw = true;
    }
    check(engine_threw && engine.get(Case::out + 0x20) == bits(9) &&
              engine.get(Case::out + 0x24) == 0 && engine.engine_calls == 1,
          "actual engine failure retains initialized state prefix and no orientation stores");
    Case trig;
    trig.process_inputs();
    trig.on_trig = [&] {
        if (trig.trig_calls.size() == 3)
            throw Failure{};
    };
    const auto original = trig.snapshot(Case::matrices, 144);
    bool trig_threw = false;
    try {
        trig.process();
    } catch (const Failure&) {
        trig_threw = true;
    }
    check(trig_threw && trig.trig_calls.size() == 3 && trig.snapshot(Case::matrices, 144) == original,
          "actual third CRT failure preserves matrix bank before correction");
}
}

int main() {
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked exceptions/gradual underflow required");
        state_fields_and_baseline();
        analytic_matrix_corrections();
        weighted_height_boundaries();
        origin_matrix_corrections();
        resolver_correction_after_choice();
        projection_output_rows();
        projection_basis_from_angles();
        angle_vectors_and_captured_targets();
        directional_angle_storage();
        client_chain_math();
        state_diagnostics_and_failure_prefixes();
        real_processor_client_tail();
        analytic_client_grid();
        floating_boundaries_and_actual_throws();
        std::cout << "candidate entry state: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "candidate entry state after " << checks << ": " << e.what() << '\n';
        return 1;
    }
}
