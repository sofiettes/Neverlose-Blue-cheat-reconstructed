#include "fc/runtime_math_frame_report_native.hpp"

namespace frame_test {
void trace(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
           fc::CandidateNativeConditionState&);
}

#define FC_RUNTIME_MATH_FRAME_REPORT_TRACE(pc, cpu, fp, conditions)                                    \
    (::frame_test::trace(pc, cpu, fp, conditions))
#define report_runtime_math_frame_42027506_ordinary report_runtime_math_frame_42027506_observed
#include "runtime_math_frame_report_native.cpp"
