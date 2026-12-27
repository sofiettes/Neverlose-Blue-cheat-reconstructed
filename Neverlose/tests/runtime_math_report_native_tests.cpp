#include "fc/runtime_math_report_native.hpp"
#include "native_fmod_x87_fixture.hpp"
#include "native_report_x87_fixture.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include "runtime_math_report_original_rows.hpp"

namespace fc {
void report_runtime_math_42051423_observed(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                                           CandidateNativeFpState&, CandidateNativeConditionState&,
                                           RuntimeMathReportNativeComponents&);
}

namespace report_test {
using namespace fc;
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using F = CandidateNativeFpField;
using K = CandidateNativeFpFieldKey;
using B = CandidateNativeFpBytes;
using I = CandidateNativeFpInstruction;
using E = CandidateNativeFpInstructionEffects;
using O = CandidateNativeFpOpcode;
using Context = CandidateNativeMathReporterContext;
constexpr K cw{F::X87ControlWord, 0}, sw{F::X87StatusWord, 0}, tw{F::X87TagWord, 0};
constexpr U Cookie = 0x42262700u, Encoded = 0x42528B00u, Checker = 0x42529000u;
constexpr U Handler = 0x73000000u, CheckerTarget = 0x7300F000u, All = 0x8D5u;
std::size_t checks{}, normal_cases{}, constructed_cases{}, numerical_arms{};
const char* stage = "initial";
bool constructed = false;
std::set<U> normal_rows, constructed_rows, call_sites, normal_call_sites;
std::array<std::size_t, 2> normal_modes{}, constructed_modes{};
std::function<void(U)> active_trace;

void check(bool value, const char* why) {
    ++checks;
    if (!value)
        throw std::runtime_error(why);
}

template <class Fn> void rejected(Fn fn, const char* why) {
    bool hit = false;
    try {
        fn();
    } catch (const UnsupportedCandidateNativeAbiPath&) {
        hit = true;
    }
    check(hit, why);
}

B bits(W value, U count = 4) {
    B b{};
    b.size = std::uint8_t(count);
    for (U n = 0; n < count; ++n)
        b.bytes[n] = n < 8 ? std::uint8_t(value >> (n * 8)) : std::uint8_t{0};
    return b;
}

W number(const B& b) {
    W value = 0;
    for (U n = 0; n < b.size && n < 8; ++n)
        value |= W(b.bytes[n]) << (n * 8);
    return value;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

struct Flags {
    U known{}, value{};
    bool operator==(const Flags&) const = default;
};

Flags flag_bits(CandidateNativeConditionState& flags) {
    Flags out{};
    for (U bit : {1u, 4u, 0x10u, 0x40u, 0x80u, 0x800u})
        try {
            out.value |= flags.read(bit);
            out.known |= bit;
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
    return out;
}

struct Event {
    U site, at, count;
    bool write;
    std::vector<std::uint8_t> value;
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{};
    std::optional<U> failed_site, short_site;
    U prefix{};
    std::function<void(U, U)> before_read, after_write;

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked mutable binding");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        auto action = before_read;
        if (action)
            action(at, count);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("unavailable literal memory byte");
            buffer.push_back(cells.at(at + n));
        }
        events.push_back({site, at, count, false, buffer});
        return {buffer.data(), short_site == site && count ? count - 1 : count};
    }

    void write_bytes(U at, std::span<const std::uint8_t> value) override {
        events.push_back({site, at, U(value.size()), true, {value.begin(), value.end()}});
        for (U n = 0; n < value.size(); ++n) {
            if (failed_site == site && n == prefix)
                throw UnsupportedCandidateNativeAbiPath("authored checked publication failure");
            cells[at + n] = value[n];
        }
        auto action = after_write;
        if (action)
            action(at, U(value.size()));
    }

    void put(U at, W value, U count = 4) {
        const auto b = bits(value, count);
        for (U n = 0; n < count; ++n)
            cells[at + n] = b.bytes[n];
    }

    W peek(U at, U count = 4) const {
        W value = 0;
        for (U n = 0; n < count; ++n)
            value |= W(cells.at(at + n)) << (n * 8);
        return value;
    }

    U allocate_41da7b7c(U) override {
        throw UnsupportedCandidateNativeAbiPath("no allocation primitive");
    }

    void copy_4200c9a0(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no copy primitive");
    }

    void dispose_41da7be5(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no disposal primitive");
    }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no aligned disposal primitive");
    }
};

