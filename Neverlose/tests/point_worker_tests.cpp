#include "fc/point_worker.hpp"
#include "fc/point_calculation_gates.hpp"
#include "fc/candidate_entry_state.hpp"
#include "fc/candidate_context_history_native.hpp"
#include "fc/candidate_context_lookup_native.hpp"
#include "fc/candidate_worker_final_native.hpp"
#include "fc/candidate_history.hpp"
#include "fc/candidate_preparation.hpp"
#include "candidate_entry_state_native_constant_seeds.hpp"
#include "candidate_worker_final_native_literal_seeds.hpp"
#include "point_worker_final_join.hpp"
#include "point_worker_leaf_join.hpp"
#include "point_worker_filter_join.hpp"
#include <algorithm>
#include <bit>
#include <cfenv>
#include <cmath>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
unsigned checks{};

void check(bool value, const char* message) {
    ++checks;
    if (!value)
        throw std::runtime_error(message);
}

U bits(float value) {
    return std::bit_cast<U>(value);
}

template <class T> U word(const T& value, std::size_t offset) {
    return static_cast<U>(value[offset]) | static_cast<U>(value[offset + 1]) << 8 |
           static_cast<U>(value[offset + 2]) << 16 | static_cast<U>(value[offset + 3]) << 24;
}

template <class T> void store(T& value, std::size_t offset, U data) {
    for (unsigned i = 0; i < 4; ++i)
        value[offset + i] = static_cast<std::uint8_t>(data >> (8 * i));
}

struct Failure {
    std::optional<fc::PointWorkerLeafSite> raw_leaf{};
};

struct Math final : fc::CandidateGeometryMath {
    float sqrt_value(float x) noexcept override { return std::sqrt(x); }

    double atan2_value(double y, double x) noexcept override { return std::atan2(y, x); }

    double fmod_value(double x, double y) noexcept override { return std::fmod(x, y); }
};

// This fixture supplies explicit initialized memory and the actual named
// external effects. Worker, factor, constructors, geometry, calculator, gates,
// pose counter, transform, candidate stage and reducer run their real source.
// The scalar helper is an explicit external return in this worker-level test.
struct Fixture final : fc::PointWorkerEffects,
                       fc::PointScalarTransformEffects,
                       fc::PointConstructionEffects,
                       fc::PointCalculatorEffects,
                       fc::PointPoseCountEffects,
                       fc::PointPolicyAdjustEffects,
                       fc::CandidateFeedbackEffects,
                       fc::CandidateResultProfile,
                       fc::PointWorkerCalculatorScratch,
                       fc::PointCalculationGateEffects,
                       fc::WrapperInstructionOperands {
    static constexpr U actor = 0x100000, entry = 0x200000, metadata = 0x300000,
                       metadata_cell_token = 0x400000, profile = 0x500000, nested = 0x600000,
                       parameters = 0x700000, adjustment = 0x800000, clock = 0x900000,
                       actor_cell = 0xA00000, local = 0xB00000, context = 0xC00000,
                       frame_base = 0xD00000, peb = 0xE00000, candidate_address = 0xF00000,
                       reference_address = 0xF10000, filter_address = 0xF20000,
                       parameter_id = 0x1900000;
    std::map<U, std::vector<std::uint8_t>> memory;
    std::map<U, fc::CandidatePointResult> slots;
    fc::CandidateResultRecord candidate{};
    fc::PointWorkerIncomingScratch scratch;
    fc::PointCalculatorIncomingScratch calculator_scratch{};
    fc::ProbeRayBytes helper_ray{};
    std::array<std::uint8_t, 12> reference{};
    std::array<fc::PointRayPrimitive, 19> primitives{};
    std::array<fc::PointRayEntry, 1> entries{{{0, 1, 0}}};
    std::vector<std::string> events;
    std::vector<std::array<U, 2>> allocations, disposals;
    std::vector<fc::PointWorkerCalculatorSite> sites;
    std::vector<U> kinds;
    std::vector<fc::CandidatePointResult> observed_points;
    fc::PointRayInput last_pose_ray{};
    std::function<void(const std::string&)> hook;
    std::span<std::uint8_t> retained_lower{}, retained_upper{}, retained_counter{},
        retained_accumulator{};
    std::span<std::uint8_t> retained_trace{};
    std::span<std::uint8_t> retained_probe_fields{}, retained_probe_end{};
    fc::CandidateResultRecord alternate_candidate{};
    std::array<std::uint8_t, 12> alternate_vector{};
    std::array<std::uint8_t, 0x54> alternate_trace{};
    std::array<std::uint8_t, 4> alternate_counter{};
    std::array<std::uint8_t, 0x1C> alternate_accumulator{};
    U next_allocation{0x1000000}, scalar_bits{bits(50)}, prescreen_bits{bits(1000)},
        policy_bits{bits(1)};
    U alternative_prescreen_bits{bits(1000)}, integer_value{}, last_timing{64};
    U integer_edx{0xA5A5A500u};
    U type_object{}, ready_object{}, trace_fraction{bits(1)}, adjust_option{0xFFFFFFFFu};
    std::uint8_t trace_startsolid{}, trace_allsolid{};
    bool history_condition{};
    std::int32_t history_result{-1};
    U history_token{};
    U observed_history_index{}, observed_history_context{};
    fc::PointScalarBits3 adjusted_reference{}, adjusted_direction{};
    std::array<std::uint8_t, 0x48> observed_ray{};
    unsigned scalar_calls{}, trace_calls{}, probe_calls{}, factor_calls{}, scratch_calls{};
    unsigned probe_scratch_calls{};
    bool recovered_probe{}, inside_recovered_probe{}, missing_probe_scratch{};
    bool recovered_preparation{}, recovered_banks{}, recovered_settings{}, recovered_policy{},
        recovered_fallback{};
    std::function<fc::PointWorkerEntryPreparationInputs(fc::PointWorkerEntryPreparationContext)>
        preparation_inputs;
    std::function<fc::PointWorkerBankInputs(fc::PointWorkerEntryPreparationContext)> bank_inputs;
    std::function<U(fc::PointWorkerEntryPreparationContext, U, fc::WrapperInstructionOperands&)>
        final_call;
    std::optional<fc::PointWorkerFinalInputs> final_inputs;
    std::function<fc::CandidateNativeAbiState&(fc::PointWorkerLeafSite,
                                                fc::PointWorkerEntryPreparationContext)> leaf_provider;
    std::function<fc::CandidateNativeAbiState&(fc::PointWorkerFilterSite,
                                                fc::PointWorkerEntryPreparationContext)> filter_provider;
    WorkerFilterJoin* active_filter{};
    bool missing_filter_inputs{};
    std::optional<fc::PointWorkerLeafSite> unbound_leaf;
    std::optional<fc::PointWorkerFilterSite> unbound_filter;
    std::function<std::span<const fc::PointRayPrimitive>(const fc::CandidateResultRecord&, U)>
        live_primitives;
    std::function<std::span<const fc::PointRayPrimitive>(const fc::CandidateResultRecord&, U)>
        live_policy;
    std::vector<U> policy_totals, calculator_samples, policy_samples, group_offsets;

    struct PolicyVisit {
        U invocation, attempt, bank, before;
        bool operator==(const PolicyVisit&) const = default;
    };

    std::vector<PolicyVisit> policy_visits;
    std::vector<U> policy_fractions;
    std::size_t policy_sample_start{};
    std::optional<fc::CandidatePointConstView> policy_point;
    fc::CandidateStorageEffects* ray_storage{};
    U spatial_groups{};
    U reducer_flags{}, reducer_reads{};
    unsigned ray_calls{};
    std::function<fc::PointWorkerSettingsInputs(fc::CandidateResultRecord&, U, U)> settings_inputs;
    fc::PointScalarBits3 probe_endpoint{};
    unsigned epoch_calls{};
    U trace_tail_after_backend{};
    U expected_worker_filter{frame_base + 0x1F8};
    bool angular_pass{true};
    bool saw_alternate_candidate{};
    U expected_trace_receiver{0x53267404u}, missing_operand{};
    std::array<U, 3> trace_operands{0x12345678u, 0x23456789u, 0x3456789Au};
    std::vector<U> operand_cells;
    std::map<U, U> preparation_operands;
    std::vector<const fc::CandidateResultRecord*> post_preparation_receivers;
    std::function<std::optional<std::span<std::uint8_t>>(U, U)> addressed_alias;
    std::array<std::uint8_t, 0x14> native_caller_bytes{};
    std::span<std::uint8_t, 8> caller_abi_bytes{native_caller_bytes.data() + 0xC, 8};
    bool caller_abi_present{}, caller_abi_short{}, closed_reader{};
    unsigned caller_abi_reads{}, reader_collections{};
    std::function<void(U, U)> abi_observer;
    std::array<double, 2> reader_atan_arguments{};
    fc::PointWorkerProbeBindings* retained_bindings{};
    std::function<void(U)> operand_observer;
    Math math;

    Fixture() {
        scratch.fill(0xA5);
        helper_ray.fill(0x9B);
        calculator_scratch.scalar_context.fill(0x6D);
        calculator_scratch.target_option_word = 0xABCDEF00;
        add(0x424A0000u, 0x100000);
        add(0x42230000u, 0x10000);
        for (auto [address, size] : std::array<std::array<U, 2>, 14>{{{actor, 0x1000},
                                                                      {entry, 0x200},
                                                                      {metadata, 0x3000},
                                                                      {metadata_cell_token, 4},
                                                                      {profile, 0x12000},
                                                                      {nested, 0x400},
                                                                      {parameters, 0x200},
                                                                      {adjustment, 0x300},
                                                                      {clock, 0x100},
                                                                      {actor_cell, 4},
                                                                      {local, 0x1000},
                                                                      {context, 0x200},
                                                                      {peb, 0x100},
                                                                      {filter_address, 0x10}}})
            add(address, size);
        put(0x424AFD68u, actor_cell);
        put(actor_cell, local);
        put(0x424F639Cu, profile);
        put(profile + 0x1012C, nested);
        put(profile + 0x5D64, nested);
        put(0x42505204u, parameters);
        put(0x424B040Cu, adjustment);
        put(0x4223CA04u, clock);
        put(clock + 0x20, bits(0.015625f));
        put(parameters + 0xF4, bits(4));
        put(parameters + 0xF8, bits(1));
        put(parameters + 0x10C, bits(100));
        put(parameters + 0xDC, bits(1));
        put(0x424F4AE8u, 0x100);
        put(actor + 0x100, metadata_cell_token);
        put(metadata_cell_token, metadata);
        put(0x424F4ABCu, 0x104);
        put(actor + 0x104, 0);
        put(metadata + 0xAC, 1);
        put(metadata + 0xB0, 0x200);
        put(metadata + 0x204, 19);
        put(metadata + 0x208, 0x100);
        for (U selector = 0; selector < 19; ++selector) {
            const auto row = metadata + 0x300 + selector * 68u;
            put(row + 4, selector == 0 ? 1 : selector);
            put(row + 0x30, bits(static_cast<float>(selector + 1)));
            auto& p = primitives[selector];
            store(p, 0, bits(1));
            store(p, 0x14, bits(1));
            store(p, 0x28, bits(1));
            store(p, 0x30, bits(10));
            store(p, 0x34, bits(-2));
            store(p, 0x38, bits(-2));
            store(p, 0x3C, bits(20));
            store(p, 0x40, bits(2));
            store(p, 0x44, bits(2));
            store(p, 0x4C, selector);
        }
        put(profile + 0x1064, 180); // Real gate's proved signed >179 early return.
        put(0x42501CB4u, 1);
        put(0x424B0020u, 0x100);
        put(peb + 0xA8, 0x20);
        put(0x424F4B7Cu, 321);
        store(candidate, 0, actor);
        store(candidate, 4, entry);
        store(candidate, 0x4C, 3);
        store(candidate, 0x50, 100);
        store(candidate, 0x54, 1);
        store(candidate, 0x58, 1);
        alternate_candidate = candidate;
        store(alternate_accumulator, 0, candidate_address);
    }

    void add(U address, U size) { memory.emplace(address, std::vector<std::uint8_t>(size)); }

    void map(U address, U size) { add(address, size); }

    std::uint8_t& cell(U address) {
        if (addressed_alias)
            if (auto bytes = addressed_alias(address, 1))
                return (*bytes)[0];
        auto it = memory.upper_bound(address);
        if (it == memory.begin())
            throw std::runtime_error("undefined fixture byte");
        --it;
        const auto offset = address - it->first;
        if (offset >= it->second.size())
            throw std::runtime_error("undefined fixture byte");
        return it->second[offset];
    }

    U get(U address) {
        U value = 0;
        for (unsigned i = 0; i < 4; ++i)
            value |= static_cast<U>(cell(address + i)) << (8 * i);
        return value;
    }

    void put(U address, U value) {
        for (unsigned i = 0; i < 4; ++i)
            cell(address + i) = static_cast<std::uint8_t>(value >> (8 * i));
    }

    void event(std::string name) {
        events.push_back(name);
        if (hook)
            hook(name);
    }

    void run(U timing = 64) {
        last_timing = timing;
        fc::calculate_candidate_worker_ordinary(candidate, reference, timing, scratch,
                                                {*this, *this, *this, *this, *this, *this}, *this);
    }

    void run_baseline(U timing = 64) {
        last_timing = timing;
        WorkerFilterJoin filter(native_caller_bytes);
        filter.before_write = [&](U token, std::span<const std::uint8_t>) {
            if (token == frame_base + 0x1F8u) {
                check(word(filter.stack(), 8) == local && word(filter.stack(), 0xC) == 8 &&
                          word(filter.stack(), 0x10) == 0,
                      "worker source filter physical arguments differ");
                event("filter-worker");
            }
        };
        struct RestoreFilter {
            WorkerFilterJoin*& slot;
            WorkerFilterJoin* previous;
            ~RestoreFilter() { slot = previous; }
        } restore{active_filter, active_filter};
        active_filter = &filter;
        fc::calculate_candidate_worker_baseline_ordinary(candidate, reference, timing, scratch,
                                                         {*this, *this, *this, *this, *this, *this},
                                                         *this, *this);
    }

    U instruction_operand_word(U cell) override {
        operand_cells.push_back(cell);
        if (operand_observer)
            operand_observer(cell);
        if (cell == missing_operand)
            throw Failure{};
        if (const auto supplied = preparation_operands.find(cell);
            supplied != preparation_operands.end())
            return supplied->second;
        const auto index = cell == 0x414B418Du   ? 0u
                           : cell == 0x414A6B12u ? 1u
                           : cell == 0x414A7D78u ? 2u
                                                 : 3u;
        check(index < 3, "worker acquired a different runtime operand cell");
        expected_trace_receiver = trace_operands[index];
        return expected_trace_receiver;
    }

    U global_word(U address) override {
        event("global:" + std::to_string(address));
        return get(address);
    }

    std::uint8_t global_byte(U address) override {
        event("byte-global:" + std::to_string(address));
        return cell(address);
    }

    U thread_epoch() override {
        ++epoch_calls;
        event("epoch");
        return 0;
    }

    U process_environment() override { return peb; }

    U candidate_token(const fc::CandidateResultRecord& value) override {
        check(&value == &candidate, "candidate binding lost identity");
        return candidate_address;
    }

    U frame_token() override {
        event("frame-binding");
        return frame_base;
    }

    U reference_token(std::span<const std::uint8_t> value) override {
        check(value.data() == reference.data(), "reference token binding differs");
        return reference_address;
    }

    fc::CandidateResultRecord& redirected_candidate(U token) override {
        event("redirected-candidate");
        if (token != 0x1200000u)
            throw fc::UnsupportedPointWorkerPath("missing fixture candidate");
        return alternate_candidate;
    }

    fc::PointWorkerVectorView redirected_vector(U token) override {
        event("redirected-vector");
        if (token != 0x1300000u)
            throw fc::UnsupportedPointWorkerPath("missing fixture vector");
        return alternate_vector;
    }

    fc::PointWorkerTraceView redirected_trace(U token) override {
        event("redirected-trace");
        if (token != 0x1400000u)
            throw fc::UnsupportedPointWorkerPath("missing fixture trace");
        return alternate_trace;
    }

    std::span<std::uint8_t, 4> redirected_counter(U token) override {
        event("redirected-counter");
        if (token != 0x1500000u)
            throw fc::UnsupportedPointWorkerPath("missing fixture counter");
        return alternate_counter;
    }

    std::span<std::uint8_t, 0x1C> redirected_accumulator(U token) override {
        event("redirected-accumulator");
        if (token != 0x1600000u)
            throw fc::UnsupportedPointWorkerPath("missing fixture accumulator");
        return alternate_accumulator;
    }

    U read_word(U object, U offset) override {
        event("read:" + std::to_string(object + offset));
        return get(object + offset);
    }

    fc::PointScalarBits2 read_pair(U object, U offset) override {
        event("pair:" + std::to_string(object + offset));
        return {get(object + offset), get(object + offset + 4)};
    }

    std::uint8_t read_byte(U object, U offset) override {
        event("byte:" + std::to_string(object + offset));
        return cell(object + offset);
    }

    void write_word(U object, U offset, U value) override {
        event("write:" + std::to_string(object + offset));
        put(object + offset, value);
    }

    void observe_prepare_entry(U object, U elapsed, U option) {
        const auto expected = static_cast<float>(std::bit_cast<std::int32_t>(last_timing)) * .015625f;
        check(object == entry, "entry call object differs");
        check(elapsed == bits(expected), "signed tick*time calculation differs");
        check(option == 0xA5A5A501u, "entry option high incoming bytes were replaced");
        event("prepare-entry");
    }

    void prepare_entry_413f3ac0(U object, U elapsed, U option) override {
        observe_prepare_entry(object, elapsed, option);
    }

    fc::PointWorkerEntryPreparationInputs entry_preparation_inputs_413f3ac0(
        fc::PointWorkerEntryPreparationContext preparation_context) override {
        if (preparation_inputs)
            return preparation_inputs(preparation_context);
        return fc::PointWorkerEffects::entry_preparation_inputs_413f3ac0(preparation_context);
    }

    std::span<std::uint8_t> current_caller_stack_bytes(U token, U count) override {
        ++caller_abi_reads;
        if (abi_observer)
            abi_observer(token, count);
        if (!caller_abi_present)
            return fc::PointWorkerEffects::current_caller_stack_bytes(token, count);
        const U delta = token - (frame_base - 8u);
        check(delta <= 8 && count <= 8 - delta,
              "actual ABI input requested outside supplied negative window");
        return std::span(caller_abi_bytes)
            .subspan(delta, caller_abi_short && count ? count - 1 : count);
    }

    void prepare_entry_baseline_413f3ac0(U object, U elapsed, U option,
                                         fc::PointWorkerEntryPreparationContext preparation_context,
                                         fc::WrapperInstructionOperands& operands) override {
        if (recovered_preparation)
            fc::PointWorkerEffects::prepare_entry_baseline_413f3ac0(object, elapsed, option,
                                                                    preparation_context, operands);
        else
            observe_prepare_entry(object, elapsed, option); // Explicit named-callee fixture scope.
    }

    void prepare_candidate_4148bcf0(fc::CandidateResultRecord& value) override {
        post_preparation_receivers.push_back(&value);
        event("prepare-first");
    }

    fc::PointWorkerBankInputs
    bank_inputs_4148bcf0(fc::PointWorkerEntryPreparationContext value) override {
        if (bank_inputs)
            return bank_inputs(value);
        return fc::PointWorkerEffects::bank_inputs_4148bcf0(value);
    }

    void prepare_candidate_baseline_4148bcf0(fc::PointWorkerEntryPreparationContext value,
                                             fc::WrapperInstructionOperands& operands) override {
        post_preparation_receivers.push_back(&value.candidate);
        event("prepare-first");
        if (recovered_banks)
            fc::PointWorkerEffects::prepare_candidate_baseline_4148bcf0(value, operands);
    }

    fc::PointWorkerSettingsInputs settings_inputs_4149dfe0(fc::CandidateResultRecord& value, U token,
                                                           U stack) override {
        if (settings_inputs)
            return settings_inputs(value, token, stack);
        return fc::PointWorkerEffects::settings_inputs_4149dfe0(value, token, stack);
    }

    void prepare_candidate_4149dfe0(fc::CandidateResultRecord& value) override {
        post_preparation_receivers.push_back(&value);
        event("prepare-second");
        if (recovered_settings)
            fc::PointWorkerEffects::prepare_candidate_4149dfe0(value);
    }

    void prepare_candidate_41478530(fc::CandidateResultRecord& value, U) override {
        post_preparation_receivers.push_back(&value);
        event("prepare-final");
    }

    fc::PointWorkerFinalInputs
    final_inputs_41478530(fc::PointWorkerEntryPreparationContext ctx) override {
        if (!final_inputs)
            return fc::PointWorkerEffects::final_inputs_41478530(ctx);
        check(ctx.parent_stack == frame_base && ctx.candidate_token == candidate_address &&
                  &ctx.candidate == &candidate,
              "worker final preparation received different live storage");
        return *final_inputs;
    }

    U prepare_candidate_baseline_41478530(fc::PointWorkerEntryPreparationContext value, U timing,
                                          fc::WrapperInstructionOperands& operands) override {
        post_preparation_receivers.push_back(&value.candidate);
        event("prepare-final");
        if (final_call)
            return final_call(value, timing, operands);
        if (final_inputs)
            return fc::PointWorkerEffects::prepare_candidate_baseline_41478530(value, timing, operands);
        return value.candidate_token;
    }

    void format_41bc0660(std::span<std::uint8_t> a, std::span<std::uint8_t> b,
                         std::span<std::uint8_t> c, std::span<std::uint8_t> d) override {
        check(std::string(reinterpret_cast<const char*>(a.data())) == "%s %s %s is 0\n",
              "format literal differs");
        check(std::string(reinterpret_cast<const char*>(b.data())) == "m_Collision",
              "member literal differs");
        check(std::string(reinterpret_cast<const char*>(c.data())) == "DT_BaseEntity",
              "table literal differs");
        check(std::string(reinterpret_cast<const char*>(d.data())) == "m_Collision",
              "second member literal differs");
        retained_counter = a;
        retained_upper = b;
        retained_lower = c;
        retained_accumulator = d;
        put(0x425006E8u, 0x200);
        event("format");
    }

    void construct_filter_41b7fca0(std::span<std::uint8_t, 0x10>, U object, U mode, U zero) override {
        check(object == local && mode == 8 && zero == 0, "worker filter arguments differ");
        event("filter-worker");
    }

    fc::CandidateNativeAbiState& filter_inputs(
        fc::PointWorkerFilterSite site, fc::PointWorkerEntryPreparationContext value) override {
        if (filter_provider)
            return filter_provider(site, value);
        if (!missing_filter_inputs && active_filter)
            return active_filter->enter(site, value);
        unbound_filter = site;
        return fc::PointWorkerEffects::filter_inputs(site, value);
    }

    void probe_414b3fc0(fc::PointWorkerProbeContext ctx, fc::PointWorkerVectorView start,
                        fc::PointWorkerVectorView end, U option) override {
        retained_probe_fields = ctx.pointer_fields;
        retained_probe_end = end;
        check(word(start, 0) == word(reference, 0), "probe baseline differs");
        if (recovered_probe) {
            for (U i = 0; i < 3; ++i)
                probe_endpoint[i] = word(end, i * 4);
            ++probe_calls;
            event("probe");
            inside_recovered_probe = true;
            try {
                fc::PointWorkerEffects::probe_414b3fc0(ctx, start, end, option);
            } catch (...) {
                inside_recovered_probe = false;
                throw;
            }
            inside_recovered_probe = false;
            return;
        }
        check(option == 1 && word(ctx.pointer_fields, 8) == expected_worker_filter,
              "probe arguments differ");
        retained_lower = ctx.bindings.vector_binding(word(ctx.pointer_fields, 0));
        retained_upper = ctx.bindings.vector_binding(word(ctx.pointer_fields, 4));
        retained_trace = ctx.bindings.trace_binding(word(ctx.pointer_fields, 12));
        store(retained_trace, 0xC, word(end, 0));
        store(retained_trace, 0x10, word(end, 4));
        store(retained_trace, 0x14, word(end, 8));
        ++probe_calls;
        event("probe");
    }

    void probe_baseline_414b3fc0(fc::PointWorkerProbeContext ctx, fc::PointWorkerVectorView start,
                                 fc::PointWorkerVectorView end, U option,
                                 fc::WrapperInstructionOperands& operands) override {
        retained_probe_fields = ctx.pointer_fields;
        retained_probe_end = end;
        retained_bindings = &ctx.bindings;
        check(word(start, 0) == word(reference, 0) && option == 1,
              "baseline nested probe arguments differ");
        for (U i = 0; i < 3; ++i)
            probe_endpoint[i] = word(end, i * 4);
        ++probe_calls;
        event("probe");
        inside_recovered_probe = true;
        try {
            fc::PointWorkerEffects::probe_baseline_414b3fc0(ctx, start, end, option, operands);
        } catch (...) {
            inside_recovered_probe = false;
            throw;
        }
        inside_recovered_probe = false;
    }

    fc::ProbeRayBytes& probe_ray_scratch(U ordinal) override {
        check(ordinal == probe_scratch_calls++, "helper Ray scratch ordinal differs");
        event("probe-ray-scratch");
        if (missing_probe_scratch)
            throw fc::UnsupportedPointWorkerPath("missing fixture helper Ray seed");
        return helper_ray;
    }

    void trace_virtual14(U object, fc::PointWorkerRayView ray, U mask, U filter,
                         fc::PointWorkerTraceView output) override {
        check(object == expected_trace_receiver && filter == expected_worker_filter,
              "trace object/filter differs");
        check(mask == 0x0201400Bu || mask == 0x0200400Bu, "trace mask differs");
        check(word(ray, 0x40) == 0, "trace transform was not cleared");
        std::copy(ray.begin(), ray.end(), observed_ray.begin());
        if (inside_recovered_probe)
            for (U i = 0; i < 3; ++i)
                store(output, 0xC + i * 4, probe_endpoint[i]);
        retained_trace = output;
        store(output, 0x2C, trace_fraction);
        output[0x36] = trace_startsolid;
        output[0x37] = trace_allsolid;
        trace_tail_after_backend = word(output, 0x50);
        ++trace_calls;
        event("trace");
    }

    U object_413130e0(U) override {
        event("object-local");
        return ready_object;
    }

    U object_41b70940(U) override {
        event("object-type");
        return type_object;
    }

    U object_41b70930(U) override { throw Failure{fc::PointWorkerLeafSite::ActorMember}; }

    fc::CandidateNativeAbiState& leaf_inputs(
        fc::PointWorkerLeafSite site, fc::PointWorkerEntryPreparationContext value) override {
        if (leaf_provider)
            return leaf_provider(site, value);
        unbound_leaf = site;
        return fc::PointWorkerEffects::leaf_inputs(site, value);
    }

    void prepare_candidate_4148ec00(fc::CandidateResultRecord&) override { event("prepare-movement"); }

    bool condition_414f2240() override { throw Failure{fc::PointWorkerLeafSite::Condition}; }

    fc::PointWorkerIntegerResult integer_virtual34(U) override {
        event("integer");
        return {integer_value, integer_edx};
    }

    U index_virtual28(U) override { return 3; }

    U context_41343b20(U) override {
        event("worker-context");
        return context;
    }

    void adjust_reference_41473980(fc::CandidateResultRecord&, std::span<const std::uint8_t>,
                                   fc::PointWorkerVectorView adjusted,
                                   fc::PointWorkerVectorView direction, U option) override {
        for (U i = 0; i < 3; ++i) {
            adjusted_reference[i] = word(adjusted, i * 4);
            adjusted_direction[i] = word(direction, i * 4);
        }
        adjust_option = option;
        event("adjust-reference");
    }

    U policy_4139cbe0_return_bits(U object, U id, U param, U zero) override {
        check(object == adjustment && param == parameters && zero == 0,
              "worker policy arguments differ");
        event("policy");
        if (recovered_policy) {
            check(id == parameter_id, "worker policy used the wrong identifier");
            return fc::PointWorkerEffects::policy_4139cbe0_return_bits(object, id, param, zero);
        }
        return policy_bits;
    }

    U parameter_virtual30_return_bits(U object) override {
        check(object == clock, "parameter virtual receiver differs");
        event("parameter-virtual30");
        return bits(.5f);
    }

    fc::PointParameterInputs& point_parameter_inputs() override {
        event("parameter-inputs");
        return *this;
    }

    U prescreen_4148c720_return_bits(fc::CandidateResultRecord&, U kind) override {
        kinds.push_back(kind);
        event("prescreen");
        return prescreen_bits;
    }

    U prescreen_414793d0_return_bits(fc::CandidateResultRecord&, U) override {
        event("prescreen-other");
        return alternative_prescreen_bits;
    }

    bool condition_41b8ad90() override {
        event("history-condition");
        return history_condition;
    }

    std::int32_t history_413341e0(U, U i) override {
        observed_history_index = i;
        event("history-search");
        return history_result;
    }

    U history_4135f0e0(U c, U) override {
        observed_history_context = c;
        event("history-result");
        return history_token;
    }

    U non_head_guard_convar() override {
        ++factor_calls;
        return 0;
    }

    U guard_integer_value(U) override { throw Failure{}; }

    U team_value(U object) override {
        check(object == actor, "factor actor differs");
        return 3;
    }

    bool environment_matches(fc::PointScalarFactorConvar) override { return true; }

    U factor_convar_bits(fc::PointScalarFactorConvar slot) override {
        return bits(slot == fc::PointScalarFactorConvar::CtHead ? 2.0f : 1.0f);
    }

    std::uint8_t heavy_armor_byte(U) override { return 0; }

    std::uint8_t helmet_byte(U) override { return 0; }

    U local_armor_value(U) override { return 0; }

    std::uint8_t network_state_byte(U) override { return 0; }

    U resource_object() override { return 0; }

    U entity_index(U) override { return 3; }

    std::uint8_t resource_helmet_byte(U, U) override { throw Failure{}; }

    U resource_armor_value(U, U) override { throw Failure{}; }

    fc::CandidatePointResult& point_slot(U token) override {
        auto it = slots.find(token);
        if (it == slots.end())
            throw std::runtime_error("undefined point allocation slot");
        return it->second;
    }

    U allocate_41da7b7c(U size) override {
        const auto result = next_allocation;
        next_allocation += 0x10000;
        for (U offset = 0; offset < size; offset += 80)
            slots.emplace(result + offset, fc::CandidatePointResult{});
        allocations.push_back({result, size});
        event("allocate");
        return result;
    }

    void copy_4200c9a0(U destination, U source, U size) override {
        for (U offset = 0; offset < size; offset += 80)
            point_slot(destination + offset) = point_slot(source + offset);
        event("copy");
    }

    void dispose_41da7be5(U allocation, U size) override {
        disposals.push_back({allocation, size});
        event("dispose");
    }

    U profile_object() override { return profile; }

    U adjustment_object() override { return adjustment; }

    U angular_control_count() override { return 0; }

    U alternate_angular_bits() override { return 0; }

    std::uint8_t force_base_angular_byte() override { return 0; }

    U current_scalar_identifier() override { return recovered_fallback ? global_word(0x425051E0u) : 0; }

    U parameter_object() override { return parameters; }

    U math_420338d0_return_bits(double x) override { return bits(static_cast<float>(std::sin(x))); }

    U fallback_412c0bf0_return_bits(U id, U param) override {
        if (!recovered_fallback)
            return 0;
        check(id == parameter_id && param == parameters,
              "construction retry passed the wrong parameter inputs");
        return fc::PointConstructionEffects::fallback_412c0bf0_return_bits(id, param);
    }

    bool angular_gate(const fc::CandidatePointResult& p, std::span<const std::uint8_t> r) override {
        return angular_gate_view(p, r);
    }

    bool angular_gate_view(fc::CandidatePointConstView p, std::span<const std::uint8_t> r) override {
        fc::CandidatePointResult observed;
        std::copy(p.begin(), p.end(), observed.begin());
        observed_points.push_back(observed);
        if (p[0x22] != 0 && !retained_trace.empty())
            check(retained_trace.data() == p.data(),
                  "centroid copied rather than sharing actual trace bytes");
        event("angular");
        return angular_pass && fc::point_initial_gate_ordinary(p, r, math, *this);
    }

    std::int32_t pose_count(const fc::CandidatePointResult& p, const fc::CandidateResultRecord& c,
                            const fc::PointRayInput& r) override {
        return pose_count_view(p, c, r);
    }

    std::int32_t pose_count_view(fc::CandidatePointConstView p, const fc::CandidateResultRecord& c,
                                 const fc::PointRayInput& r) override {
        last_pose_ray = r;
        return fc::count_point_poses_ordinary(p, c, r, *this);
    }

    U entry_flags(U e) override { return get(e + 0xB0); }

    fc::PointScalarBits3 scale_origin(U e) override { return {get(e), get(e + 4), get(e + 8)}; }

    U scale_bits(U) override { return bits(1); }

    U scale_return_bits(U) override { return bits(1); }

    U transform_return_bits(U object, U input, U ratio, U scale, U kind) override {
        return fc::transform_point_scalar_ordinary(object, input, ratio, scale, kind, *this);
    }

    U construct_filter(U, U a, U b) override {
        check(a == 0 && b == 0, "calculator filter args differ");
        return filter_address;
    }

    U scalar_return_bits(fc::PointScalarContext& c, U filter,
                         const fc::PointScalarTarget& target) override {
        check(filter == filter_address && target[3] == 0xABCDEF01u,
              "nested scalar seed/target option differs");
        check(c[0x1D] == 0x6D && c[0x68] == 0x6D && c[0x80] == 0x6D,
              "nested scalar scratch was not supplied");
        ++scalar_calls;
        event("scalar");
        return scalar_bits;
    }

    bool secondary_gate() override { return fc::point_secondary_gate_ordinary(*this); }

    template <class State> void adjust_live_policy(State state) {
        check(live_policy && state.candidate == &candidate && candidate[0x138] == 1 &&
                  state.saved_candidate_index == 3 && !policy_point && word(state.point, 0x28) == 0,
              "policy entered without the published worker outputs");
        policy_sample_start = policy_samples.size();
        policy_point.emplace(state.point);
        fc::adjust_point_policy_ordinary(state, *this);
        policy_totals.push_back(word(state.point, 0x28));
        policy_fractions.push_back(word(state.result, 0x14));
        policy_point.reset();
    }

    void adjust_policy(fc::PointPolicyAdjustState state) override { adjust_live_policy(state); }

    void adjust_policy_view(fc::PointPolicyAdjustViewState state) override {
        adjust_live_policy(state);
    }

    U timing_object() override { throw Failure{}; }

    U sample_object() override { return global_word(0x42505204u); }

    std::optional<std::int32_t> control_count() override {
        const auto token = global_word(0x424F4B74u);
        if (!token)
            return std::nullopt;
        return std::bit_cast<std::int32_t>(get(token));
    }

    std::span<const fc::PointRayPrimitive> policy_primitives(const fc::CandidateResultRecord& c,
                                                             U bank) override {
        check(policy_point && bank < 4, "unexpected policy geometry");
        const auto before = word(*policy_point, 0x28);
        policy_visits.push_back({static_cast<U>(policy_fractions.size()),
                                 static_cast<U>(policy_samples.size() - policy_sample_start), bank,
                                 before});
        policy_totals.push_back(before);
        return live_policy(c, bank);
    }

    void check_full_policy_visits(U invocations, U attempts) const {
        const auto rounds = std::max(1u, attempts);
        check(policy_visits.size() == invocations * rounds * 4u, "wrong number of full policy rounds");
        for (U i = 0; i < policy_visits.size(); ++i) {
            const auto& visit = policy_visits[i];
            check(visit.invocation == i / (4 * rounds) &&
                      visit.attempt == (attempts ? 1 + (i / 4) % rounds : 0u) && visit.bank == i % 4,
                  "unexpected invocation, attempt or bank in a full round");
        }
    }

    U context_for_index(U i) override {
        check(i == 3, "context index differs");
        return context;
    }

    U metadata_cell(U) override { return metadata_cell_token; }

    U metadata_selector(U) override { return 0; }

    U condition_object() override { return 0; }

    U condition_value(U) override { return 0; }

    U local_actor() override { return local; }

    std::int16_t current_word() override { return 31; }

    U current_counter() override { return 321; }

    std::span<const fc::PointRayEntry> ray_entries(U i) override {
        check(i == 3, "ray descriptor index differs");
        return entries;
    }

    fc::PointRayEntrySource ray_entry_source(U i) override {
        if (!ray_storage)
            return ray_entries(i);
        check(i == 3, "live ray descriptor lost the saved candidate index");
        ++ray_calls;
        return fc::PointRayDescriptor{*ray_storage, i};
    }

    std::span<const fc::PointRayPrimitive> pose_primitives(const fc::CandidateResultRecord& c,
                                                           U pose) override {
        if (live_primitives)
            return live_primitives(c, pose);
        if (&c == &alternate_candidate)
            saw_alternate_candidate = true;
        return primitives;
    }

    U sample_group_word(U group, U offset) override {
        check(((ray_storage && group == 0) || group < spatial_groups) && (offset == 0 || offset == 4),
              "unexpected sample group or boundary");
        group_offsets.push_back(group * 8 + offset);
        return get(0x422422B0u + group * 8 + offset);
    }

    fc::PointScalarBits2 sample_pair(U slot) override {
        check((ray_storage || spatial_groups) && slot < 128, "unexpected sample pair");
        (policy_point ? policy_samples : calculator_samples).push_back(slot);
        return read_pair(0x425052E4u, slot * 8);
    }

    const fc::PointCalculatorIncomingScratch& incoming(fc::PointWorkerCalculatorSite site,
                                                       U ordinal) override {
        check(ordinal == scratch_calls++, "nested scratch invocation ordinal differs");
        sites.push_back(site);
        event("scratch");
        return calculator_scratch;
    }

    U read_index() noexcept override { return 0; }

    U read_flags(U) noexcept override {
        ++reducer_reads;
        return reducer_flags;
    }

    U global_word(fc::PointCalculationGateGlobalWord slot) override {
        switch (slot) {
            case fc::PointCalculationGateGlobalWord::ProfileObject:
                return profile;
            case fc::PointCalculationGateGlobalWord::SecondaryCountA:
                return get(0x425057F4u);
            case fc::PointCalculationGateGlobalWord::SecondaryCountB:
                return get(0x42500660u);
            case fc::PointCalculationGateGlobalWord::SecondaryValue:
                return get(0x42505854u);
            case fc::PointCalculationGateGlobalWord::SharedObject:
                return get(0x4223F428u);
        }
        throw Failure{};
    }

    std::uint8_t global_byte(fc::PointCalculationGateGlobalByte slot) override {
        return slot == fc::PointCalculationGateGlobalByte::SecondaryEnabled ? cell(0x42500974u)
                                                                            : cell(0x42501CB4u);
    }

    fc::PointScalarBits2 view_angles_xy() override { return {}; }

    void direction_angles_41575170(const fc::PointScalarBits3&, fc::PointScalarBits3&) override {
        throw Failure{};
    }

    U angle_metric_41573e80_return_bits(const fc::PointScalarBits2&,
                                        const fc::PointScalarBits3&) override {
        throw Failure{};
    }

    // Default to the nonzero query branch. Connected cases use the caches or reader.
    std::uint8_t query_41b72a10_byte_13c(U) override {
        event("feedback-query");
        return closed_reader ? 0u : 1u;
    }

    U owner_base() override {
        if (closed_reader)
            return 0x1A00000u;
        throw Failure{};
    }

    void collect_414c3840(U slot, fc::TargetFeedbackPointerVector& output, U object,
                          U optional) override {
        if (!closed_reader)
            throw Failure{};
        check(slot == 0x1A00000u + word(candidate, 0x4C) * 68u && object == frame_base - 8u &&
                  optional == 0,
              "closed reader actual collection inputs differ");
        ++reader_collections;
        output = {}; // Explicit authored empty actual-callee input, not a reader decision.
    }

    U read_word(U address) override { return get(address); }

    std::uint8_t read_byte(U address) override { return cell(address); }

    void write_word(U address, U value) override { put(address, value); }

    void release_41da7be5(U, U) override { throw Failure{}; }

    U peb_object() override { return peb; }

    std::int32_t tls_epoch() override { return 0; }

    fc::TargetFeedbackQueryResult query_virtual20(U receiver, U target) override {
        if (!closed_reader)
            throw Failure{};
        check(receiver == 0x5325D3E8u && target == 3, "closed reader actual virtual query differs");
        return {0, std::nullopt};
    }

    std::uint8_t gate_41b71c70() override {
        if (recovered_banks)
            return 0;
        throw Failure{};
    }

    U selection_41348a60(U, U, U) override { throw Failure{}; }

    std::uint8_t predicate_413353e0(U, U) override { throw Failure{}; }

    U entity_413130e0(U property) override {
        if (!closed_reader)
            throw Failure{};
        check(property == actor + 0x100, "closed reader actual entity property differs");
        return actor;
    }

    void update_413fd8f0(U object, U receiver, U entity, U worker) override {
        if (!closed_reader)
            throw Failure{};
        check(object == frame_base - 8u && receiver == actor && entity == actor &&
                  worker == reference_address,
              "closed reader actual update inputs differ");
        put(object + 0x48, 0);
    }

    std::uint16_t classify_float_bits(U value) override {
        if (!closed_reader)
            throw Failure{};
        check(std::isfinite(std::bit_cast<float>(value)),
              "closed reader finite fixture domain differs");
        return 0;
    }

    U fmod_return_bits(double value, double modulus) override {
        if (!closed_reader)
            throw Failure{};
        return bits(static_cast<float>(std::fmod(value, modulus)));
    }

    U atan2_return_bits(double y, double x) override {
        if (!closed_reader)
            throw Failure{};
        reader_atan_arguments = {y, x};
        return bits(static_cast<float>(std::atan2(y, x)));
    }

    void grow_insert_412f0f50(fc::TargetFeedbackPointerVector&, U, U) override { throw Failure{}; }

    void append_41335240(fc::TargetFeedbackPointerVector&, fc::TargetFeedbackWordSource) override {
        throw Failure{};
    }

    void destroy_412a25c0(fc::TargetFeedbackPointerVector&) override { throw Failure{}; }
};

