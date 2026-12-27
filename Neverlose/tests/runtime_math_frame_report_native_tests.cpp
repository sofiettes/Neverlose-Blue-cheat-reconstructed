#include "fc/runtime_math_frame_report_native.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

namespace fc {
void report_runtime_math_frame_42027506_observed(const CandidateNativeCallBoundary&,
                                                 CandidateNativeAbiState&, CandidateNativeFpState&,
                                                 CandidateNativeConditionState&,
                                                 RuntimeMathFrameReportNativeUnresolvedCallBindings&);
}

// Software virtual-ABI fixtures. The remaining reporter is an explicit named
// phase packet, never executed as a host pointer or complete reporter oracle.
namespace frame_test {
using namespace fc;
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using F = CandidateNativeFpField;
using K = CandidateNativeFpFieldKey;
using B = CandidateNativeFpBytes;
using Context = CandidateNativeMathReporterContext;
constexpr U Call = 0x4202751Fu, Add = 0x42027524u, Pop = 0x42027527u, Ret = 0x42027528u, All = 0x8D5u;
constexpr K cw{F::X87ControlWord, 0}, sw{F::X87StatusWord, 0};
constexpr std::array<U, 6> Formals{0x11223344u, 0x55667788u, 0x90ABCDEFu,
                                   0x13579BDFu, 0x2468ACE0u, 0xF0E1D2C3u};
constexpr std::array<U, 14> Original{0x42027506u, 0x42027508u, 0x42027509u, 0x4202750Bu, 0x4202750Du,
                                     0x42027510u, 0x42027513u, 0x42027516u, 0x42027519u, 0x4202751Cu,
                                     Call,        Add,         Pop,         Ret};
std::size_t checks{};
const char* stage = "initial";
bool constructed = false;
std::array<std::size_t, 2> normal_modes{}, constructed_modes{};
std::set<U> normal_rows, constructed_rows, normal_calls;
std::set<std::pair<U, U>> normal_edges, constructed_edges;
std::function<void(U)> active_trace;

void check(bool yes, const char* why) {
    ++checks;
    if (!yes)
        throw std::runtime_error(why);
}

template <class Fn> void rejected(Fn&& fn, const char* why) {
    bool hit = false;
    try {
        fn();
    } catch (const UnsupportedCandidateNativeAbiPath&) {
        hit = true;
    }
    check(hit, why);
}

struct Stop final : std::exception {
    const char* what() const noexcept override { return "declared instruction-boundary stop"; }
};

B bits(U value, U width = 4) {
    B b{};
    b.size = std::uint8_t(width);
    for (U n = 0; n < width; ++n)
        b.bytes[n] = std::uint8_t(value >> (8u * n));
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

U number(const B& b) {
    U v = 0;
    for (U n = 0; n < b.size && n < 4; ++n)
        v |= U(b.bytes[n]) << (8u * n);
    return v;
}

struct Event {
    U site, at, count;
    bool write;
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{}, prefix{};
    std::optional<U> failed_site, short_site, long_site;
    std::function<void(U, U)> before_read, after_write;

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked wrapper alias");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        events.push_back({site, at, count, false});
        auto action = before_read;
        if (action)
            action(at, count);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing current wrapper byte");
            buffer.push_back(cells.at(at + n));
        }
        if (short_site == site && !buffer.empty())
            buffer.pop_back();
        if (long_site == site)
            buffer.push_back(0xCC);
        return buffer;
    }

    void write_bytes(U at, std::span<const std::uint8_t> value) override {
        events.push_back({site, at, U(value.size()), true});
        for (U n = 0; n < value.size(); ++n) {
            if (failed_site == site && n == prefix)
                throw UnsupportedCandidateNativeAbiPath("authored partial wrapper store");
            cells[at + n] = value[n];
        }
        auto action = after_write;
        if (action)
            action(at, U(value.size()));
    }

    void put(U at, U value) {
        for (U n = 0; n < 4; ++n)
            cells[at + n] = std::uint8_t(value >> (8u * n));
    }

    U peek(U at) const {
        U v = 0;
        for (U n = 0; n < 4; ++n)
            v |= U(cells.at(at + n)) << (8u * n);
        return v;
    }

