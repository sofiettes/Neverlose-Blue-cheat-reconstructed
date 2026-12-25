#pragma once
#include "fc/candidate_native_fp.hpp"
#include <optional>

namespace fc {
struct RuntimeMathStatusNativeComponents {
    CandidateNativeFpInstructionBackend &numeric;
    // Optional actual waiter metadata, used only at the reached WAIT.
    // The evidence address never supplies a runtime instruction pointer.
    std::optional<CandidateNativeFpInstructionOrigin> wait_42044965 = {};
};

// Nine selected instructions, no physical formals, plain RET. WAIT precedes
// the no-wait status store to current SS:[EBP-4]. MOVSX returns the current
// WORD as signed EAX; integer conditions and the x87 environment are retained.
// Delivered pending exceptions stop before FNSTSW and the ordinary epilogue.
void query_runtime_math_status_4204495f_ordinary(const CandidateNativeCallBoundary &,
                                                 CandidateNativeAbiState &, CandidateNativeFpState &,
                                                 CandidateNativeConditionState &,
                                                 const RuntimeMathStatusNativeComponents &);
} // namespace fc
