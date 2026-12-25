#include "fc/runtime_math_context_api_wrappers_native.hpp"
#include <bit>

#ifndef FC_RUNTIME_MATH_CONTEXT_API_WRAPPERS_TRACE
#define FC_RUNTIME_MATH_CONTEXT_API_WRAPPERS_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using R = CandidateNativeRegister;
using Direct = RuntimeMathContextApiWrappersNativeEvidenceCallee;
using Exit = RuntimeMathContextApiWrappersNativeExit;
constexpr U CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800, All = 0x8D5;

[[noreturn]] void unsupported(const char* why) {
    throw UnsupportedCandidateNativeAbiPath(why);
}

class ContextApiWrappersSource {
    const CandidateNativeCallBoundary entered;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& conditions;
    RuntimeMathContextApiWrappersNativeUnresolvedCallBindings& unresolved;

    void set(R destination, U value) {
        cpu.define_register(destination, value);
    }

    U word(U address, bool stack) {
        const auto bytes =
            stack ? cpu.read_stack_bytes(address, 4) : cpu.storage().read_bytes(address, 4);
        if (bytes.size() != 4)
            unsupported("context API wrapper requires an exact checked DWORD");
        U value = 0;
        for (U i = 0; i < 4; ++i)
            value |= U(bytes[i]) << (8 * i);
        return value;
    }

    U status(U result) {
        return (result == 0 ? ZF : 0) | ((result & 0x80000000u) ? SF : 0) |
               ((std::popcount(result & 0xFFu) % 2 == 0) ? PF : 0);
    }

