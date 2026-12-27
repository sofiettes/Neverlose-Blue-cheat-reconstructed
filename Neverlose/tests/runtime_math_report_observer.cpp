#include "fc/runtime_math_report_native.hpp"

namespace report_test {
void trace(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
           fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_REPORT_TRACE(pc, cpu, fp, conditions)                                          \
    (::report_test::trace(pc, cpu, fp, conditions))
#define report_runtime_math_42051423_ordinary report_runtime_math_42051423_observed
#include "runtime_math_report_native.cpp"
