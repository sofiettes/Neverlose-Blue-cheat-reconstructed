#pragma once
#include "fc/runtime_math_handle_native.hpp"
#include "fc/runtime_math_handler_dispatch_native.hpp"
#include "fc/runtime_math_error_context_composed_source.hpp"

namespace fc {
struct RuntimeMathRecordReportNativeComponents;
class RuntimeMathReportNativeOrigins {
  public:
    virtual ~RuntimeMathReportNativeOrigins() = default;
    // Pure metadata only. The two reached parent sites 420514C1/420514CA query this provider.
    // Actual execution mappings remain supplied metadata, never evidence VAs.
    virtual CandidateNativeFpInstructionOrigin
    origin_for_x87_instruction(std::uint32_t evidence_instruction) const = 0;
};
class RuntimeMathReportNativeUnresolvedCallBindings {
  public:
    virtual ~RuntimeMathReportNativeUnresolvedCallBindings() = default;
    // Actual CALL420514E5 ->42027506 and its six physical DWORD formals.
    // Legacy explicit child boundary; the source overload below enters ordinary source.
    virtual void unresolved_call_42027506(const CandidateNativeMathReporterContext &actual_call) = 0;
};
struct RuntimeMathReportNativeComponents {
    // The existing numeric backend is reused for the parent's two individual
    // instructions and the ordinary control update. Child origins stay separate.
    RuntimeMathHandleNativeComponents &handle;
    const RuntimeMathReportNativeOrigins &origins;
    RuntimeMathReportNativeUnresolvedCallBindings &frame_report;
    RuntimeMathHandlerDispatchNativeBindings &handlers;
    const RuntimeMathErrorContextComposedSourceNativeComponents &error_context;
};

// Three physical DWORD formals at entryESP+4/+8/+C: selector, packet pointer,
// old-CW pointer. Own 110 local rows/272 instruction bytes and seven actual
// CALLs. Six known children enter their ordinary source and own RET; only
// 42027506 uses the named unresolved phase. Aligned-frame holes are genuine
// current input and are never initialized by this entry. No runtime binding,
// general reporter closure, native exception continuation or power adoption.
void report_runtime_math_42051423_ordinary(const CandidateNativeCallBoundary &,
                                           CandidateNativeAbiState &, CandidateNativeFpState &,
                                           CandidateNativeConditionState &,
                                           RuntimeMathReportNativeComponents &);

// Required ordinary frame/record route. The legacy component layout and
// overload above remain available. No legacy frame or record callback object
// is part of this bundle. Parent and lower numeric/origin bindings stay separate.
struct RuntimeMathReportFrameSourceNativeComponents {
    RuntimeMathHandleNativeComponents &handle;
    const RuntimeMathReportNativeOrigins &origins;
    RuntimeMathRecordReportNativeComponents &record_report;
    RuntimeMathHandlerDispatchNativeBindings &handlers;
    const RuntimeMathErrorContextComposedSourceNativeComponents &error_context;
};
void report_runtime_math_42051423_ordinary(const CandidateNativeCallBoundary &,
                                           CandidateNativeAbiState &, CandidateNativeFpState &,
                                           CandidateNativeConditionState &,
                                           RuntimeMathReportFrameSourceNativeComponents &);
} // namespace fc
