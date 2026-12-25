#pragma once
#include "fc/candidate_native_fp.hpp"

namespace fc {
// Original unsigned16-bit word comparison leaf; exact case, real source loop,
// actual separate final word reads and original RET0 on both source exits.
void compare_runtime_math_wide_prefix_4204d9bf_ordinary(const CandidateNativeCallBoundary&,
                                                        CandidateNativeAbiState&,
                                                        CandidateNativeFpState&,
                                                        CandidateNativeConditionState&);
} // namespace fc
