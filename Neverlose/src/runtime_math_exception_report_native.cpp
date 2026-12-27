#include "fc/runtime_math_exception_report_native.hpp"
#include "fc/runtime_math_helpers.hpp"

#ifndef FC_RUNTIME_MATH_EXCEPTION_REPORT_TRACE
#define FC_RUNTIME_MATH_EXCEPTION_REPORT_TRACE(va, cpu, fp, conditions) ((void)0)
#endif
#include <algorithm>
#include <array>
#include <bit>

namespace fc {
namespace {
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using B = CandidateNativeFpBytes;
using Op = CandidateNativeFpOpcode;
constexpr U CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800, All = 0x8D5;

[[noreturn]] void unsupported(const char* reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}

// The existing control API retains a constructor-only reporter parameter.
// This fixed child cannot reach either reporter; no external dead binding.
class RejectingControlReporters final : public CandidateNativeMathReporterEffects {
public:
    void report_420454d7(const CandidateNativeMathReporterContext&) override {
        unsupported("ordinary report control child reached an unrelated reporter");
    }

    void report_42027064(const CandidateNativeMathReporterContext&) override {
        unsupported("ordinary report control child reached an unrelated reporter");
    }
};

class ExceptionReportSource {
    const CandidateNativeCallBoundary call;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    RuntimeMathExceptionReportNativeComponents& c;
    RejectingControlReporters rejecting;

    U g(R reg) { return cpu.reg(reg).read(); }

    void set(R reg, U value) { cpu.define_register(reg, value); }

    void copy(R destination, R source) { cpu.reg(destination) = cpu.reg(source); }

    B capture(U token, U count, bool stack) {
        const auto bytes =
            stack ? cpu.read_stack_bytes(token, count) : cpu.storage().read_bytes(token, count);
        if (bytes.size() != count || count > 16u)
            unsupported("math reporter memory operand has an incorrect extent");
        B value{};
        value.size = static_cast<std::uint8_t>(count);
        std::copy_n(bytes.begin(), count, value.bytes.begin());
        return value;
    }

    U load(U token, U count, bool stack) {
        const B bytes = capture(token, count, stack);
        U value = 0;
        for (U k = 0; k < count; ++k)
            value |= U(bytes.bytes[k]) << (8u * k);
        return value;
    }

    void store(U token, U value, bool stack) {
        std::array<std::uint8_t, 4> bytes{};
        for (U k = 0; k < 4u; ++k)
            bytes[k] = static_cast<std::uint8_t>(value >> (8u * k));
        if (stack)
            cpu.write_stack_bytes(token, bytes);
        else
            cpu.storage().write_bytes(token, bytes);
    }

    void store_reg(R base, U displacement, R source, bool stack) {
        // Snapshot both input slots before either callback-backed acquisition.
        const CandidateNativeDeferredWord address(cpu.reg(base)), value(cpu.reg(source));
        const U token = address.read() + displacement, captured = value.read();
        store(token, captured, stack);
    }

    void xor_regs(R destination, R source) {
        const CandidateNativeDeferredWord left(cpu.reg(destination)), right(cpu.reg(source));
        const U captured_left = left.read(), captured_right = right.read();
        const U value = captured_left ^ captured_right;
        set(destination, value);
        logical(value);
    }

