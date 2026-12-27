#include "fc/runtime_math_report_code_native.hpp"
#include "fc/candidate_native_fp.hpp"
#include <bit>

#ifndef FC_RUNTIME_MATH_REPORT_CODE_TRACE
#define FC_RUNTIME_MATH_REPORT_CODE_TRACE(va, cpu, conditions) ((void)0)
#endif
namespace fc {
namespace {
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
constexpr U CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800, All = 0x8D5;

class ReportCodeSource {
    const CandidateNativeCallBoundary call;
    CandidateNativeAbiState& cpu;
    CandidateNativeConditionState& flags;

    U g(R r) { return cpu.reg(r).read(); }

    void set(R r, U v) { cpu.define_register(r, v); }

    void push_reg(R r) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp)), source(cpu.reg(r));
        const U sp = stack.read(), value = source.read();
        cpu.push_word_with_captured_esp(sp, value);
    }

    void push_value(U value) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        cpu.push_word_with_captured_esp(stack.read(), value);
    }

    void pop_reg(R r) {
        const U value = cpu.pop_word();
        set(r, value);
    }

    U load(U token) {
        const auto bytes = cpu.read_stack_bytes(token, 4);
        if (bytes.size() != 4)
            throw UnsupportedCandidateNativeAbiPath("report-code requires one exact stack DWORD");
        U value = 0;
        for (U k = 0; k < 4; ++k)
            value |= U(bytes[k]) << (8 * k);
        return value;
    }

    void logical(U value, U width = 32) {
        value &= width == 32 ? 0xFFFFFFFFu : 0xFFu;
        flags.apply({All & ~AF,
                     (value == 0 ? ZF : 0) | ((value & (U(1) << (width - 1))) ? SF : 0) |
                         ((std::popcount(value & 255u) % 2 == 0) ? PF : 0),
                     AF});
    }

    U add(U left, U right, U written = All) {
        const U value = left + right;
        const U bits = (W(left) + right > 0xFFFFFFFFu ? CF : 0) |
                       ((~(left ^ right) & (left ^ value) & 0x80000000u) ? OF : 0) |
                       (value == 0 ? ZF : 0) | ((value & 0x80000000u) ? SF : 0) |
                       ((left ^ right ^ value) & AF) |
                       ((std::popcount(value & 255u) % 2 == 0) ? PF : 0);
        flags.apply({written, bits & written, 0});
        return value;
    }

    void test_al(U mask) {
        const CandidateNativeDeferredWord value(cpu.reg(R::Eax));
        logical(value.read_masked(mask) & mask, 8);
    }

    bool zero() { return (flags.read(ZF) & ZF) != 0; }

public:
    ReportCodeSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                     CandidateNativeConditionState& flags)
        : call(call), cpu(cpu), flags(flags) {
        (void)cpu.primitive_context(call);
        if (g(R::Esp) != call.entry_esp)
            throw UnsupportedCandidateNativeAbiPath("report-code entry ESP differs from issued CALL");
    }

    void run() {
        U pc = 0x42027221u;
        for (;;) {
            FC_RUNTIME_MATH_REPORT_CODE_TRACE(pc, cpu, flags);
            switch (pc) {
                case 0x42027221u:
                    pc = 0x42027223u;
                    break;
                case 0x42027223u:
                    push_reg(R::Ebp);
                    pc = 0x42027224u;
                    break;
                case 0x42027224u:
                    cpu.reg(R::Ebp) = cpu.reg(R::Esp);
                    pc = 0x42027226u;
                    break;
                case 0x42027226u:
                    set(R::Eax, load(g(R::Ebp) + 8u));
                    pc = 0x42027229u;
                    break;
                case 0x42027229u:
                    test_al(0x20u);
                    pc = 0x4202722Bu;
                    break;
                case 0x4202722Bu:
                    pc = zero() ? 0x42027231u : 0x4202722Du;
                    break;
                case 0x4202722Du:
                    push_value(5u);
                    pc = 0x4202722Fu;
                    break;
                case 0x4202722Fu:
                    pc = 0x42027248u;
                    break;
                case 0x42027231u:
                    test_al(8u);
                    pc = 0x42027233u;
                    break;
                case 0x42027233u:
                    pc = zero() ? 0x4202723Au : 0x42027235u;
                    break;
                case 0x42027235u:
                    set(R::Eax, 0);
                    logical(0);
                    pc = 0x42027237u;
                    break;
                case 0x42027237u:
                    set(R::Eax, add(g(R::Eax), 1u, All & ~CF));
                    pc = 0x42027238u;
                    break;
                case 0x42027238u:
                    pop_reg(R::Ebp);
                    pc = 0x42027239u;
                    break;
                case 0x42027239u:
                    cpu.return_from_closed(call.return_eip, 0);
                    return;
                case 0x4202723Au:
                    test_al(4u);
                    pc = 0x4202723Cu;
                    break;
                case 0x4202723Cu:
                    pc = zero() ? 0x42027242u : 0x4202723Eu;
                    break;
                case 0x4202723Eu:
                    push_value(2u);
                    pc = 0x42027240u;
                    break;
                case 0x42027240u:
                    pc = 0x42027248u;
                    break;
                case 0x42027242u:
                    test_al(1u);
                    pc = 0x42027244u;
                    break;
                case 0x42027244u:
                    pc = zero() ? 0x4202724Bu : 0x42027246u;
                    break;
                case 0x42027246u:
                    push_value(3u);
                    pc = 0x42027248u;
                    break;
                case 0x42027248u:
                    pop_reg(R::Eax);
                    pc = 0x42027249u;
                    break;
                case 0x42027249u:
                    pop_reg(R::Ebp);
                    pc = 0x4202724Au;
                    break;
                case 0x4202724Au:
                    cpu.return_from_closed(call.return_eip, 0);
                    return;
                case 0x4202724Bu:
                    set(R::Eax, cpu.reg(R::Eax).read_masked(0xFFu));
                    pc = 0x4202724Eu;
                    break;
                case 0x4202724Eu: {
                    const U value = cpu.reg(R::Eax).read_masked(2u) & 2u;
                    set(R::Eax, value);
                    logical(value);
                    pc = 0x42027251u;
                    break;
                }
                case 0x42027251u: {
                    const CandidateNativeDeferredWord operand(cpu.reg(R::Eax));
                    const U value = operand.read();
                    set(R::Eax, add(value, value));
                    pc = 0x42027253u;
                    break;
                }
                case 0x42027253u:
                    pop_reg(R::Ebp);
                    pc = 0x42027254u;
                    break;
                case 0x42027254u:
                    cpu.return_from_closed(call.return_eip, 0);
                    return;
                default:
                    throw UnsupportedCandidateNativeAbiPath("report-code leaves selected29 rows");
            }
        }
    }
};
} // namespace

void decode_runtime_math_report_code_42027221_ordinary(const CandidateNativeCallBoundary& call,
                                                       CandidateNativeAbiState& cpu,
                                                       CandidateNativeConditionState& conditions) {
    ReportCodeSource(call, cpu, conditions).run();
}
} // namespace fc