    void erase(U at) {
        for (U n = 0; n < 4; ++n)
            cells.erase(at + n);
    }

    U allocate_41da7b7c(U) override { throw UnsupportedCandidateNativeAbiPath("unused allocator"); }

    void copy_4200c9a0(U, U, U) override { throw UnsupportedCandidateNativeAbiPath("unused copy"); }

    void dispose_41da7be5(U, U) override { throw UnsupportedCandidateNativeAbiPath("unused disposal"); }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("unused aligned disposal");
    }
};

struct Phase {
    CandidateNativeCallPhase identity{};
    std::map<R, U> gp;
    std::map<U, std::uint8_t> stack;
};

struct Inputs final : CandidateNativeAbiInputs, CandidateNativeFpInputs {
    std::map<W, Phase> phases;
    std::vector<std::pair<CandidateNativeCallPhase, R>> gp_queries;

    struct StackRead {
        CandidateNativeCallPhase phase;
        U at, count;
    };

    std::vector<StackRead> stack_queries;
    std::vector<std::uint8_t> buffer;
    U fp_queries{}, fs_queries{};
    bool short_stack = false, long_stack = false;
    std::function<void(CandidateNativeCallPhase, R)> on_gp;

    Phase& phase(CandidateNativeCallPhase id) {
        if (!phases.contains(id.ordinal) || phases.at(id.ordinal).identity != id)
            throw UnsupportedCandidateNativeAbiPath("unavailable exact returned phase");
        return phases.at(id.ordinal);
    }

    U register_after_call(CandidateNativeCallPhase id, R reg) override {
        gp_queries.push_back({id, reg});
        auto action = on_gp;
        if (action)
            action(id, reg);
        const auto& p = phase(id);
        if (!p.gp.contains(reg))
            throw UnsupportedCandidateNativeAbiPath("unavailable actual returned register");
        return p.gp.at(reg);
    }

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase id, U at,
                                                         U count) override {
        stack_queries.push_back({id, at, count});
        const auto& p = phase(id);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!p.stack.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("unavailable actual returned stack byte");
            buffer.push_back(p.stack.at(at + n));
        }
        if (short_stack && !buffer.empty())
            buffer.pop_back();
        if (long_stack)
            buffer.push_back(0xCC);
        return buffer;
    }

    U exception_chain_head_at_entry() override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unused FS0");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unused returned FS0");
    }

    std::span<const std::uint8_t> bytes_at_entry(K, U, U) override {
        ++fp_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable unused entry FP data");
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase, K, U, U) override {
        ++fp_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable unused returned FP data");
    }
};
struct Case;

struct Lower final : RuntimeMathFrameReportNativeUnresolvedCallBindings {
    Case& owner;

    explicit Lower(Case& value) : owner(value) {}

    void unresolved_direct_call(RuntimeMathFrameReportNativeEvidenceCallee, const Context&) override;
};

struct Case {
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState flags;
    CandidateNativeDeferredWord unavailable;
    Lower lower;
    U pre, S, bp, returned_sp, after_add, expected_flags, returned_bp = 0x0BADC0DEu, lower_calls{},
                                                          last_pc{};
    std::optional<U> previous_pc;
    CandidateNativeCallBoundary call{}, lower_call{};
    bool omit_esp = false, omit_bp = false, omit_ret = false, wrong_ret = false, throw_lower = false,
         leave_pending = false;
    std::unique_ptr<CandidateNativeOpaqueFpCall> pending;
    std::function<void(U)> on_row;
    std::function<void(const Context&)> on_lower;

    explicit Case(U residue = 0, U flags_value = 0x10u, bool narrow = false)
        : cpu(memory,
              narrow ? CandidateNativeStackBounds{0xE0000, 0x120000, "authored narrow wrapper envelope"}
                     : CandidateNativeStackBounds{0, W{1} << 32,
                                                  "explicit complete virtual32 stack domain"},
              inputs, 27506),
          fp(inputs, 27506), flags(27506), unavailable(cpu.reg(R::Edi)), lower(*this),
          pre(0x100000u + residue), S(pre - 4u), bp(pre - 8u), returned_sp(pre - 36u),
          after_add(pre - 8u), expected_flags(flags_value) {
        cpu.define_register(R::Esp, pre);
        cpu.define_register(R::Ebp, 0xABC12345u);
        flags.apply({All, 0x895u, 0});
        for (U n = 0; n < 6; ++n)
            memory.put(pre + 4u * n, Formals[n]);
        for (U at = pre - 64u; at < pre; ++at)
            memory.cells[at] = 0xA5;
    }

