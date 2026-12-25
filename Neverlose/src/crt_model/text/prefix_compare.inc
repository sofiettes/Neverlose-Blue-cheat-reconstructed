#include "fc/runtime_math_wide_prefix_compare_native.hpp"
#include <bit>

#ifndef FC_RUNTIME_MATH_WIDE_PREFIX_COMPARE_TRACE
#define FC_RUNTIME_MATH_WIDE_PREFIX_COMPARE_TRACE(va, cpu, fp, conditions) ((void)0)
#endif

namespace fc {
namespace {
using U = std::uint32_t;
using R = CandidateNativeRegister;
constexpr U CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, OF = 0x800, All = 0x8D5;

[[noreturn]] void unsupported(const char* why) {
    throw UnsupportedCandidateNativeAbiPath(why);
}

class WidePrefixCompareSource {
    const CandidateNativeCallBoundary entered;
    CandidateNativeAbiState& cpu;
    CandidateNativeFpState& fp;
    CandidateNativeConditionState& conditions;

    void set(R destination, U value) {
        cpu.define_register(destination, value);
    }

    U memory(U address, U width, bool stack) {
        const auto bytes =
            stack ? cpu.read_stack_bytes(address, width) : cpu.storage().read_bytes(address, width);
        if (bytes.size() != width)
            unsupported("wide prefix comparison requires its exact checked operand extent");
        U value = 0;
        for (U i = 0; i < width; ++i)
            value |= U(bytes[i]) << (8 * i);
        return value;
    }

    U status(U result, U sign) {
        return (result == 0 ? ZF : 0) | ((result & sign) ? SF : 0) |
               ((std::popcount(result & 0xFFu) % 2 == 0) ? PF : 0);
    }

    void logical(U result, U sign) {
        conditions.apply({All & ~AF, status(result, sign), AF});
    }

    void subtract_flags(U left, U right, U result, U sign) {
        const U flags = status(result, sign) | (left < right ? CF : 0) |
                        ((((left ^ right) & (left ^ result) & sign) != 0) ? OF : 0) |
                        ((left ^ right ^ result) & AF);
        conditions.apply({All, flags, 0});
    }

    void add_two(R destination) {
        const CandidateNativeDeferredWord saved(cpu.reg(destination));
        const U left = saved.read(), right = 2, result = left + right;
        const U flags = status(result, 0x80000000u) | (result < left ? CF : 0) |
                        (((~(left ^ right) & (left ^ result) & 0x80000000u) != 0) ? OF : 0) |
                        ((left ^ right ^ result) & AF);
        set(destination, result);
        conditions.apply({All, flags, 0});
    }

    void push_register(R source) {
        const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp)), saved_value(cpu.reg(source));
        const U sp = saved_sp.read(), value = saved_value.read();
        cpu.push_word_with_captured_esp(sp, value);
    }

    void load_formal(R destination, U offset) {
        const CandidateNativeDeferredWord saved_bp(cpu.reg(R::Ebp));
        set(destination, memory(saved_bp.read() + offset, 4, true));
    }

    void load_wide(R destination, R base) {
        const CandidateNativeDeferredWord saved_base(cpu.reg(base));
        set(destination, memory(saved_base.read(), 2, false));
    }

  public:
    WidePrefixCompareSource(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                            CandidateNativeFpState& fp, CandidateNativeConditionState& conditions)
        : entered(call), cpu(cpu), fp(fp), conditions(conditions) {
        (void)cpu.primitive_context(entered);
        if (cpu.reg(R::Esp).read() != entered.entry_esp)
            unsupported("wide prefix comparison entry ESP differs from its issued CALL");
    }

