#pragma once
#include "fc/candidate_native_fp.hpp"
#include <variant>

namespace fc {
enum class RuntimeMathContextApiWrappersNativeEvidenceCallee { Direct4203ffb0 };

class RuntimeMathContextApiWrappersNativeUnresolvedCallBindings {
  public:
    virtual ~RuntimeMathContextApiWrappersNativeUnresolvedCallBindings() = default;
    virtual void unresolved_direct_call(RuntimeMathContextApiWrappersNativeEvidenceCallee,
                                        const CandidateNativeMathReporterContext&) = 0;
    virtual void unresolved_indirect_call(std::uint32_t captured_target,
                                          const CandidateNativeMathReporterContext&) = 0;
};

struct RuntimeMathContextApiSourceReturned {};

// Observational data at the actual indirect JMP. This is not a transfer ticket,
// a retained context or authority to complete/resume the still-current owner.
// No tail callee has run and no post-tail ABI state has been established.
struct RuntimeMathContextApiTailFrontier {
    CandidateNativeCallBoundary actual_entering_call;
    std::uint32_t instruction;
    std::uint32_t instruction_bytes;
    std::uint32_t captured_target;
};

using RuntimeMathContextApiWrappersNativeExit =
    std::variant<RuntimeMathContextApiSourceReturned, RuntimeMathContextApiTailFrontier>;
// Normal exit performs the original RET4/RET8. Tail exit leaves the original
// owner active, after its actual POPs and one checked target acquisition only.
RuntimeMathContextApiWrappersNativeExit invoke_runtime_math_context_api_4203fa50_until_exit(
    const CandidateNativeCallBoundary&, CandidateNativeAbiState&, CandidateNativeFpState&,
    CandidateNativeConditionState&, RuntimeMathContextApiWrappersNativeUnresolvedCallBindings&);
RuntimeMathContextApiWrappersNativeExit invoke_runtime_math_context_api_4203fa8f_until_exit(
    const CandidateNativeCallBoundary&, CandidateNativeAbiState&, CandidateNativeFpState&,
    CandidateNativeConditionState&, RuntimeMathContextApiWrappersNativeUnresolvedCallBindings&);
} // namespace fc