struct PreparationBackend final : fc::CandidatePrimitiveStorageEffects,
                                  fc::CandidateHistoryEffects,
                                  fc::CandidateEntryStateEffects {
    Fixture& f;
    std::optional<fc::PointWorkerEntryPreparationContext> context;
    std::vector<std::array<U, 3>> frames, copies;
    std::vector<std::array<U, 2>> history_pairs;
    std::vector<std::array<U, 4>> bank_arguments;
    static constexpr U output = 0x1220000;
    std::array<fc::PointRayPrimitive, 5> banks{};
    static constexpr U policy_output = 0x1230000;
    std::array<fc::PointRayPrimitive, 4> policy_banks{};

    struct LastRowRejected {};

    bool reject_last{};
    std::vector<U> extra_operands;
    unsigned providers{}, lookups{}, indexes{}, process_indexes{}, engines{}, trig{};
    U integer_result{}, actor_index{1};
    unsigned history_reads{}, time_queries{};
    fc::PointWorkerFinalInputs* history_inputs{};
    fc::CandidateCollectionCallFrame entry_frame{};
    bool missing_inputs{}, missing_child{}, fail_trig{};
    std::function<void()> on_engine, on_process, on_integer;
    std::array<std::uint8_t, 8> copied_arguments{};
    std::array<U, 4> prefix{};
    static constexpr U entity_list = 0x1500000, entity_table = 0x1510000, masks = 0x1600000,
                       engine = 0x1700000, engine_table = 0x1710000, network_table = 0x820000;
    static constexpr U prepare_stack = Fixture::frame_base - 0x130u;

    explicit PreparationBackend(Fixture& fixture) : f(fixture) {
        f.recovered_preparation = true;
        f.memory.at(Fixture::entry).resize(0xF100, 0);
        constexpr U bottom = Fixture::frame_base - 0x4000u;
        f.add(bottom, 0x4000);
        std::fill(f.memory.at(bottom).begin(), f.memory.at(bottom).end(), std::uint8_t{0xA5});
        f.add(0x7FFE0000u, 0x400);
        f.add(network_table, 0x40);
        f.put(network_table + 0x28, 0xABCDEF12u);
        f.add(0x1800000u, 0x300);
        f.put(Fixture::actor, 0x1800000u);
        f.put(0x1800278u, 0x55556666u);
        f.add(entity_list, 4);
        f.add(entity_table, 0x20);
        f.put(entity_list, entity_table);
        f.put(entity_table + 0xC, 0x11112222u);
        f.add(engine, 4);
        f.add(engine_table, 0x200);
        f.put(engine, engine_table);
        f.put(engine_table + 0x174, 0x33334444u);
        f.add(masks, 0x400);
        f.put(masks, 0x7FF00);
        f.preparation_operands.emplace(0x41400188u, entity_list);
        f.preparation_operands.emplace(0x413F3DDEu, entity_list);
        f.put(0x424B004Cu, 0x1400000u);
        f.put(0x42518540u, 0);
        f.put(0x42508430u, 0);
        f.put(Fixture::actor_cell, Fixture::actor);
        f.put(Fixture::clock + 0x18, 64);
        f.put(Fixture::actor + 8, network_table);
        f.put(Fixture::entry + 0x3C, 1);
        f.put(0x424F6398u, 0x280);
        f.put(0x424B03D0u, 0x284);
        f.put(0x42500658u, 0x290);
        f.put(0x425008D0u, 0x294);
        f.put(0x424F4B24u, 0x2A0);
        f.put(0x425006E8u, 0x2B0);
        f.put(0x42500650u, 0x2D0);
        f.put(0x424FDD7Cu, 0x2E0);
        f.put(0x42506C8Cu, 0x2F0);
        f.put(Fixture::metadata + 0x9C, 1);
        f.memory.at(Fixture::metadata_cell_token).resize(0x40, 0);
        f.put(Fixture::metadata_cell_token + 0x30, masks);
        f.cell(0x424B34C8u + 72u) = 1;
        for (U i = 0; i < 12; ++i)
            f.put(Fixture::entry + 0xC0 + i * 4, 0);
        f.put(Fixture::entry + 0xC0, bits(1));
        f.put(Fixture::entry + 0xD4, bits(1));
        f.put(Fixture::entry + 0xE8, bits(1));
        f.put(Fixture::entry + 0xEC, bits(10));
        f.put(prepare_stack + 0xF0, 0x7FC01234u);
        f.put(prepare_stack + 0xF4, 0xA1B2C355u);
        f.preparation_inputs = [&](fc::PointWorkerEntryPreparationContext value) {
            return inputs(value);
        };
    }

    ~PreparationBackend() { f.addressed_alias = {}; }

    fc::PointWorkerEntryPreparationInputs inputs(fc::PointWorkerEntryPreparationContext value) {
        ++providers;
        context.emplace(value);
        f.addressed_alias = [&](U token, U count) { return context_bytes(token, count); };
        check(value.parent_stack == Fixture::frame_base &&
                  value.outgoing_token == value.parent_stack - 8,
              "real preparation context lost actual parent/outgoing token");
        check(value.candidate_token == Fixture::candidate_address && &value.candidate == &f.candidate &&
                  value.original_candidate_token == Fixture::candidate_address &&
                  &value.original_candidate == &f.candidate,
              "real preparation context lost captured/original candidate identity");
        const auto outgoing = value.caller_stack.bind_bytes(value.outgoing_token, 8);
        std::copy(outgoing.begin(), outgoing.end(), copied_arguments.begin());
        prefix = {word(value.parent_data, 0xC), word(value.parent_data, 0x1C8),
                  word(value.parent_data, 0x1CC), f.get(Fixture::entry + 0xB4)};
        check(word(copied_arguments, 0) == bits(1) && word(copied_arguments, 4) == 0xA5A5A501u,
              "real preparation failed full two-DWORD MOVSD/raw-option copy");
        if (missing_inputs)
            return f.fc::PointWorkerEffects::entry_preparation_inputs_413f3ac0(value);
        return {{prepare_stack, Fixture::frame_base - 0x10u}, *this, *this, *this};
    }

    std::optional<std::span<std::uint8_t>> context_bytes(U token, U count) {
        if (context) {
            const auto project =
                [&](U base, std::span<std::uint8_t> bytes) -> std::optional<std::span<std::uint8_t>> {
                const U delta = token - base;
                if (delta <= bytes.size() && count <= bytes.size() - delta)
                    return bytes.subspan(delta, count);
                return std::nullopt;
            };
            const U delta = token - context->outgoing_token;
            if (delta < 8 || (count == 0 && delta == 8) || (context->outgoing_token - token) < count)
                return context->caller_stack.bind_bytes(token, count);
            if (auto result = project(context->parent_stack, context->parent_data))
                return *result;
            if (auto result = project(context->candidate_token, context->candidate))
                return *result;
            if (auto result = project(context->original_candidate_token, context->original_candidate))
                return *result;
            if (f.recovered_banks) {
                for (U slot = 0; slot < banks.size(); ++slot)
                    if (auto result = project(output + slot * 0x100u, banks[slot]))
                        return *result;
                if (f.live_policy)
                    for (U slot = 0; slot < policy_banks.size(); ++slot)
                        if (auto result = project(policy_output + slot * 0x100u, policy_banks[slot]))
                            return *result;
            }
        }
        return std::nullopt;
    }

    std::span<std::uint8_t> bind_bytes(U token, U count) override {
        if (missing_child && token == prepare_stack + 0xF0)
            throw Failure{};
        if (auto result = context_bytes(token, count))
            return *result;
        auto it = f.memory.upper_bound(token);
        if (it == f.memory.begin())
            throw Failure{};
        --it;
        const U delta = token - it->first;
        if (delta > it->second.size() || count > it->second.size() - delta)
            throw std::runtime_error("missing preparation bytes at " + std::to_string(token) + " for " +
                                     std::to_string(count));
        return {it->second.data() + delta, count};
    }

    U get(U token) { return word(bind_bytes(token, 4), 0); }

    void write_bytes(U token, std::span<const std::uint8_t> bytes) override {
        if (reject_last && token == policy_output + 3 * 0x100u)
            throw LastRowRejected{};
        fc::CandidateStorageEffects::write_bytes(token, bytes);
    }

    void put(U token, U value) {
        auto bytes = bind_bytes(token, 4);
        store(bytes, 0, value);
    }

    U allocate_41da7b7c(U) override { throw Failure{}; }

    U allocate_aligned_41da7bac(U, U) override { throw Failure{}; }

    void fill_4200cf20(U, U, U) override { throw Failure{}; }

    void copy_4200c9a0(U to, U from, U count) override {
        copies.push_back({to, from, count});
        auto src = bind_bytes(from, count), dst = bind_bytes(to, count);
        std::memmove(dst.data(), src.data(), count);
    }

    void dispose_41da7be5(U, U) override { throw Failure{}; }

    void dispose_aligned_41da7bf3(U, U, U) override { throw Failure{}; }

    fc::CandidateCollectionCallFrame frame_for_call(U callee, U site, U parent) override {
        frames.push_back({callee, site, parent});
        const auto aligned = [](U bp, U amount) { return ((bp - 12u) & ~15u) - amount; };
        if (callee == 0x413F3AC0u) {
            check(site == 0x4148C130u || site == 0x413F89EBu, "unexpected bank History caller");
            const U args = site == 0x4148C130u ? parent - 8u : parent;
            history_pairs.push_back({get(args), get(args + 4)});
            return {aligned(args - 8u, 0x110), args - 8u};
        }
        if (callee == 0x413F89C0u) {
            check(site == 0x4148C173u && parent == Fixture::frame_base - 0x100u,
                  "unexpected selector frame");
            return {parent - 0x2Cu, 0};
        }
        if (callee == 0x41343D00u) {
            check(site == 0x4148C1A0u && parent == Fixture::frame_base - 0x100u,
                  "unexpected primitive bank frame");
            bank_arguments.push_back(
                {get(parent - 16), get(parent - 12), get(parent - 8), get(parent - 4)});
            return {parent - 0xB8u, 0};
        }
        if (callee == 0x413FFE80u) {
            const U bp = parent - 0x10u;
            entry_frame = {aligned(bp, 0x100), bp};
            return entry_frame;
        }
        if (callee == 0x414F2D80u) {
            check(site == 0x41400390u, "unexpected time getter caller");
            return {parent - 0x28u, parent - 8u};
        }
        if (callee == 0x41B65AC0u) {
            const U bp = parent - 0x14u;
            return {aligned(bp, 0xB0), bp};
        }
        if (callee == 0x41B6D170u) {
            const U bp = parent - 0x14u;
            return {aligned(bp, 0x140), bp};
        }
        if (callee == 0x41574070u)
            return {parent - 0x9Cu, 0};
        throw Failure{};
    }

    U thread_epoch(U tls) override {
        check(tls == 0, "real preparation shared TLS input differs");
        return 0;
    }

    U peb_object() override { return Fixture::peb; }

    U actor_index_virtual28(U receiver) override {
        check(receiver == Fixture::actor + 8, "real preparation actor receiver differs");
        ++indexes;
        return actor_index;
    }

    U actor_index_virtual28_from_vtable(U receiver, U table) override {
        check(table == get(receiver), "real preparation captured table differs");
        return actor_index_virtual28(receiver);
    }

    U integer_virtual34(U receiver) override {
        check(receiver == 0x1900000u, "real suppression convar receiver differs");
        if (on_integer)
            on_integer();
        return integer_result;
    }

    U float_virtual30_return_bits(U) override { throw Failure{}; }

    U context_41343b20(U index) override {
        check(index == actor_index, "real preparation context index differs");
        return get(0x424F45B0u + index * 4u);
    }

    // EntryTest has already stored both arguments on this frame. Issue
    // the two calls at their physical sites and use the returned EAX.
    U history_index_413341e0(U delta, U index) override {
        using R = fc::CandidateNativeRegister;
        const auto s = entry_frame.stack_base;
        check(history_inputs && index == actor_index && delta == 1 && history_reads == 0 &&
                  get(s - 8) == delta && get(s - 4) == index,
              "entry test lost the two history arguments");
        auto& abi = history_inputs->abi;
        const U receiver = get(s + 0x34), tick = get(receiver + 0x4C);
        abi.define_register(R::Esp, s - 8);
        abi.define_register(R::Ebp, entry_frame.frame_pointer);
        abi.define_register(R::Esi, s);
        abi.define_register(R::Edi, tick + delta);
        abi.define_register(R::Ebx, get(s + 0xC));
        abi.define_register(R::Ecx, delta);
        abi.define_register(R::Eax, receiver);
        abi.define_register(R::Edx, tick);
        abi.define_exception_chain_head(s + 0xF0);
        const auto call = abi.begin_call(0x414002A4u, 5);
        fc::adjust_candidate_history_index_with_abi_baseline_ordinary(
            call, abi, *this, history_inputs->components.index, f);
        abi.reg(R::Esp) += 8;
        check(abi.reg(R::Esp).read() == s && get(s - 12) == 0x414002A9u,
              "entry index changed its plain return");
        return abi.reg(R::Eax).read();
    }

    U history_4135f0e0(U receiver, U index) override {
        using R = fc::CandidateNativeRegister;
        const auto s = entry_frame.stack_base;
        check(history_inputs && receiver == Fixture::context && index == 1 && ++history_reads == 1 &&
                  get(s - 4) == index,
              "entry history was not reused");
        auto& abi = history_inputs->abi;
        abi.reg(R::Ecx) = receiver;
        abi.reg(R::Esp) -= 4;
        const auto call = abi.begin_call(0x414002B8u, 5);
        auto& components = history_inputs->components;
        fc::find_candidate_history_with_abi_baseline_ordinary(call, abi, *this, components.lookup,
                                                              components.generator, f);
        check(abi.reg(R::Esp).read() == s && get(s - 8) == 0x414002BDu && abi.reg(R::Esi).read() == s &&
                  abi.reg(R::Eax).read() == get(receiver + 0xF3Cu),
              "entry lookup lost the selected record or RET4");
        return abi.reg(R::Eax).read();
    }

    U fallback_414f2d80_eax() override { throw Failure{}; }

    void format_41bc0660(U, U, U, U) override { throw Failure{}; }

    void fill_4200cf20(U, std::uint8_t, U) override { throw Failure{}; }

    std::uint8_t test_413ffe80_al(U, U, U, fc::CandidateStorageEffects&) override { throw Failure{}; }

    void state_41b65ac0(U, U, U, U, fc::CandidateStorageEffects&) override { throw Failure{}; }

    void process_41b6d170(U, U, U, U, fc::CandidateStorageEffects&) override { throw Failure{}; }

    U query_413130e0(U object) override {
        check(object == Fixture::actor + 0x100u && history_reads == 1 && ++time_queries == 1,
              "entry test time getter used a different local property");
        return Fixture::actor;
    }

    U conversion_414f2a50(U object) override {
        check(object == Fixture::actor && time_queries == 1, "entry time conversion changed receiver");
        return 64;
    }

    U entity_virtual0c(U, U) override { throw Failure{}; }

    U entity_virtual0c_from_target(U receiver, U target, U index) override {
        check(receiver == entity_list && target == 0x11112222u && index == actor_index,
              "real preparation actual entity target differs");
        ++lookups;
        return Fixture::actor;
    }

    std::uint8_t actor_virtual278_al(U actor) override {
        check(actor == Fixture::actor, "real preparation actor gate differs");
        return 1;
    }

    U fmod_42031040_binary32(double, double) override { throw Failure{}; }

    U sin_420338d0_binary32(double value) override {
        ++trig;
        if (fail_trig)
            throw Failure{};
        return bits(static_cast<float>(std::sin(value)));
    }

    U cos_42030390_binary32(double value) override {
        ++trig;
        if (fail_trig)
            throw Failure{};
        return bits(static_cast<float>(std::cos(value)));
    }

    std::uint64_t atan2_4202f7d0_binary64(double, double) override { throw Failure{}; }

    U atan2_4202f7d0_binary32(double, double) override { throw Failure{}; }

    U instruction_operand_word(U cell) override {
        extra_operands.push_back(cell);
        check(cell == 0x41B664BCu, "real state consumed unexpected operand");
        return engine;
    }

    U actor_index_virtual28_from_target(U receiver, U table, U target) override {
        check(receiver == Fixture::actor + 8 && table == network_table && target == 0xABCDEF12u,
              "real processor captured target differs");
        ++process_indexes;
        if (on_process)
            on_process();
        return actor_index;
    }

    U convar_integer_virtual34_from_target(U, U, U) override { throw Failure{}; }

    std::uint8_t engine_virtual174_al_from_target(U receiver, U table, U target) override {
        check(receiver == engine && table == engine_table && target == 0x33334444u,
              "real state engine target differs");
        ++engines;
        if (on_engine)
            on_engine();
        return 1;
    }
};

void full_center_pipeline() {
    Fixture f;
    f.run();
    check(f.factor_calls == 10, "all eleven factor kinds did not execute");
    const std::array<float, 11> factors{1, 8, 1, 1.25f, 1, 1, .75f, .75f, 1, 1, 1};
    for (std::size_t i = 0; i < factors.size(); ++i)
        check(word(f.candidate, 0x20 + 4 * i) == bits(factors[i]), "factor bank differs");
    check(f.kinds == std::vector<U>{1} && f.allocations.size() == 1 && f.disposals.size() == 1,
          "real center constructor/selection/release differs");
    check(f.sites ==
              std::vector<fc::PointWorkerCalculatorSite>{fc::PointWorkerCalculatorSite::GeneratedPoint},
          "normal point call site differs");
    check(f.scalar_calls == 1 && f.candidate[0xC0] == 1,
          "real calculator/reducer chain did not select point");
    check(word(f.candidate, 0xF0) == 50 && word(f.candidate, 0xEC) == 2 && word(f.candidate, 0xE8) == 2,
          "worker averages/quantity summaries differ");
    check(f.candidate[0x91] == 1 && f.candidate[0x92] == 0,
          "center constructor flag provenance differs");
    check(f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu && f.get(Fixture::context + 0x54) == 321,
          "entry/context connected writes differ");
}

void row_order_and_failure_prefix() {
    Fixture f;
    store(f.candidate, 0x58, 0x3F);
    f.angular_pass = false;
    f.run();
    const std::vector<U> expected{3, 4, 6, 1, 8, 7, 10, 9, 12, 11, 15, 17, 16, 18};
    check(f.kinds == expected, "literal fourteen-row order differs");
    check(f.scalar_calls == 0 && f.candidate[0xC0] == 0, "failed angular gate entered scalar/reducer");
    check(f.allocations.size() == 1 && f.disposals.size() == 1,
          "one retained vector was not reused between rows");
    Fixture early;
    early.candidate[0x1D] = 1;
    early.candidate[0x1E] = 1;
    early.put(0x424B1C9Cu, 1);
    early.run();
    check(early.allocations.empty() && early.kinds.empty() && word(early.candidate, 0x20) == bits(1),
          "prepass/early-return skipped prior factor/stage writes or generated points");
    Fixture lazy;
    lazy.candidate[0x1E] = 1;
    lazy.run();
    check(lazy.scalar_calls == 1, "1E was read without 1D gate");
    for (const std::string fail :
         {"prepare-entry", "prepare-first", "prepare-second", "feedback-query", "prepare-final",
          "policy", "prescreen", "allocate", "scratch", "scalar", "dispose"}) {
        Fixture x;
        x.hook = [&](const std::string& event) {
            if (event == fail)
                throw Failure{};
        };
        bool caught = false;
        try {
            x.run();
        } catch (const Failure&) {
            caught = true;
        }
        check(caught && x.events.back() == fail,
              "dependency failure was swallowed or followed by cleanup");
        check(word(x.candidate, 0x24) == bits(8) && x.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
              "later failure rolled back setup writes");
        if (fail == "dispose")
            check(x.candidate[0xC0] == 1 && word(x.candidate, 0xEC) == 2,
                  "failure at normal release rolled back selected point/summaries");
    }
}

