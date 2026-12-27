#pragma once
#include "fc/runtime_math_exception_report_native.hpp"
#include "fc/runtime_math_helpers.hpp"
#include "fc/runtime_math_trace.hpp"

namespace fc {
void observed_exception_control(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                                CandidateNativeFpState&, CandidateNativeConditionState&,
                                CandidateNativeFpInstructionBackend&,
                                CandidateNativeMathReporterEffects&);
void observed_exception_handler(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                                CandidateNativeFpState&, CandidateNativeConditionState&,
                                RuntimeMathHandlerDispatchNativeBindings&);
void observed_exception_setter(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                               CandidateNativeFpState&, CandidateNativeConditionState&,
                               const RuntimeMathErrorContextComposedSourceNativeComponents&);
void observed_exception_slot(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                             CandidateNativeFpState&, CandidateNativeConditionState&,
                             const RuntimeMathErrorContextComposedSourceNativeComponents&);
void observed_exception_getter(const CandidateNativeCallBoundary&, CandidateNativeAbiState&,
                               CandidateNativeFpState&, CandidateNativeConditionState&,
                               const RuntimeMathErrorContextComposedSourceNativeComponents&);
}

namespace exception_test {
void trace_parent(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                  fc::CandidateNativeConditionState&);
void trace_handler(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                   fc::CandidateNativeConditionState&);
void trace_context(std::uint32_t, fc::CandidateNativeAbiState&, fc::CandidateNativeFpState&,
                   fc::CandidateNativeConditionState&, const fc::CandidateNativeCallBoundary&);
void trace_control(std::uint32_t);
}

#define FC_COMPOSED_CONTEXT_DETAIL_NAMESPACE exception27529_observed_detail
#define resolve_runtime_math_error_slot_42026fb4_ordinary observed_exception_slot
#define resolve_runtime_math_context_4203dc15_ordinary observed_exception_getter
#define set_runtime_math_error_code_42027255_ordinary observed_exception_setter
#define FC_RUNTIME_MATH_COMPOSED_TRACE(pc, cpu, fp, conditions, entered)                               \
    (::exception_test::trace_context(pc, cpu, fp, conditions, entered))
