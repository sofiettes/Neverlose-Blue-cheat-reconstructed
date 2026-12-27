#include "runtime_math_exception_report_native_observer_common.hpp"

namespace fc {
namespace {
struct ExceptionControlTrace final : RuntimeMathSourceTrace {
    void instruction(std::uint32_t pc) override { exception_test::trace_control(pc); }
};
}

void observed_exception_control(const CandidateNativeCallBoundary& call, CandidateNativeAbiState& cpu,
                                CandidateNativeFpState& fp, CandidateNativeConditionState& conditions,
                                CandidateNativeFpInstructionBackend& numeric,
                                CandidateNativeMathReporterEffects& reporters) {
    ExceptionControlTrace trace;
    evaluate_runtime_math_source_traced(RuntimeMathSourceEntry::ControlWord, call, cpu, fp, conditions,
                                        numeric, reporters, trace);
}
} // namespace fc
