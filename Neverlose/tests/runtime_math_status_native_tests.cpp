#include "fc/runtime_math_status_native.hpp"
#include "native_fmod_x87_fixture.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

// Original-byte-derived physical contracts, with separate authored one-
// instruction WAIT/FNSTSW effects. No recovered code or numerical arm runs.
namespace fc {
void query_runtime_math_status_4204495f_observed(const CandidateNativeCallBoundary&,
                                                 CandidateNativeAbiState&, CandidateNativeFpState&,
                                                 CandidateNativeConditionState&,
                                                 const RuntimeMathStatusNativeComponents&);
}

namespace status_test {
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
constexpr K sw{F::X87StatusWord, 0}, cw{F::X87ControlWord, 0};
constexpr U All = 0x8D5u, Store = 0x42044966u;
std::size_t checks{};
const char* stage = "not started";
bool constructed = false;
std::set<U> positive_rows, constructed_rows;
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

B bits(W value, U count = 2) {
    B b{};
    b.size = std::uint8_t(count);
    for (U n = 0; n < count; ++n)
        b.bytes[n] = n < 8 ? std::uint8_t(value >> (n * 8)) : std::uint8_t{0};
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

W number(const B& b) {
    W value = 0;
    for (U n = 0; n < b.size && n < 8; ++n)
        value |= W(b.bytes[n]) << (n * 8);
    return value;
}

bool same(const B& a, const B& b) {
    return a.size == b.size && std::equal(a.bytes.begin(), a.bytes.begin() + a.size, b.bytes.begin());
}

struct FlagBits {
    U known{}, value{};
    bool operator==(const FlagBits&) const = default;
};

FlagBits flag_bits(CandidateNativeConditionState& flags) {
    FlagBits out{};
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
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{};
    std::optional<U> failed_site, short_site, long_site;
    U prefix{};
    std::function<void(U, U)> before_read, after_write;

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked mutable binding");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        events.push_back({site, at, count, false});
        auto callback = before_read;
        if (callback)
            callback(at, count);
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing authored stack byte");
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
                throw UnsupportedCandidateNativeAbiPath("authored partial checked publication");
            cells[at + n] = value[n];
        }
        auto callback = after_write;
        if (callback)
            callback(at, U(value.size()));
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

    void erase(U at, U count) {
        for (U n = 0; n < count; ++n)
            cells.erase(at + n);
    }

    U allocate_41da7b7c(U) override { throw UnsupportedCandidateNativeAbiPath("no allocation"); }

    void copy_4200c9a0(U, U, U) override { throw UnsupportedCandidateNativeAbiPath("no copy helper"); }

    void dispose_41da7be5(U, U) override { throw UnsupportedCandidateNativeAbiPath("no free helper"); }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no aligned free helper");
    }
};

struct AbiInputs final : CandidateNativeAbiInputs {
    U queries{};
    std::map<R, U> values;
    std::function<void(R)> on_gp;
    CandidateNativeCallPhase phase{};

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase, U, U) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no returned stack packet");
    }

    U register_after_call(CandidateNativeCallPhase p, R reg) override {
        ++queries;
        if (p != phase || !values.contains(reg))
            throw UnsupportedCandidateNativeAbiPath("missing authored retained GP input");
        auto callback = on_gp;
        if (callback)
            callback(reg);
        return values.at(reg);
    }

    U exception_chain_head_at_entry() override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no FS0 input");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no returned FS0 input");
    }
};

struct FpInputs final : CandidateNativeFpInputs {
    struct Cell {
        K key;
        U offset;
        std::uint8_t value;
    };

    std::vector<Cell> cells;
    std::vector<std::array<U, 4>> reads;
    std::array<std::uint8_t, 16> buffer{};

    void set(K key, const B& b) {
        for (U n = 0; n < b.size; ++n)
            cells.push_back({key, n, b.bytes[n]});
    }

    std::span<const std::uint8_t> bytes_at_entry(K key, U at, U count) override {
        reads.push_back({U(key.field), key.index, at, count});
        for (U n = 0; n < count; ++n) {
            const auto found = std::find_if(cells.rbegin(), cells.rend(), [&](const Cell& c) {
                return c.key == key && c.offset == at + n;
            });
            if (found == cells.rend())
                throw UnsupportedCandidateNativeAbiPath("unavailable FP byte");
            buffer[n] = found->value;
        }
        return {buffer.data(), count};
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase, K, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no returned FP packet");
    }
};

