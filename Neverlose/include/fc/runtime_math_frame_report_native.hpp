#pragma once
#include "fc/candidate_native_fp.hpp"

namespace fc {
struct RuntimeMathRecordReportNativeComponents;
enum class RuntimeMathFrameReportNativeEvidenceCallee : std::uint32_t {
    Unsupported = 0,
    Direct420275c9 = 0x420275C9u,
};

class RuntimeMathFrameReportNativeUnresolvedCallBindings {
  public:
    virtual ~RuntimeMathFrameReportNativeUnresolvedCallBindings() = default;
    // Only the actual CALL at 4202751F. The seven physical child formals
    // and current stack remain in the checked joint-entry context.
    virtual void unresolved_direct_call(RuntimeMathFrameReportNativeEvidenceCallee,
                                        const CandidateNativeMathReporterContext &actual_call) = 0;
};

// Ordinary source entry: fourteen rows /35 bytes, six incoming DWORD
// formals at entryESP+4..+18h. Each is pushed from its reached current SS
// address, followed in child argument order by a seventh literal zero.
// The legacy route retains the 420275C9 boundary. Actual returned ESP/stack
// feed ADD ESP,1Ch, POP EBP and plain RET; no cleanup fallback is assumed.
// The legacy overload supplies lower outcomes. The source overload below
// enters the recovered lower reporter; live runtime adoption remains separate.
void report_runtime_math_frame_42027506_ordinary(const CandidateNativeCallBoundary &,
                                                 CandidateNativeAbiState &, CandidateNativeFpState &,
                                                 CandidateNativeConditionState &,
                                                 RuntimeMathFrameReportNativeUnresolvedCallBindings &);

// Required lower-source route. The actual CALL at4202751F enters the ordinary
// record reporter on the same state and child-owned RET, before any old opaque
// joint. The caller supplies only the lower components, with no legacy binding.
void report_runtime_math_frame_42027506_ordinary(const CandidateNativeCallBoundary &,
                                                 CandidateNativeAbiState &, CandidateNativeFpState &,
                                                 CandidateNativeConditionState &,
                                                 RuntimeMathRecordReportNativeComponents &);
} // namespace fc
