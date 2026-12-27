#pragma once
#include "candidate_entry_state_native_fixture.hpp"
#include "candidate_entry_state_native_constant_seeds.hpp"
#include "fc/candidate_worker_final_native.hpp"
#include "fc/candidate_context_history_native.hpp"
#include "fc/candidate_context_lookup_native.hpp"
#include "fc/candidate_context_generator.hpp"
#include "fc/candidate_primitive_bank_native.hpp"

namespace {
using Abi = fc::CandidateNativeAbiState;
using Reg = fc::CandidateNativeRegister;
using Word = fc::CandidateNativeDeferredWord;
using Entry = fc::CandidateNativePrimitiveEntry;
using Boundary = fc::CandidateNativeCallBoundary;

struct NativeCase : Case,
                    fc::CandidateNativeAbiInputs,
                    fc::CandidateNativeLeafEffects,
                    fc::CandidateEntryStateNativeData {
    static constexpr U stack_begin = 0x9000000u, stack_size = 0x20000u, S = 0x9001000u, P = S + 0x158u;
    static constexpr U saved_bx = 0xB0B0B0B0u, saved_si = 0x51515151u, saved_di = 0xD1D1D1D1u,
                       saved_bp = 0xB5B5B5B5u, entry_fs = 0xF0001234u;

    struct Snapshot {
        Boundary call;
        std::array<Word, 8> gp;
        std::vector<std::uint8_t> stack;
        U fs;

        Snapshot(Abi& abi, Boundary c, U pop, std::vector<std::uint8_t> bytes)
            : call(c), gp{abi.reg(Reg::Ebx), abi.reg(Reg::Esi), abi.reg(Reg::Edi), abi.reg(Reg::Ebp),
                          abi.reg(Reg::Esp), abi.reg(Reg::Eax), abi.reg(Reg::Ecx), abi.reg(Reg::Edx)},
              stack(std::move(bytes)), fs(0xF5000000u + U(c.phase.ordinal)) {
            gp[4] = c.pre_call_esp + pop;
        }
    };

    Abi* active{};
    std::map<std::uint64_t, std::unique_ptr<Snapshot>> phases;
    std::optional<U> outer_worker_stack;

    U snapshot_base() const { return outer_worker_stack ? *outer_worker_stack - 0x4000u : stack_begin; }

    std::vector<std::uint8_t> capture_stack(const Entry& entry) {
        if (!outer_worker_stack)
            return regions.at(stack_begin);
        // The worker has three separate live bindings. Preserve the actual
        // bytes of this phase, including the CALL and its timing argument.
        std::vector<std::uint8_t> bytes;
        bytes.reserve(0x4208u);
        const auto append = [&](U token, U count) {
            const auto part = entry.stack_bytes(token, count);
            bytes.insert(bytes.end(), part.begin(), part.end());
        };
        append(snapshot_base(), 0x3FF8u);
        append(*outer_worker_stack - 8u, 8u);
        append(*outer_worker_stack, 0x208u);
        return bytes;
    }

    std::vector<U> actual_sites, tls_sites;
    std::vector<std::pair<U, Reg>> gp_reads;
    std::vector<std::string> format_text;
    std::vector<std::array<U, 3>> stack_reads;
    std::vector<std::pair<U, U>> live_reads;
    std::function<void(const Entry&)> before_actual;
    std::function<void(Snapshot&)> after_phase;
    std::function<void(Abi&)> on_exit, on_failure;
    std::function<void(U)> before_frame;
    std::optional<U> missing_stack, short_stack, missing_read, short_read;
    std::optional<std::pair<U, Reg>> missing_gp;
    bool allow_native_math = true, error_returns{};
    unsigned legacy_math{}, legacy_abi_math{}, error_calls{};
    U last_eax{}, last_esp{}, last_fs{};

    NativeCase() {
        seed_native_constants(*this);
        map(0x8300000u, 0x100);
        map(0x8310000u, 0x100);
        put(0x8300000u + 28u, 0x8310000u);
        put(0x8310008u, 0);
    }

    std::span<const std::uint8_t> read_bytes(U token, U count) override {
        live_reads.emplace_back(token, count);
        if (missing_read && std::uint64_t(token) <= *missing_read &&
            *missing_read < std::uint64_t(token) + count)
            throw fc::UnsupportedCandidateEntryStatePath("native fixture missing directional bytes");
        const auto bytes = Case::bind_bytes(token, count);
        return short_read && token == *short_read ? bytes.first(count - 1u) : bytes;
    }

    void write_bytes(U token, std::span<const std::uint8_t> captured) override {
        const auto target = Case::bind_bytes(token, U(captured.size()));
        std::memmove(target.data(), captured.data(), captured.size());
    }

    Frame frame_for_call(U callee, U site, U parent) override {
        frame_calls.push_back({callee, site, parent});
        if (before_frame)
            before_frame(callee);
        return {active->reg(Reg::Esp).read(),
                callee == 0x41574070u ? 0u : active->reg(Reg::Ebp).read()};
    }

    U tls_array_word_for_fs2c_load(U site) override {
        tls_sites.push_back(site);
        return 0x8300000u;
    }

    U exception_chain_head_at_entry() override { return entry_fs; }

    U exception_chain_head_after_call(fc::CandidateNativeCallPhase phase) override {
        return phases.at(phase.ordinal)->fs;
    }

    U register_after_call(fc::CandidateNativeCallPhase phase, Reg reg) override {
        auto& snap = *phases.at(phase.ordinal);
        gp_reads.emplace_back(snap.call.instruction, reg);
        if (missing_gp == std::pair{snap.call.instruction, reg})
            throw fc::UnsupportedCandidateNativeAbiPath("missing actual returned GP");
        return snap.gp[static_cast<unsigned>(reg)].read();
    }

    std::span<const std::uint8_t> stack_bytes_after_call(fc::CandidateNativeCallPhase phase, U token,
                                                         U count) override {
        auto& snap = *phases.at(phase.ordinal);
        stack_reads.push_back({snap.call.instruction, token, count});
        const U base = snapshot_base();
        if (token < base || std::uint64_t(token) + count > std::uint64_t(base) + snap.stack.size())
            throw fc::UnsupportedCandidateNativeAbiPath("captured stack outside fixture");
        if (missing_stack && std::uint64_t(token) <= *missing_stack &&
            *missing_stack < std::uint64_t(token) + count)
            throw fc::UnsupportedCandidateNativeAbiPath("missing actual phase stack bytes");
        return std::span(snap.stack)
            .subspan(token - base, count - (short_stack && token == *short_stack ? 1u : 0u));
    }

    U word(const Entry& entry, U token) {
        const auto bytes = entry.stack_bytes(token, 4);
        U value;
        std::memcpy(&value, bytes.data(), 4);
        return value;
    }

    U arg(const Entry& entry, U index_value) {
        return word(entry, entry.reg(Reg::Esp).read() + 4u + index_value * 4u);
    }

    void start(const Entry& entry) {
        actual_sites.push_back(entry.native().call.instruction);
        check(word(entry, entry.reg(Reg::Esp).read()) == entry.native().call.return_eip,
              "source CALL return word precedes actual primitive");
        check(&entry.native().storage == &active->storage(),
              "actual primitive uses checked shared aliases");
        if (before_actual)
            before_actual(entry);
    }

    void finish(const Entry& entry, U pop = 0, std::optional<U> eax = {}) {
        const auto call = entry.native().call;
        auto snap = std::make_unique<Snapshot>(*active, call, pop, capture_stack(entry));
        if (eax)
            snap->gp[5] = *eax;
        if (after_phase)
            after_phase(*snap);
        phases.emplace(call.phase.ordinal, std::move(snap));
    }

    U integer_virtual34_from_target(const Entry& entry, U table_value, U target) override {
        start(entry);
        check(table_value == table && target == get(table + 0x34u),
              "captured actual convar table and target");
        check(entry.reg(Reg::Ecx).read() == engine, "actual convar incoming ECX");
        finish(entry, 0, convar_result);
        return convar_result;
    }

    U actor_index_virtual28_from_target_with_native_entry(const Entry& entry, U table_value,
                                                          U target) override {
        start(entry);
        virtuals.push_back({entry.reg(Reg::Ecx).read(), table_value, target});
        ++index_calls;
        check(table_value == 0x820000u && target == 0xABCDEF12u,
              "captured actual actor vtable and target");
        if (on_index)
            on_index();
        finish(entry, 0, index);
        return index;
    }

    void format_41bc0660_with_native_entry(const Entry& entry) override {
        start(entry);
        format_calls.push_back({arg(entry, 0), arg(entry, 1), arg(entry, 2), arg(entry, 3)});
        const auto format = entry.native().storage.read_bytes(format_calls.back()[0], 16);
        format_text.emplace_back(reinterpret_cast<const char*>(format.data()));
        if (on_format)
            on_format();
        finish(entry);
    }

    U native_math(const Entry& entry, bool cosine) {
        if (!allow_native_math)
            return cosine
                       ? fc::CandidateEntryStateEffects::cos_42030390_binary32_with_native_entry(entry)
                       : fc::CandidateEntryStateEffects::sin_420338d0_binary32_with_native_entry(entry);
        start(entry);
        const auto bytes = entry.stack_bytes(entry.reg(Reg::Esp).read() + 4u, 8);
        double angle;
        std::memcpy(&angle, bytes.data(), 8);
        trig_calls.emplace_back(cosine ? 'c' : 's', angle);
        if (on_trig)
            on_trig();
        finish(entry, 0, 0xEA000000u + U(entry.native().call.phase.ordinal));
        return bits(static_cast<float>(cosine ? std::cos(angle) : std::sin(angle)));
    }

    U sin_420338d0_binary32_with_native_entry(const Entry& entry) override {
        return native_math(entry, false);
    }

    U cos_42030390_binary32_with_native_entry(const Entry& entry) override {
        return native_math(entry, true);
    }

    U sin_420338d0_binary32(double) override {
        ++legacy_math;
        throw Failure{};
    }

    U cos_42030390_binary32(double) override {
        ++legacy_math;
        throw Failure{};
    }

    U sin_420338d0_binary32_with_abi(double, const fc::CandidateNativePrimitiveCallContext&) override {
        ++legacy_abi_math;
        throw Failure{};
    }

    U cos_42030390_binary32_with_abi(double, const fc::CandidateNativePrimitiveCallContext&) override {
        ++legacy_abi_math;
        throw Failure{};
    }

    void index_error_41da8d0d_with_native_entry(const Entry& entry) override {
        start(entry);
        ++error_calls;
        check(arg(entry, 0) == 0x42178811u, "complete failure3 pushes exact message token");
        if (!error_returns)
            throw Failure{};
        finish(entry);
    }

    U run(U call_site = 0x41478D08u, U initial_sp = P + 12u, U matrix_token = matrices,
          U mask = 0x7FF00u, U state_token = state) {
        Abi abi(*this,
                {stack_begin, std::uint64_t(stack_begin) + stack_size,
                 "authored complete State/client CPU stack"},
                *this, 0x53544154u);
        active = &abi;
        abi.define_register(Reg::Ebx, saved_bx);
        abi.define_register(Reg::Esi, saved_si);
        abi.define_register(Reg::Edi, saved_di);
        abi.define_register(Reg::Ebp, saved_bp);
        abi.define_register(Reg::Ecx, actor);
        abi.define_register(Reg::Esp, initial_sp);
        abi.push_word(state_token);
        abi.push_word(mask);
        abi.push_word(matrix_token);
        const auto call = abi.begin_call(call_site, 5);
        try {
            fc::process_candidate_entry_matrices_with_abi_ordinary(call, 0xCC000000u, abi, *this, *this,
                                                                   *this, *this);
        } catch (...) {
            if (on_failure)
                on_failure(abi);
            active = nullptr;
            throw;
        }
        last_eax = abi.reg(Reg::Eax).read();
        last_esp = abi.reg(Reg::Esp).read();
        last_fs = abi.exception_chain_head();
        if (on_exit)
            on_exit(abi);
        active = nullptr;
        return last_eax;
    }
};
} // namespace

