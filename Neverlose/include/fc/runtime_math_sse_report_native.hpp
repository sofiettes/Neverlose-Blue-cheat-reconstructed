#pragma once
#include "fc/runtime_math_handler_dispatch_native.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"

namespace fc {
class RuntimeMathSseReportNativeOrigins {
  public:
    virtual ~RuntimeMathSseReportNativeOrigins() = default;
    // Pure metadata for the twenty-three reached FLD64/FSTP64/FLD1 sites.
    // Unreached instructions do not acquire an origin or any FP premise.
    virtual CandidateNativeFpInstructionOrigin
    origin_for_x87_instruction(std::uint32_t evidence_instruction) const = 0;
};

enum class RuntimeMathSseReportNativeCheckerSite : std::uint32_t {
    Call420455ba = 0x420455BAu,
    Call42045664 = 0x42045664u,
    Call420456aa = 0x420456AAu
};
enum class RuntimeMathSseReportNativeHandlerSite : std::uint32_t {
    Call420455c0 = 0x420455C0u,
    Call4204566a = 0x4204566Au,
    Call420456b0 = 0x420456B0u
};

class RuntimeMathSseReportNativeUnresolvedCallBindings {
  public:
    virtual ~RuntimeMathSseReportNativeUnresolvedCallBindings() = default;
    // These are current machine targets, never decoded host function pointers
    // or an inferred decoder, checker or callback algorithm. The call context
    // carries the actual checked physical stack and immutable entry GP/FP.
    virtual void call_420454f0(std::uint32_t captured_target,
                               const CandidateNativeMathReporterContext &) = 0;
    virtual void call_checker(RuntimeMathSseReportNativeCheckerSite, std::uint32_t captured_target,
                              const CandidateNativeMathReporterContext &) = 0;
    // Used only when the current post-checker EDI target differs from42041D42.
    // That exact known target enters ordinary source before any opaque joint.
    virtual void call_handler(RuntimeMathSseReportNativeHandlerSite, std::uint32_t captured_target,
                              const CandidateNativeMathReporterContext &) = 0;
};

struct RuntimeMathSseReportNativeComponents {
    CandidateNativeFpInstructionBackend &numeric;
    const RuntimeMathSseReportNativeOrigins &origins;
    RuntimeMathSseReportNativeUnresolvedCallBindings &indirect;
    RuntimeMathHandlerDispatchNativeBindings &handlers;
    const RuntimeMathErrorContextComposedSourceNativeComponents &error_context;
};

// Private ordinary candidate:147 selected rows /500 bytes. Four physical
// DWORD formals are independent arg1,arg2,result pointers and a signed selector
// VALUE. Current SS formals and local record, DS pointees, target slots and
// repeated GP acquisitions retain their native order and aliases. The optional
// decoder prefix occurs before every selector path. Returned state/stack from
// actual indirect calls is required; no cleanup or saved-register convention
// is assumed. The known handler and composed error-slot children own real RET.
// Behavior, external algorithms and caller adoption remain separate work.
void report_runtime_math_sse_420454d7_ordinary(const CandidateNativeCallBoundary &,
                                               CandidateNativeAbiState &, CandidateNativeFpState &,
                                               CandidateNativeConditionState &,
                                               RuntimeMathSseReportNativeComponents &);
} // namespace fc