    void returned(U sp, U sum, U all_flags) {
        returned_sp = sp;
        after_add = sum;
        expected_flags = all_flags;
    }

    void enter() {
        call = cpu.begin_call(0x420514E5u, 5);
        memory.events.clear();
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        previous_pc.reset();
        active_trace = [&](U pc) {
            last_pc = memory.site = pc;
            if (previous_pc)
                (constructed ? constructed_edges : normal_edges).insert({*previous_pc, pc});
            previous_pc = pc;
            if (!constructed && pc == Call)
                normal_calls.insert(pc);
            if (on_row)
                on_row(pc);
        };
        try {
            if (observed)
                report_runtime_math_frame_42027506_observed(call, cpu, fp, flags, lower);
            else
                report_runtime_math_frame_42027506_ordinary(call, cpu, fp, flags, lower);
        } catch (...) {
            active_trace = {};
            throw;
        }
        active_trace = {};
    }

    void normal() {
        check(lower_calls == 1, "exactly one named unresolved reporter call");
        check(cpu.reg(R::Esp).read() == after_add + 8u && cpu.reg(R::Ebp).read() == returned_bp,
              "ADD/POP/RET use actual returned stack and current saved BP");
        check(flags.read(All) == expected_flags, "literal full ADD1C conditions survive POP and RET");
        check(inputs.fp_queries == 0 && inputs.fs_queries == 0,
              "no FP, numerical, ENV or FS0 input is acquired");
        const auto gp =
            std::count_if(inputs.gp_queries.begin(), inputs.gp_queries.end(), [&](const auto& q) {
                return q.first == lower_call.phase && q.second == R::Esp;
            });
        check(gp == 1, "only one actual returned ESP acquisition is needed by ADD");
        check(std::all_of(
                  inputs.gp_queries.begin(), inputs.gp_queries.end(),
                  [&](const auto& q) { return q.first != lower_call.phase || q.second == R::Esp; }),
              "unused returned GP fields are never guessed or queried");
        std::vector<Inputs::StackRead> lower_reads;
        for (const auto& q : inputs.stack_queries)
            if (q.phase == lower_call.phase)
                lower_reads.push_back(q);
        check(lower_reads.size() == 2 && lower_reads[0].at == after_add && lower_reads[0].count == 4 &&
                  lower_reads[1].at == after_add + 4u && lower_reads[1].count == 4,
              "current POP/RET words come from the exact lower-call phase in order");
    }
};