    void run() {
        U pc = 0x4204D9BFu;
        for (;;) {
            FC_RUNTIME_MATH_WIDE_PREFIX_COMPARE_TRACE(pc, cpu, fp, conditions);
            switch (pc) {
                case 0x4204D9BFu: {
                    const CandidateNativeDeferredWord saved_edi(cpu.reg(R::Edi));
                    cpu.reg(R::Edi) = saved_edi;
                    pc = 0x4204D9C1u;
                    break;
                }
                case 0x4204D9C1u: {
                    push_register(R::Ebp);
                    pc = 0x4204D9C2u;
                    break;
                }
                case 0x4204D9C2u: {
                    const CandidateNativeDeferredWord saved_sp(cpu.reg(R::Esp));
                    cpu.reg(R::Ebp) = saved_sp;
                    pc = 0x4204D9C4u;
                    break;
                }
                case 0x4204D9C4u: {
                    load_formal(R::Eax, 16u);
                    pc = 0x4204D9C7u;
                    break;
                }
                case 0x4204D9C7u: {
                    const CandidateNativeDeferredWord saved_eax(cpu.reg(R::Eax));
                    logical(saved_eax.read(), 0x80000000u);
                    pc = 0x4204D9C9u;
                    break;
                }
                case 0x4204D9C9u: {
                    pc = (conditions.read(ZF) & ZF) == 0 ? 0x4204D9CDu : 0x4204D9CBu;
                    break;
                }
                case 0x4204D9CBu: {
                    set(R::Ebp, cpu.pop_word());
                    pc = 0x4204D9CCu;
                    break;
                }
                case 0x4204D9CCu: {
                    cpu.return_from_closed(entered.return_eip, 0);
                    return;
                }
                case 0x4204D9CDu: {
                    load_formal(R::Ecx, 12u);
                    pc = 0x4204D9D0u;
                    break;
                }
                case 0x4204D9D0u: {
                    load_formal(R::Edx, 8u);
                    pc = 0x4204D9D3u;
                    break;
                }
                case 0x4204D9D3u: {
                    push_register(R::Esi);
                    pc = 0x4204D9D4u;
                    break;
                }
                case 0x4204D9D4u: {
                    const CandidateNativeDeferredWord saved_eax(cpu.reg(R::Eax));
                    const U left = saved_eax.read(), result = left - 1u;
                    set(R::Eax, result);
                    subtract_flags(left, 1u, result, 0x80000000u);
                    pc = 0x4204D9D7u;
                    break;
                }
                case 0x4204D9D7u: {
                    pc = (conditions.read(ZF) & ZF) != 0 ? 0x4204D9EEu : 0x4204D9D9u;
                    break;
                }
                case 0x4204D9D9u: {
                    load_wide(R::Esi, R::Edx);
                    pc = 0x4204D9DCu;
                    break;
                }
                case 0x4204D9DCu: {
                    const CandidateNativeDeferredWord saved_esi(cpu.reg(R::Esi));
                    logical(saved_esi.read_masked(0xFFFFu), 0x8000u);
                    pc = 0x4204D9DFu;
                    break;
                }
                case 0x4204D9DFu: {
                    pc = (conditions.read(ZF) & ZF) != 0 ? 0x4204D9EEu : 0x4204D9E1u;
                    break;
                }
                case 0x4204D9E1u: {
                    const CandidateNativeDeferredWord saved_esi(cpu.reg(R::Esi)),
                        saved_ecx(cpu.reg(R::Ecx));
                    const U left = saved_esi.read_masked(0xFFFFu), address = saved_ecx.read(),
                            right = memory(address, 2, false), result = (left - right) & 0xFFFFu;
                    subtract_flags(left, right, result, 0x8000u);
                    pc = 0x4204D9E4u;
                    break;
                }
                case 0x4204D9E4u: {
                    pc = (conditions.read(ZF) & ZF) == 0 ? 0x4204D9EEu : 0x4204D9E6u;
                    break;
                }
                case 0x4204D9E6u: {
                    add_two(R::Edx);
                    pc = 0x4204D9E9u;
                    break;
                }
                case 0x4204D9E9u: {
                    add_two(R::Ecx);
                    pc = 0x4204D9ECu;
                    break;
                }
                case 0x4204D9ECu: {
                    pc = 0x4204D9D4u;
                    break;
                }
                case 0x4204D9EEu: {
                    load_wide(R::Eax, R::Edx);
                    pc = 0x4204D9F1u;
                    break;
                }
                case 0x4204D9F1u: {
                    load_wide(R::Ecx, R::Ecx);
                    pc = 0x4204D9F4u;
                    break;
                }
                case 0x4204D9F4u: {
                    const CandidateNativeDeferredWord saved_eax(cpu.reg(R::Eax)),
                        saved_ecx(cpu.reg(R::Ecx));
                    const U left = saved_eax.read(), right = saved_ecx.read(), result = left - right;
                    set(R::Eax, result);
                    subtract_flags(left, right, result, 0x80000000u);
                    pc = 0x4204D9F6u;
                    break;
                }
                case 0x4204D9F6u: {
                    set(R::Esi, cpu.pop_word());
                    pc = 0x4204D9F7u;
                    break;
                }
                case 0x4204D9F7u: {
                    set(R::Ebp, cpu.pop_word());
                    pc = 0x4204D9F8u;
                    break;
                }
                case 0x4204D9F8u: {
                    cpu.return_from_closed(entered.return_eip, 0);
                    return;
                }
                default:
                    unsupported("wide prefix comparison PC outside the selected own body");
            }
        }
    }
};
} // namespace

void compare_runtime_math_wide_prefix_4204d9bf_ordinary(const CandidateNativeCallBoundary& call,
                                                        CandidateNativeAbiState& cpu,
                                                        CandidateNativeFpState& fp,
                                                        CandidateNativeConditionState& conditions) {
    WidePrefixCompareSource(call, cpu, fp, conditions).run();
}
} // namespace fc
