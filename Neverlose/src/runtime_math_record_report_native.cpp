#include "fc/runtime_math_record_report_native.hpp"
#include <algorithm>
#include <array>
#include <bit>

#ifndef FC_RUNTIME_MATH_RECORD_REPORT_TRACE
#define FC_RUNTIME_MATH_RECORD_REPORT_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using W = std::uint64_t;
using R = CandidateNativeRegister;
using B = CandidateNativeFpBytes;
using Op = CandidateNativeFpOpcode;
constexpr U CF = 1u, PF = 4u, AF = 0x10u, ZF = 0x40u, SF = 0x80u, OF = 0x800u, All = 0x8D5u;
enum class Binary { And, Or, Xor };

[[noreturn]] void reject(const char* reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}

class RecordReportSource {
    const CandidateNativeCallBoundary entered;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& flags;
    RuntimeMathRecordReportNativeComponents& c;

    void set(R reg, U value) { cpu.define_register(reg, value); }

    B capture(U token, U width, bool stack) {
        const auto bytes =
            stack ? cpu.read_stack_bytes(token, width) : cpu.storage().read_bytes(token, width);
        if (bytes.size() != width || width > 16u)
            reject("record reporter source operand has an incorrect extent");
        B value{};
        value.size = std::uint8_t(width);
        std::copy_n(bytes.begin(), width, value.bytes.begin());
        return value;
    }

    U load(U token, U width, bool stack) {
        const auto bytes = capture(token, width, stack);
        U value = 0;
        if (width > 4u)
            reject("record reporter integer operand exceeds a DWORD");
        for (U byte = 0; byte < width; ++byte)
            value |= U(bytes.bytes[byte]) << (8u * byte);
        return value;
    }

    void store(U token, U value, bool stack) {
        std::array<std::uint8_t, 4> bytes{};
        for (U byte = 0; byte < 4; ++byte)
            bytes[byte] = std::uint8_t(value >> (8u * byte));
        if (stack)
            cpu.write_stack_bytes(token, bytes);
        else
            cpu.storage().write_bytes(token, bytes);
    }

    void load_reg(R destination, R base, U displacement, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement, value = load(token, 4u, stack);
        set(destination, value);
    }

    void store_reg(R base, U displacement, R source, bool stack) {
        const CandidateNativeDeferredWord address(cpu.reg(base)), value(cpu.reg(source));
        const U token = address.read() + displacement, captured = value.read();
        store(token, captured, stack);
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
        const U sp = stack.read();
        cpu.push_word_with_captured_esp(sp, value);
    }

    void pop_reg(R reg) {
        const U value = cpu.pop_word();
        set(reg, value);
    }

    static U binary(U left, U right, Binary op) {
        switch (op) {
            case Binary::And:
                return left & right;
            case Binary::Or:
                return left | right;
            case Binary::Xor:
                return left ^ right;
        }
        reject("record reporter selected an unknown logical operation");
    }

