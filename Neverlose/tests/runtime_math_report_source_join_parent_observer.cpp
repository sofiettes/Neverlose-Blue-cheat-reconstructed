#include "fc/runtime_math_report_native.hpp"
#include "fc/runtime_math_frame_report_native.hpp"
#include "fc/runtime_math_record_report_native.hpp"

namespace fc {
void report_runtime_math_frame_42027506_observed(const CandidateNativeCallBoundary&,
                                                 CandidateNativeAbiState&, CandidateNativeFpState&,
                                                 CandidateNativeConditionState&,
                                                 RuntimeMathRecordReportNativeComponents&);
}

namespace join_test {
void trace_parent(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                  fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_REPORT_TRACE(pc, cpu, fp, conditions)                                          \
    (::join_test::trace_parent(pc, cpu, fp, conditions))
#define report_runtime_math_42051423_ordinary report_runtime_math_42051423_observed
#define report_runtime_math_frame_42027506_ordinary report_runtime_math_frame_42027506_observed
#include "runtime_math_report_native.cpp"
