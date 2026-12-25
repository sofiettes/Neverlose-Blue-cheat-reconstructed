#pragma once
#include "fc/candidate_native_abi.hpp"
namespace fc {
class CandidateNativeConditionState;
// Twenty-nine actual integer rows. One physical DWORD formal, current AL
// tests and priority, exact flags/stack effects and plain source-owned RET.
// This entry consumes no FP state, numeric backend, origin or opaque binding.
void decode_runtime_math_report_code_42027221_ordinary(const CandidateNativeCallBoundary &,
                                                       CandidateNativeAbiState &,
                                                       CandidateNativeConditionState &);
} // namespace fc
