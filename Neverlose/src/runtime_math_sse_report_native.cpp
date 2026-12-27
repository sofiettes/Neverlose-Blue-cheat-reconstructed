#include "fc/runtime_math_sse_report_native.hpp"
#include <algorithm>
#include <array>
#include <bit>

#ifndef FC_RUNTIME_MATH_SSE_REPORT_TRACE
#define FC_RUNTIME_MATH_SSE_REPORT_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using B = CandidateNativeFpBytes;
using Op = CandidateNativeFpOpcode;
constexpr U CF = 1u, PF = 4u, AF = 0x10u, ZF = 0x40u, SF = 0x80u, OF = 0x800u, All = 0x8D5u;

[[noreturn]] void reject(const char* reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}

class SseReportSource {
    const CandidateNativeCallBoundary entered;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    RuntimeMathSseReportNativeComponents& c;

    void set(R reg, U value) { cpu.define_register(reg, value); }

    B capture(U token, U width, bool stack) {
        const auto bytes =
            stack ? cpu.read_stack_bytes(token, width) : cpu.storage().read_bytes(token, width);
        if (bytes.size() != width || width > 16u)
            reject("selector reporter operand has an incorrect extent");
        B value{};
        value.size = std::uint8_t(width);
        std::copy_n(bytes.begin(), width, value.bytes.begin());
        return value;
    }

    U load(U token, bool stack) {
        const auto bytes = capture(token, 4u, stack);
        U value = 0;
        for (U byte = 0; byte < 4u; ++byte)
            value |= U(bytes.bytes[byte]) << (8u * byte);
        return value;
    }

    void store(U token, U value, bool stack) {
        std::array<std::uint8_t, 4> bytes{};
        for (U byte = 0; byte < 4u; ++byte)
            bytes[byte] = std::uint8_t(value >> (8u * byte));
        if (stack)
            cpu.write_stack_bytes(token, bytes);
        else
            cpu.storage().write_bytes(token, bytes);
    }

    void load_reg(R destination, R base, U displacement, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement, value = load(token, stack);
        set(destination, value);
    }

