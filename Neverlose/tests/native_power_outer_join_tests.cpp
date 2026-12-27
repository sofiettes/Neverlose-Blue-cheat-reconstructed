#define main unused_parent_outer_standalone
#include "feedback_update_source_join_tests.cpp"
#undef main
#include "connected_feedback_policy_fixture.hpp"
#include "fc/candidate_feedback_native.hpp"
#include "native_power_parent_fixture.hpp"
#include "native_fmod_source_join_fixture.hpp"
namespace pp = power_parent_fixture;

namespace power_outer_join {
using namespace update_join_fixture;

struct QueryBinding final : fc::WrapperInstructionOperands {
    U count{};

    U instruction_operand_word(U a) override {
        ++count;
        pp::require(a == 0x41B72A98, "outer query actual operand");
        return 0x430000;
    }
};

struct FmodEffects final : fc::NativeFmodSharedNativeEffects {
    Case* current = nullptr;
    U guards{};

    void guard_check_from_target(const Entry& e, const View& v, U checker, U checked) override {
        if (!current)
            throw Failure("unbound exact remainder checker");
        ++guards;
        auto& c = *current;
        const auto call = e.native().call;
        pp::require(checker == 0x41DA96E0 && checked == e.reg(R::Ecx).read() &&
                        word(e.stack_bytes(call.entry_esp, 4)) == call.return_eip,
                    "remainder checker receives captured target and actual CALL cell");
        Phase phase;
        for (U n = 0; n < 8; ++n) {
            try {
                phase.gp[n] = e.reg(R(n)).read();
            } catch (const std::exception&) {
            }
        }
        phase.gp[U(R::Esp)] = call.entry_esp + 4;
        phase.fs = 0xABCD1234;
        FpPhase numeric;
        for (auto k : keys())
            numeric.fields[index(k)] = v.read_field(k, 0, width(k));
        phase.stack = c.m.cells;
        c.input.phases.emplace(call.phase.ordinal, std::move(phase));
        c.fpin.phases.emplace(call.phase.ordinal, std::move(numeric));
    }

    void report_42051423(const Entry&, const View&) override {
        throw Failure("unexpected remainder report");
    }
};

struct RequiredMath {
    FmodEffects effects;
    native_fmod_join_fixture::Origins origins;
    fc::NativeFmodSharedNativeComponents components;

    explicit RequiredMath(pp::Power& p) : components{effects, p.numeric, origins} {}
};

struct Chain {
    connected_feedback_policy_fixture::Policy source;
    pp::ParentNumeric numeric;
    fc::PointScalarTargetGateSharedNativeComponents gate;
    fc::PointScalarConnectedNativeComponents scalar;
    fc::TargetFeedbackUpdateConnectedNativeComponents update;
    fc::TargetFeedbackReaderConnectedNativeComponents reader;
    fc::CandidateFeedbackCacheConnectedNativeComponents cache;

    Chain(fc::CandidateFeedbackCachePolicyNativeComponents& prior)
        : source(prior), numeric(source.gate.numeric), gate{source.unused, numeric, {}},
          scalar{source.scalar.common, gate,
                 source.scalar.factor, source.scalar.factor_origins,
                 source.scalar.loss,   source.scalar.loss_origins},
          update{source.update.common, source.update.bounds, source.update.history, scalar,
                 source.update.scalar_origins},
          reader{source.reader.source, source.reader.selection, update, source.reader.selection_origins,
                 source.reader.update_origins},
          cache{source.cache.common, source.cache.compact, reader, source.cache.reader_origins} {
        gate.origins.result_store = pp::parent_origin(0x413725F6, 0x15C);
    }
};

struct Query final : fc::CandidateFeedbackQueryNativeEffects, fc::PointPrescreenNativeEffects {
    Case& c;
    Algorithms& primitive;
    U mask{}, calls{};

    explicit Query(Case& c, Algorithms& p, U mask) : c(c), primitive(p), mask(mask) {}

    void virtual28_from_target(const Entry& e, const View& v, U t, U target) override {
        ++calls;
        pp::require(e.native().call.instruction == 0x41B72AC8 && t == 0x433000 && target == 0x434000,
                    "outer source query captures actual object table and target");
        primitive.phase(e, v, 3, 0);
    }

    void virtual20_from_target(const Entry& e, const View& v, U t, U target) override {
        ++calls;
        pp::require(e.native().call.instruction == 0x41B72AD1 && t == 0x431000 && target == 0x432000,
                    "outer source query captures current engine target");
        const std::array<std::uint8_t, 1> b{std::uint8_t(mask)};
        e.native().storage.write_bytes(c.arg(e, 1) + 0x13C, b);
        primitive.phase(e, v, 0, 8);
    }

