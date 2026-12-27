#include "fc/runtime_math_report_native.hpp"
#include "fc/runtime_math_frame_report_native.hpp"
#include "fc/runtime_math_record_report_native.hpp"
#include "fc/runtime_math_helpers.hpp"
#include "fc/runtime_math_handler_enabled_native.hpp"
#include "fc/candidate_native_cookie.hpp"
#include <algorithm>
#include <array>
#include <bit>

#ifndef FC_RUNTIME_MATH_REPORT_TRACE
#define FC_RUNTIME_MATH_REPORT_TRACE(va, cpu, fp, conditions) ((void)0)
#endif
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

// The ordinary control entry retains its existing constructor interface but
// cannot reach either reporter. No dead external callback is exposed here.
class RejectingControlReporters final : public CandidateNativeMathReporterEffects {
public:
    void report_420454d7(const CandidateNativeMathReporterContext&) override {
        unsupported("math reporter control child reached an unrelated reporter");
    }

    void report_42027064(const CandidateNativeMathReporterContext&) override {
        unsupported("math reporter control child reached an unrelated reporter");
    }
};

struct ReportCommon {
    RuntimeMathHandleNativeComponents& handle;
    const RuntimeMathReportNativeOrigins& origins;
    RuntimeMathHandlerDispatchNativeBindings& handlers;
    const RuntimeMathErrorContextComposedSourceNativeComponents& error_context;
};

struct FrameBinding {
    RuntimeMathReportNativeUnresolvedCallBindings& binding;
};

struct FrameSource {
    RuntimeMathRecordReportNativeComponents& components;
};

void call_frame(FrameBinding route, const CandidateNativeCallBoundary& call,
                CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                CandidateNativeConditionState& flags) {
    CandidateNativeOpaqueFpCall joint(call, cpu, fp, flags);
    route.binding.unresolved_call_42027506(joint.context());
    joint.complete();
}

void call_frame(FrameSource route, const CandidateNativeCallBoundary& call,
                CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                CandidateNativeConditionState& flags) {
    report_runtime_math_frame_42027506_ordinary(call, cpu, fp, flags, route.components);
}

template <class FrameRoute> class MathReportSource {
    const CandidateNativeCallBoundary call;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    const ReportCommon c;
    const FrameRoute frame;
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
        auto prepared = fp.prepare_instruction(request, c.handle.numeric, flags);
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

    void child(U site, U target) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U captured_esp = stack.read();
        const auto nested = cpu.begin_call_with_captured_esp(site, 5u, captured_esp);
        switch (target) {
            case 0x42027286u:
                handle_runtime_math_result_42027286_ordinary(nested, cpu, fp, flags, c.handle);
                return;
            case 0x42027506u: {
                call_frame(frame, nested, cpu, fp, flags);
                return;
            }
            case 0x42044935u:
                update_runtime_math_control_42044935_ordinary(nested, cpu, fp, flags, c.handle.numeric,
                                                              rejecting);
                return;
            case 0x42041D25u:
                query_runtime_math_handler_enabled_42041d25_ordinary(nested, cpu, flags);
                return;
            case 0x42041D42u:
                dispatch_runtime_math_handler_42041d42_ordinary(nested, cpu, fp, flags, c.handlers);
                return;
            case 0x42027255u:
                set_runtime_math_error_code_42027255_ordinary(nested, cpu, fp, flags, c.error_context);
                return;
            case 0x41DA7C5Cu:
                check_candidate_cookie_with_abi_ordinary(nested, cpu, flags);
                return;
            default:
                unsupported("math reporter reached an unselected direct child");
        }
    }

