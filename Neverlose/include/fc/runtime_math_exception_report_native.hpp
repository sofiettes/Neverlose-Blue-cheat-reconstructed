#pragma once
#include "fc/runtime_math_handler_dispatch_native.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"
namespace fc {
class RuntimeMathExceptionReportNativeOrigins {
  public:
    virtual ~RuntimeMathExceptionReportNativeOrigins() = default;
    // Pure reached metadata for Fld64 at4202755E and420275C3 only.
    virtual CandidateNativeFpInstructionOrigin
    origin_for_x87_instruction(std::uint32_t evidence_instruction) const = 0;
};
struct RuntimeMathExceptionReportNativeComponents {
    CandidateNativeFpInstructionBackend &numeric;
    const RuntimeMathExceptionReportNativeOrigins &origins;
    RuntimeMathHandlerDispatchNativeBindings &handlers;
    const RuntimeMathErrorContextComposedSourceNativeComponents &error_context;
};
// Fifty-six actual rows. Nine physical DWORDs:code,selector,arg1binary64,
// arg2binary64,resultbinary64,controlDWORD. Current29-entry DS table key and
// matched payload reads are distinct; payload is an opaque current DWORD.
// All five direct calls enter required ordinary source on the same state.
// Lower handler/context joints remain typed actual calls; this entry owns RET0.
void report_runtime_math_exception_42027529_ordinary(const CandidateNativeCallBoundary &,
                                                     CandidateNativeAbiState &, CandidateNativeFpState &,
                                                     CandidateNativeConditionState &,
                                                     RuntimeMathExceptionReportNativeComponents &);
} // namespace fc