struct Backend final : CandidateNativeFpInstructionBackend {
    NativeFmodX87Fixture actual;
    std::vector<I> requests;
    std::function<void(const I&)> observe;
    bool malformed_store = false;

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
        requests.push_back(i);
        check(i.opcode == O::Wait || i.opcode == O::FnstswMemory16,
              "status getter issues only two exact individual instruction forms");
        check(i.xmm_destination == 0 && i.xmm_source == 0 && i.logical_st_index == 0 &&
                  i.operand_kind == CandidateNativeFpOperandKind::None && i.captured_operand.size == 0,
              "both forms have canonical unused indices and no captured input operand");
        if (observe)
            observe(i);
        auto effect = actual.prepare_instruction(i, before);
        if (malformed_store && i.opcode == O::FnstswMemory16)
            effect.result.size = 1;
        return effect;
    }
};

const std::array<K, 25>& fields() {
    static const auto out = [] {
        std::array<K, 25> keys{};
        U n = 0;
        keys[n++] = cw;
        keys[n++] = sw;
        keys[n++] = {F::X87TagWord, 0};
        for (U p = 0; p < 8; ++p)
            keys[n++] = {F::X87PhysicalRegister, std::uint8_t(p)};
        for (U p = 0; p < 8; ++p)
            keys[n++] = {F::XmmRegister, std::uint8_t(p)};
        keys[n++] = {F::Mxcsr, 0};
        for (F f : {F::X87Opcode, F::X87InstructionPointer, F::X87InstructionSelector,
                    F::X87DataPointer, F::X87DataSelector})
            keys[n++] = {f, 0};
        return keys;
    }();
    return out;
}

U width(K key) {
    return key.field == F::X87PhysicalRegister ? 10u
           : key.field == F::XmmRegister       ? 16u
           : key.field == F::Mxcsr || key.field == F::X87InstructionPointer ||
                   key.field == F::X87DataPointer
               ? 4u
               : 2u;
}

struct Case {
    Memory memory;
    AbiInputs abi;
    FpInputs input;
    CandidateNativeAbiState cpu;
    CandidateNativeFpState fp;
    CandidateNativeConditionState flags;
    CandidateNativeDeferredWord unavailable;
    Backend numeric;
    std::optional<CandidateNativeFpInstructionOrigin> waiter;
    U pre, last_pc{};
    CandidateNativeCallBoundary call{};
    std::function<void(U)> on_row;

    explicit Case(U status = 0x4100, U residue = 0, FlagBits initial = {All, 0x895})
        : cpu(memory, {0xE0000, 0x120000, "authored SS status frame"}, abi, 44959), fp(input, 44959),
          flags(44959), unavailable(cpu.reg(R::Edi)), pre(0x100000 + residue) {
        cpu.define_register(R::Esp, pre);
        cpu.define_register(R::Ebp, 0xABC12345);
        cpu.define_register(R::Ecx, 0xA1B2C3D4);
        input.set(sw, bits(status));
        if (initial.known)
            flags.apply({initial.known, initial.value, 0});
        numeric.observe = [&](const I& i) {
            memory.site = i.origin.evidence_instruction;
            if (i.opcode == O::Wait)
                check(i.origin.evidence_instruction == 0x42044965, "actual WAIT evidence location");
            else {
                check(i.origin.evidence_instruction == Store &&
                          i.origin.memory_token == cpu.reg(R::Ebp).read() - 4,
                      "FNSTSW uses captured current SS local, independent of evidence VA");
                check(!i.origin.virtual_instruction && !i.origin.code_selector &&
                          !i.origin.data_selector && !i.origin.x87_opcode,
                      "no-wait status store invents no computational origin");
            }
        };
    }

    void enter() {
        call = cpu.begin_call(0x420276A3, 5);
        memory.events.clear();
    }

    void run(bool observed) {
        RuntimeMathStatusNativeComponents components{numeric, waiter};
        active_trace = [&](U pc) {
            last_pc = memory.site = pc;
            if (on_row)
                on_row(pc);
        };
        try {
            if (observed)
                query_runtime_math_status_4204495f_observed(call, cpu, fp, flags, components);
            else
                query_runtime_math_status_4204495f_ordinary(call, cpu, fp, flags, components);
        } catch (...) {
            active_trace = {};
            throw;
        }
        active_trace = {};
    }

    void set(K key, U value) {
        const auto b = bits(value);
        fp.write_field(key, 0, bytes(b));
    }