#include "candidate_worker_final_native_literal_seeds.hpp"

namespace {
using Context = fc::CandidateNativePrimitiveCallContext;

struct ParentFixture final : NativeCase,
                             fc::CandidateWorkerFinalNativeEffects,
                             fc::CandidateWorkerFinalNativeData,
                             fc::CandidatePrimitiveBankNativeEffects,
                             fc::CandidateContextHistoryNativeEffects,
                             fc::CandidateContextLookupNativeEffects,
                             fc::CandidateContextGeneratorCalls {
    static constexpr U candidate = 0xB00000u, entry_record = 0xC00000u, context = 0xD00000u,
                       bank_entries = 0xE10000u, shape = 0xE20000u, bank_data = 0xE30000u,
                       index_table = 0xF00000u, history = 0xF10000u, entity = 0xF20000u,
                       entity_table = 0xF21000u, parent_S = 0x9004000u, worker_sp = parent_S + 0x190Cu,
                       cookie = 0xC370C00Du;
    fc::CandidateContextGeneratorComponents generator{*this, *this};
    fc::CandidateWorkerFinalNativeComponents components{*this, *this, generator, *this,
                                                        *this, *this, *this};
    U entry_candidate = candidate, entry_worker_sp = worker_sp;
    bool bind_entry_candidate = true, fail_entry_fs = false;
    std::optional<U> deny_write, partial_write;
    std::size_t partial_prefix{};
    U stack_coverage_begin = stack_begin;
    U entity_result{}, engine_integer{}, next_allocation = 0x1100000u;
    std::array<U, 3> lookup_binding{entity, entity_table, 0xE17C000Cu};
    fc::CandidateEntryCollectionEffects* worker_common{};

    U peb_object() override { return worker_common ? worker_common->peb_object() : Case::peb_object(); }

    U thread_epoch(U token) override {
        return worker_common ? worker_common->thread_epoch(token) : Case::thread_epoch(token);
    }

    std::vector<std::array<U, 4>> copies;
    std::vector<std::array<U, 3>> fills;
    std::vector<std::pair<double, double>> moduli;
    std::vector<U> entity_calls, initial_fs_queries;
    std::vector<std::string> diagnostics;
    std::vector<std::pair<U, std::vector<std::uint8_t>>> source_writes;
    std::optional<U> throw_site;

    ParentFixture() {
        seed_parent_bank_literals(*this);
        map(candidate, 0x400);
        map(entry_record, 0x7000);
        map(context, 0x12000);
        map(bank_entries, 64);
        map(shape, 64);
        map(bank_data, 0x4000, 0xDC);
        map(index_table, 0x100);
        map(history, 0x100);
        map(entity, 0x100);
        map(entity_table, 0x100);
        map(0x7FFE0000u, 0x1000);
        put(0x42262700u, cookie);
        put(0x424B004Cu, context);
        put(0x424F45B0u, context);
        put(0x424B1C74u, 10);
        put(0x424F4B7Cu, 0);
        put(context + 0x10930u, 0);
        put(context + 0x4Cu, 9);
        put(0x424B1C98u, index_table);
        putb(index_table + 8u, 1);
        putb(index_table + 9u, 1);
        put(context + 4u, 0);
        put(context + 0xD0Cu, 1);
        put(context + 0xF3Cu, history);
        put(context + 0xF40u, history + 0x38u);
        put(context + 0xF44u, history + 0x38u);
        putb(history + 1u, 1);
        put(entity, entity_table);
        put(entity_table + 0xCu, 0xE17C000Cu);
        operands[0x4135F366u] = entity;
        put(context + 0xCE0u, 1);
        put(0x4223DC24u, 0);
        put(candidate, actor);
        put(candidate + 4u, entry_record);
        put(candidate + 0x4Cu, 0);
        put(candidate + 0xDCu, 0);
        put(entry_record + 0xB0u, 0);
        put(entry_record + 0x38u, 0);
        put(entry_record + 0x68u, 0);
        for (U offset : {0u, 4u, 8u, 0xCu, 0x1Cu, 0x20u, 0x24u, 0x2Cu, 0x30u, 0x34u}) {
            put(history + offset, 0);
            put(context + 0xF04u + offset, 0);
        }
        putb(history + 1u, 1);
        process_inputs(3);
        put(actor + 0x158u, 0);
        put(0x42501CA8u, 0x1A0u);
        put(actor + 0x1A0u, 0);
        put(0x42501CB0u, 0x1A4u);
        put(actor + 0x1A4u, bits(1));
        for (U i = 0; i < 3; ++i) {
            const U p = entry_record + 0xC0u + i * 48u;
            for (U n = 0; n < 12; ++n)
                put(p + n * 4u, 0);
            put(p, bits(1));
            put(p + 0x14u, bits(1));
            put(p + 0x28u, bits(1));
            put(p + 0x2Cu, bits(float(10 + i * 10)));
        }
        for (U i = 0; i < 3; ++i)
            put(0x42077EA8u + i * 4u, 0);
        for (U n = 0; n < 12; ++n)
            put(bank_entries + n * 4u, bits((n == 0 || n == 5 || n == 10) ? 1.0f : 0.0f));
        put(bank_entries + 0x30u, shape);
        put(bank_entries + 0x34u, 0);
        put(shape, 0);
        for (U i = 0; i < 3; ++i) {
            put(shape + 8u + i * 4u, bits(-1));
            put(shape + 0x14u + i * 4u, bits(1));
        }
        put(shape + 0x30u, bits(1));
        put(0x424B34F0u, bank_entries);
        put(0x424B34F4u, bank_entries + 64u);
        put(0x424B34F8u, bank_entries + 64u);
        for (U i = 0; i < 4; ++i) {
            const U d = candidate + 0x13Cu + i * 12u, p = bank_data + i * 0x1000u;
            put(d, p);
            put(d + 4u, p + 80u);
            put(d + 8u, p + 80u);
        }
    }

    U tls_array_word_for_fs2c_load(U site) override {
        return NativeCase::tls_array_word_for_fs2c_load(site);
    }

    void write_bytes(U token, std::span<const std::uint8_t> bytes) override {
        source_writes.emplace_back(token, std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
        if (deny_write && token == *deny_write)
            throw Failure{};
        if (partial_write && token == *partial_write) {
            const auto destination_bytes = Case::bind_bytes(token, U(bytes.size()));
            std::memcpy(destination_bytes.data(), bytes.data(), partial_prefix);
            throw Failure{};
        }
        NativeCase::write_bytes(token, bytes);
    }

    U exception_chain_head_at_entry() override {
        initial_fs_queries.push_back(0);
        if (fail_entry_fs)
            throw Failure{};
        return NativeCase::entry_fs;
    }

    U integer_virtual34_from_target(const Entry& entry, U table_value, U target) override {
        return NativeCase::integer_virtual34_from_target(entry, table_value, target);
    }

    void actual_start(const Entry& entry) {
        NativeCase::start(entry);
        if (throw_site == entry.native().call.instruction)
            throw Failure{};
    }

    void format_41bc0660(const Entry& entry) override {
        actual_start(entry);
        const auto bytes = entry.native().storage.read_bytes(arg(entry, 0), 16);
        diagnostics.emplace_back(reinterpret_cast<const char*>(bytes.data()));
        if (on_format)
            on_format();
        finish(entry);
    }

    void copy_4200c9a0(const Entry& entry) override {
        actual_start(entry);
        const U destination = arg(entry, 0), source = arg(entry, 1), count = arg(entry, 2);
        copies.push_back({entry.native().call.instruction, destination, source, count});
        if (count > 0x100000u)
            throw Failure{};
        if (count) {
            const auto bytes = entry.native().storage.read_bytes(source, count);
            const std::vector<std::uint8_t> captured(bytes.begin(), bytes.end());
            entry.native().storage.write_bytes(destination, captured);
        }
        finish(entry, 0, destination);
    }

    U fmod_42031040_binary32(const Entry& entry) override {
        actual_start(entry);
        const auto bytes = entry.stack_bytes(entry.reg(Reg::Esp).read() + 4u, 16);
        std::array<double, 2> values;
        std::memcpy(values.data(), bytes.data(), 16);
        moduli.emplace_back(values[0], values[1]);
        finish(entry, 0, 0xFA000000u + U(entry.native().call.phase.ordinal));
        return bits(static_cast<float>(std::fmod(values[0], values[1])));
    }

    U allocate_aligned_41da7bac(const Entry& entry) override {
        actual_start(entry);
        const U count = arg(entry, 0), alignment = arg(entry, 1);
        check(alignment == 16u || alignment == 32u, "actual bank allocator source alignment");
        const U result = next_allocation;
        next_allocation += 0x10000u;
        map(result, count, 0xDC);
        finish(entry, 0, result);
        return result;
    }

    void fill_4200cf20(const Entry& entry) override {
        actual_start(entry);
        const U destination = arg(entry, 0), value = arg(entry, 1), count = arg(entry, 2);
        fills.push_back({destination, value, count});
        if (count) {
            const std::vector<std::uint8_t> bytes(count, std::uint8_t(value));
            entry.native().storage.write_bytes(destination, bytes);
        }
        finish(entry, 0, destination);
    }

    void dispose_aligned_41da7bf3(const Entry& entry) override {
        actual_start(entry);
        (void)arg(entry, 0);
        (void)arg(entry, 1);
        (void)arg(entry, 2);
        finish(entry);
    }

    U engine_integer_virtual30_from_target(U, U, U, const Context& context_value) override {
        const Entry entry(context_value.call, *active);
        actual_start(entry);
        finish(entry, 0, engine_integer);
        return engine_integer;
    }

    U entity_virtual0c_from_target(U receiver, U table_value, U target, U index_value,
                                   const Context& context_value) override {
        const Entry entry(context_value.call, *active);
        actual_start(entry);
        entity_calls.push_back(context_value.call.instruction);
        check(std::array<U, 3>{receiver, table_value, target} == lookup_binding &&
                  arg(entry, 0) == index_value,
              "real native lookup captures target after actual argument store");
        finish(entry, 4, entity_result);
        return entity_result;
    }

    std::uint8_t actor_virtual278_al_from_target(U, U, U, const Context&) override { throw Failure{}; }

    U actor_network_virtual28_from_target(U, U, U, const Context&) override { throw Failure{}; }

    // Published generator remains a real linked source dependency. Its named
    // allocator/copy/fill/CRT primitives share the checked fixture provider.
    U allocate_41da7b7c_with_abi(const Entry& entry) override {
        actual_start(entry);
        const U count = arg(entry, 0), result = next_allocation;
        next_allocation += 0x10000u;
        map(result, count, 0xDC);
        finish(entry, 0, result);
        return result;
    }

    void fill_4200cf20_with_abi(const Entry& entry) override { fill_4200cf20(entry); }

    void copy_4200c9a0_with_abi(const Entry& entry) override { copy_4200c9a0(entry); }

    void dispose_41da7be5_with_abi(const Entry& entry) override {
        actual_start(entry);
        (void)arg(entry, 0);
        (void)arg(entry, 1);
        finish(entry);
    }

    U fmod_42031040_binary32_with_abi(const Entry& entry) override {
        return fmod_42031040_binary32(entry);
    }

    U sin_420338d0_binary32_with_abi(double, const Context& context_value) override {
        const Entry entry(context_value.call, *active);
        return native_math(entry, false);
    }

    U cos_42030390_binary32_with_abi(double, const Context& context_value) override {
        const Entry entry(context_value.call, *active);
        return native_math(entry, true);
    }

    U entity_list_virtual0c_from_target(U, U, U, U) override { throw Failure{}; }

    U entity_list_virtual10_from_target(U, U, U, U) override { throw Failure{}; }

    std::uint8_t actor_virtual278_al_from_target(U, U, U) override { throw Failure{}; }

    U actor_index_virtual28_from_target(U, U, U) override { throw Failure{}; }

    U resource_virtual08_from_target(U, U, U, U) override { throw Failure{}; }

    void surface_virtual10_from_target(U, U, U, U, U, U, U, U) override { throw Failure{}; }

    void trace_virtual14_from_target(U, U, U, U, U, U, U) override { throw Failure{}; }

    U fmod_42031040_binary32(double, double) override { throw Failure{}; }

    U run_from_worker(U timing_word = 64) {
        Abi abi(*this,
                {stack_coverage_begin, std::uint64_t(stack_begin) + stack_size,
                 "worker call and final children"},
                *this, 0x574F524Bu);
        active = &abi;
        abi.define_register(Reg::Ebp, saved_bp);
        abi.define_register(Reg::Esp, entry_worker_sp);
        try {
            const auto receiver = fc::prepare_candidate_worker_final_from_worker_ordinary(
                entry_worker_sp, entry_candidate, timing_word, abi, *this, components, *this);
            last_esp = abi.reg(Reg::Esp).read();
            last_fs = abi.exception_chain_head();
            check(abi.reg(Reg::Ebx).read() == timing_word && abi.reg(Reg::Ebp).read() == saved_bp,
                  "worker timing and EBP did not survive the ordinary return");
            active = nullptr;
            return receiver;
        } catch (...) {
            active = nullptr;
            throw;
        }
    }

    void run_parent(U timing_word = 64, std::function<void(Boundary&, Abi&)> alter = {}) {
        Abi abi(*this,
                {stack_coverage_begin, std::uint64_t(stack_begin) + stack_size,
                 "authored complete parent and all joined child CPU stack"},
                *this, 0x50415245u);
        active = &abi;
        abi.define_register(Reg::Ebx, saved_bx);
        abi.define_register(Reg::Esi, saved_si);
        abi.define_register(Reg::Edi, saved_di);
        abi.define_register(Reg::Ebp, saved_bp);
        if (bind_entry_candidate)
            abi.define_register(Reg::Ecx, entry_candidate);
        abi.define_register(Reg::Esp, entry_worker_sp);
        abi.push_word(timing_word);
        auto call = abi.begin_call(0x414A5D1Du, 5);
        if (alter)
            alter(call, abi);
        try {
            fc::prepare_candidate_worker_final_with_abi_ordinary(call, abi, *this, components, *this);
        } catch (...) {
            if (on_failure)
                on_failure(abi);
            active = nullptr;
            throw;
        }
        last_esp = abi.reg(Reg::Esp).read();
        last_fs = abi.exception_chain_head();
        if (on_exit)
            on_exit(abi);
        active = nullptr;
    }
};
} // namespace
