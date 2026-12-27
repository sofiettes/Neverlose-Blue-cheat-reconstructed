#include "fc/runtime_math_status_clear_native.hpp"
#include <algorithm>
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

namespace fc {
void clear_runtime_math_status_42044924_observed(const CandidateNativeCallBoundary&,
                                                 CandidateNativeAbiState&, CandidateNativeFpState&,
                                                 CandidateNativeConditionState&,
                                                 CandidateNativeFpInstructionBackend&);
}

// Original-row ABI expectations and software single-instruction packets only.
// The raw undefined FNCLEX C-bit outcome is an explicit authored input.
namespace status_clear_test {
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
constexpr U Store = 0x4204492Au, Clear = 0x4204492Du, Reload = 0x4204492Fu, Leave = 0x42044933u,
            Ret = 0x42044934u, All = 0x8D5u;
std::size_t checks{};
const char* stage = "initial";
bool constructed = false;
std::array<std::size_t, 2> normal_modes{}, constructed_modes{};
std::set<U> normal_rows, constructed_rows;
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

B bits(W value, U count = 2) {
    B b{};
    b.size = std::uint8_t(count);
    for (U n = 0; n < count; ++n)
        b.bytes[n] = n < 8 ? std::uint8_t(value >> (8u * n)) : std::uint8_t{0};
    return b;
}

std::span<const std::uint8_t> bytes(const B& b) {
    return {b.bytes.data(), b.size};
}

W number(const B& b) {
    W v = 0;
    for (U n = 0; n < b.size && n < 8; ++n)
        v |= W(b.bytes[n]) << (8u * n);
    return v;
}

bool same(const B& a, const B& b) {
    return a.size == b.size && std::equal(a.bytes.begin(), a.bytes.begin() + a.size, b.bytes.begin());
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
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Event> events;
    U site{}, prefix{};
    std::optional<U> failed_site, short_site, long_site;
    std::function<void(U, U)> after_write;

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked status-clear alias");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        events.push_back({site, at, count, false});
        buffer.clear();
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing current stack byte");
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
                throw UnsupportedCandidateNativeAbiPath("authored partial status-store failure");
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
        W v = 0;
        for (U n = 0; n < count; ++n)
            v |= W(cells.at(at + n)) << (8u * n);
        return v;
    }

    void erase(U at, U count) {
        for (U n = 0; n < count; ++n)
            cells.erase(at + n);
    }

    U allocate_41da7b7c(U) override { throw UnsupportedCandidateNativeAbiPath("unused allocator"); }

    void copy_4200c9a0(U, U, U) override { throw UnsupportedCandidateNativeAbiPath("unused copy"); }

    void dispose_41da7be5(U, U) override { throw UnsupportedCandidateNativeAbiPath("unused disposal"); }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("unused aligned disposal");
    }
};

struct AbiInputs final : CandidateNativeAbiInputs {
    U queries{};
    CandidateNativeCallPhase phase{};
    std::map<R, U> values;
    std::function<void(R)> action;

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase, U, U) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no returned stack packet");
    }

    U register_after_call(CandidateNativeCallPhase actual, R reg) override {
        ++queries;
        if (actual != phase || !values.contains(reg))
            throw UnsupportedCandidateNativeAbiPath("missing retained PUSH input");
        auto callback = action;
        if (callback)
            callback(reg);
        return values.at(reg);
    }

    U exception_chain_head_at_entry() override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("unused FS0");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("unused returned FS0");
    }
};

struct FpInputs final : CandidateNativeFpInputs {
    std::optional<std::uint8_t> low, high;
    std::array<std::uint8_t, 16> buffer{};

    struct Read {
        K key;
        U offset, count;
    };

    std::vector<Read> reads;

    std::span<const std::uint8_t> bytes_at_entry(K key, U at, U count) override {
        reads.push_back({key, at, count});
        if (key != sw || at + count > 2)
            throw UnsupportedCandidateNativeAbiPath("unavailable unrelated FP input");
        for (U n = 0; n < count; ++n) {
            const auto& value = at + n == 0 ? low : high;
            if (!value)
                throw UnsupportedCandidateNativeAbiPath("missing pre-clear status byte");
            buffer[n] = *value;
        }
        return {buffer.data(), count};
    }

    std::span<const std::uint8_t> bytes_after_call(CandidateNativeCallPhase, K, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no opaque FP outcome");
    }
};