    void full() {
        for (K key : fields())
            if (key != sw) {
                B b{};
                b.size = std::uint8_t(width(key));
                std::fill_n(b.bytes.begin(), b.size, std::uint8_t(0x20 + U(key.field)));
                fp.write_field(key, 0, bytes(b));
            }
    }

    std::array<B, 25> snapshot() {
        std::array<B, 25> out{};
        for (U n = 0; n < out.size(); ++n)
            out[n] = fp.read_field(fields()[n], 0, width(fields()[n]));
        return out;
    }

    void unchanged(const std::array<B, 25>& before) {
        const auto after = snapshot();
        for (U n = 0; n < after.size(); ++n)
            check(same(before[n], after[n]),
                  "status getter preserves each of the 25 existing FP fields");
    }

    void normal(U expected, FlagBits wanted = {All, 0x895}) {
        check(cpu.reg(R::Eax).read() == expected, "literal signed-word return in full EAX");
        check(cpu.reg(R::Esp).read() == pre && cpu.reg(R::Ebp).read() == 0xABC12345,
              "physical LEAVE and RET0 restore actual saved frame");
        check(cpu.reg(R::Ecx).read() == 0xA1B2C3D4 && memory.peek(call.entry_esp - 6, 2) == 0xA1B2,
              "FNSTSW leaves current ECX and local upper WORD intact");
        check(memory.peek(call.entry_esp) == 0x420276A8,
              "actual parent CALL return word remains source data");
        check(flag_bits(flags) == wanted, "all condition knowledge and values are preserved");
        check(abi.queries == 0, "no FS0, opaque GP or stack-phase input is acquired");
        check(numeric.actual.instructions == 0,
              "WAIT and FNSTSW paths execute no native numerical arm");
        check(numeric.requests.size() == 2 && numeric.requests[0].opcode == O::Wait &&
                  numeric.requests[1].opcode == O::FnstswMemory16,
              "exact ordered WAIT and no-wait status requests");
    }
};

void trace(U pc, CandidateNativeAbiState&, CandidateNativeFpState&, CandidateNativeConditionState&) {
    (constructed ? constructed_rows : positive_rows).insert(pc);
    if (active_trace)
        active_trace(pc);
}

void normal_and_sparse() {
    for (U residue = 0; residue < 16; ++residue)
        for (bool observed : {false, true}) {
            Case c(0x4100, residue);
            c.enter();
            c.run(observed);
            c.normal(0x4100);
            check(
                c.input.reads == std::vector<std::array<U, 4>>{{U(F::X87StatusWord), 0, 0, 2}},
                "zero-cause WAIT/status needs exactly SW, with no control/tag/raw/XMM/environment inputs");
            for (R reg : {R::Ebx, R::Esi, R::Edi, R::Edx})
                rejected([&] { (void)c.cpu.reg(reg).read(); },
                         "unused GP metadata stays genuinely unavailable");
            rejected([&] { (void)c.fp.read_field(cw, 0, 2); },
                     "zero-cause path did not fabricate or demand CW");
        }
    for (U value : {0u, 0x0100u, 0x4500u, 0x7F00u})
        for (bool observed : {false, true}) {
            Case c(value);
            c.enter();
            c.run(observed);
            c.normal(value);
        }
    for (FlagBits flags : {FlagBits{}, FlagBits{0x41, 0x40}})
        for (bool observed : {false, true}) {
            Case c(0, 0, flags);
            c.enter();
            c.run(observed);
            c.normal(0, flags);
        }
    {
        Case c(0x003F);
        c.input.set(cw, bits(0x003F));
        c.enter();
        c.run(false);
        c.normal(0x003F);
        check(c.input.reads == std::vector<std::array<U, 4>>{{U(F::X87StatusWord), 0, 0, 2},
                                                             {U(F::X87ControlWord), 0, 0, 2}},
              "masked sticky causes use current CW only at WAIT, with no arithmetic/precision profile");
    }
    {
        Case c;
        c.full();
        const auto before = c.snapshot();
        c.enter();
        c.run(false);
        c.normal(0x4100);
        c.unchanged(before);
    }
    {
        Case c;
        c.waiter = CandidateNativeFpInstructionOrigin{};
        c.waiter->evidence_instruction = 0xBAD00000;
        c.waiter->virtual_instruction = 0x77123456;
        c.waiter->code_selector = std::uint16_t{0x33};
        c.enter();
        c.run(false);
        c.normal(0x4100);
        const auto& origin = c.numeric.requests.front().origin;
        check(origin.evidence_instruction == 0x42044965u && origin.virtual_instruction == 0x77123456u &&
                  origin.code_selector == std::uint16_t{0x33},
              "supplied WAIT mapping is retained while source supplies evidence identity");
    }
}