    void store_reg(R base, U displacement, R source, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base)), value(cpu.reg(source));
        const U token = address.read() + displacement, captured = value.read();
        store(token, captured, stack);
    }

    void store_literal(R base, U displacement, U value, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        store(address.read() + displacement, value, stack);
    }

    void lea(R destination, R base, U displacement) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        set(destination, address.read() + displacement);
    }

    void push_reg(R reg) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp)), value(cpu.reg(reg));
        const U sp = stack.read(), captured = value.read();
        cpu.push_word_with_captured_esp(sp, captured);
    }

    void push_literal(U value) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        cpu.push_word_with_captured_esp(stack.read(), value);
    }

    void push_absolute(U token) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U sp = stack.read(), value = load(token, false);
        cpu.push_word_with_captured_esp(sp, value);
    }

    void pop_reg(R reg) {
        const U value = cpu.pop_word();
        set(reg, value);
    }

    void arithmetic_flags(U left, U right, U value) {
        const bool carry = left < right;
        const bool overflow = ((left ^ right) & (left ^ value) & 0x80000000u) != 0;
        const U bits = (carry ? CF : 0u) | (overflow ? OF : 0u) | (value == 0 ? ZF : 0u) |
                       ((value & 0x80000000u) ? SF : 0u) | ((left ^ right ^ value) & AF) |
                       ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0u);
        flags.apply({All, bits, 0});
    }

    void subtract_literal(R destination, U right) {
        const CandidateNativeDeferredWord source(cpu.reg(destination));
        const U left = source.read(), value = left - right;
        set(destination, value);
        arithmetic_flags(left, right, value);
    }

    void subtract_reg(R destination, R source) {
        const CandidateNativeDeferredWord left(cpu.reg(destination)), right(cpu.reg(source));
        const U a = left.read(), b = right.read(), value = a - b;
        set(destination, value);
        arithmetic_flags(a, b, value);
    }

    void compare_literal(R source, U right) {
        const CandidateNativeDeferredWord value(cpu.reg(source));
        const U left = value.read();
        arithmetic_flags(left, right, left - right);
    }

    void compare_absolute(U token, U right) {
        const U left = load(token, false);
        arithmetic_flags(left, right, left - right);
    }

    void test_self(R source) {
        const CandidateNativeDeferredWord captured(cpu.reg(source));
        const U value = captured.read();
        const U bits = (value == 0 ? ZF : 0u) | ((value & 0x80000000u) ? SF : 0u) |
                       ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0u);
        flags.apply({All & ~AF, bits, AF});
    }

    bool zero() { return (flags.read(ZF) & ZF) != 0; }

    bool greater() {
        const U value = flags.read(ZF | SF | OF);
        return (value & ZF) == 0 && ((value & SF) != 0) == ((value & OF) != 0);
    }

    void numeric(U site, Op opcode, U token, bool stack, U input, U output) {
        CandidateNativeFpInstruction request{};
        request.opcode = opcode;
        if (input) {
            request.operand_kind = CandidateNativeFpOperandKind::CapturedMemory;
            request.captured_operand = capture(token, input, stack);
        }
        request.origin = c.origins.origin_for_x87_instruction(site);
        request.origin.evidence_instruction = site;
        if (input || output)
            request.origin.memory_token = token;
        else {
            request.origin.memory_token.reset();
            request.origin.data_selector.reset();
        }
        auto prepared = fp.prepare_instruction(request, c.numeric, flags);
        const auto completion = prepared.completion();
        if (prepared.writeback() == CandidateNativeFpWriteback::Produced) {
            const auto value = prepared.result_bytes();
            if (!output || value.size != output ||
                prepared.result_destination() != CandidateNativeFpResultDestination::MemoryOperand)
                reject("selector reporter numeric output has an incorrect role or extent");
            if (stack)
                cpu.write_stack_bytes(token, {value.bytes.data(), value.size});
            else
                cpu.storage().write_bytes(token, {value.bytes.data(), value.size});
        }
        fp.commit_instruction(prepared, flags);
        if (completion == CandidateNativeFpCompletion::ExceptionDelivered)
            reject(
                "selector reporter FP exception delivered; native continuation is outside ordinary source");
    }

    void memory_instruction(U site, Op opcode, R base, U displacement, bool stack, U input, U output) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement;
        numeric(site, opcode, token, stack, input, output);
    }

    void decoder_call() {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U sp = stack.read();
        const U target = load(0x421B8D24u, false);
        const auto nested = cpu.begin_call_with_captured_esp(0x420454F0u, 6u, sp);
        CandidateNativeOpaqueFpCall joint(nested, cpu, fp, flags);
        c.indirect.call_420454f0(target, joint.context());
        joint.complete();
    }

    void checker_call(RuntimeMathSseReportNativeCheckerSite site) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U sp = stack.read();
        const U target = load(0x42529000u, false);
        const auto nested = cpu.begin_call_with_captured_esp(U(site), 6u, sp);
        CandidateNativeOpaqueFpCall joint(nested, cpu, fp, flags);
        c.indirect.call_checker(site, target, joint.context());
        joint.complete();
    }

    void handler_call(RuntimeMathSseReportNativeHandlerSite site) {
        // EDI is the current post-checker value. Capture it and ESP before
        // callback-backed acquisition or the CALL2 return-cell publication.
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp)), handler(cpu.reg(R::Edi));
        const U sp = stack.read(), target = handler.read();
        const auto nested = cpu.begin_call_with_captured_esp(U(site), 2u, sp);
        if (target == 0x42041D42u) {
            dispatch_runtime_math_handler_42041d42_ordinary(nested, cpu, fp, flags, c.handlers);
            return;
        }
        CandidateNativeOpaqueFpCall joint(nested, cpu, fp, flags);
        c.indirect.call_handler(site, target, joint.context());
        joint.complete();
    }

    void error_slot_child(U site) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U sp = stack.read();
        const auto nested = cpu.begin_call_with_captured_esp(site, 5u, sp);
        resolve_runtime_math_error_slot_42026fb4_ordinary(nested, cpu, fp, flags, c.error_context);
    }