    void push_register(R source) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp)), saved_value(cpu.reg(source));
        const U sp = saved_sp.read(), value = saved_value.read();
        cpu.push_word_with_captured_esp(sp, value);
    }

    void push_constant(U value) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        cpu.push_word_with_captured_esp(saved_sp.read(), value);
    }

    void push_formal(U offset) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp)), saved_bp(cpu.reg(R::Ebp));
        const U sp = saved_sp.read(), address = saved_bp.read() + offset, value = word(address, true);
        cpu.push_word_with_captured_esp(sp, value);
    }

    void add_esp16() {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const U left = saved_sp.read(), right = 16u, result = left + right;
        const U flags = status(result) | (result < left ? CF : 0) |
                        (((~(left ^ right) & (left ^ result) & 0x80000000u) != 0) ? OF : 0) |
                        ((left ^ right ^ result) & AF);
        set(R::Esp, result);
        conditions.apply({All, flags, 0});
    }

    void direct_call(U site) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const auto call = cpu.begin_call_with_captured_esp(site, 5, saved_sp.read());
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, conditions);
        unresolved.unresolved_direct_call(Direct::Direct4203ffb0, joint.context());
        joint.complete();
    }

    void guard_call(U site) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
        const U sp = saved_sp.read(), target = word(0x42529000u, false);
        const auto call = cpu.begin_call_with_captured_esp(site, 6, sp);
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, conditions);
        unresolved.unresolved_indirect_call(target, joint.context());
        joint.complete();
    }

    void register_call(U site) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp)), saved_target(cpu.reg(R::Esi));
        const U sp = saved_sp.read(), target = saved_target.read();
        const auto call = cpu.begin_call_with_captured_esp(site, 2, sp);
        CandidateNativeOpaqueFpCall joint(call, cpu, fp, conditions);
        unresolved.unresolved_indirect_call(target, joint.context());
        joint.complete();
    }

    Exit tail_frontier(U site, U cell) {
        (void)cpu.primitive_context(entered);
        const U target = word(cell, false);
        (void)cpu.primitive_context(entered);
        // The JMP creates no CALL phase, return word, ESP acquisition or RET.
        return RuntimeMathContextApiTailFrontier{entered, site, 6u, target};
    }

  public:
    ContextApiWrappersSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                             CandidateNativeFpState& fp, CandidateNativeConditionState& conditions,
                             RuntimeMathContextApiWrappersNativeUnresolvedCallBindings& unresolved)
        : entered(call), cpu(cpu), fp(fp), conditions(conditions), unresolved(unresolved) {
        (void)cpu.primitive_context(entered);
        if (cpu.reg(R::Esp).read() != entered.entry_esp)
            unsupported("context API wrapper entry ESP differs from its issued CALL");
    }

    Exit run(U pc) {
        for (;;) {
            FC_RUNTIME_MATH_CONTEXT_API_WRAPPERS_TRACE(pc, cpu, fp, conditions);
            switch (pc) {
                case 0x4203FA50u: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Edi));
                    cpu.reg(R::Edi) = saved_value;
                    pc = 0x4203FA52u;
                    break;
                }
                case 0x4203FA52u: {
                    push_register(R::Ebp);
                    pc = 0x4203FA53u;
                    break;
                }
                case 0x4203FA53u: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Esp));
                    cpu.reg(R::Ebp) = saved_value;
                    pc = 0x4203FA55u;
                    break;
                }
                case 0x4203FA55u: {
                    push_register(R::Esi);
                    pc = 0x4203FA56u;
                    break;
                }
                case 0x4203FA56u: {
                    push_constant(0x42165FDCu);
                    pc = 0x4203FA5Bu;
                    break;
                }
                case 0x4203FA5Bu: {
                    push_constant(0x42165FD4u);
                    pc = 0x4203FA60u;
                    break;
                }
                case 0x4203FA60u: {
                    push_constant(0x4219197Cu);
                    pc = 0x4203FA65u;
                    break;
                }
                case 0x4203FA65u: {
                    push_constant(0x21u);
                    pc = 0x4203FA67u;
                    break;
                }
                case 0x4203FA67u: {
                    direct_call(pc);
                    pc = 0x4203FA6Cu;
                    break;
                }
                case 0x4203FA6Cu: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Eax));
                    cpu.reg(R::Esi) = saved_value;
                    pc = 0x4203FA6Eu;
                    break;
                }
                case 0x4203FA6Eu: {
                    add_esp16();
                    pc = 0x4203FA71u;
                    break;
                }
                case 0x4203FA71u: {
                    const CandidateNativeDeferredWord saved_esi(cpu.reg(R::Esi));
                    conditions.apply({All & ~AF, status(saved_esi.read()), AF});
                    pc = 0x4203FA73u;
                    break;
                }
                case 0x4203FA73u: {
                    pc = (conditions.read(ZF) & ZF) != 0 ? 0x4203FA87u : 0x4203FA75u;
                    break;
                }
                case 0x4203FA75u: {
                    push_formal(8u);
                    pc = 0x4203FA78u;
                    break;
                }
                case 0x4203FA78u: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Esi));
                    cpu.reg(R::Ecx) = saved_value;
                    pc = 0x4203FA7Au;
                    break;
                }
                case 0x4203FA7Au: {
                    guard_call(pc);
                    pc = 0x4203FA80u;
                    break;
                }
                case 0x4203FA80u: {
                    register_call(pc);
                    pc = 0x4203FA82u;
                    break;
                }
                case 0x4203FA82u: {
                    set(R::Esi, cpu.pop_word());
                    pc = 0x4203FA83u;
                    break;
                }
                case 0x4203FA83u: {
                    set(R::Ebp, cpu.pop_word());
                    pc = 0x4203FA84u;
                    break;
                }
                case 0x4203FA84u: {
                    cpu.return_from_closed(entered.return_eip, 4u);
                    return RuntimeMathContextApiSourceReturned{};
                }
                case 0x4203FA87u: {
                    set(R::Esi, cpu.pop_word());
                    pc = 0x4203FA88u;
                    break;
                }
                case 0x4203FA88u: {
                    set(R::Ebp, cpu.pop_word());
                    pc = 0x4203FA89u;
                    break;
                }
                case 0x4203FA89u: {
                    return tail_frontier(pc, 0x421B8F84u);
                }
                case 0x4203FA8Fu: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Edi));
                    cpu.reg(R::Edi) = saved_value;
                    pc = 0x4203FA91u;
                    break;
                }
                case 0x4203FA91u: {
                    push_register(R::Ebp);
                    pc = 0x4203FA92u;
                    break;
                }
                case 0x4203FA92u: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Esp));
                    cpu.reg(R::Ebp) = saved_value;
                    pc = 0x4203FA94u;
                    break;
                }
                case 0x4203FA94u: {
                    push_register(R::Esi);
                    pc = 0x4203FA95u;
                    break;
                }
                case 0x4203FA95u: {
                    push_constant(0x42165FE4u);
                    pc = 0x4203FA9Au;
                    break;
                }
                case 0x4203FA9Au: {
                    push_constant(0x42165FDCu);
                    pc = 0x4203FA9Fu;
                    break;
                }
                case 0x4203FA9Fu: {
                    push_constant(0x42191970u);
                    pc = 0x4203FAA4u;
                    break;
                }
                case 0x4203FAA4u: {
                    push_constant(0x22u);
                    pc = 0x4203FAA6u;
                    break;
                }
                case 0x4203FAA6u: {
                    direct_call(pc);
                    pc = 0x4203FAABu;
                    break;
                }
                case 0x4203FAABu: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Eax));
                    cpu.reg(R::Esi) = saved_value;
                    pc = 0x4203FAADu;
                    break;
                }
                case 0x4203FAADu: {
                    add_esp16();
                    pc = 0x4203FAB0u;
                    break;
                }
                case 0x4203FAB0u: {
                    const CandidateNativeDeferredWord saved_esi(cpu.reg(R::Esi));
                    conditions.apply({All & ~AF, status(saved_esi.read()), AF});
                    pc = 0x4203FAB2u;
                    break;
                }
                case 0x4203FAB2u: {
                    pc = (conditions.read(ZF) & ZF) != 0 ? 0x4203FAC9u : 0x4203FAB4u;
                    break;
                }
                case 0x4203FAB4u: {
                    push_formal(12u);
                    pc = 0x4203FAB7u;
                    break;
                }
                case 0x4203FAB7u: {
                    const CandidateNativeDeferredWord saved_value(cpu.reg(R::Esi));
                    cpu.reg(R::Ecx) = saved_value;
                    pc = 0x4203FAB9u;
                    break;
                }
                case 0x4203FAB9u: {
                    push_formal(8u);
                    pc = 0x4203FABCu;
                    break;
                }
                case 0x4203FABCu: {
                    guard_call(pc);
                    pc = 0x4203FAC2u;
                    break;
                }
                case 0x4203FAC2u: {
                    register_call(pc);
                    pc = 0x4203FAC4u;
                    break;
                }
                case 0x4203FAC4u: {
                    set(R::Esi, cpu.pop_word());
                    pc = 0x4203FAC5u;
                    break;
                }
                case 0x4203FAC5u: {
                    set(R::Ebp, cpu.pop_word());
                    pc = 0x4203FAC6u;
                    break;
                }
                case 0x4203FAC6u: {
                    cpu.return_from_closed(entered.return_eip, 8u);
                    return RuntimeMathContextApiSourceReturned{};
                }
                case 0x4203FAC9u: {
                    set(R::Esi, cpu.pop_word());
                    pc = 0x4203FACAu;
                    break;
                }
                case 0x4203FACAu: {
                    set(R::Ebp, cpu.pop_word());
                    pc = 0x4203FACBu;
                    break;
                }
                case 0x4203FACBu: {
                    return tail_frontier(pc, 0x421B8F88u);
                }
                default:
                    unsupported("context API wrapper PC outside its selected bodies");
            }
        }
    }
};
} // namespace

RuntimeMathContextApiWrappersNativeExit invoke_runtime_math_context_api_4203fa50_until_exit(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& conditions,
    RuntimeMathContextApiWrappersNativeUnresolvedCallBindings& unresolved) {
    return ContextApiWrappersSource(call, cpu, fp, conditions, unresolved).run(0x4203FA50u);
}

RuntimeMathContextApiWrappersNativeExit invoke_runtime_math_context_api_4203fa8f_until_exit(
    const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu, CandidateNativeFpState& fp,
    CandidateNativeConditionState& conditions,
    RuntimeMathContextApiWrappersNativeUnresolvedCallBindings& unresolved) {
    return ContextApiWrappersSource(call, cpu, fp, conditions, unresolved).run(0x4203FA8Fu);
}
} // namespace fc
