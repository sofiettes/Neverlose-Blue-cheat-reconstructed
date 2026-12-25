#pragma once
#include "fc/candidate_native_fp.hpp"

namespace fc {
// Nine original rows, no formals and plain RET. Both FNSTSW and FNCLEX are
// no-wait forms. The current SS local holds the pre-clear status; MOVSX
// reloads that WORD after the independent clear and returns full signed EAX.
// The backend supplies FNCLEX's admissible undefined C-bit outcome. No WAIT,
// control-word preflight, computational-origin provider or native OS handler
// is invented by this source entry.
void clear_runtime_math_status_42044924_ordinary(const CandidateNativeCallBoundary &,
                                                 CandidateNativeAbiState &, CandidateNativeFpState &,
                                                 CandidateNativeConditionState &,
                                                 CandidateNativeFpInstructionBackend &);
} // namespace fc
