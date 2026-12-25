#include "fc/runtime_math_status_native.hpp"

#ifndef FC_RUNTIME_MATH_STATUS_TRACE
#define FC_RUNTIME_MATH_STATUS_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using R = CandidateNativeRegister;
using Op = CandidateNativeFpOpcode;

[[noreturn]] void reject(const char *reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}

void push_register(CandidateNativeAbiState &cpu, R source) {
    const auto stack = cpu.reg(R::Esp);
    const auto value = cpu.reg(source);
    const U captured_stack = stack.read();
    const U captured_value = value.read();
    cpu.push_word_with_captured_esp(captured_stack, captured_value);
}

void instruction(U site, Op opcode, CandidateNativeAbiState &cpu, CandidateNativeFpState &fp,
                 CandidateNativeConditionState &conditions,
                 const RuntimeMathStatusNativeComponents &components) {
    CandidateNativeFpInstruction request{};
    request.opcode = opcode;
    if (opcode == Op::Wait && components.wait_42044965)
        request.origin = *components.wait_42044965;
    request.origin.evidence_instruction = site;
    if (opcode == Op::FnstswMemory16)
        request.origin.memory_token = cpu.reg(R::Ebp).read() - 4u;

    auto prepared = fp.prepare_instruction(request, components.numeric, conditions);
    const auto completion = prepared.completion();
    if (prepared.writeback() == CandidateNativeFpWriteback::Produced) {
        const auto bytes = prepared.result_bytes();
        if (opcode != Op::FnstswMemory16 || bytes.size != 2 ||
            prepared.result_destination() != CandidateNativeFpResultDestination::MemoryOperand)
            reject("math status source received an unrelated instruction output");
        cpu.write_stack_bytes(*request.origin.memory_token, {bytes.bytes.data(), bytes.size});
    }
    fp.commit_instruction(prepared, conditions);
    if (completion == CandidateNativeFpCompletion::ExceptionDelivered)
        reject(
            "math status WAIT delivered an exception; native continuation is outside ordinary source scope");
}
} // namespace

void query_runtime_math_status_4204495f_ordinary(const CandidateNativeCallBoundary &call,
                                                 CandidateNativeAbiState &cpu,
                                                 CandidateNativeFpState &fp,
                                                 CandidateNativeConditionState &conditions,
                                                 const RuntimeMathStatusNativeComponents &components) {
    (void)cpu.primitive_context(call);
    if (cpu.reg(R::Esp).read() != call.entry_esp)
        reject("math status entry ESP differs from its issued CALL");
    U pc = 0x4204495Fu;
    for (;;) {
        FC_RUNTIME_MATH_STATUS_TRACE(pc, cpu, fp, conditions);
        switch (pc) {
            case 0x4204495Fu:
                pc = 0x42044961u;
                break;
            case 0x42044961u:
                push_register(cpu, R::Ebp);
                pc = 0x42044962u;
                break;
            case 0x42044962u:
                cpu.reg(R::Ebp) = cpu.reg(R::Esp);
                pc = 0x42044964u;
                break;
            case 0x42044964u:
                push_register(cpu, R::Ecx);
                pc = 0x42044965u;
                break;
            case 0x42044965u:
                instruction(pc, Op::Wait, cpu, fp, conditions, components);
                pc = 0x42044966u;
                break;
            case 0x42044966u:
                instruction(pc, Op::FnstswMemory16, cpu, fp, conditions, components);
                pc = 0x42044969u;
                break;
            case 0x42044969u: {
                const U token = cpu.reg(R::Ebp).read() - 4u;
                const auto bytes = cpu.read_stack_bytes(token, 2);
                if (bytes.size() != 2)
                    reject("math status reload has an incorrect extent");
                const U word = U(bytes[0]) | (U(bytes[1]) << 8);
                cpu.define_register(R::Eax, word | ((word & 0x8000u) ? 0xFFFF0000u : 0u));
                pc = 0x4204496Du;
                break;
            }
            case 0x4204496Du:
                cpu.reg(R::Esp) = cpu.reg(R::Ebp);
                cpu.define_register(R::Ebp, cpu.pop_word());
                pc = 0x4204496Eu;
                break;
            case 0x4204496Eu:
                cpu.return_from_closed(call.return_eip, 0);
                return;
            default:
                reject("math status source reached an unselected instruction");
        }
    }
}
} // namespace fc