struct Phase {
    CandidateNativeCallPhase identity{};
    std::array<U, 8> gp{};
    std::map<U, std::uint8_t> memory;
    U control_word = 0x37F;
};

struct Inputs final : CandidateNativeAbiInputs, CandidateNativeFpInputs {
    std::map<W, Phase> phases;
    std::vector<std::uint8_t> buffer;
    U gp_queries{}, stack_queries{}, fp_queries{}, fs_queries{};

    Phase& phase(CandidateNativeCallPhase p) {
        if (!phases.contains(p.ordinal) || phases.at(p.ordinal).identity != p)
            throw UnsupportedCandidateNativeAbiPath("missing exact authored phase");
        return phases.at(p.ordinal);
    }

    U register_after_call(CandidateNativeCallPhase p, R reg) override {
        ++gp_queries;
        return phase(p).gp[U(reg)];
    }

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase p, U at,
                                                         U count) override {
        ++stack_queries;
        const auto& cells = phase(p).memory;
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing authored returned stack byte");
            buffer.push_back(cells.at(at + n));
        }
        return buffer;
    }

    U exception_chain_head_at_entry() override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable FS0");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++fs_queries;
        throw UnsupportedCandidateNativeAbiPath("unavailable returned FS0");
    }

    std::span<const std::uint8_t> bytes_at_entry(K, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("unavailable unused FP input");
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase p, K key, U at,
                                                   U count) override {
        const auto& packet = phase(p);
        ++fp_queries;
        U value;
        if (key == cw)
            value = packet.control_word;
        else if (key == sw)
            value = 0;
        else if (key == tw)
            value = 0xFFFF;
        else
            throw UnsupportedCandidateNativeAbiPath("unused FP field outside literal returned packet");
        if (at + count > 2)
            throw UnsupportedCandidateNativeAbiPath("wrong returned FP extent");
        buffer.clear();
        for (U n = 0; n < count; ++n)
            buffer.push_back(std::uint8_t(value >> ((at + n) * 8)));
        return buffer;
    }
};

struct Origins final : RuntimeMathReportNativeOrigins,
                       RuntimeMathHandleNativeOrigins,
                       RuntimeMathErrorNativeOrigins {
    mutable std::vector<U> queries;
    std::optional<U> missing;

    CandidateNativeFpInstructionOrigin origin_for_x87_instruction(U site) const override {
        queries.push_back(site);
        if (missing == site)
            throw UnsupportedCandidateNativeAbiPath("missing reached computational mapping");
        U fop;
        if (site == 0x420514C1)
            fop = 0x546;
        else if (site == 0x420514CA || site == 0x420449C2)
            fop = 0x55D;
        else if (site == 0x420449C0)
            fop = 0x1EB;
        else
            throw std::runtime_error("unexpected computational origin outside this finite corpus");
        CandidateNativeFpInstructionOrigin o{};
        o.evidence_instruction = 0xBAD00000;
        o.memory_token = 0xBAD00004;
        o.virtual_instruction = 0x78000000 + (site & 0xFFFF) * 4;
        o.code_selector = std::uint16_t{0x33};
        o.x87_opcode = std::uint16_t(fop);
        if (site != 0x420449C0)
            o.data_selector = std::uint16_t(site == 0x420514C1 ? 0x2B : 0x53);
        return o;
    }
};

struct Numeric final : CandidateNativeFpInstructionBackend {
    NativeFmodX87Fixture fmod;
    NativeReportX87Fixture report;
    Memory& memory;
    std::vector<I> requests;
    std::function<void(const I&)> observe;

    explicit Numeric(Memory& memory) : memory(memory) {}

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
        requests.push_back(i);
        memory.site = i.origin.evidence_instruction;
        if (observe)
            observe(i);
        E effect{};
        if (i.opcode == O::Fldpi) {
            const U old = report.instructions;
            effect = report.prepare_instruction(i, before);
            if (report.instructions != old)
                check(report.last_host_restored, "individual PI fixture restores host FP state");
        } else {
            const U old = fmod.instructions;
            effect = fmod.prepare_instruction(i, before);
            if (fmod.instructions != old)
                check(fmod.last_host_restored, "individual fmod fixture restores host FP state");
        }
        return effect;
    }
};