    void runtime_pow_42032780(const Entry&, const View&) override {
        throw Failure("completed prescreen power callback forbidden");
    }
};

constexpr U candidate = 0x280000;

void prepare_feedback(Case& c) {
    for (U n = 0; n < 0x100; ++n)
        c.m.byte(candidate + n, 0);
    c.m.put(candidate, Case::object);
    c.m.put(candidate + 4, Case::entry);
    c.m.put(candidate + 0x4C, 3);
    c.m.put(Case::object + 8, 0x433000);
    c.m.put(0x433028, 0x434000);
    c.m.put(0x430000, 0x431000);
    c.m.put(0x431020, 0x432000);
    c.cpu.define_register(R::Esp, c.q);
    c.cpu.define_register(R::Ecx, candidate);
    c.m.put(c.q, Case::reference);
}

void cases() {
    pp::Power power;
    RequiredMath math(power);
    // Required forwarding through Cache->Reader->Update->Scalar->Gate. Existing
    // source primitives remain authored at their exact native entry only.
    for (bool feedback : {false, true})
        for (U residue = 0; residue < 16; ++residue)
            connected_update_using(
                [&](Case& c, update_source_native_fixture::SourceCase& child,
                    fc::CandidateFeedbackCachePolicyNativeComponents& prior) {
                    power.numeric.observe = {};
                    math.effects.current = &c;
                    Chain chain(prior);
                    native_fmod_join_fixture::seed(c.m);
                    power.seed(c.m);
                    std::vector<pp::Entered> calls;
                    pp::watch(power, c.cpu, calls);
                    child.on_engine_return = [&](const Entry& e, Phase&, FpPhase&) {
                        c.store(e, update_source_native_fixture::SourceCase::scalar_data + 0xF0, 0);
                    };
                    c.m.put(0x4205A554, bits(1));
                    c.m.put(0x4206DB50, 0x3B03126F);
                    for (U n = 0; n < 4; ++n) {
                        c.m.put(0x4206CE60 + n * 4, 0xBF000000);
                        c.m.put(0x4206CE70 + n * 4, 0xC0400000);
                        c.m.put(0x4206CE80 + n * 4, 0x00800000);
                        c.m.put(0x4205A540 + n * 4, 0x7FFFFFFF);
                    }
                    U stores = 0;
                    chain.numeric.observe = [&](const pp::I& i, const View& v) {
                        pp::check_origin(i, 0x413725F6, 0x15C, c.cpu.reg(R::Esp).read() + 0x10);
                        pp::expect_raw(v, 0x8000000000000000ULL, 0x3FFF);
                        ++stores;
                    };
                    if (feedback) {
                        prepare_feedback(c);
                        QueryBinding binding;
                        Query query(c, static_cast<Algorithms&>(prior.common.reader_effects), 0);
                        const auto call = c.cpu.begin_call(0x41400000, 5);
                        fc::prepare_candidate_feedback_with_abi_baseline_ordinary(
                            call, c.cpu, c.fp, c.flags, c.common, query, prior.common.data,
                            prior.common.crt, prior.common.property_effects, query, chain.cache,
                            binding, c.backend, math.components, power.components);
                        pp::require(query.calls == 2 && c.cpu.reg(R::Esp).read() == c.q + 4 &&
                                        c.m.peek(candidate + 0xDC) == 2 &&
                                        c.m.peek(candidate + 0xE4) == 5,
                                    "full Feedback publishes actual connected decision and owns RET4");
                    } else {
                        fc::read_target_feedback_cached_with_abi_baseline_ordinary(
                            c.parent, c.cpu, c.fp, c.flags, chain.cache, math.components,
                            power.components);
                        c.normal();
                        pp::require(c.cpu.reg(R::Esp).read() == c.q + 12 &&
                                        c.cpu.reg(R::Eax).read() == 2,
                                    "larger cache returns2 via real Reader and RET12");
                    }
                    pp::require(
                        calls.size() == 1 && calls[0].continuation == 0x413725F6 &&
                            calls[0].x == 0x3FF0000000000000ULL && stores == 1,
                        "outer forwarding reaches the actual real Gate power call and narrowing");
                    pp::require(chain.source.unused.gate_pow_calls == 0 && child.gate_count == 0 &&
                                    c.scalar_count == 0,
                                "outer source never supplies completed Gate, Scalar or power outcomes");
                    pp::require(c.m.peek(Case::entry + 0x48) == 2 &&
                                    c.m.peek(Case::entry + 0x8C) == 2 &&
                                    c.m.peek(Case::entry + 0x4C) == 1000,
                                "actual downstream decision publishes result2 and fresh cache stamp");
                    pp::require(
                        !math.origins.queries.empty() && math.effects.guards >= 3,
                        "unchanged required remainder reference still reaches real collector math");
                    return false;
                },
                0x6000 + residue);
    // Both true Feedback prescreen sites; query mask intentionally ends before
    // cache dispatch. The separate active larger-cache route above proves it.
    connected_update_using([&](Case& c, update_source_native_fixture::SourceCase& child,
                               fc::CandidateFeedbackCachePolicyNativeComponents& prior) {
        power.numeric.observe = {};
        math.effects.current = &c;
        Chain chain(prior);
        native_fmod_join_fixture::seed(c.m);
        power.seed(c.m);
        prepare_feedback(c);
        c.m.put(candidate + 0x58, 6);
        c.m.put(candidate + 0x54, 100);
        c.m.put(Case::actor + 0x2008, 0);
        c.m.put(candidate + 8, bits(3));
        c.m.put(candidate + 12, bits(4));
        c.m.put(0x425051E0, Case::actor);
        c.m.put(Case::actor + 0x120, 31);
        constexpr U weapon = 0x2A0000;
        c.m.put(0x42505204, weapon);
        c.m.put(weapon + 0xF0, 100);
        c.m.put(weapon + 0x110, bits(0.5f));
        c.m.put(weapon + 0xF8, bits(0.5f));
        c.m.put(0x4206DB50, bits(0.5f));
        c.m.put(0x42077FB0, bits(0.5f));
        // The direct prescreen result is reloaded with FLD DWORD after FSTP.
        // SourceCase routes that load to NativeFld32Fixture before the base backend.
        pp::ParentNumeric numeric(child.numeric);
        fc::CandidateFeedbackNativeOrigins origins{};
        origins.kind3_prescreen.pow_result_store = pp::parent_origin(0x414794EE, 0x15D);
        origins.kind2_prescreen.pow_result_store = pp::parent_origin(0x414794EE, 0x15D);
        origins.kind3_result_store = pp::parent_origin(0x414AB630, 0x15C);
        origins.kind2_result_store = pp::parent_origin(0x414AB65C, 0x11C);
        std::vector<pp::Entered> calls;
        std::vector<U> ancestors;
        pp::watch(power, c.cpu, calls);
        numeric.observe = [&](const pp::I& i, const View& v) {
            if (i.origin.evidence_instruction != 0x414794EE)
                return;
            pp::expect_raw(v, 0x8000000000000000ULL, 0x3FFC);
            pp::check_origin(i, 0x414794EE, 0x15D, c.cpu.reg(R::Ebp).read() - 0x30);
            ancestors.push_back(U(pp::load(c.cpu, c.cpu.reg(R::Ebp).read() + 4, 4)));
        };
        QueryBinding binding;
        Query query(c, static_cast<Algorithms&>(prior.common.reader_effects), 1);
        const auto call = c.cpu.begin_call(0x41400000, 5);
        fc::prepare_candidate_feedback_with_abi_baseline_ordinary(
            call, c.cpu, c.fp, c.flags, c.common, query, prior.common.data, prior.common.crt,
            prior.common.property_effects, query, chain.cache, binding, numeric, math.components,
            power.components, origins);
        pp::require(std::count_if(child.numeric.requests.begin(), child.numeric.requests.end(),
                                  [](const pp::I& i) {
                                      return i.opcode == pp::Op::Fld32 &&
                                             i.origin.evidence_instruction == 0x41479522;
                                  }) == 2,
                    "both prescreens reload the direct result from the caller frame");
        pp::require(calls.size() == 2 && ancestors == std::vector<U>{0x414AB630, 0x414AB65C},
                    "both actual Feedback prescreens forward same required power source");
        for (const auto& entered : calls)
            pp::require(entered.x == 0x3FE0000000000000ULL && entered.y == 0x4008000000000000ULL,
                        "nested prescreens retain physical .5 and3 doubles");
        pp::require(c.m.peek(candidate + 0xDC) == 0 && c.m.peek(Case::entry + 0x4C) == 999 &&
                        c.cpu.reg(R::Esp).read() == c.q + 4,
                    "query-qualified skip keeps cache untouched after both real prescreens");
        return false;
    });
    // A missing late child origin must preserve outer cache/result publications.
    connected_update_using([&](Case& c, update_source_native_fixture::SourceCase& child,
                               fc::CandidateFeedbackCachePolicyNativeComponents& prior) {
        power.numeric.observe = {};
        math.effects.current = &c;
        Chain chain(prior);
        native_fmod_join_fixture::seed(c.m);
        power.seed(c.m);
        child.on_engine_return = [&](const Entry& e, Phase&, FpPhase&) {
            c.store(e, update_source_native_fixture::SourceCase::scalar_data + 0xF0, 0);
        };
        c.m.put(0x4205A554, bits(1));
        c.m.put(0x4206DB50, 0x3B03126F);
        for (U n = 0; n < 4; ++n) {
            c.m.put(0x4206CE60 + n * 4, 0xBF000000);
            c.m.put(0x4206CE70 + n * 4, 0xC0400000);
            c.m.put(0x4206CE80 + n * 4, 0x00800000);
            c.m.put(0x4205A540 + n * 4, 0x7FFFFFFF);
        }
        power.origins.missing = 0x420509C4;
        pp::rejected(
            [&] {
                fc::read_target_feedback_cached_with_abi_baseline_ordinary(
                    c.parent, c.cpu, c.fp, c.flags, chain.cache, math.components, power.components);
            },
            "nested power metadata failure escapes all recovered callers");
        pp::require(chain.numeric.stores.empty() && c.m.peek(Case::entry + 0x4C) == 999 &&
                        c.m.peek(Case::entry + 0x8C) == 0,
                    "failed nested power cannot narrow or stamp unfinished cache");
        power.origins.missing.reset();
        return false;
    });
}
}

std::size_t run_outer_power_joins() {
    const auto a = pp::checks, b = update_native_fixture::checks;
    power_outer_join::cases();
    return pp::checks - a + update_native_fixture::checks - b;
}
