#pragma once
#include "fc/runtime_math_sse_report_native.hpp"

namespace fc {
void observed_sse_handler(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                          CandidateNativeFpState&, CandidateNativeConditionState&,
                          RuntimeMathHandlerDispatchNativeBindings&);
void observed_sse_slot(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                       CandidateNativeFpState&, CandidateNativeConditionState&,
                       const RuntimeMathErrorContextComposedSourceNativeComponents&);
void observed_sse_getter(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                         CandidateNativeFpState&, CandidateNativeConditionState&,
                         const RuntimeMathErrorContextComposedSourceNativeComponents&);
void observed_sse_unused_error_code(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                                    CandidateNativeFpState&, CandidateNativeConditionState&,
                                    const RuntimeMathErrorContextComposedSourceNativeComponents&);
}

namespace sse_test {
void trace_parent(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                  fc::CandidateNativeConditionState&);
void trace_handler(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                   fc::CandidateNativeConditionState&);
void trace_context(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                   fc::CandidateNativeConditionState&, const fc::CandidateNativeCallBoundary&);
}

#define FC_COMPOSED_CONTEXT_DETAIL_NAMESPACE sse_context_observed_detail
#define resolve_runtime_math_error_slot_42026fb4_ordinary observed_sse_slot
#define resolve_runtime_math_context_4203dc15_ordinary observed_sse_getter
#define set_runtime_math_error_code_42027255_ordinary observed_sse_unused_error_code
#define FC_RUNTIME_MATH_COMPOSED_TRACE(pc, cpu, fp, conditions, entered)                               \
    (::sse_test::trace_context(pc, cpu, fp, conditions, entered))