struct Environment final : CandidateNativeEnvFpInstructionBackend {
    U requests{};

    CandidateNativeEnvFpEffects
    prepare_environment_instruction(const CandidateNativeEnvFpInstruction&,
                                    const CandidateNativeFpReadView&) override {
        ++requests;
        throw UnsupportedCandidateNativeAbiPath("unreached ENV instruction in bounded reporter corpus");
    }
};

struct ContextBindings final : RuntimeMathErrorContextComposedNativeUnresolvedCallBindings {
    U queries{};

    void unresolved_direct_call(U, const Context&) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no lower context outcome selected");
    }

    void unresolved_indirect_call(U, const Context&) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no lower context outcome selected");
    }
};
struct Case;

struct Frame final : RuntimeMathReportNativeUnresolvedCallBindings {
    Case& c;

    explicit Frame(Case& c) : c(c) {}

    void unresolved_call_42027506(const Context&) override;
};

struct Handlers final : RuntimeMathHandlerDispatchNativeBindings {
    Case& c;

    explicit Handlers(Case& c) : c(c) {}

    void call_42041d6c(U, const Context&) override;
    void call_42041d72(U, const Context&) override;
};

struct Config {
    U type = 6, selector = 24, residue = 0, old_cw = 0x40;
    bool enabled = false;
    U handler_result = 1;
};

struct Case {
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState flags;
    Origins origins;
    Numeric numeric;
    Environment env;
    RuntimeMathErrorNativeComponents error;
    RuntimeMathControlNativeComponents control;
    RuntimeMathHandleNativeComponents handle;
    Frame frame;
    Handlers handlers;
    ContextBindings lower;
    RuntimeMathErrorContextComposedSourceNativeComponents context;
    RuntimeMathReportNativeComponents components;
    Config config;
    U pre, S, Bp, packet = 0x220000, old_pointer = 0x230000, last_pc{}, frame_calls{}, checker_calls{},
                  handler_calls{};
    U expected_mask{}, frame_word = 0xA5A5A5A5, returned_cw = 0x27F, post_checker_handler = Handler;
    std::optional<U> expected_scratch;
    bool throw_frame = false;
    CandidateNativeCallBoundary call{};
    std::function<void(U)> on_row;
    std::function<void(const Context&)> frame_action, handler_action;
    std::vector<U> reached_calls;

    explicit Case(Config cfg = {})
        : cpu(memory, {0xE0000, 0x120000, "authored aligned reporter stack"}, inputs, 51423),
          fp(inputs, 51423), flags(51423), numeric(memory), error{numeric, origins, {}},
          control{env, numeric}, handle{numeric, origins, error, control}, frame(*this),
          handlers(*this), context{lower}, components{handle, origins, frame, handlers, context},
          config(cfg), pre(0x100000 + cfg.residue), S(pre - 4), Bp((pre - 16) & ~15u) {
        for (U at = pre - 1024; at < pre + 32; ++at)
            memory.cells[at] = 0xA5;
        for (U n = 0; n < 8; ++n)
            cpu.define_register(R(n), 0xABC00000u + n);
        cpu.define_register(R::Esp, pre);
        memory.put(pre, cfg.selector);
        memory.put(pre + 4, packet);
        memory.put(pre + 8, old_pointer);
        memory.put(old_pointer, 0xBEEF0000u | cfg.old_cw);
        memory.put(packet, cfg.type);
        memory.put(packet + 4, 0x99887766);
        memory.put(packet + 8, 0x4000000000000000ULL, 8);
        memory.put(packet + 16, 0x4008000000000000ULL, 8);
        memory.put(packet + 24, 0x3FF0000000000000ULL, 8);
        memory.put(Cookie, 0x12345600);
        memory.put(Encoded, cfg.enabled ? 0x12345600 ^ Handler : 0x12345600);
        memory.put(Checker, CheckerTarget);
        auto a = bits(0x37F, 2);
        fp.write_field(cw, 0, bytes(a));
        a = bits(0, 2);
        fp.write_field(sw, 0, bytes(a));
        a = bits(0xFFFF, 2);
        fp.write_field(tw, 0, bytes(a));
        flags.apply({All, 0x895, 0});
        expected_mask = cfg.type == 1 || cfg.type == 5 ? 8u
                        : cfg.type == 2                ? 4u
                        : cfg.type == 3                ? 0x11u
                        : cfg.type == 4                ? 0x12u
                        : cfg.type == 8                ? 0x10u
                                                       : 0u;
    }