struct Backend final : CandidateNativeFpInstructionBackend {
    std::vector<I> requests;
    U cleared_status = 0x5A00u;
    bool malformed_store = false, malformed_clear = false;
    std::function<void(const I&, const CandidateNativeFpReadView&)> action;

    E prepare_instruction(const I& i, const CandidateNativeFpReadView& before) override {
        requests.push_back(i);
        check(i.opcode == O::FnstswMemory16 || i.opcode == O::Fnclex,
              "exact no-wait forms only; no WAIT or numerical opcode");
        check(i.xmm_destination == 0 && i.xmm_source == 0 && i.logical_st_index == 0 &&
                  i.operand_kind == CandidateNativeFpOperandKind::None && i.captured_operand.size == 0,
              "both no-wait requests have canonical unused fields and no memory input operand");
        if (action)
            action(i, before);
        E e{};
        e.completion = CandidateNativeFpCompletion::Advanced;
        if (i.opcode == O::FnstswMemory16) {
            e.writeback = CandidateNativeFpWriteback::Produced;
            e.result_destination = CandidateNativeFpResultDestination::MemoryOperand;
            e.result = before.read_field(sw, 0, 2);
            if (malformed_store)
                e.result.size = 1;
        } else {
            e.write_count = 1;
            e.writes[0] = {sw, 0, bits(cleared_status | (malformed_clear ? 1u : 0u))};
            e.detected_x87_causes = std::uint16_t{0};
            e.pending_x87_causes_after = std::uint16_t{0};
        }
        return e;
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
    Backend backend;
    U pre, old_status, expected_local_at_clear, last_pc{};
    std::optional<U> stored_token;
    CandidateNativeCallBoundary call{};
    std::function<void(U)> on_row;

    explicit Case(U old = 0x9FE1u, U after = 0x5A00u, U residue = 0, Flags initial = {All, 0x895u})
        : cpu(memory, {0xE0000, 0x120000, "authored status-clear CPU-stack envelope"}, abi, 44924),
          fp(input, 44924), flags(44924), unavailable(cpu.reg(R::Edi)), pre(0x100000u + residue),
          old_status(old), expected_local_at_clear(old) {
        cpu.define_register(R::Esp, pre);
        cpu.define_register(R::Ebp, 0xABC12345u);
        cpu.define_register(R::Ecx, 0xA1B2C3D4u);
        input.low = std::uint8_t(old);
        input.high = std::uint8_t(old >> 8);
        backend.cleared_status = after;
        if (initial.known)
            flags.apply({initial.known, initial.value, 0});
        backend.action = [&](const I& i, const CandidateNativeFpReadView& before) {
            memory.site = i.origin.evidence_instruction;
            check(!i.origin.virtual_instruction && !i.origin.code_selector && !i.origin.data_selector &&
                      !i.origin.x87_opcode,
                  "no computational origin or runtime PC is invented");
            if (i.opcode == O::FnstswMemory16) {
                check(i.origin.evidence_instruction == Store &&
                          i.origin.memory_token == cpu.reg(R::Ebp).read() - 4u,
                      "FNSTSW uses captured current SS frame token");
                stored_token = i.origin.memory_token;
            } else {
                check(i.origin.evidence_instruction == Clear && !i.origin.memory_token,
                      "FNCLEX owns its actual evidence location and no output address");
                check(stored_token && memory.peek(*stored_token, 2) == expected_local_at_clear,
                      "checked pre-clear WORD publication precedes the independent FNCLEX request");
                check(number(before.read_field(sw, 0, 2)) == old_status,
                      "FNCLEX consumes live pre-clear FP status independently of the saved local WORD");
            }
        };
    }

    void enter() {
        call = cpu.begin_call(0x420277E8u, 5);
        memory.events.clear();
    }

    void run(bool observed) {
        ++(constructed ? constructed_modes : normal_modes)[observed ? 1u : 0u];
        active_trace = [&](U pc) {
            last_pc = memory.site = pc;
            if (on_row)
                on_row(pc);
        };
        try {
            if (observed)
                clear_runtime_math_status_42044924_observed(call, cpu, fp, flags, backend);
            else
                clear_runtime_math_status_42044924_ordinary(call, cpu, fp, flags, backend);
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
                std::fill_n(b.bytes.begin(), b.size, std::uint8_t(0x20u + U(key.field)));
                fp.write_field(key, 0, bytes(b));
            }
    }

    std::array<B, 25> snapshot() {
        std::array<B, 25> out{};
        for (U n = 0; n < out.size(); ++n)
            out[n] = fp.read_field(fields()[n], 0, width(fields()[n]));
        return out;
    }

    void no_unused_inputs() {
        check(std::all_of(input.reads.begin(), input.reads.end(),
                          [](const auto& r) { return r.key == sw && r.offset + r.count <= 2; }),
              "only actual status bytes are acquired, never CW/tag/raw/XMM/MXCSR/environment");
    }

    void status_is(U value) {
        check(number(fp.read_field(sw, 0, 2)) == value,
              "live FP status matches the declared separately supplied clear outcome");
    }

    void normal(U expected_eax, Flags expected_flags = {All, 0x895u}) {
        check(cpu.reg(R::Eax).read() == expected_eax,
              "full signed EAX comes from the current saved WORD, not post-clear SW");
        check(cpu.reg(R::Esp).read() == pre && cpu.reg(R::Ebp).read() == 0xABC12345u,
              "actual LEAVE and RET restore the physical frame");
        check(cpu.reg(R::Ecx).read() == 0xA1B2C3D4u && memory.peek(call.entry_esp - 6u, 2) == 0xA1B2u,
              "scratch upper WORD and unchanged ECX survive the two-byte store");
        check(memory.peek(call.entry_esp) == 0x420277EDu,
              "real parent CALL continuation remains data checked by RET");
        check(backend.requests.size() == 2 && backend.requests[0].opcode == O::FnstswMemory16 &&
                  backend.requests[1].opcode == O::Fnclex,
              "exact independent no-wait request order");
        check(flag_bits(flags) == expected_flags,
              "known and unknown integer-condition metadata is preserved");
        check(abi.queries == 0, "ordinary helper acquires no FS0 or opaque ABI outcomes");
        status_is(backend.cleared_status);
        no_unused_inputs();
    }
};

void trace(U pc, CandidateNativeAbiState&, CandidateNativeFpState&, CandidateNativeConditionState&) {
    (constructed ? constructed_rows : normal_rows).insert(pc);
    if (active_trace)
        active_trace(pc);
}

void anchors() {
    for (U residue = 0; residue < 16; ++residue)
        for (bool observed : {false, true}) {
            Case c(0x9FE1u, 0x5A00u, residue);
            c.enter();
            c.run(observed);
            c.normal(0xFFFF9FE1u);
            for (R r : {R::Ebx, R::Esi, R::Edi, R::Edx})
                rejected([&] { (void)c.cpu.reg(r).read(); },
                         "unused incoming GP metadata stays unavailable");
            rejected([&] { (void)c.fp.read_field(cw, 0, 2); },
                     "both no-wait forms execute with unavailable CW even for pending pre-status");
        }

    struct Anchor {
        U before, after, eax;
    };

    for (Anchor a : std::array<Anchor, 3>{{{0x0000u, 0x4700u, 0x00000000u},
                                           {0xFFFFu, 0x3800u, 0xFFFFFFFFu},
                                           {0x4841u, 0x4F00u, 0x00004841u}}})
        for (bool observed : {false, true}) {
            Case c(a.before, a.after);
            c.enter();
            c.run(observed);
            c.normal(a.eax);
        }
    for (Flags f : std::array<Flags, 2>{{{0, 0}, {0x41u, 0x40u}}})
        for (bool observed : {false, true}) {
            Case c(0x9FE1u, 0x5A00u, 0, f);
            c.enter();
            c.run(observed);
            c.normal(0xFFFF9FE1u, f);
        }
    {
        Case c;
        c.full();
        const auto before = c.snapshot();
        c.enter();
        c.run(false);
        c.normal(0xFFFF9FE1u);
        for (U n = 0; n < before.size(); ++n)
            check(same(c.fp.read_field(fields()[n], 0, width(fields()[n])),
                       fields()[n] == sw ? bits(0x5A00u) : before[n]),
                  "only live SW changes; all24 other existing FP fields retain exact raw bytes");
    }
}

void current_state() {
    constructed = true;
    for (R reg : {R::Ebp, R::Ecx}) {
        Case c;
        const auto previous = c.cpu.begin_call(0x65004920u, 5);
        c.abi.phase = previous.phase;
        c.cpu.complete_opaque_call(previous);
        const CandidateNativeDeferredWord retained(c.cpu.reg(reg));
        c.abi.values[reg] = reg == R::Ebp ? 0xABC12345u : 0xA1B2C3D4u;
        c.cpu.define_register(R::Esp, c.pre);
        c.cpu.define_register(R::Ebp, 0xABC12345u);
        c.cpu.define_register(R::Ecx, 0xA1B2C3D4u);
        c.abi.action = [&](R actual) {
            check(actual == reg, "one retained PUSH source is acquired");
            c.cpu.define_register(R::Esp, 0x110000u);
        };
        c.on_row = [&](U pc) {
            if (pc == (reg == R::Ebp ? 0x42044926u : 0x42044929u))
                c.cpu.reg(reg) = retained;
        };
        c.enter();
        c.run(true);
        check(c.cpu.reg(R::Esp).read() == c.pre && c.cpu.reg(R::Ebp).read() == 0xABC12345u,
              "each PUSH captures its entry stack before a deferred operand changes live ESP");
        check(c.abi.queries == 1 && c.cpu.reg(R::Eax).read() == 0xFFFF9FE1u,
              "only the intended retained input is consumed");
        c.status_is(0x5A00u);
    }
    for (bool observed : {false, true}) {
        Case c;
        c.expected_local_at_clear = 0x8123u;
        c.memory.after_write = [&](U at, U count) {
            if (c.memory.site == Store) {
                check(count == 2, "status publication is exactly WORD width");
                c.memory.put(at, 0x8123u, 2);
            }
        };
        c.enter();
        c.run(observed);
        c.normal(0xFFFF8123u);
    }
    {
        Case c;
        c.on_row = [&](U pc) {
            if (pc == Reload)
                c.memory.put(*c.stored_token, 0x1234u, 2);
        };
        c.enter();
        c.run(true);
        c.normal(0x00001234u);
    }
    for (bool observed : {false, true}) {
        Case c;
        c.enter();
        const U alternate = c.pre - 128u;
        c.memory.put(alternate, 0x12345678u);
        c.memory.put(alternate + 4u, c.call.return_eip);
        c.memory.put(alternate - 4u, 0x8ACEu, 2);
        c.memory.after_write = [&](U, U) {
            if (c.memory.site == Store)
                c.cpu.define_register(R::Ebp, alternate);
        };
        c.run(observed);
        check(c.cpu.reg(R::Eax).read() == 0xFFFF8ACEu && c.cpu.reg(R::Ebp).read() == 0x12345678u &&
                  c.cpu.reg(R::Esp).read() == alternate + 8u,
              "post-store current EBP directs later MOVSX, LEAVE and RET independently");
        check(c.memory.peek(c.call.entry_esp - 8u, 2) == 0x9FE1u,
              "FNSTSW retains its earlier captured output address");
        c.status_is(0x5A00u);
    }
    {
        Case c;
        c.on_row = [&](U pc) {
            if (pc == Store)
                c.memory.erase(c.cpu.reg(R::Ebp).read() - 4u, 2);
        };
        c.enter();
        c.run(true);
        c.normal(0xFFFF9FE1u);
        check(std::none_of(c.memory.events.begin(), c.memory.events.end(),
                           [](const Event& e) { return e.site == Store && !e.write; }),
              "status publication never reads old destination WORD bytes");
    }
    {
        Case c;
        c.enter();
        const U alternate = c.pre - 128u;
        c.memory.put(alternate, 0x12345678u);
        c.memory.put(alternate + 4u, c.call.return_eip);
        c.memory.put(alternate - 2u, 0xA1B2u, 2);
        c.on_row = [&](U pc) {
            if (pc == Store)
                c.cpu.define_register(R::Ebp, alternate);
        };
        c.run(true);
        check(c.stored_token == alternate - 4u && c.memory.peek(alternate - 4u, 2) == 0x9FE1u &&
                  c.cpu.reg(R::Esp).read() == alternate + 8u,
              "reached current frame supplies the output token and actual return path");
        c.status_is(0x5A00u);
    }
    {
        Case c;
        c.on_row = [&](U pc) {
            if (pc == Leave)
                c.cpu.define_register(R::Esp, 0xF1234u);
        };
        c.enter();
        c.run(true);
        c.normal(0xFFFF9FE1u);
    }
    constructed = false;
}

void failed_publication_and_clear() {
    constructed = true;
    for (U prefix : {0u, 1u})
        for (bool observed : {false, true}) {
            Case c;
            c.memory.failed_site = Store;
            c.memory.prefix = prefix;
            c.enter();
            rejected([&] { c.run(observed); },
                     "failed pre-clear status publication stops before clear");
            check(c.backend.requests.size() == 1 && c.backend.requests[0].opcode == O::FnstswMemory16,
                  "a failed status store never issues FNCLEX");
            check(c.memory.peek(c.call.entry_esp - 8u) == (prefix == 0 ? 0xA1B2C3D4u : 0xA1B2C3E1u),
                  "only the completed low-byte prefix persists");
            c.status_is(0x9FE1u);
            check(c.cpu.reg(R::Esp).read() == c.call.entry_esp - 8u,
                  "failed publication leaves the actual prologue outstanding");
            rejected([&] { (void)c.cpu.reg(R::Eax).read(); },
                     "failed publication defines no return value");
        }
    for (bool fp_change : {false, true})
        for (bool observed : {false, true}) {
            Case c;
            c.memory.after_write = [&](U, U) {
                if (c.memory.site == Store) {
                    if (fp_change)
                        c.set(sw, 0x2222u);
                    else
                        c.flags.apply({1, 0, 0});
                }
            };
            c.enter();
            rejected([&] { c.run(observed); },
                     "post-publication live-state change makes the FNSTSW ticket stale");
            check(c.backend.requests.size() == 1 && c.memory.peek(c.call.entry_esp - 8u, 2) == 0x9FE1u,
                  "completed status bytes persist but FNCLEX is not reached");
            c.status_is(fp_change ? 0x2222u : 0x9FE1u);
            rejected([&] { (void)c.cpu.reg(R::Eax).read(); },
                     "stale publication cannot synthesize MOVSX or epilogue");
        }
    for (bool high_missing : {false, true}) {
        Case c;
        if (high_missing)
            c.input.high.reset();
        else
            c.input.low.reset();
        c.enter();
        rejected([&] { c.run(true); }, "FNSTSW requires both actual pre-clear status bytes");
        check(c.backend.requests.size() == 1, "missing status data never reaches FNCLEX");
        check(c.memory.peek(c.call.entry_esp - 8u) == 0xA1B2C3D4u,
              "no prepared status output replaces the old PUSH on missing input");
    }
    for (R reg : {R::Ebp, R::Ecx}) {
        Case c;
        c.cpu.reg(reg) = c.unavailable;
        c.enter();
        rejected([&] { c.run(true); }, "required physical PUSH input cannot be invented");
        check(c.backend.requests.empty(),
              "missing frame input rejects before either status instruction");
    }
    {
        Case c;
        c.backend.malformed_store = true;
        c.enter();
        rejected([&] { c.run(false); }, "wrong status output extent is rejected before publication");
        check(c.backend.requests.size() == 1 && c.memory.peek(c.call.entry_esp - 8u) == 0xA1B2C3D4u,
              "invalid status packet leaves original local bytes and never clears");
    }
    {
        Case c;
        c.backend.malformed_clear = true;
        c.enter();
        rejected([&] { c.run(false); }, "invalid FNCLEX packet cannot be committed or returned");
        check(c.backend.requests.size() == 2 && c.memory.peek(c.call.entry_esp - 8u, 2) == 0x9FE1u,
              "clear rejection retains preceding published pre-clear status");
        c.status_is(0x9FE1u);
    }
    {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == Store)
                c.cpu.define_register(R::Ebp, 0x200000u);
        };
        rejected([&] { c.run(true); }, "status output must remain within the supplied SS envelope");
        check(c.backend.requests.size() == 1,
              "out-of-envelope status publication never clears live status");
        c.status_is(0x9FE1u);
    }
    {
        Case c;
        const auto original = c.backend.action;
        c.backend.action = [&](const I& i, const CandidateNativeFpReadView& before) {
            original(i, before);
            if (i.opcode == O::Fnclex)
                c.flags.apply({1, 1, 0});
        };
        c.enter();
        rejected([&] { c.run(false); },
                 "state mutation during clear preparation invalidates that ticket");
        check(c.backend.requests.size() == 2 && c.memory.peek(c.call.entry_esp - 8u, 2) == 0x9FE1u,
              "stale clear retains the already published WORD");
        c.status_is(0x9FE1u);
        check(c.flags.read(1) == 1, "stale clear does not roll back an explicit current flag mutation");
    }
    constructed = false;
}