void current_state() {
    constructed = true;
    for (R reg : {R::Ebp, R::Ecx}) {
        Case c;
        const auto previous = c.cpu.begin_call(0x65004950, 5);
        c.abi.phase = previous.phase;
        c.cpu.complete_opaque_call(previous);
        const CandidateNativeDeferredWord retained(c.cpu.reg(reg));
        c.abi.values[reg] = reg == R::Ebp ? 0xABC12345u : 0xA1B2C3D4u;
        c.cpu.define_register(R::Esp, c.pre);
        c.cpu.define_register(R::Ebp, 0xABC12345);
        c.cpu.define_register(R::Ecx, 0xA1B2C3D4);
        c.abi.on_gp = [&](R actual) {
            check(actual == reg, "isolated PUSH requests only its retained source descriptor");
            c.cpu.define_register(R::Esp, 0x110000);
        };
        c.on_row = [&](U pc) {
            if (pc == (reg == R::Ebp ? 0x42044961u : 0x42044964u))
                c.cpu.reg(reg) = retained;
        };
        c.enter();
        c.run(true);
        check(c.cpu.reg(R::Esp).read() == c.pre && c.cpu.reg(R::Ebp).read() == 0xABC12345 &&
                  c.cpu.reg(R::Eax).read() == 0x4100,
              "PUSH captures its entry ESP before a deferred source-input callback changes live ESP");
        check(c.abi.queries == 1 && c.memory.peek(c.call.entry_esp - 8, 4) == 0xA1B24100u,
              "captured PUSH operands retain actual original frame and checked backing prefix");
    }
    for (bool observed : {false, true}) {
        {
            Case c;
            c.memory.after_write = [&](U at, U count) {
                if (c.memory.site == Store) {
                    check(count == 2, "status publication is exactly WORD width");
                    c.memory.put(at, 0x8123, 2);
                }
            };
            c.enter();
            c.run(observed);
            c.normal(0xFFFF8123);
            check(number(c.fp.read_field(sw, 0, 2)) == 0x4100,
                  "MOVSX reads changed actual local rather than changing virtual SW");
        }
        {
            Case c;
            c.enter();
            const U alternate = c.pre - 128;
            c.memory.put(alternate, 0x12345678);
            c.memory.put(alternate + 4, c.call.return_eip);
            c.memory.put(alternate - 4, 0x8ACE, 2);
            c.memory.after_write = [&](U, U) {
                if (c.memory.site == Store)
                    c.cpu.define_register(R::Ebp, alternate);
            };
            c.run(observed);
            check(
                c.cpu.reg(R::Eax).read() == 0xFFFF8ACE && c.cpu.reg(R::Ebp).read() == 0x12345678 &&
                    c.cpu.reg(R::Esp).read() == alternate + 8,
                "post-store current EBP directs MOVSX, LEAVE and RET independently of original frame");
            check(c.memory.peek(c.call.entry_esp - 8, 2) == 0x4100,
                  "FNSTSW retains its earlier captured output address");
        }
    }
    {
        Case c;
        c.on_row = [&](U pc) {
            if (pc == Store)
                c.memory.erase(c.cpu.reg(R::Ebp).read() - 4, 2);
        };
        c.enter();
        c.run(true);
        c.normal(0x4100);
        check(std::none_of(c.memory.events.begin(), c.memory.events.end(),
                           [](const Event& e) { return e.site == Store && !e.write; }),
              "FNSTSW acquires no old memory operand bytes");
    }
    {
        Case c;
        c.enter();
        const U alternate = c.pre - 128;
        c.memory.put(alternate, 0x12345678);
        c.memory.put(alternate + 4, c.call.return_eip);
        c.memory.put(alternate - 2, 0xA1B2, 2);
        c.on_row = [&](U pc) {
            if (pc == Store)
                c.cpu.define_register(R::Ebp, alternate);
        };
        c.run(true);
        check(c.numeric.requests.back().origin.memory_token == alternate - 4 &&
                  c.memory.peek(alternate - 4, 2) == 0x4100 && c.cpu.reg(R::Eax).read() == 0x4100,
              "reached current EBP controls status output before each later actual memory load");
        check(c.cpu.reg(R::Esp).read() == alternate + 8, "redirected frame reaches actual RET");
    }
    {
        Case c;
        c.on_row = [&](U pc) {
            if (pc == 0x4204496D)
                c.cpu.define_register(R::Esp, 0xF1234);
        };
        c.enter();
        c.run(true);
        c.normal(0x4100);
    }
    {
        Case c;
        c.enter();
        const U returned = c.pre - 100;
        c.memory.put(returned, c.call.return_eip);
        c.on_row = [&](U pc) {
            if (pc == 0x4204496E)
                c.cpu.define_register(R::Esp, returned);
        };
        c.run(true);
        check(c.cpu.reg(R::Esp).read() == returned + 4,
              "RET checks and consumes current redirected ESP instead of entry continuation memory");
    }
    constructed = false;
}