void prepass_centroid_and_live_storage() {
    Fixture f;
    f.candidate[0x1D] = 1;
    f.put(0x42502BD4u, bits(11));
    f.put(0x42505208u, bits(1));
    for (U i = 0; i < 9; ++i)
        f.put(0x42505230u + i * 8, bits(1));
    f.put(Fixture::profile + 0x605C, 1); // Real box generator adds both X endpoints.
    bool checked_generator = false, checked_centroid = false;
    f.hook = [&](const std::string& event) {
        if (event == "probe") {
            check(word(f.retained_accumulator, 0) == Fixture::frame_base + 0x30 &&
                      word(f.retained_accumulator, 4) == Fixture::frame_base + 0x50 &&
                      word(f.retained_accumulator, 8) == Fixture::frame_base + 0x1F8 &&
                      word(f.retained_accumulator, 12) == Fixture::frame_base + 0xA0,
                  "prepass pointer context did not overwrite actual retained formatter bytes");
        }
        if (event == "prescreen" && f.sites.size() >= 1) {
            check(word(f.retained_counter, 0) == 0 &&
                      word(f.retained_accumulator, 0) == Fixture::candidate_address,
                  "real frame count/candidate-pointer setup was hidden from retained view");
            check(word(f.retained_upper, 0) == Fixture::frame_base + 0x70 &&
                      word(f.retained_upper, 4) == Fixture::frame_base + 0x80,
                  "reducer context pointer stores did not share actual upper-bound storage");
        }
        if (event == "scalar" && f.sites.back() == fc::PointWorkerCalculatorSite::GeneratedPoint) {
            const auto begin = word(f.retained_lower, 0), end = word(f.retained_lower, 4);
            check(begin != 0 && end - begin == 240,
                  "generator descriptor changes were delayed outside shared POD storage");
            // Dirty the trace bytes that the centroid will reuse. The last
            // byte lies just beyond the zero store at frame +B7.
            store(f.retained_trace, 0x24, 0xE7E6E5E4u);
            f.scalar_bits = bits(20);
            checked_generator = true;
        }
        if (event == "angular" && f.sites.back() == fc::PointWorkerCalculatorSite::Centroid) {
            const auto& point = f.observed_points.back();
            check(word(point, 0x24) == 0xE7000000u && point[0x21] == 0 && point[0x22] == 1,
                  "centroid must clear through +26 and retain trace byte +27");
            check(word(f.retained_counter, 0) == 3,
                  "real reducer count writes were not live before centroid calculation");
            check(word(f.observed_points.back(), 0) == bits(16.25f),
                  "three-point selected midpoint differs");
            check(word(f.retained_trace, 0x50) == f.trace_tail_after_backend,
                  "centroid touched trace tail outside point");
            check(f.candidate[0xC0] && f.candidate[0x95] == 1 && !f.candidate[0x96] &&
                      !f.candidate[0x97],
                  "generated winner lost its pose byte or retained dirty point bytes");
            f.candidate[0x96] = 0xD6;
            f.scalar_bits = bits(100); // Make the centroid replace the generated winner.
            checked_centroid = true;
        }
    };
    f.run();
    check(f.probe_calls == 1 && f.trace_calls == 1,
          "first unobstructed prepass probe did not stop immediately");
    check(std::count(f.sites.begin(), f.sites.end(), fc::PointWorkerCalculatorSite::ReferencePrepass) ==
              1,
          "prepass did not use actual option1 calculator only through first eligible point");
    check(std::count(f.sites.begin(), f.sites.end(), fc::PointWorkerCalculatorSite::GeneratedPoint) ==
                  3 &&
              checked_generator && checked_centroid,
          "real main points/inline centroid or alias observers were not exercised");
    check(f.candidate[0x92] == 1 && f.candidate[0x95] == 1 && !f.candidate[0x96] &&
              f.candidate[0x97] == 0xE7,
          "centroid replacement must copy the pose byte, cleared +26 and retained +27");
    check(f.disposals.size() >= 2 && f.disposals.back()[0] != f.disposals.front()[0],
          "prepass and main allocations were not independently released");
    Fixture missing;
    missing.candidate[0x1D] = 1;
    missing.put(0x42502BD4u, bits(11));
    missing.put(0x42505208u, bits(1));
    missing.put(0x42505230u, bits(1));
    missing.put(Fixture::profile + 0x605C, 1);
    missing.hook = [&](const std::string& event) {
        if (event == "angular" && missing.sites.back() == fc::PointWorkerCalculatorSite::Centroid) {
            check(word(missing.retained_counter, 0) == 3 && missing.retained_trace[0x22] == 1 &&
                      missing.retained_trace[0x27] == 0xA5,
                  "throw did not observe exact published centroid/counter prefix");
            throw Failure{};
        }
    };
    bool caught = false;
    try {
        missing.run();
    } catch (const Failure&) {
        caught = true;
    }
    check(caught && missing.events.back() == "angular" && missing.disposals.size() >= 1,
          "centroid exception rolled back writes or invented final disposal");
}

void row_selection_boundaries() {
    // Enumerate stable inputs from the independent flag groups. Keep the
    // prescreen below +54 so only the submitted row kinds are observed.
    for (U mask = 0; mask < 64; ++mask) {
        for (int limit = -1; limit <= 19; ++limit) {
            for (const bool stop : {false, true}) {
                Fixture f;
                f.prescreen_bits = bits(0);
                store(f.candidate, 0x58, mask | 0xFFFF0000u);
                f.cell(Fixture::entry + 0xA5) = static_cast<std::uint8_t>(stop);
                f.put(Fixture::metadata + 0x204, static_cast<U>(limit));
                std::vector<U> expected;
                const auto group = [&](U bit, std::initializer_list<int> rows) {
                    if (mask & bit)
                        for (int row : rows)
                            if (row < limit)
                                expected.push_back(row == 0 ? 1u : static_cast<U>(row));
                };
                group(4, {3});
                group(2, {4, 6});
                group(1, {0});
                if (!stop || limit <= 8 || expected.empty()) {
                    group(16, {8, 7, 10, 9});
                    group(32, {12, 11});
                    group(8, {15, 17, 16, 18});
                }
                f.run();
                check(f.kinds == expected && f.sites.empty(),
                      "stable row list differs at a mask, metadata limit or stop boundary");
            }
        }
    }

    // Selector 8 precedes 7. Only an in-range 8 can stop a nonempty list.
    struct Limit {
        U count, mask;
        std::vector<U> expected;
    };

    const Limit limits[] = {{8, 0x3F, {3, 4, 6, 1, 7}}, {9, 0x3F, {3, 4, 6, 1}}, {9, 0x10, {8, 7}}};
    const auto flag = "byte:" + std::to_string(Fixture::entry + 0xA5);
    for (const auto& item : limits) {
        Fixture f;
        f.angular_pass = false;
        store(f.candidate, 0x58, item.mask);
        f.cell(Fixture::entry + 0xA5) = 1;
        f.put(Fixture::metadata + 0x204, item.count);
        f.run();
        check(f.kinds == item.expected, "selector 8 stopped the wrong row list");
        check(std::count(f.events.begin(), f.events.end(), flag) == (item.count == 8 ? 0 : 1),
              "selector 8 read A5 outside its metadata limit or skipped an in-range read");
    }

    // The initial integer call precedes selection. The second call sees
    // selector 3 with its mask already saved. Later selectors see both edits.
    Fixture live;
    live.angular_pass = false;
    store(live.candidate, 0x58, 4);
    live.put(0x42500A10u, Fixture::clock);
    unsigned calls{};
    live.hook = [&](const std::string& event) {
        if (event == "integer" && ++calls == 2) {
            store(live.candidate, 0x58, 0x10);
            live.put(Fixture::metadata + 0x204, 8);
        }
    };
    live.run();
    check(calls == 6 && live.kinds == std::vector<U>({3, 7}),
          "selection lost the current mask or reused a stale mask or count on later rows");

    // The policy call separates strict selection from inclusive evaluation.
    // Keep selector 3, then move its row and lower the count to exactly 3.
    Fixture moved;
    moved.angular_pass = false;
    store(moved.candidate, 0x58, 4);
    constexpr U header = Fixture::metadata + 0x200;
    moved.put(header + 4, 4);
    moved.hook = [&](const std::string& event) {
        if (event == "policy") {
            store(moved.candidate, 0x58, 0);
            moved.put(header + 4, 3);
            moved.put(header + 8, 0x900);
            moved.put(header + 0x900 + 3 * 68 + 4, 5);
        }
    };
    moved.run();
    const auto policy = std::find(moved.events.begin(), moved.events.end(), "policy");
    check(moved.kinds == std::vector<U>{5} && moved.observed_points.size() == 1 &&
              word(moved.observed_points[0], 0x18) == 3,
          "evaluation lost the selected index or the relocated row");
    check(std::count(policy, moved.events.end(), "read:" + std::to_string(header + 4)) == 1,
          "evaluation skipped the live count at equality");
}

void native_gates_dispatch_and_lazy_reads() {
    for (U raw_timing : {0u, 1u, 0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u, 0x12345678u}) {
        Fixture f;
        store(f.candidate, 0x58, 0);
        f.run(raw_timing);
        check(f.kinds.empty() && f.sites.empty(), "empty row configuration calculated a point");
    }
    for (U count : {0u, 1u, 3u, 4u, 19u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu}) {
        Fixture f;
        f.put(Fixture::metadata + 0x204, count);
        store(f.candidate, 0x58, 5);
        f.angular_pass = false;
        f.run();
        std::vector<U> expected;
        if (std::bit_cast<std::int32_t>(count) > 3)
            expected.push_back(3);
        if (std::bit_cast<std::int32_t>(count) > 0)
            expected.push_back(1);
        check(f.kinds == expected, "row bound lost signed strict comparison");
    }
    for (U screened :
         {0u, bits(.5f), bits(1), bits(100), 0x7F800000u, 0xFF800000u, 0x7FC12345u, 0x7F812345u}) {
        Fixture f;
        f.prescreen_bits = screened;
        f.angular_pass = false;
        f.run();
        const auto value = std::bit_cast<float>(screened);
        const bool accepted = value >= 1.0f;
        check(f.allocations.empty() != accepted && f.sites.empty() != accepted,
              "prescreen JB ordered/unordered condition differs");
    }
    Fixture cached;
    cached.prescreen_bits = bits(2);
    cached.angular_pass = false;
    cached.hook = [&](const std::string& e) {
        if (e == "prescreen")
            store(cached.candidate, 0x54, 100);
    };
    cached.run();
    check(cached.allocations.size() == 1,
          "worker prescreen minimum was reread after actual helper mutation");
    Fixture override;
    store(override.candidate, 0x58, 0x3F);
    override.put(0x42500A10u, Fixture::clock);
    override.integer_value = 0xFFFFFFFFu;
    override.angular_pass = false;
    override.run();
    check(override.kinds == std::vector<U>{1}, "initial convar override did not retain only selector0");
    Fixture stop8;
    store(stop8.candidate, 0x58, 0x3F);
    stop8.cell(Fixture::entry + 0xA5) = 0xFF;
    stop8.angular_pass = false;
    stop8.run();
    check(stop8.kinds == std::vector<U>({3, 4, 6, 1}),
          "entryA5/selector8 did not finish literal-list traversal");
    for (U selector : {0u, 3u, 4u}) {
        Fixture f;
        store(f.candidate, 0x58, selector == 0 ? 1u : selector == 3 ? 4u : 2u);
        store(f.primitives[selector], 0x48, bits(2));
        f.angular_pass = false;
        f.run();
        const auto first = f.observed_points.front();
        check(word(first, 0) == bits(15) && first[0x21] == 1 && first[0x22] == 0,
              "real positive-radius generator center/flags differ");
        check(f.disposals.size() == 1, "positive-radius generator vector was not released");
    }
    Fixture headstop;
    store(headstop.candidate, 0x58, 6);
    headstop.put(Fixture::profile + 0x1031C, 2);
    headstop.angular_pass = false;
    headstop.run();
    check(headstop.kinds == std::vector<U>{3},
          "head-only mode did not finish rows after group2/3 bypass");
    Fixture headpermission;
    headpermission.put(Fixture::profile + 0x1031C, 2);
    headpermission.run();
    check(headpermission.kinds.empty(),
          "head-only setting without maskC did not finish before prescreen");
    Fixture allowed;
    allowed.put(Fixture::profile + 0x1031C, 2);
    allowed.cell(Fixture::profile + 0x10424) = 4;
    allowed.run();
    check(allowed.kinds == std::vector<U>{1}, "head-only maskC permission was ignored");
}

void explicit_domains_and_prefixes() {
    Fixture cold;
    cold.put(0x424B03A8u, 1);
    bool caught = false;
    try {
        cold.run();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && cold.factor_calls == 0 && cold.get(Fixture::entry + 0xB4) == 0,
          "cold metadata TLS guard occurred after ordinary stores");
    Fixture profile;
    profile.put(Fixture::nested + 0x2CC, 16);
    caught = false;
    try {
        profile.run();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && profile.kinds.empty() && profile.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
          "terminal reduction profile index was fabricated or prior writes lost");
    Fixture bad;
    bad.candidate[0x1D] = 1;
    bad.put(0x42502BD4u, bits(11));
    bad.put(0x42505208u, bits(1));
    bad.put(0x42505230u, bits(1));
    bad.put(Fixture::peb + 0xA8, 0x21);
    caught = false;
    try {
        bad.run();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && bad.probe_calls == 1 && bad.trace_calls == 0 && !bad.retained_trace.empty(),
          "bad environment entered trace or lost probe output prefix");
    Fixture missing;
    missing.candidate[0x1D] = 1;
    missing.put(0x42502BD4u, bits(11));
    missing.put(0x42505208u, bits(1));
    missing.put(0x42505230u, bits(1));
    missing.hook = [&](const std::string& e) {
        if (e == "frame-binding")
            throw Failure{};
    };
    caught = false;
    try {
        missing.run();
    } catch (const Failure&) {
        caught = true;
    }
    check(caught && missing.probe_calls == 0 && missing.events.back() == "frame-binding" &&
              missing.retained_lower.empty(),
          "missing native frame binding was silently supplied or later work proceeded");
}

void configure_movement(Fixture& f, bool fast) {
    f.put(0x42501CB4u, 0);
    f.type_object = Fixture::clock;
    f.cell(Fixture::clock) = 2;
    f.cell(Fixture::profile + 0x66DC) = 1;
    f.put(0x424F6398u, 0x100);
    f.cell(Fixture::local + 0x100) = 1;
    f.put(0x42505215u, 1);
    f.put(0x424B004Cu, 0x1100000);
    f.add(0x1100000 + 3 * 0x10940u, 0x10940);
    f.put(0x1100000 + 3 * 0x10940u + 0x10, 1);
    f.put(0x424B0010u, 0x400);
    f.put(Fixture::local + 0x400, bits(fast ? 5.0f : 0.0f));
    f.put(0x424B03CCu, Fixture::adjustment);
    f.put(0x424F63D8u, 0x500);
    f.put(Fixture::local + 0x500, bits(.1f));
    f.put(Fixture::adjustment + 0x230, bits(1));
    f.put(0x424F4B10u, 0x400);
    f.put(0x424F4B24u, 0x300);
    f.put(Fixture::local + 0x300, bits(10));
    f.put(Fixture::local + 0x314, bits(4));
    f.put(Fixture::local + 0x214, bits(4));
    f.put(Fixture::local + 0x218, bits(6));
    f.put(Fixture::local + 0x208, bits(-4));
    f.put(Fixture::local + 0x20C, bits(-6));
    f.put(Fixture::local + 0x210, bits(-8));
    store(f.candidate, 0x58, 0); // No main point rows are needed for ray observation.
}

void movement_rays_and_history_modes() {
    Fixture slow;
    configure_movement(slow, false);
    slow.run();
    check(slow.adjust_option == 0 && slow.adjusted_reference == fc::PointScalarBits3{0, 0, bits(64)} &&
              slow.adjusted_direction == fc::PointScalarBits3{},
          "slow reference offset/direction/option differs");
    check(slow.trace_calls == 0, "slow reference path unexpectedly traced");
    for (U raw_flags : {0u, 1u, 4u, 8u, 0x10u, 0x200u, 0x400u, 0x800u, 0xFFFFFFFFu}) {
        Fixture f;
        configure_movement(f, true);
        f.put(0x424F4B10u, raw_flags);
        f.run();
        const bool accepted = (raw_flags & 0x618u) != 0;
        check((f.trace_calls != 0) == accepted, "folded fast movement mask differs");
        if (accepted) {
            check(f.adjust_option == 1 && f.adjusted_reference == fc::PointScalarBits3{bits(4), 0, 0},
                  "fast uncollided reference or option differs");
            check(word(f.observed_ray, 0) == 0 && word(f.observed_ray, 4) == 0 &&
                      word(f.observed_ray, 8) == 0,
                  "fast hull start differs from midpoint bounds");
            check(word(f.observed_ray, 0x10) == bits(4) && word(f.observed_ray, 0x14) == 0 &&
                      word(f.observed_ray, 0x18) == 0,
                  "fast hull delta differs");
            check(word(f.observed_ray, 0x30) == bits(4) && word(f.observed_ray, 0x34) == bits(6) &&
                      word(f.observed_ray, 0x38) == bits(8) && f.observed_ray[0x44] == 0 &&
                      f.observed_ray[0x45] == 1,
                  "fast hull extents/flags differ");
        }
    }
    for (U fraction : {bits(0), bits(.5f), bits(1), bits(2), 0x7FC12345u})
        for (bool flag : {false, true}) {
            Fixture f;
            configure_movement(f, true);
            f.trace_fraction = fraction;
            f.trace_startsolid = static_cast<std::uint8_t>(flag ? 0xFF : 0);
            f.run();
            const bool collided = std::bit_cast<float>(fraction) < 1.0f || flag;
            check(f.adjust_option == static_cast<U>(!collided),
                  "movement fraction/flag unordered collision condition differs");
            check(f.adjusted_reference[0] == (collided ? 0u : bits(4)),
                  "collided trace endpoint was not used lazily");
        }
    Fixture fallback;
    configure_movement(fallback, true);
    fallback.put(Fixture::local + 0x300, 0);
    fallback.run();
    check(fallback.adjusted_direction == fc::PointScalarBits3{bits(1), 0, 0},
          "zero origin delta did not normalize live velocity fallback");
    for (bool exempt : {false, true}) {
        Fixture f;
        store(f.candidate, 0x58, 6);
        f.put(Fixture::profile + 0x1031C, 2);
        f.put(Fixture::profile + 0x10424, 1);
        f.cell(Fixture::entry + 0xB1) = static_cast<std::uint8_t>(exempt ? 1 : 0);
        f.angular_pass = false;
        f.run();
        check(f.kinds == (exempt ? std::vector<U>{3, 4, 6} : std::vector<U>{3}),
              "entryB1 history exemption changed head-only reduction mode incorrectly");
    }
    for (U numerator : {0u, 8u, 9u, 10u}) {
        Fixture f;
        store(f.candidate, 0x58, 6);
        f.put(Fixture::profile + 0x1031C, 2);
        f.put(Fixture::profile + 0x10424, 1);
        f.put(Fixture::entry + 0x18, bits(2));
        f.put(0x424B004Cu, 0x1100000);
        f.add(0x1100000 + 3 * 0x10940u, 0x10940);
        f.put(Fixture::context + 0xB0, 1);
        f.put(Fixture::context + 0x14, 10);
        f.put(Fixture::context + 0x10, numerator);
        f.hook = [&](const std::string& e) {
            if (e == "prepare-final")
                store(f.candidate, 0xE4, 1);
        };
        f.angular_pass = false;
        f.history_result = 0;
        f.history_token = Fixture::entry;
        f.run();
        check(f.kinds == (numerator >= 9 ? std::vector<U>{3, 4, 6} : std::vector<U>{3}),
              "native double 100*current/total ratio or ninety-percent threshold differs");
    }
}

void general_centroid_and_quantity_extremes() {
    Fixture f;
    store(f.primitives[0], 0x48, bits(2));
    f.put(Fixture::profile + 0x605C, 1);
    store(f.reference, 8, bits(20));
    bool centroid = false;
    f.hook = [&](const std::string& e) {
        if (e == "scalar")
            f.scalar_bits = bits(std::ldexp(1.0f, static_cast<int>(f.scalar_calls) - 1));
        if (e == "angular" && f.sites.back() == fc::PointWorkerCalculatorSite::Centroid) {
            const auto& all = f.observed_points;
            check(all.size() >= 5,
                  "general centroid did not follow at least four real generated points");
            const auto& center = all.front();
            const auto& penultimate = all[all.size() - 3];
            const auto& last = all[all.size() - 2];
            for (U i = 0; i < 3; ++i) {
                volatile float first =
                    std::bit_cast<float>(word(center, 4 * i)) + std::bit_cast<float>(word(last, 4 * i));
                volatile float sum = first + std::bit_cast<float>(word(penultimate, 4 * i));
                volatile float expected = sum * (1.0f / 3.0f);
                check(word(all.back(), 4 * i) == bits(expected),
                      "general ranked-two centroid operand/grouping differs");
            }
            check(all.back()[0x27] == 0xA5 && all.back()[0x22] == 1,
                  "general centroid did not retain incoming trace scratch gap");
            centroid = true;
        }
    };
    f.run();
    check(centroid && f.observed_points.size() == 8,
          "real capsule surface generator/general centroid path not exercised");
    for (U base : {0u, 1u, 99u, 100u, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu}) {
        Fixture x;
        store(x.candidate, 0x50, base);
        x.run();
        const auto numerator = std::bit_cast<std::int32_t>(base + 49u);
        const auto quotient = numerator / 50;
        const auto expected = quotient >= 2 ? static_cast<U>(quotient) : 1u;
        check(word(x.candidate, 0xEC) == expected && word(x.candidate, 0xE8) == expected,
              "wrapped signed quantity summaries or clamp-to-one differ");
    }
}

void qualified_group_stop_and_fresh_kind() {
    for (U raw_selector : {0u, 1u, 255u})
        for (U returned : {bits(99), bits(100), bits(1000), 0u, 0x7FC12345u, 0x7F800000u}) {
            Fixture f;
            store(f.candidate, 0x58, 6);
            f.candidate[0x1A] = 1;
            f.entries[0].metadata_value = 3;
            f.cell(Fixture::profile + 0x1052E) = static_cast<std::uint8_t>(raw_selector);
            f.cell(Fixture::profile + (raw_selector == 0 ? 0x1052C : 0x1052D)) = 0xFF;
            f.alternative_prescreen_bits = returned;
            f.run();
            const bool stop = returned == bits(100) || returned == bits(1000);
            check(f.kinds == (stop ? std::vector<U>{3} : std::vector<U>{3, 4, 6}),
                  "FC/group qualifier scalar conversion/ceil or CMP-SBB profile branch differs");
            check(f.candidate[0x1A] == static_cast<std::uint8_t>(stop),
                  "FC path or fresh non-group row clear changed 1A incorrectly");
        }
    Fixture active;
    store(active.candidate, 0x58, 6);
    active.candidate[0x1A] = 1;
    active.entries[0].metadata_value = 3;
    active.scalar_bits = bits(100);
    active.run();
    check(active.kinds == std::vector<U>{3} && active.candidate[0x93] != 0 &&
              active.candidate[0x95] != 0,
          "active eligible group2/3 incumbent did not stop subsequent non-group rows");
    Fixture fresh;
    fresh.hook = [&](const std::string& e) {
        if (e == "prescreen")
            fresh.put(Fixture::metadata + 0x304, 4);
    };
    store(fresh.primitives[0], 0x48, bits(2));
    fresh.angular_pass = false;
    fresh.run();
    check(fresh.observed_points.size() == 1 && fresh.allocations.size() == 1,
          "fresh post-prescreen kind did not dispatch real endpoint generator");
    Fixture notread;
    notread.hook = [&](const std::string& e) {
        if (e == "prescreen")
            notread.put(Fixture::metadata + 0x304, 0xFFFFFFFFu);
    };
    notread.angular_pass = false;
    notread.run();
    check(notread.observed_points.size() == 1,
          "nonpositive radius eagerly consumed mutated generator kind");
}

void configure_prepass(Fixture& f) {
    f.candidate[0x1D] = 1;
    f.put(0x42502BD4u, bits(11));
    f.put(0x42505208u, bits(1));
    for (U i = 0; i < 9; ++i)
        f.put(0x42505230u + i * 8, bits(1));
}

void first_pose_requests() {
    // Stop at the provider boundary. The setup here supplies the feedback
    // words explicitly. The bank fixture separately checks real cache hits.
    struct Requested {};

    struct Case {
        bool reference;
        U mask, screen, option;
        bool requested, prepass;
    };

    const Case cases[]{
        {false, 1, bits(1), 0, true, false},         {false, 1, bits(0.5f), 0, false, false},
        {false, 1, 0x7FC00001u, 0, false, false},    {false, 0, bits(1000), 0, false, false},
        {true, 1, bits(0.5f), 0, true, true},        {true, 4, bits(0.5f), 1, true, true},
        {true, 0x10, bits(0.5f), 0x101, true, true}, {true, 2, bits(1), 0, true, false},
        {true, 2, bits(0.5f), 0, false, false},      {true, 0, bits(1), 0, false, false},
    };
    for (const auto& c : cases) {
        Fixture f;
        if (c.reference)
            configure_prepass(f);
        f.prescreen_bits = c.screen;
        store(f.candidate, 0x58, c.mask);
        f.hook = [&](const std::string& event) {
            if (event == "prepare-final") {
                store(f.candidate, 0xDC, 3);
                store(f.candidate, 0xE0, c.option);
            }
        };
        const auto expected = c.option == 1 ? 4u : 3u;
        unsigned requests{};
        f.live_primitives = [&](const fc::CandidateResultRecord& record,
                                U pose) -> std::span<const fc::PointRayPrimitive> {
            ++requests;
            check(&record == &f.candidate && pose == expected && word(record, 0x134) == pose,
                  "first request did not use the published slot");
            check(f.kinds.empty() == c.prepass && f.sites.empty() && f.allocations.empty(),
                  "first pose request crossed a different prescreen or calculator boundary");
            throw Requested{};
        };
        bool stopped = false;
        try {
            f.run();
        } catch (const Requested&) {
            stopped = true;
        }
        check(stopped == c.requested && requests == U(c.requested) &&
                  word(f.candidate, 0x134) == expected,
              "first pose request ignored row mask, reference path or prescreen result");
        check(f.sites.empty() && f.allocations.empty() && f.scalar_calls == 0,
              "request-only test reached a geometry consumer");
        if (!c.requested)
            check(f.kinds.size() == (c.mask == 2 ? 2u
                                     : c.mask    ? 1u
                                                 : 0u),
                  "rejected main rows did not complete their prescreens");
    }
}

void reuse_after_ready_point() {
    Fixture f;
    store(f.candidate, 0x58, 6);
    f.candidate[0x96] = 0xD6;
    f.candidate[0x97] = 0xD7;
    U first{}, seen{};
    f.hook = [&](const std::string& event) {
        if (event == "allocate") {
            first = f.allocations.back()[0];
            f.point_slot(first).fill(0xA5);
        }
        if (event == "prescreen" && seen) {
            auto& prior = f.point_slot(first);
            if (seen == 1)
                check(prior[0x20] == 1 && word(prior, 0x3C) == bits(50),
                      "first row did not leave its point ready");
            check(prior[0x25] == 1 && !prior[0x26] && !prior[0x27],
                  "pose publication changed adjacent point bytes");
            store(prior, 0x24, 0xE7E6E5E4u); // Dirty the slot again before each in-place append.
        }
        if (event == "angular") {
            const auto& point = f.observed_points.back();
            check(!point[0x20] && word(point, 0x24) == 0 && word(point, 0x3C) == bits(-1) &&
                      word(point, 0x34) == bits(-1) && word(point, 0x40) == 0,
                  "reused vector slot did not receive a fresh point");
            f.scalar_bits = bits(seen++ == 0 ? 50.0f : -2.0f);
        }
    };
    f.run();
    check(f.kinds == std::vector<U>{3, 4, 6} && seen == 3 && f.scalar_calls == 3 &&
              f.allocations.size() == 1 && f.disposals.size() == 1,
          "three rows should reuse one point allocation");
    const auto& last = f.point_slot(first);
    check(!last[0x20] && word(last, 0x3C) == bits(-1) && word(last, 0x34) == bits(-1),
          "early rejection unexpectedly published a score or percentage");
    check(last[0x25] == 1 && !last[0x26] && !last[0x27] && f.candidate[0x95] == 1 &&
              !f.candidate[0x96] && !f.candidate[0x97],
          "the rejected slot and the first selected copy must keep +26 and +27 clear");
    check(f.candidate[0xC0] == 1 && word(f.candidate, 0xAC) == bits(50) &&
              word(f.candidate, 0xF0) == 50,
          "the selected copy and summary should retain only the first ready result");
}

void configure_two_poses(Fixture& f, U flags, const decltype(Fixture::primitives)& second) {
    configure_prepass(f);
    f.trace_fraction = bits(.5f);
    f.put(Fixture::profile + 0x1031C, 2);
    // The row filter and the reducer acquire the profile separately.
    f.put(Fixture::profile + 0x10424, flags);
    f.reducer_flags = flags;
    f.put(Fixture::entry + 0xB0, 0x20);
    store(f.candidate, 0xD8, 2);
    f.live_primitives = [&f, &second](const fc::CandidateResultRecord&, U pose) {
        return std::span<const fc::PointRayPrimitive>{pose == 1 ? second : f.primitives};
    };
}

void ready_before_weighted_update() {
    for (U flags : {4u, 8u})
        for (bool hit : {false, true}) {
            Fixture f;
            auto second = f.primitives;
            if (!hit)
                store(second[0], 0x1C, bits(100));
            configure_two_poses(f, flags, second);
            store(f.candidate, 0xF0, 0x11223344u);
            const bool selected = flags == 8 || hit;
            bool observed = false;
            f.hook = [&](const std::string& event) {
                if (event != "dispose" || f.sites.empty() ||
                    f.sites.back() != fc::PointWorkerCalculatorSite::GeneratedPoint)
                    return;
                observed = true;
                const auto& point = f.point_slot(f.disposals.back()[0]);
                check(
                    word(point, 0x1C) == 1 && point[0x20] == 1 && point[0x25] == U(hit) &&
                        word(point, 0x2C) == 1u + U(hit) && word(point, 0x34) == bits(100) &&
                        word(point, 0x3C) == bits(50),
                    "profile comparison requires a ready kind-one point with the expected pose count");
                check(f.retained_accumulator.size() > 6 && f.retained_accumulator[6] == 1 &&
                          f.retained_counter.size() >= 4 && word(f.retained_counter, 0) == 1,
                      "both profiles must count the ready point before the decision");
            };
            f.run();
            check(observed, "expected to inspect one completed row before disposal");
            check(std::count(f.sites.begin(), f.sites.end(),
                             fc::PointWorkerCalculatorSite::GeneratedPoint) == 1,
                  "both profile flags should admit exactly one generated point");
            check(f.reducer_reads == 1, "the reducer should request the profile once");
            check(f.candidate[0xC0] == U(selected) && word(f.candidate, 0xF0) == (selected ? 50u : 0u),
                  "a counted point can leave the weighted sum and selected copy untouched");
        }
}

