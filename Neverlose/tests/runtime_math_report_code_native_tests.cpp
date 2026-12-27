#include "fc/runtime_math_report_code_native.hpp"
#include "fc/candidate_native_fp.hpp"
#include <array>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <vector>

namespace code_test {
using namespace fc;
using U = std::uint32_t;
using R = CandidateNativeRegister;
constexpr U All = 0x8D5, Logical = 0x8C5, OldEbp = 0xABC12345, InitialEax = 0xDEADC0DE;
std::size_t checks{}, attempts{};
const char* stage = "unrun";
std::set<U> rows, constructed_rows, returns;
std::set<std::pair<U, U>> edges;
bool constructed{};
std::function<void(U)> active_trace;

void check(bool yes, const char* why) {
    ++checks;
    if (!yes)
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

struct FlagBits {
    U known{}, value{};
    bool operator==(const FlagBits&) const = default;
};

FlagBits flags_of(CandidateNativeConditionState& f) {
    FlagBits out;
    for (U bit : {1u, 4u, 0x10u, 0x40u, 0x80u, 0x800u})
        try {
            out.value |= f.read(bit);
            out.known |= bit;
        } catch (const UnsupportedCandidateNativeAbiPath&) {
        }
    return out;
}

struct Access {
    U at, count;
    bool operator==(const Access&) const = default;
};

struct Memory final : CandidateStorageEffects {
    std::map<U, std::uint8_t> cells;
    std::vector<std::uint8_t> buffer;
    std::vector<Access> reads, writes;
    U fault_read{}, read_kind{}, fault_write{}, prefix{};

    void put(U at, U value) {
        for (U n = 0; n < 4; ++n)
            cells[at + n] = std::uint8_t(value >> (n * 8));
    }

    U peek(U at) const {
        U out = 0;
        for (U n = 0; n < 4; ++n)
            out |= U(cells.at(at + n)) << (n * 8);
        return out;
    }

    std::span<std::uint8_t> bind_bytes(U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no unchecked binding");
    }

    std::span<const std::uint8_t> read_bytes(U at, U count) override {
        reads.push_back({at, count});
        buffer.clear();
        if (at == fault_read && read_kind == 3)
            throw UnsupportedCandidateNativeAbiPath("authored read failure");
        for (U n = 0; n < count; ++n) {
            if (!cells.contains(at + n))
                throw UnsupportedCandidateNativeAbiPath("missing actual byte");
            buffer.push_back(cells.at(at + n));
        }
        if (at == fault_read && read_kind == 1)
            buffer.pop_back();
        if (at == fault_read && read_kind == 2)
            buffer.push_back(0xEE);
        return buffer;
    }

    void write_bytes(U at, std::span<const std::uint8_t> bytes) override {
        writes.push_back({at, U(bytes.size())});
        const U count = at == fault_write ? prefix : U(bytes.size());
        for (U n = 0; n < count; ++n)
            cells[at + n] = bytes[n];
        if (at == fault_write)
            throw UnsupportedCandidateNativeAbiPath("authored partial checked store");
    }

    U allocate_41da7b7c(U) override { throw UnsupportedCandidateNativeAbiPath("no allocation"); }

    void copy_4200c9a0(U, U, U) override { throw UnsupportedCandidateNativeAbiPath("no copy"); }

    void dispose_41da7be5(U, U) override { throw UnsupportedCandidateNativeAbiPath("no disposal"); }

    void dispose_aligned_41da7bf3(U, U, U) override {
        throw UnsupportedCandidateNativeAbiPath("no disposal");
    }
};

struct Inputs final : CandidateNativeAbiInputs {
    U queries{};

    std::span<const std::uint8_t> stack_bytes_after_call(CandidateNativeCallPhase, U, U) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no opaque stack inputs");
    }

    U register_after_call(CandidateNativeCallPhase, R) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no opaque GP inputs");
    }

    U exception_chain_head_at_entry() override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no FS inputs");
    }

    U exception_chain_head_after_call(CandidateNativeCallPhase) override {
        ++queries;
        throw UnsupportedCandidateNativeAbiPath("no FS inputs");
    }
};