void failures_and_pending() {
    constructed = true;
    for (U prefix : {0u, 1u})
        for (bool observed : {false, true}) {
            Case c;
            c.memory.failed_site = Store;
            c.memory.prefix = prefix;
            c.enter();
            rejected([&] { c.run(observed); },
                     "partial FNSTSW publication stops before MOVSX and epilogue");
            const U local = c.call.entry_esp - 8;
            check(c.memory.peek(local, 4) == (prefix == 0 ? 0xA1B2C3D4u : 0xA1B2C300u),
                  "failed WORD store retains precisely its completed low-byte prefix");
            check(c.cpu.reg(R::Esp).read() == local && c.cpu.reg(R::Ebp).read() == c.call.entry_esp - 4,
                  "failed publication leaves physical prologue in place");
            rejected([&] { (void)c.cpu.reg(R::Eax).read(); },
                     "failed status publication has no fabricated EAX");
            check(flag_bits(c.flags) == FlagBits{All, 0x895} &&
                      number(c.fp.read_field(sw, 0, 2)) == 0x4100,
                  "failed publication preserves integer conditions and current status");
        }
    {
        Case c(0x8081);
        c.input.set(cw, bits(0x37E));
        c.waiter = CandidateNativeFpInstructionOrigin{};
        c.waiter->virtual_instruction = 0x77123456;
        c.waiter->code_selector = std::uint16_t{0x33};
        c.enter();
        rejected([&] { c.run(true); }, "preexisting unmasked pending cause stops at actual WAIT");
        check(c.numeric.requests.size() == 1 && c.numeric.requests.front().opcode == O::Wait &&
                  c.last_pc == 0x42044965,
              "pending delivery has no FNSTSW, MOVSX, LEAVE or RET request");
        check(c.memory.peek(c.call.entry_esp - 8) == 0xA1B2C3D4 &&
                  c.cpu.reg(R::Esp).read() == c.call.entry_esp - 8,
              "pending delivery retains both prologue writes and current stack");
        check(number(c.fp.read_field(sw, 0, 2)) == 0x8081 && flag_bits(c.flags) == FlagBits{All, 0x895},
              "pending delivery retains existing virtual status and integer flags");
        check(c.numeric.actual.instructions == 0, "pending delivery executes no native numerical arm");
    }
    {
        Case c;
        c.input.cells.clear();
        c.enter();
        rejected([&] { c.run(true); }, "missing WAIT status rejects after actual source prologue");
        check(c.numeric.requests.size() == 1 && c.last_pc == 0x42044965,
              "missing WAIT input cannot reach no-wait store");
    }
    {
        Case c(1);
        c.enter();
        rejected([&] { c.run(true); },
                 "WAIT cannot invent missing CW when a sticky cause needs its mask");
        check(c.numeric.requests.size() == 1, "missing consumed control stops at WAIT");
    }
    for (R reg : {R::Ebp, R::Ecx}) {
        Case c;
        c.cpu.reg(reg) = c.unavailable;
        c.enter();
        rejected([&] { c.run(true); },
                 "genuine prologue GP input cannot be replaced with invented scratch data");
        check(c.numeric.requests.empty(), "missing physical PUSH operand fails before FP requests");
    }
    {
        Case c;
        c.numeric.malformed_store = true;
        c.enter();
        rejected([&] { c.run(false); }, "malformed one-byte status result rejects before publication");
        check(c.memory.peek(c.call.entry_esp - 8) == 0xA1B2C3D4,
              "invalid instruction effect retains prior PUSH bytes");
    }
    {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == Store) {
                c.cpu.define_register(R::Ebp, 0x200000);
                c.memory.put(0x1FFFFC, 0xAABBCCDD);
            }
        };
        rejected([&] { c.run(true); },
                 "status output outside supplied SS envelope rejects despite backing bytes");
        check(c.memory.peek(0x1FFFFC) == 0xAABBCCDD,
              "source must use checked SS output rather than flat backing write");
    }
    for (bool oversized : {false, true}) {
        Case c;
        c.enter();
        if (oversized)
            c.memory.long_site = 0x42044969;
        else
            c.memory.short_site = 0x42044969;
        rejected([&] { c.run(true); }, "MOVSX enforces an exact fresh WORD input");
        rejected([&] { (void)c.cpu.reg(R::Eax).read(); }, "bad current WORD extent defines no EAX");
        check(c.cpu.reg(R::Esp).read() == c.call.entry_esp - 8,
              "bad MOVSX input has not executed LEAVE");
    }
    constructed = false;
}