void failures_after_clear() {
    constructed = true;
    for (U mode : {0u, 1u, 2u}) {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == Reload) {
                const U token = c.cpu.reg(R::Ebp).read() - 4u;
                if (mode == 0)
                    c.memory.erase(token, 2);
                else if (mode == 1)
                    c.memory.short_site = Reload;
                else
                    c.memory.long_site = Reload;
            }
        };
        rejected([&] { c.run(true); },
                 "missing or wrong-size current MOVSX input fails after independent clear commit");
        check(c.backend.requests.size() == 2 && c.cpu.reg(R::Esp).read() == c.call.entry_esp - 8u,
              "later reload failure has not executed LEAVE");
        c.status_is(0x5A00u);
        rejected([&] { (void)c.cpu.reg(R::Eax).read(); }, "failed current WORD reload defines no EAX");
    }
    {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == Leave)
                c.memory.erase(c.cpu.reg(R::Ebp).read(), 4);
        };
        rejected([&] { c.run(true); }, "LEAVE still requires its current saved BP word");
        c.status_is(0x5A00u);
        check(c.cpu.reg(R::Eax).read() == 0xFFFF9FE1u &&
                  c.cpu.reg(R::Esp).read() == c.call.entry_esp - 4u,
              "saved-frame failure retains signed return value and completed LEAVE prefix");
    }
    for (bool missing : {false, true}) {
        Case c;
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == Ret) {
                if (missing)
                    c.memory.erase(c.call.entry_esp, 4);
                else
                    c.memory.put(c.call.entry_esp, 0xBAD0BAD0u);
            }
        };
        rejected([&] { c.run(true); },
                 "RET requires actual current return bytes matching the issued CALL");
        c.status_is(0x5A00u);
        check(c.cpu.reg(R::Esp).read() == c.call.entry_esp && c.cpu.reg(R::Eax).read() == 0xFFFF9FE1u,
              "bad RET retains completed frame restoration and signed pre-clear return");
    }
    {
        Case c;
        c.enter();
        c.cpu.define_register(R::Esp, c.call.entry_esp + 4u);
        rejected([&] { c.run(false); }, "wrong ordinary entry ESP rejects before source execution");
        check(c.backend.requests.empty() && c.memory.events.empty(),
              "entry mismatch reads no memory or FP input");
    }
    {
        Case c;
        c.enter();
        c.call.phase.invocation ^= 1u;
        rejected([&] { c.run(false); }, "foreign issued CALL identity is rejected");
        check(c.backend.requests.empty() && c.memory.events.empty(),
              "foreign entry has no source effects");
    }
    constructed = false;
}