// Transcribed upfront literal outputs, frozen before candidate source existed.
constexpr std::array<U, 32> Results{0, 3, 4, 3, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1,
                                    5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5};
constexpr std::array<U, 32> Known{
    All,     Logical, All,     Logical, Logical, Logical, Logical, Logical, All,     All,     All,
    All,     All,     All,     All,     All,     Logical, Logical, Logical, Logical, Logical, Logical,
    Logical, Logical, Logical, Logical, Logical, Logical, Logical, Logical, Logical, Logical};

struct Case {
    Memory memory;
    Inputs inputs;
    CandidateNativeAbiState cpu;
    CandidateNativeConditionState flags;
    U pre, argument, last{};
    CandidateNativeCallBoundary call{};
    std::function<void(U)> on_row;

    explicit Case(U arg, U residue = 0)
        : cpu(memory, {0xF0000, 0x110000, "authored complete code helper stack"}, inputs, 9221),
          flags(9221), pre(0x100000 + residue), argument(arg) {
        memory.put(pre, arg);
        cpu.define_register(R::Esp, pre);
        cpu.define_register(R::Ebp, OldEbp);
        cpu.define_register(R::Eax, InitialEax);
        cpu.define_register(R::Ecx, 0x12345678);
        cpu.define_register(R::Edx, 0x87654321);
        cpu.define_register(R::Ebx, 0x13572468);
        cpu.define_register(R::Esi, 0x24681357);
        flags.apply({All, 0x895, 0});
    }

    void enter() {
        call = cpu.begin_call(0x420270CD, 5);
        memory.reads.clear();
        memory.writes.clear();
    }

    void run(bool observed);

    void quiet() {
        check(inputs.queries == 0, "call-free helper never acquires GP, stack phase or FS inputs");
        rejected([&] { (void)cpu.reg(R::Edi).read(); },
                 "hotpatch MOV EDI,EDI preserves unavailable metadata");
    }

    void final(U result, FlagBits conditions, U restored = OldEbp) {
        check(cpu.reg(R::Eax).read() == result, "literal EAX result");
        check(flags_of(flags) == conditions, "literal known and undefined arithmetic condition bits");
        check(cpu.reg(R::Esp).read() == pre && cpu.reg(R::Ebp).read() == restored,
              "actual current saved EBP and plain RET0");
        check(memory.peek(pre) == argument && memory.peek(pre - 4) == 0x420270D2,
              "formal remains caller owned and actual CALL cell unchanged");
        check(cpu.reg(R::Ecx).read() == 0x12345678 && cpu.reg(R::Edx).read() == 0x87654321 &&
                  cpu.reg(R::Ebx).read() == 0x13572468 && cpu.reg(R::Esi).read() == 0x24681357,
              "untouched GP values retained");
        quiet();
    }
};

void trace(U pc) {
    (constructed ? constructed_rows : rows).insert(pc);
    if (active_trace)
        active_trace(pc);
}
}

