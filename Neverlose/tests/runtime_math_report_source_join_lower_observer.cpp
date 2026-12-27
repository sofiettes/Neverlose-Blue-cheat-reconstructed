#include "fc/runtime_math_record_report_native.hpp"

namespace join_test {
void trace_lower(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                 fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_RECORD_REPORT_TRACE(pc, cpu, fp, conditions)                                   \
    (::join_test::trace_lower(pc, cpu, fp, conditions))
#define report_runtime_math_record_420275c9_ordinary report_runtime_math_record_420275c9_observed
#include "runtime_math_record_report_native.cpp"