void counted_before_first_selection() {
    using Site = fc::PointWorkerCalculatorSite;
    for (U flags : {4u, 8u}) {
        Fixture f;
        f.put(Fixture::profile + 0x605C, 1);
        store(f.reference, 4, bits(15));
        // The extra pose intersects the ray to edge 1 but misses the ray
        // to the center. Both rays still hit the primary box.
        auto second = f.primitives;
        store(second[0], 0x30, bits(17));
        store(second[0], 0x3C, bits(18));
        store(second[0], 0x34, bits(-.4f));
        store(second[0], 0x40, bits(.4f));
        configure_two_poses(f, flags, second);
        U generated{}, first{};
        bool observed = false;
        f.hook = [&](const std::string& event) {
            if (event != "angular" || f.sites.back() == Site::ReferencePrepass)
                return;
            if (f.sites.back() == Site::GeneratedPoint) {
                if (!generated)
                    first = f.allocations.back()[0];
                if (generated == 1) {
                    check(word(f.retained_counter, 0) == 1 && f.candidate[0xC0] == U(flags == 8),
                          "first ready point should count before the profile decision");
                }
                f.scalar_bits = bits(++generated <= 2 ? 50.0f : -2.0f);
                return;
            }
            observed = true;
            f.scalar_bits = bits(-2);
            const auto& center = f.point_slot(first);
            const auto& edge = f.point_slot(first + 80);
            check(center[0x20] && edge[0x20] && !center[0x25] && edge[0x25] &&
                      word(center, 0x2C) == 1 && word(edge, 0x2C) == 2,
                  "second pose did not split the two ready points");
            check(word(center, 0x3C) == bits(50) && word(edge, 0x3C) == bits(50) &&
                      word(center, 0x34) == bits(100) && word(edge, 0x34) == bits(100),
                  "the two ready points must have identical scores and percentages");
            check(f.candidate[0xC0] && word(f.retained_counter, 0) == 2,
                  "second ready point must leave an active copy and two counted results");
        };
        f.run();
        check(generated == 3 && observed && f.reducer_reads == (flags == 4 ? 2u : 1u),
              "unexpected generated, centroid or profile calls");
        check(word(f.candidate, 0xAC) == bits(50) &&
                  word(f.candidate, 0xF0) == (flags == 4 ? 25u : 50u),
              "summary must divide weighted contributions by all counted points");
    }
}

// The worker supplies fresh points. Vary the generated shape, scalar return
// and sample inputs. Read the score and ready byte after each calculation.
void spatial_after_percentage_rejection() {
    using Site = fc::PointWorkerCalculatorSite;

    struct Row {
        std::vector<int> scores;
        U ready;             // Bit i means point i gets zero sample offsets.
        std::vector<U> used; // Edge indices, in addition order after point zero.
        U summary;
        bool shifted{};
    };

    const Row cases[]{
        {{-1, -1, -1}, 0, {}, 0x11223344u},
        {{-1, 50, -1}, 0, {1}, 59},
        {{-1, -1, 50}, 0, {2}, 59},
        {{-1, 20, 80}, 0, {2}, 59},
        {{-1, 80, 20}, 4, {2}, 39},
        {{50, 80, -1}, 1, {1}, 55},
        {{-1, 80, 20, -1, -1, -1, 150}, 4, {1}, 39},
        {{-1, 20, 80, -1, -1, -1, 150}, 4, {2, 1}, 69},
        {{-1, -1, 20, -1, -1, 80, 150}, 32, {5, 2}, 69, true},
    };
    for (const auto& test : cases) {
        Fixture f;
        configure_prepass(f);
        f.trace_fraction = bits(.5f);
        f.put(Fixture::profile + 0x605C, 1);
        if (test.scores.size() > 3) {
            store(f.primitives[0], 0x48, bits(2));
            store(f.reference, 8, bits(20));
            if (test.shifted) {
                store(f.primitives[0], 0x34, bits(-1.7f));
                store(f.primitives[0], 0x40, bits(2.3f));
            }
        }
        f.spatial_groups = 1;
        f.add(0x422422B0u, 8);
        f.put(0x422422B4u, 30);
        store(f.candidate, 0x60, 100);
        store(f.candidate, 0x64, 128);
        store(f.candidate, 0xF0, 0x11223344u);
        U generated{}, first{}, sampled{}, ready{}, centroids{}, final_count = 0xFFFFFFFFu;
        f.hook = [&](const std::string& event) {
            if (event == "dispose" && first && f.disposals.back()[0] == first) {
                final_count = word(f.retained_counter, 0);
                return;
            }
            if (f.sites.empty() || f.sites.back() == Site::ReferencePrepass)
                return;
            const bool center = f.sites.back() == Site::Centroid;
            if (event == "angular") {
                const auto& point = f.observed_points.back();
                check(!point[0x20] && word(point, 0x3C) == bits(-1) && word(point, 0x34) == bits(-1),
                      "new spatial point retained score, percentage or ready byte");
                if (!center) {
                    if (!generated)
                        first = f.allocations.back()[0];
                    ++generated;
                    check(generated <= test.scores.size(), "unexpected extra point in spatial test");
                } else {
                    ++centroids;
                    check(!test.used.empty() && generated == test.scores.size(),
                          "unexpected spatial recalculation");
                    check(word(f.retained_counter, 0) == ready,
                          "unready points must not enter the reducer");
                    for (U k = 0; k < 12; k += 4) {
                        const auto component = [&](U i) {
                            return std::bit_cast<float>(word(f.point_slot(first + i * 80), k));
                        };
                        volatile float sum = component(0) + component(test.used.front());
                        if (test.used.size() == 2)
                            sum = sum + component(test.used.back());
                        const float expected = sum * (test.used.size() == 2 ? 1.0f / 3.0f : 0.5f);
                        check(word(point, k) == bits(expected),
                              "wrong spatial contributor or coordinate order");
                        if (test.shifted && k == 0) {
                            volatile float earlier = component(0) + component(2);
                            volatile float reversed = earlier + component(5);
                            check(bits(expected) == 0x41770604u &&
                                      bits(reversed * (1.0f / 3.0f)) == 0x41770606u,
                                  "the shifted capsule must distinguish both orders of addition");
                        }
                    }
                }
            }
            if (event != "scalar")
                return;
            const int score = center ? 60 : test.scores.at(generated - 1);
            f.scalar_bits = bits(score < 0 ? -2.0f : static_cast<float>(score));
            const bool pass = center || (test.ready & (1u << (generated - 1))) != 0;
            if (!center && pass)
                ++ready;
            // A missed first sample exhausts the zero miss budget. With
            // zero offsets all 30 hits qualify for the first group shortcut.
            f.put(Fixture::adjustment + 0xE8, bits(.5f));
            f.put(0x425052E4u, pass ? 0 : bits(4));
            f.put(0x425052E8u, pass ? 0 : bits(4));
            if (score > 0)
                sampled += pass ? 30 : 1;
        };
        f.run();
        check(generated == test.scores.size() && centroids == U(!test.used.empty()),
              "spatial call count differs");
        check(f.calculator_samples.size() == sampled, "unexpected number of sample ray tests");
        for (U i = 0; i < generated; ++i) {
            const auto& point = f.point_slot(first + i * 80);
            const bool pass = (test.ready & (1u << i)) != 0;
            check(word(point, 0x3C) == bits(static_cast<float>(test.scores[i])) &&
                      point[0x20] == U(pass),
                  "worker lost the distinction between score publication and eligibility");
            check(word(point, 0x34) == bits(test.scores[i] < 0 ? -1.0f
                                            : pass             ? 100.0f
                                                               : 0.0f),
                  "expected untouched, complete or rejected sample percentage");
            if (test.scores[i] == 20 || test.scores[i] == 80)
                check(word(point, 0x30) == (test.scores[i] == 20 ? 5u : 2u),
                      "unexpected quantity for edge ranking");
            for (U offset = 0x40; offset < 0x50; offset += 4)
                check(word(point, offset) == (pass ? 0xFFFFFFFFu : 0u),
                      "unexpected generated point mask");
        }
        check(final_count == ready + centroids && f.candidate[0xC0] == U(final_count != 0),
              "worker reduction count or selected point includes an unready score");
        // Binary32 60 * 0.01f * 100 rounds just below 60. The worker
        // truncates after averaging, and a zero count skips the store.
        check(word(f.candidate, 0xF0) == test.summary,
              "worker summary must average only reduced weighted scores");
    }
}

// Replay the same three complete records without recalculating their rays.
// The permutations are controlled reducer inputs, not new generator orders.
void replay_box_points(Fixture& f, U first, U gap, bool special) {
    std::array<fc::CandidatePointResult, 3> points{f.point_slot(first), f.point_slot(first + 80),
                                                   f.point_slot(first + 160)};
    std::array<U, 3> order{0, 1, 2};
    std::array<U, 3> wins{};
    const U reads = f.reducer_reads;
    do {
        fc::CandidateResultAccumulator accumulator{};
        accumulator[8] = static_cast<std::uint8_t>(special);
        fc::CandidateResultRecord candidate{};
        U count{};
        for (const auto index : order) {
            const auto outcome =
                fc::reduce_candidate_result(count, accumulator, candidate, points[index], 0x20, f);
            check(outcome != fc::CandidateResultOutcome::UnsupportedProfileIndex,
                  "unexpected terminal profile branch on replay");
        }
        const bool full_pose_wins = special && points[1][0x25];
        const auto expected = full_pose_wins || gap <= 6 ? 1u : gap > 10 ? 2u : order.back();
        check(
            count == 3 && candidate[0xC0] &&
                std::equal(points[expected].begin(), points[expected].end(), candidate.begin() + 0x70),
            "unexpected selected bytes after replaying three points");
        ++wins[expected];
    } while (std::next_permutation(order.begin(), order.end()));
    check(f.reducer_reads == reads, "replay unexpectedly consulted an external profile");
    if (special && points[1][0x25])
        check(wins == std::array<U, 3>{0, 6, 0},
              "single full-pose point must win every special-mode replay");
    else if (gap > 6 && gap <= 10)
        check(wins == std::array<U, 3>{2, 2, 2},
              "each member of the cycle should win two permutations");
}

constexpr U sample_bounds[]{0, 30, 50, 65, 77, 88, 97, 104, 112, 118, 124, 128};

void configure_sample_table(Fixture& f) {
    f.spatial_groups = 11;
    f.add(0x422422B0u, 88);
    for (U i = 0; i < 11; ++i) {
        f.put(0x422422B0u + 8 * i, sample_bounds[i]);
        f.put(0x422422B4u + 8 * i, sample_bounds[i + 1]);
    }
    f.put(Fixture::adjustment + 0xE8, bits(.5f));
}

void configure_full_sample_groups(Fixture& f, U common_extra, U gap, float offset) {
    configure_sample_table(f);
    for (U i = 0; i < 128; ++i) {
        const float x = i < 16 ? 0.0f : i < 16 + common_extra ? -.17f : i < 16 + gap ? offset : 4.0f;
        f.put(0x425052E4u + 8 * i, bits(x));
        f.put(0x425052E8u + 8 * i, 0);
    }
    f.put(Fixture::profile + 0x605C, 1);
    f.put(Fixture::entry + 0xB0, 0x20);
    store(f.candidate, 0x60, 1);
    store(f.candidate, 0x64, 2);
}

void credited_sample_suffix() {
    using Site = fc::PointWorkerCalculatorSite;
    const auto run = [](U group, U first_miss) {
        const auto end = sample_bounds[group + 1];
        const U successes = 128 - group, percent = successes * 100 / 128;
        const U required = (percent * 128 + 99) / 100;
        fc::CandidatePointResult saved{};
        for (U trial = 0; trial < (end < 128 ? 2u : 1u); ++trial) {
            Fixture f;
            configure_sample_table(f);
            store(f.candidate, 0x60, percent);
            store(f.candidate, 0x64, required);
            store(f.candidate, 0xD8, 1);
            // One miss in every preceding group. In the first trial
            // every unread pair points away from the single box.
            std::array<U, 4> mask{};
            mask.fill(0xFFFFFFFFu);
            for (U i = 0; i < group; ++i) {
                const auto miss = i ? sample_bounds[i] : first_miss;
                mask[miss / 32] &= ~(1u << (miss % 32));
                f.put(0x425052E4u + 8 * miss, bits(4));
            }
            if (!trial)
                for (U i = end; i < 128; ++i)
                    f.put(0x425052E4u + 8 * i, bits(4));
            f.run();
            check(f.sites == std::vector<Site>{Site::GeneratedPoint} && f.allocations.size() == 1 &&
                      f.policy_samples.empty() && f.candidate[0xC0],
                  "expected a single selected center");
            check(f.calculator_samples.size() == end, "unexpected last individually tested pair");
            for (U i = 0; i < end; ++i)
                check(f.calculator_samples[i] == i, "unexpected pair before suffix");
            std::vector<U> reads;
            for (U i = 0; i <= group; ++i) {
                reads.push_back(8 * i);
                reads.push_back(8 * i + 4);
            }
            reads.push_back(8 * group + 4);
            if (end < 128)
                reads.push_back(8 * group + 4);
            check(f.group_offsets == reads, "unexpected group end rereads");
            const auto& point = f.point_slot(f.allocations.front()[0]);
            check(point[0x20] && word(point, 0x34) == bits(successes * (100.0f / 128.0f)) &&
                      std::equal(point.begin(), point.end(), f.candidate.begin() + 0x70),
                  "credited percentage or selected point copy differs");
            for (U i = 0; i < 4; ++i)
                check(word(point, 0x40 + i * 4) == mask[i], "wrong tested or credited bit");
            if (trial)
                check(saved == point, "unread suffix changed the point");
            else
                saved = point;
        }
    };
    for (U group = 0; group < 11; ++group)
        run(group, 0);
    // For group 1, move the earlier miss through the remaining positions.
    for (U miss = 1; miss < sample_bounds[1]; ++miss)
        run(1, miss);
}

void check_full_pass(const Fixture& f, U count) {
    check(f.calculator_samples.size() == 128 * count && f.group_offsets.size() == 22 * count,
          "expected eleven complete groups without the sample shortcut");
    for (U index = 0; index < f.calculator_samples.size(); ++index)
        check(f.calculator_samples[index] == index % 128, "sample order changed during comparison");
    for (U index = 0; index < f.group_offsets.size(); ++index)
        check(f.group_offsets[index] == 4 * (index % 22),
              "unexpected boundary order in full sample pass");
}

// Take the last count while the worker's accumulator is still alive.
// Observing the angular call alone cannot distinguish an early rejection
// from a centroid that reached the supplied scalar return.
struct CentroidObservation {
    U visits{}, scalars{}, final_count{0xFFFFFFFFu};
    fc::CandidatePointResult before{};

    void observe(const Fixture& f, const std::string& event, U first) {
        if (event == "dispose" && first && f.disposals.back()[0] == first) {
            check(f.retained_counter.size() >= 4, "no live reduction counter at release");
            final_count = word(f.retained_counter, 0);
        }
        if (f.sites.empty() || f.sites.back() != fc::PointWorkerCalculatorSite::Centroid)
            return;
        if (event == "angular") {
            ++visits;
            std::copy_n(f.candidate.begin() + 0x70, before.size(), before.begin());
        }
        if (event == "scalar")
            ++scalars;
    }

    void verify(const Fixture& f, U count, U expected_visits = 1, U expected_scalars = 1) const {
        check(visits == expected_visits && scalars == expected_scalars,
              "unexpected centroid calculation path");
        check(final_count == count && f.candidate[0xC0] == U(count != 0),
              "centroid changed the reduction count or active byte");
        if (visits)
            check(std::equal(before.begin(), before.end(), f.candidate.begin() + 0x70),
                  "centroid changed the selected record");
    }
};

void cycle_pose_boxes(decltype(Fixture::primitives)& middle, decltype(Fixture::primitives)& high) {
    for (auto* pose : {&middle, &high}) {
        store((*pose)[0], 0x30, bits(pose == &middle ? 14.5f : 17.0f));
        store((*pose)[0], 0x3C, bits(18));
        store((*pose)[0], 0x34, bits(-.4f));
        store((*pose)[0], 0x40, bits(.4f));
    }
}

// Accepted points use the same 128 pairs. Three boxes give pose counts
// 2, 3 and 1. An optional fourth pose misses every generated point.
void percentage_preference_cycle() {
    using Site = fc::PointWorkerCalculatorSite;
    constexpr U all = 7;

    struct Case {
        U gap, accepted, selected, spatial;
        U mode{};
        bool fourth_pose{};
        U pose_mask{};
    };

    const Case cases[]{
        {6, all, 1, 1},
        {7, all, 2, 2},
        {8, all, 2, 2},
        {9, all, 2, 2},
        {10, all, 2, 2},
        {11, all, 2, 2},
        {8, 3, 1, 1},
        {8, 6, 2, 2},
        {8, 5, 0, 2},
        {8, all, 1, 1, 1},
        {8, all, 2, 2, 2},
        {8, all, 2, 2, 1, true},
        {8, all, 2, 2, 0, false, 0xFFFFFF00u},
    };
    for (const auto& row : cases) {
        Fixture f;
        configure_prepass(f);
        f.trace_fraction = bits(.5f);
        configure_full_sample_groups(f, 4, row.gap, -.25f);
        store(f.reference, 4, bits(15));
        const U required = row.fourth_pose ? 4u : 3u;
        store(f.candidate, 0xD8, required);
        store(f.candidate, 0xCC, row.pose_mask);
        f.put(Fixture::profile + 0x1061C, row.mode);
        auto middle = f.primitives, high = f.primitives, miss = f.primitives;
        store(miss[0], 0x1C, bits(100));
        cycle_pose_boxes(middle, high);
        f.live_primitives = [&](const fc::CandidateResultRecord&, U pose) {
            return std::span<const fc::PointRayPrimitive>{pose == 3   ? miss
                                                          : pose == 2 ? high
                                                          : pose == 1 ? middle
                                                                      : f.primitives};
        };
        const U hits[]{20, 16, 16 + row.gap}, poses[]{2, 3, 1};
        const float xs[]{15, 17.5f, 12.5f};
        const auto count = static_cast<U>(std::popcount(row.accepted));
        U first{}, generated{}, scalar_mask{};
        CentroidObservation centroid;
        f.hook = [&](const std::string& event) {
            centroid.observe(f, event, first);
            if (event == "scalar" && f.sites.back() == Site::GeneratedPoint) {
                check(generated >= 1 && generated <= 3 && !(scalar_mask & (1u << (generated - 1))),
                      "unexpected scalar call");
                scalar_mask |= 1u << (generated - 1);
            }
            if (event != "angular" || f.sites.back() == Site::ReferencePrepass)
                return;
            if (f.sites.back() == Site::GeneratedPoint) {
                if (!generated)
                    first = f.allocations.back()[0];
                check(generated < 3, "unexpected fourth box point");
                f.scalar_bits = bits((row.accepted & (1u << generated)) ? 20.0f : -2.0f);
                ++generated;
                return;
            }
            f.scalar_bits = bits(-2);
            check(count && generated == 3 && word(f.retained_counter, 0) == count,
                  "unexpected ready-point count");
            check(f.retained_accumulator.size() > 8 && f.retained_accumulator[8] == U(row.mode == 1),
                  "worker did not compare the profile word with one");
            check(word(f.observed_points.back(), 0) == bits((xs[0] + xs[row.spatial]) * .5f),
                  "wrong box edge used for midpoint");
            check(f.candidate[0xC0] && word(f.candidate, 0x70) == bits(xs[row.selected]) &&
                      word(f.candidate, 0x9C) == poses[row.selected] &&
                      word(f.candidate, 0xA4) == bits(hits[row.selected] * (100.0f / 128.0f)),
                  "unexpected winning point before midpoint calculation");
            if (row.accepted == all)
                replay_box_points(f, first, row.gap, row.mode == 1);
        };
        f.run();
        centroid.verify(f, count);
        check(generated == 3 && scalar_mask == all, "wrong generated points reached the scalar");
        check_full_pass(f, count);
        for (U i = 0; i < 3; ++i) {
            const auto& point = f.point_slot(first + 80 * i);
            const bool ready = (row.accepted & (1u << i)) != 0;
            check(word(point, 0) == bits(xs[i]) && word(point, 0x18) == 0 &&
                      word(point, 0x2C) == poses[i] && point[0x25] == U(poses[i] >= required),
                  "unexpected selector, position or pose count");
            check(point[0x20] == U(ready) && !point[0x23] && word(point, 0x28) == 0,
                  "unexpected earlier preference condition");
            if (!ready) {
                check(word(point, 0x3C) == bits(-1) && word(point, 0x34) == bits(-1) &&
                          word(point, 0x40) == 0,
                      "rejected point acquired a score, percentage or samples");
                continue;
            }
            check(word(point, 0x30) == 5 && word(point, 0x3C) == bits(20),
                  "point quantity or score differs");
            check(word(point, 0x34) == bits(hits[i] * (100.0f / 128.0f)) &&
                      word(point, 0x40) == (1u << hits[i]) - 1 && word(point, 0x44) == 0 &&
                      word(point, 0x48) == 0 && word(point, 0x4C) == 0,
                  "unexpected sample percentage or mask");
        }
        check(centroid.before == f.point_slot(first + 80 * row.selected),
              "wrong box record before midpoint");
    }
}

// The counter starts fresh for each extra pose. Within one sample,
// the two extra poses instead share an incumbent distance fraction.
void pose_gate_and_sample_order() {
    using Site = fc::PointWorkerCalculatorSite;

    struct Case {
        bool narrow, swap, fourth;
        U hits;
    };

    const Case cases[]{{false, false, false, 0},
                       {false, true, false, 0},
                       {true, false, false, 16},
                       {true, true, false, 0},
                       {false, false, true, 0}};
    for (U mode : {0u, 1u})
        for (const auto& row : cases) {
            Fixture f;
            configure_prepass(f);
            f.trace_fraction = bits(.5f);
            configure_full_sample_groups(f, 4, 8, -.25f);
            store(f.reference, 4, bits(15));
            store(f.candidate, 0xCC, 1);
            store(f.candidate, 0xD8, row.fourth ? 4u : 3u);
            store(f.candidate, 0xF0, 0x11223344u);
            f.put(Fixture::profile + 0x1061C, mode);
            auto middle = f.primitives, high = f.primitives, miss = f.primitives;
            cycle_pose_boxes(middle, high);
            if (row.narrow)
                store(middle[0], 0x40, bits(.2f));
            store(miss[0], 0x1C, bits(100));
            const auto& one = row.swap ? high : middle;
            const auto& two = row.swap ? middle : high;
            U first{}, generated{}, scored{};
            std::vector<U> sample_poses;
            CentroidObservation centroid;
            f.live_primitives = [&](const fc::CandidateResultRecord&, U pose) {
                if (!f.sites.empty() && f.sites.back() == Site::GeneratedPoint && generated == 2 &&
                    !f.calculator_samples.empty())
                    sample_poses.push_back(pose);
                return std::span<const fc::PointRayPrimitive>{pose == 3   ? miss
                                                              : pose == 2 ? two
                                                              : pose == 1 ? one
                                                                          : f.primitives};
            };
            f.hook = [&](const std::string& event) {
                centroid.observe(f, event, first);
                if (f.sites.empty() || f.sites.back() == Site::ReferencePrepass)
                    return;
                if (event == "dispose" && first && f.disposals.back()[0] == first && centroid.visits) {
                    check(f.retained_trace.size() >= 0x30 && word(f.retained_trace, 0x2C) == 2 &&
                              !f.retained_trace[0x25] && !f.retained_trace[0x20],
                          "wrong pose result for the gated midpoint");
                }
                if (f.sites.back() == Site::Centroid) {
                    if (event == "angular")
                        check(word(f.observed_points.back(), 0) == bits(16.25f),
                              "the only scored edge must supply the midpoint");
                    return;
                }
                if (event == "angular") {
                    if (!generated)
                        first = f.allocations.back()[0];
                    ++generated;
                    f.scalar_bits = bits(20);
                }
                if (event != "scalar")
                    return;
                ++scored;
                check(generated == 2 && !row.fourth,
                      "incomplete pose count reached scalar calculation");
                const auto& ray = f.last_pose_ray;
                check(ray.start == fc::PointScalarBits3{0, bits(15), 0} &&
                          ray.delta == fc::PointScalarBits3{0x4297D9F1u, 0xC2822885u, 0},
                      "unexpected first-edge ray");
                const auto test = [&](const auto& bank, fc::PointRayResult& result) {
                    return fc::test_point_ray_ordinary(ray, f.entries, bank, result, {}, bits(1), {},
                                                       1);
                };
                fc::PointRayResult a{}, b{};
                store(a, 0x14, bits(1));
                store(b, 0x14, bits(1));
                const U near_bits = 0x3E65B9F9u, far_bits = row.narrow ? 0x3E68DF97u : near_bits;
                check(test(one, a) && test(two, b) &&
                          word(a, 0x14) == (row.swap ? near_bits : far_bits) &&
                          word(b, 0x14) == (row.swap ? far_bits : near_bits),
                      "independent pose fractions differ");
                check(test(two, a) == (row.hits != 0) && word(a, 0x14) == near_bits,
                      "extra pose must strictly improve the shared fraction");
            };
            f.run();
            const bool ready = row.hits != 0;
            centroid.verify(f, U(ready), U(!row.fourth), 0);
            check(generated == 3 && scored == U(!row.fourth), "pose gate scalar count differs");
            const U poses[]{2, 3, 1};
            for (U i = 0; i < 3; ++i) {
                const auto& p = f.point_slot(first + 80 * i);
                const bool qualifies = i == 1 && !row.fourth;
                check(word(p, 0x18) == 0 && word(p, 0x2C) == poses[i] && p[0x25] == U(qualifies) &&
                          p[0x20] == U(i == 1 && ready),
                      "wrong pose or ready flag");
                check(word(p, 0x3C) == bits(qualifies ? 20.0f : -1.0f) &&
                          word(p, 0x34) == bits(qualifies ? row.hits * .78125f : -1.0f) &&
                          word(p, 0x40) == (qualifies ? (1u << row.hits) - 1u : 0u) &&
                          word(p, 0x44) == 0 && word(p, 0x48) == 0 && word(p, 0x4C) == 0,
                      "wrong score, percentage or mask after the pose gate");
            }
            check(word(f.candidate, 0xF0) == (ready ? 2u : 0x11223344u), "pose gate summary differs");
            if (ready)
                check(centroid.before == f.point_slot(first + 80),
                      "the ready first edge was not selected");
            const U attempts = row.fourth ? 0u : ready ? 128u : 127u;
            check(f.calculator_samples.size() == attempts &&
                      sample_poses.size() == attempts + (row.fourth ? 0u : 32u),
                  "unexpected sample or extra pose count");
            U cursor{};
            for (U i = 0; i < attempts; ++i) {
                check(f.calculator_samples[i] == i && sample_poses.at(cursor++) == 0,
                      "unexpected primary ray order");
                if (i < 16)
                    check(sample_poses.at(cursor++) == 1 && sample_poses.at(cursor++) == 2,
                          "the two additional pose tests must follow each primary hit");
            }
        }
}

struct PolicyBoxes {
    decltype(Fixture::primitives) middle, high;
    std::array<fc::PointRayPrimitive, 3> boxes;

    PolicyBoxes(Fixture& f, std::array<U, 4> order, bool duplicate = false)
        : middle(f.primitives), high(f.primitives) {
        configure_prepass(f);
        f.trace_fraction = bits(.5f);
        configure_full_sample_groups(f, 4, 8, -.25f);
        store(f.reference, 4, bits(15));
        store(f.candidate, 0xD8, 3);
        f.candidate[0x138] = 1;
        f.add(0x1D00000u, 4);
        f.put(0x424F4B74u, 0x1D00000u);
        f.put(0x1D00000u, 2);
        cycle_pose_boxes(middle, high);
        store(middle[0], 0x40, bits(.2f));
        f.live_primitives = [this, &f](const fc::CandidateResultRecord&, U pose) {
            return std::span<const fc::PointRayPrimitive>{pose == 2   ? high
                                                          : pose == 1 ? middle
                                                                      : f.primitives};
        };
        boxes = {middle[0], high[0], high[0]};
        if (!duplicate)
            store(boxes[2], 0x1C, bits(100));
        for (U bank = 0; bank < 4; ++bank) {
            const U descriptor = 0x13C + bank * 12;
            const U token = 0x1E00000 + order[bank] * 0x100;
            store(f.candidate, descriptor, token);
            store(f.candidate, descriptor + 4, order[bank] == 3 ? token : token + 80);
            store(f.candidate, descriptor + 8, token + 80);
        }
        f.live_policy = [this, &f, order](const fc::CandidateResultRecord& owner, U bank) {
            check(&owner == &f.candidate && order[bank] < 3 &&
                      word(owner, 0x13C + bank * 12) == 0x1E00000 + order[bank] * 0x100,
                  "empty or misidentified policy descriptor acquired geometry");
            return std::span<const fc::PointRayPrimitive>{boxes}.subspan(order[bank], 1);
        };
    }
};

