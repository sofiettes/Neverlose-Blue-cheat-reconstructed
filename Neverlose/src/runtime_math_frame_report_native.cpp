#include "fc/runtime_math_frame_report_native.hpp"
#include "fc/runtime_math_record_report_native.hpp"
#include <bit>

#ifndef FC_RUNTIME_MATH_FRAME_REPORT_TRACE
#define FC_RUNTIME_MATH_FRAME_REPORT_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using R = CandidateNativeRegister;
using Evidence = RuntimeMathFrameReportNativeEvidenceCallee;
constexpr U CF = 1u, PF = 4u, AF = 0x10u, ZF = 0x40u, SF = 0x80u, OF = 0x800u;
constexpr U All = 0x8D5u;

[[noreturn]] void reject(const char* reason) {
    throw UnsupportedCandidateNativeAbiPath(reason);
}

struct RecordBinding {
    RuntimeMathFrameReportNativeUnresolvedCallBindings& binding;
};

struct RecordSource {
    RuntimeMathRecordReportNativeComponents& components;
};

void call_record(RecordBinding route, const CandidateNativeCallBoundary& call,
                 CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                 CandidateNativeConditionState& conditions) {
    CandidateNativeOpaqueFpCall joint(call, cpu, fp, conditions);
    route.binding.unresolved_direct_call(Evidence::Direct420275c9, joint.context());
    joint.complete();
}

void call_record(RecordSource route, const CandidateNativeCallBoundary& call,
                 CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
                 CandidateNativeConditionState& conditions) {
    report_runtime_math_record_420275c9_ordinary(call, cpu, fp, conditions, route.components);
}

template <class RecordRoute> class FrameReportSource {
    const CandidateNativeCallBoundary entered;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& conditions;
    const RecordRoute route;

    U stack_word(U address) {
        const auto bytes = cpu.read_stack_bytes(address, 4);
        if (bytes.size() != 4)
            reject("frame-report source requires one exact checked stack DWORD");
        U value = 0;
        for (U byte = 0; byte < 4; ++byte)
            value |= U(bytes[byte]) << (8u * byte);
        return value;
    }

    void push_register(R source) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const CandidateNativeDeferredWord saved_value(cpu.reg(source));
        const U sp = saved_sp.read(), value = saved_value.read();
        cpu.push_word_with_captured_esp(sp, value);
    }

    void push_zero() {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const U sp = saved_sp.read();
        cpu.push_word_with_captured_esp(sp, 0u);
    }

    void push_formal(U displacement) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const CandidateNativeDeferredWord saved_bp(cpu.reg(R::Ebp));
        const U sp = saved_sp.read(), address = saved_bp.read() + displacement;
        const U value = stack_word(address);
        cpu.push_word_with_captured_esp(sp, value);
    }

    void call_lower() {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const U sp = saved_sp.read();
        const auto call = cpu.begin_call_with_captured_esp(0x4202751Fu, 5u, sp);
        call_record(route, call, cpu, fp, conditions);
    }

    void clean_arguments() {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const U left = saved_sp.read(), right = 0x1Cu, value = left + right;
        const bool carry = value < left;
        const bool overflow = (~(left ^ right) & (left ^ value) & 0x80000000u) != 0;
        const U flags = (carry ? CF : 0u) | (overflow ? OF : 0u) | (value == 0 ? ZF : 0u) |
                        ((value & 0x80000000u) ? SF : 0u) | ((left ^ right ^ value) & AF) |
                        ((std::popcount(value & 0xFFu) % 2 == 0) ? PF : 0u);
        cpu.define_register(R::Esp, value);
        conditions.apply({All, flags, 0});
    }

public:
    FrameReportSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                      CandidateNativeFpState& fp, CandidateNativeConditionState& conditions,
                      RecordRoute route)
        : entered(call), cpu(cpu), fp(fp), conditions(conditions), route(route) {
        (void)cpu.primitive_context(entered);
        if (cpu.reg(R::Esp).read() != entered.entry_esp)
            reject("frame-report entry ESP differs from its issued CALL");
    }

    void run() {
        U pc = 0x42027506u;
        for (;;) {
            FC_RUNTIME_MATH_FRAME_REPORT_TRACE(pc, cpu, fp, conditions);
            switch (pc) {
                case 0x42027506u:
                    pc = 0x42027508u;
                    break;
                case 0x42027508u:
                    push_register(R::Ebp);
                    pc = 0x42027509u;
                    break;
                case 0x42027509u:
                    cpu.reg(R::Ebp) = cpu.reg(R::Esp);
                    pc = 0x4202750Bu;
                    break;
                case 0x4202750Bu:
                    push_zero();
                    pc = 0x4202750Du;
                    break;
                case 0x4202750Du:
                    push_formal(0x1Cu);
                    pc = 0x42027510u;
                    break;
                case 0x42027510u:
                    push_formal(0x18u);
                    pc = 0x42027513u;
                    break;
                case 0x42027513u:
                    push_formal(0x14u);
                    pc = 0x42027516u;
                    break;
                case 0x42027516u:
                    push_formal(0x10u);
                    pc = 0x42027519u;
                    break;
                case 0x42027519u:
                    push_formal(0xCu);
                    pc = 0x4202751Cu;
                    break;
                case 0x4202751Cu:
                    push_formal(0x8u);
                    pc = 0x4202751Fu;
                    break;
                case 0x4202751Fu:
                    call_lower();
                    pc = 0x42027524u;
                    break;
                case 0x42027524u:
                    clean_arguments();
                    pc = 0x42027527u;
                    break;
                case 0x42027527u:
                    cpu.define_register(R::Ebp, cpu.pop_word());
                    pc = 0x42027528u;
                    break;
                case 0x42027528u:
                    cpu.return_from_closed(entered.return_eip, 0);
                    return;
                default:
                    reject("frame-report source reached an unselected instruction");
            }
        }
    }
};
} // namespace

void report_runtime_math_frame_42027506_ordinary(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& conditions,
    RuntimeMathFrameReportNativeUnresolvedCallBindings& bindings) {
    FrameReportSource<RecordBinding>(call, cpu, fp, conditions, RecordBinding{bindings}).run();
}

void report_runtime_math_frame_42027506_ordinary(const CandidateNativeCallBoundary& call,
                                                 CandidateNativeAbiState& cpu,
                                                 CandidateNativeFpState& fp,
                                                 CandidateNativeConditionState& conditions,
                                                 RuntimeMathRecordReportNativeComponents& components) {
    FrameReportSource<RecordSource>(call, cpu, fp, conditions, RecordSource{components}).run();
}
} // namespace fc