public:
    SseReportSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                    CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                    RuntimeMathSseReportNativeComponents& c)
        : entered(call), cpu(cpu), fp(fp), flags(flags), c(c) {
        (void)cpu.primitive_context(entered);
        if (cpu.reg(R::Esp).read() != entered.entry_esp)
            reject("selector reporter entry ESP differs from its issued CALL");
    }

    void run() {
        U pc = 0x420454D7u;
        for (;;) {
            FC_RUNTIME_MATH_SSE_REPORT_TRACE(pc, cpu, fp, flags);
            switch (pc) {
                case 0x420454D7u: {
                    (void)0;
                    pc = 0x420454D9u;
                    break;
                }
                case 0x420454D9u: {
                    push_reg(R::Ebp);
                    pc = 0x420454DAu;
                    break;
                }
                case 0x420454DAu: {
                    cpu.reg(R::Ebp) = cpu.reg(R::Esp);
                    pc = 0x420454DCu;
                    break;
                }
                case 0x420454DCu: {
                    subtract_literal(R::Esp, 0x20u);
                    pc = 0x420454DFu;
                    break;
                }
                case 0x420454DFu: {
                    compare_absolute(0x42528B1Cu, 0x0u);
                    pc = 0x420454E6u;
                    break;
                }
                case 0x420454E6u: {
                    push_reg(R::Esi);
                    pc = 0x420454E7u;
                    break;
                }
                case 0x420454E7u: {
                    push_reg(R::Edi);
                    pc = 0x420454E8u;
                    break;
                }
                case 0x420454E8u: {
                    pc = zero() ? 0x420454FAu : 0x420454EAu;
                    break;
                }
                case 0x420454EAu: {
                    push_absolute(0x42528B20u);
                    pc = 0x420454F0u;
                    break;
                }
                case 0x420454F0u: {
                    decoder_call();
                    pc = 0x420454F6u;
                    break;
                }
                case 0x420454F6u: {
                    cpu.reg(R::Edi) = cpu.reg(R::Eax);
                    pc = 0x420454F8u;
                    break;
                }
                case 0x420454F8u: {
                    pc = 0x420454FFu;
                    break;
                }
                case 0x420454FAu: {
                    set(R::Edi, 0x42041D42u);
                    pc = 0x420454FFu;
                    break;
                }
                case 0x420454FFu: {
                    load_reg(R::Eax, R::Ebp, 0x14u, true);
                    pc = 0x42045502u;
                    break;
                }
                case 0x42045502u: {
                    compare_literal(R::Eax, 0x1Au);
                    pc = 0x42045505u;
                    break;
                }
                case 0x42045505u: {
                    pc = greater() ? 0x420455E9u : 0x4204550Bu;
                    break;
                }
                case 0x4204550Bu: {
                    pc = zero() ? 0x420455DDu : 0x42045511u;
                    break;
                }
                case 0x42045511u: {
                    compare_literal(R::Eax, 0xEu);
                    pc = 0x42045514u;
                    break;
                }
                case 0x42045514u: {
                    pc = greater() ? 0x4204557Bu : 0x42045516u;
                    break;
                }
                case 0x42045516u: {
                    pc = zero() ? 0x42045568u : 0x42045518u;
                    break;
                }
                case 0x42045518u: {
                    push_literal(0x2u);
                    pc = 0x4204551Au;
                    break;
                }
                case 0x4204551Au: {
                    pop_reg(R::Ecx);
                    pc = 0x4204551Bu;
                    break;
                }
                case 0x4204551Bu: {
                    subtract_reg(R::Eax, R::Ecx);
                    pc = 0x4204551Du;
                    break;
                }
                case 0x4204551Du: {
                    pc = zero() ? 0x42045559u : 0x4204551Fu;
                    break;
                }
                case 0x4204551Fu: {
                    subtract_literal(R::Eax, 0x1u);
                    pc = 0x42045522u;
                    break;
                }
                case 0x42045522u: {
                    pc = zero() ? 0x4204554Du : 0x42045524u;
                    break;
                }
                case 0x42045524u: {
                    subtract_literal(R::Eax, 0x5u);
                    pc = 0x42045527u;
                    break;
                }
                case 0x42045527u: {
                    pc = zero() ? 0x4204553Eu : 0x42045529u;
                    break;
                }
                case 0x42045529u: {
                    subtract_literal(R::Eax, 0x1u);
                    pc = 0x4204552Cu;
                    break;
                }
                case 0x4204552Cu: {
                    pc = !zero() ? 0x420456C7u : 0x42045532u;
                    break;
                }
                case 0x42045532u: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x421A3798u, true);
                    pc = 0x42045539u;
                    break;
                }
                case 0x42045539u: {
                    pc = 0x4204563Fu;
                    break;
                }
                case 0x4204553Eu: {
                    store_reg(R::Ebp, 0xFFFFFFE0u, R::Ecx, true);
                    pc = 0x42045541u;
                    break;
                }
                case 0x42045541u: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x421A3798u, true);
                    pc = 0x42045548u;
                    break;
                }
                case 0x42045548u: {
                    pc = 0x4204568Cu;
                    break;
                }
                case 0x4204554Du: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x4218FF78u, true);
                    pc = 0x42045554u;
                    break;
                }
                case 0x42045554u: {
                    pc = 0x4204563Fu;
                    break;
                }
                case 0x42045559u: {
                    store_reg(R::Ebp, 0xFFFFFFE0u, R::Ecx, true);
                    pc = 0x4204555Cu;
                    break;
                }
                case 0x4204555Cu: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x4218FF78u, true);
                    pc = 0x42045563u;
                    break;
                }
                case 0x42045563u: {
                    pc = 0x4204568Cu;
                    break;
                }
                case 0x42045568u: {
                    store_literal(R::Ebp, 0xFFFFFFE0u, 0x3u, true);
                    pc = 0x4204556Fu;
                    break;
                }
                case 0x4204556Fu: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x4218A4DCu, true);
                    pc = 0x42045576u;
                    break;
                }
                case 0x42045576u: {
                    pc = 0x4204568Cu;
                    break;
                }
                case 0x4204557Bu: {
                    subtract_literal(R::Eax, 0xFu);
                    pc = 0x4204557Eu;
                    break;
                }
                case 0x4204557Eu: {
                    pc = zero() ? 0x420455D4u : 0x42045580u;
                    break;
                }
                case 0x42045580u: {
                    subtract_literal(R::Eax, 0x9u);
                    pc = 0x42045583u;
                    break;
                }
                case 0x42045583u: {
                    pc = zero() ? 0x420455C8u : 0x42045585u;
                    break;
                }
                case 0x42045585u: {
                    subtract_literal(R::Eax, 0x1u);
                    pc = 0x42045588u;
                    break;
                }
                case 0x42045588u: {
                    pc = !zero() ? 0x420456C7u : 0x4204558Eu;
                    break;
                }
                case 0x4204558Eu: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x42181368u, true);
                    pc = 0x42045595u;
                    break;
                }
                case 0x42045595u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42045598u;
                    break;
                }
                case 0x42045598u: {
                    cpu.reg(R::Ecx) = cpu.reg(R::Edi);
                    pc = 0x4204559Au;
                    break;
                }
                case 0x4204559Au: {
                    load_reg(R::Esi, R::Ebp, 0x10u, true);
                    pc = 0x4204559Du;
                    break;
                }
                case 0x4204559Du: {
                    store_literal(R::Ebp, 0xFFFFFFE0u, 0x4u, true);
                    pc = 0x420455A4u;
                    break;
                }
                case 0x420455A4u: {
                    memory_instruction(0x420455A4u, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x420455A6u;
                    break;
                }
                case 0x420455A6u: {
                    load_reg(R::Eax, R::Ebp, 0xCu, true);
                    pc = 0x420455A9u;
                    break;
                }
                case 0x420455A9u: {
                    memory_instruction(0x420455A9u, Op::Fstp64, R::Ebp, 0xFFFFFFE8u, true, 0u, 8u);
                    pc = 0x420455ACu;
                    break;
                }
                case 0x420455ACu: {
                    memory_instruction(0x420455ACu, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x420455AEu;
                    break;
                }
                case 0x420455AEu: {
                    lea(R::Eax, R::Ebp, 0xFFFFFFE0u);
                    pc = 0x420455B1u;
                    break;
                }
                case 0x420455B1u: {
                    memory_instruction(0x420455B1u, Op::Fstp64, R::Ebp, 0xFFFFFFF0u, true, 0u, 8u);
                    pc = 0x420455B4u;
                    break;
                }
                case 0x420455B4u: {
                    memory_instruction(0x420455B4u, Op::Fld64, R::Esi, 0x0u, false, 8u, 0u);
                    pc = 0x420455B6u;
                    break;
                }
                case 0x420455B6u: {
                    push_reg(R::Eax);
                    pc = 0x420455B7u;
                    break;
                }
                case 0x420455B7u: {
                    memory_instruction(0x420455B7u, Op::Fstp64, R::Ebp, 0xFFFFFFF8u, true, 0u, 8u);
                    pc = 0x420455BAu;
                    break;
                }
                case 0x420455BAu: {
                    checker_call(RuntimeMathSseReportNativeCheckerSite::Call420455ba);
                    pc = 0x420455C0u;
                    break;
                }
                case 0x420455C0u: {
                    handler_call(RuntimeMathSseReportNativeHandlerSite::Call420455c0);
                    pc = 0x420455C2u;
                    break;
                }
                case 0x420455C2u: {
                    pop_reg(R::Ecx);
                    pc = 0x420455C3u;
                    break;
                }
                case 0x420455C3u: {
                    pc = 0x420456C2u;
                    break;
                }
                case 0x420455C8u: {
                    store_literal(R::Ebp, 0xFFFFFFE0u, 0x3u, true);
                    pc = 0x420455CFu;
                    break;
                }
                case 0x420455CFu: {
                    pc = 0x42045685u;
                    break;
                }
                case 0x420455D4u: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x4218A4DCu, true);
                    pc = 0x420455DBu;
                    break;
                }
                case 0x420455DBu: {
                    pc = 0x42045595u;
                    break;
                }
                case 0x420455DDu: {
                    numeric(0x420455DDu, Op::Fld1, 0u, false, 0u, 0u);
                    pc = 0x420455DFu;
                    break;
                }
                case 0x420455DFu: {
                    load_reg(R::Eax, R::Ebp, 0x10u, true);
                    pc = 0x420455E2u;
                    break;
                }
                case 0x420455E2u: {
                    memory_instruction(0x420455E2u, Op::Fstp64, R::Eax, 0x0u, false, 0u, 8u);
                    pc = 0x420455E4u;
                    break;
                }
                case 0x420455E4u: {
                    pc = 0x420456C7u;
                    break;
                }
                case 0x420455E9u: {
                    subtract_literal(R::Eax, 0x1Bu);
                    pc = 0x420455ECu;
                    break;
                }
                case 0x420455ECu: {
                    pc = zero() ? 0x4204567Eu : 0x420455F2u;
                    break;
                }
                case 0x420455F2u: {
                    subtract_literal(R::Eax, 0x1u);
                    pc = 0x420455F5u;
                    break;
                }
                case 0x420455F5u: {
                    pc = zero() ? 0x42045638u : 0x420455F7u;
                    break;
                }
                case 0x420455F7u: {
                    subtract_literal(R::Eax, 0x15u);
                    pc = 0x420455FAu;
                    break;
                }
                case 0x420455FAu: {
                    pc = zero() ? 0x4204562Fu : 0x420455FCu;
                    break;
                }
                case 0x420455FCu: {
                    subtract_literal(R::Eax, 0x9u);
                    pc = 0x420455FFu;
                    break;
                }
                case 0x420455FFu: {
                    pc = zero() ? 0x42045626u : 0x42045601u;
                    break;
                }
                case 0x42045601u: {
                    subtract_literal(R::Eax, 0x3u);
                    pc = 0x42045604u;
                    break;
                }
                case 0x42045604u: {
                    pc = zero() ? 0x4204561Du : 0x42045606u;
                    break;
                }
                case 0x42045606u: {
                    subtract_literal(R::Eax, 0x3ABu);
                    pc = 0x4204560Bu;
                    break;
                }
                case 0x4204560Bu: {
                    pc = zero() ? 0x42045616u : 0x4204560Du;
                    break;
                }
                case 0x4204560Du: {
                    subtract_literal(R::Eax, 0x1u);
                    pc = 0x42045610u;
                    break;
                }
                case 0x42045610u: {
                    pc = !zero() ? 0x420456C7u : 0x42045616u;
                    break;
                }
                case 0x42045616u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42045619u;
                    break;
                }
                case 0x42045619u: {
                    memory_instruction(0x42045619u, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x4204561Bu;
                    break;
                }
                case 0x4204561Bu: {
                    pc = 0x420455DFu;
                    break;
                }
                case 0x4204561Du: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x4218C914u, true);
                    pc = 0x42045624u;
                    break;
                }
                case 0x42045624u: {
                    pc = 0x4204563Fu;
                    break;
                }
                case 0x42045626u: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x421860E4u, true);
                    pc = 0x4204562Du;
                    break;
                }
                case 0x4204562Du: {
                    pc = 0x4204563Fu;
                    break;
                }
                case 0x4204562Fu: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x42182820u, true);
                    pc = 0x42045636u;
                    break;
                }
                case 0x42045636u: {
                    pc = 0x4204563Fu;
                    break;
                }
                case 0x42045638u: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x42181368u, true);
                    pc = 0x4204563Fu;
                    break;
                }
                case 0x4204563Fu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42045642u;
                    break;
                }
                case 0x42045642u: {
                    cpu.reg(R::Ecx) = cpu.reg(R::Edi);
                    pc = 0x42045644u;
                    break;
                }
                case 0x42045644u: {
                    load_reg(R::Esi, R::Ebp, 0x10u, true);
                    pc = 0x42045647u;
                    break;
                }
                case 0x42045647u: {
                    store_literal(R::Ebp, 0xFFFFFFE0u, 0x1u, true);
                    pc = 0x4204564Eu;
                    break;
                }
                case 0x4204564Eu: {
                    memory_instruction(0x4204564Eu, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x42045650u;
                    break;
                }
                case 0x42045650u: {
                    load_reg(R::Eax, R::Ebp, 0xCu, true);
                    pc = 0x42045653u;
                    break;
                }
                case 0x42045653u: {
                    memory_instruction(0x42045653u, Op::Fstp64, R::Ebp, 0xFFFFFFE8u, true, 0u, 8u);
                    pc = 0x42045656u;
                    break;
                }
                case 0x42045656u: {
                    memory_instruction(0x42045656u, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x42045658u;
                    break;
                }
                case 0x42045658u: {
                    lea(R::Eax, R::Ebp, 0xFFFFFFE0u);
                    pc = 0x4204565Bu;
                    break;
                }
                case 0x4204565Bu: {
                    memory_instruction(0x4204565Bu, Op::Fstp64, R::Ebp, 0xFFFFFFF0u, true, 0u, 8u);
                    pc = 0x4204565Eu;
                    break;
                }
                case 0x4204565Eu: {
                    memory_instruction(0x4204565Eu, Op::Fld64, R::Esi, 0x0u, false, 8u, 0u);
                    pc = 0x42045660u;
                    break;
                }
                case 0x42045660u: {
                    push_reg(R::Eax);
                    pc = 0x42045661u;
                    break;
                }
                case 0x42045661u: {
                    memory_instruction(0x42045661u, Op::Fstp64, R::Ebp, 0xFFFFFFF8u, true, 0u, 8u);
                    pc = 0x42045664u;
                    break;
                }
                case 0x42045664u: {
                    checker_call(RuntimeMathSseReportNativeCheckerSite::Call42045664);
                    pc = 0x4204566Au;
                    break;
                }
                case 0x4204566Au: {
                    handler_call(RuntimeMathSseReportNativeHandlerSite::Call4204566a);
                    pc = 0x4204566Cu;
                    break;
                }
                case 0x4204566Cu: {
                    pop_reg(R::Ecx);
                    pc = 0x4204566Du;
                    break;
                }
                case 0x4204566Du: {
                    test_self(R::Eax);
                    pc = 0x4204566Fu;
                    break;
                }
                case 0x4204566Fu: {
                    pc = !zero() ? 0x420456C2u : 0x42045671u;
                    break;
                }
                case 0x42045671u: {
                    error_slot_child(0x42045671u);
                    pc = 0x42045676u;
                    break;
                }
                case 0x42045676u: {
                    store_literal(R::Eax, 0x0u, 0x21u, false);
                    pc = 0x4204567Cu;
                    break;
                }
                case 0x4204567Cu: {
                    pc = 0x420456C2u;
                    break;
                }
                case 0x4204567Eu: {
                    store_literal(R::Ebp, 0xFFFFFFE0u, 0x2u, true);
                    pc = 0x42045685u;
                    break;
                }
                case 0x42045685u: {
                    store_literal(R::Ebp, 0xFFFFFFE4u, 0x42181368u, true);
                    pc = 0x4204568Cu;
                    break;
                }
                case 0x4204568Cu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x4204568Fu;
                    break;
                }
                case 0x4204568Fu: {
                    cpu.reg(R::Ecx) = cpu.reg(R::Edi);
                    pc = 0x42045691u;
                    break;
                }
                case 0x42045691u: {
                    load_reg(R::Esi, R::Ebp, 0x10u, true);
                    pc = 0x42045694u;
                    break;
                }
                case 0x42045694u: {
                    memory_instruction(0x42045694u, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x42045696u;
                    break;
                }
                case 0x42045696u: {
                    load_reg(R::Eax, R::Ebp, 0xCu, true);
                    pc = 0x42045699u;
                    break;
                }
                case 0x42045699u: {
                    memory_instruction(0x42045699u, Op::Fstp64, R::Ebp, 0xFFFFFFE8u, true, 0u, 8u);
                    pc = 0x4204569Cu;
                    break;
                }
                case 0x4204569Cu: {
                    memory_instruction(0x4204569Cu, Op::Fld64, R::Eax, 0x0u, false, 8u, 0u);
                    pc = 0x4204569Eu;
                    break;
                }
                case 0x4204569Eu: {
                    lea(R::Eax, R::Ebp, 0xFFFFFFE0u);
                    pc = 0x420456A1u;
                    break;
                }
                case 0x420456A1u: {
                    memory_instruction(0x420456A1u, Op::Fstp64, R::Ebp, 0xFFFFFFF0u, true, 0u, 8u);
                    pc = 0x420456A4u;
                    break;
                }
                case 0x420456A4u: {
                    memory_instruction(0x420456A4u, Op::Fld64, R::Esi, 0x0u, false, 8u, 0u);
                    pc = 0x420456A6u;
                    break;
                }
                case 0x420456A6u: {
                    push_reg(R::Eax);
                    pc = 0x420456A7u;
                    break;
                }
                case 0x420456A7u: {
                    memory_instruction(0x420456A7u, Op::Fstp64, R::Ebp, 0xFFFFFFF8u, true, 0u, 8u);
                    pc = 0x420456AAu;
                    break;
                }
                case 0x420456AAu: {
                    checker_call(RuntimeMathSseReportNativeCheckerSite::Call420456aa);
                    pc = 0x420456B0u;
                    break;
                }
                case 0x420456B0u: {
                    handler_call(RuntimeMathSseReportNativeHandlerSite::Call420456b0);
                    pc = 0x420456B2u;
                    break;
                }
                case 0x420456B2u: {
                    pop_reg(R::Ecx);
                    pc = 0x420456B3u;
                    break;
                }
                case 0x420456B3u: {
                    test_self(R::Eax);
                    pc = 0x420456B5u;
                    break;
                }
                case 0x420456B5u: {
                    pc = !zero() ? 0x420456C2u : 0x420456B7u;
                    break;
                }
                case 0x420456B7u: {
                    error_slot_child(0x420456B7u);
                    pc = 0x420456BCu;
                    break;
                }
                case 0x420456BCu: {
                    store_literal(R::Eax, 0x0u, 0x22u, false);
                    pc = 0x420456C2u;
                    break;
                }
                case 0x420456C2u: {
                    memory_instruction(0x420456C2u, Op::Fld64, R::Ebp, 0xFFFFFFF8u, true, 8u, 0u);
                    pc = 0x420456C5u;
                    break;
                }
                case 0x420456C5u: {
                    memory_instruction(0x420456C5u, Op::Fstp64, R::Esi, 0x0u, false, 0u, 8u);
                    pc = 0x420456C7u;
                    break;
                }
                case 0x420456C7u: {
                    pop_reg(R::Edi);
                    pc = 0x420456C8u;
                    break;
                }
                case 0x420456C8u: {
                    pop_reg(R::Esi);
                    pc = 0x420456C9u;
                    break;
                }
                case 0x420456C9u: {
                    cpu.reg(R::Esp) = cpu.reg(R::Ebp);
                    pop_reg(R::Ebp);
                    pc = 0x420456CAu;
                    break;
                }
                case 0x420456CAu: {
                    cpu.return_from_closed(entered.return_eip, 0);
                    return;
                }
                default:
                    reject("selector reporter reached an unselected local continuation");
            }
        }
    }
};
} // namespace

void report_runtime_math_sse_420454d7_ordinary(const CandidateNativeCallBoundary& call,
                                               CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                                               CandidateNativeConditionState& flags,
                                               RuntimeMathSseReportNativeComponents& c) {
    SseReportSource(call, cpu, fp, flags, c).run();
}
} // namespace fc