// The same two boxes that share a fraction in the extra-pose loop
// now occupy independent policy descriptors. All 24 permutations
// retain one genuinely empty descriptor and three nonempty ones.
void independent_policy_boxes() {
    using Site = fc::PointWorkerCalculatorSite;

    struct Case {
        bool sampled, duplicate;
        U required, attempts, calls, total;
    };

    const Case cases[]{{false, false, 4, 0, 3, 3},   {true, true, 4, 4, 12, 4},
                       {true, false, 4, 29, 37, 3},  {true, false, 5, 32, 96, 1},
                       {true, false, 32, 32, 96, 1}, {true, false, 0, 1, 3, 4}};
    for (const auto& row : cases) {
        std::array<U, 4> order{0, 1, 2, 3};
        std::array<U, 3> final_fractions{};
        fc::CandidatePointResult baseline{};
        U permutations{};
        do {
            Fixture f;
            PolicyBoxes poses(f, order, row.duplicate);
            store(f.candidate, 0xCC, 1);
            store(f.candidate, 0x68, row.required);
            f.put(Fixture::adjustment + 0xE8, bits(row.sampled ? .5f : 0.0f));
            CentroidObservation centroid;
            U first{}, generated{}, scored{};
            f.hook = [&](const std::string& event) {
                centroid.observe(f, event, first);
                if (f.sites.empty() || f.sites.back() != Site::GeneratedPoint)
                    return;
                if (event == "angular") {
                    if (!generated)
                        first = f.allocations.back()[0];
                    ++generated;
                    f.scalar_bits = bits(20);
                }
                if (event == "scalar") {
                    check(generated == 2, "policy comparison reached the wrong edge");
                    ++scored;
                }
            };
            f.run();
            centroid.verify(f, 1, 1, 0);
            check(generated == 3 && scored == 1 && f.policy_fractions.size() == 1,
                  "unexpected policy invocation count");
            const auto& edge = f.point_slot(first + 80);
            check(edge[0x20] && edge[0x25] && word(edge, 0x2C) == 3 && word(edge, 0x3C) == bits(20) &&
                      word(edge, 0x34) == bits(row.sampled ? 12.5f : 100.0f) &&
                      word(edge, 0x40) == (row.sampled ? 0xFFFFu : 0xFFFFFFFFu),
                  "unexpected first-edge sample result");
            check(centroid.before == edge && word(edge, 0x28) == row.total &&
                      word(f.candidate, 0x98) == row.total,
                  "qualified count did not survive selection");
            if (!permutations)
                baseline = edge;
            check(baseline == edge, "permuting stable banks changed the selected point bytes");
            check(f.calculator_samples.size() == (row.sampled ? 128u : 0u) &&
                      f.policy_samples.size() == row.attempts && f.policy_visits.size() == row.calls,
                  "primary or policy sample budget differs");
            std::vector<Fixture::PolicyVisit> expected;
            U last = bits(1);
            if (!row.sampled) {
                U count{};
                for (U bank = 0; bank < 4; ++bank) {
                    const U id = order[bank];
                    if (id != 3) {
                        expected.push_back({0, 0, bank, count});
                        last = id == 0 ? 0x3E68DF97u : id == 1 ? 0x3E65B9F9u : bits(1);
                    }
                    if (id != 2)
                        ++count;
                }
            } else {
                for (U attempt = 1; attempt <= row.attempts; ++attempt) {
                    check(f.policy_samples[attempt - 1] == 4 * (attempt - 1),
                          "wrong policy sample index");
                    const bool late = row.required == 4 && attempt > 4;
                    const U before = late ? 3u : row.required && attempt > row.required ? 1u : 0u;
                    for (U bank = 0; bank < 4; ++bank) {
                        const U id = order[bank];
                        if (id == 3 || (late && id != 2))
                            continue;
                        expected.push_back({0, attempt, bank, before});
                        last = attempt > 4 || (id == 2 && !row.duplicate) ? bits(1)
                               : id == 0                                  ? 0x3E68DF97u
                                                                          : 0x3E65B9F9u;
                    }
                }
            }
            check(f.policy_visits == expected,
                  "unexpected per-attempt policy bank order or published count");
            check(f.policy_fractions[0] == last,
                  "wrong scratch fraction after the last nonempty policy bank");
            ++final_fractions[last == bits(1) ? 0 : last == 0x3E65B9F9u ? 1 : 2];
            ++permutations;
        } while (std::next_permutation(order.begin(), order.end()));
        const auto distribution = !row.sampled || !row.required ? std::array<U, 3>{8, 8, 8}
                                  : row.duplicate               ? std::array<U, 3>{0, 16, 8}
                                                                : std::array<U, 3>{24, 0, 0};
        check(permutations == 24 && final_fractions == distribution,
              "wrong fraction distribution over bank orders");
    }
}

void capsule_percentage_boundary() {
    using Site = fc::PointWorkerCalculatorSite;
    for (U gap : {6u, 7u}) {
        Fixture f;
        configure_prepass(f);
        f.trace_fraction = bits(.5f);
        auto second = f.primitives;
        store(second[0], 0x34, bits(1));
        store(second[0], 0x40, bits(2));
        store(second[0], 0x38, bits(-.1f));
        store(second[0], 0x44, bits(.1f));
        store(f.primitives[0], 0x48, bits(2));
        store(f.reference, 8, bits(20));
        store(f.candidate, 0xD8, 2);
        f.live_primitives = [&](const fc::CandidateResultRecord&, U pose) {
            return std::span<const fc::PointRayPrimitive>{pose == 1 ? second : f.primitives};
        };
        configure_full_sample_groups(f, 0, gap, -.09f);
        U first{}, generated{};
        bool compared = false;
        f.hook = [&](const std::string& event) {
            if (event != "angular" || f.sites.back() == Site::ReferencePrepass)
                return;
            f.scalar_bits = bits(-2);
            if (f.sites.back() == Site::GeneratedPoint) {
                if (!generated)
                    first = f.allocations.back()[0];
                if (generated == 1 || generated == 2)
                    f.scalar_bits = bits(20);
                ++generated;
                return;
            }
            compared = true;
            const auto& center = f.point_slot(first);
            const auto& left = f.point_slot(first + 80);
            const auto& right = f.point_slot(first + 160);
            check(generated == 7 && word(f.retained_counter, 0) == 2,
                  "unexpected capsule comparison count");
            check_full_pass(f, 2);
            check(word(left, 0x2C) == 2 && word(right, 0x2C) == 1 && left[0x25] && !right[0x25],
                  "extra pose must intersect only the first competing edge");
            check(!left[0x23] && !right[0x23] && word(left, 0x30) == 5 && word(right, 0x30) == 5,
                  "unexpected quantity comparison in capsule fixture");
            check(word(left, 0x34) == bits(12.5f) && word(right, 0x34) == bits((16 + gap) * .78125f) &&
                      word(left, 0x40) == 0xFFFFu && word(right, 0x40) == (1u << (16 + gap)) - 1,
                  "unexpected sample counts in capsule fixture");
            const auto& winner = gap == 6 ? left : right;
            check(std::equal(winner.begin(), winner.end(), f.candidate.begin() + 0x70),
                  "wrong capsule edge copied to candidate");
            const auto& actual = f.observed_points.back();
            for (U k = 0; k < 12; k += 4) {
                const auto axis = [k](const auto& p) { return std::bit_cast<float>(word(p, k)); };
                volatile float sum = axis(center) + axis(winner);
                if (gap == 7)
                    sum = sum + axis(left);
                check(word(actual, k) == bits(sum * (gap == 6 ? .5f : 1.0f / 3.0f)),
                      "capsule preference did not preserve the expected edge history");
            }
        };
        f.run();
        check(compared, "no capsule centroid to compare");
    }
}

// Both shapes have two ready edges. The first matches both poses. The
// second has a larger policy count and score but matches one pose only.
void special_policy_order() {
    using Site = fc::PointWorkerCalculatorSite;

    struct Row {
        U mode, first_count, second_count;
    };

    const Row cases[]{{0, 2, 3}, {1, 2, 3}, {1, 1, 2}, {1, 3, 4}, {2, 2, 3}, {0x101, 2, 3}};
    for (bool capsule : {false, true})
        for (U mask : {0u, 4u})
            for (const auto& row : cases) {
                Fixture f;
                configure_prepass(f);
                f.trace_fraction = bits(.5f);
                f.put(Fixture::profile + 0x605C, 1);
                f.put(Fixture::entry + 0xB0, 0x20 | mask);
                store(f.candidate, 0xD8, 2);
                // Keep construction at index zero while reading the last valid
                // reduction profile. Give the other column the opposite setting.
                constexpr U nested = 0x1C00000, index = 15, base = Fixture::profile + index * 0x5D8;
                f.memory.at(Fixture::profile).resize(0x16500);
                f.add(nested, 0x400);
                f.put(Fixture::profile + 0x1012C, nested);
                f.put(nested + 0x2CC, index);
                f.cell(base + 0x10624) = 1;
                f.put(base + 0x1061C, U(row.mode != 1));
                f.put(base + 0x10620, row.mode);
                const bool special = row.mode == 1;
                const bool second_wins =
                    !special || (mask != 0 && row.first_count < 3 && row.second_count >= 3);

                auto first_pose = f.primitives;
                auto both = f.primitives[0], only_second = both, neither = both;
                store(neither, 0x1C, bits(100));
                if (capsule) {
                    store(f.primitives[0], 0x48, bits(2));
                    store(f.reference, 8, bits(20));
                    store(first_pose[0], 0x34, bits(1));
                    store(first_pose[0], 0x40, bits(2));
                    store(first_pose[0], 0x38, bits(-.1f));
                    store(first_pose[0], 0x44, bits(.1f));
                    store(only_second, 0x34, bits(-2));
                    store(only_second, 0x40, bits(-1));
                    store(only_second, 0x38, bits(-.1f));
                    store(only_second, 0x44, bits(.1f));
                } else {
                    store(f.reference, 4, bits(15));
                    store(first_pose[0], 0x30, bits(17));
                    store(first_pose[0], 0x3C, bits(18));
                    store(first_pose[0], 0x34, bits(-.4f));
                    store(first_pose[0], 0x40, bits(.4f));
                    store(only_second, 0x30, bits(12));
                    store(only_second, 0x3C, bits(13));
                    store(only_second, 0x34, bits(-.4f));
                    store(only_second, 0x40, bits(.4f));
                }
                f.live_primitives = [&](const fc::CandidateResultRecord&, U pose) {
                    return std::span<const fc::PointRayPrimitive>{pose == 1 ? first_pose
                                                                            : f.primitives};
                };
                std::array<fc::PointRayPrimitive, 4> banks{};
                f.candidate[0x138] = 1;
                for (U bank = 0; bank < 4; ++bank) {
                    banks[bank] = bank < row.first_count    ? both
                                  : bank < row.second_count ? only_second
                                                            : neither;
                    const U descriptor = 0x13C + bank * 12, token = 0x1D00000 + bank * 0x100;
                    store(f.candidate, descriptor, token);
                    store(f.candidate, descriptor + 4, token + 80);
                    store(f.candidate, descriptor + 8, token + 80);
                }
                f.live_policy = [&](const fc::CandidateResultRecord& owner, U bank) {
                    check(&owner == &f.candidate && bank < 4 &&
                              word(owner, 0x13C + bank * 12) == 0x1D00000 + bank * 0x100,
                          "policy descriptor mismatch for the two-edge comparison");
                    return std::span<const fc::PointRayPrimitive>{banks}.subspan(bank, 1);
                };
                U first{}, generated{};
                bool compared = false, changed = false;
                CentroidObservation centroid;
                f.hook = [&](const std::string& event) {
                    centroid.observe(f, event, first);
                    if (event == "prescreen" && f.retained_accumulator.size() > 8 &&
                        word(f.retained_accumulator, 0) == Fixture::candidate_address) {
                        f.put(base + 0x10620, U(!special));
                        changed = true;
                    }
                    if (event != "angular" || f.sites.back() == Site::ReferencePrepass)
                        return;
                    f.scalar_bits = bits(-2);
                    if (f.sites.back() == Site::GeneratedPoint) {
                        if (!generated)
                            first = f.allocations.back()[0];
                        if (generated == 1)
                            f.scalar_bits = bits(20);
                        if (generated == 2)
                            f.scalar_bits = bits(40);
                        ++generated;
                        return;
                    }
                    compared = true;
                    check(changed && f.retained_accumulator[8] == U(special) &&
                              word(f.retained_counter, 0) == 2,
                          "comparison failed to preserve the saved profile setting");
                    const auto& center = f.point_slot(first);
                    const auto& left = f.point_slot(first + 80);
                    const auto& right = f.point_slot(first + 160);
                    check(left[0x20] && right[0x20] && left[0x25] && !right[0x25] &&
                              word(left, 0x2C) == 2 && word(right, 0x2C) == 1,
                          "pose box did not distinguish the two edges");
                    check(word(left, 0x28) == row.first_count && word(right, 0x28) == row.second_count,
                          "policy geometry did not produce the expected count pair");
                    check(!left[0x23] && !right[0x23] && word(left, 0x30) == 5 &&
                              word(right, 0x30) == 3 && word(left, 0x34) == bits(100) &&
                              word(right, 0x34) == bits(100),
                          "unexpected quantity, percentage or earlier paired flags");
                    const auto& winner = second_wins ? right : left;
                    check(std::equal(winner.begin(), winner.end(), f.candidate.begin() + 0x70),
                          "reducer did not preserve the expected profile priority");
                    const auto& actual = f.observed_points.back();
                    for (U k = 0; k < 12; k += 4) {
                        const auto axis = [k](const auto& p) {
                            return std::bit_cast<float>(word(p, k));
                        };
                        volatile float sum = axis(center) + axis(winner);
                        if (capsule && second_wins)
                            sum = sum + axis(left);
                        check(word(actual, k) ==
                                  bits(sum * (capsule && second_wins ? 1.0f / 3.0f : .5f)),
                              "spatial priority differs from the reducer");
                    }
                };
                f.run();
                centroid.verify(f, 2);
                check(std::count(f.events.begin(), f.events.end(),
                                 "byte:" + std::to_string(base + 0x10624)) == 1 &&
                          std::count(f.events.begin(), f.events.end(),
                                     "read:" + std::to_string(base + 0x10620)) == 1 &&
                          std::count(f.events.begin(), f.events.end(),
                                     "read:" + std::to_string(base + 0x1061C)) == 0,
                      "special mode must read the selected reduction column exactly once");
                check(compared && generated == (capsule ? 7u : 3u) && f.policy_totals.size() == 10 &&
                          f.policy_samples.empty() && f.calculator_samples.empty(),
                      "unexpected direct policy calls");
                f.check_full_policy_visits(2, 0);
                for (U bank = 0; bank <= 4; ++bank)
                    check(f.policy_totals[bank] == std::min(bank, row.first_count) &&
                              f.policy_totals[5 + bank] == std::min(bank, row.second_count),
                          "unexpected policy count before a bank or at publication");
                check(word(f.candidate, 0xAC) == bits(second_wins ? 40.0f : 20.0f) &&
                          word(f.candidate, 0x98) == (second_wins ? row.second_count : row.first_count),
                      "unexpected policy count or score after centroid rejection");
            }
}

void configure_parameter_inputs(Fixture& f) {
    f.add(Fixture::parameter_id, 0x328);
    f.put(0x425051E0u, Fixture::parameter_id);
    f.put(0x42500358u, 0x320);
    f.put(Fixture::parameter_id + 0x320, 0);
    f.put(0x424B0028u, 0x324);
    f.put(Fixture::parameter_id + 0x324, 7);
    f.put(0x424F6398u, 0x328);
    f.cell(Fixture::local + 0x328) = 0;
    f.put(0x42500FF0u, Fixture::clock);
    f.put(Fixture::parameters + 0xC8, 5);
}

void recovered_worker_policy() {
    for (U step : {0u, 1u}) {
        Fixture f;
        configure_prepass(f);
        configure_parameter_inputs(f);
        f.recovered_policy = true;
        f.policy_bits = bits(-1);
        // The worker passes option zero, so the zero property selects the first
        // pair even with +C8 equal to five. The saved pair gives .25 + 1.5 * .5.
        f.put(Fixture::parameters + 0x150, bits(.25f));
        f.put(Fixture::parameters + 0x160, bits(1.5f));
        f.put(Fixture::parameters + 0x154, bits(4));
        f.put(Fixture::parameters + 0x164, bits(2));
        bool seen = false, checked = false;
        f.hook = [&](const std::string& event) {
            if (event == "parameter-virtual30") {
                check(!seen, "worker repeated the parameter virtual call");
                seen = true;
                f.put(Fixture::parameters + 0x150, bits(10));
                f.put(Fixture::parameters + 0x160, bits(20));
                f.put(Fixture::adjustment + 0xE8, bits(1.005f) + step);
            }
            if (event == "prescreen" && seen) {
                check(f.retained_accumulator.size() > 4 && f.retained_accumulator[4] == (step == 0),
                      "worker policy missed equality or the next larger live threshold");
                // The calculator reads E8 again to decide whether to sample.
                // Restore this fixture's no-sampling input after observing the worker decision.
                f.put(Fixture::adjustment + 0xE8, 0);
                checked = true;
            }
        };
        f.run();
        check(checked && f.candidate[0xC0] == 1 && word(f.candidate, 0xF0) == 50 &&
                  std::count(f.sites.begin(), f.sites.end(),
                             fc::PointWorkerCalculatorSite::GeneratedPoint) == 1,
              "recovered parameter result did not reach the worker reduction and summary");
    }
}

void recovered_construction_fallback() {
    Fixture f;
    auto fallback = [&](U id, U parameters) {
        return f.fc::PointConstructionEffects::fallback_412c0bf0_return_bits(id, parameters);
    };
    const auto flag = "byte:" + std::to_string(Fixture::adjustment);
    f.cell(Fixture::adjustment) = 0x80;
    f.put(Fixture::adjustment + 0xF0, bits(.375f));
    check(fallback(0, 0) == bits(.375f) &&
              f.events ==
                  std::vector<std::string>{flag, "read:" + std::to_string(Fixture::adjustment + 0xF0)},
          "active adjustment failed to supply F0 before the null checks");
    f.put(Fixture::adjustment + 0xF0, 0x7F801234u);
    check(fallback(Fixture::actor, Fixture::parameters) == 0x7FC01234u,
          "active adjustment did not quiet its signaling F0 return");
    f.cell(Fixture::adjustment) = 0;
    f.events.clear();
    check(fallback(0, Fixture::parameters) == 0 && fallback(Fixture::actor, 0) == 0 &&
              f.events == std::vector<std::string>{flag, flag},
          "null fallback input acquired the parameter source");
    configure_parameter_inputs(f);
    f.cell(Fixture::local + 0x328) = 3;
    f.put(Fixture::parameters + 0x148, bits(.125f));
    f.put(Fixture::parameters + 0x14C, bits(.625f));
    f.events.clear();
    check(fallback(Fixture::parameter_id, Fixture::parameters) == bits(.625f) &&
              std::count(f.events.begin(), f.events.end(), "parameter-inputs") == 1 &&
              std::count(f.events.begin(), f.events.end(), "parameter-virtual30") == 0,
          "fallback failed to force selector one for descriptor five and both actor flags");
}

void recovered_scale_retry() {
    Fixture f;
    configure_parameter_inputs(f);
    f.recovered_fallback = true;
    // The center is 15 units from the reference. With radius 15 the first
    // angle of 1 radian gives a negative scale. Only the forced +14C value
    // yields an interior result on retry. Zero or +148 reaches the cap.
    store(f.primitives[0], 0x48, bits(15));
    f.put(Fixture::adjustment + 0xE8, bits(1));
    f.cell(Fixture::local + 0x328) = 3;
    f.put(Fixture::parameters + 0x148, bits(.125f));
    f.put(Fixture::parameters + 0x14C, bits(.625f));
    const auto result =
        fc::calculate_point_construction_scale_ordinary(f.primitives[0], f.reference, bits(.8f), f);
    check(result == 0x3E8E999Au, "construction retry did not consume the recovered parameter");
    const auto selected = "read:" + std::to_string(Fixture::parameters + 0x14C);
    check(std::count(f.events.begin(), f.events.end(), "parameter-inputs") == 1 &&
              std::count(f.events.begin(), f.events.end(), selected) == 1,
          "construction retry did not reach the selected descriptor exactly once");
}

void redirected_inputs_and_live_native_cells() {
    Fixture row;
    configure_prepass(row);
    store(row.candidate, 0x58, 4);
    row.angular_pass = false;
    row.put(0x42500A10u, Fixture::clock);
    bool mutated = false, convar_mutated = false;
    unsigned relative_reads{};
    row.hook = [&](const std::string& e) {
        if (e == "read:" + std::to_string(Fixture::metadata + 0x208))
            ++relative_reads;
        if (e == "worker-context" && !mutated) {
            check(relative_reads == 2,
                  "fourth prepass row did not reread relative after its count check");
            store(row.retained_probe_end, 0, Fixture::metadata + 0x300 + 3 * 68u);
            store(row.retained_probe_end, 4, 3);
            mutated = true;
        }
        if (e == "integer" && mutated && !convar_mutated) {
            store(row.retained_probe_end, 0, 0);
            store(row.retained_probe_end, 4, 0);
            convar_mutated = true;
        }
    };
    row.run();
    check(row.observed_points.size() == 3 && word(row.observed_points[0], 0x18) == 3 &&
              word(row.observed_points[1], 0x18) == 3,
          "prepass ignored live frame row/selector table or lost values cached across convar call");
    Fixture output;
    configure_prepass(output);
    std::span<std::uint8_t> original_output;
    output.hook = [&](const std::string& e) {
        if (e == "probe") {
            original_output = output.retained_trace;
            store(output.retained_probe_fields, 8, 0xABCDEF42);
            store(output.retained_probe_fields, 12, 0x1400000);
            output.expected_worker_filter = 0xABCDEF42;
        }
    };
    output.run();
    check(word(output.alternate_trace, 0x2C) == bits(1) && word(original_output, 0x2C) == bits(1) &&
              std::count(output.events.begin(), output.events.end(), "redirected-trace") == 1,
          "trace ignored freshly redirected filter/output native pointer cells");
    Fixture vector;
    configure_prepass(vector);
    vector.trace_fraction = bits(.5f);
    bool bound = false;
    vector.hook = [&](const std::string& e) {
        if (e == "probe") {
            if (vector.probe_calls == 1)
                store(vector.retained_probe_fields, 0, 0x1300000);
            else {
                check(vector.retained_lower.data() == vector.alternate_vector.data(),
                      "next probe retained stale bound pointer");
                bound = true;
            }
        }
        if (e == "trace")
            vector.trace_fraction = bits(1);
    };
    vector.run();
    check(bound && vector.probe_calls == 2,
          "redirected vector provider was not consumed at next actual probe");
    Fixture end;
    configure_prepass(end);
    end.angular_pass = false;
    end.trace_fraction = bits(.5f);
    end.put(Fixture::profile + 0x605C, 1);
    bool changed = false;
    end.hook = [&](const std::string& e) {
        if (e == "probe" && end.probe_calls == 1)
            store(end.retained_probe_fields, 0, Fixture::frame_base + 0x158);
        if (e == "trace")
            end.trace_fraction = bits(1);
        if (e == "angular" && end.sites.back() == fc::PointWorkerCalculatorSite::ReferencePrepass &&
            !changed) {
            store(end.retained_lower, 4, word(end.retained_lower, 0) + 80u);
            changed = true;
        }
    };
    end.run();
    check(changed && std::count(end.sites.begin(), end.sites.end(),
                                fc::PointWorkerCalculatorSite::ReferencePrepass) == 3,
          "prepass loop consumed live vector end instead of its snapshotted frame40 bound");
    for (bool external_accumulator : {false, true}) {
        Fixture f;
        configure_prepass(f);
        store(f.alternate_accumulator, 0, 0x1200000);
        f.hook = [&](const std::string& e) {
            if (e == "prescreen") {
                if (external_accumulator) {
                    store(f.retained_upper, 0, 0x1500000);
                    store(f.retained_upper, 4, 0x1600000);
                } else
                    store(f.retained_accumulator, 0, 0x1200000);
            }
        };
        f.run();
        check(f.alternate_candidate[0xC0] == 1 && f.candidate[0xC0] == 0,
              "real reducer ignored redirected candidate token");
        if (external_accumulator)
            check(
                word(f.alternate_counter, 0) == 1 && word(f.alternate_accumulator, 0x18) == bits(50) &&
                    word(f.candidate, 0xF0) == 0,
                "redirected counter/accumulator writes were copied back into unrelated fixed scratch");
    }
    Fixture missing;
    configure_prepass(missing);
    missing.hook = [&](const std::string& e) {
        if (e == "prescreen") {
            store(missing.retained_upper, 0, 0x1500000);
            store(missing.retained_upper, 4, 0xDEADBEEF);
        }
    };
    bool caught = false;
    try {
        missing.run();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(
        caught && word(missing.alternate_counter, 0) == 1 && missing.candidate[0xC0] == 0 &&
            missing.events.back() == "redirected-accumulator",
        "missing accumulator binding occurred before real counter increment or fabricated fixed storage");
    Fixture alias;
    configure_prepass(alias);
    alias.hook = [&](const std::string& e) {
        if (e == "prescreen") {
            store(alias.retained_upper, 0, Fixture::frame_base + 0x54);
            store(alias.retained_upper, 4, 0x1600000u - 1u);
        }
    };
    alias.run();
    check(word(alias.retained_upper, 4) == 0x1600000 &&
              word(alias.alternate_accumulator, 0x18) == bits(50) && alias.candidate[0xC0] == 1,
          "counter increment alias did not change subsequently acquired accumulator token");
    Fixture current;
    configure_prepass(current);
    current.trace_fraction = bits(.5f);
    current.angular_pass = false;
    current.hook = [&](const std::string& e) {
        if (e == "probe") {
            if (current.probe_calls == 1)
                store(current.retained_probe_fields, 0, Fixture::frame_base + 0xC);
            else
                store(current.retained_lower, 0, 0x1200000);
        }
        if (e == "trace")
            current.trace_fraction = bits(1);
    };
    current.run();
    check(current.saw_alternate_candidate,
          "live frameC candidate pointer redirected by actual probe was ignored");
}

void readiness_epoch_snapshot() {
    Fixture f;
    store(f.candidate, 0x58, 0);
    f.put(0x42501CB4u, 0);
    f.ready_object = Fixture::clock;
    f.put(0x42500928u, 0x30);
    f.put(0x425009A8u, 0x34);
    f.put(0x42500970u, 0x38);
    f.put(0x42500958u, 0x3C);
    f.put(Fixture::clock + 0x30, 1);
    f.put(Fixture::clock + 0x34, 1);
    f.put(Fixture::clock + 0x38, 1);
    f.put(Fixture::clock + 0x3C, bits(1));
    f.put(0x424B03D4u, 0x600);
    f.put(Fixture::local + 0x600, 64);
    f.put(Fixture::parameters + 0xDC, 0);
    f.put(0x42500974u, 1);
    f.put(Fixture::profile + 0xC7C, 1);
    f.put(0x425057F4u, 1);
    f.put(0x42500660u, 1);
    f.run();
    check(f.epoch_calls == 7, "readiness tick/value pair did not reuse one native epoch acquisition");
    const auto epoch = std::find(f.events.begin(), f.events.end(), "epoch");
    check(epoch != f.events.end() && *std::next(epoch) == "global:" + std::to_string(0x424B03A8u),
          "prefix TLS/cache acquisition order differs");
}

void expose_probe_views(Fixture& f, const std::string& event, U lower, U upper) {
    if (event == "probe" && f.probe_calls == 1) {
        if (lower != 0)
            store(f.retained_probe_fields, 0, Fixture::frame_base + lower);
        if (upper != 0)
            store(f.retained_probe_fields, 4, Fixture::frame_base + upper);
    }
    if (event == "trace")
        f.trace_fraction = bits(1);
}

void final_native_spill_regressions() {
    Fixture index;
    configure_prepass(index);
    index.trace_fraction = bits(.5f);
    index.angular_pass = false;
    index.hook = [&](const std::string& e) {
        if (e == "probe") {
            if (index.probe_calls == 1)
                store(index.retained_probe_fields, 0, Fixture::frame_base + 0xFC);
            else {
                check(word(index.retained_lower, 0) == 0xFFFFFFC0u,
                      "probe indexFC was not stored/reloaded as native raw offset");
                store(index.retained_lower, 0, 0xFFFFFFF8u);
            }
        }
    };
    index.run();
    check(index.probe_calls == 2 && std::count(index.events.begin(), index.events.end(),
                                               "global:" + std::to_string(0x42505240u)) == 0,
          "wrapped mutable probe offset did not control continuation/sample address");
    Fixture convar;
    configure_prepass(convar);
    convar.trace_fraction = bits(.5f);
    convar.angular_pass = false;
    store(convar.candidate, 0x58, 0x3F);
    convar.put(0x42500A10u, Fixture::clock);
    convar.integer_edx = 0xC0FFEEA5;
    bool prepass_done = false;
    unsigned list_calls{};
    convar.hook = [&](const std::string& e) {
        expose_probe_views(convar, e, 0x40, 0x10);
        if (e == "dispose")
            prepass_done = true;
        if (e == "integer" && prepass_done && ++list_calls == 2) {
            check(word(convar.retained_lower, 0) == 0xC0FFEE00u,
                  "initial SETNE DL did not preserve actual returned EDX high24");
            store(convar.retained_lower, 0, 0xC0FFEE01);
            store(convar.retained_upper, 0, 0);
        }
    };
    convar.run();
    check(convar.kinds == std::vector<U>{1},
          "live override40/config10 mutations across convar call were ignored");
    Fixture minimum;
    configure_prepass(minimum);
    minimum.trace_fraction = bits(.5f);
    minimum.angular_pass = false;
    minimum.hook = [&](const std::string& e) {
        expose_probe_views(minimum, e, 0x30, 0x10);
        if (e == "prescreen")
            store(minimum.retained_upper, 0, 2000);
    };
    minimum.run();
    check(
        std::count(minimum.sites.begin(), minimum.sites.end(),
                   fc::PointWorkerCalculatorSite::GeneratedPoint) == 0 &&
            word(minimum.candidate, 0x54) == 1,
        "prescreen used private minimum instead of fresh frame10 while candidate minimum remained cached");
    Fixture history;
    configure_prepass(history);
    history.trace_fraction = bits(.5f);
    history.angular_pass = false;
    store(history.candidate, 0x58, 6);
    history.put(Fixture::profile + 0x1031C, 2);
    history.put(Fixture::profile + 0x10424, 1);
    history.put(Fixture::entry + 0x18, bits(2));
    history.put(Fixture::context + 0xB0, 1);
    history.put(Fixture::context + 0x14, 10);
    history.put(0x424B004Cu, 0x1100000);
    history.add(0x1100000 + 3 * 0x10940u, 0x10940);
    history.put(Fixture::parameters + 0x10, 9);
    history.put(Fixture::parameters + 0x14, 10);
    history.history_result = 0;
    history.history_token = Fixture::entry;
    history.hook = [&](const std::string& e) {
        expose_probe_views(history, e, 0x30, 0x10);
        if (e == "prepare-final")
            store(history.candidate, 0xE4, 1);
        if (e == "history-search")
            store(history.retained_upper, 0, Fixture::clock);
        if (e == "history-result")
            store(history.retained_upper, 0, Fixture::parameters);
    };
    history.run();
    check(history.observed_history_context == Fixture::clock &&
              history.kinds == std::vector<U>({3, 4, 6}),
          "history context spill10 was not reread after both actual helper calls");
    Fixture ranked;
    configure_prepass(ranked);
    ranked.trace_fraction = bits(.5f);
    store(ranked.primitives[0], 0x48, bits(2));
    ranked.put(Fixture::profile + 0x605C, 1);
    store(ranked.reference, 8, bits(20));
    bool counted = false;
    ranked.hook = [&](const std::string& e) {
        expose_probe_views(ranked, e, 0x30, 0x10);
        if (e == "scalar")
            ranked.scalar_bits = bits(std::ldexp(1.0f, static_cast<int>(ranked.scalar_calls) - 1));
        if (e == "angular" && ranked.sites.back() == fc::PointWorkerCalculatorSite::Centroid) {
            check(word(ranked.retained_upper, 0) == 6,
                  "general ranking published replacement count before its increment");
            counted = true;
        }
    };
    ranked.run();
    check(counted, "general ranking live spill observer was not exercised");
    for (bool overlap : {false, true}) {
        Fixture f;
        configure_prepass(f);
        f.trace_fraction = bits(.5f);
        bool redirected = false;
        f.hook = [&](const std::string& e) {
            expose_probe_views(f, e, 0x40, 0x10);
            if (e == "scalar" && f.sites.back() == fc::PointWorkerCalculatorSite::GeneratedPoint) {
                store(f.retained_upper, 0, Fixture::candidate_address + 0x70);
                store(f.retained_lower, 0, Fixture::candidate_address + 0xC0);
                store(f.candidate, 0x8C, 1);
                f.candidate[0x90] = 1;
                f.candidate[0x95] = 0;
                store(f.candidate, 0xA4, bits(100));
                store(f.candidate, 0xAC, bits(50));
                if (!overlap)
                    store(f.retained_accumulator, 0, 0x1200000);
                redirected = true;
            }
        };
        bool caught = false;
        try {
            f.run();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(
            redirected && caught == overlap,
            "point/candidate overlap guard rejected unrelated original storage or accepted overlapping selected candidate");
        if (overlap)
            check(word(f.retained_counter, 0) == 1 && f.candidate[0xC0] == 0,
                  "overlap guard ran before native reducer counter prefix");
        else
            check(f.alternate_candidate[0xC0] == 1,
                  "nonoverlapping redirected candidate did not receive real reduced point");
    }
}

void baseline_history_preparation_defaults() {
    const auto finish_early = [](Fixture& f) {
        f.candidate[0x1D] = 1;
        f.candidate[0x1E] = 1;
        f.cell(0x424B1C9Cu) = 1;
    };
    {
        Fixture f;
        PreparationBackend backend(f);
        finish_early(f);
        bool saw_state = false, saw_alias = false;
        backend.on_engine = [&] {
            auto& context = *backend.context;
            bool outside = false, crossing = false;
            try {
                (void)context.caller_stack.bind_bytes(context.outgoing_token - 1, 1);
            } catch (const fc::UnsupportedPointWorkerPath&) {
                outside = true;
            }
            try {
                (void)context.caller_stack.bind_bytes(context.outgoing_token + 4, 8);
            } catch (const fc::UnsupportedPointWorkerPath&) {
                crossing = true;
            }
            check(outside && crossing &&
                      context.caller_stack.bind_bytes(context.outgoing_token + 8, 0).empty() &&
                      f.caller_abi_reads == 0,
                  "active caller-window extent checks consumed ABI inputs or exposed crossing bytes");
            check(backend.get(Fixture::frame_base - 8u) == bits(1) &&
                      backend.get(Fixture::frame_base - 4u) == 0xA5A5A501u,
                  "child EBP arguments were copied shadows instead of actual outgoing cells");
            backend.put(context.outgoing_token, 0x12345678u);
            store(context.parent_data, 0x1C8, 0x87654321u);
            saw_alias =
                word(context.caller_stack.bind_bytes(context.outgoing_token, 8), 0) == 0x12345678u &&
                word(context.parent_data, 0x1C8) == 0x87654321u;
        };
        backend.on_process = [&] {
            saw_state = backend.get(PreparationBackend::prepare_stack + 0xC4) == bits(1);
            check(backend.get(PreparationBackend::prepare_stack + 0xF0) == 0x7FC01234u &&
                      backend.get(PreparationBackend::prepare_stack + 0xF4) == 0xA1B2C300u,
                  "child own F0/F4 seeds were replaced with worker arguments or zero padding");
        };
        f.run_baseline();
        check(backend.providers == 1 && backend.lookups == 2 && backend.process_indexes == 1 &&
                  backend.engines == 1 && backend.trig == 6,
              ("worker default skipped real history/test/state/processor calculations: " +
               std::to_string(backend.providers) + "," + std::to_string(backend.lookups) + "," +
               std::to_string(backend.process_indexes) + "," + std::to_string(backend.engines) + "," +
               std::to_string(backend.trig))
                  .c_str());
        check(saw_state && saw_alias &&
                  backend.copies == std::vector<std::array<U, 3>>{{Fixture::entry + 0x78C0,
                                                                   Fixture::entry + 0xC0, 48}},
              "real default lost held time, live aliases or actual matrix copy");
        check(f.get(Fixture::entry + 0xB4) == 0 && f.get(Fixture::entry + 0x78C0 + 0x2C) == bits(-4),
              "real prepare/processor failed native completion or analytic vertical correction");
        check(f.operand_cells == std::vector<U>({0x41400188u, 0x413F3DDEu}) &&
                  backend.extra_operands == std::vector<U>{0x41B664BCu},
              "worker default lost same operand provider or actual state interface binding");
        check(std::find(f.events.begin(), f.events.end(), "prepare-entry") == f.events.end() &&
                  f.post_preparation_receivers.size() == 3,
              "baseline default called raw preparation effect or skipped following native calls");
    }
    {
        Fixture f;
        PreparationBackend backend(f);
        backend.missing_inputs = true;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught && backend.providers == 1 && backend.lookups == 0 && backend.copies.empty() &&
                  f.operand_cells.empty(),
              "missing default preparation binding fell back or invoked actual child calls");
        check(backend.prefix ==
                      std::array<U, 4>{Fixture::candidate_address, bits(1), 0xA5A5A501u, 0xFFFFFFFFu} &&
                  f.post_preparation_receivers.empty() && f.disposals.empty(),
              "missing preparation binding lost caller stores/MOVSD prefix or guessed continuation");
    }
    {
        Fixture f;
        PreparationBackend backend(f);
        backend.missing_child = true;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const Failure&) {
            caught = true;
        }
        check(caught && backend.lookups == 0 && f.operand_cells.empty() &&
                  f.get(PreparationBackend::prepare_stack + 0xF4) == 0xA1B2C300u &&
                  f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
              "missing child seed failed before native low-byte clear or fabricated zero seed");
    }
    {
        Fixture f;
        PreparationBackend backend(f);
        f.missing_operand = 0x41400188u;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const Failure&) {
            caught = true;
        }
        check(
            caught && f.operand_cells == std::vector<U>{0x41400188u} && backend.lookups == 0 &&
                backend.copies.empty() && f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu &&
                f.post_preparation_receivers.empty(),
            "default child missing interface operand silently selected raw entry test or later preparation");
    }
    {
        Fixture f;
        PreparationBackend backend(f);
        backend.fail_trig = true;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const Failure&) {
            caught = true;
        }
        check(caught && backend.process_indexes == 1 && backend.trig == 1 &&
                  backend.copies.size() == 1 && f.get(Fixture::entry + 0x78C0 + 0x2C) == bits(10) &&
                  f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu && f.post_preparation_receivers.empty(),
              "real nested CRT failure lost matrix/caller prefix or invented completed processing");
    }
    {
        Fixture f;
        PreparationBackend backend(f);
        std::array<U, 3> partial{};
        bool caught = false;
        backend.on_engine = [&] {
            backend.put(backend.context->outgoing_token + 4, 0xDEADBEEFu);
            store(backend.context->parent_data, 0x1CC, 0xCAFEBABEu);
            partial = {
                word(backend.context->caller_stack.bind_bytes(backend.context->outgoing_token, 8), 4),
                word(backend.context->parent_data, 0x1CC),
                backend.get(PreparationBackend::prepare_stack + 0xC4)};
            throw Failure{};
        };
        try {
            f.run_baseline();
        } catch (const Failure&) {
            caught = true;
        }
        check(caught && partial == std::array<U, 3>{0xDEADBEEFu, 0xCAFEBABEu, bits(1)} &&
                  backend.process_indexes == 0 && backend.copies.empty() &&
                  f.post_preparation_receivers.empty(),
              "actual state call throw lost live argument/frame mutations or continued worker setup");
    }
    {
        Fixture f;
        PreparationBackend backend(f);
        f.cell(0x424B1C9Cu) = 1;
        backend.on_process = [&] {
            store(backend.context->parent_data, 0xC, 0x1200000u);
            f.candidate[0x1D] = 1;
            f.candidate[0x1E] = 0;
            f.alternate_candidate[0x1D] = 0;
            f.alternate_candidate[0x1E] = 1;
            store(f.alternate_candidate, 0x134, 0xABCDEF01u);
        };
        f.hook = [&](const std::string& event) {
            if (event == "prepare-final") {
                store(f.candidate, 0xE0, 0);
                store(f.candidate, 0xDC, 7);
                store(f.alternate_candidate, 0xE0, 0);
                store(f.alternate_candidate, 0xDC, 9);
            }
        };
        f.run_baseline();
        check(f.post_preparation_receivers == std::vector<const fc::CandidateResultRecord*>(
                                                  {&f.candidate, &f.candidate, &f.candidate}) &&
                  word(f.candidate, 0x134) == 7 && word(f.alternate_candidate, 0x134) == 0xABCDEF01u,
              "real child frameC mutation redirected cached native EDI postcalls/134 too early");
        check(
            std::find(f.events.begin(), f.events.end(), "byte-global:" + std::to_string(0x424B1C9Cu)) !=
                    f.events.end() &&
                std::find(f.events.begin(), f.events.end(), "redirected-candidate") != f.events.end() &&
                f.scalar_calls == 0 && f.trace_calls == 0,
            "cached1D versus fresh post-reference1E decisions lost actual candidate timing");
    }
    {
        Fixture f;
        f.recovered_preparation = true;
        const U aliased_entry = Fixture::frame_base + 0xCu - 0xB4u;
        store(f.candidate, 4, aliased_entry);
        std::array<U, 4> prefix{};
        bool caught = false;
        f.preparation_inputs =
            [&](fc::PointWorkerEntryPreparationContext value) -> fc::PointWorkerEntryPreparationInputs {
            prefix = {word(value.parent_data, 0xC), value.candidate_token, word(value.candidate, 4),
                      word(value.caller_stack.bind_bytes(value.outgoing_token, 8), 4)};
            throw Failure{};
        };
        try {
            f.run_baseline();
        } catch (const Failure&) {
            caught = true;
        }
        check(caught &&
                  prefix == std::array<U, 4>{0xFFFFFFFFu, Fixture::candidate_address, aliased_entry,
                                             0xA5A5A501u} &&
                  std::find(f.events.begin(), f.events.end(), "redirected-candidate") == f.events.end(),
              "entry B4 alias replaced captured native EDI before entry/context acquisition");
    }
    {
        Fixture f;
        f.recovered_preparation = true;
        f.put(0x424F4AE8u, 0);
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught && f.operand_cells.empty() && f.post_preparation_receivers.empty() &&
                  std::find(f.events.begin(), f.events.end(), "frame-binding") == f.events.end(),
              "unreachable baseline preparation acquired unused frame or runtime bindings");
    }
}

