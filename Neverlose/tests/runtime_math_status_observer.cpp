#include "fc/runtime_math_status_native.hpp"

namespace status_test {
void trace(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
           fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_STATUS_TRACE(pc, cpu, fp, conditions)                                          \
    (::status_test::trace(pc, cpu, fp, conditions))
#define query_runtime_math_status_4204495f_ordinary query_runtime_math_status_4204495f_observed
#include "runtime_math_status_native.cpp"