    void push_reg(R reg) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp)), source(cpu.reg(reg));
        const U captured_esp = stack.read(), value = source.read();
        cpu.push_word_with_captured_esp(captured_esp, value);
    }

    void push_value(U value) {
        const U captured_esp = g(R::Esp);
        cpu.push_word_with_captured_esp(captured_esp, value);
    }

    void push_memory(R base, U displacement, bool stack_operand) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp)), address(cpu.reg(base));
        const U captured_esp = stack.read(), token = address.read() + displacement;
        const U value = load(token, 4u, stack_operand);
        cpu.push_word_with_captured_esp(captured_esp, value);
    }

    void pop_reg(R reg) {
        const U value = cpu.pop_word();
        set(reg, value);
    }

    void logical(U value, U width = 32u) {
        const U mask = width == 32u ? 0xFFFFFFFFu : 0xFFu;
        value &= mask;
        flags.apply({All & ~AF,
                     (value == 0 ? ZF : 0) | ((value & (U(1) << (width - 1u))) ? SF : 0) |
                         ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0),
                     AF});
    }

    U arithmetic(U left, U right, bool addition, U written = All) {
        const U value = addition ? left + right : left - right;
        const bool carry = addition ? W(left) + right > 0xFFFFFFFFu : left < right;
        const bool overflow = addition ? ((~(left ^ right) & (left ^ value) & 0x80000000u) != 0)
                                       : (((left ^ right) & (left ^ value) & 0x80000000u) != 0);
        const U bits = (carry ? CF : 0) | (overflow ? OF : 0) | (value == 0 ? ZF : 0) |
                       ((value & 0x80000000u) ? SF : 0) | ((left ^ right ^ value) & AF) |
                       ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0);
        flags.apply({written, bits & written, 0});
        return value;
    }

    bool zero() { return (flags.read(ZF) & ZF) != 0; }

    void and_reg(R reg, U mask) {
        const U value = cpu.reg(reg).read_masked(mask) & mask;
        set(reg, value);
        logical(value);
    }

    void or_reg(R reg, U bits) {
        const U value = cpu.reg(reg).read_masked(~bits) | bits;
        set(reg, value);
        logical(value);
    }

    void instruction(U site, Op opcode, U token, U input, U output, bool stack) {
        CandidateNativeFpInstruction request{};
        request.opcode = opcode;
        if (input) {
            request.operand_kind = CandidateNativeFpOperandKind::CapturedMemory;
            request.captured_operand = capture(token, input, stack);
        }
        request.origin = c.origins.origin_for_x87_instruction(site);
        request.origin.evidence_instruction = site;
        request.origin.memory_token = token;
        auto prepared = fp.prepare_instruction(request, c.numeric, flags);
        const auto completion = prepared.completion();
        if (prepared.writeback() == CandidateNativeFpWriteback::Produced) {
            const auto value = prepared.result_bytes();
            if (!output ||
                prepared.result_destination() != CandidateNativeFpResultDestination::MemoryOperand ||
                value.size != output)
                unsupported("math reporter FP output has an incorrect role or extent");
            if (stack)
                cpu.write_stack_bytes(token, {value.bytes.data(), value.size});
            else
                cpu.storage().write_bytes(token, {value.bytes.data(), value.size});
        }
        fp.commit_instruction(prepared, flags);
        if (completion == CandidateNativeFpCompletion::ExceptionDelivered)
            unsupported(
                "math reporter FP exception delivered; native continuation is outside ordinary source");
    }

    void and_memory(R base, U displacement, U mask, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement;
        // Even AND[mem],0 retains the exact checked read before any write.
        const U prior = load(token, 4u, stack), value = prior & mask;
        store(token, value, stack);
        logical(value);
    }

    void store_immediate(R base, U displacement, U value, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement;
        store(token, value, stack);
    }

    void compare_indexed(R index, U scale, U displacement, R source) {
        // Snapshot index and comparison source before either acquisition.
        const CandidateNativeDeferredWord captured_index(cpu.reg(index)), right(cpu.reg(source));
        const U token = captured_index.read() * scale + displacement;
        const U left = load(token, 4u, false), captured_right = right.read();
        (void)arithmetic(left, captured_right, false);
    }

    bool less_signed() {
        const U bits = flags.read(SF | OF);
        return ((bits & SF) != 0) != ((bits & OF) != 0);
    }

    void child(U site, U target) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U captured_esp = stack.read();
        const auto nested = cpu.begin_call_with_captured_esp(site, 5u, captured_esp);
        switch (target) {
            case 0x42044935u:
                update_runtime_math_control_42044935_ordinary(nested, cpu, fp, flags, c.numeric,
                                                              rejecting);
                return;
            case 0x42027255u:
                set_runtime_math_error_code_42027255_ordinary(nested, cpu, fp, flags, c.error_context);
                return;
            case 0x42041D42u:
                dispatch_runtime_math_handler_42041d42_ordinary(nested, cpu, fp, flags, c.handlers);
                return;

            default:
                unsupported("ordinary report reached an unselected direct child");
        }
    }