struct SettingsRuntime final : fc::CandidatePreparationRuntimeEffects {
    static constexpr U bp = Fixture::frame_base - 8, sp = Fixture::frame_base - 0x50;
    PreparationBackend& backend;
    unsigned calls{};
    bool fail_second{}, change_return{};

    explicit SettingsRuntime(PreparationBackend& b) : backend(b) {}

    U exception_chain_head() override {
        check(backend.get(bp - 0x1C) == sp && backend.get(bp - 0x14) == 0x414B4910u &&
                  backend.get(bp - 0x10) == 0xFFFFFFFFu,
              "settings prologue did not use the worker's child frame");
        return 0xD00DFEEDu;
    }

    U math_42030090_binary32(double argument) override {
        auto& f = backend.f;
        const auto first = ++calls == 1;
        const auto bytes = backend.bind_bytes(sp - 8, 8);
        double saved{};
        std::memcpy(&saved, bytes.data(), sizeof saved);
        check(calls <= 2 && saved == argument && argument == (first ? 32.0 : 16.0) &&
                  backend.get(sp - 0xC) == (first ? 0x4149E2D4u : 0x4149E300u),
              "worker settings lost a math argument or its continuation");
        if (first) {
            check(backend.get(bp - 0x18) == 0xD00DFEEDu && backend.get(bp - 0x20) == bits(25) &&
                      word(f.candidate, 0x58) == 0x10 && word(f.candidate, 0x60) == 25,
                  "first settings call did not see the published mask and probability");
            // The second argument uses the live spill, independently of candidate +60.
            f.put(bp - 0x20, bits(50));
            if (change_return)
                backend.put(sp - 0xC, 0);
            return bits(32);
        }
        check(backend.get(bp - 0x44) == bits(32) && word(f.candidate, 0x64) == 32,
              "first result was not visible at the second settings call");
        if (fail_second)
            throw Failure{};
        f.put(bp - 0x40, 1); // Select a different tail row after the last math call.
        return bits(16);
    }
};

struct BankRuntime final : fc::CandidatePreparationRuntimeEffects, fc::PointScaleEffects {
    static constexpr U sp = Fixture::frame_base - 0x100u;
    PreparationBackend& backend;
    std::array<std::uint8_t, 8> current{0x89, 0xC7, 0xC0, 0x7F, 0x55, 0xCC, 0xBB, 0xAA};
    unsigned pairs{};
    bool short_pair{};

    explicit BankRuntime(PreparationBackend& b) : backend(b) {}

    U state_offset() override { return 0x104; }

    U metadata_offset() override { throw Failure{}; }

    U scale_offset() override { return 0x380; }

    U read_word(U object, U offset) override { return backend.get(object + offset); }

    U exception_chain_head() override {
        check(backend.get(sp + 0xC8) == Fixture::frame_base - 8u && backend.get(sp + 0xCC) == sp &&
                  backend.get(sp + 0xD4) == 0x414741D0u && backend.get(sp + 0xD8) == 0xFFFFFFFFu,
              "first preparation lost the aligned stack or the caller's saved EBP address");
        return Fixture::frame_base + 0x210u;
    }

    U math_42030090_binary32(double) override { throw Failure{}; }

    std::span<std::uint8_t> current_stack_bytes(U site, U token, U count) override {
        check(++pairs == 1 && site == 0x413F89E0u && token == sp - 0x24u && count == 8 &&
                  backend.bind_bytes(sp - 0x20, 1)[0] == 0,
              "first selector lost its current ABI pair");
        return std::span(current).first(short_pair ? 7u : 8u);
    }
};

WorkerFinalCase bind_final_policy(Fixture& f, PreparationBackend& backend, float x, bool sampled) {
    constexpr U index_table = 0x1B00000u, history = 0x1C00000u, owner = 0x1400000u;
    seed_native_constants(f);
    seed_parent_bank_literals(f);
    f.put(0x42077EA8u, bits(45));
    f.put(0x42077EACu, bits(-45));
    f.put(0x42077EB0u, bits(90));
    f.add(0x8300000u, 4);
    f.add(0x8310000u, 12);
    f.put(0x8300000u, 0x8310000u);
    f.add(0x42241C4Cu, 4);
    f.put(0x42501CA8u, 0x104);
    f.put(0x42501CB0u, 0x380);
    // The stamped index yields one existing history record for candidate 3.
    backend.actor_index = word(f.candidate, 0x4C);
    f.put(Fixture::entry + 0x3C, backend.actor_index);
    f.cell(0x424B34C8u + 72u) = 0;
    f.cell(0x424B34C8u + 72u * backend.actor_index) = 1;
    f.add(owner, 4 * 0x10940u);
    f.add(index_table, 4 * 68);
    f.add(history, 0x38);
    f.put(0x424B1C98u, index_table);
    f.cell(index_table + 3 * 68 + 8) = 1;
    f.cell(index_table + 3 * 68 + 9) = 1;
    f.memory.at(Fixture::context).resize(0x1000, 0);
    f.put(0x424F45B0u + 3 * 4, Fixture::context);
    f.put(0x424B1C74u, 10);
    f.put(Fixture::context + 0x4C, 330);
    f.put(Fixture::context + 0xD0C, 1);
    f.put(Fixture::context + 0xF3C, history);
    f.put(Fixture::context + 0xF40, history + 0x38);
    f.put(Fixture::context + 0xF44, history + 0x38);
    f.cell(history + 1) = 1;
    f.preparation_operands.emplace(0x4135F366u, PreparationBackend::entity_list);
    f.ray_storage = &backend;
    if (sampled) {
        // The zero sample pairs preserve the vertical ray. With a 100%
        // settings input both counts come from the saturated branch.
        f.put(Fixture::profile + 0x5DD0 + 0x5C4, 100);
        f.put(Fixture::adjustment + 0xE8, bits(0.5f));
        f.add(0x422422B0u, 8);
        f.put(0x422422B4u, 30);
        f.add(0x1D00000u, 4);
        f.put(0x424F4B74u, 0x1D00000u);
        f.put(0x1D00000u, 2);
    }
    for (U bank = 0; bank < 4; ++bank) {
        const auto address = PreparationBackend::policy_output + bank * 0x100u;
        const auto offset = 0x13Cu + bank * 12;
        store(f.candidate, offset, address);
        store(f.candidate, offset + 4, address + 80);
        store(f.candidate, offset + 8, address + 80);
        backend.policy_banks[bank].fill(0xDC);
    }
    f.live_policy = [&](const fc::CandidateResultRecord& c, U bank) {
        check(&c == &f.candidate && bank < 4, "policy lost the prepared descriptor owner");
        const auto offset = 0x13Cu + bank * 12;
        const auto start = word(c, offset);
        check(word(c, offset + 4) == start + 80 && word(c, offset + 8) == start + 80 &&
                  backend.bind_bytes(start, 80).data() == backend.policy_banks[bank].data(),
              "policy row did not use the exact populated storage");
        return std::span<const fc::PointRayPrimitive>(backend.policy_banks).subspan(bank, 1);
    };
    // Observe the center from directly above. The later displaced matrices
    // can then change the count without changing which center was generated.
    f.put(Fixture::entry + 0xCC, bits(x));
    store(f.reference, 0, bits(x + 2.5f));
    store(f.reference, 4, bits(3.5f));
    store(f.reference, 8, bits(50));
    return {backend.actor_index,
            {PreparationBackend::entity_list, PreparationBackend::entity_table, 0x11112222u},
            Fixture::entry + 0xC0u};
}

void baseline_bank_defaults() {
    {
        Fixture f;
        f.recovered_banks = true;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught && f.post_preparation_receivers.size() == 1 && f.kinds.empty(),
              "a missing bank provider fell back to the raw preparation effect");
    }
    constexpr U source = 0x1200000, shape = 0x1210000, descriptor = 0x424B34F0u + 3 * 72;
    constexpr U sp = BankRuntime::sp;
    constexpr std::array<U, 5> originals{0xC0, 0x30C0, 0x18C0, 0x48C0, 0x60C0};
    constexpr std::array<U, 5> corrected{0x78C0, 0xA8C0, 0x90C0, 0xC0C0, 0xD8C0};
    enum class Path { NullContext, ShortPair, Direct, Sampled, MissAt32, DenyFourth };

    struct CachedPose {
        U selector, option;
        bool prepared;
    };

    const auto run = [&](U trial, Path path, float translation = 0, bool low_bit = false,
                         const CachedPose* cached = nullptr) {
        Fixture f;
        PreparationBackend backend(f);
        BankRuntime runtime(backend);
        SettingsRuntime settings(backend);
        const bool full = path != Path::NullContext && path != Path::ShortPair;
        const bool late_miss = path == Path::MissAt32;
        const bool sampled = path == Path::Sampled || late_miss;
        const U flags = trial * 0x20 + U(low_bit);
        const bool compare_count = !cached && trial == 5 && path == Path::NullContext;
        if (compare_count)
            fc::populate_candidate_geometry_prefix(
                f.candidate, {Fixture::entry, {10, 0, 0}, {}, {}, flags}, {}, {}, f.math);
        runtime.short_pair = path == Path::ShortPair;
        backend.reject_last = path == Path::DenyFourth;
        f.recovered_banks = true;
        f.recovered_settings = true;
        f.angular_pass = full;
        f.add(0x42262700u, 4);
        f.put(0x42262700u, 0x1234ABCDu);
        f.add(source, 64);
        f.add(shape, 64);
        f.put(descriptor, source);
        f.put(descriptor + 4, source + 64);
        f.put(descriptor + 8, source + 64);
        for (U d : {0u, 0x14u, 0x28u})
            f.put(source + d, bits(1));
        f.put(source + 0x30, shape);
        f.put(shape + 4, 1);
        for (U n = 0; n < 6; ++n)
            f.put(shape + 8 + 4 * n, bits(static_cast<float>(n + 1)));
        f.put(shape + 0x30, bits(1));
        f.put(Fixture::actor + 0x380, bits(1));
        f.put(Fixture::entry + 0xB0, flags);
        std::vector<U> slots;
        for (U slot = 0; slot < 5; ++slot) {
            const U matrix = Fixture::entry + originals[slot];
            for (U d : {0u, 0x14u, 0x28u})
                f.put(matrix + d, bits(1));
            f.put(matrix + 0xC, bits(static_cast<float>(slot * 10)));
            f.put(matrix + 0x2C, bits(10));
            const U dst = PreparationBackend::output + slot * 0x100u;
            const U offset = 0xF8 + slot * 12;
            const bool enabled = !slot || (flags & (slot == 4 ? 0x40u : slot == 3 ? 0x80u : 0x20u));
            if (!cached || enabled) {
                store(f.candidate, offset, dst);
                store(f.candidate, offset + 4, dst + 80);
                store(f.candidate, offset + 8, dst + 80);
            }
            backend.banks[slot].fill(0xD7);
            if (enabled)
                slots.push_back(slot);
        }
        // Only bit 20 enables the selector-specific offsets, even for an
        // independently enabled third slot. Slot four uses the option word.
        const auto matrix_index = [&](U slot) { return slot == 3 && !(flags & 0x20) ? 0u : slot; };
        // Zero angles and state origin. X is limited to 11 unless the
        // squared correction is at least 900. At X=40, 29²+14²=1037.
        const std::array<float, 5> xs{translation, 10, 11, 11, 40}, zs{-4, -4, -4, -4, 10};
        // Feedback clears DC/E0 first. Supply both stamped cache records.
        // Compact result 1 takes precedence. A different nonzero value does not.
        constexpr std::array<U, 8> expected_poses{0, 1, 4, 2, 0, 3, 4, 4};
        const U selected =
            cached ? (cached->option == 1 ? 4u : cached->selector) : expected_poses[trial];
        f.closed_reader = true;
        f.cell(Fixture::profile + 0x5EC) = 1;
        f.put(0x424F4B18u, 99);
        f.put(Fixture::entry + 0x4C, 99);
        f.put(Fixture::entry + 0x54, 99);
        f.put(Fixture::entry + 0x50, cached ? cached->option : trial == 3 ? 2u : 1u);
        f.put(Fixture::entry + 0x8C, cached       ? cached->selector
                                     : trial == 3 ? 2u
                                     : trial == 5 ? 3u
                                                  : 1u);
        store(f.candidate, 0xDC, 0xDEADBEEFu);
        store(f.candidate, 0xE0, 0xDEADBEEFu);
        f.put(0x425051E0u, Fixture::actor);
        f.put(0x424B0028u, 0x320);
        f.put(Fixture::actor + 0x320, 10);
        f.put(Fixture::profile + 0x5DD0 + 0x7F4, 20);
        f.put(Fixture::profile + 0x5DD0 + 0x184, 1);
        f.bank_inputs = [&](fc::PointWorkerEntryPreparationContext ctx) {
            check(ctx.parent_data.data() == backend.context->parent_data.data() &&
                      ctx.candidate_token == Fixture::candidate_address &&
                      &ctx.candidate == &f.candidate && ctx.parent_stack == Fixture::frame_base &&
                      backend.get(Fixture::entry + 0xB4) == (full ? 331u : 0u),
                  "bank input binding did not follow History on the same live receiver");
            check(backend.get(sp + 0xC0) == 0x7FC01234u && backend.get(sp + 0xC4) == 0xA1B2C300u,
                  "first preparation did not reuse the previous History data frame");
            return fc::PointWorkerBankInputs{backend, backend, backend, runtime, runtime};
        };
        f.settings_inputs = [&](fc::CandidateResultRecord& value, U token, U stack) {
            check(&value == &f.candidate && token == Fixture::candidate_address &&
                      stack == Fixture::frame_base && backend.bank_arguments.size() == slots.size(),
                  "settings did not observe the completed bank loop");
            if (full)
                check(backend.history_reads == 1 && backend.time_queries == 1 &&
                          backend.copies.size() == 1 && backend.get(Fixture::entry + 0xB8) == 330 &&
                          backend.get(Fixture::entry + 0xB4) == 331,
                      "repeated preparation failed to keep the cached history pair");
            return fc::PointWorkerSettingsInputs{backend, backend, settings};
        };
        struct FirstRequest {};
        unsigned reads{};
        f.live_primitives = [&](const fc::CandidateResultRecord& candidate, U pose) {
            ++reads;
            check(pose == selected && &candidate == &f.candidate,
                  "worker chose an unexpected prepared pose");
            const auto start = word(candidate, 0xF8 + pose * 12);
            if (cached) {
                check(word(candidate, 0xDC) == cached->selector &&
                          word(candidate, 0xE0) == cached->option && word(candidate, 0x134) == pose,
                      "stamped feedback words changed before the first request");
                const auto offset = 0xF8 + pose * 12;
                const bool produced = std::any_of(
                    backend.bank_arguments.begin(), backend.bank_arguments.end(),
                    [&](const auto& call) { return call[0] == Fixture::candidate_address + offset; });
                check(produced == cached->prepared &&
                          word(candidate, offset + 4) == (produced ? start + 80 : 0) &&
                          word(candidate, offset + 8) == (produced ? start + 80 : 0) &&
                          start == (produced ? PreparationBackend::output + pose * 0x100u : 0u),
                      "selected descriptor disagrees with the observed producer destinations");
                check(word(backend.banks[pose], 0x48) == (produced ? bits(1) : 0xD7D7D7D7u),
                      "selected geometry changed outside the observed producer");
                throw FirstRequest{};
            }
            check(backend.bind_bytes(start, 80).data() == backend.banks[pose].data(),
                  "prepared primitive and worker pose have different storage");
            return std::span<const fc::PointRayPrimitive>(backend.banks).subspan(pose, 1);
        };
        bool caught = false;
        f.caller_abi_present = true;
        std::optional<WorkerFinalCase> joined;
        if (full)
            joined = bind_final_policy(f, backend, translation, sampled);
        // Slot 32 is credited by the first 30-slot group without a read.
        // The policy visits it on its ninth attempt, with no misses allowed.
        if (late_miss)
            f.put(0x425052E4u + 32 * 8, bits(0.5f));
        if (backend.reject_last)
            store(f.candidate, 0x134, 0xDEADBEEFu);
        try {
            with_worker_final_inputs(
                backend, backend, Fixture::frame_base,
                [&](fc::PointWorkerFinalInputs inputs, fc::PointWorkerFinalInputs* history) {
                    backend.history_inputs = history;
                    f.final_inputs.emplace(inputs);
                    try {
                        f.run_baseline();
                    } catch (const fc::UnsupportedCandidatePreparationPath&) {
                        caught = true;
                    }
                    f.final_inputs.reset();
                    backend.history_inputs = nullptr;
                },
                joined ? &*joined : nullptr);
        } catch (const FirstRequest&) {
            check(cached && reads == 1 && f.kinds == std::vector<U>{1} && f.sites.empty() &&
                      f.allocations.empty(),
                  "cached-pose observation did not stop at the main row's first request");
            return;
        } catch (const PreparationBackend::LastRowRejected&) {
            check(backend.reject_last && f.candidate[0x138] == 0 &&
                      word(f.candidate, 0x134) == 0xDEADBEEFu && f.ray_calls == 0 &&
                      f.allocations.empty() && f.kinds.empty() && f.policy_totals.empty(),
                  "rejected last row published a pose or reached the calculator");
            for (U i = 0; i < 4; ++i)
                check(word(backend.policy_banks[i], 0x48) == (i == 3 ? 0xDCDCDCDCu : bits(1)),
                      "rejected last row lost or extended the completed geometry prefix");
            return;
        }
        check(!cached, "stamped pose did not reach the first request");
        check(!backend.reject_last, "failed fourth write returned normally");
        check(caught == runtime.short_pair && runtime.pairs == 1 &&
                  backend.history_pairs.at(0) == std::array<U, 2>{0x7FC01234u, 0xA1B2C300u},
              "first selector input or shared direct History arguments differ");
        if (caught) {
            check(backend.history_pairs.size() == 1 && backend.bank_arguments.empty() &&
                      f.post_preparation_receivers.size() == 1 && reads == 0 && f.kinds.empty(),
                  "short first selector input allowed a later call");
            return;
        }
        check(word(f.caller_abi_bytes, 0) == 0x414A5D22u && word(f.caller_abi_bytes, 4) == 64 &&
                  f.get(Fixture::frame_base - 0x1910u + 0x18DC) == Fixture::frame_base - 0x1910u &&
                  f.candidate[0x138] == U(full),
              "final child did not reuse the actual outgoing window and probe frame");
        check(backend.history_pairs.size() == slots.size() + 1 &&
                  backend.history_pairs[1] == std::array<U, 2>{0x7FC0C789u, 0xAABBCC00u},
              "first selector did not preserve the seven current ABI bytes");
        for (std::size_t n = 0; n < slots.size(); ++n) {
            const U slot = slots[n], matrix = matrix_index(slot);
            if (n)
                check(backend.history_pairs[n + 1] == std::array<U, 2>{sp, 0},
                      "next selector failed to consume the previous producer's saved registers");
            check(backend.bank_arguments[n] ==
                      std::array<U, 4>{Fixture::candidate_address + 0xF8 + 12 * slot,
                                       Fixture::entry + corrected[matrix], sp + 0xB0, bits(1)},
                  "unexpected bank receiver or matrix");
            const auto& row = backend.banks[slot];
            check(word(row, 0xC) == bits(xs[matrix]) && word(row, 0x2C) == bits(zs[matrix]) &&
                      word(row, 0x38) == bits(zs[matrix] + 3) &&
                      word(row, 0x44) == bits(zs[matrix] + 6) && word(row, 0x48) == bits(1) &&
                      word(row, 0x4C) == 0,
                  "matrix correction did not reach both endpoints");
        }
        check(reads == (sampled ? 32u
                        : full  ? 2u
                                : 1u) &&
                  f.observed_points.size() == 1 && f.kinds == std::vector<U>{1},
              "worker did not generate one center from the prepared pose");
        const auto& center = f.observed_points.front();
        check(word(center, 0) == bits(xs[matrix_index(selected)] + 2.5f) &&
                  word(center, 4) == bits(3.5f) &&
                  word(center, 8) == bits(zs[matrix_index(selected)] + 4.5f),
              "prepared endpoints did not reach the calculator's center");
        if (compare_count) {
            // Repeat the observed center with the angular gate enabled.
            // Both flag words build the same four slots and select slot 3.
            const auto required = low_bit ? 3u : 4u;
            check(word(f.candidate, 0xD8) == required && word(f.candidate, 0xDC) == 3 &&
                      word(f.candidate, 0x134) == 3 && slots == std::vector<U>{0, 1, 2, 3},
                  "flag bit zero changed the prepared or selected slots");
            auto point = center;
            f.angular_pass = true;
            f.candidate[0xCB] = 1;
            for (U offset = 0x20; offset <= 0x48; offset += 4)
                store(f.candidate, offset, bits(100));
            f.ray_storage = &backend;
            std::vector<U> visited;
            f.live_primitives = [&](const fc::CandidateResultRecord& c, U pose) {
                check(&c == &f.candidate && pose < 4 &&
                          backend.bind_bytes(word(c, 0xF8 + pose * 12), 80).data() ==
                              backend.banks[pose].data(),
                      "pose calculator lost the producer's backing bytes");
                visited.push_back(pose);
                return std::span<const fc::PointRayPrimitive>(backend.banks).subspan(pose, 1);
            };
            fc::calculate_point_ordinary(point, f.candidate, f.reference, 1, f.calculator_scratch, f);
            const auto expected = low_bit ? std::vector<U>{0, 1, 2, 3} : std::vector<U>{0, 1, 2};
            check(word(point, 0x2C) == 3 && point[0x25] == U(low_bit) && visited == expected,
                  "cached slot three did not separate the three and four pose cases");
            for (U pose = 0; pose < 4; ++pose) {
                fc::PointRayResult result{};
                store(result, 0x14, bits(1));
                const auto bank =
                    std::span<const fc::PointRayPrimitive>(backend.banks).subspan(pose, 1);
                check(fc::test_point_ray_ordinary(f.last_pose_ray, f.entries, bank, result, {}, bits(1),
                                                  {}, 1) == (pose != 0),
                      "the same center must miss slot zero and intersect the other three capsules");
            }
            check(f.scalar_calls == U(low_bit) && point[0x20] == U(low_bit),
                  "changed pose requirement did not reach the forced calculator condition");
        }
        if (full) {
            const auto count = late_miss ? 0u : translation == 0 ? 4u : 1u;
            const auto attempts = late_miss ? 9u : 32u;
            std::vector<U> expected;
            if (sampled) {
                check(word(f.candidate, 0x60) == 100 && word(f.candidate, 0x64) == 128 &&
                          word(f.candidate, 0x68) == 32 &&
                          f.group_offsets == std::vector<U>{0, 4, 4, 4} &&
                          f.calculator_samples.size() == 30 && f.policy_samples.size() == attempts,
                      "first group shortcut or policy qualification budget differs");
                for (U i = 0; i < 30; ++i)
                    check(f.calculator_samples[i] == i, "calculator sample index differs");
                for (U i = 0; i < attempts; ++i)
                    check(f.policy_samples[i] == i * 4, "policy sample stride differs");
                expected.assign(4 * attempts, 0);
                expected.push_back(count);
            } else {
                check(f.group_offsets.empty() && f.calculator_samples.empty() &&
                          f.policy_samples.empty(),
                      "direct path acquired samples");
                expected =
                    translation == 0 ? std::vector<U>{0, 1, 2, 3, 4} : std::vector<U>{0, 1, 1, 1, 1};
            }
            check(f.ray_calls == (sampled ? 31 + 4 * attempts : 5u),
                  "ray calls did not all use the original descriptor");
            f.check_full_policy_visits(1, sampled ? attempts : 0u);
            check(f.policy_totals == expected,
                  "four final rows did not produce the expected cumulative intersections");
            check(f.scalar_calls == 1 && f.candidate[0xC0] == 1 && word(f.candidate, 0x98) == count &&
                      word(f.candidate, 0x70) == word(center, 0) && f.disposals.size() == 1,
                  "reducer did not copy the same center and policy count before releasing the points");
            check(word(f.candidate, 0xA4) == bits(100) && f.get(Fixture::context + 0x54) == 321,
                  "calculator percentage or selected kind counter differs");
            for (U i = 0; i < 4; ++i)
                check(word(f.candidate, 0xB0 + 4 * i) == 0xFFFFFFFFu, "winner lost credited mask bits");
        }
    };
    for (U flags = 0; flags < 8; ++flags)
        run(flags, Path::NullContext);
    // Test each distinct (current flags, cached ordinal) combination
    // from the two compatible replay lists, with bit 7 clear or set.
    for (U trial : {1u, 3u, 5u, 7u}) {
        const bool fourth = (trial & 2u) != 0;
        for (U selected = 0; selected <= (fourth ? 4u : 3u); ++selected) {
            const CachedPose row{selected, 0, selected != 3 || (trial & 4u) != 0};
            run(trial, Path::NullContext, 0, false, &row);
        }
        if (fourth) {
            const CachedPose controls[]{{3, 1, true}, {3, 0x101, trial == 7}};
            for (const auto& row : controls)
                run(trial, Path::NullContext, 0, false, &row);
        }
    }
    run(5, Path::NullContext, 0, true);
    run(0, Path::ShortPair);
    for (const auto path : {Path::Direct, Path::Sampled})
        for (float x : {0.0f, 10.0f})
            run(0, path, x);
    run(0, Path::MissAt32);
    run(0, Path::DenyFourth);
}