void stale_and_returns() {
    constructed = true;
    for (bool fp_change : {false, true})
        for (bool observed : {false, true}) {
            Case c;
            c.memory.after_write = [&](U, U) {
                if (c.memory.site == Store) {
                    if (fp_change)
                        c.set(sw, 0x2200);
                    else
                        c.flags.apply({1, 0, 0});
                }
            };
            c.enter();
            rejected([&] { c.run(observed); },
                     "post-publication live-state mutation invalidates prepared FP ticket");
            check(c.memory.peek(c.call.entry_esp - 8, 2) == 0x4100,
                  "stale commit retains already completed checked status bytes");
            rejected([&] { (void)c.cpu.reg(R::Eax).read(); },
                     "stale publication never reaches integer load or invented return");
            check(c.cpu.reg(R::Esp).read() == c.call.entry_esp - 8,
                  "stale commit leaves current actual frame outstanding");
            if (fp_change)
                check(number(c.fp.read_field(sw, 0, 2)) == 0x2200,
                      "stale commit does not roll back current source mutation");
            else
                check(c.flags.read(1) == 0, "stale commit preserves current condition mutation");
        }
    {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x4204496D)
                c.memory.erase(c.cpu.reg(R::Ebp).read(), 4);
        };
        rejected([&] { c.run(true); }, "LEAVE requires current saved EBP word");
        check(c.cpu.reg(R::Eax).read() == 0x4100 && c.cpu.reg(R::Esp).read() == c.call.entry_esp - 4,
              "failed saved-frame POP keeps prior return value and completed LEAVE prefix");
    }
    {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x4204496E)
                c.memory.put(c.call.entry_esp, 0xBAD0BAD0);
        };
        rejected([&] { c.run(true); }, "RET validates actual current return word");
        check(c.cpu.reg(R::Esp).read() == c.call.entry_esp && c.cpu.reg(R::Eax).read() == 0x4100,
              "wrong RET retains completed frame restoration and value");
    }
    {
        Case c;
        c.enter();
        c.cpu.define_register(R::Esp, c.call.entry_esp + 4);
        rejected([&] { c.run(false); }, "wrong ordinary entry ESP rejects before source execution");
        check(c.numeric.requests.empty() && c.memory.events.empty(),
              "wrong entry identity acquires no source memory or FP inputs");
    }
    {
        Case c;
        c.enter();
        auto foreign = c.call;
        foreign.phase.invocation ^= 1;
        RuntimeMathStatusNativeComponents parts{c.numeric, {}};
        rejected(
            [&] { query_runtime_math_status_4204495f_ordinary(foreign, c.cpu, c.fp, c.flags, parts); },
            "foreign issued call is rejected");
        check(c.numeric.requests.empty() && c.memory.events.empty(),
              "foreign issued call has no source effects");
    }
    constructed = false;
}

void coverage() {
    const std::set<U> exact{0x4204495F, 0x42044961, 0x42044962, 0x42044964, 0x42044965,
                            0x42044966, 0x42044969, 0x4204496D, 0x4204496E};
    check(positive_rows == exact,
          "successful observed paths cover exact nine original instruction locations");
    for (U pc : constructed_rows)
        check(exact.contains(pc),
              "constructed current/failure cases add no selected instruction location");
}
}

int main() {
    using namespace status_test;
    try {
        stage = "normal and sparse";
        normal_and_sparse();
        stage = "current physical state";
        current_state();
        stage = "failed publication and pending";
        failures_and_pending();
        stage = "stale state and returns";
        stale_and_returns();
        stage = "selected row coverage";
        coverage();
        std::cout << "Math status getter: " << checks << " checks passed; selected rows "
                  << positive_rows.size() << "; constructed subset " << constructed_rows.size()
                  << "; native numerical arms 0\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Math status " << stage << " after " << checks << ": " << e.what() << '\n';
        return 1;
    }
}
