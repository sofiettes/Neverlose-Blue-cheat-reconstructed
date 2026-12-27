#include "fc/runtime_math_status_clear_native.hpp"

#ifndef FC_RUNTIME_MATH_STATUS_CLEAR_TRACE
#define FC_RUNTIME_MATH_STATUS_CLEAR_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using R = CandidateNativeRegister;
using Op = CandidateNativeFpOpcode;

[[noreturn]] void reject(const char* reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}

void push_register(CandidateNativeAbiState& cpu, R source) {
    const auto stack = cpu.reg(R::Esp);
    const auto value = cpu.reg(source);
    const U token = stack.read();
    const U captured = value.read();
    cpu.push_word_with_captured_esp(token, captured);
}

void instruction(U site, Op opcode, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                 CandidateNativeConditionState& conditions,
                 CandidateNativeFpInstructionBackend& backend) {
    CandidateNativeFpInstruction request{};
    request.opcode = opcode;
    request.origin.evidence_instruction = site;
    if (opcode == Op::FnstswMemory16)
        request.origin.memory_token = cpu.reg(R::Ebp).read() - 4u;
    auto prepared = fp.prepare_instruction(request, backend, conditions);
    if (prepared.writeback() == CandidateNativeFpWriteback::Produced) {
        const auto output = prepared.result_bytes();
        if (opcode != Op::FnstswMemory16 || output.size != 2 ||
            prepared.result_destination() != CandidateNativeFpResultDestination::MemoryOperand)
            reject("status clear source received an unrelated instruction result");
        cpu.write_stack_bytes(*request.origin.memory_token, {output.bytes.data(), output.size});
    }
    fp.commit_instruction(prepared, conditions);
}
} // namespace

void clear_runtime_math_status_42044924_ordinary(const CandidateNativeCallBoundary& call,
                                                 CandidateNativeAbiState& cpu,
                                                 CandidateNativeFpState& fp,
                                                 CandidateNativeConditionState& conditions,
                                                 CandidateNativeFpInstructionBackend& backend) {
    (void)cpu.primitive_context(call);
    if (cpu.reg(R::Esp).read() != call.entry_esp)
        reject("status clear entry ESP differs from its issued CALL");
    U pc = 0x42044924u;
    for (;;) {
        FC_RUNTIME_MATH_STATUS_CLEAR_TRACE(pc, cpu, fp, conditions);
        switch (pc) {
            case 0x42044924u:
                pc = 0x42044926u;
                break;
            case 0x42044926u:
                push_register(cpu, R::Ebp);
                pc = 0x42044927u;
                break;
            case 0x42044927u:
                cpu.reg(R::Ebp) = cpu.reg(R::Esp);
                pc = 0x42044929u;
                break;
            case 0x42044929u:
                push_register(cpu, R::Ecx);
                pc = 0x4204492Au;
                break;
            case 0x4204492Au:
                instruction(pc, Op::FnstswMemory16, cpu, fp, conditions, backend);
                pc = 0x4204492Du;
                break;
            case 0x4204492Du:
                instruction(pc, Op::Fnclex, cpu, fp, conditions, backend);
                pc = 0x4204492Fu;
                break;
            case 0x4204492Fu: {
                const U token = cpu.reg(R::Ebp).read() - 4u;
                const auto bytes = cpu.read_stack_bytes(token, 2);
                if (bytes.size() != 2)
                    reject("status clear reload has an incorrect extent");
                const U word = U(bytes[0]) | (U(bytes[1]) << 8);
                cpu.define_register(R::Eax, word | ((word & 0x8000u) ? 0xFFFF0000u : 0u));
                pc = 0x42044933u;
                break;
            }
            case 0x42044933u:
                cpu.reg(R::Esp) = cpu.reg(R::Ebp);
                cpu.define_register(R::Ebp, cpu.pop_word());
                pc = 0x42044934u;
                break;
            case 0x42044934u:
                cpu.return_from_closed(call.return_eip, 0);
                return;
            default:
                reject("status clear source reached an unselected instruction");
        }
    }
}
} // namespace fc