void baseline_final_receiver() {
    for (bool unbound : {false, true}) {
        Fixture f;
        store(f.candidate, 0x134, 0xA5A5A5A5u);
        store(f.alternate_candidate, 0xE0, 1);
        store(f.candidate, 0x58, 0);
        f.final_call = [&](fc::PointWorkerEntryPreparationContext ctx, U timing,
                           fc::WrapperInstructionOperands& operands) {
            check(&operands == &f && timing == 0xFFFFFFFEu &&
                      ctx.candidate_token == Fixture::candidate_address &&
                      &ctx.candidate == &f.candidate && ctx.parent_stack == Fixture::frame_base,
                  "worker lost final call receiver, timing or operand identity");
            if (unbound)
                return f.fc::PointWorkerEffects::prepare_candidate_baseline_41478530(ctx, timing,
                                                                                     operands);
            return 0x1200000u;
        };
        bool caught = false;
        try {
            f.run_baseline(0xFFFFFFFEu);
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught == unbound && word(f.candidate, 0x134) == 0xA5A5A5A5u &&
                  word(f.alternate_candidate, 0x134) == (unbound ? 0u : 4u),
              "worker used a stale EDI or published a pose after an unbound final call");
    }
}

// The ordinary settings provider supplies two separately checked math
// returns. The native settings suite covers these same percentages.
void settings_and_policy_sample_stride() {
    using Site = fc::PointWorkerCalculatorSite;

    struct Percent final : fc::CandidatePreparationRuntimeEffects {
        U percent{}, calls{};

        U exception_chain_head() override { return 0xD00DFEEDu; }

        U math_42030090_binary32(double argument) override {
            const bool primary = calls++ == 0;
            const auto factor = std::bit_cast<float>(primary ? 0x3FA3D70Au : 0x3EA3D70Au);
            check(calls <= 2 && argument == static_cast<double>(factor * static_cast<float>(percent)),
                  "unexpected widened settings argument");
            if (primary)
                return bits(percent == 12 ? 16.0f : 17.0f);
            return bits(percent == 12 ? 4.0f : 5.0f);
        }
    };

    struct Case {
        U percent, changed_slot, hits, attempts, calls, total;
    };

    std::vector<Case> cases{{12, 0, 16, 29, 37, 3}, {13, 0, 16, 0, 0, 0}};
    // At 13 percent move the sole additional hit to every remaining
    // slot. The policy sees only positions divisible by four.
    for (U slot = 16; slot < 128; ++slot) {
        if (slot % 4)
            cases.push_back({13, slot, 17, 32, 96, 1});
        else {
            const U fifth = slot / 4 + 1, stop = std::max(28u, fifth);
            cases.push_back({13, slot, 17, stop, 2 * fifth + stop, 3});
        }
    }
    U three{}, one{};
    for (const auto& row : cases) {
        Fixture f;
        PreparationBackend backend(f);
        Percent runtime;
        PolicyBoxes poses(f, {0, 1, 2, 3});
        // History already provides the parent bytes here. Observe them
        // directly without requiring the optional reference prepass.
        f.candidate[0x1D] = 0;
        runtime.percent = row.percent;
        f.recovered_settings = true;
        f.put(0x425051E0u, Fixture::actor);
        f.put(0x424B0028u, 0x320);
        f.put(Fixture::actor + 0x320, 10);
        constexpr U profile = Fixture::profile + 0x5DD0, tail = Fixture::profile + 0x10198;
        f.put(profile + 0x7F4, 10);
        f.put(profile + 0x5C4, row.percent);
        f.put(profile + 0x184, 1);
        f.put(tail + 0x58C, 1);
        if (row.changed_slot)
            f.put(0x425052E4u + 8 * row.changed_slot, 0);
        for (U offset : {0x60u, 0x64u, 0x68u, 0xCCu, 0xF0u})
            store(f.candidate, offset, 0x11223344u);
        f.settings_inputs = [&](fc::CandidateResultRecord& value, U token, U stack) {
            check(backend.context && &value == &f.candidate && token == Fixture::candidate_address &&
                      stack == Fixture::frame_base,
                  "settings received the wrong worker storage");
            f.retained_counter = backend.context->parent_data.subspan(0x70, 4);
            f.retained_trace = backend.context->parent_data.subspan(0xA0, 0x54);
            return fc::PointWorkerSettingsInputs{backend, backend, runtime};
        };
        U first{}, generated{}, scored{};
        CentroidObservation centroid;
        f.hook = [&](const std::string& event) {
            centroid.observe(f, event, first);
            if (f.sites.empty() || f.sites.back() != Site::GeneratedPoint)
                return;
            if (event == "angular") {
                if (!generated)
                    first = f.allocations.back()[0];
                ++generated;
                f.scalar_bits = bits(20);
            }
            if (event == "scalar") {
                check(generated == 2, "settings pose gate let a different point reach scoring");
                ++scored;
            }
        };
        f.run_baseline();
        const bool ready = row.attempts != 0;
        check(runtime.calls == 2 && word(f.candidate, 0x60) == row.percent &&
                  word(f.candidate, 0xCC) == 1 &&
                  word(f.candidate, 0x64) == (row.percent == 12 ? 16u : 17u) &&
                  word(f.candidate, 0x68) == (row.percent == 12 ? 4u : 5u),
              "unexpected sample requirements or selector mask");
        check(generated == 3 && scored == 1, "expected one scored edge");
        centroid.verify(f, U(ready), 1, 0);
        check_full_pass(f, 1);
        const auto& edge = f.point_slot(first + 80);
        check(edge[0x20] == U(ready) && edge[0x25] && word(edge, 0x2C) == 3 &&
                  word(edge, 0x3C) == bits(20) && word(edge, 0x34) == bits(row.hits * .78125f),
              "wrong primary result");
        std::array<U, 4> mask{0xFFFFu, 0, 0, 0};
        if (row.changed_slot)
            mask[row.changed_slot / 32] |= 1u << (row.changed_slot % 32);
        for (U i = 0; i < 4; ++i)
            check(word(edge, 0x40 + 4 * i) == mask[i], "wrong primary hit positions");
        check(f.policy_samples.size() == row.attempts && f.policy_visits.size() == row.calls &&
                  f.policy_fractions.size() == U(ready) && word(edge, 0x28) == row.total,
              "policy consumed different slots or qualified a different set of banks");
        std::vector<Fixture::PolicyVisit> expected;
        const auto qualified_at = row.percent == 12 ? 4u
                                  : row.total == 3  ? row.changed_slot / 4 + 1
                                                    : 33u;
        for (U attempt = 1; attempt <= row.attempts; ++attempt) {
            check(f.policy_samples[attempt - 1] == 4 * (attempt - 1), "unexpected policy pair index");
            const auto prior = U(attempt > word(f.candidate, 0x68)) + 2 * U(attempt > qualified_at);
            for (U bank = 0; bank < 3; ++bank)
                if (bank == 2 || attempt <= qualified_at)
                    expected.push_back({0, attempt, bank, prior});
        }
        check(expected == f.policy_visits, "bank calls or count writes changed within a sampled round");
        if (ready)
            check(centroid.before == edge && word(f.candidate, 0x98) == row.total &&
                      word(f.candidate, 0xF0) == 2,
                  "selected result lost the policy count or weighted score");
        else
            check(word(f.candidate, 0xF0) == 0x11223344u,
                  "failed primary percentage updated the summary");
        if (row.changed_slot) {
            three += word(f.candidate, 0x98) == 3;
            one += word(f.candidate, 0x98) == 1;
        }
    }
    check(three == 28 && one == 84, "wrong split across all placements of the seventeenth sample");
}

void baseline_settings_defaults() {
    {
        Fixture f;
        f.recovered_settings = true;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught && f.post_preparation_receivers.size() == 2 && f.kinds.empty() &&
                  std::find(f.events.begin(), f.events.end(), "feedback-query") == f.events.end(),
              "missing settings inputs allowed feedback or row selection");
    }
    enum class Run { Complete, FailSecond, ChangedReturn };
    for (const auto run : {Run::Complete, Run::FailSecond, Run::ChangedReturn}) {
        Fixture f;
        PreparationBackend backend(f);
        SettingsRuntime runtime(backend);
        f.recovered_settings = true;
        f.angular_pass = false;
        runtime.fail_second = run == Run::FailSecond;
        runtime.change_return = run == Run::ChangedReturn;
        constexpr U row = Fixture::profile + 0x5DD0, tail = Fixture::profile + 0x10198;
        f.put(0x425051E0u, Fixture::actor);
        f.put(0x424B0028u, 0x320);
        f.put(Fixture::actor + 0x320, 10);
        f.put(row + 0x7F4, 20);
        f.put(row + 0x5C4, 25);
        f.put(row + 0x184, 0x10);
        f.put(tail + 0x58C, 0x11);
        f.put(tail + 0x5D8 + 0x58C, 0x22);
        store(f.candidate, 0x64, 77);
        store(f.candidate, 0x68, 78);
        store(f.candidate, 0xCC, 79);
        f.settings_inputs = [&](fc::CandidateResultRecord& value, U token, U stack) {
            check(backend.providers == 1 && stack == Fixture::frame_base &&
                      token == Fixture::candidate_address && &value == &f.candidate &&
                      backend.bind_bytes(token, 4).data() == value.data(),
                  "worker settings were not bound to the prepared candidate and parent frame");
            return fc::PointWorkerSettingsInputs{backend, backend, runtime};
        };
        bool failed = false, unsupported = false;
        try {
            f.run_baseline();
        } catch (const Failure&) {
            failed = true;
        } catch (const fc::UnsupportedCandidatePreparationPath&) {
            unsupported = true;
        }
        check(failed == runtime.fail_second && unsupported == runtime.change_return &&
                  runtime.calls == (runtime.change_return ? 1u : 2u),
              "worker settings stopped at the wrong math boundary");
        check(word(f.candidate, 0x54) == 20 && word(f.candidate, 0x58) == 0x10 &&
                  word(f.candidate, 0x60) == 25 &&
                  word(f.candidate, 0x64) == (runtime.change_return ? 77u : 32u),
              "settings publication prefix differs");
        const auto feedback = std::count(f.events.begin(), f.events.end(), "feedback-query");
        if (run == Run::Complete) {
            check(word(f.candidate, 0x68) == 16 && word(f.candidate, 0xCC) == 0x22 && feedback == 1 &&
                      f.kinds == std::vector<U>({8, 7, 10, 9}),
                  "worker did not consume the live settings mask and tail row");
        } else {
            check(word(f.candidate, 0x68) == 78 && word(f.candidate, 0xCC) == 79 && feedback == 0 &&
                      f.post_preparation_receivers.size() == 2 && f.kinds.empty(),
                  "failed settings published later fields or ran feedback");
        }
    }
}

void baseline_current_stack_reader_alias() {
    for (U mode : {0u, 1u, 2u}) {
        Fixture f;
        PreparationBackend backend(f);
        f.closed_reader = true;
        const U entry = Fixture::frame_base - 8u;
        store(f.candidate, 4, entry);
        f.candidate[0x1D] = 1;
        f.candidate[0x1E] = 1;
        f.cell(0x424B1C9Cu) = 1;
        f.cell(Fixture::profile + 0x5EC) = 1;
        f.put(0x424F4B18u, 99);
        f.add(0x1900000u, 4);
        f.put(0x1900000u, 0x1910000u);
        f.put(0x42508430u, 0x1900000u);
        backend.integer_result = 1;
        backend.on_integer = [&] {
            auto& context = *backend.context;
            check(word(context.caller_stack.bind_bytes(entry, 8), 0) == bits(1) &&
                      word(context.caller_stack.bind_bytes(entry, 8), 4) == 0xA5A5A501u &&
                      f.caller_abi_reads == 0,
                  "active actual preparation asked later ABI binding or lost full MOVSD pair");
            store(context.parent_data, 0xA8, 0x20); // entryB0 enables real large-reader cache.
            store(context.parent_data, 0x44, 1);
            store(context.parent_data, 0x40, 0);
            store(context.parent_data, 0x68, 0);
            store(context.parent_data, 0x6C, 0);
            store(context.parent_data, 0x70, 0);
            context.parent_data[0x9D] = 1;
        };
        store(f.caller_abi_bytes, 0, 0x414A5D1Au);
        store(f.caller_abi_bytes, 4, Fixture::reference_address);
        f.caller_abi_present = mode != 1;
        f.caller_abi_short = mode == 2;
        std::array<U, 3> prefix{};
        f.abi_observer = [&](U token, U count) {
            check(token >= entry && token < entry + 8 && count == 1 &&
                      f.post_preparation_receivers.size() == 2,
                  "current ABI data was acquired outside actual5D15 reader consumption");
            prefix = {word(backend.context->parent_data, 0x50), word(f.candidate, 0xDC),
                      word(backend.context->parent_data, 0xAC)};
        };
        f.hook = [&](const std::string& event) {
            if (event == "prepare-first") {
                const auto before = f.caller_abi_reads;
                check(backend.context->caller_stack.bind_bytes(entry + 8, 0).empty() &&
                          f.caller_abi_reads == before,
                      "post-return zero-extent request consumed actual ABI bytes");
            }
        };
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(
            backend.providers == 1 && backend.lookups == 0 && backend.copies.empty() &&
                backend.process_indexes == 0,
            "closed alias fixture skipped real suppressed preparation or consumed unused deeper state");
        check(f.reader_collections == 1 && prefix == std::array<U, 3>{4, 0, 0xFFFFFFFFu},
              "closed reader ABI failure lost actual reason/cache/caller prefix");
        if (mode == 0) {
            check(!caught && f.caller_abi_reads == 8 && word(f.candidate, 0xDC) == 2 &&
                      word(f.candidate, 0x134) == 2,
                  "actual ABI entry words did not feed real cached-reader/geometric result");
            check(
                f.reader_atan_arguments ==
                    std::array<double, 2>{
                        static_cast<double>(std::bit_cast<float>(Fixture::reference_address)),
                        static_cast<double>(std::bit_cast<float>(0x414A5D1Au))},
                "real closed reader used stale time/option instead of actual return-EIP/reference bytes");
            check(
                f.post_preparation_receivers.size() == 3 && backend.extra_operands.empty() &&
                    f.operand_cells.empty(),
                "closed alias success skipped native continuation or fabricated unused runtime bindings");
        } else {
            check(
                caught && f.caller_abi_reads == 1 && f.post_preparation_receivers.size() == 2 &&
                    f.disposals.empty() && f.reader_atan_arguments == std::array<double, 2>{0, 0},
                "missing/wrong-extent current ABI binding fell back to saved arguments or continued computation");
        }
    }
}

void baseline_worker_trace_operands() {
    Fixture lazy;
    store(lazy.candidate, 0x58, 0);
    lazy.run_baseline();
    check(lazy.operand_cells.empty() && lazy.trace_calls == 0,
          "baseline worker acquired unreachable trace operands");

    Fixture first;
    configure_prepass(first);
    bool saw_guard = false, saw_spill = false;
    first.operand_observer = [&](U cell) {
        if (cell == 0x414A6B12u) {
            check(first.retained_bindings != nullptr,
                  "worker did not retain actual nested probe bindings");
            const auto local = first.retained_bindings->vector_binding(Fixture::frame_base + 0x158);
            saw_guard = word(local, 0) == 0x20;
        }
    };
    first.hook = [&](const std::string& event) {
        if (event == "trace" && !first.inside_recovered_probe) {
            const auto local = first.retained_bindings->vector_binding(Fixture::frame_base + 0x158);
            saw_spill = word(local, 0) == first.trace_operands[1];
        }
    };
    first.run_baseline();
    check(first.operand_cells == std::vector<U>({0x414B418Du, 0x414A6B12u}) && first.trace_calls == 2 &&
              first.probe_scratch_calls == 1 && first.candidate[0xC0] == 1,
          "baseline worker/default probe did not use both actual lazy trace operands");
    check(saw_guard && saw_spill,
          "baseline worker lost the retained guard or native local158 operand store");
    constexpr std::array<U, 18> padding{12, 13, 14, 15, 28, 29, 30, 31, 44,
                                        45, 46, 47, 60, 61, 62, 63, 70, 71};
    for (U offset : padding)
        check(first.helper_ray[offset] == 0x9B,
              "baseline nested probe changed actual incoming Ray padding");

    Fixture missing;
    configure_prepass(missing);
    missing.missing_operand = 0x414A6B12u;
    bool caught = false, missing_guard = false;
    missing.operand_observer = [&](U cell) {
        if (cell == 0x414A6B12u)
            missing_guard =
                word(missing.retained_bindings->vector_binding(Fixture::frame_base + 0x158), 0) == 0x20;
    };
    try {
        missing.run_baseline();
    } catch (const Failure&) {
        caught = true;
    }
    check(caught && missing.operand_cells == std::vector<U>({0x414B418Du, 0x414A6B12u}) &&
              missing_guard && missing.trace_calls == 1 && missing.scalar_calls == 0 &&
              missing.disposals.empty() && missing.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
          "missing worker operand fabricated raw fallback or discarded prior nested trace effects");

    Fixture bad;
    configure_prepass(bad);
    bad.hook = [&](const std::string& event) {
        if (event == "trace" && bad.inside_recovered_probe)
            bad.put(Fixture::peb + 0xA8, 0x21);
    };
    caught = false;
    try {
        bad.run_baseline();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && bad.operand_cells == std::vector<U>{0x414B418Du} && bad.trace_calls == 1,
          "failed worker PEB guard consumed its later operand or lost nested trace prefix");

    Fixture failed_trace;
    configure_prepass(failed_trace);
    bool reached_trace = false;
    failed_trace.hook = [&](const std::string& event) {
        if (event == "trace" && !failed_trace.inside_recovered_probe) {
            reached_trace = true;
            auto local = failed_trace.retained_bindings->vector_binding(Fixture::frame_base + 0x158);
            check(word(local, 0) == failed_trace.trace_operands[1],
                  "failing trace did not observe published runtime receiver");
            store(local, 0, 0xCAFEBABEu);
            failed_trace.candidate[0xC0] = 0x5A;
            throw Failure{};
        }
    };
    caught = false;
    try {
        failed_trace.run_baseline();
    } catch (const Failure&) {
        caught = true;
    }
    check(reached_trace && caught && failed_trace.trace_calls == 2 && failed_trace.scalar_calls == 0 &&
              failed_trace.candidate[0xC0] == 0x5A && failed_trace.disposals.empty(),
          "baseline outer trace failure discarded actual writes or invented continuation/cleanup");

    Fixture movement;
    configure_movement(movement, true);
    movement.run_baseline();
    check(movement.operand_cells == std::vector<U>{0x414A7D78u} && movement.trace_calls == 1 &&
              movement.adjust_option != 0xFFFFFFFFu,
          "baseline movement trace consumed wrong operand or skipped actual adjustment");
    Fixture failed_movement;
    configure_movement(failed_movement, true);
    failed_movement.missing_operand = 0x414A7D78u;
    caught = false;
    try {
        failed_movement.run_baseline();
    } catch (const Failure&) {
        caught = true;
    }
    check(caught && failed_movement.operand_cells == std::vector<U>{0x414A7D78u} &&
              failed_movement.trace_calls == 0 && failed_movement.adjust_option == 0xFFFFFFFFu,
          "missing movement trace operand called engine or invented adjustment");

    Fixture movement_guard;
    configure_movement(movement_guard, true);
    movement_guard.put(Fixture::peb + 0xA8, 0x21);
    caught = false;
    try {
        movement_guard.run_baseline();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && movement_guard.operand_cells.empty() && movement_guard.trace_calls == 0 &&
              movement_guard.adjust_option == 0xFFFFFFFFu,
          "failed movement PEB guard demanded later runtime operand");

    Fixture combined;
    configure_prepass(combined);
    configure_movement(combined, true);
    bool movement_guard_seen = false, movement_store_seen = false;
    combined.operand_observer = [&](U cell) {
        if (cell == 0x414A7D78u)
            movement_guard_seen =
                word(combined.retained_bindings->vector_binding(Fixture::frame_base + 0x80), 0) == 0x20;
    };
    combined.hook = [&](const std::string& event) {
        if (event == "trace" && combined.expected_trace_receiver == combined.trace_operands[2])
            movement_store_seen =
                word(combined.retained_bindings->vector_binding(Fixture::frame_base + 0x80), 0) ==
                combined.trace_operands[2];
    };
    combined.run_baseline();
    check(
        combined.operand_cells == std::vector<U>({0x414B418Du, 0x414A6B12u, 0x414A7D78u}) &&
            combined.trace_calls == 3 && movement_guard_seen && movement_store_seen,
        "combined baseline worker/default probe lost native local80 publication or actual receiver order");

    Fixture missing_scratch;
    configure_prepass(missing_scratch);
    missing_scratch.missing_probe_scratch = true;
    const auto seed = missing_scratch.helper_ray;
    caught = false;
    try {
        missing_scratch.run_baseline();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && missing_scratch.operand_cells.empty() && missing_scratch.trace_calls == 0 &&
              missing_scratch.helper_ray == seed,
          "missing baseline probe seed demanded a later operand or fabricated storage");
}

void recovered_probe_connected_paths() {
    Fixture f;
    configure_prepass(f);
    f.recovered_probe = true;
    f.run();
    check(
        f.probe_calls == 1 && f.probe_scratch_calls == 1 && f.trace_calls == 2 &&
            f.candidate[0xC0] == 1,
        "worker did not call the real seeded probe before its separate trace/calculator/reducer chain");
    check(word(f.helper_ray, 8) == bits(4) && word(f.helper_ray, 0x28) == bits(-4) &&
              word(f.helper_ray, 0x38) == bits(4) && f.helper_ray[0x44] == 0 && f.helper_ray[0x45] == 1,
          "connected helper lost native fixed-height hull or raw ray flags");
    constexpr std::array<U, 18> padding{12, 13, 14, 15, 28, 29, 30, 31, 44,
                                        45, 46, 47, 60, 61, 62, 63, 70, 71};
    for (U offset : padding)
        check(f.helper_ray[offset] == 0x9B,
              "default worker probe invented padding instead of consuming its separate seed");
    check(std::count(f.sites.begin(), f.sites.end(), fc::PointWorkerCalculatorSite::ReferencePrepass) ==
                  1 &&
              word(f.candidate, 0xF0) == 50,
          "real probe did not connect through reference prepass and worker summary");

    Fixture reused;
    configure_prepass(reused);
    reused.recovered_probe = true;
    reused.trace_fraction = bits(.5f);
    reused.hook = [&](const std::string& e) {
        if (e == "trace" && !reused.inside_recovered_probe && reused.trace_calls == 2) {
            reused.trace_fraction = bits(1);
            reused.helper_ray[0xC] = 0x4D;
        }
    };
    reused.run();
    check(reused.probe_calls == 2 && reused.probe_scratch_calls == 2 && reused.trace_calls == 4 &&
              reused.helper_ray[0xC] == 0x4D,
          "per-invocation probe scratch lost explicitly supplied reuse or ordinal");

    Fixture missing;
    configure_prepass(missing);
    missing.recovered_probe = true;
    missing.missing_probe_scratch = true;
    const auto incoming = missing.helper_ray;
    bool caught = false;
    try {
        missing.run();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && missing.probe_scratch_calls == 1 && missing.trace_calls == 0 &&
              missing.helper_ray == incoming && missing.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
          "missing separate probe seed fabricated zeros, traced, or rolled back prior worker stores");

    Fixture binding;
    configure_prepass(binding);
    binding.recovered_probe = true;
    binding.hook = [&](const std::string& e) {
        if (e == "probe")
            store(binding.retained_probe_fields, 0, 0xBAD);
    };
    caught = false;
    try {
        binding.run();
    } catch (const fc::UnsupportedPointWorkerPath&) {
        caught = true;
    }
    check(caught && binding.probe_scratch_calls == 1 && binding.trace_calls == 0 &&
              word(binding.helper_ray, 0) == 0 && word(binding.helper_ray, 0x10) == 0 &&
              word(binding.helper_ray, 0x14) == 0x9B9B9B9Bu && binding.helper_ray[0x45] == 0x9B,
          "default probe ignored live pointer cells or lost exact lazy-binding write prefix");

    Fixture failed;
    configure_prepass(failed);
    failed.recovered_probe = true;
    failed.hook = [&](const std::string& e) {
        if (e == "trace" && failed.inside_recovered_probe)
            throw Failure{};
    };
    caught = false;
    try {
        failed.run();
    } catch (const Failure&) {
        caught = true;
    }
    check(
        caught && failed.probe_scratch_calls == 1 && failed.trace_calls == 1 &&
            failed.scalar_calls == 0 && failed.disposals.empty() && failed.helper_ray[0x44] == 0 &&
            word(failed.retained_trace, 0x2C) == bits(1),
        "real probe trace failure swallowed earlier helper/output writes or invented worker continuation");
}
}

