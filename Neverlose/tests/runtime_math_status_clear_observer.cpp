#include "fc/runtime_math_status_clear_native.hpp"

namespace status_clear_test {
void trace(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
           fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_STATUS_CLEAR_TRACE(pc, cpu, fp, conditions)                                    \
    (::status_clear_test::trace(pc, cpu, fp, conditions))
#define clear_runtime_math_status_42044924_ordinary clear_runtime_math_status_42044924_observed
#include "runtime_math_status_clear_native.cpp"