public:
    MathReportSource(const CandidateNativeCallBoundary& issued, CandidateNativeAbiState& cpu,
                     CandidateNativeFpState& fp, CandidateNativeConditionState& flags, ReportCommon c,
                     FrameRoute frame)
        : call(issued), cpu(cpu), fp(fp), flags(flags), c(c), frame(frame) {
        (void)cpu.primitive_context(call);
        if (g(R::Esp) != call.entry_esp)
            unsupported("math reporter entry ESP differs from its issued CALL");
    }

    void run() {
        U pc = 0x42051423u;
        for (;;) {
            FC_RUNTIME_MATH_REPORT_TRACE(pc, cpu, fp, flags);
            switch (pc) {
                case 0x42051423u:
                    pc = 0x42051425u;
                    break;
                case 0x42051425u:
                    push_reg(R::Ebx);
                    pc = 0x42051426u;
                    break;
                case 0x42051426u:
                    copy(R::Ebx, R::Esp);
                    pc = 0x42051428u;
                    break;
                case 0x42051428u:
                    push_reg(R::Ecx);
                    pc = 0x42051429u;
                    break;
                case 0x42051429u:
                    push_reg(R::Ecx);
                    pc = 0x4205142Au;
                    break;
                case 0x4205142Au:
                    and_reg(R::Esp, 0xFFFFFFF0u);
                    pc = 0x4205142Du;
                    break;
                case 0x4205142Du:
                    set(R::Esp, arithmetic(g(R::Esp), 4u, true));
                    pc = 0x42051430u;
                    break;
                case 0x42051430u:
                    push_reg(R::Ebp);
                    pc = 0x42051431u;
                    break;
                case 0x42051431u:
                    set(R::Ebp, load(g(R::Ebx) + 4u, 4u, false));
                    pc = 0x42051434u;
                    break;
                case 0x42051434u:
                    store_reg(R::Esp, 4u, R::Ebp, true);
                    pc = 0x42051438u;
                    break;
                case 0x42051438u:
                    copy(R::Ebp, R::Esp);
                    pc = 0x4205143Au;
                    break;
                case 0x4205143Au:
                    set(R::Esp, arithmetic(g(R::Esp), 0x88u, false));
                    pc = 0x42051440u;
                    break;
                case 0x42051440u:
                    set(R::Eax, load(0x42262700u, 4u, false));
                    pc = 0x42051445u;
                    break;
                case 0x42051445u: {
                    xor_regs(R::Eax, R::Ebp);
                    pc = 0x42051447u;
                    break;
                }
                case 0x42051447u:
                    store_reg(R::Ebp, 0xFFFFFFFCu, R::Eax, true);
                    pc = 0x4205144Au;
                    break;
                case 0x4205144Au:
                    set(R::Eax, load(g(R::Ebx) + 0x10u, 4u, false));
                    pc = 0x4205144Du;
                    break;
                case 0x4205144Du:
                    push_reg(R::Esi);
                    pc = 0x4205144Eu;
                    break;
                case 0x4205144Eu:
                    set(R::Esi, load(g(R::Ebx) + 0xCu, 4u, false));
                    pc = 0x42051451u;
                    break;
                case 0x42051451u:
                    push_reg(R::Edi);
                    pc = 0x42051452u;
                    break;
                case 0x42051452u:
                    set(R::Ecx, load(g(R::Eax), 2u, false));
                    pc = 0x42051455u;
                    break;
                case 0x42051455u:
                    store_reg(R::Ebp, 0xFFFFFF7Cu, R::Ecx, true);
                    pc = 0x4205145Bu;
                    break;
                case 0x4205145Bu:
                    set(R::Eax, load(g(R::Esi), 4u, false));
                    pc = 0x4205145Du;
                    break;
                case 0x4205145Du:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x42051460u;
                    break;
                case 0x42051460u:
                    pc = zero() ? 0x42051491u : 0x42051462u;
                    break;
                case 0x42051462u:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x42051465u;
                    break;
                case 0x42051465u:
                    pc = zero() ? 0x4205148Du : 0x42051467u;
                    break;
                case 0x42051467u:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x4205146Au;
                    break;
                case 0x4205146Au:
                    pc = zero() ? 0x42051489u : 0x4205146Cu;
                    break;
                case 0x4205146Cu:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x4205146Fu;
                    break;
                case 0x4205146Fu:
                    pc = zero() ? 0x42051485u : 0x42051471u;
                    break;
                case 0x42051471u:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x42051474u;
                    break;
                case 0x42051474u:
                    pc = zero() ? 0x42051491u : 0x42051476u;
                    break;
                case 0x42051476u:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false, All & ~CF));
                    pc = 0x42051477u;
                    break;
                case 0x42051477u:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x4205147Au;
                    break;
                case 0x4205147Au:
                    pc = zero() ? 0x420514EDu : 0x4205147Cu;
                    break;
                case 0x4205147Cu:
                    set(R::Eax, arithmetic(g(R::Eax), 1u, false));
                    pc = 0x4205147Fu;
                    break;
                case 0x4205147Fu:
                    pc = zero() ? 0x42051481u : 0x420514EDu;
                    break;
                case 0x42051481u:
                    push_value(0x10u);
                    pc = 0x42051483u;
                    break;
                case 0x42051483u:
                    pc = 0x42051493u;
                    break;
                case 0x42051485u:
                    push_value(0x12u);
                    pc = 0x42051487u;
                    break;
                case 0x42051487u:
                    pc = 0x42051493u;
                    break;
                case 0x42051489u:
                    push_value(0x11u);
                    pc = 0x4205148Bu;
                    break;
                case 0x4205148Bu:
                    pc = 0x42051493u;
                    break;
                case 0x4205148Du:
                    push_value(4u);
                    pc = 0x4205148Fu;
                    break;
                case 0x4205148Fu:
                    pc = 0x42051493u;
                    break;
                case 0x42051491u:
                    push_value(8u);
                    pc = 0x42051493u;
                    break;
                case 0x42051493u:
                    pop_reg(R::Edi);
                    pc = 0x42051494u;
                    break;
                case 0x42051494u:
                    push_reg(R::Ecx);
                    pc = 0x42051495u;
                    break;
                case 0x42051495u:
                    set(R::Eax, g(R::Esi) + 0x18u);
                    pc = 0x42051498u;
                    break;
                case 0x42051498u:
                    push_reg(R::Eax);
                    pc = 0x42051499u;
                    break;
                case 0x42051499u:
                    push_reg(R::Edi);
                    pc = 0x4205149Au;
                    break;
                case 0x4205149Au:
                    child(pc, 0x42027286u);
                    pc = 0x4205149Fu;
                    break;
                case 0x4205149Fu:
                    set(R::Esp, arithmetic(g(R::Esp), 0xCu, true));
                    pc = 0x420514A2u;
                    break;
                case 0x420514A2u:
                    logical(g(R::Eax));
                    pc = 0x420514A4u;
                    break;
                case 0x420514A4u:
                    pc = zero() ? 0x420514A6u : 0x420514EDu;
                    break;
                case 0x420514A6u:
                    set(R::Ecx, load(g(R::Ebx) + 8u, 4u, false));
                    pc = 0x420514A9u;
                    break;
                case 0x420514A9u:
                    (void)arithmetic(g(R::Ecx), 0x10u, false);
                    pc = 0x420514ACu;
                    break;
                case 0x420514ACu:
                    pc = zero() ? 0x420514BEu : 0x420514AEu;
                    break;
                case 0x420514AEu:
                    (void)arithmetic(g(R::Ecx), 0x16u, false);
                    pc = 0x420514B1u;
                    break;
                case 0x420514B1u:
                    pc = zero() ? 0x420514BEu : 0x420514B3u;
                    break;
                case 0x420514B3u:
                    (void)arithmetic(g(R::Ecx), 0x1Du, false);
                    pc = 0x420514B6u;
                    break;
                case 0x420514B6u:
                    pc = zero() ? 0x420514BEu : 0x420514B8u;
                    break;
                case 0x420514B8u: {
                    const U token = g(R::Ebp) - 0x40u, value = load(token, 4u, true) & 0xFFFFFFFEu;
                    store(token, value, true);
                    logical(value);
                    pc = 0x420514BCu;
                    break;
                }
                case 0x420514BCu:
                    pc = 0x420514D0u;
                    break;
                case 0x420514BEu:
                    set(R::Eax, load(g(R::Ebp) - 0x40u, 4u, true));
                    pc = 0x420514C1u;
                    break;
                case 0x420514C1u:
                    instruction(pc, Op::Fld64, g(R::Esi) + 0x10u, 8u, 0u, false);
                    pc = 0x420514C4u;
                    break;
                case 0x420514C4u:
                    and_reg(R::Eax, 0xFFFFFFE3u);
                    pc = 0x420514C7u;
                    break;
                case 0x420514C7u:
                    or_reg(R::Eax, 3u);
                    pc = 0x420514CAu;
                    break;
                case 0x420514CAu:
                    instruction(pc, Op::Fstp64, g(R::Ebp) - 0x50u, 0u, 8u, true);
                    pc = 0x420514CDu;
                    break;
                case 0x420514CDu:
                    store_reg(R::Ebp, 0xFFFFFFC0u, R::Eax, true);
                    pc = 0x420514D0u;
                    break;
                case 0x420514D0u:
                    set(R::Eax, g(R::Esi) + 0x18u);
                    pc = 0x420514D3u;
                    break;
                case 0x420514D3u:
                    push_reg(R::Eax);
                    pc = 0x420514D4u;
                    break;
                case 0x420514D4u:
                    set(R::Eax, g(R::Esi) + 8u);
                    pc = 0x420514D7u;
                    break;
                case 0x420514D7u:
                    push_reg(R::Eax);
                    pc = 0x420514D8u;
                    break;
                case 0x420514D8u:
                    push_reg(R::Ecx);
                    pc = 0x420514D9u;
                    break;
                case 0x420514D9u:
                    push_reg(R::Edi);
                    pc = 0x420514DAu;
                    break;
                case 0x420514DAu:
                    set(R::Eax, g(R::Ebp) - 0x84u);
                    pc = 0x420514E0u;
                    break;
                case 0x420514E0u:
                    push_reg(R::Eax);
                    pc = 0x420514E1u;
                    break;
                case 0x420514E1u:
                    set(R::Eax, g(R::Ebp) - 0x80u);
                    pc = 0x420514E4u;
                    break;
                case 0x420514E4u:
                    push_reg(R::Eax);
                    pc = 0x420514E5u;
                    break;
                case 0x420514E5u:
                    child(pc, 0x42027506u);
                    pc = 0x420514EAu;
                    break;
                case 0x420514EAu:
                    set(R::Esp, arithmetic(g(R::Esp), 0x18u, true));
                    pc = 0x420514EDu;
                    break;
                case 0x420514EDu:
                    push_value(0xFFFFu);
                    pc = 0x420514F2u;
                    break;
                case 0x420514F2u:
                    push_memory(R::Ebp, 0xFFFFFF7Cu, true);
                    pc = 0x420514F8u;
                    break;
                case 0x420514F8u:
                    child(pc, 0x42044935u);
                    pc = 0x420514FDu;
                    break;
                case 0x420514FDu:
                    (void)arithmetic(load(g(R::Esi), 4u, false), 8u, false);
                    pc = 0x42051500u;
                    break;
                case 0x42051500u:
                    pop_reg(R::Ecx);
                    pc = 0x42051501u;
                    break;
                case 0x42051501u:
                    pop_reg(R::Ecx);
                    pc = 0x42051502u;
                    break;
                case 0x42051502u:
                    pc = zero() ? 0x42051518u : 0x42051504u;
                    break;
                case 0x42051504u:
                    child(pc, 0x42041D25u);
                    pc = 0x42051509u;
                    break;
                case 0x42051509u:
                    logical(cpu.reg(R::Eax).read_masked(0xFFu), 8u);
                    pc = 0x4205150Bu;
                    break;
                case 0x4205150Bu:
                    pc = zero() ? 0x42051518u : 0x4205150Du;
                    break;
                case 0x4205150Du:
                    push_reg(R::Esi);
                    pc = 0x4205150Eu;
                    break;
                case 0x4205150Eu:
                    child(pc, 0x42041D42u);
                    pc = 0x42051513u;
                    break;
                case 0x42051513u:
                    pop_reg(R::Ecx);
                    pc = 0x42051514u;
                    break;
                case 0x42051514u:
                    logical(g(R::Eax));
                    pc = 0x42051516u;
                    break;
                case 0x42051516u:
                    pc = zero() ? 0x42051518u : 0x42051520u;
                    break;
                case 0x42051518u:
                    push_memory(R::Esi, 0u, false);
                    pc = 0x4205151Au;
                    break;
                case 0x4205151Au:
                    child(pc, 0x42027255u);
                    pc = 0x4205151Fu;
                    break;
                case 0x4205151Fu:
                    pop_reg(R::Ecx);
                    pc = 0x42051520u;
                    break;
                case 0x42051520u:
                    set(R::Ecx, load(g(R::Ebp) - 4u, 4u, true));
                    pc = 0x42051523u;
                    break;
                case 0x42051523u:
                    pop_reg(R::Edi);
                    pc = 0x42051524u;
                    break;
                case 0x42051524u: {
                    xor_regs(R::Ecx, R::Ebp);
                    pc = 0x42051526u;
                    break;
                }
                case 0x42051526u:
                    pop_reg(R::Esi);
                    pc = 0x42051527u;
                    break;
                case 0x42051527u:
                    child(pc, 0x41DA7C5Cu);
                    pc = 0x4205152Cu;
                    break;
                case 0x4205152Cu:
                    copy(R::Esp, R::Ebp);
                    pc = 0x4205152Eu;
                    break;
                case 0x4205152Eu:
                    pop_reg(R::Ebp);
                    pc = 0x4205152Fu;
                    break;
                case 0x4205152Fu:
                    copy(R::Esp, R::Ebx);
                    pc = 0x42051531u;
                    break;
                case 0x42051531u:
                    pop_reg(R::Ebx);
                    pc = 0x42051532u;
                    break;
                case 0x42051532u:
                    cpu.return_from_closed(call.return_eip, 0);
                    return;
                default:
                    unsupported("math reporter reached an unselected local continuation");
            }
        }
    }
};
} // namespace

void report_runtime_math_42051423_ordinary(const CandidateNativeCallBoundary& call,
                                           CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                                           CandidateNativeConditionState& flags,
                                           RuntimeMathReportNativeComponents& c) {
    const ReportCommon common{c.handle, c.origins, c.handlers, c.error_context};
    MathReportSource<FrameBinding>(call, cpu, fp, flags, common, FrameBinding{c.frame_report}).run();
}

void report_runtime_math_42051423_ordinary(const CandidateNativeCallBoundary& call,
                                           CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                                           CandidateNativeConditionState& flags,
                                           RuntimeMathReportFrameSourceNativeComponents& c) {
    const ReportCommon common{c.handle, c.origins, c.handlers, c.error_context};
    MathReportSource<FrameSource>(call, cpu, fp, flags, common, FrameSource{c.record_report}).run();
}
} // namespace fc
