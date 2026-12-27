#include "fc/runtime_math_frame_report_native.hpp"
#include "fc/runtime_math_record_report_native.hpp"

namespace fc {
void report_runtime_math_record_420275c9_observed(const CandidateNativeCallBoundary&,
                                                  CandidateNativeAbiState&, CandidateNativeFpState&,
                                                  CandidateNativeConditionState&,
                                                  RuntimeMathRecordReportNativeComponents&);
}

namespace join_test {
void trace_wrapper(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                   fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_FRAME_REPORT_TRACE(pc, cpu, fp, conditions)                                    \
    (::join_test::trace_wrapper(pc, cpu, fp, conditions))
#define report_runtime_math_frame_42027506_ordinary report_runtime_math_frame_42027506_observed
#define report_runtime_math_record_420275c9_ordinary report_runtime_math_record_420275c9_observed
#include "runtime_math_frame_report_native.cpp"