    ~Case() { numerical_arms += numeric.fmod.instructions + numeric.report.instructions; }

    void enter() {
        call = cpu.begin_call(0x4205094B, 5);
        memory.events.clear();
    }

    U word(const Context& c, U index) {
        const auto b = c.native.storage.read_bytes(c.native.call.entry_esp + 4 + index * 4, 4);
        check(b.size() == 4, "opaque phase formal is exactly DWORD");
        U value = 0;
        for (U n = 0; n < 4; ++n)
            value |= U(b[n]) << (n * 8);
        return value;
    }

    void phase(const Context& c, U result, std::optional<U> esi = {}, U phase_control = 0x37F) {
        Phase p{};
        p.identity = c.native.call.phase;
        for (U n = 0; n < 8; ++n)
            p.gp[n] = c.entry_gp.read_register(R(n));
        p.gp[U(R::Esp)] = c.native.call.pre_call_esp;
        p.gp[U(R::Eax)] = result;
        if (esi)
            p.gp[U(R::Esi)] = *esi;
        p.control_word = phase_control;
        p.memory = memory.cells;
        inputs.phases.emplace(p.identity.ordinal, std::move(p));
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        active_trace = [&](U pc) {
            last_pc = memory.site = pc;
            if (on_row)
                on_row(pc);
            for (U site : {0x4205149Au, 0x420514E5u, 0x420514F8u, 0x42051504u, 0x4205150Eu, 0x4205151Au,
                           0x42051527u})
                if (pc == site) {
                    reached_calls.push_back(site);
                    call_sites.insert(site);
                    if (!constructed)
                        normal_call_sites.insert(site);
                }
        };
        try {
            if (observed)
                report_runtime_math_42051423_observed(call, cpu, fp, flags, components);
            else
                report_runtime_math_42051423_ordinary(call, cpu, fp, flags, components);
        } catch (...) {
            active_trace = {};
            throw;
        }
        active_trace = {};
    }

    void normal() {
        check(cpu.reg(R::Esp).read() == pre,
              "parent plain RET restores original physical stack and leaves its three formals");
        for (R reg : {R::Ebx, R::Esi, R::Edi, R::Ebp})
            check(cpu.reg(reg).read() == 0xABC00000u + U(reg),
                  "actual saved nonvolatile cells restore all four original registers");
        check(flag_bits(flags) == Flags{All, 0x44},
              "actual cookie CMP/JNE/RET defines successful literal flags44");
        check(memory.peek(S) == call.return_eip && memory.peek(Bp + 4) == call.return_eip,
              "original and aligned copied return cells retain actual CALL continuation");
        check(memory.peek(pre) == config.selector && memory.peek(pre + 4) == packet &&
                  memory.peek(pre + 8) == old_pointer,
              "parent leaves physical caller-owned formals intact");
        check(memory.peek(old_pointer) == (0xBEEF0000u | config.old_cw),
              "incoming WORD pointer is read once and never overwritten by parent");
        check(lower.queries == 0 && inputs.fs_queries == 0 && env.requests == 0,
              "bounded paths never invent context/TLS/ENV acquisitions");
        check(checker_calls == handler_calls,
              "each selected user handler has one actual preceding checker call");
    }
};