void Lower::unresolved_direct_call(RuntimeMathFrameReportNativeEvidenceCallee target,
                                   const Context& actual) {
    auto& c = owner;
    ++c.lower_calls;
    c.lower_call = actual.native.call;
    check(target == RuntimeMathFrameReportNativeEvidenceCallee::Direct420275c9,
          "typed boundary identifies only the real275C9 child");
    check(actual.native.call.instruction == Call && actual.native.call.return_eip == Add &&
              actual.native.call.pre_call_esp == c.pre - 36u &&
              actual.native.call.entry_esp == c.pre - 40u,
          "actual CALL5 owns the original continuation and captured physical stack");
    check(actual.native.call.phase.invocation == c.call.phase.invocation &&
              actual.native.call.phase.ordinal == c.call.phase.ordinal + 1u,
          "child has one unique issued phase nested under this wrapper");
    check(actual.entry_gp.read_register(R::Esp) == c.pre - 40u &&
              actual.entry_gp.read_register(R::Ebp) == c.bp,
          "joint entry snapshots contain the actual child frame registers");
    for (U n = 0; n < 7; ++n) {
        const auto data =
            actual.native.storage.read_bytes(actual.native.call.entry_esp + 4u + 4u * n, 4);
        check(data.size() == 4, "physical child formal has DWORD width");
        U value = 0;
        for (U k = 0; k < 4; ++k)
            value |= U(data[k]) << (8u * k);
        check(value == (n < 6 ? Formals[n] : 0u),
              "all six incoming DWORDs and seventh literal zero retain exact child argument order");
    }
    check(c.memory.peek(actual.native.call.entry_esp) == Add,
          "CALL return word was checked-published before the binding sees the entry");
    if (c.on_lower)
        c.on_lower(actual);
    if (c.throw_lower) {
        const auto prefix = bits(0x39A7u, 2);
        actual.native.storage.write_bytes(0x600000u, bytes(prefix));
        throw UnsupportedCandidateNativeAbiPath("authored lower reporter failure");
    }
    if (c.leave_pending) {
        c.cpu.define_register(R::Esp, 0x700000u);
        const auto nested = c.cpu.begin_call(0x65002750u, 5);
        c.pending = std::make_unique<CandidateNativeOpaqueFpCall>(nested, c.cpu, c.fp, c.flags);
    }
    Phase packet{};
    packet.identity = actual.native.call.phase;
    if (!c.omit_esp)
        packet.gp[R::Esp] = c.returned_sp;
    auto word = [&](U at, U value) {
        for (U n = 0; n < 4; ++n)
            packet.stack[at + n] = std::uint8_t(value >> (8u * n));
    };
    if (!c.omit_bp)
        word(c.after_add, c.returned_bp);
    if (!c.omit_ret)
        word(c.after_add + 4u, c.wrong_ret ? 0xBAD0BAD0u : c.call.return_eip);
    c.inputs.phases.emplace(packet.identity.ordinal, std::move(packet));
}

void trace(U pc, CandidateNativeAbiState&, CandidateNativeFpState&, CandidateNativeConditionState&) {
    (constructed ? constructed_rows : normal_rows).insert(pc);
    if (active_trace)
        active_trace(pc);
}

void anchors() {
    constexpr std::array<U, 16> add_flags{0x10u, 0x14u, 0x14u, 0x10u, 0x04u, 0x00u, 0x00u, 0x04u,
                                          0x14u, 0x10u, 0x10u, 0x14u, 0x10u, 0x14u, 0x14u, 0x10u};
    for (U residue = 0; residue < 16; ++residue)
        for (bool observed : {false, true}) {
            Case c(residue, add_flags[residue]);
            c.enter();
            c.run(observed);
            c.normal();
            for (R reg : {R::Ebx, R::Esi, R::Edi, R::Eax, R::Ecx, R::Edx})
                rejected(
                    [&] { (void)c.cpu.reg(reg).read(); },
                    "unprovided unused returned GP data stays tied to the lower phase rather than entry values");
        }

    struct Returned {
        U sp, sum, flags;
    };

    for (Returned a : std::array<Returned, 8>{{{0u, 0x1Cu, 0u},
                                               {4u, 0x20u, 0x10u},
                                               {0xFFFFFFE4u, 0u, 0x55u},
                                               {0xFFFFFFF4u, 0x10u, 0x11u},
                                               {0x7FFFFFF0u, 0x8000000Cu, 0x884u},
                                               {0x80000000u, 0x8000001Cu, 0x80u},
                                               {0xFFFFFFE0u, 0xFFFFFFFCu, 0x84u},
                                               {0xFFFFFFFFu, 0x1Bu, 0x15u}}})
        for (bool observed : {false, true}) {
            Case c;
            c.returned(a.sp, a.sum, a.flags);
            c.enter();
            c.run(observed);
            c.normal();
        }
    {
        Case c;
        const auto initial = bits(0x037Fu, 2);
        c.fp.write_field(cw, 0, bytes(initial));
        const auto retained = c.fp.snapshot_view();
        c.enter();
        c.run(false);
        c.normal();
        check(number(retained->read_field(cw, 0, 2)) == 0x037Fu,
              "retained before-view remains the captured original field");
        rejected([&] { (void)c.fp.read_field(cw, 0, 2); },
                 "actual lower return does not fabricate preserved FP control from the entry");
    }
}