namespace {
unsigned leaf_join_cases{};

auto worker_leaf_resolver(Fixture& f) {
    return [&f](U token, U count) -> std::span<std::uint8_t> {
        auto it = f.memory.upper_bound(token);
        if (it == f.memory.begin())
            throw std::runtime_error("worker leaf external region is missing");
        --it;
        const U delta = token - it->first;
        if (delta > it->second.size() || count > it->second.size() - delta)
            throw std::runtime_error("worker leaf external range is missing");
        return {it->second.data() + delta, count};
    };
}

void bind_worker_leaves(Fixture& f, WorkerLeafJoin& join) {
    f.caller_abi_present = true;
    std::fill(f.caller_abi_bytes.begin(), f.caller_abi_bytes.end(), std::uint8_t{0xCC});
    f.leaf_provider =
        [&](fc::PointWorkerLeafSite site,
            fc::PointWorkerEntryPreparationContext value) -> fc::CandidateNativeAbiState& {
        check(value.parent_stack == Fixture::frame_base &&
                  value.candidate_token == Fixture::candidate_address &&
                  &value.candidate == &f.candidate &&
                  value.original_candidate_token == Fixture::candidate_address &&
                  &value.original_candidate == &f.candidate,
              "leaf provider received stale Worker identities");
        auto& cpu = join.enter(site, value);
        check(join.bind_bytes(value.parent_stack + 0x84, 1).data() == value.parent_data.data() + 0x84 &&
                  join.bind_bytes(value.candidate_token, 4).data() == f.candidate.data() &&
                  join.bind_bytes(value.parent_stack - 4, 4).data() == f.caller_abi_bytes.data() + 4,
              "leaf ABI does not share actual Worker frame/candidate/stack bytes");
        return cpu;
    };
}

void configure_leaf_condition(Fixture& f) {
    configure_movement(f, false);
    f.cell(0x42505215u) = 0;
    f.cell(0x424B1C9Du) = 1;
    f.cell(0x425009E9u) = 0;
    f.put(0x4250527Cu, 2);
    f.cell(0x42500974u) = 1;
    f.cell(0x425009DCu) = 0;
    f.put(0x425057F4u, 1);
    f.put(0x424FDD5Cu, Fixture::parameters);
    f.cell(Fixture::parameters + 0x14) = 0;
    f.cell(Fixture::profile + 0xC7E) = 0;
    f.cell(Fixture::profile + 0xC7C) = 0;
    f.cell(Fixture::profile + 0xC7D) = 0;
    f.cell(0x4223F42Cu) = 1;
    f.cell(Fixture::profile + 0xB8E) = 0;
    f.cell(Fixture::profile + 0xB8C) = 0;
    f.cell(Fixture::profile + 0xB8D) = 0;
    f.put(Fixture::profile + 0xB48, Fixture::actor);
    f.cell(Fixture::actor + 0x18C) = 0;
    f.put(Fixture::actor + 0x184, 2);
}

constexpr U leaf_member_object = 0xF40000u;

void configure_leaf_member(Fixture& f, U object = leaf_member_object) {
    store(f.candidate, 0x58, 0);
    f.put(Fixture::adjustment + 0xE8, bits(10));
    f.put(0x425051E0u, Fixture::parameters + 0x140);
    f.put(Fixture::parameters + 0x140, 9);
    f.put(0x424B0028u, 0);
    f.memory.at(Fixture::local).resize(0xA000, 0);
    f.put(Fixture::local + 0x9960, object);
    f.add(leaf_member_object, 0x200);
    f.cell(leaf_member_object + 0x109) = 0x80;
}

void require_leaf_call(const WorkerLeafJoin& join, U eip) {
    check(join.writes.size() == 1 && join.writes[0].first == Fixture::frame_base - 4u &&
              join.writes[0].second.size() == 4 && word(join.writes[0].second, 0) == eip,
          "baseline leaf did not issue its actual source CALL word");
    check(!join.reads.empty() && join.reads.back() == std::pair{Fixture::frame_base - 4u, 4u},
          "closed leaf did not consume its current physical RET word");
    check(join.unexpected_inputs == 0, "leaf acquired unavailable unrelated GP/FS/opaque inputs");
}

void worker_leaf_source_joins() {
    using Site = fc::PointWorkerLeafSite;
    using Reg = fc::CandidateNativeRegister;
    {
        ++leaf_join_cases;
        Fixture f;
        store(f.candidate, 0x58, 0);
        f.run_baseline();
        check(f.events.end() == std::find(f.events.begin(), f.events.end(), "prepare-movement") &&
                  f.caller_abi_reads == 0,
              "early global gate demanded an unreachable leaf ABI provider");
    }
    for (unsigned route = 0; route < 5; ++route) {
        ++leaf_join_cases;
        Fixture f;
        configure_leaf_condition(f);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        if (route == 0)
            f.cell(Fixture::profile + 0xC7C) = 0x80; // Partial AL, unavailable high24.
        if (route == 2 || route == 3)
            f.cell(Fixture::profile + 0xB8C) = 1;
        if (route == 2)
            f.put(Fixture::actor + 0x184, 3); // Nonzero EAX with false AL.
        if (route == 4) {
            f.cell(0x4223F42Cu) = 0;
            f.put(Fixture::actor + 0x184, 1); // First actor mismatch, full XOR.
        }
        f.run_baseline();
        const bool accepted = route == 0 || route == 3;
        check(join.sites == std::vector<Site>{Site::Condition} &&
                  join.cpu().reg(Reg::Esp).read() == Fixture::frame_base &&
                  (join.cpu().reg(Reg::Eax).read_masked(0xFFu) != 0) == accepted &&
                  (f.adjust_option == 0xFFFFFFFFu) == accepted,
              "Worker did not consume the real condition AL at its movement branch");
        require_leaf_call(join, 0x414A72F3u);
        if (route == 0) {
            bool unavailable = false;
            try {
                (void)join.cpu().reg(Reg::Eax).read();
            } catch (const fc::UnsupportedCandidateNativeAbiPath&) {
                unavailable = true;
            }
            check(unavailable && join.unexpected_inputs == 0,
                  "AL-only Worker join acquired or invented preserved high24 EAX");
        } else
            check(join.cpu().reg(Reg::Eax).read() == (route == 2   ? Fixture::actor
                                                      : route == 3 ? Fixture::actor + 1u
                                                                   : 0u),
                  "condition's complete source-defined EAX bits changed in the caller");
    }
    {
        ++leaf_join_cases;
        Fixture f;
        configure_leaf_condition(f);
        f.cell(0x42500974u) = 0;
        f.run_baseline();
        check(f.adjust_option == 0 && f.caller_abi_reads == 0,
              "false condition guard still demanded a leaf provider");
    }
    {
        ++leaf_join_cases;
        Fixture f;
        configure_leaf_condition(f);
        f.cell(0x4223F42Cu) = 0;
        f.cell(Fixture::profile + 0xB8C) = 1;
        f.cell(Fixture::local + 0x18C) = 0;
        f.put(Fixture::local + 0x184, 3);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        unsigned reads = 0;
        join.before_read = [&](U token, U) {
            if (token == Fixture::profile + 0xB48 && ++reads == 2) {
                f.put(Fixture::profile + 0xB48, Fixture::local);
                store(join.context->candidate, 0xF0, 0x55667788u);
            }
        };
        f.run_baseline();
        check(reads == 2 && join.cpu().reg(Reg::Eax).read() == Fixture::local && f.adjust_option == 0 &&
                  word(f.candidate, 0xF0) == 0x55667788u,
              "real leaf did not retain fresh actor and shared candidate mutations");
        require_leaf_call(join, 0x414A72F3u);
    }
    for (U object : {0u, leaf_member_object})
        for (unsigned flag : {0u, 0x80u}) {
            ++leaf_join_cases;
            Fixture f;
            configure_leaf_member(f, object);
            f.cell(leaf_member_object + 0x109) = static_cast<std::uint8_t>(flag);
            WorkerLeafJoin join(worker_leaf_resolver(f));
            bind_worker_leaves(f, join);
            std::optional<std::uint8_t> frame84;
            f.hook = [&](const std::string& event) {
                if (join.context && event == "global:" + std::to_string(0x42505204u))
                    frame84 = join.context->parent_data[0x84];
            };
            f.run_baseline();
            const bool accepted = object != 0 && flag != 0;
            check(join.sites == std::vector<Site>{Site::ActorMember} &&
                      join.cpu().reg(Reg::Eax).read() == object &&
                      join.cpu().reg(Reg::Ecx).read() == Fixture::local &&
                      join.cpu().reg(Reg::Esp).read() == Fixture::frame_base &&
                      frame84 == static_cast<std::uint8_t>(accepted),
                  "full-EAX member source did not control the live Worker frame+84 byte");
            const auto byte_read = "byte:" + std::to_string(leaf_member_object + 0x109);
            check((std::find(f.events.begin(), f.events.end(), byte_read) != f.events.end()) ==
                      (object != 0),
                  "member null gate acquired +109 or low-byte-zero pointer was treated as null");
            require_leaf_call(join, 0x414A8066u);
        }
    for (Site site : {Site::Condition, Site::ActorMember}) {
        ++leaf_join_cases;
        Fixture f;
        if (site == Site::Condition)
            configure_leaf_condition(f);
        else
            configure_leaf_member(f);
        std::fill(f.caller_abi_bytes.begin(), f.caller_abi_bytes.end(), std::uint8_t{0xA6});
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught && f.unbound_leaf == site && f.caller_abi_reads == 0 &&
                  std::all_of(f.caller_abi_bytes.begin(), f.caller_abi_bytes.end(),
                              [](auto b) { return b == 0xA6; }) &&
                  f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
              "missing provider invented CALL input, used raw fallback or erased prior writes");
    }
    for (Site site : {Site::Condition, Site::ActorMember}) {
        ++leaf_join_cases;
        Fixture f;
        if (site == Site::Condition)
            configure_leaf_condition(f);
        else
            configure_leaf_member(f);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        join.missing_read =
            site == Site::Condition ? Fixture::profile + 0xC7E : Fixture::local + 0x9960;
        std::uint8_t frame84{};
        join.before_read = [&](U token, U) {
            if (join.missing_read == token)
                frame84 = join.context->parent_data[0x84];
        };
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const std::runtime_error& e) {
            caught = std::string(e.what()) == "missing worker leaf byte input";
        }
        const U return_eip = site == Site::Condition ? 0x414A72F3u : 0x414A8066u;
        check(caught && join.writes.size() == 1 && word(f.caller_abi_bytes, 4) == return_eip &&
                  join.cpu().reg(Reg::Esp).read() == Fixture::frame_base - 4u &&
                  f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu && word(f.candidate, 0x24) == bits(8) &&
                  join.unexpected_inputs == 0,
              "failed leaf lost the actual CALL prefix or continued the Worker");
        if (site == Site::Condition)
            check(f.adjust_option == 0xFFFFFFFFu && join.cpu().reg(Reg::Ecx).read() == Fixture::profile,
                  "condition load failure ran later movement policy or lost prior ECX");
        else
            check(frame84 == 0xA5, "member load failure published a reduction flag");
    }
    {
        ++leaf_join_cases;
        Fixture f;
        configure_leaf_member(f);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        std::uint8_t frame84{};
        join.before_read = [&](U token, U) {
            if (token == Fixture::frame_base - 4u) {
                frame84 = join.context->parent_data[0x84];
                store(f.caller_abi_bytes, 4, 0xBAD0E1F0u);
            }
        };
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedCandidateNativeAbiPath&) {
            caught = true;
        }
        check(caught && word(f.caller_abi_bytes, 4) == 0xBAD0E1F0u &&
                  join.cpu().reg(Reg::Eax).read() == leaf_member_object && frame84 == 0xA5,
              "changed current RET word was ignored or a caller flag was published after rejection");
    }
    for (Site site : {Site::Condition, Site::ActorMember}) {
        ++leaf_join_cases;
        Fixture f;
        if (site == Site::Condition)
            configure_leaf_condition(f);
        else
            configure_leaf_member(f);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        join.before_write = [&](U token, std::span<const std::uint8_t> bytes) {
            check(token == Fixture::frame_base - 4u && bytes.size() == 4 &&
                      word(bytes, 0) == (site == Site::Condition ? 0x414A72F3u : 0x414A8066u),
                  "source CALL write failure occurred at the wrong site");
            throw Failure{};
        };
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const Failure&) {
            caught = true;
        }
        check(caught && join.reads.empty() && join.writes.empty() &&
                  join.cpu().reg(Reg::Esp).read() == Fixture::frame_base &&
                  word(f.caller_abi_bytes, 4) == 0xCCCCCCCCu &&
                  f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
              "failed source CALL store entered the leaf, advanced ESP or erased Worker prefix");
    }
    for (Site site : {Site::Condition, Site::ActorMember}) {
        ++leaf_join_cases;
        Fixture f;
        if (site == Site::Condition)
            configure_leaf_condition(f);
        else
            configure_leaf_member(f);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        const auto acquire = f.leaf_provider;
        f.leaf_provider =
            [&, acquire](Site reached,
                         fc::PointWorkerEntryPreparationContext value) -> fc::CandidateNativeAbiState& {
            auto& cpu = acquire(reached, value);
            cpu.define_register(Reg::Esp, Fixture::frame_base - 0x10u);
            return cpu;
        };
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        bool untouched = false;
        try {
            (void)join.cpu().reg(Reg::Ecx).read();
        } catch (const fc::UnsupportedCandidateNativeAbiPath&) {
            untouched = true;
        }
        check(caught && untouched && join.reads.empty() && join.writes.empty() &&
                  join.cpu().reg(Reg::Esp).read() == Fixture::frame_base - 0x10u &&
                  word(f.caller_abi_bytes, 4) == 0xCCCCCCCCu,
              "wrong current ESP reached a source CALL or callee-register setup");
    }
    {
        ++leaf_join_cases;
        Fixture f;
        configure_leaf_member(f);
        constexpr U actor_at_call_word = Fixture::frame_base - 0x9964u;
        f.add(actor_at_call_word, 0x9A00);
        f.put(Fixture::actor_cell, actor_at_call_word);
        f.add(0x414A8066u, 0x10A);
        f.cell(0x414A8066u + 0x109u) = 1;
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        std::optional<std::uint8_t> frame84;
        f.hook = [&](const std::string& event) {
            if (join.context && event == "global:" + std::to_string(0x42505204u))
                frame84 = join.context->parent_data[0x84];
        };
        f.run_baseline();
        check(join.sites == std::vector<Site>{Site::ActorMember} &&
                  join.cpu().reg(Reg::Eax).read() == 0x414A8066u &&
                  join.cpu().reg(Reg::Ecx).read() == actor_at_call_word && frame84 == 1 &&
                  std::count(join.reads.begin(), join.reads.end(),
                             std::pair{Fixture::frame_base - 4u, 4u}) == 2,
              "getter did not see the CALL-word alias or parent did not consume its returned pointer");
        require_leaf_call(join, 0x414A8066u);
    }
    for (Site site : {Site::Condition, Site::ActorMember}) {
        ++leaf_join_cases;
        Fixture f;
        if (site == Site::Condition)
            configure_leaf_condition(f);
        else
            configure_leaf_member(f);
        WorkerLeafJoin join(worker_leaf_resolver(f));
        bind_worker_leaves(f, join);
        bool caught = false;
        try {
            f.run();
        } catch (const Failure& failure) {
            caught = failure.raw_leaf == site;
        }
        check(caught && join.sites.empty() && join.writes.empty() && f.caller_abi_reads == 0,
              "raw Worker API stopped using its original named leaf effect");
    }
}
}

namespace {
unsigned filter_join_cases{};
using FilterSite = fc::PointWorkerFilterSite;

void configure_filter_path(Fixture& f, FilterSite site) {
    if (site == FilterSite::ReferenceProbe) {
        configure_prepass(f);
        f.candidate[0x1E] = 1;
        store(f.candidate, 0x58, 0);
    } else
        configure_movement(f, true);
}

void bind_worker_filters(Fixture& f, WorkerFilterJoin& join) {
    f.native_caller_bytes.fill(0xCC);
    f.caller_abi_present = true;
    f.filter_provider =
        [&](FilterSite site,
            fc::PointWorkerEntryPreparationContext value) -> fc::CandidateNativeAbiState& {
        check(value.parent_stack == Fixture::frame_base &&
                  value.candidate_token == Fixture::candidate_address &&
                  &value.candidate == &f.candidate,
              "filter provider received different Worker storage");
        auto& cpu = join.enter(site, value);
        check(join.bind_bytes(value.parent_stack + 0x1F8u, 16).data() ==
                      value.parent_data.data() + 0x1F8u &&
                  join.bind_bytes(value.parent_stack - 8u, 8).data() == f.caller_abi_bytes.data(),
              "filter output or physical arguments use a shadow backing");
        return cpu;
    };
}

WorkerFilterJoin::Output expected_filter_output(std::array<U, 3> fields = {Fixture::local, 8, 0}) {
    WorkerFilterJoin::Output output{};
    store(output, 0, 0x4206D2C4u);
    for (U n = 0; n < fields.size(); ++n)
        store(output, (n + 1u) * 4u, fields[n]);
    return output;
}

void require_filter_log(WorkerFilterJoin& join, FilterSite site, std::size_t ordinal = 0,
                        std::array<U, 3> fields = {Fixture::local, 8, 0}) {
    constexpr U s = Fixture::frame_base, output = s + 0x1F8u;
    const U ret = site == FilterSite::ReferenceProbe ? 0x414A646Bu : 0x414A768Fu;
    const std::array<U, 9> addresses{s - 4u, s - 8u,      s - 0xCu,    s - 0x10u,    s - 0x14u,
                                     output, output + 4u, output + 8u, output + 0xCu};
    const std::array<U, 9> values{0,           8,         Fixture::local, ret,      s,
                                  0x4206D2C4u, fields[0], fields[1],      fields[2]};
    check(join.writes.size() >= (ordinal + 1u) * addresses.size(),
          "source filter write sequence is incomplete");
    for (std::size_t n = 0; n < addresses.size(); ++n) {
        const auto& write = join.writes[ordinal * addresses.size() + n];
        check(write.first == addresses[n] && write.second.size() == 4 &&
                  word(write.second, 0) == values[n],
              "source filter changed PUSH/CALL/save/object write order or values");
    }
    const std::array<U, 5> read_addresses{s - 4u, s - 8u, s - 0xCu, s - 0x14u, s - 0x10u};
    check(join.reads.size() >= (ordinal + 1u) * read_addresses.size(),
          "source filter physical reads are incomplete");
    for (std::size_t n = 0; n < read_addresses.size(); ++n)
        check(join.reads[ordinal * read_addresses.size() + n] == std::pair{read_addresses[n], 4u},
              "filter did not read reversed physical formals before saved ESI and RET12");
    check(join.completed_output.at(ordinal) == expected_filter_output(fields) &&
              join.cpu().reg(fc::CandidateNativeRegister::Esp).read() == s &&
              join.cpu().reg(fc::CandidateNativeRegister::Esi).read() == s &&
              join.cpu().reg(fc::CandidateNativeRegister::Eax).read() == output &&
              join.cpu().reg(fc::CandidateNativeRegister::Ecx).read() == fields[2] &&
              join.cpu().reg(fc::CandidateNativeRegister::Edx).read() == fields[1] &&
              join.unexpected_inputs == 0,
          "Filter11 did not retain source return registers, live output and RET12 balance");
}

void observe_filter_downstream(Fixture& f, WorkerFilterJoin& join, unsigned& observations) {
    f.hook = [&](const std::string& event) {
        if (join.context && (event == "probe" || event == "trace")) {
            const auto bytes = join.bind_bytes(Fixture::frame_base + 0x1F8u, 16);
            check(!join.completed_output.empty() &&
                      std::equal(bytes.begin(), bytes.end(), join.completed_output.back().begin()) &&
                      bytes.data() == join.context->parent_data.data() + 0x1F8u,
                  "downstream probe or trace did not see the same constructed sixteen bytes");
            ++observations;
        }
    };
}

void worker_filter_source_joins() {
    using Reg = fc::CandidateNativeRegister;
    constexpr U s = Fixture::frame_base, output = s + 0x1F8u;
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference}) {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, site);
        WorkerFilterJoin join(f.native_caller_bytes);
        bind_worker_filters(f, join);
        unsigned seen{};
        observe_filter_downstream(f, join, seen);
        f.run_baseline();
        check(join.sites == std::vector<FilterSite>{site} && join.writes.size() == 9 &&
                  join.reads.size() == 5 && seen != 0 &&
                  std::count(f.events.begin(), f.events.end(), "filter-worker") == 0,
              "baseline Worker did not reach its real selected Filter11 call");
        require_filter_log(join, site);
        if (site == FilterSite::ReferenceProbe)
            check(join.cpu().reg(Reg::Ebx).read() == output,
                  "reference caller did not keep its source LEA EBX result");
        else {
            bool unbound = false;
            try {
                (void)join.cpu().reg(Reg::Ebx).read();
            } catch (const fc::UnsupportedCandidateNativeAbiPath&) {
                unbound = true;
            }
            check(unbound, "movement filter acquired or invented untouched EBX");
        }
    }
    {
        ++filter_join_cases;
        Fixture f;
        configure_prepass(f);
        configure_movement(f, true);
        WorkerFilterJoin join(f.native_caller_bytes);
        bind_worker_filters(f, join);
        unsigned seen{};
        observe_filter_downstream(f, join, seen);
        f.run_baseline();
        check(join.sites == std::vector<FilterSite>{FilterSite::ReferenceProbe,
                                                    FilterSite::MovementReference} &&
                  join.writes.size() == 18 && join.reads.size() == 10 && seen >= 3 &&
                  join.entered_output.at(1) == join.completed_output.at(0),
              "both actual filter callers did not share the same live object and ABI invocation");
        require_filter_log(join, FilterSite::ReferenceProbe);
        require_filter_log(join, FilterSite::MovementReference, 1);
    }
    {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, FilterSite::ReferenceProbe);
        bool source_seen = false;
        f.hook = [&](const std::string& event) {
            if (event == "probe") {
                source_seen = f.active_filter && f.active_filter->completed_output.size() == 1 &&
                              f.active_filter->completed_output[0] == expected_filter_output();
            }
        };
        f.run_baseline();
        check(source_seen && !f.active_filter,
              "existing baseline fixture did not acquire actual source filter ABI lazily");
    }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference}) {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, site);
        WorkerFilterJoin join(f.native_caller_bytes);
        bind_worker_filters(f, join);
        constexpr std::array<U, 3> changed{0x12345678u, 0x87654321u, 0xABCDEF01u};
        bool changed_at_call = false;
        join.before_write = [&](U token, std::span<const std::uint8_t>) {
            if (token == s - 0x10u) {
                // The three source PUSHes have completed. Replace their live
                // current bytes before the closed callee acquires its formals.
                auto stack = join.stack();
                store(stack, 8, changed[0]);
                store(stack, 0xC, changed[1]);
                store(stack, 0x10, changed[2]);
                changed_at_call = true;
            }
        };
        unsigned seen{};
        observe_filter_downstream(f, join, seen);
        f.run_baseline();
        check(changed_at_call && seen != 0,
              "changed physical formals did not reach a real downstream filter consumer");
        require_filter_log(join, site, 0, changed);
    }
    for (unsigned gate = 0; gate < 3; ++gate) {
        ++filter_join_cases;
        Fixture f;
        store(f.candidate, 0x58, 0);
        if (gate == 1) {
            configure_filter_path(f, FilterSite::ReferenceProbe);
            f.cell(0x424B1C9Cu) = 1;
        } else if (gate == 2) {
            configure_filter_path(f, FilterSite::MovementReference);
            f.put(0x424F4B10u, 0);
        }
        unsigned providers{};
        f.filter_provider =
            [&](FilterSite, fc::PointWorkerEntryPreparationContext) -> fc::CandidateNativeAbiState& {
            ++providers;
            throw Failure{};
        };
        f.run_baseline();
        check(providers == 0 && f.caller_abi_reads == 0,
              "unreached filter site demanded a provider or physical stack bytes");
    }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference}) {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, site);
        f.missing_filter_inputs = true;
        f.native_caller_bytes.fill(0xA6);
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedPointWorkerPath&) {
            caught = true;
        }
        check(caught && f.unbound_filter == site && f.trace_calls == 0 && f.probe_calls == 0 &&
                  std::all_of(f.native_caller_bytes.begin(), f.native_caller_bytes.end(),
                              [](auto b) { return b == 0xA6; }) &&
                  f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu &&
                  std::count(f.events.begin(), f.events.end(), "filter-worker") == 0,
              "missing filter ABI used a completed-effect fallback, wrote the stack or erased prefix");
    }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference})
        for (unsigned stage = 0; stage < 9; ++stage) {
            ++filter_join_cases;
            Fixture f;
            configure_filter_path(f, site);
            WorkerFilterJoin join(f.native_caller_bytes);
            bind_worker_filters(f, join);
            join.failed_write = stage;
            join.write_prefix = stage < 5 ? 1 : 2;
            bool caught = false;
            try {
                f.run_baseline();
            } catch (const std::runtime_error& e) {
                caught = std::string(e.what()) == "partial Worker filter source write";
            }
            const U ret = site == FilterSite::ReferenceProbe ? 0x414A646Bu : 0x414A768Fu;
            const std::array<U, 9> values{0, 8, Fixture::local, ret, s, 0x4206D2C4u, Fixture::local,
                                          8, 0};
            auto expected = join.entered_output.at(0);
            if (stage >= 5) {
                for (unsigned n = 5; n < stage; ++n)
                    store(expected, (n - 5u) * 4u, values[n]);
                for (unsigned n = 0; n < join.write_prefix; ++n)
                    expected[(stage - 5u) * 4u + n] =
                        static_cast<std::uint8_t>(values[stage] >> (n * 8u));
            } else {
                const U token = s - (stage + 1u) * 4u;
                const U offset = token - (s - 0x14u);
                for (unsigned n = 0; n < 4; ++n)
                    check(f.native_caller_bytes[offset + n] ==
                              (n < join.write_prefix
                                   ? static_cast<std::uint8_t>(values[stage] >> (n * 8u))
                                   : 0xCCu),
                          "failed PUSH/CALL/save did not retain its exact byte prefix");
            }
            check(caught && join.failed_output == expected && join.writes.size() == stage &&
                      join.write_attempts == stage + 1u &&
                      join.cpu().reg(Reg::Esp).read() == s - std::min(stage, 5u) * 4u &&
                      f.trace_calls == 0 && f.probe_calls == 0 &&
                      f.get(Fixture::entry + 0xB4) == 0xFFFFFFFFu,
                  "filter write failure advanced a later stage, rolled back bytes or continued Worker");
        }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference})
        for (unsigned stage = 0; stage < 5; ++stage) {
            ++filter_join_cases;
            Fixture f;
            configure_filter_path(f, site);
            WorkerFilterJoin join(f.native_caller_bytes);
            bind_worker_filters(f, join);
            const std::array<U, 5> cells{s - 4u, s - 8u, s - 0xCu, s - 0x14u, s - 0x10u};
            join.missing_read = cells[stage];
            bool caught = false;
            try {
                f.run_baseline();
            } catch (const std::runtime_error& e) {
                caught = std::string(e.what()) == "missing Worker filter source read";
            }
            const auto expected = stage < 3 ? join.entered_output.at(0) : expected_filter_output();
            check(caught && join.failed_output == expected && join.reads.size() == stage + 1u &&
                      join.writes.size() == (stage < 3 ? 5u : 9u) &&
                      join.cpu().reg(Reg::Esp).read() == s - (stage == 4 ? 0x10u : 0x14u) &&
                      f.trace_calls == 0 && f.probe_calls == 0,
                  "filter read failure lost source formal/store/save/RET timing");
        }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference}) {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, site);
        WorkerFilterJoin join(f.native_caller_bytes);
        bind_worker_filters(f, join);
        join.short_read = s - 0xCu;
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const std::runtime_error&) {
            caught = true;
        }
        check(caught && join.reads.size() == 3 && join.writes.size() == 5 &&
                  join.failed_output == join.entered_output.at(0) &&
                  join.cpu().reg(Reg::Esp).read() == s - 0x14u,
              "short physical formal was padded or published output before all three reads");
    }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference}) {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, site);
        WorkerFilterJoin join(f.native_caller_bytes);
        bind_worker_filters(f, join);
        join.before_read = [&](U token, U) {
            if (token == s - 0x10u) {
                auto stack = join.stack();
                store(stack, 4, 0xBAD0E1F0u);
            }
        };
        bool caught = false;
        try {
            f.run_baseline();
        } catch (const fc::UnsupportedCandidateNativeAbiPath&) {
            caught = true;
        }
        check(caught &&
                  join.completed_output ==
                      std::vector<WorkerFilterJoin::Output>{expected_filter_output()} &&
                  join.cpu().reg(Reg::Esi).read() == s &&
                  join.cpu().reg(Reg::Esp).read() == s - 0x10u &&
                  word(join.stack(), 4) == 0xBAD0E1F0u && f.trace_calls == 0 && f.probe_calls == 0,
              "filter ignored the current RET word or continued the parent after a rejected RET12");
    }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference})
        for (bool wrong_esi : {false, true}) {
            ++filter_join_cases;
            Fixture f;
            configure_filter_path(f, site);
            WorkerFilterJoin join(f.native_caller_bytes);
            bind_worker_filters(f, join);
            const auto acquire = f.filter_provider;
            f.filter_provider =
                [&, acquire](
                    FilterSite reached,
                    fc::PointWorkerEntryPreparationContext context) -> fc::CandidateNativeAbiState& {
                auto& cpu = acquire(reached, context);
                cpu.define_register(wrong_esi ? Reg::Esi : Reg::Esp, s - 0x10u);
                return cpu;
            };
            bool caught = false;
            try {
                f.run_baseline();
            } catch (const fc::UnsupportedPointWorkerPath&) {
                caught = true;
            }
            check(caught && join.writes.empty() && join.reads.empty() && join.write_attempts == 0 &&
                      std::all_of(f.native_caller_bytes.begin(), f.native_caller_bytes.end(),
                                  [](auto b) { return b == 0xCC; }),
                  "wrong current Worker ESP/ESI reached a filter stack or output write");
        }
    for (FilterSite site : {FilterSite::ReferenceProbe, FilterSite::MovementReference}) {
        ++filter_join_cases;
        Fixture f;
        configure_filter_path(f, site);
        WorkerFilterJoin join(f.native_caller_bytes);
        bind_worker_filters(f, join);
        f.run();
        check(join.sites.empty() && join.writes.empty() &&
                  std::count(f.events.begin(), f.events.end(), "filter-worker") == 1 &&
                  f.caller_abi_reads == 0,
              "raw Worker changed its existing typed filter-effect route");
    }
}
}

int worker_filter_source_join_main() {
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked SSE/gradual underflow required");
        worker_filter_source_joins();
        std::cout << "point worker filter joins: " << checks << " checks passed; " << filter_join_cases
                  << " cases\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "point worker filter joins failed after " << checks << " checks: " << e.what()
                  << '\n';
        return 1;
    }
}

int worker_leaf_source_join_main() {
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked SSE/gradual underflow required");
        worker_leaf_source_joins();
        std::cout << "point worker leaf joins: " << checks << " checks passed; " << leaf_join_cases
                  << " cases\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "point worker leaf joins failed after " << checks << " checks: " << e.what()
                  << '\n';
        return 1;
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--filter-source-join")
        return worker_filter_source_join_main();
    if (argc == 2 && std::string(argv[1]) == "--leaf-source-join")
        return worker_leaf_source_join_main();
    if (argc != 1) {
        std::cerr << "unexpected point worker fixture arguments\n";
        return 2;
    }
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked SSE/gradual underflow required");
        full_center_pipeline();
        row_order_and_failure_prefix();
        prepass_centroid_and_live_storage();
        first_pose_requests();
        recovered_worker_policy();
        recovered_construction_fallback();
        recovered_scale_retry();
        row_selection_boundaries();
        native_gates_dispatch_and_lazy_reads();
        explicit_domains_and_prefixes();
        movement_rays_and_history_modes();
        general_centroid_and_quantity_extremes();
        reuse_after_ready_point();
        ready_before_weighted_update();
        counted_before_first_selection();
        spatial_after_percentage_rejection();
        percentage_preference_cycle();
        credited_sample_suffix();
        pose_gate_and_sample_order();
        independent_policy_boxes();
        capsule_percentage_boundary();
        special_policy_order();
        qualified_group_stop_and_fresh_kind();
        redirected_inputs_and_live_native_cells();
        readiness_epoch_snapshot();
        final_native_spill_regressions();
        recovered_probe_connected_paths();
        baseline_worker_trace_operands();
        baseline_history_preparation_defaults();
        baseline_bank_defaults();
        baseline_settings_defaults();
        settings_and_policy_sample_stride();
        baseline_final_receiver();
        baseline_current_stack_reader_alias();
        std::cout << "point worker: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "point worker failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