void Frame::unresolved_call_42027506(const Context& actual) {
    ++this->c.frame_calls;
    check(actual.native.call.instruction == 0x420514E5 && actual.native.call.return_eip == 0x420514EA,
          "named unresolved phase has original CALL5 and exact continuation");
    check(this->c.word(actual, 0) == this->c.Bp - 0x80 &&
              this->c.word(actual, 1) == this->c.Bp - 0x84 &&
              this->c.word(actual, 2) == this->c.expected_mask,
          "physical packet, mutable CW pointer and literal type mask");
    check(this->c.word(actual, 3) == this->c.config.selector &&
              this->c.word(actual, 4) == this->c.packet + 8 &&
              this->c.word(actual, 5) == this->c.packet + 24,
          "current selector and actual independent argument/result pointers");
    const bool copy =
        this->c.config.selector == 16 || this->c.config.selector == 22 || this->c.config.selector == 29;
    check(this->c.memory.peek(this->c.Bp - 0x40) ==
              this->c.expected_scratch.value_or(copy ? 0xA5A5A5A3u : 0xA5A5A5A4u),
          "scratch RMW preserves genuine upper bits and applies literal selector masks");
    if (copy)
        check(this->c.memory.peek(this->c.Bp - 0x50, 8) == 0x4008000000000000ULL,
              "two actual parent FP instructions copy current arg2 into scratch");
    this->c.memory.put(this->c.Bp - 0x84, this->c.returned_cw);
    if (this->c.frame_action)
        this->c.frame_action(actual);
    if (this->c.throw_frame)
        throw UnsupportedCandidateNativeAbiPath("authored unresolved child failure");
    this->c.phase(actual, 0xA1B2C3D4);
}

void Handlers::call_42041d6c(U target, const Context& actual) {
    ++this->c.checker_calls;
    check(target == CheckerTarget && actual.native.call.instruction == 0x42041D6C,
          "actual dispatcher checker target and CALL site");
    check(this->c.word(actual, 0) == this->c.packet,
          "record pointer was already physically pushed before checker");
    const U declared_control = this->c.frame_calls ? this->c.returned_cw : this->c.config.old_cw;
    check(number(actual.entry_fp.read_field(cw, 0, 2)) == declared_control,
          "checker receives the explicitly declared current control image after parent source update");
    this->c.phase(actual, 0, this->c.post_checker_handler, declared_control);
}

void Handlers::call_42041d72(U target, const Context& actual) {
    ++this->c.handler_calls;
    check(target == this->c.post_checker_handler && actual.native.call.instruction == 0x42041D72,
          "actual dispatcher reacquires current handler after checker return");
    check(this->c.word(actual, 0) == this->c.packet, "handler receives actual current record formal");
    if (this->c.handler_action)
        this->c.handler_action(actual);
    const U declared_control = this->c.frame_calls ? this->c.returned_cw : this->c.config.old_cw;
    check(number(actual.entry_fp.read_field(cw, 0, 2)) == declared_control,
          "handler receives the explicitly declared current control image after checker outcome");
    this->c.phase(actual, this->c.config.handler_result, {}, declared_control);
}

void trace(U pc, CandidateNativeAbiState&, CandidateNativeFpState&, CandidateNativeConditionState&) {
    (constructed ? constructed_rows : normal_rows).insert(pc);
    if (active_trace)
        active_trace(pc);
}