namespace fc {
void code_observed(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                   CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_REPORT_CODE_TRACE(pc, cpu, conditions) (::code_test::trace(pc))
#define decode_runtime_math_report_code_42027221_ordinary code_observed
#include "runtime_math_report_code_native.cpp"
#undef decode_runtime_math_report_code_42027221_ordinary
#undef FC_RUNTIME_MATH_REPORT_CODE_TRACE

namespace code_test {
void Case::run(bool observed) {
    ++attempts;
    last = 0;
    active_trace = [&](U pc) {
        if (!constructed && last)
            edges.insert({last, pc});
        last = pc;
        if (on_row)
            on_row(pc);
    };
    try {
        if (observed)
            fc::code_observed(call, cpu, flags);
        else
            fc::decode_runtime_math_report_code_42027221_ordinary(call, cpu, flags);
    } catch (...) {
        active_trace = {};
        throw;
    }
    active_trace = {};
    if (observed && !constructed)
        returns.insert(last);
}

void normal() {
    for (U n = 0; n < 32; ++n)
        for (U extra : {0u, 0xBEEF00D0u})
            for (bool observed : {false, true}) {
                Case c((n < 16 ? n : n + 16) | extra);
                c.enter();
                c.run(observed);
                c.final(Results[n], {Known[n], n == 0 ? 0x44u : 0u});
                const bool pushed = Results[n] == 2 || Results[n] == 3 || Results[n] == 5;
                std::vector<Access> expected{{c.pre, 4}};
                if (pushed)
                    expected.push_back({c.pre - 12, 4});
                expected.push_back({c.pre - 8, 4});
                expected.push_back({c.pre - 4, 4});
                check(c.memory.reads == expected, "ordered formal, current POP and RET reads");
                std::vector<Access> writes{{c.pre - 8, 4}};
                if (pushed)
                    writes.push_back({c.pre - 12, 4});
                check(c.memory.writes == writes && c.memory.peek(c.pre - 8) == OldEbp,
                      "only actual saved EBP and optional literal PUSH stores");
                if (pushed)
                    check(c.memory.peek(c.pre - 12) == Results[n],
                          "actual optional PUSH literal remains in backing");
            }
    for (U residue = 1; residue < 16; ++residue)
        for (bool observed : {false, true}) {
            Case c(0x20, residue);
            c.enter();
            c.run(observed);
            c.final(5, {Logical, 0});
        }
}

void current_write(Case& c, U at, U value) {
    const std::array<std::uint8_t, 4> bytes{std::uint8_t(value), std::uint8_t(value >> 8),
                                            std::uint8_t(value >> 16), std::uint8_t(value >> 24)};
    c.cpu.storage().write_bytes(at, bytes);
}

void live_words() {
    constructed = true;
    for (U arg : {0x20u, 4u, 1u}) {
        Case c(arg);
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x42027248)
                current_write(c, c.pre - 12, 9);
        };
        c.run(true);
        c.final(9, {Logical, 0});
        check(c.memory.peek(c.pre - 12) == 9,
              "POP EAX consumes current stack word rather than cached result");
    }
    for (U arg : {0x20u, 8u, 0u}) {
        Case c(arg);
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x42027249 || pc == 0x42027238 || pc == 0x42027253)
                current_write(c, c.pre - 8, 0x13572468);
        };
        c.run(true);
        c.final(arg == 0x20 ? 5u
                : arg == 8  ? 1u
                            : 0u,
                {arg == 0x20 ? Logical : All, arg == 0 ? 0x44u : 0u}, 0x13572468);
    }
    {
        Case c(0);
        c.enter();
        c.on_row = [&](U pc) {
            if (pc == 0x42027226) {
                current_write(c, c.pre, 0x20);
                c.argument = 0x20;
            }
        };
        c.run(true);
        c.final(5, {Logical, 0});
    }
    for (U arg : {0x20u, 8u, 0u})
        for (bool observed : {false, true}) {
            Case c(arg);
            c.enter();
            current_write(c, c.pre - 4, 0xBAD0BAD0);
            c.memory.reads.clear();
            c.memory.writes.clear();
            rejected([&] { c.run(observed); }, "RET checks actual current return word");
            check(c.cpu.reg(R::Esp).read() == c.pre - 4 && c.cpu.reg(R::Ebp).read() == OldEbp,
                  "failed RET retains completed POP and no ESP advance");
            check(c.memory.reads.back() == Access{c.pre - 4, 4},
                  "failed RET reads actual current four bytes");
            c.quiet();
        }
    constructed = false;
}

void checked_reads() {
    constructed = true;
    for (U kind = 0; kind < 4; ++kind)
        for (bool observed : {false, true}) {
            Case c(0x20);
            c.enter();
            if (kind == 0)
                c.memory.cells.erase(c.pre + 3);
            else {
                c.memory.fault_read = c.pre;
                c.memory.read_kind = kind;
            }
            rejected([&] { c.run(observed); },
                     "missing, short, oversized or failed full DWORD formal stops at MOV");
            check(c.memory.reads == std::vector<Access>{{c.pre, 4}} &&
                      c.memory.writes == std::vector<Access>{{c.pre - 8, 4}},
                  "formal failure retains only saved EBP store and one attempted formal read");
            check(c.cpu.reg(R::Esp).read() == c.pre - 8 && c.cpu.reg(R::Ebp).read() == c.pre - 8 &&
                      c.cpu.reg(R::Eax).read() == InitialEax,
                  "formal failure has no result or invented epilogue");
            check(flags_of(c.flags) == FlagBits{All, 0x895} && c.memory.peek(c.pre - 8) == OldEbp,
                  "failed MOV preserves initial flags and actual saved value");
            c.quiet();
        }
    constructed = false;
}