void captured_operands() {
    constructed = true;
    {
        Case c;
        c.on_row = [&](U pc) {
            if (pc == 0x42027510u)
                throw Stop{};
        };
        bool mutated = false;
        c.memory.before_read = [&](U at, U count) {
            if (c.memory.site == 0x4202750Du) {
                check(at == c.pre + 20u && count == 4,
                      "highest incoming formal uses its entry-captured BP address");
                mutated = true;
                c.cpu.define_register(R::Esp, 0x110000u);
                c.cpu.define_register(R::Ebp, 0x110100u);
            }
        };
        c.enter();
        bool stopped = false;
        try {
            c.run(true);
        } catch (const Stop&) {
            stopped = true;
        }
        check(stopped && mutated && c.lower_calls == 0,
              "isolated current-operand construction stops before the next instruction");
        check(c.cpu.reg(R::Esp).read() == c.pre - 16u && c.memory.peek(c.pre - 16u) == Formals[5],
              "memory PUSH uses its captured stack despite source-input callbacks");
        check(c.cpu.reg(R::Ebp).read() == 0x110100u,
              "PUSH does not roll back an unrelated explicit BP mutation");
    }
    for (R reg : {R::Ebp, R::Esp}) {
        Case c;
        const auto previous = c.cpu.begin_call(0x65002740u, 5);
        c.cpu.complete_opaque_call(previous);
        const CandidateNativeDeferredWord retained(c.cpu.reg(reg));
        Phase prior{};
        prior.identity = previous.phase;
        prior.gp[reg] = reg == R::Ebp ? 0xABC12345u : c.pre - 36u;
        for (U n = 0; n < 6; ++n)
            for (U k = 0; k < 4; ++k)
                prior.stack[c.pre + 4u * n + k] = std::uint8_t(Formals[n] >> (8u * k));
        c.inputs.phases.emplace(prior.identity.ordinal, std::move(prior));
        c.cpu.define_register(R::Esp, c.pre);
        c.cpu.define_register(R::Ebp, 0xABC12345u);
        c.inputs.on_gp = [&](CandidateNativeCallPhase phase, R actual) {
            if (phase == previous.phase) {
                check(actual == reg, "only the declared retained operand is acquired");
                c.cpu.define_register(R::Esp, 0x110000u);
            }
        };
        c.on_row = [&](U pc) {
            if (pc == (reg == R::Ebp ? 0x42027508u : Call))
                c.cpu.reg(reg) = retained;
        };
        c.enter();
        c.run(true);
        c.normal();
        check(c.memory.peek(c.pre - 40u) == Add,
              "captured PUSH/CALL operands retain the actual original child return slot");
        std::vector<Inputs::StackRead> prior_reads;
        for (const auto& q : c.inputs.stack_queries)
            if (q.phase == previous.phase)
                prior_reads.push_back(q);
        check(
            prior_reads.size() == 6,
            "six current incoming formals are acquired from the explicitly declared prior return phase");
        for (U n = 0; n < 6; ++n)
            check(prior_reads[n].at == c.pre + 20u - 4u * n && prior_reads[n].count == 4,
                  "prior-phase input words retain actual descending source PUSH order");
    }
    {
        Case c;
        c.memory.after_write = [&](U, U) {
            if (c.memory.site == Call)
                c.cpu.define_register(R::Esp, 0x110000u);
        };
        c.enter();
        c.run(true);
        c.normal();
    }
    constructed = false;
}