void anchors() {
    for (U residue = 0; residue < 16; ++residue)
        for (bool observed : {false, true}) {
            Case c({6, 24, residue, 0x40, false, 1});
            c.enter();
            c.run(observed);
            c.normal();
            check(c.frame_calls == 0 && c.handler_calls == 0,
                  "unsupported type and disabled handler skip unused frame and dispatch paths");
            check(
                number(c.fp.read_field(cw, 0, 2)) == 0x40,
                "real ordinary control child transports canonical current local CW40 without numeric arithmetic afterward");
            ++normal_cases;
        }
    for (U type : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u, 0xFFFFFFFFu})
        for (U selector : {16u, 22u, 29u, 24u})
            for (bool observed : {false, true}) {
                Case c({type, selector, 7, 0x40, true, 1});
                c.enter();
                c.run(observed);
                c.normal();
                check(c.frame_calls == (c.expected_mask ? 1u : 0u),
                      "literal type mapping selects exactly one real Handle232 and named raise phase");
                check(c.handler_calls == (type == 8 ? 0u : 1u),
                      "type8 alone bypasses actual enabled predicate and handler route");
                check(
                    number(c.fp.read_field(cw, 0, 2)) == (c.frame_calls ? 0x27Fu : 0x40u),
                    "control source consumes the current mutable CW local after the explicit child outcome");
                if (observed) {
                    check(std::find(c.reached_calls.begin(), c.reached_calls.end(), 0x42051527u) !=
                              c.reached_calls.end(),
                          "ordinary route reaches actual cookie source call");
                }
                ++normal_cases;
            }
    for (bool observed : {false, true}) {
        Case c({8, 24, 3, 0x60, false, 1});
        c.enter();
        c.run(observed);
        c.normal();
        check(c.frame_calls == 0 && c.origins.queries == std::vector<U>{0x420449C0, 0x420449C2},
              "real Handle/status/PI route returns nonzero and skips parent packet preparation");
        check(number(c.fp.read_field(cw, 0, 2)) == 0x60,
              "frame-free path retains actual old CW60 rather than authored raised CW");
        ++normal_cases;
    }
    for (bool observed : {false, true}) {
        Case c({6, 24, 2, 0x40, true, 0});
        c.enter();
        c.run(observed);
        c.normal();
        check(
            c.handler_calls == 1,
            "zero handler result still executes real type6 error-code child without a guessed errno pointer");
        ++normal_cases;
    }
}

void current_and_failure() {
    constructed = true;
    for (bool observed : {false, true}) {
        Case c({1, 16, 5, 0x40, true, 1});
        c.returned_cw = 0xC7F;
        c.post_checker_handler = 0x73001000;
        c.enter();
        c.run(observed);
        c.normal();
        check(number(c.fp.read_field(cw, 0, 2)) == 0xC7F,
              "current post-child saved-CW dword controls ordinary CW update");
        check(c.handler_calls == 1, "changed post-checker target reaches actual second indirect call");
        ++constructed_cases;
    }
    {
        Case c({1, 24, 0, 0x40, true, 1});
        c.expected_scratch = 0x11223344u;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x420514E5)
                c.memory.put(c.Bp - 0x40, 0x11223344);
        };
        c.frame_action = [&](const Context&) {
            check(c.memory.peek(c.Bp - 0x40) == 0x11223344,
                  "named phase observes current scratch after source RMW, not cached typed packet");
        };
        c.run(true);
        c.normal();
        ++constructed_cases;
    }
    for (U prefix : {0u, 1u, 7u}) {
        Case c({1, 16, 0, 0x40, true, 1});
        B before_status{}, before_tag{}, before_st{};
        U physical{};
        Flags flags{};
        c.on_row = [&](U pc) {
            if (pc == 0x420514CA) {
                before_status = c.fp.read_field(sw, 0, 2);
                before_tag = c.fp.read_field(tw, 0, 2);
                physical = (U(number(before_status)) >> 11) & 7;
                before_st = c.fp.read_field({F::X87PhysicalRegister, std::uint8_t(physical)}, 0, 10);
                flags = flag_bits(c.flags);
            }
        };
        c.memory.failed_site = 0x420514CA;
        c.memory.prefix = prefix;
        c.enter();
        rejected([&] { c.run(true); },
                 "parent checked FSTP64 failure stops before FP commit or unresolved child");
        check(c.frame_calls == 0 && c.last_pc == 0x420514CA,
              "failed parent publication does not issue frame phase");
        check(number(c.fp.read_field(sw, 0, 2)) == number(before_status) &&
                  number(c.fp.read_field(tw, 0, 2)) == number(before_tag) &&
                  flag_bits(c.flags) == flags,
              "failed publication retains pre-store status, tags and integer conditions");
        const auto after = c.fp.read_field({F::X87PhysicalRegister, std::uint8_t(physical)}, 0, 10);
        check(after.size == before_st.size &&
                  std::equal(after.bytes.begin(), after.bytes.begin() + after.size,
                             before_st.bytes.begin()),
              "failed parent store preserves raw ST0 instead of committing pop");
        const auto output = bits(0x4008000000000000ULL, 8);
        for (U n = 0; n < 8; ++n)
            check(c.memory.cells.at(c.Bp - 0x50 + n) == (n < prefix ? output.bytes[n] : 0xA5u),
                  "parent failure retains exact completed byte prefix and untouched suffix");
        ++constructed_cases;
    }
    {
        Case c({1, 16, 0, 0x40, true, 1});
        c.memory.short_site = 0x420514C1;
        c.enter();
        rejected([&] { c.run(true); },
                 "short arg2 capture rejects before parent origin/numeric request");
        check(c.origins.queries.empty() && c.frame_calls == 0,
              "source acquires bytes before requesting pure metadata or numerical work");
        ++constructed_cases;
    }
    for (U site : {0x420514C1u, 0x420514CAu}) {
        Case c({1, 16, 0, 0x40, true, 1});
        c.origins.missing = site;
        c.enter();
        rejected([&] { c.run(true); },
                 "missing reached parent origin has no evidence-address fallback");
        check(c.origins.queries.back() == site && c.frame_calls == 0,
              "origin failure stops at selected reached instruction");
        ++constructed_cases;
    }
    {
        Case c({6, 24, 0, 0x40, false, 1});
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x42051520)
                c.memory.put(c.Bp - 4, c.memory.peek(c.Bp - 4) ^ 1u);
        };
        rejected([&] { c.run(true); },
                 "actual ordinary cookie child rejects corrupted saved frame cookie");
        check(c.last_pc == 0x42051527 && c.cpu.reg(R::Esp).read() != c.pre,
              "cookie failure cannot synthesize parent epilogue or return");
        ++constructed_cases;
    }
    {
        Case c({1, 24, 0, 0x40, true, 1});
        c.throw_frame = true;
        c.enter();
        rejected([&] { c.run(true); },
                 "unresolved child throw stops without invented native continuation");
        const U before = c.inputs.gp_queries;
        rejected([&] { (void)c.cpu.reg(R::Ebp).read(); },
                 "uncertain actual child failure poisons coordinated ABI");
        check(c.inputs.gp_queries == before, "poisoned owner does not acquire replacement GP data");
        ++constructed_cases;
    }
    {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x42051532)
                c.memory.put(c.S, 0xBAD0BAD0);
        };
        rejected([&] { c.run(true); }, "final ordinary RET checks actual original-stack return bytes");
        check(c.last_pc == 0x42051532,
              "failed RET is later than successful cookie and physical stack restoration");
        ++constructed_cases;
    }
    constructed = false;
}