void coverage() {
    const std::set<U> expected{0x42044924u, 0x42044926u, 0x42044927u, 0x42044929u, Store,
                               Clear,       Reload,      Leave,       Ret};
    check(normal_rows == expected,
          "successful observed paths equal all nine original instruction locations");
    for (U pc : constructed_rows)
        check(expected.contains(pc),
              "constructed guards and current-state changes add no unselected original instruction");
}
} // namespace status_clear_test

int main() {
    using namespace status_clear_test;
    try {
        stage = "pre-clear return and no-wait sparse anchors";
        anchors();
        stage = "current frame and saved WORD";
        current_state();
        stage = "failed publication and clear";
        failed_publication_and_clear();
        stage = "later failures retain clear";
        failures_after_clear();
        stage = "original row coverage";
        coverage();
        std::cout << "Status clear: " << checks << " checks passed; normal invocations "
                  << normal_modes[0] + normal_modes[1] << " (ordinary " << normal_modes[0]
                  << ", observed " << normal_modes[1] << "); constructed invocations "
                  << constructed_modes[0] + constructed_modes[1] << " (ordinary "
                  << constructed_modes[0] << ", observed " << constructed_modes[1]
                  << "); original rows " << normal_rows.size() << "; native execution 0\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Status clear " << stage << " after " << checks << ": " << error.what() << '\n';
        return 1;
    }
}