void source_guards() {
    constructed = true;

    struct Missing {
        U argument, pc, sp_delta;
    };

    for (Missing a : std::array<Missing, 6>{{{5, 0x4202750Du, 12},
                                             {4, 0x42027510u, 16},
                                             {3, 0x42027513u, 20},
                                             {2, 0x42027516u, 24},
                                             {1, 0x42027519u, 28},
                                             {0, 0x4202751Cu, 32}}}) {
        Case c;
        c.memory.erase(c.pre + 4u * a.argument);
        c.enter();
        rejected([&] { c.run(true); }, "each incoming formal is required at its actual reached PUSH");
        check(c.last_pc == a.pc && c.cpu.reg(R::Esp).read() == c.pre - a.sp_delta && c.lower_calls == 0,
              "missing formal preserves exactly the completed earlier pushes");
    }
    for (bool longer : {false, true}) {
        Case c;
        if (longer)
            c.memory.long_site = 0x42027516u;
        else
            c.memory.short_site = 0x42027516u;
        c.enter();
        rejected([&] { c.run(true); }, "incoming DWORD requires exact current4byte backing");
        check(c.last_pc == 0x42027516u && c.cpu.reg(R::Esp).read() == c.pre - 24u && c.lower_calls == 0,
              "bad current input extent cannot publish its PUSH");
    }

    struct Write {
        U pc, delta, value;
    };

    constexpr std::array<Write, 9> writes{{{0x42027508u, 8, 0xABC12345u},
                                           {0x4202750Bu, 12, 0u},
                                           {0x4202750Du, 16, Formals[5]},
                                           {0x42027510u, 20, Formals[4]},
                                           {0x42027513u, 24, Formals[3]},
                                           {0x42027516u, 28, Formals[2]},
                                           {0x42027519u, 32, Formals[1]},
                                           {0x4202751Cu, 36, Formals[0]},
                                           {Call, 40, Add}}};
    for (Write a : writes)
        for (U prefix = 0; prefix < 4; ++prefix) {
            Case c;
            c.memory.failed_site = a.pc;
            c.memory.prefix = prefix;
            c.enter();
            rejected([&] { c.run(true); },
                     "checked PUSH/CALL publication failure cannot proceed into the lower reporter");
            check(c.last_pc == a.pc && c.lower_calls == 0 &&
                      c.cpu.reg(R::Esp).read() == c.pre - a.delta + 4u,
                  "incomplete DWORD publication leaves pre-instruction ESP");
            for (U n = 0; n < 4; ++n)
                check(c.memory.cells.at(c.pre - a.delta + n) ==
                          (n < prefix ? std::uint8_t(a.value >> (8u * n)) : std::uint8_t{0xA5}),
                      "checked write retains the exact completed prefix and untouched suffix");
            check(c.inputs.fp_queries == 0 && c.inputs.gp_queries.empty(),
                  "pre-call source failure needs no returned FP or GP phase");
        }
    {
        Case c;
        c.cpu.reg(R::Ebp) = c.unavailable;
        c.enter();
        rejected([&] { c.run(true); }, "saved BP is a real required source operand");
        check(c.memory.events.empty() && c.lower_calls == 0,
              "missing saved BP precedes any helper store");
    }
    {
        Case c;
        c.enter();
        c.cpu.define_register(R::Esp, c.call.entry_esp + 4u);
        rejected([&] { c.run(false); }, "wrong entry ESP rejects before source execution");
        check(c.memory.events.empty() && c.lower_calls == 0, "bad entry makes no source effects");
    }
    {
        Case c;
        c.enter();
        c.call.phase.invocation ^= 1u;
        rejected([&] { c.run(false); },
                 "foreign wrapper CALL identity rejects before source execution");
        check(c.memory.events.empty() && c.lower_calls == 0, "foreign entry makes no source effects");
    }
    constructed = false;
}