void push_prefixes() {
    constructed = true;
    for (bool optional : {false, true})
        for (U arg : optional ? std::vector<U>{0x20, 4, 1} : std::vector<U>{0x20})
            for (U prefix = 0; prefix < 4; ++prefix)
                for (bool observed : {false, true}) {
                    Case c(arg);
                    c.enter();
                    const U at = optional ? c.pre - 12 : c.pre - 8;
                    for (U n = 0; n < 4; ++n)
                        c.memory.cells[at + n] = 0xEE;
                    c.memory.fault_write = at;
                    c.memory.prefix = prefix;
                    rejected([&] { c.run(observed); },
                             "checked PUSH preserves completed backing byte prefix before failure");
                    const U value = optional ? (arg == 0x20 ? 5u : arg == 4 ? 2u : 3u) : OldEbp;
                    for (U n = 0; n < 4; ++n)
                        check(c.memory.cells.at(at + n) ==
                                  (n < prefix ? std::uint8_t(value >> (n * 8)) : std::uint8_t(0xEE)),
                              "exact partial PUSH little endian bytes with untouched suffix");
                    check(c.cpu.reg(R::Esp).read() == (optional ? c.pre - 8 : c.pre - 4),
                          "failed PUSH does not publish decremented ESP");
                    check(c.cpu.reg(R::Ebp).read() == (optional ? c.pre - 8 : OldEbp),
                          "failed PUSH retains exact preceding frame setup");
                    check(c.cpu.reg(R::Eax).read() == (optional ? arg : InitialEax),
                          "failed PUSH writes no cached EAX result");
                    check(flags_of(c.flags) == (optional ? FlagBits{Logical, 0} : FlagBits{All, 0x895}),
                          "failed PUSH retains exact preceding flags");
                    check(c.memory.writes.size() == (optional ? 2u : 1u) &&
                              c.memory.reads ==
                                  (optional ? std::vector<Access>{{c.pre, 4}} : std::vector<Access>{}),
                          "failed PUSH has exact reached read/write prefix and no POP or RET");
                    if (optional)
                        check(c.memory.peek(c.pre - 8) == OldEbp,
                              "earlier completed saved EBP survives later PUSH failure");
                    c.quiet();
                }
    constructed = false;
}

void call_identity() {
    constructed = true;
    {
        Case c(0);
        c.enter();
        auto foreign = c.call;
        foreign.phase.invocation ^= 1;
        ++attempts;
        rejected(
            [&] { fc::decode_runtime_math_report_code_42027221_ordinary(foreign, c.cpu, c.flags); },
            "foreign issued call rejected before source work");
        check(c.memory.reads.empty() && c.memory.writes.empty(),
              "foreign call causes no stack consumption");
    }
    {
        Case c(0);
        c.enter();
        c.cpu.define_register(R::Esp, c.pre);
        rejected([&] { c.run(false); }, "wrong entry ESP rejected before source work");
        check(c.memory.reads.empty() && c.memory.writes.empty(),
              "wrong entry ESP causes no stack consumption");
    }
    constructed = false;
}

void coverage();
}

#include "runtime_math_report_code_native_coverage.inc"

int main() {
    using namespace code_test;
    try {
        stage = "literal vectors and residues";
        normal();
        stage = "current physical words";
        live_words();
        stage = "checked formal reads";
        checked_reads();
        stage = "checked PUSH prefixes";
        push_prefixes();
        stage = "issued call identity";
        call_identity();
        stage = "coverage";
        coverage();
        std::cout << "Report-code helper: " << checks << " checks; " << attempts << " attempts; "
                  << rows.size() << " ordinary PCs; " << edges.size() << " ordinary edges; "
                  << returns.size() << " RETs; native0\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Report-code " << stage << " after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
