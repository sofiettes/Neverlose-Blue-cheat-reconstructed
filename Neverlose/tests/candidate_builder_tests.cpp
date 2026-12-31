#include "fc/candidate_builder.hpp"
#include "fc/candidate_selection_corridor.hpp"
#include "point_worker_filter_join.hpp"
#include "fc/candidate_history.hpp"
#include "fc/candidate_entry_state.hpp"
#include "fc/point_calculation_gates.hpp"
#include <algorithm>
#include <bit>
#include <cfenv>
#include <cmath>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <xmmintrin.h>

namespace {
using U = std::uint32_t;
unsigned checks{};

void check(bool value, const char* why) {
    ++checks;
    if (!value)
        throw std::runtime_error(why);
}

U bits(float x) {
    return std::bit_cast<U>(x);
}

template <class T> U word(const T& bytes, std::size_t at) {
    return static_cast<U>(bytes[at]) | static_cast<U>(bytes[at + 1]) << 8 |
           static_cast<U>(bytes[at + 2]) << 16 | static_cast<U>(bytes[at + 3]) << 24;
}

template <class T> void store(T& bytes, std::size_t at, U value) {
    for (unsigned i = 0; i < 4; ++i)
        bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

struct Failure {};

struct Math final : fc::CandidateGeometryMath {
    float sqrt_value(float x) noexcept override { return std::sqrt(x); }

    double atan2_value(double y, double x) noexcept override { return std::atan2(y, x); }

    double fmod_value(double x, double y) noexcept override { return std::fmod(x, y); }
};

// The existing authored worker fixture is reused as explicit native inputs.
// Shared token reads/writes below bind the parent fixture's same actual memory;
// every callback still invokes the real worker/factor/feedback prefix.
struct WorkerFixture final : fc::PointWorkerEffects,
                             fc::PointScalarTransformEffects,
                             fc::PointConstructionEffects,
                             fc::PointCalculatorEffects,
                             fc::PointPoseCountEffects,
                             fc::CandidateFeedbackEffects,
                             fc::CandidateResultProfile,
                             fc::PointWorkerCalculatorScratch,
                             fc::PointCalculationGateEffects {
    static constexpr U actor = 0x100000, entry = 0x200000, metadata = 0x300000,
                       metadata_cell_token = 0x400000, profile = 0x500000, nested = 0x600000,
                       parameters = 0x700000, adjustment = 0x800000, clock = 0x900000,
                       actor_cell = 0xA00000, local = 0xB00000, context = 0xC00000,
                       frame_base = 0xD00000, peb = 0xE00000, candidate_address = 0xF00000,
                       reference_address = 0xF10000, filter_address = 0xF20000;
    std::map<U, std::vector<std::uint8_t>> memory;
    std::function<std::uint8_t&(U)> shared_cell;
    std::map<U, fc::CandidatePointResult> slots;
    fc::CandidateResultRecord candidate{};
    fc::PointWorkerIncomingScratch scratch;
    fc::PointCalculatorIncomingScratch calculator_scratch{};
    fc::ProbeRayBytes helper_ray{};
    std::array<std::uint8_t, 12> reference{};
    std::array<fc::PointRayPrimitive, 19> primitives{};
    std::function<std::span<const fc::PointRayPrimitive>(U)> pose_view;
    std::array<fc::PointRayEntry, 1> entries{{{0, 1, 0}}};
    std::vector<std::string> events;
    std::vector<std::array<U, 2>> allocations, disposals;
    std::vector<fc::PointWorkerCalculatorSite> sites;
    std::vector<U> kinds;
    std::vector<fc::CandidatePointResult> observed_points;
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
    fc::PointScalarBits3 probe_endpoint{};
    unsigned epoch_calls{};
    U trace_tail_after_backend{};
    U expected_worker_filter{frame_base + 0x1F8};
    U expected_trace_object{0x53267404u};
    bool angular_pass{true};
    bool saw_alternate_candidate{};
    Math math;
    const std::uint8_t* expected_reference{reference.data()};
    fc::CandidateResultRecord* active_candidate{&candidate};
    U bound_reference_token{reference_address}, bound_candidate_token{candidate_address};
    std::array<std::uint8_t, 0x14> native_filter_stack;
    std::unique_ptr<WorkerFilterJoin> native_filter;

    WorkerFixture() {
        native_filter_stack.fill(0xA5);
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

    std::uint8_t& cell(U address) {
        if (shared_cell)
            return shared_cell(address);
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
        check(&value == active_candidate, "candidate binding lost identity");
        return bound_candidate_token;
    }

    U frame_token() override {
        event("frame-binding");
        return frame_base;
    }

    U reference_token(std::span<const std::uint8_t> value) override {
        check(value.data() == expected_reference, "reference token binding differs");
        return bound_reference_token;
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

    void observe_entry_preparation(U object, U elapsed, U option) {
        const auto expected = static_cast<float>(std::bit_cast<std::int32_t>(last_timing)) * .015625f;
        check(object == entry, "entry call object differs");
        check(elapsed == bits(expected), "signed tick*time calculation differs");
        check(option == 0xA5A5A501u, "entry option high incoming bytes were replaced");
        event("prepare-entry");
    }

    void prepare_entry_413f3ac0(U object, U elapsed, U option) override {
        observe_entry_preparation(object, elapsed, option);
    }

    // Explicit actual-callee fixture contract; the real default History route
    // is tested by the worker suite. This does not delegate to the raw effect.
    void prepare_entry_baseline_413f3ac0(U object, U elapsed, U option,
                                         fc::PointWorkerEntryPreparationContext context_value,
                                         fc::WrapperInstructionOperands&) override {
        const auto outgoing = context_value.caller_stack.bind_bytes(context_value.outgoing_token, 8);
        check(context_value.parent_stack == frame_base &&
                  context_value.outgoing_token == frame_base - 8,
              "baseline preparation caller/outgoing token differs");
        check(outgoing.size() == 8 && word(outgoing, 0) == elapsed && word(outgoing, 4) == option &&
                  word(context_value.parent_data, 0x1C8) == elapsed &&
                  word(context_value.parent_data, 0x1CC) == option,
              "baseline preparation lost actual parent/outgoing raw argument bytes");
        check(context_value.candidate_token == bound_candidate_token &&
                  &context_value.candidate == active_candidate &&
                  context_value.original_candidate_token == bound_candidate_token &&
                  &context_value.original_candidate == active_candidate,
              "baseline preparation live candidate identity differs");
        observe_entry_preparation(object, elapsed, option);
    }

    void prepare_candidate_4148bcf0(fc::CandidateResultRecord&) override { event("prepare-first"); }

    void prepare_candidate_baseline_4148bcf0(fc::PointWorkerEntryPreparationContext,
                                             fc::WrapperInstructionOperands&) override {
        event("prepare-first");
    }

    void prepare_candidate_4149dfe0(fc::CandidateResultRecord&) override { event("prepare-second"); }

    void prepare_candidate_41478530(fc::CandidateResultRecord&, U) override { event("prepare-final"); }

    U prepare_candidate_baseline_41478530(fc::PointWorkerEntryPreparationContext value, U,
                                          fc::WrapperInstructionOperands&) override {
        event("prepare-final");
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

    fc::CandidateNativeAbiState& filter_inputs(fc::PointWorkerFilterSite site,
                                               fc::PointWorkerEntryPreparationContext value) override {
        if (!native_filter) {
            native_filter = std::make_unique<WorkerFilterJoin>(native_filter_stack);
            native_filter->before_write = [this](U address, std::span<const std::uint8_t>) {
                if (address != native_filter->context->parent_stack + 0x1F8u)
                    return;
                using Reg = fc::CandidateNativeRegister;
                auto& cpu = native_filter->cpu();
                check(cpu.reg(Reg::Esi).read() == local && cpu.reg(Reg::Edx).read() == 8 &&
                          cpu.reg(Reg::Ecx).read() == 0,
                      "worker native filter arguments differ");
                event("filter-worker");
            };
        }
        return native_filter->enter(site, value);
    }

    std::span<std::uint8_t> current_caller_stack_bytes(U token, U count) override {
        if (!native_filter)
            return fc::PointWorkerEffects::current_caller_stack_bytes(token, count);
        const U delta = token - (native_filter->context->parent_stack - 8u);
        if (delta > 8u || count > 8u - delta)
            throw std::runtime_error("worker filter caller window is outside the supplied stack");
        return std::span(native_filter_stack).subspan(12u + delta, count);
    }

    void construct_filter_41b7fca0(std::span<std::uint8_t, 0x10>, U object, U mode, U zero) override {
        check(object == local && mode == 8 && zero == 0, "worker filter arguments differ");
        event("filter-worker");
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
        for (U i = 0; i < 3; ++i)
            probe_endpoint[i] = word(end, i * 4);
        ++probe_calls;
        event("baseline-probe");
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
        check(object == expected_trace_object && filter == expected_worker_filter,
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

    U object_41b70930(U) override { throw Failure{}; }

    void prepare_candidate_4148ec00(fc::CandidateResultRecord&) override { event("prepare-movement"); }

    bool condition_414f2240() override { throw Failure{}; }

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

    U policy_4139cbe0_return_bits(U object, U, U param, U zero) override {
        check(object == adjustment && param == parameters && zero == 0,
              "worker policy arguments differ");
        event("policy");
        return policy_bits;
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

    U current_scalar_identifier() override { return 0; }

    U parameter_object() override { return parameters; }

    U math_420338d0_return_bits(double x) override { return bits(static_cast<float>(std::sin(x))); }

    U fallback_412c0bf0_return_bits(U, U) override { return 0; }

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

    void adjust_policy(fc::PointPolicyAdjustState) override { throw Failure{}; }

    void adjust_policy_view(fc::PointPolicyAdjustViewState) override { throw Failure{}; }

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

    std::span<const fc::PointRayPrimitive> pose_primitives(const fc::CandidateResultRecord& c,
                                                           U pose) override {
        if (&c == &alternate_candidate)
            saw_alternate_candidate = true;
        if (pose_view)
            return pose_view(pose);
        return primitives;
    }

    U sample_group_word(U, U) override { throw Failure{}; }

    fc::PointScalarBits2 sample_pair(U) override { throw Failure{}; }

    const fc::PointCalculatorIncomingScratch& incoming(fc::PointWorkerCalculatorSite site,
                                                       U ordinal) override {
        check(ordinal == scratch_calls++, "nested scratch invocation ordinal differs");
        sites.push_back(site);
        event("scratch");
        return calculator_scratch;
    }

    U read_index() noexcept override { return 0; }

    U read_flags(U) noexcept override { return 0; }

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

    // Candidate feedback takes the proved nonzero query branch in this fixture.
    std::uint8_t query_41b72a10_byte_13c(U) override {
        event("feedback-query");
        return 1;
    }

    U owner_base() override { throw Failure{}; }

    void collect_414c3840(U, fc::TargetFeedbackPointerVector&, U, U) override { throw Failure{}; }

    U read_word(U address) override { return get(address); }

    std::uint8_t read_byte(U address) override { return cell(address); }

    void write_word(U address, U value) override { put(address, value); }

    void release_41da7be5(U, U) override { throw Failure{}; }

    U peb_object() override { return peb; }

    std::int32_t tls_epoch() override { return 0; }

    fc::TargetFeedbackQueryResult query_virtual20(U, U) override { throw Failure{}; }

    std::uint8_t gate_41b71c70() override { throw Failure{}; }

    U selection_41348a60(U, U, U) override { throw Failure{}; }

    std::uint8_t predicate_413353e0(U, U) override { throw Failure{}; }

    U entity_413130e0(U) override { throw Failure{}; }

    void update_413fd8f0(U, U, U, U) override { throw Failure{}; }

    std::uint16_t classify_float_bits(U) override { throw Failure{}; }

    U fmod_return_bits(double, double) override { throw Failure{}; }

    U atan2_return_bits(double, double) override { throw Failure{}; }

    void grow_insert_412f0f50(fc::TargetFeedbackPointerVector&, U, U) override { throw Failure{}; }

    void append_41335240(fc::TargetFeedbackPointerVector&, fc::TargetFeedbackWordSource) override {
        throw Failure{};
    }

    void destroy_412a25c0(fc::TargetFeedbackPointerVector&) override { throw Failure{}; }
};

struct Region {
    std::vector<std::uint8_t> bytes;
    bool live = true;
};

struct RecordBlock {
    U payload{}, requested{};
    std::vector<fc::CandidateResultRecord> records;
    std::array<std::uint8_t, 32> header;
    bool live = true;
};

struct ConstructorFrame {
    U token;
    std::array<std::uint8_t, 0xB8> bytes;
};

struct ArgumentBlock {
    U token;
    std::array<std::uint8_t, 28> bytes;
};

struct MissingStateEffects final : fc::CandidateEntryStateEffects {
    unsigned calls{};

    U instruction_operand_word(U) override {
        ++calls;
        throw fc::UnsupportedCandidateBuilderPath("missing actual state operand");
    }

    U actor_index_virtual28_from_target(U, U, U) override {
        ++calls;
        throw fc::UnsupportedCandidateBuilderPath("missing actual state index call");
    }

    U convar_integer_virtual34_from_target(U, U, U) override {
        ++calls;
        throw fc::UnsupportedCandidateBuilderPath("missing actual state convar call");
    }

    std::uint8_t engine_virtual174_al_from_target(U, U, U) override {
        ++calls;
        throw fc::UnsupportedCandidateBuilderPath("missing actual state engine call");
    }

    U sin_420338d0_binary32(double) override {
        ++calls;
        throw fc::UnsupportedCandidateBuilderPath("missing actual state CRT sin");
    }

    U cos_42030390_binary32(double) override {
        ++calls;
        throw fc::UnsupportedCandidateBuilderPath("missing actual state CRT cos");
    }
};

struct Fixture final : fc::CandidateBuilderEffects,
                       fc::CandidateEligibilityEffects,
                       fc::CandidateConstructorEffects,
                       fc::CandidatePopulationEffects,
                       fc::CandidateDispatchBindings,
                       fc::CandidateDispatchEffects,
                       fc::CandidateHistoryEffects {
    static constexpr U arguments = 0x10000, candidates = 0x20000, pointers = 0x30000, output = 0x40000,
                       reference_token_value = 0x50000, builder_stack = 0x21000000,
                       initial_pointers = 0x24000000, collector_pointers = 0x25000000,
                       history_owner = 0x35000000, local_cell = 0x36000000,
                       optional_object = 0x37000000, optional_value = 0x38000000,
                       entity_interface = 0x3D000000, position = 0x39000000, angles = 0x3A000000,
                       bones = 0x3B000000, pool = 0x50000000, handles = 0x51000000;
    std::map<U, Region> regions;
    std::map<U, RecordBlock> blocks;
    std::vector<std::unique_ptr<ConstructorFrame>> constructor_frames;
    std::vector<std::unique_ptr<ArgumentBlock>> argument_blocks;
    std::map<U, std::unique_ptr<WorkerFixture>> workers;
    fc::CandidateBuilderFrame frame;
    std::span<std::uint8_t, 0xB8> frame_bytes{reinterpret_cast<unsigned char*>(&frame), sizeof(frame)};
    Math math;
    MissingStateEffects unavailable_state;

    struct PendingJob {
        U task;
        fc::CandidateDispatchBaselineClaim claim;
    };

    std::map<U, PendingJob> pending_jobs;
    std::vector<std::string> events;
    std::vector<U> enumerated, constructed, dispatched;
    std::vector<std::array<U, 2>> virtual_queries;
    std::vector<std::array<U, 3>> releases;
    std::map<std::array<U, 3>, fc::CandidateCollectionCallFrame> collection_frames;
    std::array<std::span<std::uint8_t>, 4> format_views{};
    std::function<void(const std::string&)> hook;
    std::function<void(U, const fc::CandidateResultRecord&)> at_worker_binding;
    std::function<void(U, fc::CandidateResultRecord&)> outcome;
    std::function<void(U, U)> before_directional_read;
    std::function<void(U, std::span<const std::uint8_t>)> after_directional_write;
    U next_allocation{0x10000000}, next_frame{0x23000000}, next_arguments{0x22000000},
        next_insert{0x26000000}, next_handle{0x52000000};
    U next_collection_frame{0x27000000};
    U maximum{}, entity_for_first{}, entity_index{3}, query{}, current_worker{}, epoch{},
        frame_token_value{builder_stack};
    std::array<U, 4> first_cpuid{0x20444D41u, 0x657A7952u, 0x2037206Eu, 0x30303737u},
        second_cpuid{0x2D382058u, 0x65726F43u, 0x6F725020u, 0x73736563u};
    unsigned formats{}, collection_providers{};
    unsigned population_float_calls{}, baseline_submissions{}, helper_workers{};
    U population_receiver{0x3E000000}, trace_receiver{0x3F000000}, missing_runtime_cell{};
    U population_float_bits{bits(0.2f)};
    std::vector<U> operand_cells;
    fc::CandidateConstructorFrameSite last_constructor_site{
        fc::CandidateConstructorFrameSite::Construction};
    std::uint8_t allowed{1}, optional_allow{1};
    bool missing_frame{}, reuse_constructor_arguments{}, alias_constructor_arguments{},
        missing_operand{}, composed_paths{}, helper_during_submit{}, in_helper{};

    explicit Fixture(U existing_pointer_count = 1) {
        WorkerFixture prototype;
        for (auto& [token, bytes] : prototype.memory)
            regions.emplace(token, Region{bytes, true});
        regions.at(WorkerFixture::actor).bytes.resize(0x3000);
        add(0x42241C4Cu, 4);
        std::fill(frame_bytes.begin(), frame_bytes.end(), static_cast<std::uint8_t>(0xA5));
        add(arguments, 28);
        add(candidates, 12);
        add(pointers, 12);
        add(output, 1, 0x80);
        add(reference_token_value, 12);
        put(arguments, 64);
        put(arguments + 4, 200);
        put(arguments + 8, reference_token_value);
        put(arguments + 12, candidates);
        put(arguments + 16, pointers);
        put(arguments + 20, output);
        put(arguments + 24, 0);
        put(reference_token_value, bits(1));
        put(reference_token_value + 4, bits(2));
        put(reference_token_value + 8, bits(3));
        add(initial_pointers, 256);
        put(pointers, initial_pointers);
        put(pointers + 4, initial_pointers + existing_pointer_count * 4u);
        put(pointers + 8, initial_pointers + 256);
        for (U i = 0; i < existing_pointer_count; ++i)
            put(initial_pointers + i * 4u, WorkerFixture::actor);
        add(collector_pointers, 4 * 16);
        for (U i = 0; i < 16; ++i)
            put(collector_pointers + i * 4, WorkerFixture::entry);
        add(0x7FFE0000u, 0x400);
        put(0x7FFE0270u, 0xE7678323u);
        add(entity_interface, 4);
        put(entity_interface, 0x12345678);
        add(0x414940A3u, 4);
        put(0x414940A3u, entity_interface);
        put(WorkerFixture::clock + 0x18, 0);
        put(WorkerFixture::actor, 0x11110000);
        put(WorkerFixture::actor + 8, 0x22220000);
        put(0x424B1C9Cu, 1);
        put(0x424F4A88u, 0x120);
        put(WorkerFixture::actor + 0x120, 100);
        cell(0x424B34C8u + entity_index * 72u) = 1;
        put(0x42518540u, 7);
        put(0x42500B88u, 0x124);
        put(0x424F6398u, 0x128);
        put(0x42515CC4u, 0x12C);
        cell((WorkerFixture::actor | 1u) + 0x12C) = 3;
        add(local_cell, 4);
        put(0x424AFD68u, local_cell);
        put(local_cell, 0);
        add(history_owner, 0x50000);
        put(0x424B004Cu, history_owner);
        put(0x425006E8u, 0x200);
        put(0x424F4B24u, 0x240);
        put(0x425008C0u, 0x284);
        put(0x424B0010u, 0x290);
        put(WorkerFixture::actor + 0x2914, bones);
        put(WorkerFixture::actor + 0x2920, 0);
        add(position, 12);
        add(angles, 12);
        add(bones, 64);
        for (U i = 0; i < 3; ++i) {
            put(position + i * 4, bits(static_cast<float>(i + 1)));
            put(angles + i * 4, 0x7F812345u + i);
        }
        add(optional_object, 4);
        put(optional_object, 0x33330000);
        add(optional_value, 0x1000);
        add(pool, 4);
        put(pool, 0x44440000);
        add(handles, 256);
        put(WorkerFixture::entry, bits(10));
        put(WorkerFixture::entry + 4, bits(20));
        put(WorkerFixture::entry + 8, bits(30));
        for (U offset : {0x24u, 0x28u, 0x2Cu, 0x30u, 0x34u, 0x38u})
            put(WorkerFixture::entry + offset, 0);
        const auto slot = history_owner + entity_index * 0x10940u;
        add(0x3C000000u, 4);
        put(0x3C000000u, slot);
        put(slot, 0x3C000000u);
        put(slot + 4, collector_pointers);
        put(slot + 8, 4);
        put(slot + 0xC, 0);
        put(slot + 0x10, 1);
        cell(WorkerFixture::entry + 0xB1) = 8;
        put(WorkerFixture::entry + 0x84, 8);
        put(0x4223F428u, WorkerFixture::context);
        put(WorkerFixture::context + 0x16C, 8);
        put(0x424F4B18u, 0x13572468u);
    }

    void add(U token, U size, std::uint8_t seed = 0) {
        if (!regions.emplace(token, Region{std::vector<std::uint8_t>(size, seed), true}).second)
            throw Failure{};
    }

    std::span<std::uint8_t> locate(U token, U size, bool live = true) {
        const auto frame_delta = token - builder_stack;
        if (frame_delta <= frame_bytes.size() && size <= frame_bytes.size() - frame_delta)
            return frame_bytes.subspan(frame_delta, size);
        for (auto& f : constructor_frames) {
            const auto delta = token - f->token;
            if (delta <= f->bytes.size() && size <= f->bytes.size() - delta)
                return {f->bytes.data() + delta, size};
        }
        for (auto& a : argument_blocks) {
            const auto delta = token - a->token;
            if (delta <= a->bytes.size() && size <= a->bytes.size() - delta)
                return {a->bytes.data() + delta, size};
        }
        for (auto& [base, block] : blocks) {
            const auto delta = token - block.payload;
            if (delta < block.records.size() * 0x170u && size <= 0x170u - delta % 0x170u) {
                if (live && !block.live)
                    throw Failure{};
                return {block.records[delta / 0x170u].data() + delta % 0x170u, size};
            }
            const auto header_delta = token - base;
            if (block.payload != base && header_delta <= 32 && size <= 32 - header_delta) {
                if (live && !block.live)
                    throw Failure{};
                return {block.header.data() + header_delta, size};
            }
        }
        auto it = regions.upper_bound(token);
        if (it != regions.begin()) {
            --it;
            const auto delta = token - it->first;
            if (delta <= it->second.bytes.size() && size <= it->second.bytes.size() - delta) {
                if (live && !it->second.live)
                    throw Failure{};
                return {it->second.bytes.data() + delta, size};
            }
        }
        throw std::runtime_error("missing builder fixture storage " + std::to_string(token) + ":" +
                                 std::to_string(size));
    }

    std::uint8_t& cell(U token) { return locate(token, 1)[0]; }

    U get(U token) { return word(locate(token, 4), 0); }

    void put(U token, U value) {
        auto bytes = locate(token, 4);
        store(bytes, 0, value);
    }

    void event(std::string name) {
        events.push_back(name);
        if (hook)
            hook(name);
    }

    std::span<std::uint8_t> bind_bytes(U token, U size) override {
        event("bind:" + std::to_string(token) + ":" + std::to_string(size));
        return locate(token, size);
    }

    std::span<const std::uint8_t> read_bytes(U token, U size) override {
        if (before_directional_read)
            before_directional_read(token, size);
        return fc::CandidateBuilderEffects::read_bytes(token, size);
    }

    void write_bytes(U token, std::span<const std::uint8_t> bytes) override {
        fc::CandidateBuilderEffects::write_bytes(token, bytes);
        if (after_directional_write)
            after_directional_write(token, bytes);
    }

    U allocate_41da7b7c(U size) override {
        const auto token = next_allocation;
        next_allocation += 0x100000;
        const bool aligned = size % 0x170u == 0x23u;
        if (size % 0x170u == 0 || aligned) {
            RecordBlock block;
            block.payload = aligned ? token + 32 : token;
            block.requested = size;
            block.header.fill(0xA5);
            block.records.resize(size / 0x170u);
            for (auto& r : block.records)
                r.fill(0xA5);
            blocks.emplace(token, std::move(block));
        } else
            add(token, size, 0xA5);
        event("allocate");
        return token;
    }

    void copy_4200c9a0(U to, U from, U size) override {
        event("copy");
        std::vector<std::uint8_t> saved;
        for (U i = 0; i < size; ++i)
            saved.push_back(cell(from + i));
        for (U i = 0; i < size; ++i)
            cell(to + i) = saved[i];
    }

    void dispose_41da7be5(U token, U size) override {
        event("free");
        if (auto b = blocks.find(token); b != blocks.end())
            b->second.live = false;
        else
            regions.at(token).live = false;
        releases.push_back({token, size, 0});
    }

    void dispose_aligned_41da7bf3(U token, U size, U alignment) override {
        event("aligned-free");
        regions.at(token).live = false;
        releases.push_back({token, size, alignment});
    }

    fc::CandidateBuilderWorkingFrame working_frame(U token) override {
        check(token == arguments, "builder frame argument binding differs");
        event("builder-frame");
        if (missing_frame)
            throw fc::UnsupportedCandidateBuilderPath("missing builder frame");
        return {frame_token_value, frame};
    }

    fc::CandidateBuilderConstructorArguments constructor_arguments(U site, U ordinal,
                                                                   U parent) override {
        check(site == 0x41494823u && parent == builder_stack,
              "constructor argument call-site identity differs");
        event("constructor-arguments");
        if (alias_constructor_arguments)
            return {arguments, std::span<std::uint8_t, 28>{locate(arguments, 28).data(), 28}};
        if (reuse_constructor_arguments && ordinal != 0)
            return {argument_blocks.front()->token, argument_blocks.front()->bytes};
        auto a = std::make_unique<ArgumentBlock>();
        a->token = next_arguments;
        next_arguments += 0x1000;
        a->bytes.fill(0xBD);
        argument_blocks.push_back(std::move(a));
        return {argument_blocks.back()->token, argument_blocks.back()->bytes};
    }

    fc::CandidateCollectionCallFrame pointer_insert_frame(U site, U parent) override {
        check(site == 0x41493DEDu && parent == builder_stack,
              "pointer insert call-site identity differs");
        event("insert-frame");
        const auto token = next_insert;
        next_insert += 0x1000;
        add(token, 0x100, 0xBD);
        return {token, token + 0x80};
    }

    std::array<U, 4> cpuid_leaf(U leaf, U subleaf) override {
        check(subleaf == 0, "CPUID subleaf differs");
        event("cpuid:" + std::to_string(leaf));
        return leaf == 0x80000002u ? first_cpuid : second_cpuid;
    }

    U instruction_operand_word(U cell_address) override {
        operand_cells.push_back(cell_address);
        if (cell_address == 0x414940A3u) {
            event("instruction-operand");
            if (missing_operand)
                throw fc::UnsupportedCandidateBuilderPath("missing operative entity interface operand");
            return get(cell_address);
        }
        if (cell_address == 0x41400CDEu) {
            event("population-operand");
            if (missing_runtime_cell == cell_address)
                throw fc::UnsupportedCandidateBuilderPath("missing operative population operand");
            return population_receiver;
        }
        if (cell_address == 0x414B418Du || cell_address == 0x414A6B12u || cell_address == 0x414A7D78u) {
            event("trace-operand");
            if (missing_runtime_cell == cell_address)
                throw fc::UnsupportedCandidateBuilderPath("missing operative trace operand");
            return trace_receiver;
        }
        throw fc::UnsupportedCandidateBuilderPath("unbound actual builder child operand");
    }

    U virtual_c(U receiver, U table, U i) override {
        check(receiver == entity_interface && table == get(receiver),
              "effective entity lookup receiver/vtable differs");
        enumerated.push_back(i);
        event("entity");
        return i == 1 ? entity_for_first : 0;
    }

    U call_41615f60(U entity) override {
        check(entity == WorkerFixture::actor, "optional entity differs");
        event("optional-object");
        return optional_object;
    }

    U virtual90(U receiver, U table) override {
        check(receiver == optional_object && table == get(receiver),
              "optional virtual90 inputs differ");
        event("optional-90");
        return optional_value;
    }

    std::uint8_t call_41559570_al(U receiver) override {
        check(receiver == optional_value + 0x8A0u, "optional policy receiver differs");
        event("optional-policy");
        return optional_allow;
    }

    U global_word(U address) override {
        event("global:" + std::to_string(address));
        return get(address);
    }

    std::uint8_t global_byte(U address) override {
        event("global-byte:" + std::to_string(address));
        return cell(address);
    }

    U thread_epoch(U index_value) override {
        check(index_value == 7, "builder TLS index differs");
        event("epoch-indexed");
        return epoch;
    }

    U thread_epoch() override {
        event("epoch");
        return epoch;
    }

    U read_word(U object, U offset) override {
        event("read:" + std::to_string(object + offset));
        return get(object + offset);
    }

    std::array<U, 2> read_pair(U object, U offset) override {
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

    U process_environment() override {
        event("peb");
        return WorkerFixture::peb;
    }

    std::uint8_t virtual278_al(U, U) override {
        event("v278");
        return allowed;
    }

    std::uint8_t virtual24_al(U, U) override {
        event("v24");
        return 0;
    }

    U virtual28_raw(U receiver, U table) override {
        check(table == get(receiver), "virtual28 table capture differs");
        virtual_queries.push_back({receiver, table});
        event("v28");
        return receiver == WorkerFixture::actor ? position : entity_index;
    }

    U virtual2c_raw(U, U) override {
        event("v2c");
        return angles;
    }

    U virtual34_raw(U, U) override { throw Failure{}; }

    void format_41bc0660(std::span<std::uint8_t> a, std::span<std::uint8_t> b,
                         std::span<std::uint8_t> c, std::span<std::uint8_t> d) override {
        format_views = {a, b, c, d};
        ++formats;
        event("format");
        put(0x424F4AE8u, 0x100);
    }

    fc::CandidateConstructorWorkingFrame working_frame(fc::CandidateConstructorFrameSite site,
                                                       U identity) override {
        last_constructor_site = site;
        constructed.push_back(identity);
        event("constructor-frame");
        auto f = std::make_unique<ConstructorFrame>();
        f->token = next_frame;
        next_frame += 0x1000;
        f->bytes.fill(0xBD);
        constructor_frames.push_back(std::move(f));
        return {constructor_frames.back()->token, constructor_frames.back()->bytes};
    }

    fc::CandidateResultRecord& candidate_record(U token) override {
        for (auto& [base, block] : blocks) {
            (void)base;
            const auto delta = token - block.payload;
            if (block.live && delta < block.records.size() * 0x170u && delta % 0x170u == 0)
                return block.records[delta / 0x170u];
        }
        throw fc::UnsupportedCandidateBuilderPath("missing actual candidate array");
    }

    std::span<const std::uint8_t> reference_bytes(U token) override { return locate(token, 12); }

    U index_virtual28(U receiver) override {
        check(receiver == WorkerFixture::actor + 8, "constructor actor index receiver differs");
        event("constructor-index");
        return entity_index;
    }

    U context_41343b20(U) override { return 0; }

    U history_413341e0_eax(U, U) override { throw Failure{}; }

    U history_4135f0e0(U, U) override { throw Failure{}; }

    fc::CandidateConstructorCollectionInputs collection_inputs_414b4220(U out) override {
        ++collection_providers;
        event("collection-inputs");
        check(out == constructor_frames.back()->token + 0x10,
              "default collector output identity differs");
        return {frame_for_call(0x414B4220u, 0x4149BB0Au, constructor_frames.back()->token), *this,
                *this};
    }

    fc::CandidateCollectionCallFrame frame_for_call(U callee, U site, U parent) override {
        const std::array<U, 3> key{callee, site, parent};
        if (auto found = collection_frames.find(key); found != collection_frames.end())
            return found->second;
        const auto token = next_collection_frame;
        next_collection_frame += 0x1000;
        add(token, 0x500, 0xD7);
        const fc::CandidateCollectionCallFrame child{token,
                                                     token + (callee == 0x414B4220u ? 0x3Cu : 0x120u)};
        collection_frames.emplace(key, child);
        return child;
    }

    U actor_index_virtual28(U receiver) override {
        check(receiver == WorkerFixture::actor + 8, "collection actor index receiver differs");
        event("collection-index");
        return entity_index;
    }

    U actor_index_virtual28_from_vtable(U receiver, U table) override {
        check(table == get(receiver), "history captured index table differs");
        return actor_index_virtual28(receiver);
    }

    U history_index_413341e0(U, U) override { throw Failure{}; }

    void format_41bc0660(U a, U b, U c, U d) override {
        format_41bc0660(locate(a, 16), locate(b, 16), locate(c, 32), locate(d, 32));
    }

    void fill_4200cf20(U destination, std::uint8_t value, U size) override {
        auto bytes = locate(destination, size);
        std::fill(bytes.begin(), bytes.end(), value);
    }

    std::uint8_t test_413ffe80_al(U, U, U, fc::CandidateStorageEffects&) override { throw Failure{}; }

    void state_41b65ac0(U, U, U, U, fc::CandidateStorageEffects&) override { throw Failure{}; }

    void process_41b6d170(U, U, U, U, fc::CandidateStorageEffects&) override { throw Failure{}; }

    U query_413130e0(U) override { throw Failure{}; }

    U conversion_414f2a50(U) override { throw Failure{}; }

    U entity_virtual0c(U, U) override { throw Failure{}; }

    std::uint8_t actor_virtual278_al(U) override { throw Failure{}; }

    U fmod_42031040_binary32(double, double) override { throw Failure{}; }

    U sin_420338d0_binary32(double) override { throw Failure{}; }

    U cos_42030390_binary32(double) override { throw Failure{}; }

    std::uint64_t atan2_4202f7d0_binary64(double, double) override { throw Failure{}; }

    U atan2_4202f7d0_binary32(double, double) override { throw Failure{}; }

    std::array<U, 4> read_history_quad4(U) override { throw Failure{}; }

    std::array<U, 2> view_angles_xy() override { return {}; }

    U peb_object() override { return WorkerFixture::peb; }

    U integer_virtual34(U) override { throw Failure{}; }

    U float_virtual30_return_bits(U receiver) override {
        check(receiver == population_receiver, "actual population receiver differs");
        ++population_float_calls;
        event("population-float");
        return population_float_bits;
    }

    std::uint8_t condition_414f21d0_al() override { throw Failure{}; }

    U fallback_414f2d80_eax() override { throw Failure{}; }

    void direction_angles_41575170(const fc::PointScalarBits3&, fc::PointScalarBits3&) override {
        throw Failure{};
    }

    U angle_metric_41573e80_return_bits(const std::array<U, 2>&, const fc::PointScalarBits3&) override {
        throw Failure{};
    }

    std::span<const std::uint8_t, 16> context_bytes(U token) override {
        return std::span<const std::uint8_t, 16>{locate(token, 16).data(), 16};
    }

    fc::CandidateDispatchWorkerInputs worker_inputs(U token, U context_value) override {
        check(!workers.contains(token), "dispatcher claimed a record twice");
        if (in_helper)
            ++helper_workers;
        dispatched.push_back(token);
        auto worker = std::make_unique<WorkerFixture>();
        worker->active_candidate = &candidate_record(token);
        if (at_worker_binding)
            at_worker_binding(token, *worker->active_candidate);
        worker->shared_cell = [this](U address) -> std::uint8_t& { return cell(address); };
        worker->bound_candidate_token = token;
        worker->bound_reference_token = context_value;
        worker->expected_reference = locate(context_value, 12).data();
        worker->last_timing = get(context_value + 12);
        if (composed_paths)
            worker->expected_trace_object = trace_receiver;
        worker->hook = [this, token](const std::string& name) {
            event("worker:" + name);
            if (name == "prepare-final") {
                auto& record = candidate_record(token);
                record[0x1D] = 1;
                record[0x1E] = 1;
                record[0xC0] = 1;
                if (composed_paths) {
                    put(local_cell, WorkerFixture::local);
                    put(0x424B1C9Cu, 0);
                }
                if (outcome)
                    outcome(token, record);
            }
        };
        auto* inputs = worker.get();
        workers.emplace(token, std::move(worker));
        return {inputs->scratch, {*inputs, *inputs, *inputs, *inputs, *inputs, *inputs}, *inputs};
    }

    U descriptor_token(fc::CandidateDispatchDescriptor& descriptor) override {
        check(&descriptor == &frame.dispatch, "descriptor lifetime/identity differs");
        return builder_stack + 0x10;
    }

    U stack_handle_base(U, U) override { return handles; }

    std::span<std::uint8_t, 4> handle_slot(U token) override {
        return std::span<std::uint8_t, 4>{locate(token, 4).data(), 4};
    }

    U pool_global_425008fc() override {
        event("pool");
        return pool;
    }

    U pool_query_virtual1c(U receiver, U table) override {
        check(receiver == pool && table == get(pool), "pool query inputs differ");
        event("pool-query");
        return query;
    }

    void stack_probe_41da7e70(U) override { event("stack-probe"); }

    void pool_submit_virtual50(U, U, U, std::span<std::uint8_t, 4> out, U zero, U eight) override {
        (void)out;
        (void)zero;
        (void)eight;
        throw fc::UnsupportedCandidateBuilderPath("raw submission reached operative builder fixture");
    }

    void pool_submit_baseline_virtual50(U, U, U task, std::span<std::uint8_t, 4> out, U zero, U eight,
                                        fc::CandidateDispatchBaselineClaim claim) override {
        ++baseline_submissions;
        check(zero == 0 && eight == 8, "pool submit fixed args differ");
        const auto handle = next_handle;
        next_handle += 0x1000;
        add(handle, 4);
        put(handle, 0x55550000);
        store(out, 0, handle);
        pending_jobs.emplace(handle, PendingJob{task, claim});
        event("submit");
        if (helper_during_submit) {
            in_helper = true;
            try {
                claim.claim(get(task + 0x10), get(task + 0x14));
            } catch (...) {
                in_helper = false;
                throw;
            }
            in_helper = false;
        }
    }

    void join_414ac330(U handle) override {
        event("join");
        const auto job = pending_jobs.find(handle);
        if (job == pending_jobs.end())
            throw fc::UnsupportedCandidateBuilderPath("missing operative queued helper binding");
        job->second.claim.claim(get(job->second.task + 0x10), get(job->second.task + 0x14));
    }

    void release_virtual4(U, U) override { event("release"); }

    U run() {
        fc::CandidateHistoryBaselineComponents baseline{*this, unavailable_state};
        return fc::build_candidates_return_bits_ordinary(
            arguments, {*this, *this, {math, *this}, *this, *this}, *this, baseline);
    }

    unsigned occurrences(const std::string& value) const {
        return static_cast<unsigned>(std::count(events.begin(), events.end(), value));
    }
};

void empty_guards_and_reserves() {
    Fixture f(0);
    check(f.run() == 0, "empty pointer vector did not return full EAX0");
    check(f.get(Fixture::candidates) == f.get(Fixture::candidates + 4) &&
              f.get(Fixture::candidates + 8) - f.get(Fixture::candidates) == 160 * 0x170u,
          "builder real candidate reserve/default count differs");
    check(f.get(Fixture::pointers + 4) == Fixture::initial_pointers && f.occurrences("pool") == 0,
          "builder reset existing pointer end or dispatched empty candidates");
    check(f.get(Fixture::builder_stack + 0xC) == 0x30303737u &&
              f.get(Fixture::builder_stack + 0x10) == 0x43303F7Bu,
          "actual emulator CPUID spill/magic publication differs");
}

void configure_population_and_trace(Fixture& f) {
    f.composed_paths = true;
    f.cell(0x425009DCu) = 1;
    f.put(WorkerFixture::entry + 0x94, bits(1));
    f.add(0x42241A3Cu, 4);
    f.add(Fixture::history_owner + 0x435940u, 8);
    f.hook = [&f](const std::string& event) {
        if (event == "constructor-index")
            f.put(0x42241C4Cu,
                  f.last_constructor_site == fc::CandidateConstructorFrameSite::RecordInitialization
                      ? 1u
                      : 0u);
        if (event == "worker:prepare-entry")
            f.put(0x42241C4Cu, 0);
    };
}

void composed_population_and_real_dispatch_trace() {
    {
        Fixture f(0);
        f.put(WorkerFixture::clock + 0x18, 3);
        f.entity_for_first = WorkerFixture::actor;
        configure_population_and_trace(f);
        const auto result = f.run(), record = f.get(Fixture::candidates);
        check((result & 255u) == 1 && f.get(Fixture::candidates + 4) == record + 0x170u &&
                  f.collection_providers == 1,
              "composed operative builder failed real enumeration/construction/compaction");
        check(f.population_float_calls == 1 && f.cell(record + 0x14) == 1 && f.cell(record + 0x15) == 0,
              "real constructor population window did not retain native flags");
        check(f.operand_cells == std::vector<U>({0x414940A3u, 0x414940A3u, 0x414940A3u, 0x41400CDEu,
                                                 0x414B418Du, 0x414A6B12u}),
              "operative builder skipped actual receiver MOVs or used a raw child fallback");
        check(f.dispatched == std::vector<U>{record} &&
                  f.workers.at(record)->probe_scratch_calls == 1 &&
                  f.workers.at(record)->probe_calls == 1 && f.workers.at(record)->trace_calls == 2,
              "actual dispatcher did not run the real baseline nested probe and outer trace");
        check(f.unavailable_state.calls == 0 && f.occurrences("worker:prepare-final") == 1,
              "marked collection path consumed missing state inputs or skipped actual worker setup");
        check(f.frame.dispatch.cursor == record + 0x170u && f.frame.dispatch.end == record + 0x170u,
              "real trace route changed atomic descriptor publication");
    }
    for (bool helper : {false, true}) {
        Fixture f(2);
        f.query = 1;
        f.helper_during_submit = helper;
        configure_population_and_trace(f);
        check((f.run() & 255u) == 1, "composed operative builder queued path result differs");
        check(f.population_float_calls == 2 && f.dispatched.size() == 2 &&
                  f.baseline_submissions == 1 && f.occurrences("join") == 1 &&
                  f.occurrences("release") == 1,
              "operative queued route lost actual construction or normal helper cleanup");
        check(f.pending_jobs.size() == 1 && f.unavailable_state.calls == 0,
              "operative queued helper binding/state laziness differs");
        check(f.helper_workers == (helper ? 2u : 0u),
              "actual builder helper binding did not execute real workers during submission");
        for (U record : f.dispatched)
            check(f.workers.at(record)->trace_calls == 2 &&
                      f.workers.at(record)->probe_scratch_calls == 1,
                  "queued/main operative graph skipped actual worker geometry");
    }
    for (U missing : {0x41400CDEu, 0x414B418Du, 0x414A6B12u}) {
        Fixture f;
        configure_population_and_trace(f);
        f.missing_runtime_cell = missing;
        bool caught = false;
        try {
            f.run();
        } catch (const fc::UnsupportedCandidateBuilderPath&) {
            caught = true;
        }
        const auto record = f.get(Fixture::candidates);
        check(caught && f.operand_cells.back() == missing &&
                  f.get(Fixture::candidates + 4) == record + 0x170u &&
                  f.get(record + 4) == WorkerFixture::entry,
              "missing operative child binding had fallback or lost real constructor publication");
        check(f.cell(Fixture::output) == 0x80 && f.occurrences("join") == 0 &&
                  f.unavailable_state.calls == 0,
              "missing child operand invented compaction/cleanup/state inputs");
        if (missing == 0x41400CDE) {
            check(f.population_float_calls == 0 && f.dispatched.empty() && f.cell(record + 0x14) == 0,
                  "missing population receiver entered getter/dispatch or invented window result");
        } else {
            const auto& worker = *f.workers.at(record);
            check(f.population_float_calls == 1 && f.frame.dispatch.cursor == record + 0x170u &&
                      f.get(WorkerFixture::entry + 0xB4) == 0xFFFFFFFFu,
                  "missing trace operand lost population/atomic/worker prefix");
            check(worker.probe_scratch_calls == 1 &&
                      worker.trace_calls == (missing == 0x414B418D ? 0u : 1u),
                  "missing trace receiver fabricated a trace or skipped genuine probe frame");
        }
    }
    {
        Fixture f;
        configure_population_and_trace(f);
        const auto setup = f.hook;
        bool reached = false;
        f.hook = [&](const std::string& event) {
            setup(event);
            if (event == "worker:trace") {
                reached = true;
                throw Failure{};
            }
        };
        bool caught = false;
        try {
            f.run();
        } catch (const Failure&) {
            caught = true;
        }
        const U record = f.get(Fixture::candidates);
        auto& worker = *f.workers.at(record);
        check(caught && reached && worker.trace_calls == 1 && worker.probe_scratch_calls == 1 &&
                  word(worker.retained_trace, 0x2C) == bits(1),
              "actual composed trace throw missed its effect or lost live output writes");
        check(f.frame.dispatch.cursor == record + 0x170u &&
                  f.get(Fixture::candidates + 4) == record + 0x170u && f.cell(Fixture::output) == 0x80,
              "actual trace failure rolled back claim/construction or guessed compaction");
    }
}

void fresh_pose_descriptors_at_dispatch() {
    for (U flags : {0x60u, 0xE0u}) {
        Fixture f;
        f.put(WorkerFixture::entry + 0xB0, 0x800u | flags);
        U reserved{}, observed{};
        f.hook = [&](const std::string& name) {
            if (name != "constructor-arguments")
                return;
            reserved = f.get(Fixture::candidates);
            const auto& seed = f.candidate_record(reserved);
            check(std::all_of(seed.begin() + 0xF8, seed.begin() + 0x13C,
                              [](auto b) { return b == 0xA5; }),
                  "fresh pose storage did not start with the allocator fill");
        };
        // Inspect the same record after population, before any worker preparation.
        f.at_worker_binding = [&](U token, const fc::CandidateResultRecord& c) {
            ++observed;
            check(token == reserved && word(c, 4) == WorkerFixture::entry &&
                      word(c, 0xD8) == (flags == 0x60 ? 3u : 4u),
                  "worker did not receive the freshly populated record");
            for (U at : {0xF8u, 0x104u, 0x110u, 0x11Cu, 0x128u})
                check(word(c, at) == 0 && word(c, at + 4) == 0 && word(c, at + 8) == 0,
                      "ordinary descriptor retained a pointer before worker preparation");
            check(word(c, 0x134) == 0 && c[0x138] == 0,
                  "selected slot or policy byte was set at dispatch");
            check(c[0x139] == 0xA5 && c[0x13A] == 0xA5 && c[0x13B] == 0xA5,
                  "policy byte initialization overwrote adjacent padding");
        };
        check((f.run() & 255u) == 1 && observed == 1, "expected one freshly populated worker input");
    }
}

void reused_pose_descriptors_at_dispatch() {
    enum class Prior { Spare, NullBegin, Owned };
    constexpr U requested = 0x3E000000u, storage = 0x45000000u;
    for (U capacity : {159u, 160u})
        for (auto prior : {Prior::Spare, Prior::NullBegin, Prior::Owned}) {
            Fixture f;
            f.put(WorkerFixture::entry + 0xB0, 0x860);
            f.add(requested, 4);
            f.put(requested, capacity);
            fc::reserve_candidate_storage_ordinary(Fixture::candidates, requested,
                                                   static_cast<fc::CandidateBuilderEffects&>(f));
            const auto old = f.get(Fixture::candidates);
            const auto allocation = f.get(old - 4);
            const bool same = capacity == 160;
            const bool owned = prior == Prior::Owned;
            if (prior != Prior::Spare) {
                fc::initialize_candidate_record_ordinary(old, WorkerFixture::actor, f);
                f.put(Fixture::candidates + 4, old + 0x170);
            }
            // Only the owned slot requires disposal. The other end and capacity
            // words are markers for the synthetic null-begin and unused cases.
            if (owned)
                f.add(storage, 160);
            f.put(old + 0x11C, owned ? storage : 0);
            f.put(old + 0x120, storage + 80);
            f.put(old + 0x124, storage + 160);
            f.put(old + 0x134, 3);
            f.cell(old + 0x138) = 1;
            f.cell(old + 0x139) = 0xD1;
            f.cell(old + 0x13A) = 0xD2;
            f.cell(old + 0x13B) = 0xD3;
            U reserved{}, observed{};
            f.hook = [&](const std::string& name) {
                if (name != "constructor-arguments")
                    return;
                reserved = f.get(Fixture::candidates);
                check((reserved == old) == same && f.blocks.at(allocation).live == same &&
                          f.get(Fixture::candidates + 4) == reserved &&
                          f.get(Fixture::candidates + 8) == reserved + 160 * 0x170u,
                      "old range was not reset or the 160-record reserve boundary changed");
                check(f.occurrences("aligned-free") == U(owned),
                      "unexpected ownership cleanup before construction");
                if (owned)
                    check(!f.regions.at(storage).live && !f.releases.empty() &&
                              f.releases.front() == std::array<U, 3>{storage, 160, 16},
                          "slot cleanup did not release its full capacity");
                const auto& seed = f.candidate_record(reserved);
                if (same) {
                    check(word(seed, 0x11C) == 0 && word(seed, 0x120) == (owned ? 0u : storage + 80) &&
                              word(seed, 0x124) == (owned ? 0u : storage + 160),
                          "cleanup changed the wrong slot words");
                    check(word(seed, 0x134) == 3 && seed[0x138] == 1,
                          "cleanup overwrote the prior selection");
                } else {
                    check(std::all_of(seed.begin() + 0xF8, seed.begin() + 0x13C,
                                      [](auto b) { return b == 0xA5; }),
                          "replacement range retained old descriptor bytes");
                }
            };
            f.at_worker_binding = [&](U token, const fc::CandidateResultRecord& c) {
                ++observed;
                check(token == reserved && word(c, 4) == WorkerFixture::entry && word(c, 0xD8) == 3,
                      "dispatch changed the record after initialization");
                check(std::all_of(c.begin() + 0xF8, c.begin() + 0x139, [](auto b) { return b == 0; }),
                      "an old pose descriptor or selection reached worker preparation");
                check(c[0x139] == (same ? 0xD1 : 0xA5) && c[0x13A] == (same ? 0xD2 : 0xA5) &&
                          c[0x13B] == (same ? 0xD3 : 0xA5),
                      "record initialization cleared adjacent padding");
            };
            check((f.run() & 255u) == 1 && observed == 1,
                  "missing worker after reusing or replacing storage");
        }
}

void populated_pose_requirements() {
    // Keep the record produced by the real constructor and dispatcher.
    // Supply the feedback fields at final preparation, then use this same
    // record in an isolated calculator call with four ordinary boxes.
    struct Row {
        U initial, current, skip, compact, required;
        bool test;
    };

    const Row rows[]{{0xA0, 0xA0, 3, 0, 4, true},
                     {0xA1, 0xA1, 3, 0, 3, true},
                     {0xA0, 0xA0, 0, 0, 4, true},
                     {0xA1, 0xA1, 0, 0, 3, true},
                     {0x20, 0x20, 0, 0, 3, true},
                     {0x80, 0x80, 0, 0, 4, false},
                     {0xA0, 0x1A0, 3, 0, 4, false},
                     {0xE0, 0xE0, 3, 1, 4, false},
                     {0xE0, 0xE0, 3, 2, 4, true},
                     {0xA0, 0xA1, 3, 0, 4, true},
                     {0xA1, 0xA0, 3, 0, 3, true},
                     // A replay of (0,1) and the feedback ordinal (4,0) both pick
                     // descriptor 4. Only the former takes the exact-one shortcut.
                     {0xE0, 0xE0, 0, 1, 4, false},
                     {0xE0, 0xE0, 4, 0, 4, true},
                     {0xE0, 0xE0, 3, 0x101, 4, true}};
    for (const auto& row : rows) {
        Fixture f;
        const auto flags = WorkerFixture::entry + 0xB0;
        f.put(flags, 0x800u | row.initial);
        f.outcome = [&](U, fc::CandidateResultRecord& c) {
            check(word(c, 0xD8) == row.required,
                  "population count did not survive into worker preparation");
            store(c, 0xDC, row.skip);
            store(c, 0xE0, row.compact);
        };
        check((f.run() & 255u) == 1 && f.dispatched.size() == 1,
              "missing populated candidate for the pose test");
        const auto token = f.dispatched.front();
        auto& c = f.candidate_record(token);
        auto& worker = *f.workers.at(token);
        const U selected = row.compact == 1 ? 4u : row.skip;
        check(&c == worker.active_candidate && word(c, 4) == WorkerFixture::entry &&
                  word(c, 0xD8) == row.required && word(c, 0x134) == selected,
              "constructor record or selected pose changed across dispatch");
        f.put(flags, 0x800u | row.current);
        c[0xCB] = 1;
        for (U offset = 0x20; offset <= 0x48; offset += 4)
            store(c, offset, bits(100));
        auto missed = worker.primitives;
        store(missed[0], 0x1C, bits(100));
        for (bool miss : {false, true}) {
            const auto prior = worker.scalar_calls;
            std::vector<U> actual, expected;
            worker.pose_view = [&](U pose) -> std::span<const fc::PointRayPrimitive> {
                actual.push_back(pose);
                return miss && pose == 1 ? missed : worker.primitives;
            };
            fc::CandidatePointResult point{};
            store(point, 0, bits(15));
            fc::calculate_point_ordinary(point, c, worker.reference, 1, worker.calculator_scratch,
                                         worker);
            worker.pose_view = {};
            U count = row.required;
            if (row.test) {
                count = 1;
                for (U k = 0; k < row.required; ++k)
                    if (k != row.skip) {
                        expected.push_back(k);
                        count += !(miss && k == 1);
                    }
            }
            const bool pass = count >= row.required;
            if (pass)
                expected.push_back(selected);
            check(actual == expected, "counter visits or separate selected-pose test differ");
            check(word(point, 0x2C) == count && point[0x25] == U(pass) && word(c, 0xD8) == row.required,
                  "published count or signed pose qualification differs");
            check(worker.scalar_calls == prior + U(pass) && point[0x20] == U(pass),
                  "forced pose condition did not control this point's scalar call");
        }
    }
}

void moved_pose_records() {
    // Both erase paths shift the two survivors left before an explicit
    // array relocation. Keep the four pose fields distinct across records.
    struct Geometry {
        std::array<float, 3> origin, center, selected;
    };

    const float lower[]{-2, -4, -8}, upper[]{5, 10, 3};
    const Geometry rows[]{{{-11, -40, 24}, {-9.5f, -37, 21.5f}, {8, 6, -5}},
                          {{10, 20, 30}, {11.5f, 23, 27.5f}, {41, -52, 63}},
                          {{-40, 5, 72}, {-38.5f, 8, 69.5f}, {-14, 75, -96}}};
    const auto triple = [](const fc::CandidateResultRecord& c, U at, const std::array<float, 3>& xyz) {
        for (U i = 0; i < 3; ++i)
            if (word(c, at + 4 * i) != bits(xyz[i]))
                return false;
        return true;
    };
    for (bool early : {false, true}) {
        Fixture f(3);
        const std::array<U, 3> flags{0x20, 0xA0, 0xE1};
        for (U i = 0; i < 3; ++i) {
            f.put(WorkerFixture::entry + 0x24 + 4 * i, bits(lower[i]));
            f.put(WorkerFixture::entry + 0x30 + 4 * i, bits(upper[i]));
        }
        U next{};
        f.hook = [&](const std::string& name) {
            if (name != "constructor-arguments")
                return;
            const auto index = next++;
            f.put(WorkerFixture::entry + 0xB0, 0x800u | flags.at(index));
            for (U i = 0; i < 3; ++i)
                f.put(WorkerFixture::entry + 4 * i, bits(rows[index].origin[i]));
        };
        f.outcome = [&](U token, fc::CandidateResultRecord& c) {
            const auto index = (token - f.get(Fixture::candidates)) / 0x170u;
            check(word(c, 0xD8) == (index == 1 ? 4u : 3u), "wrong requirement before compaction");
            check(index < 3 && c[0x1C] == 1 && triple(c, 8, rows[index].center),
                  "wrong populated center or initial flag before compaction");
            // Supply independent selected points and a synthetic cleared flag on the first survivor.
            for (U i = 0; i < 3; ++i)
                store(c, 0x70 + 4 * i, bits(rows[index].selected[i]));
            if (index == 1)
                c[0x1C] = 0;
            store(c, 0xDC, index == 1 ? 3u : index);
            store(c, 0xE0, index == 2 ? 1u : 0u);
            if (!index) {
                if (early)
                    c[0xCA] = 1;
                else
                    c[0xC0] = 0;
            }
        };
        check((f.run() & 255u) == 1 && next == 3, "expected three records and two survivors");
        const auto verify = [&] {
            const auto begin = f.get(Fixture::candidates);
            check(f.get(Fixture::candidates + 4) == begin + 2 * 0x170u, "wrong compacted record count");
            const auto state = [&](U base) {
                return std::array<U, 4>{f.get(base + 0xD8), f.get(base + 0xDC), f.get(base + 0xE0),
                                        f.get(base + 0x134)};
            };
            check(state(begin) == std::array<U, 4>{4, 3, 0, 3} &&
                      state(begin + 0x170u) == std::array<U, 4>{3, 2, 1, 4},
                  "move separated a requirement from its feedback and selected slot");
            for (U index : {1u, 2u}) {
                const auto& c = f.candidate_record(begin + (index - 1u) * 0x170u);
                check(c[0x1C] == (index == 2) && triple(c, 8, rows[index].center),
                      "move separated a center from its candidate flag");
                check(c[0xC0] != 0 && triple(c, 0x70, rows[index].selected),
                      "move lost or exchanged a selected point");
            }
            return begin;
        };
        const auto prior = verify();
        const U requested = 0x3E000000u;
        f.add(requested, 4);
        f.put(requested, 192);
        fc::reserve_candidate_storage_ordinary(Fixture::candidates, requested,
                                               static_cast<fc::CandidateBuilderEffects&>(f));
        check(verify() != prior, "candidate reserve did not change backing storage");
    }
}

void full_real_pipeline() {
    Fixture f;
    const auto result = f.run();
    const auto begin = f.get(Fixture::candidates), end = f.get(Fixture::candidates + 4);
    check(result == ((end & 0xFFFFFF00u) | 1u) && end - begin == 0x170u,
          "full real pipeline final raw EAX differs");
    check(f.dispatched == std::vector<U>{begin} && f.occurrences("worker:prepare-final") == 1 &&
              f.get(begin + 0x24) == bits(8),
          "dispatcher did not execute real factor/feedback/worker prefix");
    check(f.frame.dispatch.callback == 0x414A2500u &&
              f.frame.dispatch.context == Fixture::builder_stack + 0x90 &&
              f.frame.dispatch.cursor == end,
          "typed dispatch descriptor publication/atomic claims differ");
    check(f.get(Fixture::builder_stack + 0x90) == bits(1) &&
              f.get(Fixture::builder_stack + 0x94) == bits(2) &&
              f.get(Fixture::builder_stack + 0x98) == bits(3) &&
              f.get(Fixture::builder_stack + 0x9C) == 64,
          "builder dispatch context snapshot differs");
    check(word(f.argument_blocks.front()->bytes, 0) == WorkerFixture::actor &&
              word(f.argument_blocks.front()->bytes, 4) == 64 &&
              word(f.argument_blocks.front()->bytes, 8) == 200 &&
              word(f.argument_blocks.front()->bytes, 24) == 0,
          "real constructor push argument projection differs");
    Fixture enumeration(0);
    enumeration.put(WorkerFixture::clock + 0x18, 3);
    enumeration.entity_for_first = WorkerFixture::actor;
    check((enumeration.run() & 0xFFu) == 1 && enumeration.enumerated == std::vector<U>({1, 2, 3}),
          "complete enumeration/real eligibility/updater/construction path failed");
    const auto updated = Fixture::history_owner + 3 * 0x10940u + 0x14;
    check(enumeration.get(updated) == bits(1) && enumeration.get(updated + 0x3C) == 0x7F812345u &&
              enumeration.occurrences("v2c") == 1,
          "real history updater/copy was bypassed");
    check(enumeration.get(Fixture::pointers + 4) == Fixture::initial_pointers + 4,
          "eligible entity pointer was not appended");
}

template <class Function> bool builder_unsupported(Function function) {
    try {
        function();
    } catch (const fc::UnsupportedCandidateBuilderPath&) {
        return true;
    }
    return false;
}

void guards_and_native_read_domains() {
    Fixture hardware(0);
    hardware.first_cpuid = {0, 0, 0, 0x12345678};
    check(builder_unsupported([&] { hardware.run(); }), "failed CPUID guard became ordinary false");
    check(hardware.get(Fixture::builder_stack + 0xC) == 0x12345678 &&
              hardware.get(Fixture::builder_stack + 0x10) == 0x43303F7Bu && hardware.enumerated.empty(),
          "CPUID failure lost captured EDX/magic or enumerated entities");
    Fixture page(0);
    page.put(WorkerFixture::clock + 0x18, 1);
    page.put(0x7FFE0270u, 0);
    bool saw_literal = false;
    page.hook = [&](const std::string& name) {
        if (name == "peb") {
            saw_literal = true;
            check(page.get(Fixture::builder_stack + 0x10) == 0x79A719u,
                  "operative page store retained removed arithmetic");
        }
    };
    check(page.run() == 0 && saw_literal && page.enumerated == std::vector<U>{1},
          "forced wrapper page branch was reconstructed as a checksum rejection");
    check(page.get(Fixture::builder_stack + 0x10) == Fixture::entity_interface &&
              page.occurrences("instruction-operand") == 1,
          "surviving MOV/store did not consume runtime entity interface operand");
    Fixture peb(0);
    peb.put(WorkerFixture::clock + 0x18, 1);
    peb.put(WorkerFixture::peb + 0xA8, 0x21);
    check(builder_unsupported([&] { peb.run(); }) && peb.get(Fixture::builder_stack + 0x10) == 0x20u &&
              peb.enumerated.empty(),
          "remaining PEB guard lost prefix or fabricated an ordinary result");
    Fixture operand(0);
    operand.put(WorkerFixture::clock + 0x18, 1);
    operand.missing_operand = true;
    check(builder_unsupported([&] { operand.run(); }) &&
              operand.get(Fixture::builder_stack + 0x10) == 0x20u && operand.enumerated.empty(),
          "missing runtime instruction operand fell back to raw receiver or changed post-PEB prefix");
    Fixture packed(0);
    packed.put(WorkerFixture::clock + 0x18, 1);
    packed.run();
    std::vector<U> page_reads;
    for (const auto& event : packed.events)
        if (event.starts_with("bind:")) {
            const auto colon = event.find(':', 5);
            const auto address = static_cast<U>(std::stoul(event.substr(5, colon - 5)));
            if (address >= 0x7FFE0000u && address < 0x7FFE0400u) {
                check(event.substr(colon + 1) == "4", "fixed page used non-DWORD acquisition");
                page_reads.push_back(address - 0x7FFE0000u);
            }
        }
    std::vector<U> expected{0x270, 0x26C, 0x30, 0x2E8, 0x2BC, 0x23C};
    for (U at = 0x274; at <= 0x2B0; at += 4)
        expected.push_back(at);
    check(page_reads == expected, "fixed page six-word/16-packed-word load order differs");
    for (U raw_max : {0u, 0x80000000u, 0xFFFFFFFFu}) {
        Fixture f(0);
        f.put(WorkerFixture::clock + 0x18, raw_max);
        check(f.run() == 0 && f.enumerated.empty(),
              "nonpositive signed enumeration limit was treated unsigned");
    }
    Fixture fresh(0);
    fresh.put(WorkerFixture::clock + 0x18, 5);
    fresh.hook = [&](const std::string& name) {
        if (name == "entity")
            fresh.put(WorkerFixture::clock + 0x18, 1);
    };
    check(fresh.run() == 0 && fresh.enumerated == std::vector<U>{1},
          "enumeration cached timing maximum across actual query");
    for (bool zero_table : {false, true}) {
        Fixture f(0);
        f.put(WorkerFixture::clock + 0x18, 3);
        f.entity_for_first = WorkerFixture::actor;
        if (zero_table)
            f.put(WorkerFixture::actor, 0);
        else
            f.entity_index = 0;
        check(builder_unsupported([&] { f.run(); }),
              "opaque vtable/nonpositive query index became ordinary skip");
        check(f.get(Fixture::builder_stack + 0x38) == 0xA5A5A5A5u && f.collection_providers == 0,
              "failed entity validation published selected entity");
    }
    Fixture late(0);
    late.put(WorkerFixture::clock + 0x18, 3);
    late.entity_for_first = WorkerFixture::actor;
    late.put(Fixture::arguments + 24, 1);
    late.hook = [&](const std::string& name) {
        if (name == "optional-policy")
            late.entity_index = 65;
    };
    check(builder_unsupported([&] { late.run(); }) &&
              late.get(Fixture::pointers + 4) == Fixture::initial_pointers,
          "history index guard performed updater/append");
    Fixture alignment(0);
    alignment.frame_token_value += 4;
    check(builder_unsupported([&] { alignment.run(); }) && alignment.blocks.empty() &&
              word(alignment.frame_bytes, 0x10) == 0xA5A5A5A5u,
          "unaligned frame binding entered native data stores");
}

void captured_ranges_modes_and_push_alias() {
    Fixture f(2);
    f.reuse_constructor_arguments = true;
    bool changed = false;
    f.hook = [&](const std::string& name) {
        if (name == "constructor-index" && !changed) {
            changed = true;
            f.put(Fixture::pointers + 4, Fixture::initial_pointers);
            f.put(Fixture::arguments + 24, 255);
        }
    };
    check((f.run() & 255u) == 1 && f.collection_providers == 2 && f.dispatched.size() == 2,
          "builder failed captured pointer range across constructor mutation");
    check(f.argument_blocks.size() == 1 && word(f.argument_blocks.front()->bytes, 20) == 0,
          "builder mode was reread instead of its saved localC");
    check(f.get(Fixture::pointers + 4) == Fixture::initial_pointers,
          "captured constructor loop overwrote changed pointer end");
    Fixture alias;
    alias.alias_constructor_arguments = true;
    bool reached = false;
    alias.hook = [&](const std::string& name) {
        if (name == "collection-inputs") {
            reached = true;
            throw Failure{};
        }
    };
    bool thrown = false;
    try {
        alias.run();
    } catch (const Failure&) {
        thrown = true;
    }
    check(thrown && reached, "overlapping push-area fixture missed actual constructor collector call");
    const std::array<U, 7> pushed{WorkerFixture::actor, 64, 200, Fixture::reference_token_value,
                                  Fixture::candidates,  0,  0};
    for (U i = 0; i < pushed.size(); ++i)
        check(alias.get(Fixture::arguments + i * 4) == pushed[i],
              "reverse native push order corrupted an aliased later argument read");
    Fixture context;
    context.put(Fixture::arguments + 8, Fixture::builder_stack + 0x94);
    context.put(Fixture::builder_stack + 0x94, bits(1));
    context.put(Fixture::builder_stack + 0x98, bits(2));
    context.put(Fixture::builder_stack + 0x9C, bits(3));
    context.run();
    check(context.get(Fixture::builder_stack + 0x90) == bits(1) &&
              context.get(Fixture::builder_stack + 0x94) == bits(3) &&
              context.get(Fixture::builder_stack + 0x98) == bits(3),
          "Z store did not precede live XY capture through overlapping reference");
}

void compaction_policy_and_output_aliases() {
    // Independent state table:0 keeps,1 rejects CA before OR,2 rejects entry,
    //3 rejects actor,4 rejects inactive. All flags except CA contribute to OR.
    for (U encoded = 0; encoded < 125; ++encoded) {
        Fixture f(3);
        std::array<U, 3> state{};
        U value = encoded;
        for (auto& s : state) {
            s = value % 5;
            value /= 5;
        }
        f.outcome = [&](U token, fc::CandidateResultRecord& record) {
            const auto i = (token - f.get(Fixture::candidates)) / 0x170u;
            record[0x1B] = static_cast<std::uint8_t>(1u << i);
            if (state[i] == 1)
                record[0xCA] = 255;
            if (state[i] == 2)
                store(record, 4, 0);
            if (state[i] == 3)
                store(record, 0, 0);
            if (state[i] == 4)
                record[0xC0] = 0;
        };
        const auto result = f.run(), begin = f.get(Fixture::candidates),
                   end = f.get(Fixture::candidates + 4);
        U kept = 0, expected_or = 0x80;
        for (U i = 0; i < 3; ++i) {
            if (state[i] != 1)
                expected_or |= 1u << i;
            if (state[i] == 0) {
                check(f.cell(begin + kept * 0x170u + 0x1B) == 1u << i,
                      "literal shift-left compaction changed retained order");
                ++kept;
            }
        }
        check(end - begin == kept * 0x170u &&
                  result == ((end & 0xFFFFFF00u) | static_cast<U>(kept != 0)),
              "compaction erase count or raw high24/AL return differs");
        check(f.cell(Fixture::output) == expected_or,
              "CA-first bypass or invalid-record byte OR order differs");
        check(f.dispatched.size() == 3 && f.collection_providers == 3,
              "compaction fixture bypassed real constructor/collector/worker path");
    }
    for (U field : {0xCAu, 4u, 0xC0u}) {
        Fixture f;
        f.outcome = [&](U token, fc::CandidateResultRecord& record) {
            record[0x1B] = 1;
            if (field == 4)
                store(record, 4, 0);
            if (field == 0xC0)
                record[0xC0] = 0;
            f.put(Fixture::arguments + 20, token + field);
        };
        check((f.run() & 255u) == 1,
              "byte OR alias did not precede fresh qualifier reads/retain earlier CA decision");
        check(f.cell(f.get(Fixture::candidates) + field) == 1,
              "actual output byte alias was replaced with a copyback");
    }
}

void metadata_mode_and_pointer_growth() {
    for (U mode : {0u, 0x12340000u, 1u, 255u, 0x123400FFu})
        for (bool permit : {false, true}) {
            Fixture f(0);
            f.put(WorkerFixture::clock + 0x18, 3);
            f.entity_for_first = WorkerFixture::actor;
            f.put(Fixture::arguments + 24, mode);
            f.optional_allow = static_cast<std::uint8_t>(permit);
            const auto result = f.run();
            const bool optional = (mode & 255u) != 0;
            check((result & 255u) == static_cast<U>(!optional || permit),
                  "optional mode low-byte/AL gate differs");
            check(f.occurrences("optional-object") == static_cast<unsigned>(optional) &&
                      f.occurrences("optional-policy") == static_cast<unsigned>(optional),
                  "mode guard consumed named optional calls at wrong branch");
        }
    Fixture metadata(0);
    metadata.put(WorkerFixture::clock + 0x18, 3);
    metadata.entity_for_first = WorkerFixture::actor;
    metadata.put(WorkerFixture::metadata + 0xAC, 0xFFFFFFFFu);
    check(metadata.run() == 0 && metadata.occurrences("v2c") == 0 && metadata.collection_providers == 0,
          "signed metadata count failed to reject before history/update/construction");
    Fixture actor(0);
    actor.put(WorkerFixture::clock + 0x18, 3);
    actor.entity_for_first = WorkerFixture::actor;
    actor.put(Fixture::arguments + 24, 1);
    constexpr U alternate = 0x13000000;
    actor.add(alternate, 0x3000);
    for (U i = 0; i < 0x3000; ++i)
        actor.cell(alternate + i) = actor.cell(WorkerFixture::actor + i);
    bool reached = false;
    actor.hook = [&](const std::string& name) {
        if (name == "optional-policy")
            actor.put(Fixture::builder_stack + 0x38, alternate);
        if (name == "v28" && actor.virtual_queries.back()[0] == alternate + 8) {
            reached = true;
            throw Failure{};
        }
    };
    bool thrown = false;
    try {
        actor.run();
    } catch (const Failure&) {
        thrown = true;
    }
    check(thrown && reached,
          "accepted optional path failed to reload actor38 for actual history index call");
    Fixture growth(64);
    growth.put(WorkerFixture::clock + 0x18, 3);
    growth.entity_for_first = WorkerFixture::actor;
    growth.run();
    check(growth.occurrences("insert-frame") == 1 &&
              growth.get(Fixture::pointers) != Fixture::initial_pointers &&
              growth.get(Fixture::pointers + 4) - growth.get(Fixture::pointers) == 65 * 4u,
          "full pointer descriptor did not call genuine growth/insertion helper");
    check(growth.collection_providers == 65 && growth.dispatched.size() == 65,
          "pointer insertion failed to feed captured real constructor/worker range");
    check(!growth.regions.at(Fixture::initial_pointers).live,
          "real pointer growth failed to release old allocation");
}

void old_range_cleanup_and_compaction_prefixes() {
    Fixture clear(0);
    const auto original = clear.allocate_41da7b7c(2 * 0x170u);
    for (U i = 0; i < 2; ++i) {
        fc::initialize_candidate_record_ordinary(original + i * 0x170u, WorkerFixture::actor, clear);
        const U nested = 0x45000000u + i * 0x1000u;
        clear.add(nested, 4);
        clear.put(original + i * 0x170u + 0xF8, nested);
        clear.put(original + i * 0x170u + 0xFC, nested + 4);
        clear.put(original + i * 0x170u + 0x100, nested + 4);
    }
    clear.put(Fixture::candidates, original);
    clear.put(Fixture::candidates + 4, original + 2 * 0x170u);
    clear.put(Fixture::candidates + 8, original + 2 * 0x170u);
    constexpr U replacement = 0x60000;
    clear.add(replacement, 12);
    clear.put(replacement, original);
    clear.put(replacement + 4, original + 0x170u);
    clear.put(replacement + 8, original + 2 * 0x170u);
    unsigned released = 0;
    clear.hook = [&](const std::string& name) {
        if (name == "aligned-free" && ++released == 1)
            clear.put(Fixture::arguments + 12, replacement);
    };
    check(clear.run() == 0 && released == 2,
          "old destruction did not retain its original captured end range");
    check(clear.get(Fixture::candidates + 4) == original + 2 * 0x170u &&
              clear.get(replacement) == clear.get(replacement + 4) &&
              clear.get(replacement + 8) - clear.get(replacement) == 160 * 0x170u,
          "old-range cleanup did not reload/reset the fresh candidate descriptor");
    for (bool ca : {false, true}) {
        Fixture f(3);
        f.outcome = [&](U token, fc::CandidateResultRecord& record) {
            const auto i = (token - f.get(Fixture::candidates)) / 0x170u;
            record[0x1B] = static_cast<std::uint8_t>(0x10u << i);
            if (i == 0) {
                if (ca)
                    record[0xCA] = 1;
                else
                    store(record, 4, 0);
                f.add(0x46000000, 4);
                store(record, 0xF8, 0x46000000);
                store(record, 0xFC, 0x46000004);
                store(record, 0x100, 0x46000004);
            }
        };
        bool reached = false;
        f.hook = [&](const std::string& name) {
            if (name == "aligned-free") {
                reached = true;
                throw Failure{};
            }
        };
        bool thrown = false;
        try {
            f.run();
        } catch (const Failure&) {
            thrown = true;
        }
        const auto begin = f.get(Fixture::candidates);
        check(thrown && reached && f.dispatched.size() == 3 &&
                  f.get(Fixture::candidates + 4) == begin + 3 * 0x170u,
              "actual compaction move failure changed published end or skipped real worker claims");
        check(f.cell(Fixture::output) == (ca ? 0x80u : 0x90u) &&
                  f.get(begin + 4) == WorkerFixture::entry && f.get(begin + 0xF8) == 0x46000000u,
              "failed real move rolled back earlier field copies/OR or cleared uncompleted ownership");
        check(f.get(Fixture::builder_stack + 0x54) == begin &&
                  f.get(Fixture::builder_stack + 0x3C) == begin + 0x170u,
              "failed compaction lost saved current/next data locals");
    }
}

void compaction_live_descriptor_and_next() {
    for (bool ca : {false, true}) {
        Fixture f(3);
        f.outcome = [&](U token, fc::CandidateResultRecord& record) {
            const auto i = (token - f.get(Fixture::candidates)) / 0x170u;
            record[0x1B] = static_cast<std::uint8_t>(0x10u << i);
            if (i == 0) {
                if (ca)
                    record[0xCA] = 1;
                else
                    store(record, 4, 0);
                f.add(0x47000000, 4);
                store(record, 0xF8, 0x47000000);
                store(record, 0xFC, 0x47000004);
                store(record, 0x100, 0x47000004);
            }
        };
        constexpr U changed_descriptor = 0x60000;
        f.add(changed_descriptor, 12);
        bool mutated = false;
        f.hook = [&](const std::string& name) {
            if (name == "aligned-free" && !mutated) {
                mutated = true;
                const auto begin = f.get(Fixture::candidates);
                f.put(changed_descriptor, begin);
                f.put(changed_descriptor + 4, f.get(Fixture::candidates + 4));
                f.put(changed_descriptor + 8, f.get(Fixture::candidates + 8));
                f.put(Fixture::arguments + 12, changed_descriptor);
                f.put(Fixture::builder_stack + 0x3C, begin + 2 * 0x170u);
            }
        };
        const auto result = f.run(), begin = f.get(changed_descriptor),
                   end = f.get(changed_descriptor + 4);
        check(mutated && result == ((end & 0xFFFFFF00u) | 1u) && end - begin == 2 * 0x170u &&
                  f.get(Fixture::candidates + 4) == begin + 3 * 0x170u,
              "compaction failed fresh descriptor reload after actual shifts");
        check(f.cell(Fixture::output) == (ca ? 0xA0u : 0xF0u),
              "CA erase failed retained3C reexamination or invalid erase failed fresh next setup");
    }
}

void exact_formatter_frame_and_reuse() {
    constexpr const char* native_bytes =
        "a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5075b82646e5a692384471b678f65ca6f891205716cab0f684651d270cdc962dea5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a56d5f7053747564696f48647200000000a5a5a5a5a5a5a5a51000001000000000257320257320257320697320300a000044545f42617365416e696d6174696e67000000000000000000000000000000006d5f684c69676874696e674f726967696e000000000000000000000000000000a5a5a5a5a5a5a5a5";
    Fixture f(0);
    f.put(WorkerFixture::clock + 0x18, 3);
    f.entity_for_first = WorkerFixture::actor;
    f.put(0x424F4AE8u, 0);
    bool reached = false;
    f.hook = [&](const std::string& name) {
        if (name == "format") {
            reached = true;
            throw Failure{};
        }
    };
    bool thrown = false;
    try {
        f.run();
    } catch (const Failure&) {
        thrown = true;
    }
    check(thrown && reached && f.formats == 1,
          "builder diagnostic fixture did not reach actual format call");
    std::array<std::uint8_t, 0xB8> expected{};
    auto hex = [](char c) -> U {
        return c <= '9' ? static_cast<U>(c - '0') : static_cast<U>(c - 'a' + 10);
    };
    for (U i = 0; i < expected.size(); ++i)
        expected[i] =
            static_cast<std::uint8_t>(hex(native_bytes[i * 2]) * 16 + hex(native_bytes[i * 2 + 1]));
    store(expected, 0xC, 1);
    store(expected, 0x38, WorkerFixture::actor);
    store(expected, 0x58, Fixture::builder_stack + 0x10);
    for (U i = 0; i < expected.size(); ++i)
        check(f.frame_bytes[i] == expected[i],
              "179-row builder decoder bytes/definedness/seed retention differ");
    Fixture reuse(0);
    reuse.put(WorkerFixture::clock + 0x18, 3);
    reuse.entity_for_first = WorkerFixture::actor;
    reuse.put(0x424F4AE8u, 0);
    reuse.run();
    check(reuse.formats == 1 && reuse.format_views[3].data() == reuse.frame_bytes.data() + 0x90 &&
              word(reuse.format_views[3], 0) == bits(1) && reuse.format_views[3][16] == 'n',
          "dispatch context did not reuse actual prior formatter90 storage while retaining suffix");
}

std::vector<std::uint8_t> observable_builder_state(Fixture& f) {
    std::vector<std::uint8_t> result;
    auto value = [&](U x) {
        for (unsigned i = 0; i < 4; ++i)
            result.push_back(static_cast<std::uint8_t>(x >> (8 * i)));
    };
    auto bytes = [&](auto input) { result.insert(result.end(), input.begin(), input.end()); };
    bytes(f.frame_bytes);
    bytes(f.locate(Fixture::arguments, 28));
    bytes(f.locate(Fixture::candidates, 12));
    bytes(f.locate(Fixture::pointers, 12));
    value(f.cell(Fixture::output));
    bytes(f.locate(WorkerFixture::entry, 0x200));
    const auto slot = Fixture::history_owner + 3 * 0x10940u;
    bytes(f.locate(slot + 0x14, 0x100));
    value(f.get(slot + 0x10930));
    value(static_cast<U>(f.blocks.size()));
    for (const auto& [token, block] : f.blocks) {
        value(token);
        value(block.payload);
        value(block.live);
        value(block.requested);
        bytes(block.header);
        for (const auto& record : block.records)
            bytes(record);
    }
    value(static_cast<U>(f.constructor_frames.size()));
    for (const auto& frame : f.constructor_frames) {
        value(frame->token);
        bytes(frame->bytes);
    }
    value(static_cast<U>(f.argument_blocks.size()));
    for (const auto& arguments : f.argument_blocks) {
        value(arguments->token);
        bytes(arguments->bytes);
    }
    for (const auto& [token, region] : f.regions)
        if (token >= 0x10000000u && token < 0x30000000u) {
            value(token);
            value(region.live);
            value(static_cast<U>(region.bytes.size()));
            bytes(region.bytes);
        }
    value(static_cast<U>(f.releases.size()));
    for (const auto& released : f.releases)
        for (U item : released)
            value(item);
    return result;
}

void all_reached_dependency_failure_prefixes() {
    Fixture baseline(0);
    baseline.put(WorkerFixture::clock + 0x18, 3);
    baseline.entity_for_first = WorkerFixture::actor;
    std::vector<std::vector<std::uint8_t>> prefixes;
    baseline.hook = [&](const std::string&) { prefixes.push_back(observable_builder_state(baseline)); };
    baseline.run();
    check(prefixes.size() > 200,
          "builder failure fixture did not traverse real connected dependencies");
    for (std::size_t stop = 0; stop < prefixes.size(); ++stop) {
        Fixture f(0);
        f.put(WorkerFixture::clock + 0x18, 3);
        f.entity_for_first = WorkerFixture::actor;
        std::size_t seen = 0;
        bool injected = false, thrown = false;
        f.hook = [&](const std::string&) {
            if (seen++ == stop) {
                injected = true;
                throw Failure{};
            }
        };
        try {
            f.run();
        } catch (const Failure&) {
            thrown = true;
        }
        check(injected && thrown && seen == stop + 1,
              "builder dependency failure marker was not reached exactly once");
        check(observable_builder_state(f) == prefixes[stop],
              "builder dependency exception changed prior actual frame/record/ownership prefix");
    }
}
}

namespace {
using SelectionSite = fc::CandidateSelectionSite;
using SelectionExit = fc::CandidateSelectionExit;
unsigned selection_join_cases{};

struct SelectionInputFailure final : std::runtime_error {
    SelectionInputFailure() : std::runtime_error("authored selection input failure") {}
};

struct BuilderSelectionAdapter final : fc::TargetSelectionEffects {
    Fixture& f;
    std::vector<std::pair<char, U>> inputs;
    std::vector<U> candidate_tokens;
    unsigned qualify_calls{}, gate_calls{};
    std::function<void(char, U, U)> before_input;
    std::function<void(unsigned, U, U, U)> before_qualify;
    std::function<void(unsigned, U)> before_gate;

    explicit BuilderSelectionAdapter(Fixture& fixture) : f(fixture) {}

    void input(char kind, U address, U width) {
        inputs.emplace_back(kind, address);
        if (before_input)
            before_input(kind, address, width);
    }

    fc::CandidateResultRecord& candidate_for_token(U token) override {
        input('c', token, 0x170);
        candidate_tokens.push_back(token);
        return f.candidate_record(token);
    }

    U global_word(U address) override {
        input('g', address, 4);
        return f.get(address);
    }

    std::uint8_t global_byte(U address) override {
        input('b', address, 1);
        return f.cell(address);
    }

    U read_word(U object, U offset) override {
        input('w', object + offset, 4);
        return f.get(object + offset);
    }

    std::uint8_t read_byte(U object, U offset) override {
        input('r', object + offset, 1);
        return f.cell(object + offset);
    }

    U thread_epoch(U index) override {
        input('t', index, 0);
        return f.thread_epoch(index);
    }

    std::uint8_t qualify_414b4d50(U receiver, U index, U scalar) override {
        const auto ordinal = qualify_calls++;
        if (before_qualify)
            before_qualify(ordinal, receiver, index, scalar);
        return fc::TargetSelectionEffects::qualify_414b4d50(receiver, index, scalar);
    }

    std::uint8_t entry_gate_413f6d50(U entry) override {
        const auto ordinal = gate_calls++;
        if (before_gate)
            before_gate(ordinal, entry);
        return fc::TargetSelectionEffects::entry_gate_413f6d50(entry);
    }
};

struct SelectionScene {
    static constexpr U ordinary_frame = 0x61000000u, owner = 0x62000000u, qualifier = 0x62800000u,
                       ring = 0x62900000u, old_selected = 0xCAFE1234u, owner_value = 0x55667788u,
                       old_owner_value = 0x11223344u, old_stamp = 0xA1B2C3D4u;
    Fixture f;
    BuilderSelectionAdapter selector;
    U parent;

    explicit SelectionScene(U count = 1, U caller_frame = ordinary_frame)
        : f(count), selector(f), parent(caller_frame) {
        std::array<std::uint8_t, 12> candidate_seed{}, pointer_seed{};
        const auto c = f.locate(Fixture::candidates, 12), p = f.locate(Fixture::pointers, 12);
        std::copy(c.begin(), c.end(), candidate_seed.begin());
        std::copy(p.begin(), p.end(), pointer_seed.begin());
        if (std::uint64_t(parent) < std::uint64_t(Fixture::arguments) + 28u &&
            std::uint64_t(Fixture::arguments) < std::uint64_t(parent) + 0x1A8u)
            f.regions.erase(Fixture::arguments);
        f.add(parent, 0x1A8, 0xD7);
        auto candidates = f.locate(parent + 0x190, 12), pointers = f.locate(parent + 0x19C, 12);
        std::copy(candidate_seed.begin(), candidate_seed.end(), candidates.begin());
        std::copy(pointer_seed.begin(), pointer_seed.end(), pointers.begin());
        f.put(parent + 0x100, 64);
        f.put(parent + 0x104, 200);
        for (U n = 0; n < 3; ++n)
            f.put(parent + 0x110 + n * 4u, bits(static_cast<float>(n + 1u)));
        f.put(parent + 0x11C, owner);
        f.put(parent + 0x15C, owner_value);
        f.put(parent + 0xD0, old_selected);
        f.put(parent + 0xE0, old_selected);
        f.cell(parent + 0x8F) = 0xEE;
        f.add(owner, 0x34);
        f.put(owner + 0x30, old_owner_value);
        f.add(qualifier, 0x1160);
        f.put(0x424B1C98u, qualifier);
        f.put(0x42500990u, 0);
        f.put(0x425009D0u, 0x280);
        f.put(0x4223DC24u, 20);
        f.put(0x424B1C74u, 0);
        f.put(0x4223E328u, 0);
        f.put(0x42505850u, old_stamp);
    }

    U descriptor() const { return parent + 0x190u; }

    U begin() { return f.get(descriptor()); }

    U end() { return f.get(descriptor() + 4u); }

    U slot(SelectionSite site) const {
        return parent + (site == SelectionSite::At4147BA0C ? 0xD0u : 0xE0u);
    }

    fc::CandidateSelectionResult run(SelectionSite site) {
        fc::CandidateHistoryBaselineComponents baseline{f, f.unavailable_state};
        return fc::build_and_select_candidates_ordinary(
            site, {parent, Fixture::arguments}, {f, f, {f.math, f}, f, f}, f, baseline, selector);
    }
};

U selection_next(SelectionSite site, SelectionExit exit) {
    if (site == SelectionSite::At4147BA0C)
        return exit == SelectionExit::BuilderRejected     ? 0x4147C9FDu
               : exit == SelectionExit::NoActiveSelection ? 0x4147E4D7u
                                                          : 0x4147BA6Eu;
    return exit == SelectionExit::BuilderRejected     ? 0x41480FC1u
           : exit == SelectionExit::NoActiveSelection ? 0x41483C2Au
                                                      : 0x4148005Eu;
}

void builder_selection_source_joins() {
    for (SelectionSite site : {SelectionSite::At4147BA0C, SelectionSite::At4147FFFC})
        for (U count : {1u, 2u}) {
            ++selection_join_cases;
            SelectionScene scene(count);
            bool builder_entry = false;
            scene.f.hook = [&](const std::string& event) {
                if (event == "builder-frame") {
                    builder_entry = true;
                    const std::array<U, 7> expected{64,
                                                    200,
                                                    scene.parent + 0x110u,
                                                    scene.descriptor(),
                                                    scene.parent + 0x19Cu,
                                                    scene.parent + 0x8Fu,
                                                    0};
                    for (U n = 0; n < expected.size(); ++n)
                        check(scene.f.get(Fixture::arguments + n * 4u) == expected[n],
                              "actual Builder entry did not receive the seven pushed arguments");
                }
            };
            scene.selector.before_input = [&](char, U, U) {
                check(scene.f.get(Fixture::arguments + 24u) == scene.descriptor(),
                      "Selector PUSH did not replace the actual outgoing mode word before entry");
            };
            const auto result = scene.run(site);
            check(builder_entry && result.exit == SelectionExit::Selected &&
                      result.next_instruction == selection_next(site, SelectionExit::Selected) &&
                      result.selected_token == scene.begin() &&
                      scene.f.get(scene.slot(site)) == scene.begin(),
                  "real Builder and Selector did not return the same live first record");
            check(scene.f.get(Fixture::arguments + 24u) == scene.descriptor(),
                  "normal Selector PUSH must remain in the actual outgoing seventh word");
            check(count != 1 || scene.selector.inputs.empty(),
                  "single-record Selector acquired unused globals or record data");
        }
}
}

namespace {
void seed_selection_ring(SelectionScene& scene, U index = 3, U scalar = 1000) {
    scene.f.add(SelectionScene::ring, 0xF1A0);
    scene.f.put(SelectionScene::qualifier + 0x1154, SelectionScene::ring);
    scene.f.put(SelectionScene::qualifier + 0x1158, SelectionScene::ring + 0xF1A0u);
    scene.f.put(SelectionScene::ring + 0x1C, scene.f.get(0x424F4B18u));
    scene.f.put(SelectionScene::ring + 0x18, index);
    scene.f.cell(SelectionScene::ring + 0xCC) = 1;
    scene.f.put(SelectionScene::ring + 0xA8, 91);
    scene.f.put(SelectionScene::ring + 0xB0, scalar);
}

void builder_selection_extended_source_joins() {
    for (SelectionSite site : {SelectionSite::At4147BA0C, SelectionSite::At4147FFFC}) {
        {
            ++selection_join_cases;
            SelectionScene scene(0);
            scene.f.before_directional_read = [&](U token, U) {
                if (token == scene.parent + 0x11Cu || token == scene.parent + 0x15Cu)
                    throw SelectionInputFailure{};
            };
            const auto result = scene.run(site);
            check(result.exit == SelectionExit::BuilderRejected && result.builder_eax == 0 &&
                      result.next_instruction == selection_next(site, result.exit) &&
                      !result.selected_token && scene.selector.inputs.empty() &&
                      scene.begin() == scene.end() && scene.f.cell(scene.parent + 0x8F) == 0 &&
                      scene.f.get(scene.slot(site)) == SelectionScene::old_selected &&
                      scene.f.get(SelectionScene::owner + 0x30) == SelectionScene::old_owner_value &&
                      scene.f.get(0x42505850u) == SelectionScene::old_stamp &&
                      scene.f.get(Fixture::arguments + 24u) == 0,
                  "empty Builder acquired lazy owner/Selector inputs or changed rejected-path output");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(2);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                record[0xC0] = 0;
                record[0x1B] = token == scene.begin() + 0x170u ? 0x80 : 0;
            };
            const auto result = scene.run(site);
            check(
                result.exit == SelectionExit::BuilderRejected && result.builder_eax != 0 &&
                    (result.builder_eax & 255u) == 0 && !result.selected_token &&
                    result.next_instruction == selection_next(site, result.exit) &&
                    scene.begin() == scene.end() && scene.selector.inputs.empty() &&
                    scene.f.cell(scene.parent + 0x8F) == 0x80 &&
                    scene.f.get(SelectionScene::owner + 0x30) == SelectionScene::owner_value &&
                    scene.f.get(scene.slot(site)) == SelectionScene::old_selected &&
                    scene.f.get(0x42505850u) == SelectionScene::old_stamp,
                "inactive final marker did not publish before false AL or nonzero high24 ran Selector");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(3);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                const U index = (token - scene.begin()) / 0x170u;
                store(record, 0xEC, 30u - 10u * index);
            };
            const auto result = scene.run(site);
            const auto winner = scene.begin() + 2u * 0x170u;
            check(result.exit == SelectionExit::Selected && result.selected_token == winner &&
                      scene.f.get(scene.slot(site)) == winner && scene.f.dispatched.size() == 3 &&
                      scene.selector.qualify_calls == 3 && scene.selector.gate_calls == 3 &&
                      &scene.f.candidate_record(winner) ==
                          scene.f.workers.at(winner)->active_candidate &&
                      scene.f.get(0x42505850u) == scene.f.get(0x424F4B7Cu),
                  "multi-candidate source rank did not select the actual shared Builder record");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(3);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                const U index = (token - scene.begin()) / 0x170u;
                record[0x1B] = static_cast<std::uint8_t>(1u << index);
                if (index == 0)
                    record[0xCA] = 1;
                else
                    store(record, 0xEC, index == 1 ? 10 : 5);
            };
            const auto result = scene.run(site);
            const auto winner = scene.begin() + 0x170u;
            check(result.exit == SelectionExit::Selected && result.selected_token == winner &&
                      scene.end() == scene.begin() + 2u * 0x170u &&
                      scene.f.cell(scene.begin() + 0x1B) == 2 && scene.f.cell(winner + 0x1B) == 4 &&
                      winner != scene.f.dispatched.back() && scene.selector.qualify_calls == 2 &&
                      scene.f.cell(scene.parent + 0x8F) == 6 &&
                      scene.f.get(SelectionScene::owner + 0x30) == SelectionScene::owner_value,
                  "Selector used pre-compaction tokens or lost real move/destruction order");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(2);
            seed_selection_ring(scene, 3, 1);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                store(record, 0x4C, token == scene.begin() ? 3 : 4);
                store(record, 0x50, 0xBEEF0080u);
            };
            const auto result = scene.run(site);
            check(
                result.exit == SelectionExit::Selected &&
                    result.selected_token == scene.begin() + 0x170u &&
                    scene.f.cell(scene.begin() + 0xC8) == 1 &&
                    scene.f.cell(scene.begin() + 0x170u + 0xC8) == 0 &&
                    scene.selector.qualify_calls == 2 && scene.selector.gate_calls == 1,
                "real qualification helper did not preserve hit/miss AL with nonzero scalar high bits");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(2);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                store(record, 0x4C, token == scene.begin() ? 3 : 4);
            };
            scene.f.put(0x425056E8u + 3u * 4u, 315);
            scene.f.put(0x425056E8u + 4u * 4u, 320);
            const auto result = scene.run(site);
            check(
                result.exit == SelectionExit::Selected &&
                    result.selected_token == scene.begin() + 0x170u &&
                    scene.f.cell(scene.begin() + 0xC9) == 0 &&
                    scene.f.cell(scene.begin() + 0x170u + 0xC9) == 1 &&
                    scene.selector.qualify_calls == 2 && scene.selector.gate_calls == 2,
                "real entry gate and recency inputs did not publish the selected C9 in shared records");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(2);
            constexpr U alternate = 0x62100000u;
            scene.f.add(alternate, 12);
            const U old_time = scene.f.get(0x424F4B7Cu);
            bool redirected = false, fresh_time = false;
            scene.f.after_directional_write = [&](U token, std::span<const std::uint8_t>) {
                if (token == 0x42505850u) {
                    redirected = true;
                    scene.f.put(Fixture::arguments + 12u, alternate);
                    scene.f.put(0x424F4B7Cu, old_time + 17u);
                }
            };
            scene.selector.before_input = [&](char kind, U token, U) {
                if (kind == 'g' && token == 0x424F4B7Cu)
                    fresh_time = scene.f.get(token) == old_time + 17u;
            };
            const auto result = scene.run(site);
            check(
                redirected && fresh_time && result.exit == SelectionExit::Selected &&
                    result.selected_token == scene.begin() &&
                    scene.f.get(Fixture::arguments + 12u) == alternate &&
                    scene.f.get(Fixture::arguments + 24u) == scene.descriptor() &&
                    scene.f.get(0x42505850u) == old_time,
                "parent rebound mutated Builder args instead of original local descriptor or reused old time");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(3);
            seed_selection_ring(scene);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                store(record, 0xEC,
                      token == scene.begin()            ? 30
                      : token == scene.begin() + 0x170u ? 20
                                                        : 0);
            };
            bool captured_arguments = false;
            scene.selector.before_qualify = [&](unsigned ordinal, U receiver, U index, U scalar) {
                if (ordinal == 0) {
                    captured_arguments = receiver == SelectionScene::qualifier && index == 3 &&
                                         scalar == scene.f.get(scene.begin() + 0x50);
                    scene.f.put(scene.begin() + 0x4C, 64);
                    scene.f.put(scene.begin() + 0x50, 0);
                    scene.f.put(scene.descriptor() + 4u, scene.begin() + 2u * 0x170u);
                }
            };
            const auto result = scene.run(site);
            check(
                captured_arguments && result.selected_token == scene.begin() + 0x170u &&
                    scene.selector.qualify_calls == 3 && scene.end() == scene.begin() + 2u * 0x170u &&
                    scene.f.cell(scene.begin() + 0xC8) == 1,
                "real helper did not retain captured args, cached first walk and fresh ranking extent");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(2);
            seed_selection_ring(scene);
            scene.selector.before_input = [&](char kind, U token, U) {
                if (kind == 'w' && token == SelectionScene::qualifier + 0x1154u &&
                    scene.selector.qualify_calls == 2)
                    throw SelectionInputFailure{};
            };
            bool caught = false;
            try {
                (void)scene.run(site);
            } catch (const SelectionInputFailure&) {
                caught = true;
            }
            check(
                caught && scene.f.dispatched.size() == 2 && scene.f.cell(scene.begin() + 0xC8) == 1 &&
                    scene.f.cell(scene.begin() + 0x170u + 0xC8) == 0 &&
                    scene.f.get(scene.slot(site)) == SelectionScene::old_selected &&
                    scene.f.get(Fixture::arguments + 24u) == scene.descriptor() &&
                    scene.f.get(0x42505850u) == scene.f.get(0x424F4B7Cu),
                "real helper input failure rolled back C8/Builder/stamp/PUSH or wrote an output token");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(1);
            scene.f.after_directional_write = [&](U token, std::span<const std::uint8_t>) {
                if (token == scene.slot(site))
                    scene.f.put(token, 0);
            };
            scene.f.before_directional_read = [&](U token, U) {
                if (token == 0xC0u)
                    throw SelectionInputFailure{};
            };
            const auto result = scene.run(site);
            check(result.exit == SelectionExit::NoActiveSelection &&
                      result.next_instruction == selection_next(site, result.exit) &&
                      result.selected_token && *result.selected_token == 0 &&
                      scene.f.get(scene.slot(site)) == 0 && scene.f.cell(scene.begin() + 0xC0) == 1,
                  "parent did not reload its output slot or acquired record C0 after a null reload");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(2);
            scene.f.outcome = [&](U token, fc::CandidateResultRecord& record) {
                store(record, 0xEC, token == scene.begin() ? 0 : 1);
            };
            U actual_record_read{};
            scene.f.after_directional_write = [&](U token, std::span<const std::uint8_t> bytes) {
                if (token == scene.slot(site)) {
                    check(word(bytes, 0) == scene.begin(),
                          "setup did not select the expected active incumbent");
                    scene.f.put(token, scene.begin() + 0x170u);
                    scene.f.cell(scene.begin() + 0x170u + 0xC0) = 0;
                }
            };
            scene.f.before_directional_read = [&](U token, U width) {
                if (width == 1 && token == scene.begin() + 0x170u + 0xC0u)
                    actual_record_read = token;
            };
            const auto result = scene.run(site);
            check(result.exit == SelectionExit::NoActiveSelection &&
                      result.selected_token == scene.begin() + 0x170u &&
                      result.next_instruction == selection_next(site, result.exit) &&
                      actual_record_read == scene.begin() + 0x170u + 0xC0u &&
                      scene.f.cell(scene.begin() + 0xC0) == 1,
                  "parent used stale Selector token or stale active state after the output-slot write");
        }
        {
            ++selection_join_cases;
            const U slot_offset = site == SelectionSite::At4147BA0C ? 0xD0u : 0xE0u;
            SelectionScene scene(2, Fixture::arguments + 24u - slot_offset);
            scene.selector.before_input = [&](char, U, U) {
                check(scene.f.get(scene.slot(site)) == scene.descriptor(),
                      "Selector PUSH did not reach the selected-slot alias before actual child input");
                throw SelectionInputFailure{};
            };
            bool caught = false;
            try {
                (void)scene.run(site);
            } catch (const SelectionInputFailure&) {
                caught = true;
            }
            check(caught && scene.slot(site) == Fixture::arguments + 24u &&
                      scene.f.get(scene.slot(site)) == scene.descriptor() &&
                      scene.end() == scene.begin() + 2u * 0x170u &&
                      scene.f.get(0x42505850u) == scene.f.get(0x424F4B7Cu),
                  "failed Selector rolled back aliased PUSH bytes or fabricated an output token");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(1, Fixture::arguments + 24u - 0x100u);
            bool entry = false;
            scene.f.hook = [&](const std::string& event) {
                if (event == "builder-frame") {
                    entry = true;
                    check(scene.f.get(Fixture::arguments) == 0 &&
                              scene.f.get(Fixture::arguments + 4u) == 200,
                          "caller eagerly captured scalarA before its aliased first PUSH0");
                }
            };
            const auto result = scene.run(site);
            check(
                entry && result.exit == SelectionExit::Selected &&
                    scene.parent + 0x100u == Fixture::arguments + 24u &&
                    word(scene.f.argument_blocks.front()->bytes, 4) == 0 &&
                    word(scene.f.argument_blocks.front()->bytes, 8) == 200 &&
                    scene.f.get(Fixture::arguments + 24u) == scene.descriptor(),
                "actual Builder constructor did not consume scalar words after source-order PUSH aliases");
        }
        {
            ++selection_join_cases;
            SelectionScene scene(1);
            scene.f.put(scene.parent + 0x11Cu, scene.slot(site) - 0x30u);
            scene.f.outcome = [](U, fc::CandidateResultRecord& record) {
                record[0xC0] = 0;
                record[0x1B] = 8;
            };
            const auto result = scene.run(site);
            check(
                result.exit == SelectionExit::BuilderRejected && !result.selected_token &&
                    scene.f.get(scene.slot(site)) == SelectionScene::owner_value &&
                    scene.selector.inputs.empty() &&
                    scene.f.get(0x42505850u) == SelectionScene::old_stamp,
                "marker owner-store alias did not precede AL or its prefix was replaced by old output");
        }
    }
    {
        ++selection_join_cases;
        SelectionScene scene(0);
        scene.f.put(WorkerFixture::clock + 0x18, 3);
        scene.f.entity_for_first = WorkerFixture::actor;
        configure_population_and_trace(scene.f);
        const auto result = scene.run(SelectionSite::At4147BA0C);
        const auto token = scene.begin();
        const auto& worker = *scene.f.workers.at(token);
        check(
            result.exit == SelectionExit::Selected && result.selected_token == token &&
                scene.f.enumerated == std::vector<U>{1, 2, 3} && scene.f.population_float_calls == 1 &&
                worker.probe_calls == 1 && worker.trace_calls == 2 && worker.native_filter &&
                worker.native_filter->completed_output.size() == 1 &&
                word(worker.native_filter->completed_output[0], 0) == 0x4206D2C4u &&
                worker.active_candidate == &scene.f.candidate_record(token),
            "Builder/Selector corridor bypassed real enumeration/population/05 Filter/probe/trace or copied records");
    }
    {
        ++selection_join_cases;
        SelectionScene scene(0);
        scene.f.put(WorkerFixture::clock + 0x18, 3);
        scene.f.entity_for_first = WorkerFixture::actor;
        configure_population_and_trace(scene.f);
        const auto previous = scene.f.hook;
        bool trace_failed = false;
        scene.f.hook = [&, previous](const std::string& event) {
            if (previous)
                previous(event);
            if (event == "worker:trace") {
                trace_failed = true;
                throw SelectionInputFailure{};
            }
        };
        bool caught = false;
        try {
            (void)scene.run(SelectionSite::At4147FFFC);
        } catch (const SelectionInputFailure&) {
            caught = true;
        }
        const auto token = scene.begin();
        check(
            caught && trace_failed && scene.selector.inputs.empty() &&
                scene.f.get(scene.slot(SelectionSite::At4147FFFC)) == SelectionScene::old_selected &&
                scene.f.get(0x42505850u) == SelectionScene::old_stamp &&
                scene.f.frame.dispatch.cursor == token + 0x170u &&
                scene.f.workers.at(token)->native_filter->completed_output.size() == 1,
            "actual Builder trace failure ran Selector, rolled back Filter/claim or wrote a parent result");
    }
    {
        ++selection_join_cases;
        SelectionScene scene(1);
        scene.f.outcome = [](U, fc::CandidateResultRecord& record) {
            record[0xC0] = 0;
            record[0x1B] = 8;
        };
        scene.f.before_directional_read = [&](U token, U) {
            if (token == scene.parent + 0x11Cu)
                throw SelectionInputFailure{};
        };
        bool caught = false;
        try {
            (void)scene.run(SelectionSite::At4147BA0C);
        } catch (const SelectionInputFailure&) {
            caught = true;
        }
        check(caught && scene.end() == scene.begin() && scene.f.cell(scene.parent + 0x8F) == 8 &&
                  scene.f.get(SelectionScene::owner + 0x30) == SelectionScene::old_owner_value &&
                  scene.f.get(scene.slot(SelectionSite::At4147BA0C)) == SelectionScene::old_selected &&
                  scene.selector.inputs.empty() &&
                  scene.f.get(0x42505850u) == SelectionScene::old_stamp,
              "marker owner-input failure reached AL/Selector or rolled back completed compaction");
    }
}
}

int builder_selection_source_join_main() {
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked SSE/gradual underflow required");
        builder_selection_source_joins();
        builder_selection_extended_source_joins();
        std::cout << "builder selection joins: " << checks << " checks passed; " << selection_join_cases
                  << " cases\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "builder selection joins failed after " << checks << " checks: " << e.what()
                  << '\n';
        return 1;
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string(argv[1]) == "--selection-source-join")
        return builder_selection_source_join_main();
    if (argc != 1) {
        std::cerr << "unexpected candidate builder fixture arguments\n";
        return 2;
    }
    try {
        check(std::fegetround() == FE_TONEAREST, "nearest/even required");
        check((_mm_getcsr() & 0xFFC0u) == 0x1F80u, "masked SSE/gradual underflow required");
        empty_guards_and_reserves();
        full_real_pipeline();
        guards_and_native_read_domains();
        captured_ranges_modes_and_push_alias();
        compaction_policy_and_output_aliases();
        metadata_mode_and_pointer_growth();
        old_range_cleanup_and_compaction_prefixes();
        compaction_live_descriptor_and_next();
        exact_formatter_frame_and_reuse();
        all_reached_dependency_failure_prefixes();
        composed_population_and_real_dispatch_trace();
        fresh_pose_descriptors_at_dispatch();
        reused_pose_descriptors_at_dispatch();
        populated_pose_requirements();
        moved_pose_records();
        std::cout << "candidate builder: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "candidate builder failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