public:
    ExceptionReportSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                          CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                          RuntimeMathExceptionReportNativeComponents& c)
        : call(call), cpu(cpu), fp(fp), flags(flags), c(c) {
        (void)cpu.primitive_context(call);
        if (g(R::Esp) != call.entry_esp)
            unsupported("ordinary report entry ESP differs from issued CALL");
    }

    void run() {
        U pc = 0x42027529u;
        for (;;) {
            FC_RUNTIME_MATH_EXCEPTION_REPORT_TRACE(pc, cpu, fp, flags);
            switch (pc) {
                case 0x42027529u:
                    pc = 0x4202752Bu;
                    break;
                case 0x4202752Bu:
                    push_reg(R::Ebp);
                    pc = 0x4202752Cu;
                    break;
                case 0x4202752Cu:
                    copy(R::Ebp, R::Esp);
                    pc = 0x4202752Eu;
                    break;
                case 0x4202752Eu:
                    set(R::Ecx, load(g(R::Ebp) + 0xCu, 4u, true));
                    pc = 0x42027531u;
                    break;
                case 0x42027531u:
                    set(R::Esp, arithmetic(g(R::Esp), 0x20u, false));
                    pc = 0x42027534u;
                    break;
                case 0x42027534u:
                    set(R::Eax, 0);
                    logical(0);
                    pc = 0x42027536u;
                    break;
                case 0x42027536u:
                    compare_indexed(R::Eax, 0x8u, 0x42165300u, R::Ecx);
                    pc = 0x4202753Du;
                    break;
                case 0x4202753Du:
                    pc = zero() ? 0x42027566u : 0x4202753Fu;
                    break;
                case 0x4202753Fu:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, true, All & ~CF));
                    pc = 0x42027540u;
                    break;
                case 0x42027540u:
                    (void)arithmetic(g(R::Eax), 0x1Du, false);
                    pc = 0x42027543u;
                    break;
                case 0x42027543u:
                    pc = less_signed() ? 0x42027536u : 0x42027545u;
                    break;
                case 0x42027545u:
                    and_memory(R::Ebp, 0xFFFFFFE4u, 0x0u, true);
                    pc = 0x42027549u;
                    break;
                case 0x42027549u:
                    push_value(0xFFFFu);
                    pc = 0x4202754Eu;
                    break;
                case 0x4202754Eu:
                    push_memory(R::Ebp, 0x28u, true);
                    pc = 0x42027551u;
                    break;
                case 0x42027551u:
                    child(pc, 0x42044935u);
                    pc = 0x42027556u;
                    break;
                case 0x42027556u:
                    push_memory(R::Ebp, 0x8u, true);
                    pc = 0x42027559u;
                    break;
                case 0x42027559u:
                    child(pc, 0x42027255u);
                    pc = 0x4202755Eu;
                    break;
                case 0x4202755Eu:
                    instruction(pc, Op::Fld64, g(R::Ebp) + 0x20u, 8u, 0u, true);
                    pc = 0x42027561u;
                    break;
                case 0x42027561u:
                    set(R::Esp, arithmetic(g(R::Esp), 0xCu, true));
                    pc = 0x42027564u;
                    break;
                case 0x42027564u:
                    copy(R::Esp, R::Ebp);
                    pop_reg(R::Ebp);
                    pc = 0x42027565u;
                    break;
                case 0x42027565u:
                    cpu.return_from_closed(call.return_eip, 0);
                    return;
                case 0x42027566u:
                    set(R::Eax, load(g(R::Eax) * 0x8u + 0x42165304u, 4u, false));
                    pc = 0x4202756Du;
                    break;
                case 0x4202756Du:
                    store_reg(R::Ebp, 0xFFFFFFE4u, R::Eax, true);
                    pc = 0x42027570u;
                    break;
                case 0x42027570u:
                    logical(g(R::Eax));
                    pc = 0x42027572u;
                    break;
                case 0x42027572u:
                    pc = zero() ? 0x42027549u : 0x42027574u;
                    break;
                case 0x42027574u:
                    set(R::Eax, load(g(R::Ebp) + 0x10u, 4u, true));
                    pc = 0x42027577u;
                    break;
                case 0x42027577u:
                    store_reg(R::Ebp, 0xFFFFFFE8u, R::Eax, true);
                    pc = 0x4202757Au;
                    break;
                case 0x4202757Au:
                    set(R::Eax, load(g(R::Ebp) + 0x14u, 4u, true));
                    pc = 0x4202757Du;
                    break;
                case 0x4202757Du:
                    store_reg(R::Ebp, 0xFFFFFFECu, R::Eax, true);
                    pc = 0x42027580u;
                    break;
                case 0x42027580u:
                    set(R::Eax, load(g(R::Ebp) + 0x18u, 4u, true));
                    pc = 0x42027583u;
                    break;
                case 0x42027583u:
                    store_reg(R::Ebp, 0xFFFFFFF0u, R::Eax, true);
                    pc = 0x42027586u;
                    break;
                case 0x42027586u:
                    set(R::Eax, load(g(R::Ebp) + 0x1Cu, 4u, true));
                    pc = 0x42027589u;
                    break;
                case 0x42027589u:
                    push_reg(R::Esi);
                    pc = 0x4202758Au;
                    break;
                case 0x4202758Au:
                    set(R::Esi, load(g(R::Ebp) + 0x8u, 4u, true));
                    pc = 0x4202758Du;
                    break;
                case 0x4202758Du:
                    store_reg(R::Ebp, 0xFFFFFFF4u, R::Eax, true);
                    pc = 0x42027590u;
                    break;
                case 0x42027590u:
                    set(R::Eax, load(g(R::Ebp) + 0x20u, 4u, true));
                    pc = 0x42027593u;
                    break;
                case 0x42027593u:
                    push_value(0xFFFFu);
                    pc = 0x42027598u;
                    break;
                case 0x42027598u:
                    push_memory(R::Ebp, 0x28u, true);
                    pc = 0x4202759Bu;
                    break;
                case 0x4202759Bu:
                    store_reg(R::Ebp, 0xFFFFFFF8u, R::Eax, true);
                    pc = 0x4202759Eu;
                    break;
                case 0x4202759Eu:
                    set(R::Eax, load(g(R::Ebp) + 0x24u, 4u, true));
                    pc = 0x420275A1u;
                    break;
                case 0x420275A1u:
                    store_reg(R::Ebp, 0xFFFFFFE0u, R::Esi, true);
                    pc = 0x420275A4u;
                    break;
                case 0x420275A4u:
                    store_reg(R::Ebp, 0xFFFFFFFCu, R::Eax, true);
                    pc = 0x420275A7u;
                    break;
                case 0x420275A7u:
                    child(pc, 0x42044935u);
                    pc = 0x420275ACu;
                    break;
                case 0x420275ACu:
                    set(R::Eax, g(R::Ebp) + 0xFFFFFFE0u);
                    pc = 0x420275AFu;
                    break;
                case 0x420275AFu:
                    push_reg(R::Eax);
                    pc = 0x420275B0u;
                    break;
                case 0x420275B0u:
                    child(pc, 0x42041D42u);
                    pc = 0x420275B5u;
                    break;
                case 0x420275B5u:
                    set(R::Esp, arithmetic(g(R::Esp), 0xCu, true));
                    pc = 0x420275B8u;
                    break;
                case 0x420275B8u:
                    logical(g(R::Eax));
                    pc = 0x420275BAu;
                    break;
                case 0x420275BAu:
                    pc = !zero() ? 0x420275C3u : 0x420275BCu;
                    break;
                case 0x420275BCu:
                    push_reg(R::Esi);
                    pc = 0x420275BDu;
                    break;
                case 0x420275BDu:
                    child(pc, 0x42027255u);
                    pc = 0x420275C2u;
                    break;
                case 0x420275C2u:
                    pop_reg(R::Ecx);
                    pc = 0x420275C3u;
                    break;
                case 0x420275C3u:
                    instruction(pc, Op::Fld64, g(R::Ebp) + 0xFFFFFFF8u, 8u, 0u, true);
                    pc = 0x420275C6u;
                    break;
                case 0x420275C6u:
                    pop_reg(R::Esi);
                    pc = 0x420275C7u;
                    break;
                case 0x420275C7u:
                    copy(R::Esp, R::Ebp);
                    pop_reg(R::Ebp);
                    pc = 0x420275C8u;
                    break;
                case 0x420275C8u:
                    cpu.return_from_closed(call.return_eip, 0);
                    return;
                default:
                    unsupported("ordinary report leaves selected local instruction rows");
            }
        }
    }
};
} // namespace

void report_runtime_math_exception_42027529_ordinary(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& flags, RuntimeMathExceptionReportNativeComponents& components) {
    ExceptionReportSource(call, cpu, fp, flags, components).run();
}
} // namespace fc