void coverage() {
    const std::set<U> expected_calls(original_parent_calls.begin(), original_parent_calls.end());
    check(call_sites == expected_calls,
          "all observations contain the exact seven declared original parent CALL sites");
    check(normal_call_sites == expected_calls,
          "successful ordinary-child routes reach all seven declared original parent CALL sites");
    const std::set<U> expected(original_parent_rows.begin(), original_parent_rows.end());
    check(normal_rows == expected,
          "successful parent observations equal the complete declared original 110-row set");
    check(normal_modes == std::array<std::size_t, 2>{62, 62} &&
              constructed_modes == std::array<std::size_t, 2>{1, 11},
          "finite invocation modes match the declared ordinary/observer split");
    check(expected.size() == 110,
          "pinned original selection contains110 distinct instruction addresses");
    for (U pc : normal_rows)
        check(expected.contains(pc),
              "normal parent observations contain only selected original instructions");
    for (U pc : constructed_rows)
        check(expected.contains(pc), "constructed cases add no unselected original instruction");
    std::cout << "Selected normal rows " << normal_rows.size() << " of110; normal CALL sites "
              << normal_call_sites.size() << " of7; missing";
    for (U pc : expected)
        if (!normal_rows.contains(pc))
            std::cout << ' ' << std::hex << pc << std::dec;
    std::cout << '\n';
}
}

int main() {
    using namespace report_test;
    try {
        stage = "finite literal anchors";
        anchors();
        stage = "current/failure contracts";
        current_and_failure();
        stage = "bounded original coverage";
        coverage();
        std::cout << "Reporter parent: " << checks << " checks; normal invocations " << normal_cases
                  << "; constructed invocations " << constructed_cases
                  << "; native individual numerical arms " << numerical_arms << "; original code0\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Reporter " << stage << " after " << checks << ": " << e.what() << '\n';
        return 1;
    }
}
