#include "fc/runtime_math_record_report_native.hpp"

namespace record_test {
void trace(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
           fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_RECORD_REPORT_TRACE(pc, cpu, fp, conditions)                                   \
    (::record_test::trace(pc, cpu, fp, conditions))
#define report_runtime_math_record_420275c9_ordinary report_runtime_math_record_420275c9_observed
#include "runtime_math_record_report_native.cpp"