void returned_guards() {
    constructed = true;
    {
        Case c;
        c.omit_esp = true;
        c.enter();
        rejected([&] { c.run(true); },
                 "normal lower return requires its own current ESP, not a cdecl fallback");
        check(c.last_pc == Add && c.inputs.stack_queries.empty(),
              "unavailable returned ESP stops before POP/RET");
    }
    {
        Case c;
        c.omit_bp = true;
        c.enter();
        rejected([&] { c.run(true); }, "POP requires its actual returned current stack word");
        check(c.last_pc == Pop && c.cpu.reg(R::Esp).read() == c.after_add &&
                  c.flags.read(All) == c.expected_flags,
              "failed POP retains completed ADD and full literal flags");
    }
    for (bool bad_value : {false, true}) {
        Case c;
        if (bad_value)
            c.wrong_ret = true;
        else
            c.omit_ret = true;
        c.enter();
        rejected([&] { c.run(true); }, "RET requires actual current returned continuation bytes");
        check(c.last_pc == Ret && c.cpu.reg(R::Esp).read() == c.after_add + 4u &&
                  c.cpu.reg(R::Ebp).read() == c.returned_bp,
              "failed RET retains completed current POP and stack position");
        check(c.flags.read(All) == c.expected_flags, "RET failure does not alter ADD conditions");
    }
    for (bool longer : {false, true}) {
        Case c;
        if (longer)
            c.inputs.long_stack = true;
        else
            c.inputs.short_stack = true;
        c.enter();
        rejected([&] { c.run(true); },
                 "post-call POP consumes one exact DWORD, not a partial or oversized packet");
        check(c.last_pc == Pop && c.cpu.reg(R::Esp).read() == c.after_add,
              "bad returned byte extent preserves completed ADD");
    }
    {
        Case c(0, 0x10u, true);
        c.returned(0x200000u, 0x20001Cu, 0u);
        c.enter();
        rejected([&] { c.run(true); },
                 "current returned POP must remain within the explicitly supplied SS proof");
        check(c.last_pc == Pop && c.inputs.stack_queries.empty() && c.flags.read(All) == 0,
              "SS envelope rejects before acquiring backing bytes while retaining ADD");
    }
    for (bool pending : {false, true}) {
        Case c;
        const auto known = bits(0x37Fu, 2);
        c.fp.write_field(cw, 0, bytes(known));
        c.throw_lower = !pending;
        c.leave_pending = pending;
        c.enter();
        rejected([&] { c.run(true); },
                 "lower throw or unclosed nested phase cannot invent normal returned data");
        check(c.last_pc == Call && c.lower_calls == 1, "coordinated failure stops before ADD/POP/RET");
        const auto old_queries = c.inputs.gp_queries.size();
        rejected([&] { (void)c.cpu.reg(R::Esp).read(); },
                 "uncertain lower failure poisons current ABI");
        rejected([&] { (void)c.fp.read_field(cw, 0, 2); },
                 "uncertain lower failure poisons known FP data");
        rejected([&] { (void)c.flags.read(0); }, "uncertain lower failure poisons condition owner");
        check(c.inputs.gp_queries.size() == old_queries && c.inputs.fp_queries == 0,
              "poisoned owner does not acquire replacement data");
        if (!pending)
            check(c.memory.cells.at(0x600000u) == 0xA7u && c.memory.cells.at(0x600001u) == 0x39u,
                  "lower-call backing effects survive coordinated failure");
        c.pending.reset();
    }
    constructed = false;
}

void coverage() {
    const std::set<U> expected(Original.begin(), Original.end());
    std::set<std::pair<U, U>> edges;
    for (U n = 1; n < Original.size(); ++n)
        edges.insert({Original[n - 1], Original[n]});
    check(normal_rows == expected, "normal observations equal all14 declared original rows");
    check(normal_edges == edges && edges.size() == 13,
          "normal conditional-return observations equal all13 declared local edges");
    check(normal_calls == std::set<U>{Call},
          "normal observations contain the sole original CALL5 site");
    for (U pc : constructed_rows)
        check(expected.contains(pc), "constructed guards add no original row");
    for (auto edge : constructed_edges)
        check(edges.contains(edge), "constructed guards add no original local edge");
}
} // namespace frame_test

int main() {
    using namespace frame_test;
    try {
        stage = "literal frames and ADD conditions";
        anchors();
        stage = "captured operands";
        captured_operands();
        stage = "source input/publication guards";
        source_guards();
        stage = "actual returned phase guards";
        returned_guards();
        stage = "exact original coverage";
        coverage();
        std::cout << "Frame reporter wrapper: " << checks << " checks; normal invocations "
                  << normal_modes[0] + normal_modes[1] << " (ordinary " << normal_modes[0]
                  << ", observed " << normal_modes[1] << "); constructed attempts "
                  << constructed_modes[0] + constructed_modes[1] << " (ordinary "
                  << constructed_modes[0] << ", observed " << constructed_modes[1]
                  << "); original rows " << normal_rows.size() << "; edges " << normal_edges.size()
                  << "; native execution0\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Frame wrapper " << stage << " after " << checks << ": " << error.what() << '\n';
        return 1;
    }
}