    void logical(U value, U width = 32u) {
        value &= width == 32u ? 0xFFFFFFFFu : 0xFFu;
        const U bits = (value == 0 ? ZF : 0u) | ((value & (U(1) << (width - 1u))) ? SF : 0u) |
                       ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0u);
        flags.apply({All & ~AF, bits, AF});
    }

    void zero(R destination) {
        set(destination, 0);
        logical(0);
    }

    void reg_binary_imm(R destination, U right, Binary op) {
        const CandidateNativeDeferredWord left(cpu.reg(destination));
        const U mask = op == Binary::And ? right : op == Binary::Or ? ~right : 0xFFFFFFFFu;
        const U value = binary(left.read_masked(mask), right, op);
        set(destination, value);
        logical(value);
    }

    void reg_binary_reg(R destination, R source, Binary op) {
        const CandidateNativeDeferredWord left(cpu.reg(destination)), right(cpu.reg(source));
        const U captured_right = right.read();
        const U mask = op == Binary::And  ? captured_right
                       : op == Binary::Or ? ~captured_right
                                          : 0xFFFFFFFFu;
        const U value = binary(left.read_masked(mask), captured_right, op);
        set(destination, value);
        logical(value);
    }

    void reg_binary_memory(R destination, R base, U displacement, bool stack, Binary op) {
        const CandidateNativeDeferredWord left(cpu.reg(destination)), address(cpu.reg(base));
        const U token = address.read() + displacement, right = load(token, 4u, stack);
        const U mask = op == Binary::And ? right : op == Binary::Or ? ~right : 0xFFFFFFFFu;
        const U value = binary(left.read_masked(mask), right, op);
        set(destination, value);
        logical(value);
    }

    void memory_binary_imm(R base, U displacement, bool stack, U right, Binary op) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement, left = load(token, 4u, stack),
                value = binary(left, right, op);
        store(token, value, stack);
        logical(value);
    }

    void memory_binary_reg(R base, U displacement, bool stack, R source, Binary op) {
        const CandidateNativeDeferredWord address(cpu.reg(base)), right(cpu.reg(source));
        const U token = address.read() + displacement, left = load(token, 4u, stack),
                captured_right = right.read();
        const U value = binary(left, captured_right, op);
        store(token, value, stack);
        logical(value);
    }

    void complement(R destination) {
        const CandidateNativeDeferredWord source(cpu.reg(destination));
        set(destination, ~source.read());
    }

    void test_reg(R source, U mask, U width) {
        const CandidateNativeDeferredWord value(cpu.reg(source));
        logical(value.read_masked(mask) & mask, width);
    }

    void test_memory(R base, U displacement, U width, bool stack, U mask) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement;
        logical(load(token, width, stack) & mask, width * 8u);
    }

    void arithmetic_flags(U left, U right, U value, bool addition, U written = All) {
        const bool carry = addition ? W(left) + right > 0xFFFFFFFFu : left < right;
        const bool overflow = addition ? ((~(left ^ right) & (left ^ value) & 0x80000000u) != 0)
                                       : (((left ^ right) & (left ^ value) & 0x80000000u) != 0);
        const U bits = (carry ? CF : 0u) | (overflow ? OF : 0u) | (value == 0 ? ZF : 0u) |
                       ((value & 0x80000000u) ? SF : 0u) | ((left ^ right ^ value) & AF) |
                       ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0u);
        flags.apply({written, bits & written, 0});
    }

    void arithmetic_imm(R destination, U right, bool addition, U written = All) {
        const CandidateNativeDeferredWord source(cpu.reg(destination));
        const U left = source.read(), value = addition ? left + right : left - right;
        set(destination, value);
        arithmetic_flags(left, right, value, addition, written);
    }

    void add_reg(R destination, R source) {
        const CandidateNativeDeferredWord left(cpu.reg(destination)), right(cpu.reg(source));
        const U a = left.read(), b = right.read(), value = a + b;
        set(destination, value);
        arithmetic_flags(a, b, value, true);
    }

    void compare_imm(R source, U right) {
        const CandidateNativeDeferredWord value(cpu.reg(source));
        const U left = value.read();
        arithmetic_flags(left, right, left - right, false);
    }

    void compare_reg(R left_reg, R right_reg) {
        const CandidateNativeDeferredWord left(cpu.reg(left_reg)), right(cpu.reg(right_reg));
        const U a = left.read(), b = right.read();
        arithmetic_flags(a, b, a - b, false);
    }

    void compare_memory(R base, U displacement, U width, bool stack, U right) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement, left = load(token, width, stack);
        arithmetic_flags(left, right, left - right, false);
    }

    void shift(R destination, U amount, bool left) {
        if (amount == 0 || amount >= 32)
            reject("record reporter shift count is outside its selected forms");
        const CandidateNativeDeferredWord source(cpu.reg(destination));
        const U mask = left ? (0xFFFFFFFFu >> (amount - 1u)) : (0xFFFFFFFFu << (amount - 1u));
        const U old = source.read_masked(mask), value = left ? old << amount : old >> amount;
        const U carry = (old >> (left ? 32u - amount : amount - 1u)) & 1u;
        const U overflow = amount == 1u ? (left ? ((value >> 31) ^ carry) : (old >> 31)) : 0u;
        const U unknown = AF | (amount == 1u ? 0u : OF);
        const U bits = (carry ? CF : 0u) | ((amount == 1u && overflow) ? OF : 0u) |
                       (value == 0 ? ZF : 0u) | ((value & 0x80000000u) ? SF : 0u) |
                       ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0u);
        set(destination, value);
        flags.apply({All & ~unknown, bits, unknown});
    }

    bool zero_flag() { return (flags.read(ZF) & ZF) != 0; }

    void instruction(U site, Op opcode, R base, U displacement, U input, U output) {
        const CandidateNativeDeferredWord address(cpu.reg(base));
        const U token = address.read() + displacement;
        CandidateNativeFpInstruction request{};
        request.opcode = opcode;
        if (input) {
            request.operand_kind = CandidateNativeFpOperandKind::CapturedMemory;
            request.captured_operand = capture(token, input, false);
        }
        request.origin = c.origins.origin_for_x87_instruction(site);
        request.origin.evidence_instruction = site;
        request.origin.memory_token = token;
        auto prepared = fp.prepare_instruction(request, c.numeric, flags);
        const auto completion = prepared.completion();
        if (prepared.writeback() == CandidateNativeFpWriteback::Produced) {
            const auto value = prepared.result_bytes();
            if (!output || value.size != output ||
                prepared.result_destination() != CandidateNativeFpResultDestination::MemoryOperand)
                reject("record reporter numeric output has an incorrect role or extent");
            cpu.storage().write_bytes(token, {value.bytes.data(), value.size});
        }
        fp.commit_instruction(prepared, flags);
        if (completion == CandidateNativeFpCompletion::ExceptionDelivered)
            reject(
                "record reporter FP exception delivered; native continuation is outside ordinary source");
    }

    void status_child(U site) {
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U sp = stack.read();
        const auto nested = cpu.begin_call_with_captured_esp(site, 5u, sp);
        if (site == 0x420276A3u)
            query_runtime_math_status_4204495f_ordinary(nested, cpu, fp, flags, c.status);
        else if (site == 0x420277E8u)
            clear_runtime_math_status_42044924_ordinary(nested, cpu, fp, flags, c.status.numeric);
        else
            reject("record reporter selected an unknown status child");
    }

    void import_call() {
        // Capture ESP and the current IAT DWORD before CALL6 publishes its return word.
        const CandidateNativeDeferredWord stack(cpu.reg(R::Esp));
        const U sp = stack.read();
        const U target = load(0x421B8F14u, 4u, false);
        const auto nested = cpu.begin_call_with_captured_esp(0x420277F6u, 6u, sp);
        CandidateNativeOpaqueFpCall joint(nested, cpu, fp, flags);
        c.imported.call_420277f6(target, joint.context());
        joint.complete();
    }

public:
    RecordReportSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                       CandidateNativeFpState& fp, CandidateNativeConditionState& flags,
                       RuntimeMathRecordReportNativeComponents& c)
        : entered(call), cpu(cpu), fp(fp), flags(flags), c(c) {
        (void)cpu.primitive_context(entered);
        if (cpu.reg(R::Esp).read() != entered.entry_esp)
            reject("record reporter entry ESP differs from its issued CALL");
    }

    void run() {
        U pc = 0x420275C9u;
        for (;;) {
            FC_RUNTIME_MATH_RECORD_REPORT_TRACE(pc, cpu, fp, flags);
            switch (pc) {
                case 0x420275C9u: {
                    (void)0;
                    pc = 0x420275CBu;
                    break;
                }
                case 0x420275CBu: {
                    push_reg(R::Ebp);
                    pc = 0x420275CCu;
                    break;
                }
                case 0x420275CCu: {
                    cpu.reg(R::Ebp) = cpu.reg(R::Esp);
                    pc = 0x420275CEu;
                    break;
                }
                case 0x420275CEu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420275D1u;
                    break;
                }
                case 0x420275D1u: {
                    zero(R::Ecx);
                    pc = 0x420275D3u;
                    break;
                }
                case 0x420275D3u: {
                    push_reg(R::Ebx);
                    pc = 0x420275D4u;
                    break;
                }
                case 0x420275D4u: {
                    zero(R::Ebx);
                    pc = 0x420275D6u;
                    break;
                }
                case 0x420275D6u: {
                    arithmetic_imm(R::Ebx, 1u, true, All & ~CF);
                    pc = 0x420275D7u;
                    break;
                }
                case 0x420275D7u: {
                    store_reg(R::Eax, 0x4u, R::Ecx, false);
                    pc = 0x420275DAu;
                    break;
                }
                case 0x420275DAu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420275DDu;
                    break;
                }
                case 0x420275DDu: {
                    push_reg(R::Edi);
                    pc = 0x420275DEu;
                    break;
                }
                case 0x420275DEu: {
                    set(R::Edi, 0xC000000Du);
                    pc = 0x420275E3u;
                    break;
                }
                case 0x420275E3u: {
                    store_reg(R::Eax, 0x8u, R::Ecx, false);
                    pc = 0x420275E6u;
                    break;
                }
                case 0x420275E6u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420275E9u;
                    break;
                }
                case 0x420275E9u: {
                    store_reg(R::Eax, 0xCu, R::Ecx, false);
                    pc = 0x420275ECu;
                    break;
                }
                case 0x420275ECu: {
                    load_reg(R::Ecx, R::Ebp, 0x10u, true);
                    pc = 0x420275EFu;
                    break;
                }
                case 0x420275EFu: {
                    test_reg(R::Ecx, 0x10u, 8u);
                    pc = 0x420275F2u;
                    break;
                }
                case 0x420275F2u: {
                    pc = zero_flag() ? 0x420275FFu : 0x420275F4u;
                    break;
                }
                case 0x420275F4u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420275F7u;
                    break;
                }
                case 0x420275F7u: {
                    set(R::Edi, 0xC000008Fu);
                    pc = 0x420275FCu;
                    break;
                }
                case 0x420275FCu: {
                    memory_binary_reg(R::Eax, 0x4u, false, R::Ebx, Binary::Or);
                    pc = 0x420275FFu;
                    break;
                }
                case 0x420275FFu: {
                    test_reg(R::Ecx, 0x2u, 8u);
                    pc = 0x42027602u;
                    break;
                }
                case 0x42027602u: {
                    pc = zero_flag() ? 0x42027610u : 0x42027604u;
                    break;
                }
                case 0x42027604u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027607u;
                    break;
                }
                case 0x42027607u: {
                    set(R::Edi, 0xC0000093u);
                    pc = 0x4202760Cu;
                    break;
                }
                case 0x4202760Cu: {
                    memory_binary_imm(R::Eax, 0x4u, false, 0x2u, Binary::Or);
                    pc = 0x42027610u;
                    break;
                }
                case 0x42027610u: {
                    test_reg(R::Ecx, 0x1u, 8u);
                    pc = 0x42027613u;
                    break;
                }
                case 0x42027613u: {
                    pc = zero_flag() ? 0x42027621u : 0x42027615u;
                    break;
                }
                case 0x42027615u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027618u;
                    break;
                }
                case 0x42027618u: {
                    set(R::Edi, 0xC0000091u);
                    pc = 0x4202761Du;
                    break;
                }
                case 0x4202761Du: {
                    memory_binary_imm(R::Eax, 0x4u, false, 0x4u, Binary::Or);
                    pc = 0x42027621u;
                    break;
                }
                case 0x42027621u: {
                    test_reg(R::Ecx, 0x4u, 8u);
                    pc = 0x42027624u;
                    break;
                }
                case 0x42027624u: {
                    pc = zero_flag() ? 0x42027632u : 0x42027626u;
                    break;
                }
                case 0x42027626u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027629u;
                    break;
                }
                case 0x42027629u: {
                    set(R::Edi, 0xC000008Eu);
                    pc = 0x4202762Eu;
                    break;
                }
                case 0x4202762Eu: {
                    memory_binary_imm(R::Eax, 0x4u, false, 0x8u, Binary::Or);
                    pc = 0x42027632u;
                    break;
                }
                case 0x42027632u: {
                    test_reg(R::Ecx, 0x8u, 8u);
                    pc = 0x42027635u;
                    break;
                }
                case 0x42027635u: {
                    pc = zero_flag() ? 0x42027643u : 0x42027637u;
                    break;
                }
                case 0x42027637u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x4202763Au;
                    break;
                }
                case 0x4202763Au: {
                    set(R::Edi, 0xC0000090u);
                    pc = 0x4202763Fu;
                    break;
                }
                case 0x4202763Fu: {
                    memory_binary_imm(R::Eax, 0x4u, false, 0x10u, Binary::Or);
                    pc = 0x42027643u;
                    break;
                }
                case 0x42027643u: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x42027646u;
                    break;
                }
                case 0x42027646u: {
                    push_reg(R::Esi);
                    pc = 0x42027647u;
                    break;
                }
                case 0x42027647u: {
                    load_reg(R::Esi, R::Ebp, 0xCu, true);
                    pc = 0x4202764Au;
                    break;
                }
                case 0x4202764Au: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x4202764Cu;
                    break;
                }
                case 0x4202764Cu: {
                    shift(R::Eax, 0x4u, true);
                    pc = 0x4202764Fu;
                    break;
                }
                case 0x4202764Fu: {
                    complement(R::Eax);
                    pc = 0x42027651u;
                    break;
                }
                case 0x42027651u: {
                    reg_binary_memory(R::Eax, R::Ecx, 0x8u, false, Binary::Xor);
                    pc = 0x42027654u;
                    break;
                }
                case 0x42027654u: {
                    reg_binary_imm(R::Eax, 0x10u, Binary::And);
                    pc = 0x42027657u;
                    break;
                }
                case 0x42027657u: {
                    memory_binary_reg(R::Ecx, 0x8u, false, R::Eax, Binary::Xor);
                    pc = 0x4202765Au;
                    break;
                }
                case 0x4202765Au: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x4202765Du;
                    break;
                }
                case 0x4202765Du: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x4202765Fu;
                    break;
                }
                case 0x4202765Fu: {
                    add_reg(R::Eax, R::Eax);
                    pc = 0x42027661u;
                    break;
                }
                case 0x42027661u: {
                    complement(R::Eax);
                    pc = 0x42027663u;
                    break;
                }
                case 0x42027663u: {
                    reg_binary_memory(R::Eax, R::Ecx, 0x8u, false, Binary::Xor);
                    pc = 0x42027666u;
                    break;
                }
                case 0x42027666u: {
                    reg_binary_imm(R::Eax, 0x8u, Binary::And);
                    pc = 0x42027669u;
                    break;
                }
                case 0x42027669u: {
                    memory_binary_reg(R::Ecx, 0x8u, false, R::Eax, Binary::Xor);
                    pc = 0x4202766Cu;
                    break;
                }
                case 0x4202766Cu: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x4202766Fu;
                    break;
                }
                case 0x4202766Fu: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x42027671u;
                    break;
                }
                case 0x42027671u: {
                    shift(R::Eax, 0x1u, false);
                    pc = 0x42027673u;
                    break;
                }
                case 0x42027673u: {
                    complement(R::Eax);
                    pc = 0x42027675u;
                    break;
                }
                case 0x42027675u: {
                    reg_binary_memory(R::Eax, R::Ecx, 0x8u, false, Binary::Xor);
                    pc = 0x42027678u;
                    break;
                }
                case 0x42027678u: {
                    reg_binary_imm(R::Eax, 0x4u, Binary::And);
                    pc = 0x4202767Bu;
                    break;
                }
                case 0x4202767Bu: {
                    memory_binary_reg(R::Ecx, 0x8u, false, R::Eax, Binary::Xor);
                    pc = 0x4202767Eu;
                    break;
                }
                case 0x4202767Eu: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x42027681u;
                    break;
                }
                case 0x42027681u: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x42027683u;
                    break;
                }
                case 0x42027683u: {
                    shift(R::Eax, 0x3u, false);
                    pc = 0x42027686u;
                    break;
                }
                case 0x42027686u: {
                    complement(R::Eax);
                    pc = 0x42027688u;
                    break;
                }
                case 0x42027688u: {
                    reg_binary_memory(R::Eax, R::Ecx, 0x8u, false, Binary::Xor);
                    pc = 0x4202768Bu;
                    break;
                }
                case 0x4202768Bu: {
                    reg_binary_imm(R::Eax, 0x2u, Binary::And);
                    pc = 0x4202768Eu;
                    break;
                }
                case 0x4202768Eu: {
                    memory_binary_reg(R::Ecx, 0x8u, false, R::Eax, Binary::Xor);
                    pc = 0x42027691u;
                    break;
                }
                case 0x42027691u: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x42027693u;
                    break;
                }
                case 0x42027693u: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x42027696u;
                    break;
                }
                case 0x42027696u: {
                    shift(R::Eax, 0x5u, false);
                    pc = 0x42027699u;
                    break;
                }
                case 0x42027699u: {
                    complement(R::Eax);
                    pc = 0x4202769Bu;
                    break;
                }
                case 0x4202769Bu: {
                    reg_binary_memory(R::Eax, R::Ecx, 0x8u, false, Binary::Xor);
                    pc = 0x4202769Eu;
                    break;
                }
                case 0x4202769Eu: {
                    reg_binary_reg(R::Eax, R::Ebx, Binary::And);
                    pc = 0x420276A0u;
                    break;
                }
                case 0x420276A0u: {
                    memory_binary_reg(R::Ecx, 0x8u, false, R::Eax, Binary::Xor);
                    pc = 0x420276A3u;
                    break;
                }
                case 0x420276A3u: {
                    status_child(pc);
                    pc = 0x420276A8u;
                    break;
                }
                case 0x420276A8u: {
                    cpu.reg(R::Edx) = cpu.reg(R::Eax);
                    pc = 0x420276AAu;
                    break;
                }
                case 0x420276AAu: {
                    test_reg(R::Edx, 0x1u, 8u);
                    pc = 0x420276ADu;
                    break;
                }
                case 0x420276ADu: {
                    pc = zero_flag() ? 0x420276B6u : 0x420276AFu;
                    break;
                }
                case 0x420276AFu: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x420276B2u;
                    break;
                }
                case 0x420276B2u: {
                    memory_binary_imm(R::Ecx, 0xCu, false, 0x10u, Binary::Or);
                    pc = 0x420276B6u;
                    break;
                }
                case 0x420276B6u: {
                    test_reg(R::Edx, 0x4u, 8u);
                    pc = 0x420276B9u;
                    break;
                }
                case 0x420276B9u: {
                    pc = zero_flag() ? 0x420276C2u : 0x420276BBu;
                    break;
                }
                case 0x420276BBu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420276BEu;
                    break;
                }
                case 0x420276BEu: {
                    memory_binary_imm(R::Eax, 0xCu, false, 0x8u, Binary::Or);
                    pc = 0x420276C2u;
                    break;
                }
                case 0x420276C2u: {
                    test_reg(R::Edx, 0x8u, 8u);
                    pc = 0x420276C5u;
                    break;
                }
                case 0x420276C5u: {
                    pc = zero_flag() ? 0x420276CEu : 0x420276C7u;
                    break;
                }
                case 0x420276C7u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420276CAu;
                    break;
                }
                case 0x420276CAu: {
                    memory_binary_imm(R::Eax, 0xCu, false, 0x4u, Binary::Or);
                    pc = 0x420276CEu;
                    break;
                }
                case 0x420276CEu: {
                    test_reg(R::Edx, 0x10u, 8u);
                    pc = 0x420276D1u;
                    break;
                }
                case 0x420276D1u: {
                    pc = zero_flag() ? 0x420276DAu : 0x420276D3u;
                    break;
                }
                case 0x420276D3u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420276D6u;
                    break;
                }
                case 0x420276D6u: {
                    memory_binary_imm(R::Eax, 0xCu, false, 0x2u, Binary::Or);
                    pc = 0x420276DAu;
                    break;
                }
                case 0x420276DAu: {
                    test_reg(R::Edx, 0x20u, 8u);
                    pc = 0x420276DDu;
                    break;
                }
                case 0x420276DDu: {
                    pc = zero_flag() ? 0x420276E5u : 0x420276DFu;
                    break;
                }
                case 0x420276DFu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420276E2u;
                    break;
                }
                case 0x420276E2u: {
                    memory_binary_reg(R::Eax, 0xCu, false, R::Ebx, Binary::Or);
                    pc = 0x420276E5u;
                    break;
                }
                case 0x420276E5u: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x420276E7u;
                    break;
                }
                case 0x420276E7u: {
                    set(R::Ecx, 0xC00u);
                    pc = 0x420276ECu;
                    break;
                }
                case 0x420276ECu: {
                    reg_binary_reg(R::Eax, R::Ecx, Binary::And);
                    pc = 0x420276EEu;
                    break;
                }
                case 0x420276EEu: {
                    pc = zero_flag() ? 0x42027725u : 0x420276F0u;
                    break;
                }
                case 0x420276F0u: {
                    compare_imm(R::Eax, 0x400u);
                    pc = 0x420276F5u;
                    break;
                }
                case 0x420276F5u: {
                    pc = zero_flag() ? 0x42027719u : 0x420276F7u;
                    break;
                }
                case 0x420276F7u: {
                    compare_imm(R::Eax, 0x800u);
                    pc = 0x420276FCu;
                    break;
                }
                case 0x420276FCu: {
                    pc = zero_flag() ? 0x4202770Au : 0x420276FEu;
                    break;
                }
                case 0x420276FEu: {
                    compare_reg(R::Eax, R::Ecx);
                    pc = 0x42027700u;
                    break;
                }
                case 0x42027700u: {
                    pc = zero_flag() ? 0x42027702u : 0x4202772Bu;
                    break;
                }
                case 0x42027702u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027705u;
                    break;
                }
                case 0x42027705u: {
                    memory_binary_imm(R::Eax, 0x0u, false, 0x3u, Binary::Or);
                    pc = 0x42027708u;
                    break;
                }
                case 0x42027708u: {
                    pc = 0x4202772Bu;
                    break;
                }
                case 0x4202770Au: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x4202770Du;
                    break;
                }
                case 0x4202770Du: {
                    load_reg(R::Eax, R::Ecx, 0x0u, false);
                    pc = 0x4202770Fu;
                    break;
                }
                case 0x4202770Fu: {
                    reg_binary_imm(R::Eax, 0xFFFFFFFEu, Binary::And);
                    pc = 0x42027712u;
                    break;
                }
                case 0x42027712u: {
                    reg_binary_imm(R::Eax, 0x2u, Binary::Or);
                    pc = 0x42027715u;
                    break;
                }
                case 0x42027715u: {
                    store_reg(R::Ecx, 0x0u, R::Eax, false);
                    pc = 0x42027717u;
                    break;
                }
                case 0x42027717u: {
                    pc = 0x4202772Bu;
                    break;
                }
                case 0x42027719u: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x4202771Cu;
                    break;
                }
                case 0x4202771Cu: {
                    load_reg(R::Eax, R::Ecx, 0x0u, false);
                    pc = 0x4202771Eu;
                    break;
                }
                case 0x4202771Eu: {
                    reg_binary_imm(R::Eax, 0xFFFFFFFDu, Binary::And);
                    pc = 0x42027721u;
                    break;
                }
                case 0x42027721u: {
                    reg_binary_reg(R::Eax, R::Ebx, Binary::Or);
                    pc = 0x42027723u;
                    break;
                }
                case 0x42027723u: {
                    pc = 0x42027715u;
                    break;
                }
                case 0x42027725u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027728u;
                    break;
                }
                case 0x42027728u: {
                    memory_binary_imm(R::Eax, 0x0u, false, 0xFFFFFFFCu, Binary::And);
                    pc = 0x4202772Bu;
                    break;
                }
                case 0x4202772Bu: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x4202772Du;
                    break;
                }
                case 0x4202772Du: {
                    set(R::Ecx, 0x300u);
                    pc = 0x42027732u;
                    break;
                }
                case 0x42027732u: {
                    reg_binary_reg(R::Eax, R::Ecx, Binary::And);
                    pc = 0x42027734u;
                    break;
                }
                case 0x42027734u: {
                    pc = zero_flag() ? 0x42027756u : 0x42027736u;
                    break;
                }
                case 0x42027736u: {
                    compare_imm(R::Eax, 0x200u);
                    pc = 0x4202773Bu;
                    break;
                }
                case 0x4202773Bu: {
                    pc = zero_flag() ? 0x42027749u : 0x4202773Du;
                    break;
                }
                case 0x4202773Du: {
                    compare_reg(R::Eax, R::Ecx);
                    pc = 0x4202773Fu;
                    break;
                }
                case 0x4202773Fu: {
                    pc = zero_flag() ? 0x42027741u : 0x42027763u;
                    break;
                }
                case 0x42027741u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027744u;
                    break;
                }
                case 0x42027744u: {
                    memory_binary_imm(R::Eax, 0x0u, false, 0xFFFFFFE3u, Binary::And);
                    pc = 0x42027747u;
                    break;
                }
                case 0x42027747u: {
                    pc = 0x42027763u;
                    break;
                }
                case 0x42027749u: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x4202774Cu;
                    break;
                }
                case 0x4202774Cu: {
                    load_reg(R::Eax, R::Ecx, 0x0u, false);
                    pc = 0x4202774Eu;
                    break;
                }
                case 0x4202774Eu: {
                    reg_binary_imm(R::Eax, 0xFFFFFFE7u, Binary::And);
                    pc = 0x42027751u;
                    break;
                }
                case 0x42027751u: {
                    reg_binary_imm(R::Eax, 0x4u, Binary::Or);
                    pc = 0x42027754u;
                    break;
                }
                case 0x42027754u: {
                    pc = 0x42027761u;
                    break;
                }
                case 0x42027756u: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x42027759u;
                    break;
                }
                case 0x42027759u: {
                    load_reg(R::Eax, R::Ecx, 0x0u, false);
                    pc = 0x4202775Bu;
                    break;
                }
                case 0x4202775Bu: {
                    reg_binary_imm(R::Eax, 0xFFFFFFEBu, Binary::And);
                    pc = 0x4202775Eu;
                    break;
                }
                case 0x4202775Eu: {
                    reg_binary_imm(R::Eax, 0x8u, Binary::Or);
                    pc = 0x42027761u;
                    break;
                }
                case 0x42027761u: {
                    store_reg(R::Ecx, 0x0u, R::Eax, false);
                    pc = 0x42027763u;
                    break;
                }
                case 0x42027763u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027766u;
                    break;
                }
                case 0x42027766u: {
                    load_reg(R::Ecx, R::Ebp, 0x14u, true);
                    pc = 0x42027769u;
                    break;
                }
                case 0x42027769u: {
                    shift(R::Ecx, 0x5u, true);
                    pc = 0x4202776Cu;
                    break;
                }
                case 0x4202776Cu: {
                    reg_binary_memory(R::Ecx, R::Eax, 0x0u, false, Binary::Xor);
                    pc = 0x4202776Eu;
                    break;
                }
                case 0x4202776Eu: {
                    reg_binary_imm(R::Ecx, 0x1FFE0u, Binary::And);
                    pc = 0x42027774u;
                    break;
                }
                case 0x42027774u: {
                    memory_binary_reg(R::Eax, 0x0u, false, R::Ecx, Binary::Xor);
                    pc = 0x42027776u;
                    break;
                }
                case 0x42027776u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027779u;
                    break;
                }
                case 0x42027779u: {
                    memory_binary_reg(R::Eax, 0x20u, false, R::Ebx, Binary::Or);
                    pc = 0x4202777Cu;
                    break;
                }
                case 0x4202777Cu: {
                    compare_memory(R::Ebp, 0x20u, 4u, true, 0x0u);
                    pc = 0x42027780u;
                    break;
                }
                case 0x42027780u: {
                    pc = zero_flag() ? 0x420277AEu : 0x42027782u;
                    break;
                }
                case 0x42027782u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027785u;
                    break;
                }
                case 0x42027785u: {
                    memory_binary_imm(R::Eax, 0x20u, false, 0xFFFFFFE1u, Binary::And);
                    pc = 0x42027789u;
                    break;
                }
                case 0x42027789u: {
                    load_reg(R::Eax, R::Ebp, 0x18u, true);
                    pc = 0x4202778Cu;
                    break;
                }
                case 0x4202778Cu: {
                    instruction(pc, Op::Fld32, R::Eax, 0x0u, 4u, 0u);
                    pc = 0x4202778Eu;
                    break;
                }
                case 0x4202778Eu: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027791u;
                    break;
                }
                case 0x42027791u: {
                    instruction(pc, Op::Fstp32, R::Eax, 0x10u, 0u, 4u);
                    pc = 0x42027794u;
                    break;
                }
                case 0x42027794u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x42027797u;
                    break;
                }
                case 0x42027797u: {
                    memory_binary_reg(R::Eax, 0x60u, false, R::Ebx, Binary::Or);
                    pc = 0x4202779Au;
                    break;
                }
                case 0x4202779Au: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x4202779Du;
                    break;
                }
                case 0x4202779Du: {
                    load_reg(R::Ebx, R::Ebp, 0x1Cu, true);
                    pc = 0x420277A0u;
                    break;
                }
                case 0x420277A0u: {
                    memory_binary_imm(R::Eax, 0x60u, false, 0xFFFFFFE1u, Binary::And);
                    pc = 0x420277A4u;
                    break;
                }
                case 0x420277A4u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420277A7u;
                    break;
                }
                case 0x420277A7u: {
                    instruction(pc, Op::Fld32, R::Ebx, 0x0u, 4u, 0u);
                    pc = 0x420277A9u;
                    break;
                }
                case 0x420277A9u: {
                    instruction(pc, Op::Fstp32, R::Eax, 0x50u, 0u, 4u);
                    pc = 0x420277ACu;
                    break;
                }
                case 0x420277ACu: {
                    pc = 0x420277E8u;
                    break;
                }
                case 0x420277AEu: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x420277B1u;
                    break;
                }
                case 0x420277B1u: {
                    load_reg(R::Eax, R::Ecx, 0x20u, false);
                    pc = 0x420277B4u;
                    break;
                }
                case 0x420277B4u: {
                    reg_binary_imm(R::Eax, 0xFFFFFFE3u, Binary::And);
                    pc = 0x420277B7u;
                    break;
                }
                case 0x420277B7u: {
                    reg_binary_imm(R::Eax, 0x2u, Binary::Or);
                    pc = 0x420277BAu;
                    break;
                }
                case 0x420277BAu: {
                    store_reg(R::Ecx, 0x20u, R::Eax, false);
                    pc = 0x420277BDu;
                    break;
                }
                case 0x420277BDu: {
                    load_reg(R::Eax, R::Ebp, 0x18u, true);
                    pc = 0x420277C0u;
                    break;
                }
                case 0x420277C0u: {
                    instruction(pc, Op::Fld64, R::Eax, 0x0u, 8u, 0u);
                    pc = 0x420277C2u;
                    break;
                }
                case 0x420277C2u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420277C5u;
                    break;
                }
                case 0x420277C5u: {
                    instruction(pc, Op::Fstp64, R::Eax, 0x10u, 0u, 8u);
                    pc = 0x420277C8u;
                    break;
                }
                case 0x420277C8u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420277CBu;
                    break;
                }
                case 0x420277CBu: {
                    memory_binary_reg(R::Eax, 0x60u, false, R::Ebx, Binary::Or);
                    pc = 0x420277CEu;
                    break;
                }
                case 0x420277CEu: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x420277D1u;
                    break;
                }
                case 0x420277D1u: {
                    load_reg(R::Ebx, R::Ebp, 0x1Cu, true);
                    pc = 0x420277D4u;
                    break;
                }
                case 0x420277D4u: {
                    load_reg(R::Eax, R::Ecx, 0x60u, false);
                    pc = 0x420277D7u;
                    break;
                }
                case 0x420277D7u: {
                    reg_binary_imm(R::Eax, 0xFFFFFFE3u, Binary::And);
                    pc = 0x420277DAu;
                    break;
                }
                case 0x420277DAu: {
                    reg_binary_imm(R::Eax, 0x2u, Binary::Or);
                    pc = 0x420277DDu;
                    break;
                }
                case 0x420277DDu: {
                    store_reg(R::Ecx, 0x60u, R::Eax, false);
                    pc = 0x420277E0u;
                    break;
                }
                case 0x420277E0u: {
                    load_reg(R::Eax, R::Ebp, 0x8u, true);
                    pc = 0x420277E3u;
                    break;
                }
                case 0x420277E3u: {
                    instruction(pc, Op::Fld64, R::Ebx, 0x0u, 8u, 0u);
                    pc = 0x420277E5u;
                    break;
                }
                case 0x420277E5u: {
                    instruction(pc, Op::Fstp64, R::Eax, 0x50u, 0u, 8u);
                    pc = 0x420277E8u;
                    break;
                }
                case 0x420277E8u: {
                    status_child(pc);
                    pc = 0x420277EDu;
                    break;
                }
                case 0x420277EDu: {
                    lea(R::Eax, R::Ebp, 0x8u);
                    pc = 0x420277F0u;
                    break;
                }
                case 0x420277F0u: {
                    push_reg(R::Eax);
                    pc = 0x420277F1u;
                    break;
                }
                case 0x420277F1u: {
                    push_literal(0x1u);
                    pc = 0x420277F3u;
                    break;
                }
                case 0x420277F3u: {
                    push_literal(0x0u);
                    pc = 0x420277F5u;
                    break;
                }
                case 0x420277F5u: {
                    push_reg(R::Edi);
                    pc = 0x420277F6u;
                    break;
                }
                case 0x420277F6u: {
                    import_call();
                    pc = 0x420277FCu;
                    break;
                }
                case 0x420277FCu: {
                    load_reg(R::Ecx, R::Ebp, 0x8u, true);
                    pc = 0x420277FFu;
                    break;
                }
                case 0x420277FFu: {
                    test_memory(R::Ecx, 0x8u, 1u, false, 0x10u);
                    pc = 0x42027803u;
                    break;
                }
                case 0x42027803u: {
                    pc = zero_flag() ? 0x42027808u : 0x42027805u;
                    break;
                }
                case 0x42027805u: {
                    memory_binary_imm(R::Esi, 0x0u, false, 0xFFFFFFFEu, Binary::And);
                    pc = 0x42027808u;
                    break;
                }
                case 0x42027808u: {
                    test_memory(R::Ecx, 0x8u, 1u, false, 0x8u);
                    pc = 0x4202780Cu;
                    break;
                }
                case 0x4202780Cu: {
                    pc = zero_flag() ? 0x42027811u : 0x4202780Eu;
                    break;
                }
                case 0x4202780Eu: {
                    memory_binary_imm(R::Esi, 0x0u, false, 0xFFFFFFFBu, Binary::And);
                    pc = 0x42027811u;
                    break;
                }
                case 0x42027811u: {
                    test_memory(R::Ecx, 0x8u, 1u, false, 0x4u);
                    pc = 0x42027815u;
                    break;
                }
                case 0x42027815u: {
                    pc = zero_flag() ? 0x4202781Au : 0x42027817u;
                    break;
                }
                case 0x42027817u: {
                    memory_binary_imm(R::Esi, 0x0u, false, 0xFFFFFFF7u, Binary::And);
                    pc = 0x4202781Au;
                    break;
                }
                case 0x4202781Au: {
                    test_memory(R::Ecx, 0x8u, 1u, false, 0x2u);
                    pc = 0x4202781Eu;
                    break;
                }
                case 0x4202781Eu: {
                    pc = zero_flag() ? 0x42027823u : 0x42027820u;
                    break;
                }
                case 0x42027820u: {
                    memory_binary_imm(R::Esi, 0x0u, false, 0xFFFFFFEFu, Binary::And);
                    pc = 0x42027823u;
                    break;
                }
                case 0x42027823u: {
                    test_memory(R::Ecx, 0x8u, 1u, false, 0x1u);
                    pc = 0x42027827u;
                    break;
                }
                case 0x42027827u: {
                    pc = zero_flag() ? 0x4202782Cu : 0x42027829u;
                    break;
                }
                case 0x42027829u: {
                    memory_binary_imm(R::Esi, 0x0u, false, 0xFFFFFFDFu, Binary::And);
                    pc = 0x4202782Cu;
                    break;
                }
                case 0x4202782Cu: {
                    load_reg(R::Eax, R::Ecx, 0x0u, false);
                    pc = 0x4202782Eu;
                    break;
                }
                case 0x4202782Eu: {
                    set(R::Edx, 0xFFFFF3FFu);
                    pc = 0x42027833u;
                    break;
                }
                case 0x42027833u: {
                    reg_binary_imm(R::Eax, 0x3u, Binary::And);
                    pc = 0x42027836u;
                    break;
                }
                case 0x42027836u: {
                    arithmetic_imm(R::Eax, 0x0u, false);
                    pc = 0x42027839u;
                    break;
                }
                case 0x42027839u: {
                    pc = zero_flag() ? 0x42027870u : 0x4202783Bu;
                    break;
                }
                case 0x4202783Bu: {
                    arithmetic_imm(R::Eax, 0x1u, false);
                    pc = 0x4202783Eu;
                    break;
                }
                case 0x4202783Eu: {
                    pc = zero_flag() ? 0x42027862u : 0x42027840u;
                    break;
                }
                case 0x42027840u: {
                    arithmetic_imm(R::Eax, 0x1u, false);
                    pc = 0x42027843u;
                    break;
                }
                case 0x42027843u: {
                    pc = zero_flag() ? 0x42027852u : 0x42027845u;
                    break;
                }
                case 0x42027845u: {
                    arithmetic_imm(R::Eax, 0x1u, false);
                    pc = 0x42027848u;
                    break;
                }
                case 0x42027848u: {
                    pc = zero_flag() ? 0x4202784Au : 0x42027872u;
                    break;
                }
                case 0x4202784Au: {
                    memory_binary_imm(R::Esi, 0x0u, false, 0xC00u, Binary::Or);
                    pc = 0x42027850u;
                    break;
                }
                case 0x42027850u: {
                    pc = 0x42027872u;
                    break;
                }
                case 0x42027852u: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x42027854u;
                    break;
                }
                case 0x42027854u: {
                    reg_binary_imm(R::Eax, 0xFFFFFBFFu, Binary::And);
                    pc = 0x42027859u;
                    break;
                }
                case 0x42027859u: {
                    reg_binary_imm(R::Eax, 0x800u, Binary::Or);
                    pc = 0x4202785Eu;
                    break;
                }
                case 0x4202785Eu: {
                    store_reg(R::Esi, 0x0u, R::Eax, false);
                    pc = 0x42027860u;
                    break;
                }
                case 0x42027860u: {
                    pc = 0x42027872u;
                    break;
                }
                case 0x42027862u: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x42027864u;
                    break;
                }
                case 0x42027864u: {
                    reg_binary_imm(R::Eax, 0xFFFFF7FFu, Binary::And);
                    pc = 0x42027869u;
                    break;
                }
                case 0x42027869u: {
                    reg_binary_imm(R::Eax, 0x400u, Binary::Or);
                    pc = 0x4202786Eu;
                    break;
                }
                case 0x4202786Eu: {
                    pc = 0x4202785Eu;
                    break;
                }
                case 0x42027870u: {
                    memory_binary_reg(R::Esi, 0x0u, false, R::Edx, Binary::And);
                    pc = 0x42027872u;
                    break;
                }
                case 0x42027872u: {
                    load_reg(R::Eax, R::Ecx, 0x0u, false);
                    pc = 0x42027874u;
                    break;
                }
                case 0x42027874u: {
                    shift(R::Eax, 0x2u, false);
                    pc = 0x42027877u;
                    break;
                }
                case 0x42027877u: {
                    reg_binary_imm(R::Eax, 0x7u, Binary::And);
                    pc = 0x4202787Au;
                    break;
                }
                case 0x4202787Au: {
                    arithmetic_imm(R::Eax, 0x0u, false);
                    pc = 0x4202787Du;
                    break;
                }
                case 0x4202787Du: {
                    pc = zero_flag() ? 0x42027898u : 0x4202787Fu;
                    break;
                }
                case 0x4202787Fu: {
                    arithmetic_imm(R::Eax, 0x1u, false);
                    pc = 0x42027882u;
                    break;
                }
                case 0x42027882u: {
                    pc = zero_flag() ? 0x4202788Du : 0x42027884u;
                    break;
                }
                case 0x42027884u: {
                    arithmetic_imm(R::Eax, 0x1u, false);
                    pc = 0x42027887u;
                    break;
                }
                case 0x42027887u: {
                    pc = zero_flag() ? 0x42027889u : 0x420278A3u;
                    break;
                }
                case 0x42027889u: {
                    memory_binary_reg(R::Esi, 0x0u, false, R::Edx, Binary::And);
                    pc = 0x4202788Bu;
                    break;
                }
                case 0x4202788Bu: {
                    pc = 0x420278A3u;
                    break;
                }
                case 0x4202788Du: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x4202788Fu;
                    break;
                }
                case 0x4202788Fu: {
                    reg_binary_reg(R::Eax, R::Edx, Binary::And);
                    pc = 0x42027891u;
                    break;
                }
                case 0x42027891u: {
                    reg_binary_imm(R::Eax, 0x200u, Binary::Or);
                    pc = 0x42027896u;
                    break;
                }
                case 0x42027896u: {
                    pc = 0x420278A1u;
                    break;
                }
                case 0x42027898u: {
                    load_reg(R::Eax, R::Esi, 0x0u, false);
                    pc = 0x4202789Au;
                    break;
                }
                case 0x4202789Au: {
                    reg_binary_reg(R::Eax, R::Edx, Binary::And);
                    pc = 0x4202789Cu;
                    break;
                }
                case 0x4202789Cu: {
                    reg_binary_imm(R::Eax, 0x300u, Binary::Or);
                    pc = 0x420278A1u;
                    break;
                }
                case 0x420278A1u: {
                    store_reg(R::Esi, 0x0u, R::Eax, false);
                    pc = 0x420278A3u;
                    break;
                }
                case 0x420278A3u: {
                    compare_memory(R::Ebp, 0x20u, 4u, true, 0x0u);
                    pc = 0x420278A7u;
                    break;
                }
                case 0x420278A7u: {
                    pop_reg(R::Esi);
                    pc = 0x420278A8u;
                    break;
                }
                case 0x420278A8u: {
                    pc = zero_flag() ? 0x420278B1u : 0x420278AAu;
                    break;
                }
                case 0x420278AAu: {
                    instruction(pc, Op::Fld32, R::Ecx, 0x50u, 4u, 0u);
                    pc = 0x420278ADu;
                    break;
                }
                case 0x420278ADu: {
                    instruction(pc, Op::Fstp32, R::Ebx, 0x0u, 0u, 4u);
                    pc = 0x420278AFu;
                    break;
                }
                case 0x420278AFu: {
                    pc = 0x420278B6u;
                    break;
                }
                case 0x420278B1u: {
                    instruction(pc, Op::Fld64, R::Ecx, 0x50u, 8u, 0u);
                    pc = 0x420278B4u;
                    break;
                }
                case 0x420278B4u: {
                    instruction(pc, Op::Fstp64, R::Ebx, 0x0u, 0u, 8u);
                    pc = 0x420278B6u;
                    break;
                }
                case 0x420278B6u: {
                    pop_reg(R::Edi);
                    pc = 0x420278B7u;
                    break;
                }
                case 0x420278B7u: {
                    pop_reg(R::Ebx);
                    pc = 0x420278B8u;
                    break;
                }
                case 0x420278B8u: {
                    pop_reg(R::Ebp);
                    pc = 0x420278B9u;
                    break;
                }
                case 0x420278B9u: {
                    cpu.return_from_closed(entered.return_eip, 0);
                    return;
                }
                default:
                    reject("record reporter reached an unselected instruction");
            }
        }
    }
};
} // namespace

void report_runtime_math_record_420275c9_ordinary(const CandidateNativeCallBoundary& call,
                                                  CandidateNativeAbiState& cpu,
                                                  CandidateNativeFpState& fp,
                                                  CandidateNativeConditionState& flags,
                                                  RuntimeMathRecordReportNativeComponents& components) {
    RecordReportSource(call, cpu, fp, flags, components).run();
}
} // namespace fc
